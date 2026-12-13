const fs=require('fs'),path=require('path'),crypto=require('crypto'),assert=require('assert/strict');const rows=[];let checks=0;
for(const steam of [false,true]){const file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.resolve(__dirname,'../build/smoke-gog/STONKS-9800.exe'),b=fs.readFileSync(file),pe=b.readUInt32LE(60),h=pe+24+b.readUInt16LE(pe+20),ss=[];
for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=h+i*40;ss.push({r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20),name:b.toString('ascii',p,p+8).replace(/\0/g,'')});}
const off=r=>{const s=ss.find(x=>r>=x.r&&r<x.r+x.n);assert(s);return s.o+r-s.r;},text=ss.find(x=>x.name==='.text'),pd=ss.find(x=>x.name==='.pdata'),r=steam?0x97ee00:0x971820,end=r+0xa14;
assert.equal(crypto.createHash('sha256').update(b.subarray(text.o,text.o+text.n)).digest('hex'),steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159');checks++;
let found=false;for(let p=pd.o;p<pd.o+pd.n;p+=12)if(b.readUInt32LE(p)===r){assert.equal(b.readUInt32LE(p+4),end);found=true;}assert(found);checks++;
const body=b.subarray(off(r),off(end)),row={edition:steam?'Steam':'GOG',entry:r.toString(16),end:end.toString(16),bytes:body.length,prologue:body.subarray(0,32).toString('hex'),sha256:crypto.createHash('sha256').update(body).digest('hex')};
assert.equal(row.prologue,'4c894424184889542410555356574154415541564157488d6c24b84881ec4801');checks++;
const d=steam?0xd5e0:0;assert.equal(b.subarray(off(0x971b32+d),off(0x971b32+d)+3).toString('hex'),'498b17');checks++;
assert.equal(b.subarray(off(0x9719d8+d),off(0x9719d8+d)+2).toString('hex'),'8b15');checks++;rows.push(row);}
fs.mkdirSync(path.join(__dirname,'build'),{recursive:true});fs.writeFileSync(path.join(__dirname,'build/native-load-guard-pins.json'),JSON.stringify({checks,rows},null,2)+'\n');console.log(JSON.stringify({checks,rows}));
