// Read-only pinned original proof. No native invocation or private save reads.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');let checks=0;
const eq=(a,b,label)=>{assert.deepEqual(a,b,label);checks++;};
const source=fs.readFileSync(path.join(__dirname,'native-client-checkpoint-load.cpp'),'utf8');
for(const steam of [false,true]){
 const b=fs.readFileSync(steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.join(__dirname,'../build/smoke-gog/STONKS-9800.exe')),pe=b.readUInt32LE(60),first=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=first+40*i;ss.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),o:b.readUInt32LE(p+20),n:b.readUInt32LE(p+16)});}
 const off=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n),sha=x=>crypto.createHash('sha256').update(x).digest('hex');
 const text=ss.find(s=>s.name==='.text');eq(sha(raw(text.r,text.n)),steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159','pinned executable');
 const call=(r,target)=>{eq(raw(r,1).toString('hex'),'e8','native direct call');eq(r+5+b.readInt32LE(off(r)+1),target,'exact native callee');};
 const field=(r,name)=>{eq(raw(r,2).toString('hex'),'8b15','native fixed field metadata');const m=r+6+b.readInt32LE(off(r)+2),p=off(Number(b.readBigUInt64LE(off(m-8)))-0x140000000);eq(b.toString('ascii',p,b.indexOf(0,p)),name,'exact field name');};
 const d=steam?0x331a0:0,at=r=>r+d;
 const hash=steam?'75dab6595bb22173d19fa0b82a57697f8e2eb6db1e43cc1f93a6c343acf2de8b':'f2dd6f20dcccd8bcab0b51f059adf0791f39026be89a24f42124adf35684a717';
 eq(sha(raw(at(0x1be97a0),76432)),hash,'whole Alarm1 unchanged');eq(source.includes(hash),true,'runtime full original pin');
 eq(raw(at(0x1bea7cc),6).toString('hex'),'41bf01000000','comparison threshold integer1');call(at(0x1bebc09),steam?0x24bae0:0x248f50);
 eq(raw(at(0x1bebc10),2).toString('hex'),'0f84','false predicate skips both counter clears');eq(at(0x1bebc10)+6+b.readInt32LE(off(at(0x1bebc10))+2),at(0x1bebccc),'whole counter block false exit');
 for(const r of [0x1bebc1d,0x1bebc78])eq(raw(at(r),2).toString('hex'),'33d2','native literal zero argument');
 for(const r of [0x1bebc26,0x1bebc81])call(at(r),steam?0xffb20:0xfcfa0);
 field(at(0x1bebc52),'company_rashod');field(at(0x1bebcad),'company_ac_bought_number');
 for(const r of [0x1bebc5f,0x1bebcba])call(at(r),steam?0x230b800:0x22db0f0);
 const ctor=steam?0xffb20:0xfcfa0;eq(raw(ctor+0x2c,22).toString('hex'),'660f6ec7488bc3f30fe6c0c7430c00000000f20f1103','native int-to-REAL constructor stores kind0 and exact positive zero');
 const menu=steam?0x21058b0:0x20d51a0,md=steam?0x30710:0;
 field(0x20d537a+md,'slot_picker_done');call(0x20d66c3+md,steam?0x237e1d0:0x234dac0);
 eq(raw(0x20d66b7+md,6).toString('hex'),'4533c94533c0','native title transition destroys actual menuSelf with zero arguments');
 const cleanup=steam?0x2111d20:0x20e1610;eq(sha(raw(cleanup,422)),steam?'bca61713fc359f2bee7a8e6c8ec3351344ccf322a252c70720d0cfbdf52ec549':'a3f7d1c84cd7f25f2916360b2fb91836443b6a2a144570ec5c3926ca2d8ae4cf','exact title Cleanup body');
 eq(menu<0x20d5698+md&&0x20d5698+md<0x20d66c3+md,true,'preset cash write precedes title transition');
}
for(const token of ['BeforeWarmupAlarm1','AfterWarmupAlarm1','before==*result_.observed','cell.kind==0','std::floor(held)==held','fields[10].values[i]={0,0};fields[11].values[i]={0,0};'])eq(source.includes(token),true,'explicit strict witnessed recipe');
console.log(`PASS ${checks} paired native warmup and menu lifecycle guards`);
