// Original-PE reads only. No process/game/save access and no capture integration.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const files={GOG:'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe',Steam:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe'};
for(let i=2;i<process.argv.length;i+=2){const k=process.argv[i].replace(/^--/,'');assert(k in files&&process.argv[i+1]);files[k]=process.argv[i+1];}
const keys=['karma','repa','turma','pidozra','laywer_hired','trade_zab_days','fca_predupr','perhseporushennya','fca_points','days_with_bad_carma','illegal'];
const profiles=[{edition:'GOG',hash:'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',
 seed:[0x1bc9882,0x1bc9869,0x1bca6df,0x1bc9c06,0x1bc8f90,0x1bca149,0x1bca1ad,0x1bca17b,0x1bca194,0x1bc8fdb,0x1bca117],
 saved:[0x1bcde57,0x1bcddf4,0x1bcdafd,0x1bce12d,0x1bcd848,0x1bcd617,0x1bcd638,0x1bcd659,0x1bcd67a,0x1bcd8ab,0x1bce33d],assignInt:0xfcfa0,assignReal:0x100580,
 routines:[0x1c1d8e0,0x19a8860,0xbed390,0xb91500,0xc90960,0x19698a0,0x19adea0,0x19b5220]},
 {edition:'Steam',hash:'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',
 seed:[0x1bfc9bb,0x1bfc9a2,0x1bfd818,0x1bfcd3f,0x1bfc0c9,0x1bfd282,0x1bfd2e6,0x1bfd2b4,0x1bfd2cd,0x1bfc114,0x1bfd250],
 saved:[0x1c00fd1,0x1c00f6e,0x1c00c77,0x1c012a7,0x1c009c2,0x1c00791,0x1c007b2,0x1c007d3,0x1c007f4,0x1c00a25,0x1c014b7],assignInt:0xffb20,assignReal:0x103100,
 routines:[0x1c50a80,0x19da5f0,0xbfc870,0xba09e0,0xca1a30,0x199b630,0x19dfc30,0x19e6fb0]}];
const routineNames=['gml_Object_o_control_Other_10','gml_Script_lawyer_hire','gml_Script_porushennya','gml_Script_change_char','gml_Script_s_narko','gml_Script_vzyatka','gml_Script_trade_zaborona_heal','gml_Script_zvonok1_2'];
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
 for(const field of keys)assert(routines.some(r=>r.refs.some(v=>v.field===field)),'Original consumer '+field);
 return {edition:p.edition,textSha256:p.hash,seeds,saved,routines,coverage:'SOURCE-ONLY Partial: REAL creation seeds, saved-name constructors and native personal decision/daily consumers. No post-callback kinds, numeric ranges, entity identities, isolation or Ready claim.'};
}
const header=fs.readFileSync(path.join(__dirname,'actor-legal-schema.hpp'),'utf8');assert.deepEqual(Array.from(header.matchAll(/Descriptor\{"([a-z_]+)"/g),m=>m[1]),keys);
for(const flag of ['AfterCallbacksRuntimeKindsProved','BooleanKindsProved','CompleteLegalState','AuthoritativeActorLegalState'])assert(header.includes(flag+'=false'));
assert(header.includes('ObservationSchema=1'));
const source=fs.readFileSync(path.join(__dirname,'native-host-opening.cpp'),'utf8');
const legal=source.slice(source.indexOf('    Value LegalObservations(Reader& reader){'),source.indexOf('    Value::Object ReadAfterCallbacks('));
assert(legal.startsWith('    Value LegalObservations(Reader& reader){'));
assert(legal.includes('for(const auto& descriptor:actorlegal::Fields)'));
assert(legal.includes('present==0||value.m_Kind==VALUE_UNDEFINED'));
assert(legal.includes('value.m_Kind==VALUE_BOOL||value.m_Kind==VALUE_STRING'));
assert.equal((legal.match(/unavailable\.push_back\(reader\.Read\(RValue\(name\),3\)\);continue;/g)||[]).length,2);
assert(legal.includes('value.m_Kind!=VALUE_REAL&&value.m_Kind!=VALUE_INT32&&value.m_Kind!=VALUE_INT64'));
assert(legal.includes('value.m_Kind==VALUE_REAL&&!std::isfinite(value.m_Real)'));
assert(legal.includes('reader.Read(value,3)')&&!legal.includes('Reader reader'));
assert(legal.includes('std::string("Partial")')&&legal.includes('after_callbacks_before_native_save'));
assert(legal.includes('complete.data=false')&&legal.includes('ready.data=false'));
assert(!/ToDouble|ToBoolean|ToString|ToInt|variable_global_set|variable_struct_get|std::clamp/.test(legal));
assert.equal((source.match(/fields\.emplace_back\("legalObservations",LegalObservations\(reader\)\)/g)||[]).length,1);
const result=profiles.map(inspect),dir=path.join(__dirname,'build');fs.mkdirSync(dir,{recursive:true});fs.writeFileSync(path.join(dir,'actor-legal-schema-proof.json'),JSON.stringify(result,null,2)+'\n');
console.log(JSON.stringify({status:'PASS',editions:result.map(r=>r.edition),fields:11,creationSeedKind:'VALUE_REAL(kind0)',runtimeKinds:'unproved after callbacks',scope:'Partial numeric legal observations; saved names/paired original constructor-consumers plus scalar policy, explicit unavailable and shared Reader checks'}));

