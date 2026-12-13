// Source qualification for the single-bundle disposable native static context.
// Reads original images; does not execute the game or grant factory readiness.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const dir=__dirname,bridge=path.resolve(dir,'..'),sha=b=>crypto.createHash('sha256').update(b).digest('hex');
const files={GOG:path.join(bridge,'.local/original-assets/gog-0.11.0.3/STONKS-9800.exe'),Steam:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe'};
for(let i=2;i<process.argv.length;i+=2){const name=process.argv[i]==='--gog'?'GOG':process.argv[i]==='--steam'?'Steam':null;assert(name&&process.argv[i+1]);files[name]=process.argv[i+1];}
const spans=[['compiledScriptRefCreate',0x22d85e0,220],['methodBind',0x230df00,1230],['methodGetSelf',0x230e6a0,135],['isMethod',0x230d5a0,79],['staticGet',0x22ffd90,151],['staticSet',0x22ffe30,120],['variableClone',0x22ffeb0,341],['cloneInner',0x2302970,1916],['cloneBoundThisFixup',0x2301510,628],['staticFromScriptIndex',0x22d7ae0,513],['staticStructAllocate',0x22b0560,97],['scriptDataByIndex',0x237c0b0,30],['newGmlObject',0x22df7a0,1137],['cloneObjectInitialize',0x23d1910,216],['structPrototypeFactory',0x22de370,350],['scriptRefConstructor',0x22b57b0,333],['gcWriteBarrierCompound',0x22bbdf0,322],['getOwnProperty',0x22e2360,182],['functionPrototypeGetter',0x2313700,157],['crtCreate',0x2201630,8098],['spriteGetTexture',0x2327780,225],['spriteGetTextureCore',0x23330e0,163],['crtAlarm',0x22035e0,9938],['pointerInvalidConstant',0x242e1a0,65],['pointerNullConstant',0x242e1f0,59]];
const audioSpans=[['audioBusMainRegistration',0x242fc2e,25],['audioBusMainGetter',0x242c520,33],['audioBusMainRead',0x2525ce0,8],['audioBusMainCreate',0x2525de0,54],['audioBusCtor',0x2525680,355]];
const pins=fs.readFileSync(path.join(dir,'native-cold-static-pins.inc'),'utf8');
const globalPins=fs.readFileSync(path.join(dir,'native-global-binding-pins.inc'),'utf8');
for(const steam of [false,true]){
 const edition=steam?'Steam':'GOG',b=fs.readFileSync(files[edition]),pe=b.readUInt32LE(60);assert.equal(b.toString('ascii',0,2),'MZ');assert.equal(b.readUInt16LE(pe+4),0x8664);
 const t=pe+24+b.readUInt16LE(pe+20),sections=[];for(let i=0;i<b.readUInt16LE(pe+6);i++){const q=t+40*i;sections.push({name:b.toString('ascii',q,q+8).replace(/\0/g,''),r:b.readUInt32LE(q+12),n:b.readUInt32LE(q+16),o:b.readUInt32LE(q+20)});}
 const raw=(r,n)=>{const s=sections.find(s=>r>=s.r&&r+n<=s.r+s.n);assert(s,'original file-backed source');return b.subarray(s.o+r-s.r,s.o+r-s.r+n);};
 const text=sections.find(s=>s.name==='.text');assert.equal(sha(raw(text.r,text.n)),steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159');
 const at=r=>r+(steam?0x30710:0),bytes=(r,h)=>assert.equal(raw(at(r),h.length/2).toString('hex'),h),rip=r=>r+7+raw(r+3,4).readInt32LE();
 for(const [name,r,n] of spans){const match=pins.match(new RegExp(`\\{"${name}",(0x[0-9a-f]+),(0x[0-9a-f]+),(\\d+),"([0-9a-f]{64})","([0-9a-f]{64})"\\}`));assert(match,name);assert.deepEqual(match.slice(1,4).map(Number),[r,r+0x30710,n]);const body=raw(at(r),n);assert.equal(sha(body),match[steam?5:4]);if(name==='cloneInner')assert.equal(raw(at(0x230309e),1)[0],0xc3);else if(name==='cloneObjectInitialize'||name==='spriteGetTexture'){assert.equal(body.at(-5),0xe9);assert.equal(at(r)+n+body.readInt32LE(n-4),at(name==='cloneObjectInitialize'?0x22bbdf0:0x22d70e0));if(name==='spriteGetTexture')assert.equal(body[0xaf],0xc3);}else assert.equal(body.at(-1),0xc3,name+' complete return');}
 for(const [name,r,n] of audioSpans){const match=pins.match(new RegExp(`\\{"${name}",(0x[0-9a-f]+),(0x[0-9a-f]+),(\\d+),"([0-9a-f]{64})","([0-9a-f]{64})"\\}`));assert(match,name);assert.deepEqual(match.slice(1,4).map(Number),[r,r+0x30710,n]);assert.equal(sha(raw(at(r),n)),match[steam?5:4]);}
 // Global uses the existing genuine bootstrap allocation, never generic
 // struct clone's capacity0 allocator. Both complete allocator paths preserve
 // the requested +54 capacity and native +78 missing-value kind.
 for(const [name,r,n] of [['global_allocator',0x22b7c30,367],['global_bootstrap',0x22f164e,83]]){
  const row=globalPins.split('\n').find(line=>line.includes('"'+name+'"'));assert(row,name);
  const hashes=[...row.matchAll(/"([0-9a-f]{64})"/g)].map(m=>m[1]);assert.equal(sha(raw(at(r),n)),hashes[steam?1:0]);
 }
 // Recycled native objects retain prior immutable dispatch; fresh objects
 // clear it. Normalize only these exact NULL/generic-initializer roles.
 bytes(0x22b7c79,'33c9897b5448894b1048894b1848894b20896b78e981000000');
 bytes(0x22b7cf8,'48894b28');bytes(0x22b7cca,'48894b38');bytes(0x22b7cc6,'48894b40');bytes(0x22b7d0a,'48894b30');
 const dispatch=[[0x23d1922,0x05,null],[0x23d1929,0x35,0x22e2360],[0x23d1938,0x05,0x22e27a0],[0x23d1943,0x05,0x22e2420]];
 for(const [r,modrm,target] of dispatch){assert.deepEqual([...raw(at(r),3)],[0x48,0x8d,modrm]);if(target)assert.equal(rip(at(r)),at(target));else assert.equal(raw(rip(at(r)),7).toString('ascii'),'Object\0');}
 bytes(0x22b7c7b,'897b54');bytes(0x22b7ce1,'897b54');bytes(0x22b7cdb,'897b5c');
 bytes(0x22b7c8a,'896b78');bytes(0x22b7cf5,'896b78');bytes(0x22b7c82,'48894b18');bytes(0x22b7cbb,'48894b18');
 bytes(0x22f164e,'4533c94533c0baffffff00');bytes(0x22f1659,'e8');
 assert.equal(at(0x22f1659)+5+raw(at(0x22f1659)+1,4).readInt32LE(),at(0x22b7c30));
 // The exact weak parent comes from the native generic-object initializer,
 // not from a blanket class29 rule. Complete initializer/WeakCtor are pinned.
 bytes(0x22b5a10,'e8');assert.equal(at(0x22b5a10)+5+raw(at(0x22b5a10)+1,4).readInt32LE(),at(0x23d1910));
 bytes(0x23d1952,'488b3d');assert.equal(rip(at(0x23d1952)),steam?0x38b9318:0x3875298);
 bytes(0x23d1990,'c747741d000000');bytes(0x23d19c6,'48897b20');
 // Scribble's one-time initializer names its Self through the runner's
 // complete native helper, which sets only name+28 and semantic flag8.
 for(const [name,r,other,n] of [['objectConstructorName',0x22d83c0,0x2308ad0,23],['scribbleGlobalName',0x32bbc8,0x32e758,20]]){
  const row=pins.split('\n').find(line=>line.includes('"'+name+'"'));assert(row,name);
  const hashes=[...row.matchAll(/"([0-9a-f]{64})"/g)].map(m=>m[1]);assert.equal(sha(raw(steam?other:r,n)),hashes[steam?1:0]);
 }
 bytes(0x22d83c0,'4885c974118b4158a808750a83c80848895128894158c3');
 const scribbleSite=steam?0x32e758:0x32bbc8,scriptName=steam?0x2d389e0:0x2d002c8;
 assert.equal(raw(scribbleSite,3).toString('hex'),'488d15');assert.equal(rip(scribbleSite),scriptName);
 const scribbleLabel=Buffer.from('gml_Script___scribble_initialize\0');assert.deepEqual(raw(scriptName,scribbleLabel.length),scribbleLabel);
 assert.equal(raw(scribbleSite+7,8).toString('hex'),'488b8c24b0030000');assert.equal(raw(scribbleSite+15,1)[0],0xe8);
 assert.equal(scribbleSite+20+raw(scribbleSite+16,4).readInt32LE(),at(0x22d83c0));
 const prototypeClass=rip(at(0x23d196d));assert.equal(raw(prototypeClass,13).toString('ascii'),'___struct___\0');
 // Actual ScriptRef header and required constructor flag, not SDK layouts.
 bytes(0x22b5820,'488d05');assert.equal(rip(at(0x22b5820)),steam?0x2be3db0:0x2bab670);
 bytes(0x22d863c,'c783b400000006000000');bytes(0x22d8646,'4889bba8000000');bytes(0x22d8679,'488b5018');bytes(0x22d8697,'488993b8000000');
 bytes(0x2302d05,'8b82a4000000');bytes(0x2302d1d,'488b8298000000');bytes(0x2302d39,'488b82b8000000');bytes(0x2301633,'488987a8000000');bytes(0x22df91a,'41f6465804');
 bytes(0x2302d73,'4533c9');bytes(0x2302d76,'4533c0');bytes(0x2302d79,'baffffff00');bytes(0x2302d7e,'33c9');
 bytes(0x22ffdf5,'488b82b8000000');bytes(0x22ffe91,'48894720');bytes(0x230e1d6,'48894618');bytes(0x230e1df,'498986b0000000');
 bytes(0x22d7c4a,'498b06');bytes(0x22d7c5f,'488b7818');bytes(0x22d7c94,'488bbbb0000000');
 bytes(0x22d7b11,'488b1d');assert.equal(rip(at(0x22d7b11)),steam?0x3599d78:0x3555cf8);
 bytes(0x237c0b4,'3b0d');const count=at(0x237c0b4)+6+raw(at(0x237c0b4)+2,4).readInt32LE();assert.equal(count,steam?0x35a7310:0x3563290);
 bytes(0x237c0bc,'488b05');assert.equal(rip(at(0x237c0bc)),steam?0x35a7330:0x35632b0);
 bytes(0x22d7c73,'488b1d');assert.equal(rip(at(0x22d7c73)),steam?0x3593550:0x354f4d0);
 bytes(0x22b589a,'e8');assert.equal(at(0x22b589a)+5+raw(at(0x22b589a)+1,4).readInt32LE(),at(0x2313700));
 bytes(0x2313704,'488b05');assert.equal(rip(at(0x2313704)),steam?0x35a4aa8:0x3560a28);
 bytes(0x22de42f,'488b05');assert.equal(rip(at(0x22de42f)),steam?0x359de18:0x3559d98);
 bytes(0x22b0592,'488b0d');assert.equal(rip(at(0x22b0592)),steam?0x359de10:0x3559d90);
 // A depth1 ARRAY bundle materializes each explicitly listed node at0;
 // its object/array fields copy at-1 before any native class traversal.
 bytes(0x2302af9,'4585ed');bytes(0x2302afc,'7951');
 bytes(0x2302b26,'4489570c');bytes(0x2302b2a,'8b4608');bytes(0x2302b2d,'894708');
 bytes(0x2302c10,'488b06');bytes(0x2302c13,'488907');
 bytes(0x2302b4f,'8b460c');bytes(0x2302ea5,'418d45ff');bytes(0x230301e,'41ffcd');
 bytes(0x2302ec7,'41b800000080');bytes(0x2302ed2,'e8');assert.equal(at(0x2302ed2)+5+raw(at(0x2302ed2)+1,4).readInt32LE(),at(0x22da760));
 // The BoundThis postpass returns at depth0 for object/array nodes, so it
 // cannot walk into their still-borrowed own fields before complete Repair.
 bytes(0x230154e,'85d2');bytes(0x2301550,'0f8e');bytes(0x2301662,'4585ff');bytes(0x2301665,'0f8e');
 // Exact field-independent native pointer sentinel values: PTR3/flags0.
 bytes(0x242e1c4,'c7430c03000000');bytes(0x242e1cd,'c7430800000000');bytes(0x242e1d4,'48c703ffffffff');
 bytes(0x242e214,'33c0');bytes(0x242e216,'c7430c03000000');bytes(0x242e21d,'894308');bytes(0x242e220,'488903');
 // Every admitted renderer role has an exact CRT assignment and Sprite REF.
 const roles=[
  ['noise_pattern',0x34c6728,0x356ca80,0x2201e05,0x2201e14,544],
  ['static_pattern',0x34c66b8,0x356c9e0,0x2201ee6,0x2201ef2,553],
  ['dirt_pattern',0x34c6538,0x356c810,0x2202007,0x2202016,544],
  ['chromatic_pattern',0x34c6618,0x356c960,0x2202dcf,0x2202ddb,501],
  ['scanline_pattern',0x34c6688,0x356c9d0,0x22030c0,0x22030cc,551],
  ['tube_mask',0x34c63e8,0x356c6f0,0x2203396,0x22033a5,543]];
 const create=raw(at(0x2201630),8098);let textureCalls=0;
 for(let i=0;i<create.length-4;i++)if(create[i]===0xe8&&at(0x2201630)+i+5+create.readInt32LE(i+1)===at(0x23330e0))textureCalls++;
 assert.equal(textureCalls,6,'all CRT Create sprite texture calls enrolled');
 for(const [field,gmeta,smeta,call,copy,asset] of roles){
  const meta=steam?smeta:gmeta;let named=false;
  for(let i=0;i<create.length-6;i++)if(create[i]===0x48&&[0x8d,0x8b].includes(create[i+1])&&[0x05,0x0d,0x15].includes(create[i+2])&&at(0x2201630)+i+7+create.readInt32LE(i+3)===meta)named=true;
  for(let i=0;i<create.length-5;i++)if(create[i]===0x8b&&[0x05,0x0d,0x15,0x1d,0x25,0x2d,0x35,0x3d].includes(create[i+1])&&at(0x2201630)+i+6+create.readInt32LE(i+2)===meta)named=true;
  assert(named,field+' exact native field metadata');
  assert.equal(raw(at(call),1)[0],0xe8);assert.equal(at(call)+5+raw(at(call)+1,4).readInt32LE(),at(0x23330e0));
  assert.equal(raw(at(copy),1)[0],0xe8);assert.equal(at(copy)+5+raw(at(copy)+1,4).readInt32LE(),steam?0xffa90:0xfcf10);
  const payload=Buffer.alloc(8);payload.writeBigUInt64LE(0x0100000100000000n|BigInt(asset));assert(raw(at(call)-128,128).includes(payload),field+' exact Sprite REF');
 }
 for(const [call,copy,asset] of [[0x2205124,0x2205130,500],[0x220586f,0x220587e,550]]){
  assert.equal(raw(at(call),1)[0],0xe8);assert.equal(at(call)+5+raw(at(call)+1,4).readInt32LE(),at(0x23330e0));
  assert.equal(raw(at(copy),1)[0],0xe8);assert.equal(at(copy)+5+raw(at(copy)+1,4).readInt32LE(),steam?0xffa90:0xfcf10);
  const payload=Buffer.alloc(8);payload.writeBigUInt64LE(0x0100000100000000n|BigInt(asset));assert(raw(at(call)-128,128).includes(payload),'exact Alarm alternative Sprite REF');
 }
 // Renderer-owned texture is returned as PTR, never actor DATA.
 bytes(0x233315e,'c7430c03000000');bytes(0x2333172,'488903');
 bytes(0x2201ebf,'48b82902000001000001');bytes(0x2201edc,'4533c0');
 bytes(0x2201ee6,'e8');assert.equal(at(0x2201ee6)+5+raw(at(0x2201ee6)+1,4).readInt32LE(),at(0x23330e0));
 console.log(`${edition}: complete static/clone bodies, actual class/vtable/header and full registry/cache source qualified`);
}




require("./check-native-cold-pool.cjs");

const context=fs.readFileSync(path.join(dir,'native-cold-static-context.hpp'),'utf8');
for(const guard of ['(i==0||nodes_[i].weakRecord>=0)?RV():nodes_[i].source','native_global_placeholder_untouched','n.clone=bootstrap_','authentic_global_only_node_zero','authentic_global_native_capacity','authentic_global_property_dispatch','source_qualified_global_initial_dispatch','NormalizeGlobalDispatch();','source_global_scribble_constructor_identity','native_global_scribble_name_applied','n.weakRecord>=0||n.source.m_Pointer==real_.m_Pointer','if(!cell||Bits(*cell)!=Bits(v))'])assert(context.includes(guard),guard);
assert(!context.includes('bootstrap_not_reused_as_clone'),'node0 must retain the genuine Global allocation');
