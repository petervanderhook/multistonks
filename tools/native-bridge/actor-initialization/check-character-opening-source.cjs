// Read-only original bytes and pure projection scope. No engine/native calls.
const fs=require('node:fs'),crypto=require('node:crypto'),assert=require('node:assert/strict');let checks=0;
const check=(v,label)=>{assert.ok(v,label);++checks;};
for(const steam of [false,true]){
 const file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':(process.argv[2]||'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe');
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),sh=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);++i){let p=sh+40*i;ss.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20)});}
 const off=r=>{let s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert.ok(s);return s.o+r-s.r;},sha=x=>crypto.createHash('sha256').update(x).digest('hex');
 const text=ss.find(s=>s.name==='.text');check(sha(b.subarray(text.o,text.o+text.n))===(steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159'),'exact pinned original');
 const delta=steam?0xd5e0:0;
 const bytes=(r,hex,label)=>check(b.subarray(off(r),off(r)+hex.length/2).equals(Buffer.from(hex,'hex')),label);
 const target=r=>{check(b[off(r)]===0xe8,'actual direct call');return r+5+b.readInt32LE(off(r)+1);};
 bytes(0x869939+delta,'ba07000000','exact seven reputation categories');
 const add=target(0x8699fe+delta);check(add===target(0x869e24+delta),'stats and money use same native addition primitive');
 bytes(add+6,'8b410c488bd925ffffff00743e','REAL left-hand dispatch');bytes(add+0x51,'f7420cffffff00','REAL right-hand dispatch');
 bytes(add+0x5e,'f20f1002488bc3f20f5803f20f1103','exact REAL addition and REAL payload store');
 for(const [site,constant,call] of [[0x869f80,'ba21000000',0x869f8c],[0x86a524,'ba01000000',0x86a530],[0x86b5d9,'ba0a000000',0x86b5e5],[0x86aec8,'baa0860100',0x86aed0]]){
  bytes(site+delta,constant,'known unconditional selected-branch scalar override');const set=target(call+delta);
  bytes(set+0x37,'c7430c00000000','integer literal setter returns REAL kind');bytes(set+0x3e,'f20f1103','integer literal setter stores native REAL payload');
 }
 const selected=steam?0x858d50:0x84b770;
 bytes(selected+0x350,'c745940d000000','trait setter uses BOOL kind');bytes(selected+0x359,'85c00f94c1','trait true/false comes from exact native predicate');
 check(target(0x869c34+delta)===(steam?0x857b50:0x84a570),'native selection normalization exists; host selection is not reused');
 const rateSite=0x869e8f+delta;bytes(rateSite,'488d15','native loan rate argument uses actual immutable RValue');const rate=rateSite+7+b.readInt32LE(off(rateSite)+3);
 bytes(rate,'b81e85eb51b89e3f0000000000000000','native loan second argument REAL0.03 (no guessed rate units)');
 bytes(0x869eb0+delta,'41b902000000','native loan helper receives two arguments');
}
const cpp=fs.readFileSync(__dirname+'/character-opening.cpp','utf8');
for(const forbidden of ['CallBuiltin','CallGameScript','CreateFile','WriteFile','variable_global_set','variable_instance_set','RValue('])check(!cpp.includes(forbidden),'pure projection excludes '+forbidden);
check(cpp.includes('field.role==actorbase::Role::SelectionInput')&&cpp.includes('BirthdaySelection'),'host selection inputs excluded and birthday missing explicit');
check(cpp.includes('assetopening::Apply(')&&cpp.includes('contactopening::Apply('),'dedicated actual recipes composed directly');
console.log('PASS '+checks+' private character-opening original-source/scope guards; no native calls');
