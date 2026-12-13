// Synthetic numeric log fixtures: no process/game calls, no private state.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const {summarize,phaseNames,stats,numbers}=require('./summarize-fine.cjs');
const names=phaseNames(fs.readFileSync(path.join(__dirname,'native-phase-tags.generated.hpp'),'utf8'));
assert.equal(names.length,36);assert.equal(names[13],'newday_companies_done');assert.equal(names[18],'newday_lvl3');
assert.deepEqual(stats([10,30,20,40]),{samples:4,meanUs:25,medianUs:25,p95Us:40,maxUs:40});
assert.equal(stats([]).p95Us,null);
assert.throws(()=>numbers('unknown=9007199254740993'));
let tick=100;
function bucket({mode=1,completed=2,outer=completed,values=[100,300],dropped=0,unknown=0,sampleMode=mode,phase13=40,phase18=60,exact=true}={}){
  const t=++tick;
  return [
    `${t} day_timing interval_us=10000000 rejected=0 world_step_calls=600 total_us=10000 max_us=300 settlement_calls=${outer} total_us=420 max_us=300`,
    `${t} daily_stages completed=${completed} rejected=0 nested=0 unmatched=0`,
    `${t} daily_fine completed=${completed} suppression=${mode} unknown=${unknown} markers=70 trace_suppressed=70 policy_passthrough=0 f13_calls=${completed} f13_us=${phase13} f13_max=${phase13} f18_calls=${completed} f18_us=${phase18} f18_max=${phase18}`,
    ...(exact?[`${t} daily_samples suppression=${sampleMode} count=${values.length} dropped=${dropped} ${values.map((n,i)=>`us${i}=${n}`).join(' ')}`]:[])
  ].join('\n');
}
const fixture=[
  '1 Build guard accepted GOG old', '2 daily_stages ready markers=10 phases=35',bucket(),bucket(),
  '10 Build guard accepted GOG current','11 daily_stages ready markers=10 phases=35 fast_trace=1 company_trace=1 quiet_settlement=1',
  bucket(),bucket(),
  '200 day_trace_policy enabled=0 clean_boundary=1',bucket({mode:0,completed:1,values:[1000]}),
  bucket({mode:0,completed:1,outer:2,values:[9000]}),bucket({mode:0,unknown:1}),
  '300 day_trace_policy enabled=1 clean_boundary=1',bucket({completed:3,values:[80,100,120]}),
  bucket({dropped:1}),bucket({sampleMode:0}),bucket({exact:false})
].join('\n');
const result=summarize(fixture,{names});
assert.equal(result.epochs.length,3);
assert.deepEqual(result.epochs.map(e=>e.mode.suppression),[1,0,1]);
assert.equal(result.epochs[0].aggregate.reports,1,'Skip only first startup aggregate');
assert.equal(result.epochs[0].aggregate.outerTotalUs,420,'Select settlement category, not world Step');
assert.equal(result.epochs[0].perSettlement.medianUs,200);
assert.equal(result.epochs[0].perSettlement.p95Us,300);
assert.equal(result.epochs[0].ranked.find(p=>p.index===13).meanCallsPerSettlement,1);
assert.equal(result.epochs[0].ranked.find(p=>p.index===18).meanUsPerSettlement,30);
assert.equal(result.epochs[1].aggregate.reports,1,'Exclude mismatched replay and unknown IDs');
assert.equal(result.epochs[1].perSettlement.p95Us,1000);
assert.equal(result.epochs[2].perSettlement.samples,3,'Reject dropped/mode-mixed exact samples');
assert.equal(result.epochs[2].perSettlement.medianUs,100);
assert.equal(result.epochs[2].perSettlement.p95Us,120);
assert.equal(result.epochs[2].aggregate.completed,9,'Keep valid aggregates even when exact samples absent/rejected');
for(const epoch of result.epochs)for(const phase of epoch.ranked){assert.equal(phase.medianUs,null);assert.equal(phase.p95Us,null);}
assert.equal(result.epochs[2].records[1].sampleRejected,'sample-capacity-or-count-mismatch');
assert.equal(result.epochs[2].records[2].sampleRejected,'sample-mode-mismatch');
assert(result.excluded.some(e=>e.reason==='outer-fine-count-mismatch'));
assert(result.excluded.some(e=>e.reason==='identity-or-nesting'));
assert.equal(summarize('1 Build guard accepted Steam current',{edition:'Steam',names}).status,'waiting-for-fine-profiler');
const unclean=summarize(['daily_stages ready',bucket(),bucket(), 'day_trace_policy enabled=0',bucket({mode:0}),bucket({mode:0})].join('\n'),{names});
assert.deepEqual(unclean.epochs.map(e=>e.aggregate.reports),[1,1]);
const tagged=summarize(['daily_stages ready',bucket(),bucket(),bucket({mode:0}),bucket({mode:0})].join('\n'),{names});
assert.deepEqual(tagged.epochs.map(e=>e.aggregate.reports),[1,1],'Authoritative fine tag separates missing mode-change lines conservatively');
assert(!JSON.stringify(result).includes('NaN'));
function consoleBucket(consoleMode,sampleConsole=consoleMode){
  return bucket().replace('suppression=1 unknown=',`suppression=1 console=${consoleMode} console_suppressed=3 console_preserved=4 unknown=`)
    .replace('daily_samples suppression=',`daily_samples console=${sampleConsole} suppression=`);
}
const consoleModes=summarize(['daily_stages ready',bucket(),bucket(),
  'day_trace_policy enabled=1 console=1 clean_boundary=1',consoleBucket(1),consoleBucket(1,0),
  'day_trace_policy enabled=1 console=0 clean_boundary=1',bucket()].join('\n'),{names});
assert.deepEqual(consoleModes.epochs.map(e=>[e.mode.suppression,e.mode.console]),[[1,0],[1,1],[1,0]]);
assert.equal(consoleModes.epochs[1].perSettlement.samples,2);
assert.equal(consoleModes.epochs[1].records[1].sampleRejected,'sample-mode-mismatch');
assert.equal(consoleModes.epochs[1].records[0].counters.console_suppressed,3);
assert.equal(consoleModes.epochs[2].perSettlement.samples,2,'Legacy missing console tags mean console=0');
const consoleTagged=summarize(['daily_stages ready',bucket(),bucket(),consoleBucket(1),consoleBucket(1)].join('\n'),{names});
assert.deepEqual(consoleTagged.epochs.map(e=>[e.mode.console,e.aggregate.reports]),[[0,1],[1,1]],'Fine console tag creates conservative separate epoch');
console.log(JSON.stringify({status:'PASS',scope:'mode epochs, startup/replay guards, exact sample quantiles, absent/dropped samples, generated phase names'}));
