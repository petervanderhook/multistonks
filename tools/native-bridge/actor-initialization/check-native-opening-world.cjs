// Exact paired property dependency source proof. No native process/calls.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
let checks=0;const proof=[];const eq=(a,b,label)=>{assert.deepEqual(a,b,label);checks++;};
for(const steam of [false,true]){
 const file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':(process.argv[2]||path.resolve(__dirname,'../build/smoke-gog/STONKS-9800.exe'));
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),sh=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=sh+i*40;sections.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20)});}
 const off=r=>{const s=sections.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n).toString('hex');
 const str=r=>{const p=off(r),end=b.indexOf(0,p);assert(end>=p&&end-p<200);return b.toString('ascii',p,end);},sha=x=>crypto.createHash('sha256').update(x).digest('hex');
 const text=sections.find(s=>s.name==='.text');eq(sha(b.subarray(text.o,text.o+text.n)),steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159','full original .text');
 const bytes=(r,hex,label)=>eq(raw(r,hex.length/2),hex,label);
 function field(r,name){eq(b[off(r)]===0x8b&&(b[off(r)+1]&0xc7)===5,true,'actual metadata instruction');const target=r+6+b.readInt32LE(off(r)+2);eq(str(Number(b.readBigUInt64LE(off(target-8)))-0x140000000),name,'native fixed field/builtin');}
 function call(r,target){eq(b[off(r)],0xe8,'actual call');eq(r+5+b.readInt32LE(off(r)+1),target,'exact callee');}
 const go=r=>r+(steam?0xd5e0:0),edit=r=>r+(steam?0x3590:0),numeric=r=>r+(steam?0x2b90:0);
 const entry=edit(0x68ebc0),length=0x265f,hash=sha(b.subarray(off(entry),off(entry)+length));
 field(go(0x86958a),'price_building');bytes(go(0x869593),'48898530030000','actual scalar global price retained');
 bytes(go(0x86ad89),'4c8b8530030000','same scalar global price is RHS');bytes(go(0x86ad90),'ba0f000000','integer LHS multiplier15');
 call(go(0x86ad9c),numeric(0x28fea0));
 // The whole original image is pinned above. Resolve the operator's actual
 // body instead of mistaking its EDX argument for an array subscript.
 bytes(numeric(0x28fead),'33c08944242089410c','operator constructs REAL kind0');
 bytes(numeric(0x28feb6),'660f6ec2f30fe6c0f20f1101','integer LHS converted to DOUBLE payload');
 bytes(numeric(0x28feca),'498bd0','original scalar RHS reaches typed multiply');
 call(numeric(0x28fecd),numeric(0x2488e0));
 bytes(numeric(0x248956),'f7420cffffff00','REAL RHS dispatch');
 bytes(numeric(0x248963),'f20f1002488bc3f20f5903f20f1103','REAL multiplication and payload store');
 const multiplication={entry:numeric(0x28fea0),length:59,sha256:sha(b.subarray(off(numeric(0x28fea0)),off(numeric(0x28fea0))+59)),typedEntry:numeric(0x2488e0),typedLength:388,typedSha256:sha(b.subarray(off(numeric(0x2488e0)),off(numeric(0x2488e0))+388))};
 call(go(0x86ade5),entry); // actual field9 operand is passed to edithouse
 field(edit(0x6909b8),'string');call(edit(0x6909d0),steam?0x2307c30:0x22d7520);
 // Retain complete exact original helper hash. Production reads/verifies this
 // helper but never calls it: native string(numeric) is the sole evaluator.
 const source=fs.readFileSync(path.join(__dirname,'native-opening-world.cpp'),'utf8');
 eq(source.includes(hash),true,'production whole-body pin matches exact helper');
 const adapter=source.slice(source.indexOf('WorldResult NativeOpeningWorld::Project'));
 eq(adapter.includes('CallBuiltin("string",{before.price})'),true,'actual typed native formatter, not a synthesized decimal token');
 eq(source.includes('const double amount=*base*15.0'),true,'production extracts actual multiplication');
 eq(source.includes('GetArrayEntry'),false,'scalar property input never indexed');
 for(const banned of ['variable_global_set','variable_instance_set','ds_list_add','CallGameScript','money_add'])eq(source.includes(banned),false,'dependency provider cannot mutate native character/world');
 proof.push({edition:steam?'Steam':'GOG',entry,length,sha256:hash,multiplication,dependency:'native REAL(15) * scalar host price_building + native string(product)',sourceHostOwnedRowsImported:false,authorityGranted:false});
}
const output=path.join(__dirname,'build/native-opening-world-proof.json');fs.mkdirSync(path.dirname(output),{recursive:true});fs.writeFileSync(output,JSON.stringify({checks,proof},null,2)+'\n');console.log(JSON.stringify({checks,proof}));
