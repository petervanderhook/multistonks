// Exact paired original code, read only. These guards do not install hooks.
const fs=require('node:fs'),crypto=require('node:crypto'),assert=require('node:assert/strict');
let checks=0;const ok=(v,label)=>{assert.ok(v,label);++checks;};
for(const [edition,file,delta,hash,addHash,refundHash,setter] of [
 ['Steam','C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe',0,'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8','7e08942d5eadaa73dba6b42c795671d4f567ea5524db41b8aa8703c7d0c3dd70','a9eec636d07f696ec80a1a2cfa657b11f6ed728daaf2a2744361f667986a016b',0x230b800],
 ['GOG','C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe',0x33120,'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159','3fc4bfc11b523499672d0cf7811a2e8a39787c84c03e3865dab29f831ef79efc','5cd1c2b3e66769eac541f8f884d507dd1f9b4cd51687b6395fde3a9e437c26b9',0x22db0f0]]){
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),sh=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){let p=sh+i*40;ss.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20)});}
 const off=r=>{let s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert.ok(s);return s.o+r-s.r;};
 const str=r=>{let p=off(r),end=b.indexOf(0,p);assert.ok(end>=p&&end-p<128);return b.toString('ascii',p,end);};
 const sha=bytes=>crypto.createHash('sha256').update(bytes).digest('hex');const text=ss.find(s=>s.name==='.text');ok(sha(b.subarray(text.o,text.o+text.n))===hash,edition+' executable text');
 const pd=ss.find(s=>s.name==='.pdata');
 for(const [start,size,expected] of [[0x1b07ee0,0x1a8,addHash],[0x1b08530,0x4ac,refundHash]]){
   const r=start-delta;let found=false;for(let p=pd.o;p<pd.o+pd.n;p+=12)if(b.readUInt32LE(p)===r)found=b.readUInt32LE(p+4)===r+size;
   ok(found,edition+' exact whole callee boundary');ok(sha(b.subarray(off(r),off(r)+size))===expected,edition+' whole callee bytes');
 }
 const bytes=(r,hex,label)=>ok(b.subarray(off(r-delta),off(r-delta)+hex.length/2).equals(Buffer.from(hex,'hex')),edition+' '+label);
 const field=(r,name)=>{r-=delta;let p=off(r);ok(b[p]===0x8b&&(b[p+1]&0xc7)===5,edition+' metadata instruction');let m=r+6+b.readInt32LE(p+2);ok(str(Number(b.readBigUInt64LE(off(m-8)))-0x140000000)===name,edition+' '+name);};
 bytes(0x1b07f42,'41c7400c05000000','add initializes undefined result');bytes(0x1b085ee,'41c744240c05000000','refund initializes undefined result');
 field(0x1b07f7b,'timer');field(0x1b07fde,'timer');field(0x1b08010,'basket_time_spent');
 field(0x1b0888f,'timer');field(0x1b088c3,'basket_time_spent');field(0x1b088fa,'timeout');
 const call=0x1b07fe8-delta,p=off(call);ok(b[p]===0xe8&&call+5+b.readInt32LE(p+1)===setter,edition+' add native timer setter');
 // Refunding zero spent is a native early return; suppression deliberately
 // uses root-approved UI cleanup without restoring any world-time amount.
 bytes(0x1b088e9,'44896e0c','refund clears spent native kind');bytes(0x1b08920,'44896e0c','refund clears timeout native kind');
}
console.log('PASS '+checks+' pinned native stock time source guards');
