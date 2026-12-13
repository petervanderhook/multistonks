// Source-only union of reviewed availability and already enrolled private fields.
// Does not run native code or grant a family/day invocation permission.
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict'),crypto=require('node:crypto'),cp=require('node:child_process');
const here=__dirname,sha=b=>crypto.createHash('sha256').update(b).digest('hex');
function validate(){
 let checks=0;const ok=(b,m)=>{assert(b,m);++checks;};
 const read=n=>fs.readFileSync(path.join(here,n));
 // Reuse the native-byte verifiers, not fixture copies or metadata labels.
 for(const [file,args]of [['check-native-field-context.cjs',[]],['check-native-global-average-probe.cjs',[]],['check-native-short-costs-probe.cjs',[]],['check-native-self-debt-probe.cjs',[]],['generate-native-day-availability-role-supplement.cjs',['--check']]]){
  const result=cp.execFileSync(process.execPath,[path.join(here,file),...args],{encoding:'utf8',cwd:path.resolve(here,'../../..'),maxBuffer:1024*1024});ok(/PASS/.test(result),'paired native verifier '+file);
 }
 const pins=read('native-field-context-pins.inc').toString(),section=pins.slice(pins.indexOf('constexpr FieldDescription Fields[]'),pins.indexOf('struct SourceRoute'));
 const broker=[...section.matchAll(/\{"([^"]+)",(0x[0-9a-f]+),(0x[0-9a-f]+)\}/g)].map((m,i)=>({name:m[1],receiver:i<6?'Global':'Self',scope:'ActorPrivate',metadata:{gog:m[2],steam:m[3]},source:'native-field-context-pins.inc',sourceClosure:['AverageRead','AverageRead','ShortCostsReset','ShortCostsReset','DebtDisplay','DebtDisplay','DebtDisplay','DebtDisplay','DebtDisplay'][i]}));
 ok(broker.length===9,'exact nine enrolled source fields');
 ok(broker.map(f=>f.name).join(',')==='company_rashod,company_ac_bought_number,company_short_costs,company_short,dolg,loans,dooolg,dlg,all_dolg','fixed enrolled source catalogue');
 const availabilityBytes=read('native-day-availability-role-supplement.json'),availability=JSON.parse(availabilityBytes);
 const facts=[...broker,...availability.facts.map(f=>({name:f.name,receiver:f.receiver,scope:f.scope,metadata:Object.fromEntries(f.evidence.map(e=>[e.edition,e.nativeFieldIdLocation])),source:'native-day-availability-role-supplement.json',purpose:f.purpose}))];
 const identities=new Set();for(const f of facts){ok(!identities.has(f.receiver+':'+f.name),'distinct receiver/name');identities.add(f.receiver+':'+f.name);ok(['ActorPrivate','TransientUI'].includes(f.scope),'local actor DATA/cache only');}
 return {facts,checks,brokerSha256:sha(read('native-field-context-pins.inc')),availabilitySha256:sha(availabilityBytes)};
}
module.exports={validate};
if(require.main===module){const r=validate();console.log(r.checks+' source-union checks plus five paired native verifiers PASS; no native calls');}
