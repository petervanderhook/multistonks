// Paired original new_trait registrations and default limit proof. No native calls.
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict'),crypto=require('node:crypto');
const reports=[];for(const edition of ['GOG','Steam']){
 const b=fs.readFileSync(edition==='GOG'?'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe':'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe');
 const pe=b.readUInt32LE(60),first=pe+24+b.readUInt16LE(pe+20),ss=[];for(let i=0;i<b.readUInt16LE(pe+6);i++){let o=first+40*i;ss.push({name:b.toString('ascii',o,o+8).replace(/\0/g,''),r:b.readUInt32LE(o+12),o:b.readUInt32LE(o+20),n:b.readUInt32LE(o+16)});}
 const off=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);if(!s)throw 1;return s.o+r-s.r;};const str=r=>{const o=off(r),e=b.indexOf(0,o);if(e<o||e-o>240)throw 1;return b.toString('utf8',o,e);};
 const raw=(r,n)=>b.subarray(off(r),off(r)+n).toString('hex'),t=ss.find(s=>s.name==='.text'),pd=ss.find(s=>s.name==='.pdata');
 const hash=crypto.createHash('sha256').update(b.subarray(t.o,t.o+t.n)).digest('hex');assert.equal(hash,edition==='GOG'?'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159':'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8');
 const fns=[];for(let o=pd.o;o<pd.o+pd.n;o+=12)fns.push({start:b.readUInt32LE(o),end:b.readUInt32LE(o+4)});const fn=r=>fns.find(f=>r>=f.start&&r<f.end);
 const leas=[],init=new Map();for(let o=t.o;o<t.o+t.n-7;o++)if((b[o]===0x48||b[o]===0x4c)&&b[o+1]===0x8d&&(b[o+2]&0xc7)===5){const r=t.r+o-t.o,target=r+7+b.readInt32LE(o+3);leas.push({r,target});if(raw(r,3)==='488d0d'&&raw(r-7,3)==='488d15')try{init.set(target,str(r+b.readInt32LE(off(r-7)+3)));}catch{}}
 const cache=new Map();function name(f){if(!f)return null;if(cache.has(f.start))return cache.get(f.start);let out=null;for(const l of leas)if(l.r>=f.start&&l.r<Math.min(f.end,f.start+0x400))try{const s=str(l.target);if(s.startsWith('gml_')){out=s;break;}}catch{}cache.set(f.start,out);return out;}
 
 
 
  const routines=[];for(const l of leas)try{const n=str(l.target);if((/^gml_Script_(trait|perk|new_trait|get_traits)/.test(n)||n.includes('@trait_registry_seed_defaults@'))){const f=fn(l.r);if(f&&l.r<f.start+0x400&&!routines.some(x=>x.start===f.start))routines.push({name:n,start:f.start,end:f.end,literals:leas.filter(l=>l.r>=f.start&&l.r<f.end&&init.has(l.target)).map(l=>({rva:l.r.toString(16),text:init.get(l.target)}))});}}catch{}
 const seed=routines.find(x=>x.name==='gml_Script_trait_registry_seed_defaults'),nt=routines.find(x=>x.name==='gml_Script_new_trait'),registrations=[];
 const lea=(r,reg)=>{if(raw(r,3)===(reg==='rax'?'488d45':'488d4d'))return {disp:b.readInt8(off(r)+3),length:4};if(raw(r,3)===(reg==='rax'?'488d85':'488d8d'))return {disp:b.readInt32LE(off(r)+3),length:7};return null;};
 const priorLea=(r,reg)=>lea(r-4,reg)||lea(r-7,reg);
 let previous=seed.start;
 for(let r=seed.start;r<seed.end-5;r++)if(raw(r,1)==='e8'&&r+5+b.readInt32LE(off(r)+1)===nt.start){
   let args=null;for(let q=r-60;q<r;q++)if(raw(q,5)==='4889442420'){const l=priorLea(q,'rax');if(l)args=l;}
   assert(args,'native arg array at '+r.toString(16));let temp=null,store=0;
   for(let q=previous;q<r;q++){let disp=null;if(raw(q,3)==='488945')disp=b.readInt8(off(q)+3);else if(raw(q,3)==='488985')disp=b.readInt32LE(off(q)+3);
     if(disp===args.disp){const l=priorLea(q,'rax');if(l){temp=l;store=q;}}}
   assert(temp,'native argument0 pointer at '+r.toString(16));let id=null;
   for(const l of leas)if(l.r>=previous&&l.r<store&&init.has(l.target)){const dst=lea(l.r+7,'rcx');if(dst&&dst.disp===temp.disp){const call=l.r+7+dst.length;assert.equal(raw(call,1),'e8');assert.equal(call+5+b.readInt32LE(off(call)+1),edition==='GOG'?0xfcf10:0xffa90);id={id:init.get(l.target),idRva:l.r.toString(16),argument0Store:store.toString(16)};}}
   assert(id&&/^[a-z][a-z_0-9]+$/.test(id.id),'canonical native ID at '+r.toString(16));
   const options=leas.filter(l=>l.r>=previous&&l.r<r&&raw(l.r,3)==='488d15').map(l=>({reference:l.r,...routines.find(x=>x.start===l.target)})).filter(x=>x.name&&/^gml_Script____struct___[0-9]+@trait_registry_seed_defaults@get_traits$/.test(x.name)).at(-1);
   assert(options,'actual options constructor at '+r.toString(16));registrations.push({call:r.toString(16),...id,options:{name:options.name,entry:options.start.toString(16),reference:options.reference.toString(16)}});previous=r+5;
 }
 const delta=edition==='Steam'?0xd5e0:0,limitRef=0x83783a+delta,limitKind=0x8379f1+delta,limitValue=0x8379f5+delta;
 assert.equal(raw(limitRef,2),'8b15');const metadata=limitRef+6+b.readInt32LE(off(limitRef)+2);
 assert.equal(str(Number(b.readBigUInt64LE(off(metadata-8)))-0x140000000),'trait_limit');
 assert.equal(raw(limitRef+10,3),'488bf0'); // native field pointer retained in RSI
 assert.equal(raw(limitKind,4),'4489660c');assert.equal(raw(limitValue,10),'48b80000000000000840');assert.equal(raw(limitValue+10,3),'488906');
 assert.equal(registrations.length,19);assert.equal(new Set(registrations.map(x=>x.id)).size,19);
 const report={edition,textSha256:hash,routines,registrations,defaultMaximum:{field:'trait_limit',kind:'VALUE_REAL',value:3,fieldRef:limitRef.toString(16),kindWrite:limitKind.toString(16),valueWrite:limitValue.toString(16)}};reports.push(report);
}
const header=fs.readFileSync(path.join(__dirname,'character-selection.hpp'),'utf8');
const ids=Array.from(header.slice(header.indexOf('NativePerkIds{'),header.indexOf('};',header.indexOf('NativePerkIds{'))).matchAll(/"([a-z_]+)"/g),m=>m[1]);
for(const report of reports)assert.deepEqual(report.registrations.map(x=>x.id),ids);
assert(header.includes('MinSelected=1,MaxSelected=3'));
assert(header.includes('factoryAvailable=false')&&header.includes('factorySupported=false'));
fs.mkdirSync(path.join(__dirname,'build'),{recursive:true});fs.writeFileSync(path.join(__dirname,'build/character-selection-native-proof.json'),JSON.stringify(reports,null,2)+'\n');
console.log(JSON.stringify({status:'PASS',editions:reports.map(x=>x.edition),nativeDefaultPerks:ids.length,nativeDefaultMaximum:3,
scope:'actual new_trait argument0 and definition-constructor references, full original text hashes, native REAL3 limit; no runtime unlock/factory claim'}));





