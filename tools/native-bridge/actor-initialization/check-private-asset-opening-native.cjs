// Immutable installed source only. No process/native calls, RNG, saves or grants.
const fs=require('node:fs'),crypto=require('node:crypto'),assert=require('node:assert/strict'),path=require('node:path');
let checks=0;const report=[];const ok=(v,label)=>{assert(v,label);++checks;};
for(const steam of [false,true]){
 const edition=steam?'Steam':'GOG',file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':(process.argv[2]||'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe');
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),sh=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);++i){let p=sh+40*i;ss.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),o:b.readUInt32LE(p+20),n:b.readUInt32LE(p+16),virtual:b.readUInt32LE(p+8)});}
 const off=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;};
 const str=r=>{let p=off(r),e=b.indexOf(0,p);assert(e>=p&&e-p<256);return b.toString('utf8',p,e);};
 const t=ss.find(s=>s.name==='.text'),hash=crypto.createHash('sha256').update(b.subarray(t.o,t.o+t.n)).digest('hex');
 ok(hash===(steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159'),edition+' complete original text');
 const pd=ss.find(s=>s.name==='.pdata'),fn=[];for(let p=pd.o;p<pd.o+pd.n;p+=12)fn.push({start:b.readUInt32LE(p),end:b.readUInt32LE(p+4)});
 const name=r=>{const f=fn.find(f=>r>=f.start&&r<f.end);assert(f);for(let x=f.start;x<Math.min(f.end,f.start+1024)-7;++x){let p=off(x);if((b[p]===0x48||b[p]===0x4c)&&b[p+1]===0x8d&&(b[p+2]&0xc7)===5)try{let s=str(x+7+b.readInt32LE(p+3));if(s.startsWith('gml_'))return s;}catch{}}throw Error('native name');};
 const delta=steam?0xd5e0:0,rip=r=>r+7+b.readInt32LE(off(r)+3),lea=r=>{ok(b.subarray(off(r),off(r)+3).equals(Buffer.from('488d15','hex')),edition+' exact RDX data producer');return rip(r);};
 const realAt=r=>{const p=off(r);ok(b.readInt32LE(p+12)===0,edition+' native REAL literal kind');return b.readDoubleLE(p);};
 const real=(gog,n)=>ok(realAt(lea(gog+delta))===n,edition+' exact scalar '+n);
 const call=(gog,short)=>{let r=gog+delta,p=off(r);ok(b[p]===0xe8,edition+' direct native call');let target=r+5+b.readInt32LE(p+1);ok(name(target)==='gml_Script_'+short,edition+' exact '+short);return target;};
 // Runtime string singleton construction: exact LEA of public literal then
 // exact LEA of its singleton. Destructor xrefs cannot satisfy this shape.
 const literals=new Map();for(let p=t.o+7;p<t.o+t.n-7;++p)if(b[p]===0x48&&b[p+1]===0x8d&&b[p+2]===0x0d&&b[p-7]===0x48&&b[p-6]===0x8d&&b[p-5]===0x15){const r=t.r+p-t.o;try{literals.set(r+7+b.readInt32LE(p+3),str(r+b.readInt32LE(p-4)));}catch{}}
 const literal=(gog,s)=>ok(literals.get(lea(gog+delta))===s,edition+' exact public literal '+s);
 literal(0x86a989,'rich_parents');literal(0x86b61f,'homeless');literal(0x86b857,'driver');
 const houseCalls=[0x86aa8f,0x86ab33,0x86abd7,0x86ac7b,0x86ad1f,0x86ade5];houseCalls.forEach(r=>call(r,'edithouse'));call(0x86b6f1,'delete_house');const editcar=call(0x86bf14,'editcar');call(0x86c04e,'editcar');
 // Argument0 is the same zero-initialized native REAL singleton for every
 // house operation. Its complete RValue occupies the PE zero-fill tail.
 const zero=lea(0x86aa25+delta),zs=ss.find(s=>zero>=s.r+s.n&&zero+16<=s.r+s.virtual);ok(!!zs,edition+' complete zero-filled REAL operand');
 for(const r of [0x86aac9,0x86ab6d,0x86ac11,0x86acb5,0x86ad59,0x86b6b7])ok(lea(r+delta)===zero,edition+' exact first-house operand reused');
 for(const [r,n] of [[0x86aa3d,2],[0x86aa55,1],[0x86aae1,3],[0x86aaf9,2],[0x86ab85,4],[0x86ab9d,18],[0x86ac29,7],[0x86ac41,40],[0x86accd,8],[0x86ace5,15],[0x86ad71,9],[0x86b90b,3],[0x86b923,8],[0x86bec2,11],[0x86bffC,11],[0x86c014,1]])real(r,n);
 const pf=0x86958a+delta,pm=pf+6+b.readInt32LE(off(pf)+2);ok(str(Number(b.readBigUInt64LE(off(pm-8)))-0x140000000)==='price_building',edition+' actual shared price field');
 ok(b.subarray(off(0x86ad89+delta),off(0x86ad89+delta)+7).toString('hex')==='4c8b8530030000',edition+' cached actual scalar price RHS');
 ok(b.subarray(off(0x86ad90+delta),off(0x86ad90+delta)+5).toString('hex')==='ba0f000000',edition+' exact multiplier15; operator body is checked by check-native-opening-world.cjs');
 for(const [r,s] of [[0x86b8f3,'35'],[0x86b93b,'_'],[0x86b955,'0'],[0x86b96f,'_'],[0x86b989,'0'],[0x86b9a3,'_'],[0x86b9bd,'341111'],[0x86b9d3,'_'],[0x86b9e9,'0.7'],[0x86b9ff,'_'],[0x86ba15,'1'],[0x86ba2b,'_'],[0x86ba41,'_0_1_Noname_sprcarnorm2_0_']])literal(r,s);
 const formatter=(r)=>{let p=off(r),m=r+6+b.readInt32LE(p+2);return str(Number(b.readBigUInt64LE(off(m-8)))-0x140000000);};ok(formatter(0x86ba60+delta)==='string_format',edition+' original string35 formatter builtin');
 // editcar replacement formatting scalar operands. Pair by the actual callee
 // entry, not by assuming every helper has Gostart's edition delta.
 const ecDelta=editcar-0x5d8200;
 for(const [r,n] of [[0x5d999b,50],[0x5d99b9,10]])ok(realAt(lea(r+ecDelta))===n,edition+' editcar native numeric formatting '+n);
 // Complete editors and their actual parsers, not only Gostart's operands.
 const hcStart=steam?0x692150:0x68ebc0,hcDelta=hcStart-0x68ebc0;
 const bodyHash=(start,count)=>crypto.createHash('sha256').update(b.subarray(off(start),off(start)+count)).digest('hex');
 ok(bodyHash(hcStart,9823)===(steam?'42312ff43584e99e4cfbcce83ac129a5eb586049731b0bafef0da7b95247464d':'60bee1fae6b1488eb0a51902e5d80c5ac9c7fd2425edad026438cb3d96018950'),edition+' complete house parser/rebuild');
 ok(bodyHash(editcar,7444)===(steam?'f1920d5c551fd38aaf9716ff2fed58e4b219f3e86729bc400f3e3f328fff51a9':'5d3163da7a67123757f5d2be8b090d832a8886ffa747b405264313c41a4b6fe5'),edition+' complete car parser/rebuild');
 const exact=(r,hex,label)=>ok(b.subarray(off(r),off(r)+hex.length/2).toString('hex')===hex,edition+' '+label);
 ok(formatter(0x68f892+hcDelta)==='string_split',edition+' house uses actual builtin split');
 exact(0x68f89c+hcDelta,'41b902000000','house split passes two args, preserves default empty fields');
 // Paired builtin registration resolves string_split to these original
 // routines. Its omitted third argument is FALSE; empty segments survive.
 const split=steam?0x23427d0:0x23120c0;
 exact(split+0xc1,'32c9884d9f','split default skip-empty flag is false');
 exact(split+0x170,'4885f6750a4038759f0f85a0000000','zero segment skipped only with nonzero flag');
 const doubleOperand=(r,n,modrm)=>{exact(r,'f20f10'+modrm,'actual MOVSD RIP literal load');const target=r+8+b.readInt32LE(off(r)+4);ok(b.readDoubleLE(off(target))===n,edition+' source loop bound '+n);};
 doubleOperand(0x68f61e+hcDelta,1,'3d');doubleOperand(0x6907f0+hcDelta,17,'35');
 exact(0x5d8623+ecDelta,'48b8000000000000f03f','car parser assumes leading underscore at native string position1');
 doubleOperand(0x5d8661+ecDelta,1,'35');doubleOperand(0x5d8676+ecDelta,13,'3d');
 const ec=fn.find(f=>f.start===editcar);report.push({edition,textSha256:hash,gostartEntry:(0x869330+delta).toString(16),richParentsCalls:houseCalls.map(r=>(r+delta).toString(16)),homelessCall:(0x86b6f1+delta).toString(16),driverCalls:[0x86bf14+delta,0x86c04e+delta].map(r=>r.toString(16)),editcar:{start:editcar.toString(16),end:ec.end.toString(16),sha256:crypto.createHash('sha256').update(b.subarray(off(editcar),off(ec.end-1)+1)).digest('hex')},scope:'ordered private encoded-row recipes only; native caches, identity transaction and complete factory pending'});
}
const out=path.join(__dirname,'build/private-asset-opening-native-proof.json');fs.mkdirSync(path.dirname(out),{recursive:true});fs.writeFileSync(out,JSON.stringify({checks,report},null,2));console.log('PASS '+checks+' paired immutable native asset recipe checks; no native calls');
