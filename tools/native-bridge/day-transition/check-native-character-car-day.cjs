// Original source qualification only; never invokes native game code.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const bridge=path.resolve(__dirname,'..'),pins=fs.readFileSync(path.join(__dirname,'native-character-car-pins.inc'),'utf8');
const rows=[...pins.matchAll(/\{"([^"]+)",Role::\w+,0x([\da-f]+),0x([\da-f]+),(\d+),(\d+),"([\da-f]{64})","([\da-f]{64})"\}/g)];
assert.equal(rows.length,11);const sha=b=>crypto.createHash('sha256').update(b).digest('hex');
for(const steam of [false,true]){
 const file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.join(bridge,'.local/original-assets/gog-0.11.0.3/STONKS-9800.exe');
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),table=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);++i){const q=table+40*i;sections.push({r:b.readUInt32LE(q+12),n:b.readUInt32LE(q+16),o:b.readUInt32LE(q+20)});}
 const raw=(r,n)=>{const s=sections.find(s=>r>=s.r&&r+n<=s.r+s.n);assert(s);return b.subarray(s.o+r-s.r,s.o+r-s.r+n);};
 for(const row of rows)assert.equal(sha(raw(parseInt(row[steam?3:2],16),Number(row[steam?5:4]))),row[steam?7:6],row[1]);
 const delta=steam?0x33357:0,runner=steam?0x2b90:0,call=(r,target)=>{const x=raw(r,5);assert.equal(x[0],0xe8);assert.equal(r+5+x.readInt32LE(1),target);};
 call(0x1c40104+delta,steam?0x94b980:0x93e3a0);call(0x1c404c1+delta,steam?0x5dd4b0:0x5d9f20);
 for(const r of [0x1c40ad4,0x1c40dcd,0x1c410c6,0x1c413bf,0x1c416b8])call(r+delta,steam?0x5db790:0x5d8200);
 call(0x1c4081f+delta,steam?0x3d58c0:0x3d3350);
 for(const r of [0x1c40b18,0x1c40e11,0x1c4110a,0x1c41403])call(r+delta,steam?0x4983e0:0x495e70);
 call(0x1c409b0+delta,0x2a5b90+runner);call(0x1c40a09+delta,0x248460+runner);
 for(const [r,value] of [[0x1c4013b,.85],[0x1c40814,.94],[0x1c409a0,.0002],[0x1c40c99,.00027],[0x1c40e06,.8],[0x1c40f92,.00015],[0x1c410ff,.66],[0x1c413f8,.4]]){
  const site=r+delta,x=raw(site,8);assert.equal(x.subarray(0,4).toString('hex'),'f20f100d');assert.equal(raw(site+8+x.readInt32LE(4),8).readDoubleLE(),value);
 }
 console.log(`${steam?'Steam':'GOG'}: original car parser/editor, ordered inline wear and native arithmetic source matched; no native execution`);
}
const header=fs.readFileSync(path.join(__dirname,'native-character-car-day.hpp'),'utf8'),cpp=fs.readFileSync(path.join(__dirname,'native-character-car-day.cpp'),'utf8');
for(const text of ['cashUpkeep=false','wholePrivateDay=false','wholeActorReady=false','explicitOptIn=false'])assert(header.includes(text));
assert(!cpp.includes('money_add')&&!cpp.includes('money_delete')&&!cpp.includes('Call("date_inc_day"'));
assert(cpp.indexOf('if(s.completed&&token==*s.completed)')<cpp.indexOf('auto plan=s.Plan(before)'));
