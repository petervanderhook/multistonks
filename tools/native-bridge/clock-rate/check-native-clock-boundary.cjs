// Read-only paired executable proof. No process, hooks or native state access.
const fs=require('node:fs'),crypto=require('node:crypto'),assert=require('node:assert/strict');let checks=0;
const check=(v,label)=>{assert.ok(v,label);++checks;};
for(const steam of [false,true]){
 const file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe';
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),sh=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);++i){let p=sh+40*i;ss.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20)});}
 const off=r=>{let s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert.ok(s);return s.o+r-s.r;},sha=x=>crypto.createHash('sha256').update(x).digest('hex');
 const text=ss.find(s=>s.name==='.text');check(sha(b.subarray(text.o,text.o+text.n))===(steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159'),'exact original text');
 const bytes=(r,hex,label)=>check(b.subarray(off(r),off(r)+hex.length/2).equals(Buffer.from(hex,'hex')),label);
 const call=(r,target,label)=>check(b[off(r)]===0xe8&&r+5+b.readInt32LE(off(r)+1)===target,label);
 const delta=steam?0x331a0:0,increment=0x1c05c4c+delta,threshold=0x1c063d3+delta,compare=steam?0x24bb80:0x248ff0;
 call(increment,steam?0x292720:0x28fb90,'regular increment exact helper');
 bytes(0x1c05b69+delta,'33ff','threshold base register is zero');
 bytes(threshold,'8d5764488bc8','rollover threshold actual integer100');call(threshold+6,compare,'actual threshold comparison helper');
 bytes(compare+0x31,'83f8fe750432dbeb0585c00f9fc3','unordered false and strict SETG >100');
 bytes(increment-6,'0f28cf488bc8','native0.5 operand passed to actual timer target');
 const dayLoad=0x1c06b29+delta,dayCall=0x1c06b44+delta;
 bytes(dayLoad,steam?'8b0591f09001':'8b0529e98901','pinned date_inc_day dispatch metadata');
 call(dayCall,steam?0x2307c30:0x22d7520,'date increment dispatcher after threshold');
 bytes(dayCall+5,'488bd0488bcf','result assigned to native date target');
 check(increment<threshold&&threshold<dayLoad&&dayCall<0x1c06c5b+delta,'increment / threshold / date assignment / timer reset order');
 const code=fs.readFileSync(__dirname+'/native-clock-rate.cpp','utf8');
 check(code.includes('beforeRollover&&!s.boundaryCounts.failures')&&code.includes('after!=before'),'callback fault latch and unchanged timer witness');
 check((code.match(/return original\(target,value\)/g)||[]).length===1,'original increment forwarded once');
}
console.log('PASS '+checks+' paired regular-clock boundary source guards; no native invocation');
