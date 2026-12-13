// Read-only paired-native branch/constant/helper pins. No game execution.
const fs=require('node:fs'),crypto=require('node:crypto'),assert=require('node:assert/strict');let checks=0;const eq=(a,b)=>{assert.deepEqual(a,b);++checks;};
for(const e of [
 {file:process.argv[2]||'tools/native-bridge/build/smoke-gog/STONKS-9800.exe',d:0,text:'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',branch:'4fb0596eab10b09068678db17bac1d4b43045ffabb5703fff415725a2f5063ae',helper:0xbed390,end:0xbede63,hash:'693d8abfc76b85c0babc3ad08c6315cee643ec6b798e05107b24ef9cd14a28e2'},
 {file:process.argv[3]||'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe',d:0x33120,text:'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',branch:'0f0b2b5e64d09977191dc18c86ba2b1eb2c7a1756ee335eb473a26f58fb39b82',helper:0xbfc870,end:0xbfd343,hash:'6c227da7d03c58686025cd23087329dfcb1eacfe0a785459e72445f15ed0b679'}]){
 const b=fs.readFileSync(e.file),pe=b.readUInt32LE(60),sh=pe+24+b.readUInt16LE(pe+20),ss=[];for(let i=0;i<b.readUInt16LE(pe+6);i++){let p=sh+40*i;ss.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20)});}
 const off=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert.ok(s);return s.o+r-s.r;};const bytes=(r,n)=>b.subarray(off(r),off(r)+n);const hash=v=>crypto.createHash('sha256').update(v).digest('hex');
 const text=ss.find(s=>s.name==='.text');eq(hash(b.subarray(text.o,text.o+text.n)),e.text);eq(hash(bytes(0x1ae99d0+e.d,0x1aeaa39-0x1ae99d0)),e.branch);eq(hash(bytes(e.helper,e.end-e.helper)),e.hash);
 // All false outer predicates exit AFTER the final K==0 initializer.
 for(const branch of [0x1ae99f5,0x1ae9a0b,0x1ae9a72]){const r=branch+e.d;eq(bytes(r,2).toString('hex'),'0f84');eq(r+6+b.readInt32LE(off(r)+2),0x1aeaa39+e.d);}
 for(const [gog,value]of [[0x1ae9819,.25],[0x1ae9821,1000],[0x1ae9829,400],[0x1ae9832,100],[0x1ae983b,.0025],[0x1ae9844,15],[0x1ae984d,7]]){const r=gog+e.d,n=b[off(r)+1]===0x44?9:8;const target=r+n+b.readInt32LE(off(r)+n-4);eq(b.readDoubleLE(off(target)),value);}
 // The typed immutable lower-bound constants are actual numeric1 and7.
 for(const [site,value]of [[0x1ae9e5d,1],[0x1aea5a3,7]]){const r=site+e.d,target=r+7+b.readInt32LE(off(r)+3);eq(b.readDoubleLE(off(target)),value);eq(b.readUInt32LE(off(target)+12),0);}
 for(const call of [0x1ae9f0a,0x1aea3ca]){const r=call+e.d;eq(bytes(r,1).toString('hex'),'e8');eq(r+5+b.readInt32LE(off(r)+1),e.helper);}
 const fields=new Set();for(let r=e.helper;r<e.end-7;++r){const o=off(r),p=b[o]>=0x40&&b[o]<=0x4f?1:0;if(b[o+p]!==0x8b||(b[o+p+1]&0xc7)!==5)continue;try{const target=r+6+p+b.readInt32LE(o+p+2),name=Number(b.readBigUInt64LE(off(target-8)))-0x140000000,start=off(name),end=b.indexOf(0,start);if(end-start<100){const s=b.toString('ascii',start,end);if(/^[a-z_][a-z_0-9]*$/.test(s))fields.add(s);}}catch{}}
 eq([...fields].sort(),['diff_fsa','fca_points','perhseporushennya']);
}
console.log('PASS '+checks+' paired FSA source guards; native RNG/helper NOT executed');
