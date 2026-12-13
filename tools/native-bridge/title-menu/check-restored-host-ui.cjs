// Exercises the actual Catspeak presentation attach helper, translated to JS.
// Native load, session authentication and checkpoint adoption are not simulated.
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const source=fs.readFileSync(require('node:path').resolve(__dirname,'../../../mods/stonks_multiplayer.meow'),'utf8').replace(/\r\n/g,'\n');
const start=source.indexOf('mp_attach_restored_host = fun (');assert(start>=0);
const end=source.indexOf('\n}\n',start);assert(end>start);
const body=source.slice(start,end+3).replace(/--[^\n]*/g,'').replace(/\bfun\b/g,'function').replace(/\band\b/g,'&&').replace(/\bor\b/g,'||');
let globals,logs,available,date,checks=0;
const c=vm.createContext({multiplayer:{},native_session_available:()=>available,mods_get_date:()=>date,
 variable_global_exists:k=>globals.has(k),variable_global_get:k=>globals.get(k),is_undefined:v=>v===undefined,
 is_string:v=>typeof v==='string',string_byte_length:v=>Buffer.byteLength(v),json_parse:v=>{try{return JSON.parse(v);}catch{return undefined;}},
 is_struct:v=>v!==null&&typeof v==='object'&&!Array.isArray(v),array_length:v=>v.length,
 variable_struct_exists:(o,k)=>Object.hasOwn(o,k),native_hex:(v,n)=>typeof v==='string'&&v.length===n&&/^[0-9a-f]+$/.test(v),
 mp_guest_integer:(v,n)=>typeof v==='number'&&Number.isSafeInteger(v)&&v>=n&&v<=9007199254740991,write_probe:t=>logs.push(t)});
vm.runInContext(body,c);
const good={request:0,api:3,session:'a'.repeat(32),role:'host',ready:true,running:true};
function reset(status=good){globals=new Map([['stonks_mp_application_market_owned',1],['stonks_mp_native_status',JSON.stringify(status)],['stonks_mp_native_command','']]);logs=[];available=true;date={year:1980};c.multiplayer={native_mode:false,session_end:false,session_socket:-1,native_expected_request:47,native_status_seen:'old'};}
function check(v){++checks;assert(v,'check '+checks);}
reset();c.mp_attach_restored_host();check(c.multiplayer.native_mode&&c.multiplayer.native_expected_request===0&&c.multiplayer.native_status_seen==='');check(logs.length===1);c.mp_attach_restored_host();check(logs.length===1);
for(const status of [null,[],{},...Object.keys(good).map(key=>{const x={...good};delete x[key];return x;}),...[
 ['request',-1],['request',0.5],['request','0'],['request',9007199254740992],['api',2],['role','guest'],['ready',false],['running',false],['session','a'.repeat(31)],['session','x'.repeat(32)]
].map(([key,value])=>({...good,[key]:value}))]){reset(status);c.mp_attach_restored_host();check(!c.multiplayer.native_mode&&logs.length===0);}
for(const mutate of [()=>available=false,()=>date=undefined,()=>globals.delete('stonks_mp_application_market_owned'),()=>globals.set('stonks_mp_application_market_owned',0),()=>globals.delete('stonks_mp_native_status'),()=>globals.set('stonks_mp_native_status','{'),()=>globals.set('stonks_mp_native_status',' '.repeat(2049)),()=>globals.set('stonks_mp_native_command','stop'),()=>c.multiplayer.session_end=true,()=>c.multiplayer.session_socket=1]){reset();mutate();c.mp_attach_restored_host();check(!c.multiplayer.native_mode&&logs.length===0);}
reset({...good,request:19});c.mp_attach_restored_host();check(c.multiplayer.native_expected_request===19);
console.log(`${checks} restored-host UI attach checks PASS; actual native recovery remains a separate playtest`);
