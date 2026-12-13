// Read-only paired-original proof. Never executes or patches the native game.
const fs=require('node:fs'),assert=require('node:assert/strict'),crypto=require('node:crypto');
let checks=0;function eq(a,b){assert.deepEqual(a,b);++checks;}
for(const e of [
 {file:process.argv[2]||'tools/native-bridge/build/smoke-gog/STONKS-9800.exe',delta:0,text:'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',body:'9ab33ae560581e9d12739cd1b8845514b895950b5cca5a3693843f56e5d33b8b'},
 {file:process.argv[3]||'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe',delta:0x31d90,text:'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',body:'eaf49487f8263ff308af1b4e4e01df55170a28ba018cd38abcd3bd2c5d1cbc6f'}]){
 const b=fs.readFileSync(e.file),pe=b.readUInt32LE(60),sh=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=sh+40*i;sections.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20)});}
 const off=r=>{const s=sections.find(s=>r>=s.r&&r<s.r+s.n);assert.ok(s);return s.o+r-s.r;};const bytes=(r,n)=>b.subarray(off(r),off(r)+n);const hash=x=>crypto.createHash('sha256').update(x).digest('hex');
 const t=sections.find(s=>s.name==='.text');eq(hash(b.subarray(t.o,t.o+t.n)),e.text);
 eq(hash(bytes(0x187c780+e.delta,0x1881f6d-0x187c780)),e.body);
 const field=(r,name)=>{r+=e.delta;const p=off(r);eq(b[p],0x8b);const target=r+6+b.readInt32LE(p+2);const address=Number(b.readBigUInt64LE(off(target-8)))-0x140000000;const o=off(address),end=b.indexOf(0,o);eq(b.toString('ascii',o,end),name);};
 for(const [r,name]of [[0x187d48a,'company_ac'],[0x187d803,'company_short'],[0x188052c,'company_ac_average'],[0x18806cd,'company_ac_bought_number'],[0x18807ab,'company_ac_bought_number'],[0x1880905,'company_pending_shares'],[0x1880a5f,'company_pending_own'],[0x1880bb9,'company_day_sold'],[0x1880dae,'company_kupleno'],[0x1880e7c,'company_kupleno'],[0x1880fd8,'company_riznycya'],[0x1881199,'company_fsa_floor']])field(r,name);
 const helperDelta=e.delta?0x2b90:0;
 for(const [call,to]of [[0x187d44a,0x2488e0],[0x187e7c6,0x248570],[0x18804b6,0x248a70],[0x18804ca,0x2487d0],[0x1880868,0x248a70],[0x1880b1c,0x248a70],[0x1880f3c,0x248a70],[0x18810bf,0x248a70]]){const r=call+e.delta;eq(bytes(r,1).toString('hex'),'e8');eq(r+5+b.readInt32LE(off(r)+1),to+helperDelta);}
 // Proved REAL multiplication/division, not labels inferred from call names.
 eq(bytes(0x24896a+helperDelta,4).toString('hex'),'f20f5903');
 eq(bytes(0x2485d5+helperDelta,4).toString('hex'),'f20f5ec8');
 for(const [r,name]of [[0x187d791,'round'],[0x187ea8f,'ceil'],[0x188065d,'ceil'],[0x1880895,'round'],[0x18809ef,'round'],[0x1880b49,'round'],[0x1880d11,'ceil'],[0x1880f69,'round'],[0x1881104,'round']])field(r,name);
 // Native UI cache branch uses actual object asset62. Adapter requires absent.
 eq(bytes(0x18811ea+e.delta,5).toString('hex'),'ba3e000000');
}
console.log('PASS '+checks+' paired native corporate-action source guards; adapter remains unwired');
