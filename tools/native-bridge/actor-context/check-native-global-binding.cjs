// Local pinned-source qualification for the fixed title-only Global binding gate.
// No game execution, binary modification, publication or factory permission.
const fs=require('fs'),path=require('path'),crypto=require('crypto'),assert=require('assert/strict');
const dir=__dirname,bridge=path.resolve(dir,'..'),sha=b=>crypto.createHash('sha256').update(b).digest('hex');
const files={GOG:path.join(bridge,'.local/original-assets/gog-0.11.0.3/STONKS-9800.exe'),Steam:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe'};
for(let i=2;i<process.argv.length;i+=2){const key=process.argv[i].replace(/^--/,'');assert(key in files&&process.argv[i+1]);files[key]=process.argv[i+1];}
const specs=[['global_allocator',0x22b7c30,367],['@@GlobalScope@@',0x22df5a0,18],['variable_global_set',0x2300210,138],['object_value',0xfcee0,14],['global_bootstrap',0x22f164e,83]];
const rows=[],editions=[];let checks=0;const eq=(a,b,msg)=>{assert.deepEqual(a,b,msg);checks++;};
for(const steam of [false,true]){
 const name=steam?'Steam':'GOG',b=fs.readFileSync(files[name]),p=b.readUInt32LE(60),t=p+24+b.readUInt16LE(p+20),sections=[];
 for(let i=0;i<b.readUInt16LE(p+6);i++){const q=t+i*40;sections.push({name:b.toString('ascii',q,q+8).replace(/\0/g,''),r:b.readUInt32LE(q+12),n:b.readUInt32LE(q+16),o:b.readUInt32LE(q+20)});}
 const raw=(r,n)=>{const s=sections.find(s=>r>=s.r&&r+n<=s.r+s.n);assert(s);return b.subarray(s.o+r-s.r,s.o+r-s.r+n);},text=sections.find(s=>s.name==='.text');
 eq(sha(raw(text.r,text.n)),steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159','supported original text');
 const d=steam?0x30710:0,global=steam?0x359e980:0x355a900,exposed=steam?0x359e870:0x355a7f0;
 const at=r=>r+d,rip=(r,start,len)=>r+len+raw(r+start,4).readInt32LE(),call=(r,target)=>{eq(raw(r,1).toString('hex'),'e8','direct call');eq(rip(r,1,5),target,'callee');};
 eq(raw(at(0x22f164e),11).toString('hex'),'4533c94533c0baffffff00','Global allocator type0, null extra, native unset kind');
 call(at(0x22f1659),at(0x22b7c30));eq(raw(at(0x22f1661),3).toString('hex'),'488905','primary Global publication');eq(rip(at(0x22f1661),3,7),global,'primary Global address');
 eq(raw(at(0x22f1687),4).toString('hex'),'48894120','bootstrap assigns prototype to owned object');
 eq(raw(at(0x22f1692),3).toString('hex'),'488905','exposed Global publication');eq(rip(at(0x22f1692),3,7),exposed,'second Global alias');
 eq(raw(at(0x22df5a0),7).toString('hex'),'c7410c06000000','GlobalScope returns object RValue');eq(rip(at(0x22df5a7),3,7),exposed,'SDK GlobalScope reads second alias');eq(raw(at(0x22df5b1),1).toString('hex'),'c3','complete GlobalScope leaf');
 eq(raw(at(0x22b7c92),5).toString('hex'),'b980000000','genuine80-byte base allocation');
 eq(raw(at(0x22b7c8a),3).toString('hex'),'896b78','reused object gets requested native initial kind');
 eq(raw(at(0x22b7cf5),3).toString('hex'),'896b78','fresh object gets same initial kind');
 eq(raw(at(0x22b7d16),3).toString('hex'),'897374','native allocator installs actual type');eq(raw(at(0x22b7d9e),1).toString('hex'),'c3','complete allocator epilogue');
 const pins=specs.map(([n,r,length])=>{const start=n==='object_value'?(steam?0xffa60:r):at(r);const item={name:n,start,length,sha256:sha(raw(start,length))};if(!rows.some(x=>x.name===n))rows.push({name:n,length});rows.find(x=>x.name===n)[steam?'steam':'gog']=item;return item;});
 editions.push({edition:name,textSha256:sha(raw(text.r,text.n)),primary:global,exposed,pins});
}
// object_value is a complete tiny wrapper, not a .pdata fragment guessed as a body.
for(const e of editions){const x=e.pins.find(p=>p.name==='object_value');eq(x.sha256,sha(Buffer.from('c7410c06000000488bc1488911c3','hex')),'paired complete object wrapper');}
const inc='// Generated from supported original source; fixed diagnostic gate only.\nconstexpr Pin GlobalBindingPins[]{\n'+rows.map(x=>` {"${x.name}",0x${x.gog.start.toString(16)},0x${x.steam.start.toString(16)},${x.length},"${x.gog.sha256}","${x.steam.sha256}"},`).join('\n')+'\n};\n';
const cpp=fs.readFileSync(path.join(dir,'native-field-context.cpp'),'utf8'),gate=cpp.slice(cpp.indexOf('GlobalBindingProbeResult NativeFieldContext::ProbeGlobalBindingAtTitle'),cpp.indexOf('FullCreateProbeResult NativeFieldContext::ProbeCreateAtTitle'));
assert(gate);checks++;
for(const text of ['0x359e980:0x355a900','0x359e870:0x355a7f0','detail::GlobalAliasLease','managedRootsAttached=true','allocationAttempted&&out.code!=Code::Completed','==before[i]','Entry(Family::AverageRead)']){assert(gate.includes(text),text);checks++;}
for(const name of ['gml_Object_o_control_Create_0','gml_Script_gostart','gml_Object_o_control_Other_10','savegame','loadgame']){assert(!gate.includes('"'+name+'"'),'fixed gate cannot dispatch '+name);checks++;}
// Verification must not rewrite a header while the compiler may be reading it.
assert.equal(fs.readFileSync(path.join(dir,'native-global-binding-pins.inc'),'utf8').replace(/\r\n/g,'\n'),inc,'Tracked Global pins differ from the supported original bodies');
fs.mkdirSync(path.join(dir,'build'),{recursive:true});fs.writeFileSync(path.join(dir,'build/native-global-binding-source.json'),JSON.stringify({sourceOnly:true,nativeExecution:false,wholeActorReady:false,checks,editions},null,2)+'\n');
console.log(`${checks} paired native Global allocation/alias source guards passed; no native execution`);
