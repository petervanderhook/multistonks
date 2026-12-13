// Read-only original-PE proof: no game/engine/native-save invocation.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');let checks=0;
const check=(yes,label)=>{assert(yes,label);checks++;},eq=(a,b,label)=>{assert.deepEqual(a,b,label);checks++;};
const cpp=fs.readFileSync(path.join(__dirname,'native-retired-world-cpi-public.cpp'),'utf8'),inc=fs.readFileSync(path.join(__dirname,'native-retired-world-cpi-public-pins.inc'),'utf8');
const pins=[...inc.matchAll(/\{"([^"]+)",0x([a-f0-9]+),0x([a-f0-9]+),(\d+),"([a-f0-9]{64})","([a-f0-9]{64})"\}/g)];eq(pins.length,27,'only proven-unreachable trace excluded; all caller bodies retained');check(!pins.some(p=>p[1]==='gml_Script_trace'),'trace is unreachable rather than hash-waived');
for(const steam of [false,true]){
 const b=fs.readFileSync(steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.join(__dirname,'../build/smoke-gog/STONKS-9800.exe')),pe=b.readUInt32LE(60),head=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=head+40*i;sections.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),o:b.readUInt32LE(p+20),n:b.readUInt32LE(p+16)});}
 const off=r=>{const s=sections.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n),hash=x=>crypto.createHash('sha256').update(x).digest('hex'),str=r=>{const p=off(r),end=b.indexOf(0,p);assert(end>=p&&end-p<256);return b.toString('ascii',p,end);};
 const text=sections.find(s=>s.name==='.text'),pdata=sections.find(s=>s.name==='.pdata');eq(hash(raw(text.r,text.n)),steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159','pinned original text');
 const functions=new Map();for(let p=pdata.o;p<pdata.o+pdata.n;p+=12)functions.set(b.readUInt32LE(p),b.readUInt32LE(p+4));
 const named=start=>{const end=functions.get(start);if(!end)return null;for(let r=start;r<Math.min(end-7,start+0x400);r++){const p=off(r);if((b[p]===0x48||b[p]===0x4c)&&b[p+1]===0x8d&&(b[p+2]&0xc7)===5)try{const n=str(r+7+b.readInt32LE(p+3));if(n.startsWith('gml_'))return n;}catch{}}return null;};
 const entries=new Map(pins.map(p=>[parseInt(p[steam?3:2],16),p[1]])),fieldNames=new Map();
 for(const p of pins){const start=parseInt(p[steam?3:2],16),size=Number(p[4]),name=p[1];eq(functions.get(start)-start,size,'whole original function extent');eq(hash(raw(start,size)),p[steam?6:5],'whole original function SHA');eq(named(start),name,'exact native metadata name');
  const fields=[];for(let r=start;r<start+size-7;r++){const at=off(r);if(b[at]===0xe8&&name!=='gml_Script_create_notification'){const target=r+5+b.readInt32LE(at+1),child=named(target);if(child){if(child==='gml_Script_trace'){eq(name,'gml_Script_realfix','only omitted trace edge is the typed unreachable realfix error path');eq(r,steam?0xc1b106:0xc0a036,'exact error trace edge');}else eq(entries.get(target),child,'every direct named reachable callee pinned; notification captured at exact boundary');}}
   if(b[at]===0x8b&&(b[at+1]===0x15||b[at+1]===5))try{const m=r+6+b.readInt32LE(at+2),field=str(Number(b.readBigUInt64LE(off(m-8)))-0x140000000);if(/^[\w@]+$/.test(field))fields.push(field);}catch{}}
  fieldNames.set(name,new Set(fields));if(name!=='gml_Script_create_notification')for(const forbidden of ['otpuskdays','money','dolg','rashod','dohod','suppress_notifications','random','irandom','random_range','random_set_seed','instance_create','instance_destroy'])check(!fields.includes(forbidden),'no direct native private/RNG/UI metadata outside skipped callee');
 }
 const coreFields=fieldNames.get('gml_Script_inflation_month_tick');for(const n of ['cpi_month','cpi_rate','cpi','cpi_year_start','cpi_year_month','cpi_last_year_growth','mode'])check(coreFields.has(n),'native complete monthly/annual fixed globals');check(!coreFields.has('cpi_idle_month'),'idle watermark not mutated/read by monthly core');check(fieldNames.get('gml_Script_inflation_ensure').has('cpi_idle_month'),'idle ensure precondition explicit');check(fieldNames.get('gml_Script_create_notification').has('otpuskdays'),'vacation gate lives in excluded notification');
 const d=steam?0x31d90:0,at=r=>r+d,call=(r,target)=>{eq(raw(r,1).toString('hex'),'e8','native exact call');eq(r+5+b.readInt32LE(off(r)+1),target,'native exact target');};
 call(at(0x197666a),steam?0x555a60:0x5534f0);eq(raw(at(0x1976659),6).toString('hex'),'41b90a000000','actual ten notification arguments');
 eq(raw(at(0x197666f),7).toString('hex'),'c745904d010000','caller ignores notification output and continues to native own result');
 // Whole native annual title/body construction uses undefined defaults, no
 // action callback supplied. The component rechecks every actual argument.
 const undef=steam?0x3484d80:0x34547c0; // Locate from the actual first default copy instead of assuming pool delta.
 const lea=at(0x1976346),target=lea+7+b.readInt32LE(off(lea)+3);check(target>0,'actual undefined singleton address');eq(b.readUInt32LE(off(target)+12),5,'native unused argument singleton VALUE_UNDEFINED');void undef;
 eq(raw(at(0x1975e38),2).toString('hex'),'0f84','native January branch kept intact');eq(at(0x1975e38)+6+b.readInt32LE(off(at(0x1975e38))+2),at(0x197666f),'nonJanuary bypasses annual branch');
 // All reachable scripts except txt have NO direct autotest flag reference.
 // txt caches its read-only accessor and uses that pointer only as the bool
 // predicate which bypasses the entire debug comparison branch.
 for(const [name,fields]of fieldNames)if(name!=='gml_Script_txt')check(!fields.has('autotest_txt_identity'),'no callee changes or dispatches autotest flag');
 eq(raw(at(0x18c9f0f),4).toString('hex'),'41ff5008','autotest metadata uses read accessor +8, not setter');
 eq(raw(at(0x18c9f13),7).toString('hex'),'48898570010000','cache exact flag pointer');eq(raw(at(0x18caaa9),7).toString('hex'),'488b8d70010000','read same cached flag');
 eq(raw(at(0x18caab7),2).toString('hex'),'0f84','false flag bypasses identity branch');eq(at(0x18caab7)+6+b.readInt32LE(off(at(0x18caab7))+2),at(0x18caedc),'complete false branch exit after compare call');
 // Actual native ramen output is REAL: round's registered implementation
 // writes REAL kind unconditionally, and REAL*INT32 preserves that kind.
 const round=steam?0x233f560:0x230ee50,isReal=steam?0x233de50:0x230d740,mul=steam?0x24b470:0x2488e0;
 const helperPins=[[round,104,'556a628fb75124807959a9946bb7b14b0140a36bda43d36b641f6a579804e597'],[isReal,33,'aa8217704555566b1ed6df5a7b56c422ff256741819035f674f1fbb7ce1ecfbe'],[mul,388,steam?'139a0926392cbb34544a8c2c7d7f519b295f7ba7912e5d8dbc930addea39130f':'c3762d0193af93168977578f5f21fa91285d299cdc386b9078e06b293b884be6']];
 for(const [r,n,h]of helperPins){eq(hash(raw(r,n)),h,'full original numeric helper pin');check(cpp.includes(h),'numeric helper pinned at runtime');}
 eq(raw(round+9,7).toString('hex'),'c7410c00000000','round always writes kind REAL0 before any branch');eq(raw(isReal+14,3).toString('hex'),'39500c','is_real checks actual numeric kind0');
 eq(raw(mul+0x3f,2).toString('hex'),'7435','REAL left takes kind-preserving multiplication branch');eq(raw(mul+0x173,11).toString('hex'),'f20f5903488bc3f20f1103','REAL*converted INT32 writes only payload, preserves kind0');
 call(at(0x197503e),mul);eq(raw(at(0x1975028),14).toString('hex'),'c745cb07000000c745bf0a000000','native ramen multiply right argument INT32 ten');
 call(at(0x19771ca),steam?0x19a6ba0:0x1974e10);eq(raw(at(0x19771cf),7).toString('hex'),'488bd0488d4df0','actual ramen return copied into local argument0 storage');call(at(0x19771d6),steam?0xffa90:0xfcf10);
 call(at(0x1977287),steam?0x18c4630:0x18928a0);eq(raw(at(0x19771df),4).toString('hex'),'488945a0','argument0 points at actual ramen result');
 eq(raw(at(0x1892bf8),2).toString('hex'),'0f85','is_real true skips realfix entirely');eq(at(0x1892bf8)+6+b.readInt32LE(off(at(0x1892bf8))+2),at(0x1892c8b),'no realfix or trace can execute for native REAL ramen argument');
 // A trace body patched by the independent timing owner does not change ANY
 // supported-route pin. A patch to a live caller must still reject.
 const runtimePinsMatch=copy=>pins.every(p=>hash(copy.subarray(off(parseInt(p[steam?3:2],16)),off(parseInt(p[steam?3:2],16))+Number(p[4])))===p[steam?6:5])&&helperPins.every(([r,n,h])=>hash(copy.subarray(off(r),off(r)+n))===h);
 const patched=Buffer.from(b),trace=steam?0x9ac360:0x99ea30;patched.fill(0x90,off(trace),off(trace)+16);patched[off(trace)]=0xe9;check(runtimePinsMatch(patched),'owned trace-entry patch is irrelevant ONLY on proved unreachable supported route');patched[off(at(0x1892bf8))]^=1;check(!runtimePinsMatch(patched),'reachable kind guard mutation still rejected');
}
for(const token of ['_ReturnAddress()','other==self','count==10','args[i]->m_Kind==VALUE_UNDEFINED','Clock(RValue(authority->current.controller))==day->afterAssets','s.Private()==privateBefore','Copy(s.Global("cpi_idle_month"))==Copy(idle)','result=RValue();','s->original(self,other,result,count,args)','impl_.release()'])check(cpp.includes(token),'bounded trusted actual native lease/copy/lifetime gate');
for(const forbidden of ['variable_global_set','variable_instance_set','MmRemoveHook','MmDisableHook','random_set_seed','CallGameScript'])check(!cpp.includes(forbidden),'no broad setters/native replay/unload or RNG');
const run=cpp.slice(cpp.indexOf('Result NativeRetiredWorldPublicCpi::RunDay'),cpp.indexOf('RValue& NativeRetiredWorldPublicCpi::Notification'));
check(run.indexOf('if(!s.DebugSupported())')<run.indexOf('s.order.Begin(a,day)')&&run.indexOf('s.order.Begin(a,day)')<run.indexOf('s.monthCore('),'unsupported debug flags reject before any month/economic entry');check(run.indexOf('Need(s.DebugSupported());s.Current();')>run.indexOf('s.monthCore('),'fresh post-original flag guard retained');
console.log(`PASS ${checks} paired full-family/public-CPI boundary guards`);
