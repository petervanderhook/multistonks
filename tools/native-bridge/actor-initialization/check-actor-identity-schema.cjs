// Raw pinned original-PE proof only; no process/save inspection or native calls.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const files={GOG:'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe',Steam:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe'};
for(let i=2;i<process.argv.length;i+=2){const k=process.argv[i].replace(/^--/,'');assert(k in files&&process.argv[i+1],'Use --GOG EXE --Steam EXE');files[k]=process.argv[i+1];}
const portrait=['human_sex','human_face','human_eye','human_hair','human_body','human_rot','human_nose','human_sprite_unique'];
const savedNames=['myname','birthday_month','birthday_day','human_sex','human_face','human_eye','human_hair','human_body','human_rot','human_nose'];
const profiles=[
 {edition:'GOG',hash:'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',
  saved:[0x1bcddb2,0x1bcd7a3,0x1bcd7c4,0x1bd04c7,0x1bd0401,0x1bd03e0,0x1bd03bf,0x1bd037d,0x1bd039e,0x1bcff1b],
  portrait:0xcbe1d0,rowRefs:[0xcbe63e,0xcbe8e7,0xcbeb2b,0xcbed6f,0xcbefdb,0xcbf247,0xcbf4b5,0xcbf761],getter:0x22dac00,
  myname:0xccc525,savePortrait:0xccd824,save:0x86d687,callback:0x86d5e3,gostart:0x869330,
  drawName:0x1e7080a,sexWrite:0x1e8777d,setter:0x22db0f0,assign:0xfcf10},
 {edition:'Steam',hash:'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',
  saved:[0x1c00f2c,0x1c0091d,0x1c0093e,0x1c03659,0x1c03593,0x1c03572,0x1c03551,0x1c0350f,0x1c03530,0x1c030ad],
  portrait:0xccf2a0,rowRefs:[0xccf70e,0xccf9b7,0xccfbfb,0xccfe3f,0xcd00ab,0xcd0317,0xcd0585,0xcd0831],getter:0x230b310,
  myname:0xcdd5f5,savePortrait:0xcde8f4,save:0x87ac67,callback:0x87abc3,gostart:0x876910,
  drawName:0x1ea31ea,assign:0xffa90}
];
function inspect(p){
 const b=fs.readFileSync(files[p.edition]),pe=b.readUInt32LE(60),first=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const a=first+i*40;ss.push({name:b.toString('ascii',a,a+8).replace(/\0/g,''),r:b.readUInt32LE(a+12),n:b.readUInt32LE(a+16),o:b.readUInt32LE(a+20)});}
 const off=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert(s,'Mapped native RVA');return s.o+r-s.r;};
 const raw=(r,n)=>b.subarray(off(r),off(r)+n).toString('hex');
 const str=r=>{const o=off(r),e=b.indexOf(0,o);assert(e>=o&&e-o<240);return b.toString('ascii',o,e);};
 const text=ss.find(s=>s.name==='.text'),pdata=ss.find(s=>s.name==='.pdata');
 assert.equal(crypto.createHash('sha256').update(b.subarray(text.o,text.o+text.n)).digest('hex'),p.hash);
 const fns=[];for(let a=pdata.o;a<pdata.o+pdata.n;a+=12)fns.push({start:b.readUInt32LE(a),end:b.readUInt32LE(a+4)});
 const fn=r=>{const f=fns.find(f=>r>=f.start&&r<f.end);assert(f);return f;};
 const leas=[],index=new Map();for(let a=text.o;a<text.o+text.n-7;a++)if((b[a]===0x48||b[a]===0x4c)&&b[a+1]===0x8d&&(b[a+2]&0xc7)===5){const r=text.r+a-text.o,t=r+7+b.readInt32LE(a+3),l={r,t};leas.push(l);if(!index.has(t))index.set(t,[]);index.get(t).push(l);}
 function name(r){const f=fn(r);for(const l of leas)if(l.r>=f.start&&l.r<Math.min(f.end,f.start+0x400))try{const s=str(l.t);if(s.startsWith('gml_'))return s;}catch{}return null;}
 function ref(r,wanted){assert.equal(raw(r,2),'8b15');const t=r+6+b.readInt32LE(off(r)+2),actual=str(Number(b.readBigUInt64LE(off(t-8)))-0x140000000);assert.equal(actual,wanted);return {rva:r.toString(16),name:actual,bytes:raw(r,6)};}
 function call(r,target){assert.equal(raw(r,1),'e8');const t=r+5+b.readInt32LE(off(r)+1);if(target!==undefined)assert.equal(t,target);return {rva:r.toString(16),target:t.toString(16),bytes:raw(r,5)};}
 const saved=savedNames.map((wanted,i)=>{const r=p.saved[i],l=leas.find(l=>l.r===r);assert(l);const init=index.get(l.t).find(l=>raw(l.r,3)==='488d0d'&&raw(l.r-7,3)==='488d15');assert(init);const literal=init.r+b.readInt32LE(off(init.r-7)+3);assert.equal(str(literal),wanted);return {name:wanted,rva:r.toString(16),bytes:raw(r,7),initializer:init.r.toString(16)};});
 assert.equal(name(p.portrait),'gml_Script_savedb_build_portrait_json');
 const rows=p.rowRefs.map((r,i)=>{assert.equal(fn(r).start,p.portrait);assert.equal(raw(r-3,3),'4533c0','Native portrait index is exactly0');return {field:ref(r,portrait[i]),indexBytes:raw(r-3,3),getter:call(r+11,p.getter)};});
 const savePortrait=call(p.savePortrait,p.portrait),save=call(p.save),callback=call(p.callback);
 assert.equal(name(parseInt(save.target,16)),'gml_Script_savegame');assert.equal(fn(p.myname).start,parseInt(save.target,16));assert.equal(fn(p.save).start,p.gostart);assert.equal(fn(p.callback).start,p.gostart);assert(p.callback<p.save);
 const myname=ref(p.myname,'myname'),drawName=ref(p.drawName,'myname'),draw=fn(p.drawName);
 // Trace the native Draw global-name pointer to its actual assignment site.
 // This is the native UI string observation, not a Host-form transport label.
 const store=p.drawName+18;assert.equal(raw(store,4),'48898424');const slot=b.readInt32LE(off(store)+4),nameWrites=[];
 for(let r=draw.start;r<draw.end-13;r++){const o=off(r);if(b[o]===0x48&&b[o+1]===0x8b&&b[o+2]===0x8c&&b[o+3]===0x24&&b.readInt32LE(o+4)===slot&&b[o+8]===0xe8){const c=call(r+8);if(parseInt(c.target,16)===p.assign)nameWrites.push({pointerLoad:r.toString(16),slot,call:c});}}
 assert.equal(nameWrites.length,1,'Native chosen-name pointer has one direct copy-assignment site');
 let sexWrite;if(p.sexWrite){sexWrite={field:ref(p.sexWrite,'human_sex'),index:raw(p.sexWrite-3,3),setter:call(p.sexWrite+14,p.setter)};assert.equal(sexWrite.index,'4533c0');}
 return {edition:p.edition,textSha256:p.hash,saved,rows,myname,drawName,nameWrites,sexWrite,savePortrait,callback,save,
  rowTypeEvidence:'Controlled GOG type-only runtime witness: numeric sex, six part arrays, string unique. Native static proof here establishes whole row0 reads, not numeric-only row contents or all-path runtime shape.',
  coverage:'Schema2 Partial only; row0 exact DATA observation. Save metadata is not a complete actor. String4096 and part-array256 are capture budgets, not proven native UI/part bounds. No guaranteed post-mod presence or readiness.'};
}
const header=fs.readFileSync(path.join(__dirname,'actor-identity-schema.hpp'),'utf8');for(const name of [...savedNames,'human_sprite_unique'])assert(header.includes('"'+name+'"'));assert(header.includes('PortraitSourceIndex = 0'));assert(header.includes('MaxNameBytes = 4096'));assert(header.includes('CompleteIdentity = false'));
assert(header.includes('ObservationSchema = 2'));assert(header.includes('MaxPortraitStringBytes = 4096'));assert(header.includes('MaxPortraitPartItems = 256'));
const portraitBlock=header.match(/PortraitFields\s*\{([\s\S]*?)\};/)[1];
assert.deepEqual(Array.from(portraitBlock.matchAll(/Descriptor\{"([a-z_]+)",Kind::([A-Za-z]+)\}/g),m=>[m[1],m[2]]),[
 ['human_sex','FiniteNumber'],['human_face','ArrayData'],['human_eye','ArrayData'],['human_hair','ArrayData'],
 ['human_body','ArrayData'],['human_rot','ArrayData'],['human_nose','ArrayData'],['human_sprite_unique','String']]);
const result=profiles.map(inspect),dir=path.join(__dirname,'build');fs.mkdirSync(dir,{recursive:true});fs.writeFileSync(path.join(dir,'actor-identity-schema-proof.json'),JSON.stringify(result,null,2)+'\n');
console.log(JSON.stringify({status:'PASS',schema:2,editions:result.map(r=>r.edition),portraitRow:0,fields:11,scope:'original .text, saved name literals, native whole portrait row0 getters, actual name copy, callback-beforeSave; runtime-witnessed schema2 kinds',coverage:'Partial'}));
