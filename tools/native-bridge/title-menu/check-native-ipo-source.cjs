// Paired original PE DATA only. No engine/process calls or asset modification.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const root=path.resolve(__dirname,'../../..');
for(const [edition,file,hash] of [
 ['GOG',path.join(root,'tools/native-bridge/.local/original-assets/gog-0.11.0.3/STONKS-9800.exe'),'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159'],
 ['Steam','C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe','7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8']]){
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),table=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=table+i*40;sections.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20)});}
 const off=r=>{const s=sections.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;};
 const rva=p=>{const s=sections.find(s=>p>=s.o&&p<s.o+s.n);assert(s);return s.r+p-s.o;};
 const text=sections.find(s=>s.name==='.text'),pdata=sections.find(s=>s.name==='.pdata');
 assert.equal(crypto.createHash('sha256').update(b.subarray(text.o,text.o+text.n)).digest('hex'),hash);
 function routine(name){const literal=Buffer.from(name+'\0'),found=new Set();
  for(let p=b.indexOf(literal);p>=0;p=b.indexOf(literal,p+1)){const pointer=Buffer.alloc(8);pointer.writeBigUInt64LE(BigInt(0x140000000+rva(p)));
   for(let q=b.indexOf(pointer);q>=0;q=b.indexOf(pointer,q+1)){const target=Number(b.readBigUInt64LE(q+8))-0x140000000;if(target>=text.r&&target<text.r+text.n)found.add(target);}}
  assert.equal(found.size,1,'Exact native YYGMLFuncs registration: '+name);return [...found][0];
 }
 const no=routine('gml_Script_ipo_no'),noop=routine('gml_Script_Pusto');
 function leaf(start){const raw=Buffer.from(b.subarray(off(start),off(start)+33));
  assert.equal(raw.subarray(0,3).toString('hex'),'488b05');assert.equal(raw.subarray(22,25).toString('hex'),'488905');
  assert.equal(start+7+raw.readInt32LE(3),start+29+raw.readInt32LE(25),'Trace pointer restored unchanged');
  raw.fill(0,3,7);raw.fill(0,25,29);return raw;
 }
 assert(leaf(no).equals(leaf(noop)),'IPO decline has the exact native no-op body');
 assert.equal(leaf(no).toString('hex'),'488b050000000041c7400c0500000049c7000000000048890500000000498bc0c3');
 const creator=routine('gml_Script_new_company');let end;
 for(let p=pdata.o;p<pdata.o+pdata.n;p+=12)if(b.readUInt32LE(p)===creator)end=b.readUInt32LE(p+4);
 assert(end&&end>creator&&end-creator<16384);
 const ids=new Set();for(let p=off(creator);p<off(end)-7;p++){
  if(b[p]!==0x48||b[p+1]!==0x8d||b[p+2]!==0x15)continue;
  const at=rva(p),target=at+7+b.readInt32LE(p+3);
  try{const cell=off(target);if(b.readUInt32LE(cell+12)!==0)continue;const id=b.readDoubleLE(cell);if(Number.isInteger(id)&&id>=0&&id<5000)ids.add(id);}catch{}
 }
 for(const id of [76,217,2075,41])assert(ids.has(id),'Original IPO localization operand '+id);
 console.log(JSON.stringify({edition,status:'PASS',scope:'Pinned original text, exact IPO No no-op and original localized invitation operands only',nativeGameCalled:false}));
}
