// Pinned original code only. No process, engine, save or network access.
const fs=require('node:fs'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const profiles=[
 {edition:'Steam',file:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe',hash:'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',entry:0x1b16680,loop:0x1b17089,tab:0x1b17455,eq:0x1b1746c,eqfn:0x24ba00,delta:0x1b173b5,add:0x1b174ea,addfn:0x24aba0,held:0x1b17517,set:0x1b17524,setfn:0x230b800,impact:0x1b1778a,impactfn:0x195fb50,cash:0x1b1c0f5,cashfn:0xa3ed90},
 {edition:'GOG',file:'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe',hash:'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',entry:0x1ae3560,loop:0x1ae3f69,tab:0x1ae4335,eq:0x1ae434c,eqfn:0x248e70,delta:0x1ae4295,add:0x1ae43ca,addfn:0x248010,held:0x1ae43f7,set:0x1ae4404,setfn:0x22db0f0,impact:0x1ae466a,impactfn:0x192ddc0,cash:0x1ae8fd5,cashfn:0xa2f8b0}
];
const expectedPrologue='488954241048894c2408555356574154415541564157488dac24e8ecffffb818';
for(const p of profiles){const b=fs.readFileSync(p.file),pe=b.readUInt32LE(60),head=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);++i){const q=head+40*i;ss.push({name:b.toString('ascii',q,q+8).replace(/\0/g,''),r:b.readUInt32LE(q+12),n:b.readUInt32LE(q+16),o:b.readUInt32LE(q+20)});}
 const off=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n).toString('hex');
 const str=r=>{const q=off(r),e=b.indexOf(0,q);assert(e>=q&&e-q<240);return b.toString('utf8',q,e);};
 const text=ss.find(s=>s.name==='.text');assert.equal(crypto.createHash('sha256').update(b.subarray(text.o,text.o+text.n)).digest('hex'),p.hash);
 assert.equal(raw(p.entry,32),expectedPrologue,'Exact native two-instance event ABI prologue');
 function field(r,name){assert.equal(raw(r,2),'8b15');const t=r+6+b.readInt32LE(off(r)+2);assert.equal(str(Number(b.readBigUInt64LE(off(t-8)))-0x140000000),name);}
 function call(r,target){assert.equal(raw(r,1),'e8');assert.equal(r+5+b.readInt32LE(off(r)+1),target);}
 assert.equal(raw(p.loop,5),'ba1e000000','Whole native basket loops literal30');
 field(p.tab,'vkladka');assert.equal(raw(p.eq-5,2),'33d2','Long branch compares tab against zero');call(p.eq,p.eqfn);
 field(p.delta,'comp_ac_buy');call(p.add,p.addfn);field(p.held,'company_ac');call(p.set,p.setfn);call(p.impact,p.impactfn);call(p.cash,p.cashfn);
 assert(p.entry<p.delta&&p.delta<p.add&&p.add<p.set&&p.set<p.impact&&p.impact<p.cash,'Guard at entry precedes holding, impact and cash writes');
 console.log(JSON.stringify({edition:p.edition,status:'PASS',event:'o_birza.Other10',entry:p.entry.toString(16),basketRows:30,quantity:'signed comp_ac_buy delta',longTab:0,guard:'whole event preentry, no trampoline/hook installed by helper'}));
}
