// Original-PE reads only. No process/game/save access and no capture integration.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const files={GOG:'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe',Steam:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe'};
for(let i=2;i<process.argv.length;i+=2){const k=process.argv[i].replace(/^--/,'');assert(k in files&&process.argv[i+1]);files[k]=process.argv[i+1];}
const keys=['stress','happy','cozy','hospital','hospital_days','alcoholic'];
const profiles=[{edition:'GOG',hash:'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',
 seed:[0x1bc9ba2,0x1bc9b70,0x1bc9b89,0x1bcabe6,0x1bcabff,0x1bc8c24],saved:[0x1bce0a9,0x1bce067,0x1bce088,0x1bce4c9,0x1bce4ea,0x1bcd5f6],
 assignInt:0xfcfa0,assignReal:0x100580,alcoholicAssign:0x86b5e5,
 routines:[0x869330,0x9409c0,0xb91500,0x941b90,0x941f10,0x3cb8c0,0x8bdc80,0x1bfc740,0x1c1d8e0,0x1bc75c0]},
 {edition:'Steam',hash:'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',
 seed:[0x1bfccdb,0x1bfcca9,0x1bfccc2,0x1bfdd1f,0x1bfdd38,0x1bfbd5d],saved:[0x1c01223,0x1c011e1,0x1c01202,0x1c01643,0x1c01664,0x1c00770],
 assignInt:0xffb20,assignReal:0x103100,alcoholicAssign:0x878bc5,
 routines:[0x876910,0x94dfa0,0xba09e0,0x94f170,0x94f4f0,0x3cde30,0x8cb260,0x1c2f8e0,0x1c50a80,0x1bfa6e0]}];
const routineNames=['gml_Script_gostart','gml_Script_use_item_miracle_syrup','gml_Script_change_char','gml_Script_hospital_stress_drop','gml_Script_hospital_speed_mult','gml_Script_gulyaem_ready','gml_Script_home_desk_buttons','gml_Object_o_control_Alarm_3','gml_Object_o_control_Other_10','gml_Object_o_control_Create_0'];
function inspect(p){
 const b=fs.readFileSync(files[p.edition]),pe=b.readUInt32LE(60),first=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const a=first+i*40;ss.push({name:b.toString('ascii',a,a+8).replace(/\0/g,''),r:b.readUInt32LE(a+12),n:b.readUInt32LE(a+16),o:b.readUInt32LE(a+20)});}
 const off=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n).toString('hex');
 const str=r=>{const o=off(r),e=b.indexOf(0,o);assert(e>=o&&e-o<240);return b.toString('ascii',o,e);};
 const text=ss.find(s=>s.name==='.text'),pdata=ss.find(s=>s.name==='.pdata');assert.equal(crypto.createHash('sha256').update(b.subarray(text.o,text.o+text.n)).digest('hex'),p.hash);
 const fns=[];for(let a=pdata.o;a<pdata.o+pdata.n;a+=12)fns.push({start:b.readUInt32LE(a),end:b.readUInt32LE(a+4)});
 const fn=r=>{const f=fns.find(f=>r>=f.start&&r<f.end);assert(f);return f;};
 const leas=[],index=new Map();for(let a=text.o;a<text.o+text.n-7;a++)if((b[a]===0x48||b[a]===0x4c)&&b[a+1]===0x8d&&(b[a+2]&0xc7)===5){const r=text.r+a-text.o,t=r+7+b.readInt32LE(a+3),l={r,t};leas.push(l);if(!index.has(t))index.set(t,[]);index.get(t).push(l);}
 function name(r){const f=fn(r);for(const l of leas)if(l.r>=f.start&&l.r<Math.min(f.end,f.start+0x400))try{const s=str(l.t);if(s.startsWith('gml_'))return s;}catch{}return null;}
 function ref(r,expected){assert.equal(raw(r,2),'8b15');const t=r+6+b.readInt32LE(off(r)+2),actual=str(Number(b.readBigUInt64LE(off(t-8)))-0x140000000);if(expected)assert.equal(actual,expected);return {rva:r.toString(16),field:actual,bytes:raw(r,6)};}
 function call(r,expected){assert.equal(raw(r,1),'e8');const t=r+5+b.readInt32LE(off(r)+1);if(expected!==undefined)assert.equal(t,expected);return {rva:r.toString(16),target:t.toString(16),bytes:raw(r,5)};}
 const create=fn(p.seed[0]);assert.equal(name(create.start),'gml_Object_o_control_Create_0');
 const seeds=p.seed.map((r,i)=>{const field=ref(r,keys[i]);assert.equal(fn(r).start,create.start);assert.equal(raw(r+18,3),'488985');const slot=b.readInt32LE(off(r+18)+3),uses=[];
  for(let q=create.start;q<create.end-12;q++){const o=off(q);if((b[o]===0x48||b[o]===0x4c)&&b[o+1]===0x8b&&(b[o+2]&0xc7)===0x85&&b.readInt32LE(o+3)===slot)uses.push(q);}
  const assignments=uses.filter(q=>raw(q,3)==='488b8d'&&raw(q+7,1)==='e8').map(q=>call(q+7)).filter(c=>[p.assignInt,p.assignReal].includes(parseInt(c.target,16)));
  assert(assignments.length>=1,'Proved scalar creation seed assignment '+keys[i]);
  for(const c of assignments)assert.equal(raw(parseInt(c.target,16)+0x37,7),'c7430c00000000','Native RValue kind0 store');
  return {field,pointerSlot:slot,pointerUses:uses.map(r=>r.toString(16)),assignments,creationSeedKind:'VALUE_REAL',kindTag:0,kindWrites:assignments.map(c=>({rva:(parseInt(c.target,16)+0x37).toString(16),bytes:raw(parseInt(c.target,16)+0x37,7)}))};
 });
 const saved=p.saved.map((r,i)=>{const l=leas.find(l=>l.r===r);assert(l);const init=index.get(l.t).find(l=>raw(l.r,3)==='488d0d'&&raw(l.r-7,3)==='488d15');assert(init);const t=init.r+b.readInt32LE(off(init.r-7)+3);assert.equal(str(t),keys[i]);return {field:keys[i],rva:r.toString(16),bytes:raw(r,7),initializer:init.r.toString(16)};});
 const routines=p.routines.map((start,i)=>{assert.equal(name(start),routineNames[i]);const f=fn(start),refs=[];for(let r=f.start;r<f.end-6;r++)if(raw(r,2)==='8b15')try{const v=ref(r);if(keys.includes(v.field))refs.push(v);}catch{}return {name:routineNames[i],entry:start.toString(16),end:f.end.toString(16),refs};});
 const alcoholicTrait=call(p.alcoholicAssign,p.assignInt);assert.equal(fn(p.alcoholicAssign).start,p.routines[0]);
 const syrup=routines[1],delta=p.edition==='Steam'?0xd5e0:0;
 for(const field of ['hospital','hospital_days','stress'])assert(syrup.refs.some(r=>r.field===field));
 assert.equal(raw(parseInt(syrup.refs.find(r=>r.field==='hospital').rva,16)+9,3),'488bf0','hospital pointer is RSI');
 assert.equal(raw(parseInt(syrup.refs.find(r=>r.field==='hospital_days').rva,16)+10,3),'4c8bf8','hospital_days pointer is R15');
 assert.equal(raw(parseInt(syrup.refs.find(r=>r.field==='stress').rva,16)+10,3),'4c8bf0','stress pointer is R14');
 // The producer inlines REAL0 stores for hospital/days, then copies the full
 // computed stress RValue. Do not mislabel the latter as a proved numeric cast.
 assert.equal(raw(0x941380+delta,8),'33d289560c488916');
 assert.equal(raw(0x9413a8+delta,7),'4189570c498917');
 assert.equal(raw(0x941533+delta,3),'498bce');
 const syrupWrites=[{field:'hospital',rva:(0x941380+delta).toString(16),bytes:raw(0x941380+delta,8),kindTag:0},
  {field:'hospital_days',rva:(0x9413a8+delta).toString(16),bytes:raw(0x9413a8+delta,7),kindTag:0},
  {field:'stress',assignment:call(0x941536+delta,p.assignInt-0x90),kind:'full computed RValue copy; no additional runtime-kind claim'}];
 const daily=routines[8];for(const field of keys)assert(daily.refs.some(r=>r.field===field),'Original daily field '+field);
 assert(routines[5].refs.some(r=>r.field==='hospital'));assert(routines[6].refs.some(r=>r.field==='hospital'));assert(routines[7].refs.some(r=>r.field==='cozy'));
 return {edition:p.edition,textSha256:p.hash,seeds,saved,routines,alcoholicTrait,syrupWrites,coverage:'Native REAL creation seeds and selected producer/consumer sites only. No bool equivalence, all-path runtime kind, after-mod completeness, actor isolation or Ready proof.'};
}
const header=fs.readFileSync(path.join(__dirname,'actor-wellbeing-schema.hpp'),'utf8');assert.deepEqual(Array.from(header.matchAll(/Descriptor\{"([a-z_]+)"/g),m=>m[1]),keys);
for(const flag of ['AfterCallbacksRuntimeKindsProved','BooleanKindsProved','CompleteWellbeing','AuthoritativeActorWellbeing'])assert(header.includes(flag+' = false'));
const result=profiles.map(inspect),dir=path.join(__dirname,'build');fs.mkdirSync(dir,{recursive:true});fs.writeFileSync(path.join(dir,'actor-wellbeing-schema-proof.json'),JSON.stringify(result,null,2)+'\n');
console.log(JSON.stringify({status:'PASS',editions:result.map(r=>r.edition),fields:6,creationSeedKind:'VALUE_REAL(kind0)',runtimeKinds:'not asserted by static checker',scope:'pinned originals, six scalar seed writes, saved-name constructors, item producer and native eligibility/daily consumers; capture integration is verified separately'}));
