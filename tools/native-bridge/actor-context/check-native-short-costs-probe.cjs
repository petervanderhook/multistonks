// Paired original PE + actual production routing/closure guards. No native calls.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
let checks=0;const eq=(a,b,label)=>{assert.deepEqual(a,b,label);++checks;},ck=(v,label)=>eq(!!v,true,label);
const cpp=fs.readFileSync(path.join(__dirname,'native-short-costs-probe.cpp'),'utf8'),hpp=fs.readFileSync(path.join(__dirname,'native-short-costs-probe.hpp'),'utf8');
const pinsText=fs.readFileSync(path.join(__dirname,'native-short-costs-pins.inc'),'utf8');const pins=[...pinsText.matchAll(/\{"([^"]+)",0x([a-f0-9]+),0x([a-f0-9]+),(\d+),"([a-f0-9]{64})","([a-f0-9]{64})"\}/g)];eq(pins.length,17,'five script/two hook/four runtime/six numeric builtin pins');
const rows=[];
for(const steam of [false,true]){const b=fs.readFileSync(steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.resolve(__dirname,'../build/smoke-gog/STONKS-9800.exe')),pe=b.readUInt32LE(60),h=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);++i){const p=h+40*i;sections.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),o:b.readUInt32LE(p+20),n:b.readUInt32LE(p+16)});}
 const off=r=>{const s=sections.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n),sha=x=>crypto.createHash('sha256').update(x).digest('hex');
 const text=sections.find(s=>s.name==='.text');eq(sha(raw(text.r,text.n)),steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159','complete exact original build');
 for(const p of pins){const r=parseInt(p[steam?3:2],16),n=Number(p[4]),expected=p[steam?6:5],body=raw(r,n);eq(sha(body),expected,'whole reachable/supporting body '+p[1]);for(const index of [0,Math.floor(n/2),n-1]){const changed=Buffer.from(body);changed[index]^=1;ck(sha(changed)!==expected,'changed native bytes rejected '+p[1]);}}
 const call=(r,target)=>{eq(raw(r,1)[0],0xe8,'actual direct native call');eq(r+5+b.readInt32LE(off(r)+1),target,'exact native callee');};
 const field=(r,name)=>{eq(raw(r,1)[0],0x8b,'actual metadata load');const m=r+6+b.readInt32LE(off(r)+2),ptr=Number(b.readBigUInt64LE(off(m-8)))-0x140000000,o=off(ptr);eq(b.toString('ascii',o,b.indexOf(0,o)),name,'actual native fixed field');return m;};
 const scriptDelta=steam?0x31d90:0,at=r=>r+scriptDelta;
 const costs=field(at(0x183da46),'company_short_costs'),shorts=field(at(0x183da6b),'company_short');eq(costs,steam?0x353d890:0x34993b8,'actual costs runtime field ID location');eq(shorts,steam?0x3524570:0x347ede8,'actual shorts runtime field ID location');
 eq(raw(at(0x183da4c),3).toString('hex'),'ff5008','costs uses virtual Get+8, never destructor');eq(raw(at(0x183da71),4).toString('hex'),'41ff5008','shorts uses virtual Get+8');
 call(at(0x183fb6a),steam?0x186f740:0x183d9b0);call(at(0x183dbca),steam?0x3b2c90:0x3b0720);eq(raw(at(0x183dbba),6).toString('hex'),'41b902000000','array_index receives actual array and index');
 call(at(0x183fc8a),steam?0x230b800:0x22db0f0);field(at(0x183fc80),'company_short_costs');eq(raw(at(0x183fb10),3).toString('hex'),'0f57f6','exact original REALzero source');eq(raw(at(0x183fc55),9).toString('hex'),'448965bbf20f1175af','native write argument REAL0, not inferred coercion');eq(raw(at(0x183fc5e),7).toString('hex'),'c745cb06000000','actual global object wrapper kind6');
 // Strict supported index is REAL0. is_string's kind1 test is false, so
 // realfix2/string parser is never entered. realfix is called even for REAL;
 // its actual is_real true branch returns arg0 before parser/error/trace.
 const indexDelta=steam?0x2570:0,ia=r=>r+indexDelta,fixDelta=steam?0x110d0:0,fa=r=>r+fixDelta;
 eq(raw(ia(0x3b09a2),2).toString('hex'),'0f84','native nonstring branch');eq(ia(0x3b09a2)+6+b.readInt32LE(off(ia(0x3b09a2))+2),ia(0x3b0a32),'supported REAL bypasses realfix2');call(ia(0x3b0b5b),steam?0xc1aa50:0xc09980);
 eq(raw(fa(0xc09acb),2).toString('hex'),'7456','realfix actual REAL predicate false branch only enters parser');eq(raw(fa(0xc09b1e),1)[0],0xe9,'REAL early return branch');eq(fa(0xc09b1e)+5+b.readInt32LE(off(fa(0xc09b1e))+1),fa(0xc0a16a),'REAL path skips parser and trace body');
 const isReal=steam?0x233de50:0x230d740,isString=steam?0x233de80:0x230d770,isArray=steam?0x233d950:0x230d240,floor=steam?0x233d530:0x230ce20;
 eq(raw(isReal+14,3).toString('hex'),'39500c','is_real checks exact kind0');eq(raw(isString+14,4).toString('hex'),'83780c01','is_string exactkind1');eq(raw(isArray+14,4).toString('hex'),'83780c02','is_array exactkind2');eq(raw(floor+9,7).toString('hex'),'c7410c00000000','floor writes REAL output kind');
 const set=steam?0x230ae70:0x22da760,find=steam?0x22ee500:0x22bddf0,assign=steam?0x22e2990:0x22b2280;
 call(set+0x14d,find);eq(raw(set+0x152,5).toString('hex'),'4885c07533','owned nonnull Find bypasses allocating getL');call(set+0x185,steam?0x22ee250:0x22bdb40);call(set+0x196,assign);eq(set+0x152,steam?0x230afc2:0x22da8b2,'exact setter lookup RETURN is the only write route');
 // A trace detour is not a pin waiver: it is unreachable for the supported
 // REAL path above. Reachable caller mutation still breaks the strict pins.
 const match=copy=>pins.every(p=>sha(copy.subarray(off(parseInt(p[steam?3:2],16)),off(parseInt(p[steam?3:2],16))+Number(p[4])))===p[steam?6:5]);const changed=Buffer.from(b),trace=steam?0x9ac360:0x99ea30;changed.fill(0x90,off(trace),off(trace)+16);ck(match(changed),'unreachable trace hook does not invalidate proven REAL path');changed[off(fa(0xc09acb))]^=1;ck(!match(changed),'changed reachable REAL guard fails closed');
 rows.push({edition:steam?'Steam':'GOG',reset:steam?0x18717f0:0x183fa60,getCallers:[at(0x183da4f),at(0x183da75)],setterFindReturn:set+0x152,realRouteOnly:true});
}
for(const required of ['s.Pins(true);s.Global()','callbacks.conflictingProbeConfigured','MmHookExists(module,AverageHookName)','table[1]==base+Rva(GetPin,steam)&&table[2]==base+Rva(Runtime[0],steam)','s.retained.store(true);s.lifetime.patchAttempted=true','s.Publish(i,trampoline)','SetEvent(s.ready)','s.enabled=false','!s.enabled||!s.lifetime.CanProbe()','RValue(0.0)','s.reads==2&&s.writes==1&&s.readMask==3&&s.writeMask==1','Snapshot(engine,actual[i])==before[i]','expected.cells[0]={0,VALUE_REAL}','s.scope.active=false;s.scope.depth=0;s.owned[0]=s.owned[1]=nullptr'])ck(cpp.includes(required),'actual production safety gate '+required);
for(const prohibited of ['variable_global_set','variable_instance_set','VirtualProtect','MmRemoveHook','MmDisableHook','money_add','Other_10','WriteFile','DeleteFile'])ck(!new RegExp('\\b'+prohibited+'\\s*\\(').test(cpp)&&!cpp.includes('"'+prohibited+'"'),'no unrelated mutation/removal '+prohibited);
eq((cpp.match(/CallGameScriptEx\(/g)||[]).length,1,'only one original script invocation in the probe');ck(cpp.indexOf('s.probed=true')<cpp.indexOf('CallGameScriptEx('),'one-shot latch precedes possible writes');
for(const required of ['explicitOptIn=false','fullAliasIsolation=false','wholeActorReady=false','serverWalletValidated=false','worldContinuation=false'])ck(hpp.includes(required),'honest scope/default-off '+required);
const dir=path.join(__dirname,'../build/short-costs-probe');fs.mkdirSync(dir,{recursive:true});fs.writeFileSync(path.join(dir,'native-source-proof.json'),JSON.stringify({checks,nativeInvocation:false,writeProofPendingRuntime:true,rows},null,2)+'\n');console.log('PASS '+checks+' paired short-costs native route/REAL-closure/source guards');
