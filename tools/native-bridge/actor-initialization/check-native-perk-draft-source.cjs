// Original code only; no process, engine method invocation, RNG or save access.
const fs=require('node:fs'),crypto=require('node:crypto'),assert=require('node:assert/strict');
let checks=0;const ok=(v,label)=>{assert.ok(v,label);++checks;};
for(const [edition,file,textHash,delta,evaluator,apply,gambler,rng] of [
 ['Steam','C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe','7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',0,'733bb8c0ddd38686aca4fd9a9191c9c40f97e438d2cfae74655da6d5e1dd952c','50c97955838a82ead1eeea30d67fd0f017df68e47badb184a644d207712d13c7','4221f3793fc731b6a3cb63ff22127183a6564110953382867d85cbaece955de2',0x2346aa0],
 ['GOG','C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe','c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',0xd5e0,'2f905425d9f136cf5e987b0cd3e955f719dea34ddd564f399faacac68f0c2566','797e8f581acd92ecd32efea456328bbffe2e61e255062ab96624d34436add625','9cf953c5010ad585c61972ade3daf49646c0d690053d9645d65d26cdbdb3234e',0x2316390]]){
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),sh=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){let p=sh+i*40;ss.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20)});}
 const off=r=>{let s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert.ok(s);return s.o+r-s.r;};
 const sha=x=>crypto.createHash('sha256').update(x).digest('hex');const text=ss.find(s=>s.name==='.text');ok(sha(b.subarray(text.o,text.o+text.n))===textHash,edition+' complete original text');
 const pd=ss.find(s=>s.name==='.pdata');
 for(const [start,size,hash] of [[0x847650,0x1911,evaluator],[0x84d690,0xc3,apply],[0x84cac0,0xbe,gambler]]){
   const r=start-delta;let found=false;for(let p=pd.o;p<pd.o+pd.n;p+=12)if(b.readUInt32LE(p)===r)found=b.readUInt32LE(p+4)===r+size;
   ok(found,edition+' exact whole callee boundary');ok(sha(b.subarray(off(r),off(r)+size))===hash,edition+' whole callee proof matches runtime pin');
 }
 const bytes=(r,hex,label)=>ok(b.subarray(off(r-delta),off(r-delta)+hex.length/2).equals(Buffer.from(hex,'hex')),edition+' '+label);
 bytes(0x84cb20,'bae0930400','Gambler maximum300000');bytes(0x84cb25,'48c7c110b6fdff','Gambler minimum minus150000');
 let r=0x84cb2c-delta,p=off(r);ok(b[p]===0xe8&&r+5+b.readInt32LE(p+1)===rng,edition+' native RNG leaf identified but never used by adapter');
 bytes(0x84d720,'48b800000000006af840','approved metadata callback literal100000');
 bytes(0x84da13,'4c8bc6','nested apply receiver is effect struct');
 // The runner's method metadata is a Script asset REF, not an economic number.
 // Registration pins the actual builtin; cold chunks extend beyond its first
 // .pdata range, so pin exact producer instructions rather than a short range.
 const methodIndex=edition==='GOG'?0x230e560:0x233ec70;
 const registration=edition==='GOG'?0x2313990:0x23440a0;
 const rp=off(registration),targetLea=rp-7;
 ok(b.subarray(targetLea,targetLea+3).equals(Buffer.from('488d15','hex'))&&registration+b.readInt32LE(targetLea+3)===methodIndex,edition+' registered method_get_index target');
 ok(b.subarray(rp,rp+3).equals(Buffer.from('488d0d','hex'))&&b.subarray(off(registration+7+b.readInt32LE(rp+3)),off(registration+7+b.readInt32LE(rp+3))+17).toString('ascii')==='method_get_index\0',edition+' exact builtin registration name');
 const nativeBytes=(r,hex,label)=>ok(b.subarray(off(r),off(r)+hex.length/2).equals(Buffer.from(hex,'hex')),edition+' '+label);
 nativeBytes(methodIndex+0x101,'448db6a0860100','script ordinal offset100000');
 nativeBytes(methodIndex+0x117,'418bc6','method index copied as unsigned low32');
 nativeBytes(methodIndex+0x11a,'48b90000000005000001','exact Script REF subtype tag');
 nativeBytes(methodIndex+0x129,'480bc1','index combined with Script tag');
 nativeBytes(methodIndex+0x12c,'498907','raw REF payload returned');
 nativeBytes(methodIndex+0x12f,'41c7470c0f000000','returned RValue kind15 REF');
}
console.log('PASS '+checks+' native perk draft original-source guards; no runtime evaluation');
