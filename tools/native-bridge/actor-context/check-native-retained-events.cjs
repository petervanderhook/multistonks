// Original source qualification only. No native invocation or new readiness.
const fs=require('fs'),path=require('path'),crypto=require('crypto'),assert=require('assert/strict');
const dir=__dirname,bridge=path.resolve(dir,'..'),sha=b=>crypto.createHash('sha256').update(b).digest('hex');
const files={GOG:path.join(bridge,'.local/original-assets/gog-0.11.0.3/STONKS-9800.exe'),Steam:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe'};
for(let i=2;i<process.argv.length;i+=2){const key=process.argv[i]==='--gog'?'GOG':process.argv[i]==='--steam'?'Steam':null;assert(key&&process.argv[i+1]);files[key]=process.argv[i+1];}
const inc=fs.readFileSync(path.join(dir,'native-retained-event-pins.inc'),'utf8');
const rows=[...inc.matchAll(/\{\s*"([^"]+)",(0x[0-9a-f]+),(0x[0-9a-f]+),(\d+),\s*"([0-9a-f]{64})",\s*"([0-9a-f]{64})"\}/g)].map(m=>({name:m[1],gog:Number(m[2]),steam:Number(m[3]),length:Number(m[4]),gogHash:m[5],steamHash:m[6]}));assert.equal(rows.length,5);
const report=[];
for(const steam of [false,true]){
 const edition=steam?'Steam':'GOG',b=fs.readFileSync(files[edition]),pe=b.readUInt32LE(60),t=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);++i){const q=t+40*i;sections.push({name:b.toString('ascii',q,q+8).replace(/\0/g,''),r:b.readUInt32LE(q+12),n:b.readUInt32LE(q+16),o:b.readUInt32LE(q+20)});}
 const raw=(r,n)=>{const s=sections.find(s=>r>=s.r&&r+n<=s.r+s.n);assert(s,'original file-backed range');return b.subarray(s.o+r-s.r,s.o+r-s.r+n);};
 const text=sections.find(s=>s.name==='.text');assert.equal(sha(raw(text.r,text.n)),steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159');
 const pins=[...rows.slice(0,3),rows[steam?4:3]];for(const pin of pins){const r=steam?pin.steam:pin.gog;assert.equal(sha(raw(r,pin.length)),steam?pin.steamHash:pin.gogHash,pin.name);assert(r>=text.r&&r+pin.length<=text.r+text.n,'complete source event span');}
 const bytes=(r,hex)=>assert.equal(raw(r,hex.length/2).toString('hex'),hex),call=(r,target)=>{bytes(r,'e8');assert.equal(r+5+raw(r+1,4).readInt32LE(),target);};
 const game=r=>r+(steam?0x331a0:0),runner=r=>r+(steam?0x30710:0),rip=r=>r+7+raw(r+3,4).readInt32LE();
 const field=r=>{bytes(r,'8b15');const meta=r+6+raw(r+2,4).readInt32LE(),name=Number(raw(meta-8,8).readBigUInt64LE()-0x140000000n);return raw(name,128).toString('ascii').split('\0')[0];};
 // Natural native countdown, never a bridge onlyload write. R14 is the fixed
 // ABI-preserved integer1; native subtraction operates on the actual own cell.
 bytes(game(0x1c041e4),'41be01000000');assert.equal(field(game(0x1c043aa)),'onlyload');assert.equal(field(game(0x1c04406)),'onlyload');assert.equal(field(game(0x1c04426)),'onlyload');
 bytes(game(0x1c04437),'418bd6');call(game(0x1c0443f),steam?0xffa40:0xfcec0);call(game(0x1c0444d),steam?0x24ae40:0x2482b0);
 // Fresh construction owns startup values; this checker never sets them.
 const create=steam?0x1bfa6e0:0x1bc75c0,createLength=steam?135288:135160,body=raw(create,createLength),integerSet=steam?0xffb20:0xfcfa0;
 for(const [name,number] of [['onlyload',33],['timer',-2],['newday',0],['startgame2',1],['time_speed',2],['time_speed_now',2]]){
  let found=false;for(let i=0;i<body.length-48;++i){if(body[i]!==0x8b||![5,13,21,29].includes(body[i+1]))continue;const at=create+i;
   try{const meta=at+6+body.readInt32LE(i+2),nameRva=Number(raw(meta-8,8).readBigUInt64LE()-0x140000000n);
    if(raw(nameRva,name.length+1).toString('ascii')!==name+'\0')continue;
   }catch{continue;}
   for(let k=i+6;k<i+45;++k)if(body[k]===0xe8&&create+k+5+body.readInt32LE(k+1)===integerSet){
    const setup=body.subarray(i,k),literal=Buffer.alloc(5);literal[0]=0xba;literal.writeInt32LE(number,1);
    if(setup.includes(literal)||(number===0&&setup.includes(Buffer.from('33d2','hex'))))found=true;
   }
  }assert(found,'native fresh '+name+'='+number);
 }
 // Native Gostart queues Alarm1 naturally, then invokes its existing completed
 // character callback. Ready publication is not a warmup/settlement substitute.
 const gd=r=>r+(steam?0xd5e0:0);bytes(gd(0x86d514),'ba01000000');bytes(gd(0x86d52c),'41b801000000');
 bytes(gd(0x86d532),'8b15');const alarmMeta=gd(0x86d532)+6+raw(gd(0x86d532)+2,4).readInt32LE(),alarmName=Number(raw(alarmMeta-8,8).readBigUInt64LE()-0x140000000n);
 assert.equal(raw(alarmName,6).toString('ascii'),'alarm\0');call(gd(0x86d53f),runner(0x22da760));call(gd(0x86d5e3),steam?0x9dc770:0x9ce220);
 // Actual regular timer >100 -> date_inc_day -> user event type7/subtype10.
 call(game(0x1c05c4c),steam?0x292720:0x28fb90);bytes(game(0x1c063d3),'8d5764488bc8');
 bytes(game(0x1c06b29),'8b05');call(game(0x1c06b44),runner(0x22d7520));
 call(game(0x1c08a93),runner(0x23031d0));bytes(runner(0x23031d0),'458d480a41b807000000');
 // Cursor Begin Step really emits the Meow input_capture callback. The constant
 // native STRING record is initialized from the exact original source literal.
 const cursor=steam?0x1fc4810:0x1f92f30,site=cursor+0xcb9,record=steam?0x3949138:0x3904208,init=steam?0xede20:0xeb120;
 bytes(site,'488d15');assert.equal(rip(site),record);bytes(init,'4883ec28');bytes(init+4,'488d15');bytes(init+11,'488d0d');
 const literal=rip(init+4);assert.equal(raw(literal,14).toString('ascii'),'input_capture\0');assert.equal(rip(init+11),record);call(init+18,runner(0x22d6ef0));
 call(cursor+0xdde,steam?0x9dc770:0x9ce220); // gml_Script_mods_call_event
 const fullCreate=fs.readFileSync(path.join(dir,'native-full-create-pins.inc'),'utf8');assert(fullCreate.includes('gml_Object_o_control_Create_0'));
 report.push({edition,events:pins.map(p=>({name:p.name,rva:steam?p.steam:p.gog,length:p.length})),inputCapture:{cursor,record,initializer:init},nativeExecution:false,wholeActorReady:false});
 console.log(`${edition}: full Step/Alarm1/CursorStep1/Other10 source, natural countdown/date/settlement and input_capture emitter qualified`);
}
const mod=fs.readFileSync(path.resolve(bridge,'../../mods/stonks_multiplayer.meow'),'utf8');
for(const required of ['input_capture: fun ()','replace_host_information_notices()','input_host_events()','after_creating_character: fun ()','variable_global_set("stonks_mp_native_world_ready", 0)','variable_global_set("stonks_mp_native_world_ready", 1)'])assert(mod.includes(required),required);
const out=path.join(bridge,'build/retained-events');fs.mkdirSync(out,{recursive:true});fs.writeFileSync(path.join(out,'source.json'),JSON.stringify({sourceOnly:true,nativeExecution:false,wholeActorReady:false,report},null,2)+'\n');
