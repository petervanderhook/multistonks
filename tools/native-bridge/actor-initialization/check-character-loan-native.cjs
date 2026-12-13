// Paired native fresh-loan opening proof. Reads pinned originals only; no GML.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
let checks=0;const proof=[];const eq=(a,b,label)=>{assert.deepEqual(a,b,label);checks++;};
for(const steam of [false,true]){
 const file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.resolve(__dirname,'../build/smoke-gog/STONKS-9800.exe');
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),sh=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=sh+i*40;sections.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20)});}
 const off=r=>{const s=sections.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;};
 const raw=(r,n)=>b.subarray(off(r),off(r)+n).toString('hex'),sha=x=>crypto.createHash('sha256').update(x).digest('hex');
 const str=r=>{const p=off(r),end=b.indexOf(0,p);assert(end>=p&&end-p<200);return b.toString('ascii',p,end);};
 const text=sections.find(s=>s.name==='.text');eq(sha(b.subarray(text.o,text.o+text.n)),steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159','exact original .text');
 const bytes=(r,hex,label)=>eq(raw(r,hex.length/2),hex,label);
 const call=(r,t)=>{eq(b[off(r)],0xe8,'direct call opcode');eq(r+5+b.readInt32LE(off(r)+1),t,'exact native callee');};
 function field(r,name){eq(b[off(r)]===0x8b&&(b[off(r)+1]&0xc7)===5,true,'native metadata instruction');const target=r+6+b.readInt32LE(off(r)+2);eq(str(Number(b.readBigUInt64LE(off(target-8)))-0x140000000),name,'exact native field/builtin');}
 const loan=r=>r+(steam?0x110d0:0),bond=r=>r+(steam?0x2570:0),op=r=>r+(steam?0x2b90:0),gostart=r=>r+(steam?0xd5e0:0);
 const bodies=[['loan_add_debt',0xc67b10,0xc6895c],['loan_new',0xc61690,0xc61caf],['loan_struct',0xc61310,0xc6168e],['loan_inst',0xc61cb0,0xc61eaf],['loan_tracker_init',0xc66200,0xc66656],['loan_sync_dolg',0xc66660,0xc66bd0],['loan_month_key',0xc60590,0xc609a8]];
 const hashes=bodies.map(([name,start,end])=>({name,rva:loan(start),bytes:end-start+1,sha256:sha(b.subarray(off(loan(start)),off(loan(end))+1))}));
 // Gostart supplies the native debt effect and the fixed explicit .03 rate.
 call(gostart(0x869ec9),loan(0xc67b10));
 field(gostart(0x869e72),'money_debt');bytes(gostart(0x869e8f),'488d15','fixed explicit opening rate operand');
 const rate=gostart(0x869e8f)+7+b.readInt32LE(off(gostart(0x869e8f))+3);eq(b.readDoubleLE(off(rate)),0.03,'Gostart explicit native loan rate');eq(b.readUInt32LE(off(rate)+12),0,'opening rate is REAL');
 // Four supplied arguments: positive principal, explicit rate, REAL36 term,
 // and actual native bonds_today. No loan_rate_offer fallback is projected.
 call(loan(0xc684b1),bond(0x3d83c0));call(loan(0xc68605),loan(0xc61690));bytes(loan(0xc685f4),'41b904000000','loan_new receives four actual arguments');
 bytes(loan(0xc685aa),'488d15','fixed term operand');const term=loan(0xc685aa)+7+b.readInt32LE(off(loan(0xc685aa))+3);eq(b.readDoubleLE(off(term)),36,'fixed native term36');eq(b.readUInt32LE(off(term)+12),0,'term is REAL');
 field(loan(0xc68630),'array_push');call(loan(0xc68724),loan(0xc66200));call(loan(0xc68771),loan(0xc66660));
 for(const [r,name] of [[0xc613ec,'p0'],[0xc61436,'p'],[0xc6146d,'r'],[0xc614a5,'n'],[0xc614dd,'left'],[0xc6151d,'inst'],[0xc6155d,'ppaid'],[0xc61591,'acc'],[0xc615c5,'iss'],[0xc615fb,'bills'],[0xc6162e,'od']])field(loan(r),name);
 for(const [r,hex] of [[0xc61417,'498b16'],[0xc61452,'498b5608'],[0xc6148a,'498b5610'],[0xc614c2,'498b5618'],[0xc614fa,'498b5620'],[0xc6153a,'498b5628'],[0xc615e2,'498b7630']])bytes(loan(r),hex,'constructor actual argument ordinal');
 bytes(loan(0xc61583),'33c0418944240c49890424','ppaid typed REAL0');bytes(loan(0xc615b7),'33c0418944240c49890424','acc typed REAL0');
 bytes(loan(0xc61621),'4533f64489760c4c8936','bills typed REAL0 and zero register retained');
 bytes(loan(0xc61653),'4489770c4c8937','od typed REAL0 from zero register');
 bytes(loan(0xc61975),'488b10','principal argument copied as p0');bytes(loan(0xc619a4),'488b10','same principal copied as p');bytes(loan(0xc619d3),'488b5008','explicit rate copied');
 bytes(loan(0xc619f3),'488d44244848894560488d44244848894568','same bounded month count supplies n and left');
 bytes(loan(0xc61ae6),'488d442448488945e8','installment closure captures actual month count');bytes(loan(0xc61d4b),'4c8b7328','closure reads captured month count');
 call(loan(0xc61d8c),op(0x248570));field(loan(0xc61e16),'ceil');bytes(op(0x2485d5),'f20f5e','REAL division opcode');
 // Tracker init tests CURRENT native day >0, then floor(loan_accr_day)<=0.
 // loan_close_key is a destination, never this initialization predicate.
 field(loan(0xc662a7),'loan_accr_day');bytes(loan(0xc662b0),'4c8bf8','accrual owner retained in r15');field(loan(0xc662bd),'loan_close_key');
 call(loan(0xc66305),bond(0x3d83c0));bytes(loan(0xc663b2),'400f9fc6','current native day strict greater zero');bytes(loan(0xc66429),'498bd7','predicate reads accrual owner');
 const accrualComparison=steam?0x102630:0xffab0;
 call(loan(0xc6646e),bond(0x3d8680));field(loan(0xc66490),'floor');call(loan(0xc664b2),accrualComparison);bytes(accrualComparison+0x3c,'0f9ec3','floored accrual <=0, not <0');
 bytes(loan(0xc66531),'498bcf','write current day to same actual accrual owner');call(loan(0xc6659f),loan(0xc60590));bytes(loan(0xc665a7),'488b4d5f','write month key to independently retained close owner');
 field(loan(0xc66726),'dolg');field(loan(0xc66910),'p');field(loan(0xc6698d),'acc');call(loan(0xc669dd),op(0x248010));call(loan(0xc669eb),op(0x248010));
 // Calendar helpers use native current civil date and Unix-day epoch719468.
 field(bond(0x3d8233),'date_get_year');field(bond(0x3d8272),'date_get_month');field(bond(0x3d82ac),'date_get_day');call(bond(0x3d82f5),bond(0x3d5e40));
 bytes(bond(0x3d6b62),'c74424506cfa0a00','Gregorian day epoch719468');call(bond(0x3d6b74),op(0x2482b0));
 bytes(bond(0x3d61cc),'c744246090010000','Gregorian400 year era');bytes(bond(0x3d67ec),'c74424506d010000','365 days per ordinary year');bytes(bond(0x3d6a90),'c7442450b13a0200','Gregorian146097 day era');
 call(loan(0xc6068b),bond(0x3d6d60));bytes(loan(0xc60794),'c74424400c000000','year multiplied12');call(loan(0xc607a5),op(0x2488e0));call(loan(0xc60864),op(0x248010));call(loan(0xc608b3),op(0x2482b0));
 proof.push({edition:steam?'Steam':'GOG',bodies:hashes,source:'fresh empty-loans branch only; term36; ceil(p/36); tracker floor(accrual)<=0; no wallet principal credit',nativeCallsInvoked:false,authorityGranted:false});
}
const output=path.join(__dirname,'build/character-loan-native-proof.json');fs.mkdirSync(path.dirname(output),{recursive:true});fs.writeFileSync(output,JSON.stringify({checks,proof},null,2)+'\n');console.log(checks+' paired native fresh-loan opening guards PASS');
