// Read-only original-PE boundary/call evidence. Generated reports stay ignored.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const edition=process.argv[2]||'GOG';if(!['GOG','Steam'].includes(edition))throw Error('GOG or Steam required');
const steam=edition==='Steam',file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe';
const b=fs.readFileSync(file),pe=b.readUInt32LE(0x3c),opt=pe+24,first=opt+b.readUInt16LE(pe+20),sections=[];
for(let i=0;i<b.readUInt16LE(pe+6);i++){const a=first+i*40;sections.push({name:b.toString('ascii',a,a+8).replace(/\0/g,''),rva:b.readUInt32LE(a+12),size:b.readUInt32LE(a+16),offset:b.readUInt32LE(a+20)});}
const text=sections.find(s=>s.name==='.text');
const textSha256=crypto.createHash('sha256').update(b.subarray(text.offset,text.offset+text.size)).digest('hex');
const expected=steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159';
if(textSha256!==expected)throw Error('Original .text identity mismatch');
const off=r=>{const s=sections.find(s=>r>=s.rva&&r<s.rva+s.size);if(!s)throw Error('Unmapped RVA');return s.offset+r-s.rva;};
const str=r=>{const a=off(r),end=b.indexOf(0,a);if(end<a||end-a>220)throw Error('Unbounded name');return b.toString('ascii',a,end);};
const pdata=sections.find(s=>s.name==='.pdata');
function fnAt(r){for(let i=pdata.offset;i<pdata.offset+pdata.size;i+=12){const start=b.readUInt32LE(i),end=b.readUInt32LE(i+4);if(r>=start&&r<end)return {start,end};}return null;}
function nameAt(start){const end=fnAt(start)?.end??start;for(let i=off(start);i<off(start)+Math.min(0x400,end-start);i++)if((b[i]===0x48||b[i]===0x4c)&&b[i+1]===0x8d&&(b[i+2]&0xc7)===5){const r=start+i-off(start),target=r+7+b.readInt32LE(i+3);try{const name=str(target);if(name.startsWith('gml_'))return name;}catch{}}return null;}
const header=fs.readFileSync(path.join(__dirname,'native-phase-tags.generated.hpp'),'utf8');
const names=Array.from(header.match(/DailyFineNames\s*\{([\s\S]*?)\};/)[1].matchAll(/"([A-Za-z0-9_]+)"/g),m=>m[1]);
const pools=header.match(new RegExp((steam?'Steam':'Gog')+'PhasePools\\{([^}]+)\\}'))[1].split(',').map(v=>parseInt(v,16));
const fn=fnAt(steam?0x1ca8298:0x1c7510f),markers=[];
for(let i=off(fn.start);i<off(fn.end)-7;i++)if((b[i]===0x48||b[i]===0x4c)&&b[i+1]===0x8d&&(b[i+2]&0xc7)===5){const r=fn.start+i-off(fn.start),target=r+7+b.readInt32LE(i+3),index=pools.indexOf(target);if(index>=0)markers.push({index,name:names[index],rva:r,pool:target,bytes:b.subarray(i,i+7).toString('hex')});}
const spans=[];
for(const index of [13,18]){
 const end=markers.find(m=>m.index===index),start=markers.filter(m=>m.rva<end.rva).sort((a,b)=>b.rva-a.rva)[0],calls=[];
 for(let i=off(start.rva);i<off(end.rva)-5;i++)if(b[i]===0xe8){const r=start.rva+i-off(start.rva),target=r+5+b.readInt32LE(i+1),callee=fnAt(target);if(callee&&callee.start===target)calls.push({rva:r,target,name:nameAt(target),bytes:b.subarray(i,i+5).toString('hex')});}
 spans.push({index,label:names[index],start,end,calls});
}
const nested=[];
for(const target of [...new Set(spans.find(s=>s.index===18).calls.filter(c=>c.name&&/_(invest_global_return|money_add|change_char|create_notification|update_price)$/.test(c.name)).map(c=>c.target))]){
 const body=fnAt(target),calls=[];
 for(let i=off(body.start);i<off(body.end)-5;i++)if(b[i]===0xe8){const r=body.start+i-off(body.start),dest=r+5+b.readInt32LE(i+1),callee=fnAt(dest);if(callee&&callee.start===dest){const name=nameAt(dest);if(name)calls.push({rva:r,target:dest,name,bytes:b.subarray(i,i+5).toString('hex')});}}
 nested.push({name:nameAt(target),...body,calls});
}
const result={edition,textSha256,function:{...fn,name:nameAt(fn.start)},markers,spans,nested,
  scope:'PE-backed candidate direct CALL edges; selected residual trace sites separately checked with dumpbin. No runtime hotness or whole transitive closure claim.'};
const dir=path.resolve(__dirname,'../build/profiles');fs.mkdirSync(dir,{recursive:true});
fs.writeFileSync(path.join(dir,edition.toLowerCase()+'-fine-native.json'),JSON.stringify(result,null,2)+'\n');
console.log(JSON.stringify({edition,function:result.function,spans:spans.map(s=>({index:s.index,start:s.start.rva.toString(16),end:s.end.rva.toString(16),calls:s.calls.filter(c=>c.name==='gml_Script_trace').map(c=>({...c,rva:c.rva.toString(16)}))})),nested:nested.map(n=>({...n,calls:n.calls.map(c=>({...c,rva:c.rva.toString(16),target:c.target.toString(16)}))}))}));
