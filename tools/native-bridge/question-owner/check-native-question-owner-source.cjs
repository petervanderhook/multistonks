// Read-only paired original-code checks. Never opens a live game or save.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const source=fs.readFileSync(path.join(__dirname,'native-question-owner.cpp'),'utf8');
const pins=[...source.matchAll(/\{"([^"]+)",0x([\da-f]+),0x([\da-f]+),0x([\da-f]+),"([\da-f]{64})","([\da-f]{64})"\}/g)];
let checks=0;const check=(v,label)=>{++checks;assert(v,label);};check(pins.length===14,'complete pinned event/overlay set');
const proof=[];
for(const steam of [false,true]){
 const root=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/':'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/';
 const b=fs.readFileSync(root+'STONKS-9800.exe'),pe=b.readUInt32LE(60),first=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);++i){let p=first+i*40;sections.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20)});}
 const off=r=>{let s=sections.find(s=>r>=s.r&&r<s.r+s.n);check(!!s,'mapped native pin');return s.o+r-s.r;};
 const text=sections.find(s=>s.name==='.text'),pdata=sections.find(s=>s.name==='.pdata');
 const textHash=crypto.createHash('sha256').update(b.subarray(text.o,text.o+text.n)).digest('hex');
 check(textHash===(steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159'),'original pinned text');
 const functions=[];for(let p=pdata.o;p<pdata.o+pdata.n;p+=12)functions.push({start:b.readUInt32LE(p),end:b.readUInt32LE(p+4)});
 const rows=[];
 for(const p of pins){const start=parseInt(p[steam?3:2],16),size=parseInt(p[4],16),f=functions.find(f=>f.start===start);
  check(f&&f.end-start===size,'entire exact native function');const at=off(start),hash=crypto.createHash('sha256').update(b.subarray(at,at+size)).digest('hex');check(hash===p[steam?6:5],'actual full body hash');
  let named=false;for(let i=at;i<at+Math.min(size,0x400)-7;++i)if((b[i]===0x48||b[i]===0x4c)&&b[i+1]===0x8d&&(b[i+2]&0xc7)===5){const target=start+i-at+7+b.readInt32LE(i+3);try{const q=off(target),end=b.indexOf(0,q);if(end>=q&&end-q<128&&b.toString('ascii',q,end)===p[1])named=true;}catch{}}
  check(named,'actual native function name');rows.push({name:p[1],rva:start.toString(16),length:size,sha256:hash});
 }
 // Registration, not just a matching runtime error string: event_perform
 // registers this exact native TRoutine with argc2 via the common registrar.
 const registration=steam?0x2332065:0x2301955,at=off(registration);
 check(b.subarray(at,at+3).toString('hex')==='488d15','event_perform function LEA');const builtin=registration+7+b.readInt32LE(at+3);
 check(builtin===(steam?0x232e390:0x22fdc80),'event_perform registered target');
 check(b.subarray(at+7,at+10).toString('hex')==='488d0d','event_perform registered name');const nameTarget=registration+14+b.readInt32LE(at+10),nameAt=off(nameTarget);
 check(b.toString('ascii',nameAt,b.indexOf(0,nameAt))==='event_perform','event_perform name');
 check(b.subarray(at+14,at+18).toString('hex')==='458d4102','event_perform argc2');
 check(crypto.createHash('sha256').update(b.subarray(off(builtin),off(builtin)+0x79)).digest('hex')==='3cbe74824a7624b92aa2fce119ed580f13f1e7a40d796993664aa459bec29d13','event_perform entire native body');
 proof.push({edition:steam?'Steam':'GOG',textHash,pins:rows,eventPerform:{registration:registration.toString(16),target:builtin.toString(16)}});
}
check(source.includes('event.CalledOriginal()'),'respect prior original/override');
check(source.includes('s.expectedResolution=yes?Yes:No'),'native resolution exact event choice');
check(source.includes('s.resolutionEntries==1&&s.destroyObserved&&s.cleanupObserved'),'terminal native lifetime confirmation');
check(!source.includes('keyboard_key_press')&&!source.includes('SendInput('),'no input synthesis');
check(!source.includes('script_execute_ext'),'no callback reconstruction');
const output=path.join(__dirname,'build');fs.mkdirSync(output,{recursive:true});
fs.writeFileSync(path.join(output,'native-question-owner-source-proof.json'),JSON.stringify({checks,proof},null,2)+'\n');
console.log(`PASS ${checks} paired native retained-question pins/registration/route checks (no runtime calls)`);
