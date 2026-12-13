// Local numeric evidence only. Aggregate report means are not day percentiles.
const fs=require('node:fs'),path=require('node:path');
function numbers(line){
  const result={};
  for(const m of line.matchAll(/\b([A-Za-z][A-Za-z0-9_]*)=(-?\d+)(?=\s|$)/g)){
    const n=Number(m[2]);if(!Number.isSafeInteger(n))throw Error('Unsafe numeric report field: '+m[1]);
    result[m[1]]=n;
  }
  return result;
}
function phaseNames(header){
  const block=header.match(/DailyFineNames\s*\{([\s\S]*?)\};/);
  if(!block)throw Error('Generated DailyFineNames array missing');
  const names=Array.from(block[1].matchAll(/"([A-Za-z0-9_]+)"/g),m=>m[1]);
  if(!names.length)throw Error('Generated phase names empty');
  return names.concat('native_return_tail');
}
function stats(values){
  if(!values.length)return {samples:0,meanUs:null,medianUs:null,p95Us:null,maxUs:null};
  const sorted=values.slice().sort((a,b)=>a-b),n=sorted.length;
  return {samples:n,meanUs:values.reduce((a,b)=>a+b,0)/n,
    medianUs:n%2?sorted[(n-1)/2]:(sorted[n/2-1]+sorted[n/2])/2,
    p95Us:sorted[Math.ceil(n*.95)-1],maxUs:sorted[n-1]};
}
const modeKeys=['fast_trace','company_trace','quiet_settlement','investment_array','suppression','console'];
function summarize(text,{edition='GOG',names}={}){
  if(!names?.length)throw Error('Phase names required');
  const lines=text.split(/\r?\n/);let boot=-1;
  for(let i=0;i<lines.length;i++)if(lines[i].includes('Build guard accepted '+edition+' '))boot=i;
  const epochs=[],excluded=[];let current=null,outer=null,stages=null,fine=null;
  const exclude=(record,reason)=>excluded.push({line:record.line,reason,completed:record.data.completed??null});
  function begin(line,data,kind){
    if(current)current.endLine=line;
    const mode={console:0,...current?.mode};for(const key of modeKeys)if(data[key]!==undefined)mode[key]=data[key];
    current={ordinal:epochs.length+1,kind,startLine:line+1,
      tick:Number(lines[line].match(/^\d+/)?.[0]??0),mode,
      skipBoundary:data.clean_boundary!==1,records:[]};
    epochs.push(current);outer=stages=null;
  }
  function finish(){
    if(!fine)return;
    const record=fine;fine=null;const d=record.data;
    if(!(d.completed>0))return;
    let reason=null;
    if(d.startup===1||d.replay===1||d.mixed===1||d.ready===0)reason='startup-replay-or-mixed';
    else if(current.skipBoundary)reason='first-report-after-ready-or-unclean-mode-boundary';
    else if(d.unknown||record.stages?.rejected||record.stages?.nested||record.stages?.unmatched)reason='identity-or-nesting';
    else if(!record.outer||record.outer.calls!==d.completed)reason='outer-fine-count-mismatch';
    else if(record.stages&&record.stages.completed!==d.completed)reason='coarse-fine-count-mismatch';
    current.skipBoundary=false;
    if(reason){exclude(record,reason);return;}
    record.phases=names.map((name,index)=>({index,name,calls:d['f'+index+'_calls']??0,
      totalUs:d['f'+index+'_us']??0,maxUs:d['f'+index+'_max']??0}));
    record.counters={};for(const [key,value] of Object.entries(d))
      if(/(?:suppressed|preserved|passthrough|reason\d+)$/.test(key))record.counters[key]=value;
    record.exactUs=[];const sample=record.sample;
    if(sample){
      const all=Array.from({length:Math.max(0,Math.min(64,sample.count??0))},(_,i)=>sample['us'+i]);
      if(sample.suppression!==d.suppression||(sample.console??0)!==d.console)record.sampleRejected='sample-mode-mismatch';
      else if(sample.dropped!==0||sample.count!==d.completed||sample.count>64)record.sampleRejected='sample-capacity-or-count-mismatch';
      else if(all.some(n=>!Number.isSafeInteger(n)||n<0))record.sampleRejected='invalid-or-missing-exact-sample';
      else record.exactUs=all;
    }
    record.completed=d.completed;
    delete record.sample;delete record.data;current.records.push(record);
  }
  for(let i=Math.max(0,boot+1);i<lines.length;i++){
    const line=lines[i];
    if(/\bdaily_stages ready\b/.test(line)){finish();begin(i,numbers(line),'profiler-ready');continue;}
    if(!current)continue;
    if(/\bday_trace_policy\b/.test(line)){
      finish();const d=numbers(line);begin(i,{suppression:d.enabled,console:d.console??0,clean_boundary:d.clean_boundary},'mode-change');continue;
    }
    if(/\bday_timing\b/.test(line)){
      finish();const match=line.match(/\bsettlement_calls=(\d+) total_us=(\d+) max_us=(\d+)/);
      outer=match?{line:i+1,calls:+match[1],totalUs:+match[2],maxUs:+match[3]}:null;stages=null;continue;
    }
    if(/\bdaily_stages completed=/.test(line)){stages=numbers(line);continue;}
    if(/\bdaily_fine completed=/.test(line)){
      finish();const d=numbers(line);d.console??=0;
      if((d.suppression!==undefined&&current.mode.suppression!==undefined&&d.suppression!==current.mode.suppression)||d.console!==current.mode.console){
        const savedOuter=outer,savedStages=stages;
        begin(i,{suppression:d.suppression,console:d.console},'report-tagged-mode-change');outer=savedOuter;stages=savedStages;
      }else if(d.suppression!==undefined)current.mode.suppression=d.suppression;
      fine={line:i+1,data:d,outer,stages};outer=stages=null;continue;
    }
    if(/\bdaily_samples\b/.test(line)){
      if(fine)fine.sample=numbers(line);else exclude({line:i+1,data:{}},'samples-without-fine-report');
    }
  }
  finish();
  for(const epoch of epochs){
    const completed=epoch.records.reduce((a,r)=>a+r.completed,0);
    const phases=names.map((name,index)=>{
      const rows=epoch.records.map(r=>r.phases[index]),calls=rows.reduce((a,p)=>a+p.calls,0),totalUs=rows.reduce((a,p)=>a+p.totalUs,0);
      return {index,name,calls,totalUs,meanUsPerCall:calls?totalUs/calls:null,
        meanCallsPerSettlement:completed?calls/completed:null,meanUsPerSettlement:completed?totalUs/completed:null,
        maxUsPerCall:rows.length?Math.max(...rows.map(p=>p.maxUs)):null,
        medianUs:null,p95Us:null};
    });
    const exactUs=epoch.records.flatMap(r=>r.exactUs),outerUs=epoch.records.reduce((a,r)=>a+r.outer.totalUs,0);
    epoch.aggregate={reports:epoch.records.length,completed,
      measuredUs:phases.reduce((a,p)=>a+p.totalUs,0),outerTotalUs:outerUs};
    epoch.perSettlement=stats(exactUs);
    epoch.ranked=phases.filter(p=>p.calls).sort((a,b)=>b.totalUs-a.totalUs);
    delete epoch.skipBoundary;
  }
  return {schema:2,edition,status:epochs.length?(epochs.some(e=>e.records.length)?'observed-separated-epochs':'waiting-for-clean-settlements'):'waiting-for-fine-profiler',
    latestBootLine:boot>=0?boot+1:null,phaseNameSource:'native-phase-tags.generated.hpp',
    quantiles:'Total settlement samples only; nearest-rank p95. Aggregate phase median/p95 are unavailable.',
    boundaryPolicy:'Exclude first aggregate after ready/unclean mode change, startup/replay/mixed, identity/nesting and outer-count mismatches.',
    epochs,excluded};
}
function main(){
  const args=process.argv.slice(2),edition=args[0]&&!args[0].startsWith('--')?args.shift():'GOG';
  if(!['Steam','GOG'].includes(edition))throw Error('Steam or GOG required');
  const root=path.resolve(__dirname,'../../..'),build=path.join(root,'tools/native-bridge/build');
  let log=path.join(build,edition==='GOG'?'smoke-gog':'smoke-steam','native-bridge.log');
  let out=path.join(build,'profiles',edition.toLowerCase()+'-fine-summary.json');
  while(args.length){const key=args.shift(),value=args.shift();if(!value)throw Error('Expected value for '+key);
    if(key==='--log')log=path.resolve(value);else if(key==='--out')out=path.resolve(value);else throw Error('Unknown option '+key);}
  const relative=path.relative(build,out);if(relative.startsWith('..')||path.isAbsolute(relative))throw Error('Reports must stay in ignored tools/native-bridge/build');
  if(!fs.existsSync(log)){console.log(JSON.stringify({status:'waiting-for-log',edition,log}));return;}
  const names=phaseNames(fs.readFileSync(path.join(__dirname,'native-phase-tags.generated.hpp'),'utf8'));
  const result=summarize(fs.readFileSync(log,'utf8'),{edition,names});
  fs.mkdirSync(path.dirname(out),{recursive:true});fs.writeFileSync(out,JSON.stringify(result,null,2)+'\n');
  console.log(JSON.stringify({...result,epochs:result.epochs.map(e=>({...e,ranked:e.ranked.slice(0,8),records:undefined})),out}));
}
module.exports={numbers,phaseNames,stats,summarize};
if(require.main===module)main();
