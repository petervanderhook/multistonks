// Paired original source ownership: no process or native execution.
const fs=require('fs'),path=require('path'),assert=require('assert/strict'),crypto=require('crypto');
const inventory=require('./build/question-families-inventory.json');let checks=0;const proof=[];const eq=(a,b)=>{assert.deepEqual(a,b);checks++;};
for(const x of inventory){const steam=x.edition==='Steam',file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.resolve(__dirname,'../build/smoke-gog/STONKS-9800.exe'),b=fs.readFileSync(file),pe=b.readUInt32LE(60),h=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=h+i*40;ss.push({r:b.readUInt32LE(p+12),o:b.readUInt32LE(p+20),n:b.readUInt32LE(p+16),name:b.toString('ascii',p,p+8).replace(/\0/g,'')});}
 const off=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n),sha=v=>crypto.createHash('sha256').update(v).digest('hex'),text=ss.find(s=>s.name==='.text');eq(sha(raw(text.r,text.n)),x.textSha256);
 const cursor=x.routines.find(r=>r.name==='gml_Object_o_cursor_Other_72'),load=x.routines.find(r=>r.name==='gml_Script_load_script'),call=steam?0x1fd2913:0x1fa1093;
 eq(cursor.start,steam?0x1fd0dd0:0x1f9f550);eq(load.start,steam?0x9839e0:0x976400);eq(load.end,steam?0x99cdb8:0x98f490);
 eq(raw(cursor.start+5,5).toString('hex'),'48894c2408'); // original RCX -> [entry RSP+8]
 eq(raw(cursor.start+0x16,4).toString('hex'),'488dac24');const cursorRbpDisplacement=b.readInt32LE(off(cursor.start+0x1a));
 const cursorSelfHome=8+64-cursorRbpDisplacement;eq(cursorSelfHome,0x290);
 eq(raw(call-7,3).toString('hex'),'488b8d');eq(b.readInt32LE(off(call-4)),cursorSelfHome);eq(b[off(call)],0xe8);eq(call+5+b.readInt32LE(off(call)+1),load.start);
 eq(raw(load.start+10,5).toString('hex'),'48894c2408');eq(raw(load.start+0x1b,4).toString('hex'),'488dac24');const loadRbpDisplacement=b.readInt32LE(off(load.start+0x1f));
 const loadSelfHome=8+64-loadRbpDisplacement;eq(loadSelfHome,steam?0x2ca0:0x2c60);
 const emitterCalls=steam?[0x99bc1b,0x99bd17]:[0x98e30b,0x98e407];for(const site of emitterCalls){eq(raw(site-7,3).toString('hex'),'488b8d');eq(b.readInt32LE(off(site-4)),loadSelfHome);}
 // FIRST emitter is inside with(o_control), which rewrites the saved Self
 // through its address. The second emitter is the no-control fallback. Merely
 // finding the original cursor home does NOT prove the active emitter owner.
 const ref=steam?0x99bb18:0x98e209,enter=steam?0x99bb42:0x98e233,next=steam?0x99bc35:0x98e325,leave=steam?0x99bc57:0x98e347;
 eq(raw(ref,5).toString('hex'),'ba3e000000');eq(raw(enter-14,3).toString('hex'),'488d95');eq(b.readInt32LE(off(enter-11)),loadSelfHome);
 for(const [site,target] of [[enter,steam?0x2308400:0x22d7cf0],[next,steam?0x2308b40:0x22d8430],[leave,steam?0x23080c0:0x22d79b0]]){eq(raw(site,1).toString('hex'),'e8');eq(site+5+b.readInt32LE(off(site)+1),target);}
 const data=fs.readFileSync(steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/data.win':path.resolve(__dirname,'../build/smoke-gog/data.win'));
 eq(sha(data),steam?'e2a4a9eca706c5894617b744917ac27d9edbeb25137beda3491b93a3fc1ff634':'c1b71a7c06cb69a9d6ebaf586264e4158a46f9290c630ed5460c143f1c058580');let objt=0;for(let p=8;p<data.length;p+=8+data.readUInt32LE(p+4))if(data.toString('ascii',p,p+4)==='OBJT')objt=p+8;assert(objt);const obj=data.readUInt32LE(objt+4+62*4),name=data.readUInt32LE(obj);eq(data.toString('ascii',name,data.indexOf(0,name)),'o_control');
 const homes=[];for(const [fn,home] of [[cursor,cursorSelfHome],[load,loadSelfHome]]){const directWrites=[],addressEscapes=[];for(let r=fn.start;r<fn.end-7;r++){const p=off(r);if((b[p]===0x48||b[p]===0x4c)&&(b[p+2]&0xc7)===0x85&&b.readInt32LE(p+3)===home){if(b[p+1]===0x89)directWrites.push(r);if(b[p+1]===0x8d)addressEscapes.push(r);}}eq(directWrites,[]);homes.push({function:fn.name,home,rbpDirectWrites:directWrites,addressEscapes});}
 proof.push({edition:x.edition,cursor,load,loadBodySha256:sha(raw(load.start,load.end-load.start)),outerCallerReturn:call+5,nativeEmitterSelf:['o_control under native with','original Self fallback when no o_control'],withController:{objectIndex:62,ref,enter,next,leave},cursorSelfHome,loadSelfHome,emitterReturns:emitterCalls.map(n=>n+5),homes});
}
fs.writeFileSync(path.join(__dirname,'build/native-async-load-ownership-proof.json'),JSON.stringify({checks,proof},null,2));console.log(checks+' paired native async-load caller/Self/ABI source checks PASS');
