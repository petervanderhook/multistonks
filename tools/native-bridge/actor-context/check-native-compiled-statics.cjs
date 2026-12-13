// Generate/check only the source-qualified compiled static descriptor class.
// No native execution; private source catalog is never a build dependency.
const fs=require('fs'),path=require('path'),crypto=require('crypto'),assert=require('assert/strict');
const dir=__dirname,bridge=path.resolve(dir,'..'),proof=path.join(bridge,'build/ir-ctor-v1');
const catalog=JSON.parse(fs.readFileSync(path.join(proof,'compiler-static-cache-census.json'))),crt=JSON.parse(fs.readFileSync(path.join(proof,'runtime-ownership-crt-prewarm-source.json')));
const sha=x=>crypto.createHash('sha256').update(x).digest('hex');
let output='// Generated source-qualified descriptors; no native values or runtime state.\n';
for(const e of catalog.editions){
 const steam=e.edition==='steam',file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.join(bridge,'.local/original-assets/gog-0.11.0.3/STONKS-9800.exe');
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),t=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);++i){const q=t+i*40;sections.push({name:b.toString('ascii',q,q+8).replace(/\0/g,''),r:b.readUInt32LE(q+12),n:b.readUInt32LE(q+16),o:b.readUInt32LE(q+20)});}
 const raw=(r,n)=>{r=Number(r);const s=sections.find(s=>r>=s.r&&r+n<=s.r+s.n);assert(s,'file-backed original span');return b.subarray(s.o+r-s.r,s.o+r-s.r+n);};
 const text=sections.find(s=>s.name==='.text');assert.equal(sha(raw(text.r,text.n)),e.textSha256);
 const spans=new Map(),add=(r,n,hash)=>{r=Number(r);const bytes=raw(r,n);if(hash)assert.equal(sha(bytes),hash);spans.set(r+':'+n,{r,n,hash:sha(bytes)});};
 for(const site of e.sites){
  add(site.function.startRva,site.function.length,site.function.sha256); // qualify complete original owner offline
  spans.delete(Number(site.function.startRva)+':'+site.function.length); // runtime uses minimal exact instruction witnesses
  add(site.patternPin.rva,site.patternPin.length,site.patternPin.sha256);
  if(site.cppGuard)add(site.cppGuard.proof.rva,site.cppGuard.proof.length,site.cppGuard.proof.sha256);
  else {assert.equal(site.sharedCache?.kind,'qualified_null_guarded_shared_cache');const shared=site.sharedCache;add(shared.guardProof.rva,shared.guardProof.length,shared.guardProof.sha256);if(shared.zeroRegister){const zero=shared.zeroRegister;add(zero.instruction.rva,zero.instruction.length,zero.instruction.sha256);add(zero.prefixProof.rva,zero.prefixProof.length,zero.prefixProof.sha256);}}
  for(const flag of site.gmlInitFlags){
   add(flag.proof.rva,flag.proof.length,flag.proof.sha256);
   if(flag.reviewedFunctionPin){const pin=flag.reviewedFunctionPin;add(pin.rva,pin.length,pin.sha256);}
   if(flag.reviewedRegisterProof?.definition){const def=flag.reviewedRegisterProof.definition,bytes=Buffer.from(def.bytes,'hex');assert.deepEqual(raw(def.r,bytes.length),bytes);add(def.r,bytes.length);}
  }
  for(const flag of site.unresolvedGmlFlags)for(const span of [...flag.tests,...flag.stores])add(span.rva,span.length,span.sha256);
  const name=Buffer.from(site.scriptMetadata.name+'\0');assert.deepEqual(raw(site.scriptMetadata.nameRva,name.length),name);add(site.scriptMetadata.nameRva,name.length);
  const ptr=raw(site.scriptMetadata.namePointerRva,8).readBigUInt64LE();assert.equal(ptr,0x140000000n+BigInt(site.scriptMetadata.nameRva));
 }
 for(const body of crt.editions.find(x=>x.edition.toLowerCase()===e.edition).bodies)add(body.start,body.length,body.sha256);
 const tag=steam?'Steam':'Gog';output+=`constexpr CodeSpan ${tag}Spans[]{\n`+[...spans.values()].map(x=>` {0x${x.r.toString(16)},${x.n},"${x.hash}"},`).join('\n')+'\n};\n';
 output+=`constexpr CacheSpec ${tag}Caches[]{\n`+e.cacheCells.map(c=>{
  assert.equal(c.scriptIdMetaRvas.length,1);assert(c.qualifiedCppGuardRvas.length<=1);
  const site=e.sites[c.siteIndices[0]],guard=c.qualifiedCppGuardRvas[0]||'0';
  let shared=0;if(!Number(guard)){assert(['gml_Script_Logger','gml_Script_AsyncWrapper'].includes(site.scriptMetadata.name));shared=site.scriptMetadata.name==='gml_Script_Logger'?1:2;}
  return ` {${c.rva},${site.scriptIdMetaRva},${site.scriptMetadata.nameRva},${guard},${shared}},`;
 }).join('\n')+'\n};\n';
 const flags=new Map();for(const site of e.sites){for(const f of site.gmlInitFlags)flags.set(f.rva,true);for(const f of site.unresolvedGmlFlags){assert(!flags.has(f.rva)||flags.get(f.rva)===false);flags.set(f.rva,false);}}
 output+=`constexpr FlagSpec ${tag}Flags[]{\n`+[...flags].map(([r,owned])=>` {${r},${owned}},`).join('\n')+'\n};\n';
 console.log(`${e.edition}: ${e.cacheCells.length} compiled cache cells, ${spans.size} exact source spans, ${flags.size} GML byte roles`);
}
const target=path.join(dir,'native-compiled-static-catalog.inc');
if(process.argv.includes('--generate'))fs.writeFileSync(target,output);else assert.equal(fs.readFileSync(target,'utf8').replace(/\r\n/g,'\n'),output,'compiled static descriptors differ from originals/catalog');

const helper=fs.readFileSync(path.join(dir,'native-compiled-static-context.hpp'),'utf8'),context=fs.readFileSync(path.join(dir,'native-cold-static-context.hpp'),'utf8');
for(const guard of ['compiled_static_crt_cache_coherent','compiled_static_native_header_owned','compiled_static_native_footer_initialized','if(ownsInitialization)','abort(guard)','FlagsUnchanged();','compiled_static_getter_canonical_identity','compiled_static_unguarded_exact_role','BCryptHash(','BCryptOpenAlgorithmProvider('])assert(helper.includes(guard),guard);
for(const guard of ['SlotAt(const_cast<void**>(pointer.address),0,pointer.label)','source_compiled_unresolved_gml_flag_unchanged','source_compiled_crt_guard_unchanged','if(flag.actorOwned)','flagsExchanged_'])assert(context.includes(guard),guard);
assert(!helper.includes('globalEpoch=')&&!helper.includes('TlsSetValue('),'never manufacture CRT state');
