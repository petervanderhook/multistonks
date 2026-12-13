// Execute the actual small Catspeak DATA helper without engine/native calls.
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const s=fs.readFileSync(require('node:path').resolve(__dirname,'../../../mods/stonks_multiplayer.meow'),'utf8').replace(/\r\n/g,'\n');
const body=s.slice(s.indexOf('publish_native_after_save_load = fun ()'),s.indexOf('news_native_colour_text = fun ('));
const js=body.replace(/--[^\n]*/g,'').replaceAll('fun ()','function ()').replace(/\band\b/g,'&&').replace(/\bor\b/g,'||').replace(/\btypeof\(/g,'kind(').replaceAll('!=','!==').replace(/(?<!!)==/g,'===');
let count=1,control,globals,writes,checks=0;
const c=vm.createContext({asset_get_index:n=>n,instance_number:()=>count,instance_find:()=>control,instance_exists:v=>v?.alive,
 variable_instance_exists:(v,k)=>Object.hasOwn(v,k),variable_instance_get:(v,k)=>v[k],kind:v=>v?.ref?'ref':typeof v,
 is_real:v=>typeof v==='number'&&Number.isFinite(v),floor:Math.floor,variable_global_exists:k=>Object.hasOwn(globals,k),variable_global_get:k=>globals[k],
 variable_global_set:(k,v)=>{writes.push([k,v]);globals[k]=v;}});
vm.runInContext(js,c);
function reset(){count=1;control={alive:true,id:123};globals={stonks_mp_native_after_save_load_seq:0,stonks_mp_native_after_save_load_controller:-1};writes=[];}
function check(v){checks++;assert(v,'check '+checks);}
for(const id of [0,123,9007199254740991,{ref:true}]){reset();control.id=id;c.publish_native_after_save_load();check(writes.length===2&&writes[0][0]==='stonks_mp_native_after_save_load_controller'&&writes[0][1]===id&&writes[1][0]==='stonks_mp_native_after_save_load_seq'&&writes[1][1]===1);c.publish_native_after_save_load();check(globals.stonks_mp_native_after_save_load_seq===2);}
for(const n of [0,2,-1,true,NaN,Infinity,'1',1.5]){reset();count=n;c.publish_native_after_save_load();check(writes.length===0);}
for(const id of [-1,1.5,true,'123',{},undefined,NaN,Infinity]){reset();control.id=id;c.publish_native_after_save_load();check(writes.length===0);}
for(const seq of [-1,1.5,true,'1',undefined,NaN,Infinity,9007199254740991]){reset();globals.stonks_mp_native_after_save_load_seq=seq;c.publish_native_after_save_load();check(writes.length===0);}
reset();globals.stonks_mp_native_after_save_load_seq=9007199254740990;c.publish_native_after_save_load();check(globals.stonks_mp_native_after_save_load_seq===9007199254740991);writes=[];c.publish_native_after_save_load();check(writes.length===0);
reset();control.alive=false;c.publish_native_after_save_load();check(writes.length===0);
reset();delete control.id;c.publish_native_after_save_load();check(writes.length===0);
reset();delete globals.stonks_mp_native_after_save_load_seq;c.publish_native_after_save_load();check(writes.length===0);
assert(s.includes('stonks_mp_native_after_save_load_seq", 0)')&&s.includes('stonks_mp_native_after_save_load_controller", -1)'));
assert(/after_save_load: fun \(\) \{[\s\S]*?publish_public_market\(\)[\s\S]*?publish_native_after_save_load\(\)\n  },/.test(s));
check(!body.includes('script_execute')&&!body.includes('variable_instance_set')&&!body.includes('money'));
console.log(`${checks} local after-save-load witness checks PASS; no native load/authority proof`);
