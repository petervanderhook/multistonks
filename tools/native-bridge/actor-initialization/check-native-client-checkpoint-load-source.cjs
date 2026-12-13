// Paired native entry and after_save_load emitter proof; no process/game IO.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
let checks=0;const proof=[];const eq=(a,b,label)=>{assert.deepEqual(a,b,label);checks++;};
for(const steam of [false,true]){
 const file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.resolve(__dirname,'../build/smoke-gog/STONKS-9800.exe');
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),sh=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=sh+i*40;sections.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20)});}
 const off=r=>{const s=sections.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n).toString('hex');
 const str=r=>{const p=off(r),end=b.indexOf(0,p);assert(end>=p&&end-p<200);return b.toString('ascii',p,end);},sha=x=>crypto.createHash('sha256').update(x).digest('hex');
 const text=sections.find(s=>s.name==='.text'),pdata=sections.find(s=>s.name==='.pdata');eq(sha(b.subarray(text.o,text.o+text.n)),steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159','exact pinned original .text');
 const bytes=(r,hex,label)=>eq(raw(r,hex.length/2),hex,label),call=(r,target)=>{eq(b[off(r)],0xe8,'direct native call');eq(r+5+b.readInt32LE(off(r)+1),target,'exact native callee');};
 const fn=r=>{for(let p=pdata.o;p<pdata.o+pdata.n;p+=12)if(b.readUInt32LE(p)===r)return {start:r,end:b.readUInt32LE(p+4)};throw Error('entry missing');};
 function name(r){const f=fn(r);for(let at=r;at<Math.min(f.end,r+1024)-7;at++){const p=off(at);if((b[p]===0x48||b[p]===0x4c)&&b[p+1]===0x8d&&(b[p+2]&0xc7)===5)try{const name=str(at+7+b.readInt32LE(p+3));if(name.startsWith('gml_'))return name;}catch{}}throw Error('native routine name');}
 const delta=steam?0xd5e0:0,load=0x971820+delta,script=0x976400+delta,mods=steam?0x9dc770:0x9ce220;
 eq(name(load),'gml_Script_loadgame','actual guarded native load entry');eq(fn(load).end-load,0xa14,'complete loadgame extent');
 const loadHash=sha(b.subarray(off(load),off(load)+0xa14));eq(loadHash,steam?'e42cac0709331667606175e013e562ff616f0eb2347468151825044c0315330a':'644c89744a6ce227c00d8fbc1485952c43c26c8421a4003be38161e219e5cc5e','existing native load guard body');
 eq(name(script),'gml_Script_load_script','actual async decoded-world application');eq(name(mods),'gml_Script_mods_call_event','whole original callback dispatcher');
 call(steam?0x1fd2913:0x1fa1093,script);
 // Static public literal-to-RValue singleton construction. No save values or
 // running engine pointers are read. Both actual emitter branches must pin.
 const literals=new Map();for(let p=text.o+7;p<text.o+text.n-7;++p)if(b[p]===0x48&&b[p+1]===0x8d&&b[p+2]===0x0d&&b[p-7]===0x48&&b[p-6]===0x8d&&b[p-5]===0x15){const r=text.r+p-text.o;try{literals.set(r+7+b.readInt32LE(p+3),str(r+b.readInt32LE(p-4)));}catch{}}
 const sites=steam?[[0x99bb9d,0x99bc1b,0x99bbbb,0x99bbd9,0x99bc00],[0x99bc9c,0x99bd17,0x99bcba,0x99bcd8,0x99bcff]]:[[0x98e28d,0x98e30b,0x98e2ab,0x98e2c9,0x98e2f0],[0x98e38c,0x98e407,0x98e3aa,0x98e3c8,0x98e3ef]];
 const returns=[];for(const [r,invoke,arg1,arg2,argc] of sites){bytes(r,'488d15','actual event string argument');const target=r+7+b.readInt32LE(off(r)+3);eq(literals.get(target),'after_save_load','actual native load-complete callback name');call(invoke,mods);returns.push(invoke+5);
  bytes(argc,'41b903000000','native callback argc3');for(const at of [arg1,arg2]){bytes(at,'488d15','fixed native missing-argument operand');const undef=at+7+b.readInt32LE(off(at)+3);eq(b.readUInt32LE(off(undef)+12),5,'args1/2 are UNDEFINED, never a controller');}}
 for(const invoke of sites.map(s=>s[1])){bytes(invoke-7,steam?'488b8da02c0000':'488b8d602c0000','Mods Self is live native context slot');bytes(invoke-14,steam?'488b95a82c0000':'488b95682c0000','Mods Other is separate native context slot');}
 proof.push({edition:steam?'Steam':'GOG',loadEntry:load,loadHash,loadScript:script,loadScriptSha256:sha(b.subarray(off(script),off(fn(script).end))),modsEntry:mods,afterSaveLoadCallerReturns:returns,loadScriptOther72Return:steam?0x1fd2918:0x1fa1098,nativeInvoked:false,normalOriginalReturnStillRequired:true});
}
const source=fs.readFileSync(path.join(__dirname,'native-client-checkpoint-load.cpp'),'utf8'),header=fs.readFileSync(path.join(__dirname,'native-client-checkpoint-load.hpp'),'utf8');
for(const name of ['variable_global_set','variable_instance_set','script_execute','CallGameScript','loadgame"','onlyload"','stonks_mp_native_after_save_load_seq','stonks_mp_native_world_ready'])eq(source.includes(name),false,'read-only adapter has no setter/load/replay/ready-global shortcut');
for(const required of ['clientcheckpointstore::ValidateObservation(history)','cc::ScalarNames','cc::ArrayNames','std::bit_cast<std::uint64_t>(Numeric(value))','cc::Fingerprint(out.fields)','SameTicket(ticket,history.frontier.character.localCreation)','Code::CrossSessionUnavailable','history.pendingRow.relativeMainPath'])eq(source.includes(required),true,'actual adapter reuses fixed typed source and exact owner/path checks');
eq(header.includes('nativeSaveCorrespondence=false,crashRecoveryComplete=false'),true,'financial-only evidence cannot promote save recovery');
eq(source.includes('v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64'),true,'financial numeric reader excludes BOOL/REF/coercion');
for(const required of ['actual.sourceContext!=source.context','actual.sourcePrivateRawFingerprint!=source.privateReadback.fingerprint','SerializedFingerprint(actual.serializedExpected)','transient.expectedAvailable','transient.serialized','Code::CanonicalFinancialMatched','!postWarmupAttempted_','ObservationStage::PostWarmup','postWarmupAttempted_=true'])eq(source.includes(required),true,'explicit canonical/rawbinding/transient and single warmup prerequisite');
eq(source.includes('canonical_?CompareCanonical(*canonical_,actual,result_,restored_.get()):Compare(expected_,actual,result_)'),true,'strict default comparison remains separate');
for(const required of ['ObservationStage::WalletHandoff','postWarmupMatched_&&!walletHandoffAttempted_','walletHandoffAttempted_=true','Code::WalletHandoffMatched','Code::WalletHandoffMismatch','sequence_.ObserveWalletHandoff(lease,actual,slot,*after,readback)'])eq(source.includes(required),true,'fresh one-shot post-warmup wallet handoff prerequisite');
const output=path.join(__dirname,'build/native-client-checkpoint-load-proof.json');fs.mkdirSync(path.dirname(output),{recursive:true});fs.writeFileSync(output,JSON.stringify({checks,proof},null,2)+'\n');console.log(checks+' paired native load/callback and strict read-only adapter guards PASS');
