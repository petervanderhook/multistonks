// Original-file source proof only; no process access or native calls.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const root=path.resolve(__dirname,'..'),output=path.join(root,'build/world-producer');let checks=0;
function check(value,message){assert(value,message);++checks;}
const hash=bytes=>crypto.createHash('sha256').update(bytes).digest('hex'),hx=value=>'0x'+value.toString(16);
function load(file){
 const bytes=fs.readFileSync(file),pe=bytes.readUInt32LE(60),st=pe+24+bytes.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<bytes.readUInt16LE(pe+6);++i){const p=st+40*i;sections.push({name:bytes.toString('ascii',p,p+8).replace(/\0/g,''),r:bytes.readUInt32LE(p+12),o:bytes.readUInt32LE(p+20),n:bytes.readUInt32LE(p+16)});}
 const raw=(r,n)=>{const s=sections.find(s=>r>=s.r&&r+n<=s.r+s.n);assert(s);return bytes.subarray(s.o+r-s.r,s.o+r-s.r+n);};
 const rel=(r,n,o)=>r+n+raw(r,n).readInt32LE(o);
 const str=r=>{let n=0;while(raw(r+n,1)[0]){assert(++n<160);}return raw(r,n).toString('ascii');};
 const body=r=>{const pd=sections.find(s=>s.name==='.pdata');for(let p=pd.o;p<pd.o+pd.n;p+=12)if(bytes.readUInt32LE(p)===r){const end=bytes.readUInt32LE(p+4);return {start:hx(r),length:end-r,sha256:hash(raw(r,end-r))};}throw Error('No function entry '+hx(r));};
 return {raw,rel,str,body,textHash:hash(raw(sections.find(s=>s.name==='.text').r,sections.find(s=>s.name==='.text').n))};
}
const rows=[];
for(const edition of ['gog','steam']){
 const steam=edition==='steam',e=load(steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.join(root,'.local/original-assets/gog-0.11.0.3/STONKS-9800.exe'));
 check(e.textHash===(steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159'),'supported original whole text');
 const d=steam?0x33189:0,at=r=>r+d,call=r=>{check(e.raw(r,1)[0]===0xe8,'actual direct call '+hx(r));return e.rel(r,5,1);};
 const exact=(r,hex)=>check(e.raw(r,hex.length/2).toString('hex')===hex,'exact instruction '+hx(r));
 const field=(r,name)=>{check(['8b15','8b05'].includes(e.raw(r,2).toString('hex')),'actual native field-ID load');const m=e.rel(r,6,2);const p=Number(e.raw(m-8,8).readBigUInt64LE())-0x140000000;check(e.str(p)===name,'actual field '+name);return hx(m);};
 const positiveRange=call(at(0x1c673e2)),negativeRange=call(at(0x1c67769));check(positiveRange===negativeRange,'same native RNG range service');
 const addDouble=call(at(0x1c673f2)),addInt=call(at(0x1c676a3)),subtract=call(at(0x1c6730e));check(subtract===call(at(0x1c6778f)),'same native REAL subtract family');
 const positiveRound=call(at(0x1c67263)),negativeRound=call(at(0x1c6760e));check(positiveRound===negativeRound,'same bounded round dispatch');
 const equal=call(at(0x1c66eb9)),greater=call(at(0x1c66ee4)),lessEqual=call(at(0x1c66f49)),less=call(at(0x1c66feb));
 exact(equal+0x33,'0f94c3');exact(greater+0x3c,'0f9fc3');exact(lessEqual+0x3c,'0f9ec3');exact(less+0x3c,'0f98c3');
 check(call(at(0x1c6726d))===greater&&call(at(0x1c67618))===less,'effect signs use exact native comparisons');
 field(at(0x1c66e94),'holyday');field(at(0x1c66ef0),'myweekday');
 exact(at(0x1c66f3c),'ba03000000');exact(at(0x1c66fde),'ba06000000');
 for(const r of [0x1c66f6e,0x1c67001]){exact(at(r),'0f84');check(e.rel(at(r),6,2)===at(0x1c726da),'original outer/weekday gate skips this complete producer');}
 exact(at(0x1c67089),'0f84');check(e.rel(at(0x1c67089),6,2)===at(0x1c7177e),'native zero-price gate');
 const compareEpsilon=e.rel(greater+31,8,4);check(e.raw(compareEpsilon,8).readDoubleLE()===0.00001,'exact native inclusive comparison epsilon');
 field(at(0x1c6723b),'round');field(at(0x1c675e6),'round');
 const metadata=[];for(const [r,n]of [[0x1c671a6,'company_hype_effect'],[0x1c6734e,'company_hype_effect'],[0x1c673b1,'company_hype'],[0x1c67424,'company_hype'],[0x1c67551,'company_hype_effect'],[0x1c676d5,'company_hype_effect'],[0x1c67738,'company_hype'],[0x1c677cf,'company_hype']])metadata.push({at:hx(at(r)),name:n,metadata:field(at(r),n)});
 const literals=[];for(const [r,want]of [[0x1c673d2,0.021],[0x1c673da,0.0015],[0x1c67759,0.02],[0x1c67761,0.001]]){const p=e.rel(at(r),8,4),value=e.raw(p,8).readDoubleLE();check(value===want,'exact RNG range literal');literals.push({at:hx(at(r)),rva:hx(p),bits:e.raw(p,8).toString('hex'),value});}
 exact(at(0x1c67277),'0f84');check(e.rel(at(0x1c67277),6,2)===at(0x1c67445),'first condition joins next independent IF');
 exact(at(0x1c67622),'0f84');check(e.rel(at(0x1c67622),6,2)===at(0x1c677f0),'second condition skips only second effect branch');
 exact(at(0x1c672eb),'ba01000000');const ctor=call(at(0x1c672f8));exact(ctor,'660f6ec2488bc1f30fe6c0c7410c00000000f20f1101c3');
 exact(at(0x1c67696),'ba01000000');
 // Actual numeric helpers: REAL += DOUBLE; REAL += signed integer; REAL -= REAL.
 exact(addDouble+0x7c,'f20f580bf20f110b');exact(addInt+0x84,'660f6ec2f30fe6c0f20f5803f20f1103');exact(subtract+0x187,'f20f100b488bc3f20f5cc8f20f110b');
 // Registration binds the native name round to the exact builtin wrapper.
 const registration=steam?0x2344764:0x2314054;exact(registration,'488d15');exact(registration+7,'488d0d');
 const builtinRound=e.rel(registration,7,3);check(e.str(e.rel(registration+7,7,3))==='round','actual native round registration');
 const roundArgument=call(builtinRound+0x1c);exact(roundArgument+0x31,'8b8c82');
 const argumentTable=e.raw(roundArgument+0x34,4).readUInt32LE();check(e.raw(argumentTable,4).readUInt32LE()===roundArgument+0x3d,'REAL round argument selects raw DOUBLE load');exact(roundArgument+0x3d,'f20f1003');
 const integerRound=call(builtinRound+0x3d),rint=call(integerRound+0x25);exact(builtinRound+0x42,'0f57c0f2480f2ac0f20f1103');
 exact(rint+0x1e,'e9');const sseRound=e.rel(rint+0x1e,5,1);exact(sseRound,'660f3a0bc004c3');
 const getMode=call(rint+0x50),getControl=call(getMode+4);exact(getControl,'0fae5c2408');
 exact(getControl+0x4e,'2500600000'); // MXCSR6000 rounding bits.
 // The finite range helper is one unit draw followed by separate MULSD/ADDSD.
 const unit=call(positiveRange+0x32);exact(positiveRange+0x37,'f20f59c60f28742430f20f58c7');
 const scale=e.rel(unit+0x27,8,4);check(e.raw(scale,8).readDoubleLE()===2**-32,'native UINT32 unit factor exactly2^-32');
 exact(unit+0x20,'8bc0f2480f2ac0');const rawRng=call(unit+0x18);
 rows.push({edition,sourceTextSha256:e.textHash,stage:{start:hx(at(0x1c6716f)),end:hx(at(0x1c677f0)),sha256:hash(e.raw(at(0x1c6716f),0x681))},metadata,literals,
  functions:[['range',positiveRange],['unit',unit],['rawRng',rawRng],['round',builtinRound],['roundArgument',roundArgument],['integerRound',integerRound],['rint',rint],['sseRound',sseRound],['roundingMode',getMode],['sseControl',getControl],['equal',equal],['greater',greater],['less',less],['lessEqual',lessEqual],['addDouble',addDouble],['addInt',addInt],['subtract',subtract]].map(([name,start])=>({name,...(name==='sseRound'?{start:hx(start),length:7,sha256:hash(e.raw(start,7)),leafBytesOnly:true}:name==='sseControl'?{start:hx(start),length:0x60,sha256:hash(e.raw(start,0x60)),reviewedPrefixOnly:true}:e.body(start))}))});
}
const cpp=fs.readFileSync(path.join(__dirname,'company-hype-effects.cpp'),'utf8');
for(const forbidden of ['_mm_setcsr','CallBuiltin','CallGameScript','MmCreateHook','variable_global_set','variable_instance_set','rand(','srand(','std::round(','std::fma('])check(!cpp.includes(forbidden),'no mutation/arbitrary execution/substituted arithmetic '+forbidden);
check(cpp.includes('_mm_mul_sd')&&cpp.includes('_mm_add_sd')&&cpp.includes('_mm_sub_sd'),'explicit separate native scalar SSE arithmetic');
check(cpp.includes('#pragma float_control(precise,on,push)')&&cpp.includes('#pragma fenv_access(on)'),'production source preserves runtime FP environment under main default flags');
fs.mkdirSync(output,{recursive:true});fs.writeFileSync(path.join(output,'hype-source-proof.json'),JSON.stringify({schema:1,checks,sourceOnly:true,actualNativeExecution:false,nativeDifferentialComplete:false,completeCompanyDay:false,rows},null,2)+'\n');
console.log('PASS '+checks+' paired native hype-stage source checks; no native execution');
