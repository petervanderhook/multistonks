// Read-only source audit. Opens pinned original executables, never saves/profiles.
// Original strings/disassembly are not exported; the report contains counts/hashes only.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict'),cp=require('node:child_process');
const dir=__dirname,raw=fs.readFileSync(path.join(dir,'native-actor-partition.json'),'utf8'),data=JSON.parse(raw);
const schema=JSON.parse(fs.readFileSync(path.join(dir,'native-actor-partition.schema.json'),'utf8'));let checks=0;
function check(ok,label){assert(ok,label);checks++;}
// Validate every keyword used in this deliberately small local schema, without dependencies.
function validate(value,s,where='root'){
 if(s.$ref){check(s.$ref.startsWith('#/$defs/'),'local schema reference');return validate(value,schema.$defs[s.$ref.slice(8)],where);}
 if(Object.hasOwn(s,'const')){assert.deepEqual(value,s.const,where);checks++;}
 if(s.enum)check(s.enum.includes(value),where+' enum');
 if(s.type){check(s.type==='array'?Array.isArray(value):s.type==='integer'?Number.isInteger(value):s.type==='object'?value!==null&&typeof value==='object'&&!Array.isArray(value):typeof value===s.type,where+' type');}
 if(typeof value==='string'){if(s.minLength)check(value.length>=s.minLength,where+' length');if(s.pattern)check(new RegExp(s.pattern).test(value),where+' pattern');}
 if(typeof value==='number'){if(s.minimum!==undefined)check(value>=s.minimum,where+' minimum');if(s.maximum!==undefined)check(value<=s.maximum,where+' maximum');}
 if(Array.isArray(value)){
  if(s.minItems!==undefined)check(value.length>=s.minItems,where+' minItems');if(s.maxItems!==undefined)check(value.length<=s.maxItems,where+' maxItems');
  if(s.uniqueItems)check(new Set(value.map(x=>JSON.stringify(x))).size===value.length,where+' uniqueItems');
  if(s.items)value.forEach((v,i)=>validate(v,s.items,where+'['+i+']'));
 }else if(value!==null&&typeof value==='object'){
  if(s.minProperties)check(Object.keys(value).length>=s.minProperties,where+' minProperties');
  for(const k of s.required||[])check(Object.hasOwn(value,k),where+' required '+k);
  for(const[k,v]of Object.entries(value)){if(s.properties&&Object.hasOwn(s.properties,k))validate(v,s.properties[k],where+'.'+k);else if(s.additionalProperties===false)check(false,where+' unknown property '+k);else if(s.additionalProperties&&typeof s.additionalProperties==='object')validate(v,s.additionalProperties,where+'.'+k);}
 }
}
validate(data,schema);
const registryNames=['saveglobalvars','savelocalvars','savearrayvars'],counts=[273,81,166],byId=new Map(),ordered={};
data.registries.forEach((r,i)=>{check(r.name===registryNames[i]&&r.occurrences===counts[i],'registry shape');ordered[r.name]=Array(r.occurrences);});
for(const f of data.fields){check(f.id===f.registry+':'+f.name&&!byId.has(f.id),'unique canonical field');byId.set(f.id,f);
 for(const n of f.ordinals){check(n<ordered[f.registry].length&&ordered[f.registry][n]===undefined,'unique registry ordinal');ordered[f.registry][n]=f.name;}
 check(f.evidence.every(e=>Object.hasOwn(data.evidence,e)),'field evidence');
 if(f.scope!=='Unknown')check(f.evidence.some(e=>e!=='native_lists'),'known scope has additional evidence');
 if(f.rowPolicy!=='WholeValue')check(f.registry==='savearrayvars'&&f.scope==='Unknown','mixed rows not whole-private');
 if(f.rowPolicy==='PlayerPortraitThenNpc')check(f.row0Scope==='Private'&&f.otherRowsScope==='Shared','portrait split');
 if(f.rowPolicy==='PlayerSlotUnknownThenNpc')check(f.row0Scope==='Unknown'&&f.otherRowsScope==='Shared','unknown player slot kept');
}
for(const names of Object.values(ordered))check(names.every(Boolean)&&Object.keys(names).length===names.length,'all ordinals filled');
const duplicates=data.fields.filter(f=>f.ordinals.length>1);check(duplicates.length===1&&duplicates[0].id==='savelocalvars:oldemioldlevel','only original duplicate');assert.deepEqual(duplicates[0].ordinals,[26,27]);
for(const e of Object.values(data.evidence))for(const p of e.sources)check(fs.existsSync(path.resolve(dir,'..',p)),'existing source reference');
const specials=new Set();for(const s of data.special){check(!specials.has(s.id),'unique special group');specials.add(s.id);const members=new Set();
 check(s.evidence.every(e=>Object.hasOwn(data.evidence,e)),'special group evidence');
 for(const c of s.components){check(!members.has(c.name),'unique special component');members.add(c.name);check(c.evidence.every(e=>Object.hasOwn(data.evidence,e)),'special component evidence');
  if(c.nativeField){const f=byId.get(c.nativeField);check(!!f&&c.name===f.name&&c.scope===f.scope,'special aliases canonical field, not second ownership');}
 }
}
for(const id of ['company','people','houses','cars','inventory','art','logs','company_lists','car_brand_catalog','mods','portrait_extra'])check(specials.has(id),'explicit special group');
for(const [id,scope]of Object.entries({'saveglobalvars:money':'Private','saveglobalvars:dolg':'Private','savelocalvars:mydatetime':'Shared','savearrayvars:company_limit_kil':'Shared','savearrayvars:company_ac_average':'Private','savearrayvars:traits':'Private','savearrayvars:human_friend':'Private'}))check(byId.get(id)?.scope===scope,'critical proven partition');
check(data.fields.some(f=>f.scope==='Unknown')&&!data.authority.fullActorReady&&!data.authority.classificationComplete&&!data.authority.runtimeActorCodec,'unknown blocks readiness');
const configurations=[
 {edition:'GOG',flag:'--gog',file:'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe',hash:'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',bounds:[[0x1bcc2f2,0x1bce6c4],[0x1bce734,0x1bcf23f],[0x1bcf36e,0x1bd0977]]},
 {edition:'Steam',flag:'--steam',file:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe',hash:'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',bounds:[[0x1bff463,0x1c0183e],[0x1c018b7,0x1c023cb],[0x1c02500,0x1c03b09]]}
];
const reports=[];for(const c of configurations){const arg=process.argv.indexOf(c.flag),b=fs.readFileSync(arg<0?c.file:process.argv[arg+1]),pe=b.readUInt32LE(60);check(b.toString('ascii',pe,pe+4)==='PE\0\0'&&b.readUInt16LE(pe+4)===0x8664,'native x64 PE');
 const first=pe+24+b.readUInt16LE(pe+20),ss=[];for(let i=0;i<b.readUInt16LE(pe+6);i++){const o=first+40*i;ss.push({name:b.toString('ascii',o,o+8).replace(/\0/g,''),r:b.readUInt32LE(o+12),o:b.readUInt32LE(o+20),n:b.readUInt32LE(o+16)});}
 const text=ss.find(s=>s.name==='.text'),hash=crypto.createHash('sha256').update(b.subarray(text.o,text.o+text.n)).digest('hex');check(hash===c.hash&&hash===data.sourceBuilds[c.edition].textSha256,'pinned original text');
 const offset=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);if(!s)throw Error('unmapped');return s.o+r-s.r;};
 const literal=r=>{const o=offset(r),end=b.indexOf(0,o);if(end<o||end-o>240)throw Error('literal bound');const s=b.toString('utf8',o,end);if(!/^[A-Za-z_][A-Za-z_0-9]*$/.test(s))throw Error('not a field');return s;};
 const leas=[],initializers=new Map();for(let i=text.o+7;i<text.o+text.n-7;i++)if((b[i]===0x48||b[i]===0x4c)&&b[i+1]===0x8d&&(b[i+2]&0xc7)===5){const r=text.r+i-text.o,target=r+7+b.readInt32LE(i+3);leas.push({r,target});
  if(b.subarray(i,i+3).toString('hex')==='488d0d'&&b.subarray(i-7,i-4).toString('hex')==='488d15')try{const name=literal(r+b.readInt32LE(i-4));if(!initializers.has(target))initializers.set(target,new Set());initializers.get(target).add(name);}catch{}
 }
 const extracted=c.bounds.map(([low,high])=>leas.filter(l=>l.r>low&&l.r<high&&initializers.has(l.target)).map(l=>{const names=initializers.get(l.target);check(names.size===1,'unambiguous registered field initializer');return [...names][0];}));
 extracted.forEach((names,i)=>{assert.deepEqual(names,ordered[registryNames[i]],c.edition+' exact native registration coverage');checks++;check(names.length===counts[i],'native registry count');});
 reports.push({edition:c.edition,textSha256:hash,registryOccurrences:extracted.map(x=>x.length),exactOrderedCoverage:true});
}
cp.execFileSync(process.execPath,[path.join(dir,'generate-native-actor-partition.cjs'),'--check'],{stdio:'pipe'});checks++;
const scopeCounts=Object.fromEntries(['Private','Shared','Transient','Unknown'].map(s=>[s,data.fields.filter(f=>f.scope===s).length]));
const report={schema:1,checks,sourceSha256:crypto.createHash('sha256').update(raw).digest('hex'),builds:reports,uniqueFields:data.fields.length,nativeOccurrences:520,nativeDuplicatePreserved:true,scopeCounts,fullActorReady:false,runtimeActorCodec:false};
fs.mkdirSync(path.join(dir,'build'),{recursive:true});fs.writeFileSync(path.join(dir,'build/native-actor-partition-proof.json'),JSON.stringify(report,null,2)+'\n');
console.log(`${checks} partition checks PASS; both native builds 519 unique / 520 occurrences; scopes ${JSON.stringify(scopeCounts)}; full actor readiness false`);
