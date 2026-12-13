// Static public-code proof only. Reads pinned original executable code/metadata,
// never live process memory, native saves, actor data or session credentials.
require('./check-native-guest-day-source.cjs');
const fs=require('fs'),path=require('path'),assert=require('assert/strict');
const source=fs.readFileSync(path.join(__dirname,'native-guest-day-host.cpp'),'utf8');
const bridge=path.resolve(__dirname,'..');let checks=0;
const eq=(a,b)=>{assert.deepEqual(a,b);checks++;};
const groups=[
 [0x4473d0,0x449940,0x589c,['building_price','building_sprite','building_rare','building_class','building_mnozh','building_buyed','building_type','building_com','building_bukva','building_rooms','building_size','building_image','building_komfort']],
 [0x48ad80,0x48d2f0,0x6b34,['cars_buyed','cars_type','cars_name_brand','cars_name_model','cars_sprite','cars_komfort','cars_image','cars_condition','cars_price']],
 [0x9125f0,0x91fbd0,0x4c5c,['investment_info','investment_buyed','investment_size']],
 [0x3be6f0,0x3c0c60,0x1ff8,['art_market_rarity','art_market_price','art_market_base_price','art_market_sprite','art_market_frame','art_market_available','art_market_special']]
];
const declared=/Names\{\{([\s\S]+?)\}\};/.exec(source)[1].match(/"([a-z_]+)"/g).map(x=>x.slice(1,-1));
eq(declared,groups.flatMap(x=>x[3]));eq(new Set(declared).size,32);
for(const steam of [false,true]){
 const file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.join(bridge,'build/smoke-gog/STONKS-9800.exe');const b=fs.readFileSync(file),pe=b.readUInt32LE(60),h=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=h+40*i;sections.push({r:b.readUInt32LE(p+12),o:b.readUInt32LE(p+20),n:b.readUInt32LE(p+16)});}
 const off=r=>{const s=sections.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;};
 const text=r=>{const start=off(r),end=b.indexOf(0,start);assert(end>=start&&end-start<=128);return b.toString('ascii',start,end);};
 for(const [gog,win,size,fields] of groups){const start=steam?win:gog,found=new Set();for(let r=start;r<start+size-7;r++){const p=off(r),prefix=b[p]>=0x40&&b[p]<=0x4f?1:0;if((b[p+prefix]!==0x8b&&b[p+prefix]!==0x8d)||(b[p+prefix+1]&0xc7)!==5)continue;const length=6+prefix,target=r+length+b.readInt32LE(p+prefix+2);try{const name=text(Number(b.readBigUInt64LE(off(target-8)))-0x140000000);if(/^[a-z_]+$/.test(name))found.add(name);}catch{}}
  for(const name of fields){assert(found.has(name),`${steam?'Steam':'GOG'} fixed field missing in generator metadata: ${name}`);checks++;}
 }
}
for(const forbidden of ['variable_global_set','variable_instance_set','CallGameScript','GetInstanceObject','random_set_seed','MmCreateHook','CreateFile','WriteFile'])eq(source.includes(forbidden),false);
eq(source.includes('art_collection'),false);eq(source.includes('VALUE_REF:'),false);
eq(source.includes('detail::SameHostDayData(first,second)'),true);
eq(source.includes('returned&&actual&&s.Boundary(code)'),true);
console.log(`PASS ${checks} additional paired fixed32 host-reader metadata/exclusion/boundary guards; no live observation`);
