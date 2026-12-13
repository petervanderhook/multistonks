// Read-only original-image qualification for allocator pool observation.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const dir=__dirname,bridge=path.resolve(dir,'..'),pins=fs.readFileSync(path.join(dir,'native-cold-pool-pins.inc'),'utf8');
const rows=[...pins.matchAll(/\{"([^"]+)",(0x[0-9a-f]+),(0x[0-9a-f]+),(\d+),"([0-9a-f]{64})","([0-9a-f]{64})"\}/g)];assert.equal(rows.length,16);
for(const steam of [false,true]){
 const b=fs.readFileSync(steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.join(bridge,'.local/original-assets/gog-0.11.0.3/STONKS-9800.exe')),pe=b.readUInt32LE(60),t=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const q=t+40*i;ss.push({name:b.toString('ascii',q,q+8).replace(/\0/g,''),r:b.readUInt32LE(q+12),o:b.readUInt32LE(q+20),n:b.readUInt32LE(q+16)});}
 const raw=(r,n)=>{const s=ss.find(s=>r>=s.r&&r+n<=s.r+s.n);assert(s,'original range');return b.subarray(s.o+r-s.r,s.o+r-s.r+n);},sha=v=>crypto.createHash('sha256').update(v).digest('hex'),text=ss.find(s=>s.name==='.text');
 assert.equal(sha(raw(text.r,text.n)),steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159');
 for(const row of rows){const r=Number(row[steam?3:2]),n=Number(row[4]);assert.equal(sha(raw(r,n)),row[steam?6:5],row[1]);
  if(row[1].startsWith('ds_')){const target=Buffer.from(row[1]+'\0'),strings=[];for(const s of ss)for(let q=s.o-1;(q=b.indexOf(target,q+1))>=s.o&&q<s.o+s.n;)strings.push(s.r+q-s.o);
   const body=raw(text.r,text.n);let registered=0;
   for(let i=0;i<body.length-7;i++)if(body[i]===0x48&&body[i+1]===0x8d&&(body[i+2]&0xc7)===5&&strings.includes(text.r+i+7+body.readInt32LE(i+3))){
    for(let d=7;d<=32&&d<=i;d++){const k=i-d;if(body[k]===0x48&&body[k+1]===0x8d&&body[k+2]===0x15){if(text.r+k+7+body.readInt32LE(k+3)===r)registered++;break;}}
   }
   assert.equal(registered,1,'exact registered '+row[1]);
  }
 }
 const initAt=g=>g+(steam?0x31d90:0);
 assert.equal(raw(initAt(0x1605528),7).toString('hex'),'c7458b00000000');assert.equal(raw(initAt(0x160552f),5).toString('hex'),'66410f6ec7');assert.equal(raw(initAt(0x1605534),4).toString('hex'),'f30fe6c0');
 assert.equal(raw(initAt(0x1605565),7).toString('hex'),'c7459b00000000');
 const cacheRows=[
  [0x259,0x34ab548,0x354fbe0,'ds_map_create'],[0x297,0x34a3f28,0x3547760,'ds_map_destroy'],
  [0x3af,0x34b0968,0x3554e90,'ds_list_create'],[0x3ed,0x34b0898,0x3554db0,'ds_list_destroy'],
  [0x501,0x34b04c8,0x3554a00,'ds_stack_create'],[0x53c,0x349edb8,0x3542fd0,'ds_stack_destroy'],
  [0x652,0x34a77c8,0x354b700,'ds_priority_create'],[0x68d,0x349f238,0x3543380,'ds_priority_destroy']];
 for(const [offset,gcache,scache,name] of cacheRows){const load=(steam?0x1637040:0x16052b0)+offset,cache=steam?scache:gcache;
  assert.equal(raw(load,3).toString('hex'),'448b3d');assert.equal(load+7+raw(load+3,4).readInt32LE(),cache);
  const nameRva=Number(raw(cache-8,8).readBigUInt64LE()-0x140000000n);assert.equal(raw(nameRva,name.length+1).toString('ascii'),name+'\0');
 }
 const at=r=>r+(steam?0x30710:0),bytes=(r,h)=>assert.equal(raw(at(r),h.length/2).toString('hex'),h);
 bytes(0x23136b7,'e8');assert.equal(at(0x23136b7)+5+raw(at(0x23136b7)+1,4).readInt32LE(),at(0x22bfd20));
 bytes(0x23136c2,'e8');assert.equal(at(0x23136c2)+5+raw(at(0x23136c2)+1,4).readInt32LE(),at(0x22b7bd0));
 bytes(0x22b090f,'c7470c03000000');bytes(0x22b0916,'c7430c03000000');bytes(0x22b091d,'c7400c03000000');
 bytes(0x22b0924,'48892f');bytes(0x22b092c,'4c8933');bytes(0x22b092f,'4c8938');
 bytes(0x22b0932,'44896708');bytes(0x22b093b,'44896308');bytes(0x22b0944,'44896008');
 console.log((steam?'Steam':'GOG')+': exact pool adapter registrations/entry regions and native weak accessor source passed; no native execution');
}
