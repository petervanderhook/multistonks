// Paired original source plus actual prototype composition, no engine calls.
const fs=require('fs'),path=require('path'),cp=require('child_process'),assert=require('assert/strict');
cp.execFileSync(process.execPath,[path.join(__dirname,'build/personal/audit-retired-cpi.cjs')],{stdio:'pipe'});
const proof=JSON.parse(fs.readFileSync(path.join(__dirname,'build/personal/retired-cpi-proof.json'),'utf8'));
const cpp=fs.readFileSync(path.join(__dirname,'native-retired-world-cpi.cpp'),'utf8'),hpp=fs.readFileSync(path.join(__dirname,'native-retired-world-cpi.hpp'),'utf8');let checks=proof.checks;
const ck=(v,label)=>{assert(v,label);++checks;};
const pins=[...cpp.matchAll(/\{"([^"]+)",0x([0-9a-f]+),0x([0-9a-f]+),0x([0-9a-f]+),"([0-9a-f]{64})","([0-9a-f]{64})"\}/g)];ck(pins.length===5,'fixed five complete family pins');
for(const edition of proof.proof)for(const pin of pins){const row=edition.nonannualFamily.find(f=>f.name==='gml_Script_'+pin[1]);ck(row&&row.start===parseInt(pin[edition.edition==='GOG'?2:3],16)&&row.length===parseInt(pin[4],16)&&row.sha256===pin[edition.edition==='GOG'?5:6],'actual whole body matches production pin');}
for(const steam of [false,true]){const b=fs.readFileSync(steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.resolve(__dirname,'../build/smoke-gog/STONKS-9800.exe')),pe=b.readUInt32LE(60),h=pe+24+b.readUInt16LE(pe+20),sections=[];for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=h+i*40;sections.push({r:b.readUInt32LE(p+12),o:b.readUInt32LE(p+20),n:b.readUInt32LE(p+16)});}const delta=steam?0x31d90:0;
 for(const [rva,hex]of [[0x19752d5,'450f57c0'],[0x197543d,'41bc0d000000'],[0x1975508,'41bc0d000000'],[0x197590e,'448965cc'],[0x197591e,'f2440f1145c0'],[0x19761dd,'488b4550448920'],[0x19761eb,'49c70600000000']]){const at=rva+delta,s=sections.find(s=>at>=s.r&&at<s.r+s.n);ck(s&&b.subarray(s.o+at-s.r,s.o+at-s.r+hex.length/2).toString('hex')===hex,'paired native BOOL13/zero output producer '+at.toString(16));}
}
const run=cpp.slice(cpp.indexOf('Result NativeRetiredWorldCpi::RunDay('),cpp.indexOf('bool NativeRetiredWorldCpi::CanShutdown'));
ck(run.indexOf('if(!detail::NonAnnualMonth(day))')<run.indexOf('s.PinFunctions()'),'annual branch refused before engine/native lookup or invocation');
ck((run.match(/s\.functions\[0\]\(actual,actual,output,1,args\)/g)||[]).length===1,'exact original core invoked once with real controller/date argc1');
ck(run.includes('RValue input(day.nativeDate),output;RValue* args[]{&input}'),'actual canonical date passed, no missing undefined fallback');
ck(run.indexOf('s.days.Begin(*s.retirement,day)')<run.indexOf('s.functions[0]('),'ordered retirement day lease precedes native invocation');
ck(run.includes('Need(&returned==&output&&detail::ValidNonAnnualResult(')&&cpp.includes('nativeKind==static_cast<unsigned>(YYTK::VALUE_BOOL)&&payloadBits==0'),'native output same reference plus source-proved BOOLfalse, not initial UNDEFINED');
ck(run.includes('Need(s.Private(afterControl)==privateBefore)')&&run.includes('s.Date(afterControl,day)'),'private/timer and canonical date readback before completion');
ck(cpp.includes('if(i==5)Need(value.m_Kind==VALUE_REAL&&std::isfinite(value.m_Real))'),'actual idle field existing finite REAL avoids ensure reset branch');
ck(cpp.includes('Numeric(Global("totalbankrupt"))==1')&&cpp.includes('Numeric(Member(key,"onlyload"))<0'),'only already-lost loaded native controller allowed');
ck(cpp.indexOf('instance_exists",{key}')<cpp.indexOf('GetBuiltin("id",actual'),'native lifetime checked before actual pointer read');
ck(cpp.includes('s.Current();s.PinFunctions();')&&run.includes('s.Current();const auto afterControl'),'immutable retirement binding checked before/post native');
for(const text of ['variable_global_set','variable_instance_set','SetBuiltin','MmCreateHook','GetInstanceObject','gostart','event_user','CallGameScriptEx','WriteFile(','DeleteFile('])ck(!cpp.includes(text),'no unrelated native mutation/ownership shortcut '+text);
for(const text of ['completeWorldContinuation=false','replacementGranted=false','retiredActorResumed=false','restartReplayComplete=false','explicitOptIn=false'])ck(hpp.includes(text),'scope/authority remains explicit '+text);
ck(hpp.includes('if(!days.Active()||days.Faulted())return Code::WrongOrder;')&&hpp.includes('catch(...){return days.Finish(false);}'),'no retry/original outside exact ordered lease');
ck(cpp.includes('if(!verified||faulted_){faulted_=true;return Code::Faulted;}'),'unknown native effects terminal without rollback/retry');
console.log(checks+' paired retired-world CPI source/scope/once guards PASS; no native execution');
