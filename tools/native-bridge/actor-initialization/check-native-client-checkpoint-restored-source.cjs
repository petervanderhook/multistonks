// Read-only paired native proof. No running process, save or field values.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
let checks=0;const eq=(a,b,label)=>{assert.deepEqual(a,b,label);checks++;};const proof=[];
const source=fs.readFileSync(path.join(__dirname,'native-client-checkpoint-restored.cpp'),'utf8');
for(const steam of [false,true]){
 const file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.join(__dirname,'../build/smoke-gog/STONKS-9800.exe');
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),first=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=first+40*i;sections.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),o:b.readUInt32LE(p+20),n:b.readUInt32LE(p+16)});}
 const off=r=>{const s=sections.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n),sha=x=>crypto.createHash('sha256').update(x).digest('hex');
 const text=sections.find(s=>s.name==='.text'),pdata=sections.find(s=>s.name==='.pdata');eq(sha(raw(text.r,text.n)),steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159','pinned complete original .text');
 const extent=r=>{for(let p=pdata.o;p<pdata.o+pdata.n;p+=12)if(b.readUInt32LE(p)===r)return b.readUInt32LE(p+4)-r;throw Error('entry');};
 const call=(r,target)=>{eq(raw(r,1).toString('hex'),'e8','native call');eq(r+5+b.readInt32LE(off(r)+1),target,'exact callee');};
 const str=r=>{const p=off(r),e=b.indexOf(0,p);assert(e>=p&&e-p<256);return b.toString('ascii',p,e);};
 const field=(r,name)=>{eq(raw(r,2).toString('hex'),'8b15','field metadata read');const m=r+6+b.readInt32LE(off(r)+2);eq(str(Number(b.readBigUInt64LE(off(m-8)))-0x140000000),name,'actual native field');};
 const rows=[
  [steam?0x9928f2:0x9850c2,0x16f,steam?'8a066b7d7a1e7251468715b628da617288be9e0ff0d96c3283cffd33097c4700':'fc30d9f575bbfde300d647adbc3e5715cd13d6fac96d4539ccf1520c9f71a97c',false],
  [steam?0x3cd2d0:0x3cad60,1204,steam?'6054c7f7a853285908ff0409091bb770e4e68d01770c18f839254e879dc359bd':'f300e8aecf090a0fd33931a1e6c81a24285aab70e828ff8d7e33d4941bb12687',true],
  [steam?0x24b100:0x248570,433,steam?'090109a0530b922e3eb8e4247b9712087c95ddd394fe3fcf02745519903ecb26':'286150b2e2cae9ce3e11cee71f13a65660c67acf118f25d479fc23b595aac68b',true],
  [steam?0x24ba00:0x248e70,93,steam?'7fb1a32f109d16aa041b0043f5df4180715e4635cf7fac57f8c639a07a001c51':'f9fbd9f332e0a6c8215893e983587efd055d488f239c677be6b737d6915889ae',true],
  [steam?0x99d200:0x98f8d0,2804,steam?'f9a15e9d87d6900369c0dc1297354b39aca284c08ee8a66fbded7f11e97ef3f9':'a948d7d364b41347ea8e8488260d04f5e673cf4f515185d8cf5654cc9cb59f5e',true]
 ];
 for(const [r,n,hash,whole]of rows){if(whole)eq(extent(r),n,'whole original routine extent');eq(sha(raw(r,n)),hash,'full pinned native body/repair block');eq(source.includes(hash),true,'production checks the exact proven hash');}
 const d=steam?0xd830:0,s=steam?0x2570:0,at=r=>r+d;
 eq(raw(at(0x9850ec),5).toString('hex'),'ba1e000000','unconditional30-slot repair loop');
 field(at(0x985138),'company_ac_average');field(at(0x98520d),'company_ac_average');
 call(at(0x985160),steam?0x24ba00:0x248e70);call(at(0x9851d2),steam?0x3cd2d0:0x3cad60);call(at(0x98521a),steam?0x230b800:0x22db0f0);
 eq(raw(at(0x985167),2).toString('hex'),'0f84','nonzero average skips only repair');eq(at(0x985167)+6+b.readInt32LE(off(at(0x985167))+2),at(0x9850d6),'nonzero branch returns to next slot');
 field(0x3cae71+s,'company_rashod');field(0x3caecf+s,'company_ac_bought_number');call(0x3caf3a+s,steam?0x24b100:0x248570);
 const op=steam?0x24b100:0x248570;eq(raw(op+0x65,8).toString('hex'),'f20f5ec8f20f110f','REAL/REAL exact DIVSD and REAL payload assignment');
 eq(raw(0x3cb047+s,9).toString('hex'),'897d8bf20f11742430','NaN repair writes kindREAL0 and positive-zero payload');
 eq(raw(0x3cb0de+s,9).toString('hex'),'897d8bf20f11742430','Infinity repair writes kindREAL0 and positive-zero payload');
 const load=steam?0x9839e0:0x976400,len=steam?103384:102544;eq(extent(load),len,'whole load_script extent');eq(sha(raw(load,len)),steam?'5d4d92b921c4d9e0c7199f966b6791d349bf83cf5fd1105f0bdbdb54a2b06225':'946c5729e81b2be8dd7eb07726bd969c9ac277c28de43f7088e32a5d06932dd9','complete load route supporting no save-version or holdings gate at repair');
 proof.push({edition:steam?'Steam':'GOG',repairEntry:at(0x9850c2),averageCall:at(0x9851d2),write:at(0x98521a),nativeInvoked:false});
}
for(const forbidden of ['variable_global_set','variable_instance_set','CallGameScript','script_execute','CreateFile','WriteFile'])eq(source.includes(forbidden),false,'expected restoration never mutates native state/files or invokes whole script');
for(const required of ['*zero==(Value(averages[i])==0.0)','if(!*zero)continue','Real(averages[i])&&Real(expenses[i])&&Real(bought[i])','sourcePrivateRawFingerprint==source.privateReadback.fingerprint'])eq(source.includes(required),true,'strict supported branch and exact source binding');
const out=path.join(__dirname,'build/checkpoint-restored-source-proof.json');fs.mkdirSync(path.dirname(out),{recursive:true});fs.writeFileSync(out,JSON.stringify({checks,proof},null,2)+'\n');console.log(checks+' paired native restoration guards PASS; no native calls or files');
