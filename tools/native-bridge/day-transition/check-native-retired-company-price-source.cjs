// Read-only paired ORIGINAL proof. Reports are ignored local diagnostics.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const inv=require('../actor-initialization/build/question-families-inventory.json');
const cpp=fs.readFileSync(path.join(__dirname,'native-retired-company-price.cpp'),'utf8'),hpp=fs.readFileSync(path.join(__dirname,'native-retired-company-price.hpp'),'utf8');
let checks=0;const eq=(a,b,label)=>{assert.deepEqual(a,b,label);++checks;},ck=(a,label)=>eq(!!a,true,label);
const pins=[...cpp.matchAll(/\{"([^"]+)",0x([0-9a-f]+),0x([0-9a-f]+),0x([0-9a-f]+),"([0-9a-f]{64})","([0-9a-f]{64})"\}/g)];eq(pins.length,5,'entire named native closure has five full-body pins');
const edges={stockprice_daily_tick:['stockprice_from_state','stockprice_hype_sync'],stockprice_from_state:['stockprice_raw_with_hype'],stockprice_raw_with_hype:['smooth_to_one'],stockprice_hype_sync:[],smooth_to_one:[]};
const allowedFields={stockprice_daily_tick:['company_stockprice'],stockprice_from_state:['company_hype'],stockprice_raw_with_hype:['rynochek','trend','company_field','is_real','is_nan','is_infinity','floor','company_price','sector_commodity_koef'],stockprice_hype_sync:['player_compnumber','company_hype','instance_exists','hype_seen_comp','is_array','hype_seen_val'],smooth_to_one:[]};
const proof=[];
for(const entry of inv){const steam=entry.edition==='Steam',file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.resolve(__dirname,'../build/smoke-gog/STONKS-9800.exe');
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),h=pe+24+b.readUInt16LE(pe+20),sections=[];for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=h+i*40;sections.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),o:b.readUInt32LE(p+20),n:b.readUInt32LE(p+16)});}
 const off=r=>{const s=sections.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n),sha=x=>crypto.createHash('sha256').update(x).digest('hex');
 const text=sections.find(s=>s.name==='.text');eq(sha(raw(text.r,text.n)),steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159','complete pinned original .text');
 const names=new Map(entry.routines.map(r=>[r.start,r.name]));const str=r=>{const p=off(r),e=b.indexOf(0,p);assert(e>=p&&e-p<256);return b.toString('ascii',p,e);};
 const fieldAt=r=>{eq(raw(r,1)[0],0x8b,'actual field instruction');const meta=r+6+b.readInt32LE(off(r)+2);return str(Number(b.readBigUInt64LE(off(meta-8)))-0x140000000);};
 const call=r=>{eq(raw(r,1)[0],0xe8,'actual direct call opcode');return r+5+b.readInt32LE(off(r)+1);};
 const family=[];for(const p of pins){const short=p[1],f=entry.routines.find(f=>f.name==='gml_Script_'+short);ck(f,'actual native registration');eq(f.start,parseInt(p[steam?3:2],16),'exact entry');eq(f.end-f.start,parseInt(p[4],16),'complete original function extent');eq(sha(raw(f.start,f.end-f.start)),p[steam?6:5],'whole function hash');
  const fields=[],calls=[];for(let r=f.start;r<f.end-7;r++){const o=off(r);if(b[o]===0xe8){const t=r+5+b.readInt32LE(o+1);if(names.has(t))calls.push({rva:r,target:t,name:names.get(t)});}if(b[o]===0x8b&&[5,0x15].includes(b[o+1]))try{const m=r+6+b.readInt32LE(o+2),name=str(Number(b.readBigUInt64LE(off(m-8)))-0x140000000);if(/^[A-Za-z_][A-Za-z0-9_]*$/.test(name))fields.push({rva:r,name});}catch{}}
  eq(calls.map(c=>c.name),edges[short].map(n=>'gml_Script_'+n),'exact named callee closure; no private/RNG/PR scripts');eq([...new Set(fields.map(f=>f.name))],allowedFields[short],'all fixed metadata references in body');family.push({...f,sha256:p[steam?6:5],fields,calls});}
 const delta=steam?0x31d90:0,at=r=>r+delta;
 eq(call(steam?0x1ca3783:0x1c705fa),parseInt(pins[0][steam?3:2],16),'actual native company-loop edge');eq(raw(steam?0x1ca3765:0x1c705dc,6).toString('hex'),'41b901000000','native company loop uses exactly one slot argument');
 eq(fieldAt(at(0x19285d4)),'company_stockprice','native wrapper target field');eq(call(at(0x19285de)),steam?0x230b800:0x22db0f0,'native array setter');
 for(const rva of [0x1927c2e,0x1927e64,0x1927ee4])ck(['hype_seen_comp','hype_seen_val'].includes(fieldAt(at(rva))),'only derived controller cache writes');
 eq(raw(at(0x1927c15),10).toString('hex'),'48b83e00000000000001','actual fixed controller REF62 target');
 eq(raw(at(0x1927aeb),10).toString('hex'),'48b83e00000000000001','actual instance_exists REF62 preflight');
 // Native sector index clamps to [0,7] before the sector coefficient read.
 const clamp=at(0x1927299);eq(raw(clamp,4).toString('hex'),'f20f1015','native clamp upper constant load');const actualUpper=clamp+8+b.readInt32LE(off(clamp)+4);eq(b.readDoubleLE(off(actualUpper)),7,'source sector array uses indices at most7');
 // Native company_price has an actual setter BEFORE wrapper; we do not
 // pretend recomputing this last price completes those upstream phases.
 const upstream=steam?0x1ca3631:0x1c704a8;eq(fieldAt(upstream),'company_price','upstream actual company price field');eq(call(upstream+14),steam?0x230b800:0x22db0f0,'upstream actual company price write');
 proof.push({edition:entry.edition,textSha256:sha(raw(text.r,text.n)),family,companyLoopCall:steam?0x1ca3783:0x1c705fa,upstreamPriceWrite:upstream+14,partialFamilyOnly:true});
}
const run=cpp.slice(cpp.indexOf('Result NativeRetiredCompanyPrice::RunIssuer'),cpp.indexOf('bool NativeRetiredCompanyPrice::CanShutdown'));
eq((run.match(/s\.original\(actual,actual,output,1,args\)/g)||[]).length,1,'one original invocation with actual native Self');
ck(run.includes('s.Clock(key)==lease.day.afterAssets')&&run.includes('s.Clock(control)==lease.day.afterAssets'),'before/post exact active old-global/new-Self calendar');
ck(cpp.includes('gameplay::FreshWorldIssuer(r->world,i.slot,i.generation)==i.id')&&cpp.includes('out.arrays[5][i.slot]'),'issuer derived from owned registry and actual native generation, never client slot boolean');
ck(run.includes('s.Private(control)==privateBefore')&&run.includes('before.scalars==after.scalars')&&run.includes('before.arrays[i]==after.arrays[i]')&&run.includes('detail::PriceOnlyChange'),'private sentinels/dependencies/nonselected prices verified unchanged');
ck(run.includes('before.seenComp==after.seenComp&&before.seenValue==after.seenValue')&&run.includes('after.seenValue==after.arrays[0][found->slot]'),'only original selected-company cache update allowed');
for(const forbidden of ['variable_global_set','variable_instance_set','SetBuiltin(','MmCreateHook','event_perform','gostart','WriteFile(','DeleteFile(','CallGameScriptEx'])ck(!cpp.includes(forbidden),'no unrelated mutation/hook '+forbidden);
for(const token of ['completeCompanyDay=false','completeWorldContinuation=false','retiredActorResumed=false','replacementGranted=false','restartReplayComplete=false','explicitOptIn=false'])ck(hpp.includes(token),'no completion/authority claim '+token);
const dir=path.join(__dirname,'build/retired-company-price');fs.mkdirSync(dir,{recursive:true});fs.writeFileSync(path.join(dir,'native-proof.json'),JSON.stringify({checks,proof},null,2)+'\n');console.log(checks+' paired original price closure/caller/input/write/scope checks PASS; no native execution');
