// Pinned original files only. No game calls, process/save reads or capture edits.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const files={GOG:'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe',Steam:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe'};
for(let i=2;i<process.argv.length;i+=2){const k=process.argv[i].replace(/^--/,'');assert(k in files&&process.argv[i+1]);files[k]=process.argv[i+1];}
const keys=['human_friend','human_talking','human_talking_today','human_known_relations'];
const world=['human_telephone','human_list','human_kol','human_name','human_surname','human_friends_list','human_spouse','human_parent1','human_parent2','human_children','numberr','nomr','string_copy'];
const profiles=[{edition:'GOG',hash:'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',
 saved:[0x1bd0422,0x1bd0002,0x1bcffe1,0x1bd094a],phoneSaved:0x1bd0023,seeds:[0xc86567,0xc86637,0xc86694],phone:0xc865da,
 assignInt:0xfcfa0,assignReal:0x100580,get:0x22dac00,set:0x22db0f0,knownSet:0xc1a08e,knownType:0xc1a051,knownValue:0xc1a058,knownRead:0xc1ab3c,
 routines:[0x7574e0,0xb94060,0xc19ef0,0xc1a120,0xc1a8a0,0xc0e660,0xc1ac60,0xc84cd0,0x2032d70,0x202eaa0,0x1c1d8e0,0x202b760],
 markStartCall:0xc1a7ae,gostart:0x869330,mods:0x86d5e3,save:0x86d687},
 {edition:'Steam',hash:'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',
 saved:[0x1c035b4,0x1c03194,0x1c03173,0x1c03adc],phoneSaved:0x1c031b5,seeds:[0xc97637,0xc97707,0xc97764],phone:0xc976aa,
 assignInt:0xffb20,assignReal:0x103100,get:0x230b310,set:0x230b800,knownSet:0xc2b15e,knownType:0xc2b121,knownValue:0xc2b128,knownRead:0xc2bc0c,
 routines:[0x75aa70,0xba3540,0xc2afc0,0xc2b1f0,0xc2b970,0xc1f730,0xc2bd30,0xc95da0,0x2063570,0x205f2a0,0x1c50a80,0x205bf60],
 markStartCall:0xc2b87e,gostart:0x876910,mods:0x87abc3,save:0x87ac67}];
const names=['gml_Script_find_contacts','gml_Script_change_friend','gml_Script_relations_mark_known','gml_Script_relations_mark_starting_contacts_known','gml_Script_relations_is_known','gml_Script_relations_add_friend','gml_Script_relations_get_friends','gml_Script_s_human_generate','gml_Script_scr_call@gml_Object_o_human_Draw_73','gml_Object_o_human_Step_2','gml_Object_o_control_Other_10','gml_Object_o_human_Alarm_0'];
function inspect(p){
 const b=fs.readFileSync(files[p.edition]),pe=b.readUInt32LE(60),first=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const a=first+i*40;ss.push({name:b.toString('ascii',a,a+8).replace(/\0/g,''),r:b.readUInt32LE(a+12),n:b.readUInt32LE(a+16),o:b.readUInt32LE(a+20)});}
 const off=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n).toString('hex');
 const str=r=>{const o=off(r),e=b.indexOf(0,o);assert(e>=o&&e-o<240);return b.toString('ascii',o,e);};
 const text=ss.find(s=>s.name==='.text'),pdata=ss.find(s=>s.name==='.pdata');assert.equal(crypto.createHash('sha256').update(b.subarray(text.o,text.o+text.n)).digest('hex'),p.hash);
 const fns=[];for(let a=pdata.o;a<pdata.o+pdata.n;a+=12)fns.push({start:b.readUInt32LE(a),end:b.readUInt32LE(a+4)});
 const fn=r=>{const f=fns.find(f=>r>=f.start&&r<f.end);assert(f);return f;};
 const leas=[],index=new Map();for(let a=text.o;a<text.o+text.n-7;a++)if((b[a]===0x48||b[a]===0x4c)&&b[a+1]===0x8d&&(b[a+2]&0xc7)===5){const r=text.r+a-text.o,t=r+7+b.readInt32LE(a+3),l={r,t};leas.push(l);if(!index.has(t))index.set(t,[]);index.get(t).push(l);}
 function name(r){const f=fn(r);for(const l of leas)if(l.r>=f.start&&l.r<Math.min(f.end,f.start+0x400))try{const n=str(l.t);if(n.startsWith('gml_'))return n;}catch{}return null;}
 function ref(r,expected){const o=off(r),pre=b[o]>=0x40&&b[o]<=0x4f?1:0,n=6+pre;assert.equal(b[o+pre],0x8b);assert.equal(b[o+pre+1]&0xc7,5);const t=r+n+b.readInt32LE(o+pre+2),field=str(Number(b.readBigUInt64LE(off(t-8)))-0x140000000);if(expected)assert.equal(field,expected);return {rva:r.toString(16),field,bytes:raw(r,n)};}
 function call(r,target){assert.equal(raw(r,1),'e8');const t=r+5+b.readInt32LE(off(r)+1);if(target!==undefined)assert.equal(t,target);return {rva:r.toString(16),target:t.toString(16),bytes:raw(r,5)};}
 function saved(r,field){const l=leas.find(l=>l.r===r);assert(l);const init=index.get(l.t).find(l=>raw(l.r,3)==='488d0d'&&raw(l.r-7,3)==='488d15');assert(init);assert.equal(str(init.r+b.readInt32LE(off(init.r-7)+3)),field);return {field,rva:r.toString(16),bytes:raw(r,7),initializer:init.r.toString(16)};}
 const savedFields=p.saved.map((r,i)=>saved(r,keys[i])),phoneSaved=saved(p.phoneSaved,'human_telephone');
 const seeds=p.seeds.map((r,i)=>{const field=ref(r,keys[i]);const assignment=call(r-0x2d,p.assignInt);assert.equal(raw(r-0x36,2),'33d2','Zero literal seed argument');assert.equal(raw(p.assignInt+0x37,7),'c7430c00000000');assert.equal(raw(r-7,3),'4c8d8d');assert.equal(raw(r-0x34,3),'488d8d');assert.equal(raw(r-4,4),raw(r-0x31,4),'Same seeded RValue supplied to array setter');return {field,assignment,kind:0,setter:call(r+13,p.set)};});
 function generatedPhoneInput(r,opcode,value){assert.equal(raw(r,4),opcode);const t=r+8+b.readInt32LE(off(r)+4);assert.equal(b.readDoubleLE(off(t)),value);return {rva:r.toString(16),constantRva:t.toString(16),constant:value,bytes:raw(r,8)};}
 const phone={field:ref(p.phone,'human_telephone'),generatedReal:call(p.phone-0x2d,p.assignReal),setter:call(p.phone+13,p.set),generatorInputs:[generatedPhoneInput(p.phone-0x4c,'f20f100d',999999),generatedPhoneInput(p.phone-0x44,'f20f1005',111111)],generationCall:call(p.phone-0x3c)};assert.equal(raw(p.assignReal+0x37,7),'c7430c00000000');
 const known={field:ref(p.knownSet,'human_known_relations'),setter:call(p.knownSet+10,p.set),reader:ref(p.knownRead,'human_known_relations')};assert.equal(raw(p.knownType,7),'c745bc00000000');assert.equal(raw(p.knownValue,4),'f20f1005');const one=p.knownValue+8+b.readInt32LE(off(p.knownValue)+4);assert.equal(b.readDoubleLE(off(one)),1);
 const routines=p.routines.map((start,i)=>{assert.equal(name(start),names[i]);const f=fn(start),refs=[];for(let r=f.start;r<f.end-7;r++){const o=off(r),pre=b[o]>=0x40&&b[o]<=0x4f?1:0;if(b[o+pre]!==0x8b||(b[o+pre+1]&0xc7)!==5)continue;try{const v=ref(r);if([...keys,...world].includes(v.field)){const sites=[];for(let n=6+pre;n<=15;n++)if(raw(r+n,1)==='e8'){const c=call(r+n),target=parseInt(c.target,16);if(target===p.get||target===p.set)sites.push({...c,operation:target===p.get?'array_get':'array_set'});}refs.push({...v,sites});}}catch{}}return {name:names[i],entry:start.toString(16),end:f.end.toString(16),refs};});
 const uses=(which,field,operation)=>routines[which].refs.some(r=>r.field===field&&r.sites.some(s=>s.operation===operation));
 assert(uses(1,'human_friend','array_get')&&uses(1,'human_friend','array_set'));assert(uses(8,'human_talking','array_set')&&uses(8,'human_talking_today','array_set'));
 assert(uses(10,'human_talking_today','array_set'),'Original single-player daily reset site');
 assert(uses(5,'human_friends_list','array_set'));assert(!routines[1].refs.some(r=>r.field==='human_friends_list'));
 assert(routines[3].refs.some(r=>r.field==='human_friend'));const markStartCall=call(p.markStartCall,p.routines[2]);
 assert(routines[11].refs.some(r=>r.field==='human_telephone'));assert(routines[11].refs.some(r=>r.field==='string_copy'));
 const guestDraftSeam={entry:p.gostart.toString(16),name:name(p.gostart),afterMods:call(p.mods),nativeSave:call(p.save),status:'Candidate before original gostart only; no guest factory/transition proof. Separate trusted guest draft lease required; never invoke world/slot bootstrap or original gostart for draft.'};assert.equal(guestDraftSeam.name,'gml_Script_gostart');
 return {edition:p.edition,textSha256:p.hash,savedFields,seeds,known,phone,phoneSaved,markStartCall,routines,guestDraftSeam,gaps:['No runtime row-kind/bounds proof beyond selected native writes.','No durable NPC mapping/lifecycle, sparse observation policy or private daily reset proof.','Shared registry storage does not authorize public disclosure.','No contact capture or guest initialization integration.']};
}
const header=fs.readFileSync(path.join(__dirname,'actor-contacts-schema.hpp'),'utf8');assert.deepEqual(Array.from(header.matchAll(/Descriptor\{"([a-z_]+)"/g),m=>m[1]),keys);
for(const flag of ['NativePersonIndexIsDurableIdentity','NativeTelephoneIsPrivateMembership','RuntimeRowKindsProved','PrivateDailyResetProved','GuestContactInitializationProved','CompleteContacts'])assert(header.includes(flag+' = false'));
const result=profiles.map(inspect),dir=path.join(__dirname,'build');fs.mkdirSync(dir,{recursive:true});fs.writeFileSync(path.join(dir,'actor-contacts-schema-proof.json'),JSON.stringify(result,null,2)+'\n');
console.log(JSON.stringify({status:'PASS',editions:result.map(r=>r.edition),privateCandidates:4,telephone:'shared NPC number; not membership',scope:'pinned saved names, source row writes/getters, player friendship vs NPC graph, visibility mark/read, native draft-entry candidate only',coverage:'Partial source proof; no reader integration'}));
