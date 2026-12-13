// Read-only original-PE proof for the partial financial descriptors. No game,
// save file or process calls. Generated evidence remains under ignored build/.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const files={GOG:'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe',Steam:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe'};
for(let i=2;i<process.argv.length;i+=2){const k=process.argv[i].replace(/^--/,'');assert(k in files&&process.argv[i+1],'Use --GOG EXE --Steam EXE');files[k]=process.argv[i+1];}
const fields=['loans','bonds','deposit','depositdays','depositprocent','deposit_rate','bankprocentvzyal','loan_accr_day','loan_close_key','loan_mpaid','loan_mint','bankprocent','bank_rate_base','bonds_mkt_ema'];
const savedGog=[0x1bcf54f,0x1bcf52e,0x1bcddd3,0x1bcde78,0x1bcde99,0x1bcdeba,0x1bce298,0x1bce2b9,0x1bce2da,0x1bce2fb,0x1bce31c,0x1bce214,0x1bcdedb,0x1bcdefc];
const savedSteam=[0x1c026e1,0x1c026c0,0x1c00f4d,0x1c00ff2,0x1c01013,0x1c01034,0x1c01412,0x1c01433,0x1c01454,0x1c01475,0x1c01496,0x1c0138e,0x1c01055,0x1c01076];
const profiles=[
 {edition:'GOG',hash:'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',saved:savedGog,
  loan:0xc6f6e0,bond:0x3e0f00,array:[0xc6fab1,0x3e1414],struct:[0xc70155,0x3e17fc],
  loanRefs:[0xc701f0,0xc7048a,0xc706d3,0xc70cb3,0xc70da3,0xc70eb4,0xc7107c,0xc71244,0xc71330,0xc7153d,0xc71a93],
  bondRefs:[0x3e18ca,0x3e1b01,0x3e1e2a,0x3e2262,0x3e2383,0x3e24fa,0x3e25e4],
  gostart:0x869330,callback:0x86d5e3,save:0x86d687,alarm:0x1be97a0,refresh:0x1beb0b1,savings:0x1beb79c,
  debtCall:0x869ec9,depositOpen:0x5b5490,savingsBody:0x5abc20,syncDebt:0xc66660,assign:0xfcf10,add:0x248010,addOpcode:0x248075,
  depositRateRef:0x5b5535,depositRateCall:0x5b5643,depositRateStore:0x5b564e,debtParts:[0xc66910,0xc6698d],debtAdds:[0xc669dd,0xc669eb]},
 {edition:'Steam',hash:'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',saved:savedSteam,
  loan:0xc807b0,bond:0x3e3470,array:[0xc80b81,0x3e3984],struct:[0xc81225,0x3e3d6c],
  loanRefs:[0xc812c0,0xc8155a,0xc817a3,0xc81d83,0xc81e73,0xc81f84,0xc8214c,0xc82314,0xc82400,0xc8260d,0xc82b63],
  bondRefs:[0x3e3e3a,0x3e4071,0x3e439a,0x3e47d2,0x3e48f3,0x3e4a6a,0x3e4b54],
  gostart:0x876910,callback:0x87abc3,save:0x87ac67,alarm:0x1c1c940,refresh:0x1c1e251,savings:0x1c1e93c,
  debtCall:0x8774a9,depositOpen:0x5b89b0,savingsBody:0x5af140,syncDebt:0xc77730,assign:0xffa90,add:0x24aba0,addOpcode:0x24ac05,
  depositRateRef:0x5b8a55,depositRateCall:0x5b8b63,depositRateStore:0x5b8b6e,debtParts:[0xc779e0,0xc77a5d],debtAdds:[0xc77aad,0xc77abb]}
];
function inspect(p){
 const b=fs.readFileSync(files[p.edition]),pe=b.readUInt32LE(60),first=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const a=first+i*40;sections.push({name:b.toString('ascii',a,a+8).replace(/\0/g,''),rva:b.readUInt32LE(a+12),size:b.readUInt32LE(a+16),offset:b.readUInt32LE(a+20)});}
 const off=r=>{const s=sections.find(s=>r>=s.rva&&r<s.rva+s.size);assert(s,'Unmapped RVA');return s.offset+r-s.rva;};
 const raw=(r,n)=>b.subarray(off(r),off(r)+n).toString('hex');
 const str=r=>{const o=off(r),end=b.indexOf(0,o);assert(end>=o&&end-o<240,'Unbounded native name');return b.toString('ascii',o,end);};
 const text=sections.find(s=>s.name==='.text'),pdata=sections.find(s=>s.name==='.pdata');
 const hash=crypto.createHash('sha256').update(b.subarray(text.offset,text.offset+text.size)).digest('hex');assert.equal(hash,p.hash,'Pinned original .text');
 const functions=[];for(let i=pdata.offset;i<pdata.offset+pdata.size;i+=12)functions.push({start:b.readUInt32LE(i),end:b.readUInt32LE(i+4)});
 const fn=r=>{const f=functions.find(f=>r>=f.start&&r<f.end);assert(f,'Missing .pdata function');return f;};
 const leas=[],byTarget=new Map();
 for(let i=text.offset;i<text.offset+text.size-7;i++)if((b[i]===0x48||b[i]===0x4c)&&b[i+1]===0x8d&&(b[i+2]&0xc7)===5){const r=text.rva+i-text.offset,t=r+7+b.readInt32LE(i+3),v={r,target:t};leas.push(v);if(!byTarget.has(t))byTarget.set(t,[]);byTarget.get(t).push(v);}
 const nameCache=new Map();
 const name=f=>{if(nameCache.has(f.start))return nameCache.get(f.start);let result=null;for(const l of leas)if(l.r>=f.start&&l.r<Math.min(f.end,f.start+0x400)){try{const s=str(l.target);if(s.startsWith('gml_')){result=s;break;}}catch{}}nameCache.set(f.start,result);return result;};
 function fieldRef(r,expected){const o=off(r),prefix=b[o]>=0x40&&b[o]<=0x4f?1:0;assert.equal(b[o+prefix],0x8b);assert.equal(b[o+prefix+1]&0xc7,5);const n=6+prefix,metadata=r+n+b.readInt32LE(o+prefix+2);const actual=str(Number(b.readBigUInt64LE(off(metadata-8)))-0x140000000);if(expected)assert.equal(actual,expected,`Field at ${r.toString(16)}`);return {rva:r.toString(16),name:actual,bytes:raw(r,n)};}
 function call(r,expected){assert.equal(b[off(r)],0xe8);const target=r+5+b.readInt32LE(off(r)+1),actual=name(fn(target));if(expected)assert.equal(actual,expected,`CALL ${r.toString(16)}`);return {rva:r.toString(16),target:target.toString(16),name:actual,bytes:raw(r,5)};}
 function calls(body){const f=fn(body),out=[];for(let r=f.start;r<f.end-5;r++)if(b[off(r)]===0xe8){const t=r+5+b.readInt32LE(off(r)+1),g=functions.find(g=>g.start===t);if(g){const n=name(g);if(n)out.push(call(r));}}return out;}
 function refs(body,wanted){const f=fn(body),out=[],base=off(f.start);for(let r=f.start;r<f.end-7;r++){const o=base+r-f.start,pre=b[o]>=0x40&&b[o]<=0x4f?1:0;if(b[o+pre]!==0x8b||(b[o+pre+1]&0xc7)!==5)continue;try{const v=fieldRef(r);if(wanted.includes(v.name))out.push(v);}catch{}}return out;}
 const saved=fields.map((value,i)=>{const r=p.saved[i],l=leas.find(l=>l.r===r);assert(l,'Save field LEA');const init=(byTarget.get(l.target)||[]).find(v=>raw(v.r,3)==='488d0d'&&raw(v.r-7,3)==='488d15');assert(init,'Native string initializer');const literal=init.r+b.readInt32LE(off(init.r-7)+3);assert.equal(str(literal),value,'Save field static literal');return {name:value,rva:r.toString(16),bytes:raw(r,7),initializer:init.r.toString(16),literal:literal.toString(16)};});
 const loanKeys=['p','n','left','p0','r','ppaid','acc','iss','bills','od','inst'],bondKeys=['n','c','d','r','cost','pt','m'];
 assert.equal(name(fn(p.loan)),'gml_Script_loan_sanitize');assert.equal(name(fn(p.bond)),'gml_Script_bonds_sanitize');
 const types=p.array.map(r=>fieldRef(r,'is_array')).concat(p.struct.map(r=>fieldRef(r,'is_struct')));
 const loanMembers=p.loanRefs.map((r,i)=>fieldRef(r,loanKeys[i])),bondMembers=p.bondRefs.map((r,i)=>fieldRef(r,bondKeys[i]));
 const boundaries={callback:call(p.callback),save:call(p.save,'gml_Script_savegame'),debt:call(p.debtCall,'gml_Script_loan_add_debt'),alarmRefresh:call(p.refresh,'gml_Script_deposit_rates_refresh'),alarmSavings:call(p.savings,'gml_Script_savings_value')};
 assert.equal(fn(p.callback).start,p.gostart);assert(p.callback<p.save);assert.equal(fn(p.refresh).start,p.alarm);assert.equal(fn(p.savings).start,p.alarm);
 // A purchased deposit stores a quoted annual rate in deposit_rate, rather than
 // treating that field as the world's current bank quote. Pin the actual copy.
 const depositRate={field:fieldRef(p.depositRateRef,'deposit_rate'),quote:call(p.depositRateCall,'gml_Script_deposit_rate_annual'),store:call(p.depositRateStore)};
 assert.equal(parseInt(depositRate.store.target,16),p.assign);assert.equal(raw(p.depositRateStore-6,6),'488bd0488bce');
 const debtParts=p.debtParts.map((r,i)=>fieldRef(r,['p','acc'][i]));
 for(const r of p.debtAdds)assert.equal(parseInt(call(r).target,16),p.add);
 assert.equal(raw(p.addOpcode,4),'f20f5803','Native addition opcode ADDSD xmm0,[rbx]');
 const createRefs=refs(p.saved[0],fields),create=fn(p.saved[0]);
 const createValueUses=createRefs.map(ref=>{
  const r=parseInt(ref.rva,16),store=r+18;assert.equal(raw(store,3),'488985');const slot=b.readInt32LE(off(store)+3),uses=[];
  for(let q=create.start;q<create.end-7;q++){const o=off(q);if((b[o]===0x48||b[o]===0x4c)&&b[o+1]===0x8b&&(b[o+2]&0xc7)===0x85&&b.readInt32LE(o+3)===slot)uses.push({rva:q.toString(16),following:raw(q,30)});}
  return {name:ref.name,slot,uses};
 });
 assert.equal(name(create),'gml_Object_o_control_Create_0');
 const nativeCreateSeeds=createValueUses.map(v=>{
  assert.equal(v.uses.length,1,'Unique native global pointer use for seed');const r=parseInt(v.uses[0].rva,16),store=call(r+7),target=parseInt(store.target,16);
  if(v.name==='loans'||v.name==='bonds'){
   assert.equal(target,p.assign);const ctor=call(r-8),t=parseInt(ctor.target,16);assert.equal(raw(t+0x15,7),'c7410c02000000','Array RValue type');
   assert(raw(r-0x20,0x20).includes('4533c0'),'Array constructor argument count zero');
   return {name:v.name,kind:'empty-native-array',store,constructor:ctor};
  }
  const integer=p.assign+0x90,real=p.assign+0x3670;assert([integer,real].includes(target),'Native number assignment helper');
  return {name:v.name,kind:'native-number',store,argumentBytes:raw(r-8,8)};
 });
 return {edition:p.edition,textSha256:hash,saved,types,loanMembers,bondMembers,boundaries,
  depositRate,debtParts,debtAddCalls:p.debtAdds.map(r=>call(r)),
  nativeCreateSeeds,fieldReferences:{controllerCreate:createRefs,gostart:refs(p.gostart,fields),alarm1:refs(p.alarm,fields),depositOpen:refs(p.depositOpen,fields),debtSync:refs(p.syncDebt,fields)},
  helperCalls:{depositOpen:calls(p.depositOpen),savings:calls(p.savingsBody)},
  availability:'Observe existing fields only after callbacks; no all-path initialization proof. Original Alarm1 and async save/index obligations remain independent. Partial financial DATA, no actor readiness/adoption.'};
}
const header=fs.readFileSync(path.join(__dirname,'actor-field-schema.hpp'),'utf8');
for(const f of fields)assert(header.includes(`\"${f}\"`),'Missing descriptor '+f);
for(const flag of ['InitializedAtAfterCreationCallbacksProved','PostAlarmCompletenessProved','AuthoritativeActorState'])assert(header.includes(`${flag} = false`));
assert(header.includes('ObserveIfPresent'));assert(header.includes('MaxFinancialRows = 256'));
const report=profiles.map(inspect),dir=path.join(__dirname,'build');fs.mkdirSync(dir,{recursive:true});fs.writeFileSync(path.join(dir,'actor-field-schema-proof.json'),JSON.stringify(report,null,2)+'\n');
console.log(JSON.stringify({status:'PASS',scope:'both original .text hashes, saved-name string constructors, loan/bond container and member reads, callback/save/Alarm1 boundary',editions:report.map(r=>r.edition),descriptors:fields.length,coverage:'Partial'}));
