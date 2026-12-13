// Read-only pinned-original guards for the separately audited custody formula.
// No game process, native save, extraction output or engine API is used.
const fs=require('node:fs'),crypto=require('node:crypto'),assert=require('node:assert/strict');
let count=0;const ok=(v,label)=>{assert.ok(v,label);++count;};
for(const [edition,file,hash,delta,minimum,maximum,add,subtract] of [
 ['Steam','C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe','7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',0,0x2346d90,0x2346bf0,0x24aba0,0x24ae40],
 ['GOG','C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe','c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',0x33120,0x2316680,0x23164e0,0x248010,0x2482b0]]){
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),sh=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){let p=sh+i*40;ss.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20)});}
 const off=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert.ok(s);return s.o+r-s.r;};
 const str=r=>{const p=off(r),end=b.indexOf(0,p);assert.ok(end>=p&&end-p<128);return b.toString('ascii',p,end);};
 const t=ss.find(s=>s.name==='.text');ok(crypto.createHash('sha256').update(b.subarray(t.o,t.o+t.n)).digest('hex')===hash,edition+' text identity');
 const call=(r,target)=>{r-=delta;let p=off(r);ok(b[p]===0xe8&&r+5+b.readInt32LE(p+1)===target,edition+' pinned call '+r.toString(16));};
 const field=(r,name)=>{r-=delta;let p=off(r);ok(b[p]===0x8b&&(b[p+1]&0xc7)===5,edition+' typed metadata instruction');let m=r+6+b.readInt32LE(p+2);ok(str(Number(b.readBigUInt64LE(off(m-8)))-0x140000000)===name,edition+' field '+name);};
 field(0x1b072ff,'company_number_a');field(0x1b07367,'company_limit_kil');
 field(0x1b07592,'company_limit_kil_perk');field(0x1b076ac,'company_number_a');field(0x1b0770d,'company_limit_kil_perk');
 call(0x1b07468,minimum);call(0x1b07817,maximum);call(0x1b0783e,minimum);call(0x1b0790c,maximum);
 field(0x1b09cfc,'get_stock_allowed_limit');field(0x1b09d0e,'comp_ac_start');field(0x1b09d21,'comp_ac_buy');
 call(0x1b09df1,add);call(0x1b09e69,subtract);call(0x1b0a6a3,minimum);
 // Native min/max comparison direction, not inferred from helper names.
 ok(b.subarray(off(minimum+0x9b),off(minimum+0x9b)+4).equals(Buffer.from('660f2ff0','hex')),edition+' min compares retained to next');
 ok(b.subarray(off(maximum+0x9b),off(maximum+0x9b)+4).equals(Buffer.from('660f2fc6','hex')),edition+' max compares next to retained');
}
console.log('PASS '+count+' pinned ordinary custody source guards');
