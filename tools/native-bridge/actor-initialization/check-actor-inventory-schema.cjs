// Original file bytes only. No game/native save/process calls or map parsing.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const root=__dirname,keys=['player_inventory'];
const profiles=[{edition:'GOG',file:'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe',hash:'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',delta:0,saveDelta:0,assign:0xfcf10,copyArgs:[0x93d6f6,0x93d717],mapTypeSingleton:0x345f080,loadDelta:0,createGlobal:0x1bc76a3,createMap:0x1bcb493,createCopy:0x1bcb4c0,
 entries:[0x935b00,0x93cf20,0x93dab0,0x93df60,0x93e3a0,0x93e9b0,0x976400,0xccc360]},
 {edition:'Steam',file:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe',hash:'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',delta:0xd5e0,saveDelta:0x110d0,assign:0xffa90,copyArgs:[0x94acd6,0x94acf7],mapTypeSingleton:null,loadDelta:0xd5fb,createGlobal:0x1bfa7c3,createMap:0x1bfe5cc,createCopy:0x1bfe5f9,
 entries:[0x9430e0,0x94a500,0x94b090,0x94b540,0x94b980,0x94bf90,0x9839e0,0xcdd430]}];
const names=['gml_Script_init_items','gml_Script_add_item_to_inventory','gml_Script_remove_item_from_inventory','gml_Script_get_item_count','gml_Script_has_item_in_inventory','gml_Script_use_inventory_consumable_item','gml_Script_load_script','gml_Script_savegame'];
function inspect(p){const b=fs.readFileSync(p.file),pe=b.readUInt32LE(60),first=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){let a=first+i*40;ss.push({name:b.toString('ascii',a,a+8).replace(/\0/g,''),r:b.readUInt32LE(a+12),o:b.readUInt32LE(a+20),n:b.readUInt32LE(a+16)});}const off=r=>{let s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n).toString('hex');
 const str=r=>{let o=off(r),e=b.indexOf(0,o);assert(e>=o&&e-o<240);return b.toString('ascii',o,e);};const t=ss.find(s=>s.name==='.text'),pd=ss.find(s=>s.name==='.pdata');assert.equal(crypto.createHash('sha256').update(b.subarray(t.o,t.o+t.n)).digest('hex'),p.hash);
 const fns=[];for(let i=pd.o;i<pd.o+pd.n;i+=12)fns.push({start:b.readUInt32LE(i),end:b.readUInt32LE(i+4)});const fn=r=>{let v=fns.find(x=>r>=x.start&&r<x.end);assert(v);return v;};
 function name(r){let f=fn(r);for(let q=f.start;q<Math.min(f.end,f.start+0x400)-7;q++){let o=off(q);if((b[o]===0x48||b[o]===0x4c)&&b[o+1]===0x8d&&(b[o+2]&0xc7)===5)try{let s=str(q+7+b.readInt32LE(o+3));if(s.startsWith('gml_'))return s;}catch{}}return null;}
 function ref(r,n){let o=off(r);assert.equal(b[o],0x8b);assert.equal(b[o+1]&0xc7,5);let target=r+6+b.readInt32LE(o+2);assert.equal(str(Number(b.readBigUInt64LE(off(target-8)))-0x140000000),n);return {rva:r.toString(16),name:n,bytes:raw(r,6)};}
 function call(r,target){let o=off(r);assert.equal(b[o],0xe8);let actual=r+5+b.readInt32LE(o+1);if(target!==undefined)assert.equal(actual,target);return {rva:r.toString(16),target:actual.toString(16),bytes:raw(r,5)};}
 const routines=p.entries.map((r,i)=>{assert.equal(name(r),names[i]);return {name:names[i],entry:r.toString(16),end:fn(r).end.toString(16)};});
 const refs=[[0x935c35,'player_inventory'],[0x93cbfb,'ds_map_create'],[0x93d007,'player_inventory'],[0x93d467,'ds_map_exists'],[0x93d514,'ds_map_find_value'],[0x93d66f,'ds_map_set'],[0x93d72d,'ds_map_set'],[0x93db58,'player_inventory'],[0x93de13,'ds_map_set'],[0x93de84,'ds_map_delete'],[0x93dff9,'player_inventory'],[0x93e162,'ds_exists'],[0x93e230,'ds_map_exists'],[0x93e2cb,'ds_map_find_value'],[0x9765fe,'player_inventory'],[0x978593,'ds_map_read']].map(([r,n])=>ref(r+(r===0x978593?p.loadDelta:p.delta),n));
 refs.push(ref(0xccc5ed+p.saveDelta,'player_inventory'),ref(0xcce5a6+p.saveDelta,'ds_map_write'));
 refs.push(ref(p.createGlobal,'player_inventory'),ref(p.createMap,'ds_map_create'));assert.equal(raw(p.createGlobal+18,3),'488bf0');assert.equal(raw(p.createCopy-3,3),'488bce');const freshMapCopy=call(p.createCopy,p.assign);const copies=p.copyArgs.map(r=>call(r,p.assign));assert.equal(raw(0x93d6e9+p.delta,4),'498b1424');assert.equal(raw(0x93d709+p.delta,5),'498b542408');
 // map type comes from the actual ds_exists second-argument singleton.
 const r=0x93e141+p.delta,o=off(r);assert.equal(raw(r,3),'488d15');const type=r+7+b.readInt32LE(o+3),po=off(type);assert.equal(b.readDoubleLE(po),1);assert.equal(b.readInt32LE(po+12),0);
 // Existing amount is combined by native RValue addition. No cast/floor proof.
 const add=call(0x93d630+p.delta,p.edition==='GOG'?0x248010:0x24aba0);
 assert.equal(raw(0x97851d+p.loadDelta,2),'0f84');const load=call(0x9785b6+p.loadDelta),save=call(0xcce5cb+p.saveDelta);
 const builtins=['ds_map_size','ds_map_keys_to_array','ds_map_find_value','ds_map_exists','ds_exists'].map(n=>{let i=b.indexOf(Buffer.from(n+'\0'));assert(i>=0);return n;});
 return {edition:p.edition,textSha256:p.hash,routines,refs,freshMapCopy,originalArgumentCopies:copies,addition:add,mapType:{rva:type.toString(16),kind:0,value:1},loadRead:load,saveWrite:save,builtinNamesPresent:builtins,limits:'Partial shared-Reader observation only; runtime rows/closed key-count kinds/catalog identity and grants remain unproved. Read-only iteration checked separately.'};}
const h=fs.readFileSync(path.join(root,'actor-inventory-schema.hpp'),'utf8');assert.deepEqual(Array.from(h.matchAll(/Descriptor\{"([a-z_]+)"/g),m=>m[1]),keys);
for(let flag of ['NativeClosedKeyKindsProved','NativeClosedCountKindsProved','RuntimeMapRowsObserved','CompleteInventory','AuthoritativeInventory'])assert(h.includes(flag+'=false'));
assert(h.includes('CaptureIntegrated=true'));
const result=profiles.map(inspect);fs.mkdirSync(path.join(root,'build'),{recursive:true});fs.writeFileSync(path.join(root,'build/actor-inventory-schema-proof.json'),JSON.stringify(result,null,2)+'\n');console.log(JSON.stringify({status:'PASS',editions:result.map(x=>x.edition),fields:1,storage:'native DS_MAP handle; bounded DATA observation integrated',scope:'paired creation/mutator/save/load proof; runtime map rows remain unobserved'}));


assert(h.includes('NativeIterationPurityPinned=true'));
const child=require('node:child_process');child.execFileSync(process.execPath,[path.join(root,'check-inventory-iteration.cjs')],{stdio:'pipe'});
const native=fs.readFileSync(path.join(root,'native-inventory-observation.hpp'),'utf8');
assert(native.includes('Reader& reader')&&!native.includes('Reader reader'));
assert(native.includes('engine.CallBuiltin("ds_map_keys_to_array",{map})'));
assert(native.includes('detail::SameHandle(map,after)')&&native.includes('inventory_observation_size_after'));
assert(native.includes('reader.Size(keys)!=count')&&native.includes('reader.Read(key,5)')&&native.includes('reader.Read(value,5)'));
assert(native.includes('std::isfinite(value.m_Real)')&&native.includes('stableCatalogIdentityProved'));
const calls=Array.from(native.matchAll(/CallBuiltin\("([a-z_]+)"/g),m=>m[1]);
assert(calls.every(n=>['variable_global_exists','variable_global_get','ds_exists','ds_map_size','ds_map_keys_to_array','ds_map_exists','ds_map_find_value'].includes(n)));
assert(!/reader\.Read\((map|after|keys),/.test(native));
const opening=fs.readFileSync(path.join(root,'native-host-opening.cpp'),'utf8');
assert(opening.includes('#include "native-inventory-observation.hpp"'));
assert.equal(opening.split('fields.emplace_back("inventoryObservations",actorinventory::Observe(*engine,reader,stage,thread))').length-1,1);
assert(opening.includes('DWORD thread=0')&&opening.includes('ReadAfterCallbacks(const RValue& control){Reader reader{engine}'));
console.log('PASS fixed read-only inventory helper source contract; single shared-Reader Partial integration');
