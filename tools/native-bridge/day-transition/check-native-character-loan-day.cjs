// Original-source and integration-boundary proof only; no native calls.
// Month closing is deliberately unsupported: its achievements can write
// process progress / Steam or GOG awards and need per-player receipt routing.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const root=path.resolve(__dirname,'..'),cpp=fs.readFileSync(path.join(__dirname,'native-character-loan-day.cpp'),'utf8'),hpp=fs.readFileSync(path.join(__dirname,'native-character-loan-day.hpp'),'utf8');
const files={GOG:path.join(root,'.local/original-assets/gog-0.11.0.3/STONKS-9800.exe'),Steam:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe'};
for(let i=2;i<process.argv.length;i+=2){const name=process.argv[i].toLowerCase()==='--gog'?'GOG':process.argv[i].toLowerCase()==='--steam'?'Steam':null;assert(name&&process.argv[i+1],'Use --gog EXE --steam EXE');files[name]=process.argv[i+1];}
const specs=[['loan_daily_tick',0xc6b9a0,0xc7ca70,3549],['loan_reconcile',0xc72530,0xc83600,4082],['bonds_today',0x3d83c0,0x3da930,690],['bonds_day_of',0x3d80f0,0x3da660,710],['bonds_days_from_civil',0x3d5e40,0x3d83b0,3862],['bonds_civil_from_days',0x3d6d60,0x3d92d0,5006],['bonds_num',0x3d8680,0x3dabf0,1134],['is_finite_real',0xbf3ad0,0xc02fb0,686],['loan_month_key',0xc60590,0xc71660,1048],['loan_accrue',0xc62f70,0xc74040,1257],['loan_days_in_month',0xc609b0,0xc71a80,2385],['loan_sync_dolg',0xc66660,0xc77730,1392]];
const sha=b=>crypto.createHash('sha256').update(b).digest('hex'),editions=[];
for(const steam of [false,true]){
 const edition=steam?'Steam':'GOG',b=fs.readFileSync(files[edition]),pe=b.readUInt32LE(60),optional=pe+24,table=optional+b.readUInt16LE(pe+20),sections=[];
 assert.equal(b.readUInt16LE(pe+4),0x8664);assert.equal(b.readUInt16LE(optional),0x20b);assert.equal(b.readBigUInt64LE(optional+24),0x140000000n);
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const q=table+40*i;sections.push({name:b.toString('ascii',q,q+8).replace(/\0/g,''),r:b.readUInt32LE(q+12),o:b.readUInt32LE(q+20),n:b.readUInt32LE(q+16)});}
 const raw=(r,n)=>{const s=sections.find(s=>r>=s.r&&r+n<=s.r+s.n);assert(s,'original file-backed span');return b.subarray(s.o+r-s.r,s.o+r-s.r+n);},text=sections.find(s=>s.name==='.text');
 assert.equal(sha(raw(text.r,text.n)),steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159');
 const pdata=sections.find(s=>s.name==='.pdata'),functions=new Map();for(let q=pdata.o;q<pdata.o+pdata.n;q+=12)functions.set(b.readUInt32LE(q),b.readUInt32LE(q+4));
 const pins=specs.map(([name,gog,steamRva,size])=>{
  const row=cpp.match(new RegExp(`\\{"${name}",(0x[0-9a-f]+),(0x[0-9a-f]+),(\\d+),(\\d+),"([0-9a-f]{64})","([0-9a-f]{64})"\\}`));assert(row,'tracked complete native '+name);
  assert.deepEqual(row.slice(1,5).map(Number),[gog,steamRva,size,size]);const r=steam?steamRva:gog;assert.equal(functions.get(r),r+size,'entire pdata function');
  assert.equal(sha(raw(r,size)),row[steam?6:5],name+' original full-body hash');return {name,rva:r,bytes:size,sha256:row[steam?6:5]};
 });
 const loan=r=>r+(steam?0x110d0:0),bond=r=>r+(steam?0x2570:0),bytes=(r,hex)=>assert.equal(raw(r,hex.length/2).toString('hex'),hex),call=(r,target)=>{bytes(r,'e8');assert.equal(r+5+raw(r+1,4).readInt32LE(),target);};
 // Full routine entry is void/UNDEFINED; actual Self/Other/Result ABI retained.
 bytes(loan(0xc6bafb),'c7470c05000000');
 call(loan(0xc6bb1f),loan(0xc72530));call(loan(0xc6bb6f),bond(0x3d83c0));
 // Actual per-iteration key is compared with cached current close key. Equal
 // keys jump OVER the entire month-close call to row accrual. One consecutive
 // day in the same month plus matching close key keeps that equality true.
 call(loan(0xc6c090),loan(0xc60590));bytes(loan(0xc6c105),'488bd3488d4dd0');
 call(loan(0xc6c10c),steam?0x23205c0:0x22efeb0);bytes(loan(0xc6c111),'85c00f84');
 assert.equal(loan(0xc6c113)+6+raw(loan(0xc6c115),4).readInt32LE(),loan(0xc6c246));
 call(loan(0xc6c215),loan(0xc69a90));assert(loan(0xc6c215)<loan(0xc6c246));
 call(loan(0xc6c46c),loan(0xc62f70));call(loan(0xc6c55a),loan(0xc66660));
 // Reconcile adds legacy debt ONLY on a strictly positive deficit above its
 // positive epsilon. Exact sum equality in the owner excludes this route.
 bytes(loan(0xc72c89),'410f9fc6');bytes(loan(0xc72cca),'4584f60f84');
 assert.equal(loan(0xc72ccd)+6+raw(loan(0xc72ccf),4).readInt32LE(),loan(0xc72dc6));
 call(loan(0xc72dbc),loan(0xc67b10));
 const epsilonLoad=loan(0xc72c55);bytes(epsilonLoad,'f20f1035');const epsilon=raw(epsilonLoad+8+raw(epsilonLoad+4,4).readInt32LE(),8).readDoubleLE();assert(Number.isFinite(epsilon)&&epsilon>0);
 // Document the excluded effect edge, never omit it from the scope report.
 call(loan(0xc6b53b),steam?0x33c8c0:0x339d30);
 editions.push({edition,pins,excludedMonthCloseCall:loan(0xc6c215),equalMonthSkipTarget:loan(0xc6c246),excludedAchievementCall:loan(0xc6b53b)});
}
const need=(s,t,label)=>assert(t.every(x=>s.includes(x)),label),between=(s,a,z)=>{const i=s.indexOf(a),j=s.indexOf(z,i+a.length);assert(i>=0&&j>i);return s.slice(i,j);};
const run=between(cpp,'Result NativeCharacterLoanDay::RunNextDay(','bool NativeCharacterLoanDay::CanShutdown(');
need(run,['token.previous==s.last','token.current.sequence==token.previous.sequence+1','token.current.economicRevision>token.previous.economicRevision','token.current.unixDay==token.previous.unixDay+1','token.current.year==token.previous.year&&token.current.month==token.previous.month','Code::UnsupportedMonth','Field::AccrualDay)])==token.previous.unixDay','Field::CloseMonthKey)])==MonthKey(token.current)','s.Consistent(out.before)'],'trusted consecutive same-month native input gate');
assert(run.indexOf('Code::UnsupportedMonth')<run.indexOf('original(actual,actual,result,0,nullptr)'));
assert.equal((run.match(/original\(actual,actual,result,0,nullptr\)/g)||[]).length,1,'one fixed native invocation site');
assert(run.indexOf('out.attempted=true')<run.indexOf('original(actual,actual,result,0,nullptr)'));
need(run,['s.completed&&token==*s.completed','out.after=out.before','Code::Duplicate','if(out.attempted)s.failed=true','s.last=token.current;s.completed=token'],'exact successful replay has no native call; partial native failure cannot retry');
need(cpp,['GetCurrentThreadId()!=s.thread','engine->GetGlobalInstance(&observed)','0x359e980u:0x355a900u','0x359e870u:0x355a7f0u','0x2be3c50:0x2bab510','type.ToInt64()==control.ToInt64()','Call("instance_number",{control}).ToDouble()==1','script->m_Functions->m_ScriptFunction)==code','debt+=Numeric(loan[L(LoanField::Principal)])+Numeric(loan[L(LoanField::Accrued)])'],'genuine exact native identity, SDK qualified code and recovery exclusion');
need(hpp,['partialFamily=true,wholePrivateDay=false,wholeActorReady=false,financialReady=false,worldContinuation=false','bool explicitOptIn=false','struct DayToken {GenerationIdentity owner;HostDay previous,current;'],'partial family and explicit trusted POD source');
for(const forbidden of ['variable_global_set','variable_instance_set','CallGameScript','MmCreateHook','"gml_Object_o_control_Other_10"','loan_close_month('])assert(!cpp.includes(forbidden),'no uncontrolled dispatcher/write path '+forbidden);
const report={sourceOnly:true,nativeExecution:false,wholePrivateDay:false,financialReady:false,scope:'Exactly one consecutive same-month native loan accrual; month close, achievements/progress writes, arbitrary migration, complete daily settlement and actor admission remain unsupported.',editions};
fs.mkdirSync(path.join(__dirname,'build'),{recursive:true});fs.writeFileSync(path.join(__dirname,'build/native-character-loan-day-source.json'),JSON.stringify(report,null,2)+'\n');
console.log('Paired original loan-day source and same-month effect boundary passed; no native execution');
