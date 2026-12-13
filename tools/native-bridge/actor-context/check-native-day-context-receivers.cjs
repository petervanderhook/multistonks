// Source-only validation of exact outer native receiver expressions. No native calls.
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict'),crypto=require('node:crypto');
function validate(){
 let checks=0;const ok=(b,m)=>{assert(b,m);++checks},eq=(a,b,m)=>{assert.deepEqual(a,b,m);++checks};
 const file=path.join(__dirname,'native-day-context-receiver-supplement.json'),bytes=fs.readFileSync(file),doc=JSON.parse(bytes),sha=b=>crypto.createHash('sha256').update(b).digest('hex'),expected={char:36,human_talking:10,human_talking_today:1,human_friend:16,company_limit_kil_perk:6};
 eq(doc.schema,1);eq(doc.sourceOnly,true);for(const key of ['legacyPartitionChanged','runtimeKindsProved','noPlayerDefaultsProved','wholeDayAuthority','originalNativeMutationAuthorized','fixedCalleeClosureProved'])eq(doc[key],false,key);
 eq(doc.facts.map(f=>f.name).sort(),Object.keys(expected).sort(),'exact five source facts');
 for(const edition of ['gog','steam']){
  const file=edition==='gog'?path.join(__dirname,'../build/smoke-gog/STONKS-9800.exe'):'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe',b=fs.readFileSync(file),pe=b.readUInt32LE(60),h=pe+24+b.readUInt16LE(pe+20),ss=[];
  for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=h+40*i;ss.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),o:b.readUInt32LE(p+20),n:b.readUInt32LE(p+16)})}
  const offset=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert(s,'native range');return s.o+r-s.r},raw=(r,n)=>b.subarray(offset(r),offset(r)+n),number=s=>parseInt(s,16),e=doc.editions[edition],text=ss.find(s=>s.name==='.text'),begin=number(e.other10.rva),end=begin+e.other10.length;
  eq(sha(raw(text.r,text.n)),e.sourceTextSha256,'pinned native text');eq(sha(raw(begin,e.other10.length)),e.other10.sha256,'whole Other10 body');
  eq(raw(number(e.objectConstructor.rva),e.objectConstructor.bytes.length/2).toString('hex'),e.objectConstructor.bytes,'object payload/kind constructor');
  eq(sha(raw(number(e.indexAddHelper.entry),e.indexAddHelper.length)),e.indexAddHelper.bodySha256,'separate native index constructor');
  const call=(at,target)=>{eq(raw(at,1)[0],0xe8,'native CALL');eq(at+5+b.readInt32LE(offset(at)+1),target,'exact CALL destination')};
  const cache=e.indexAddHelper.humanCountCache,cm=number(cache.at),cg=cm+6,cc=number(cache.lookup.site),cs=cc+5;
  eq(raw(cm,2).toString('hex'),'8b15','human count metadata');
  eq(cm+6+b.readInt32LE(offset(cm)+2),number(cache.fieldMetadata),'human count field');
  eq(raw(cg,3).toString('hex'),'488b0d','human count real Global receiver');
  eq(cg+7+b.readInt32LE(offset(cg)+3),number(e.nativeGlobalPointer),'human count Global pointer');
  call(cc,edition==='gog'?0xfcb90:0xff710);
  eq(raw(cs,4).toString('hex'),'48898424','cached native RValue pointer');
  eq(b.readUInt32LE(offset(cs)+4),number(cache.cacheSlot),'exact human count cache');
  const seen=new Set();
  for(const fact of doc.facts){
   eq(fact.receiver,'Global');eq(fact.scope,'ActorPrivate');eq(fact.rowPolicy,'WholeValue');eq(fact.sites[edition].length,expected[fact.name],fact.name+' complete outer sites');
   const metadata=number(fact.metadata[edition]),namePtr=Number(b.readBigUInt64LE(offset(metadata-8)))-0x140000000,np=offset(namePtr),nz=b.indexOf(0,np);
   eq(b.toString('ascii',np,nz),fact.name,'native metadata name');
   for(const tuple of fact.sites[edition]){
    eq(tuple.length,6,'bounded expression tuple');const [m,g,c,a]=tuple.slice(0,4).map(number),operation=tuple[4],digest=tuple[5];
    ok(!seen.has(m)&&m>=begin&&a+5<=end&&g<c&&c<m&&m<a,'unique bounded native expression');seen.add(m);
    ok(operation==='Get'||operation==='Set','exact access operation');
    eq(raw(m,2).toString('hex'),'8b15');eq(m+6+b.readInt32LE(offset(m)+2),metadata,'actual metadata operand');
    eq(raw(g,3).toString('hex'),'488b15');eq(g+7+b.readInt32LE(offset(g)+3),number(e.nativeGlobalPointer),'actual Global object operand');
    eq(g,c-15,'adjacent source and object construction');eq(raw(c-8,4).toString('hex'),'488d8c24','object temporary destination');
    eq(a,m+14,'actual array object argument');eq(raw(a-8,8).toString('hex'),raw(c-8,8).toString('hex'),'same object RValue reaches array call');
    call(c,number(e.objectConstructor.rva));call(a,number(operation==='Get'?e.arrayGet:e.arraySet));
    eq(sha(raw(g,a+5-g)),digest,'whole source-reviewed expression bytes');
   }
  }
  eq(seen.size,69,'exact outer receiver coverage');
 }
 return {doc,checks,sha256:sha(bytes)};
}
module.exports={validate};
if(require.main===module){const r=validate();console.log(r.checks+' paired native outer receiver checks PASS; no native execution');}

