const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const source=fs.readFileSync(path.join(__dirname,'../../../mods/stonks_multiplayer.meow'),'utf8');
const start=source.indexOf('mp_attach_restored_session = fun () {');assert(start>=0);
const end=source.indexOf('\nstep_session = fun',start);assert(end>start);
const body=source.slice(start,end).slice(source.slice(start,end).indexOf('{')+1).trim().replace(/\}$/, '').replace(/--[^\r\n]*/g,'').replace(/\band\b/g,'&&').replace(/\bor\b/g,'||');
const attach=new Function('multiplayer','native_session_available','mods_get_date','title_screen_active','variable_global_exists','variable_global_get','is_undefined','is_string','string_byte_length','json_parse','is_struct','array_length','variable_struct_exists','native_hex','mp_guest_integer','write_probe',body);
function inspect(patch={}) {
 const m={native_mode:false,session_end:false,session_socket:-1,title_menu:true,title_page:'join',native_load_join_seen:7};
 const status={api:3,ready:true,running:true,session:'a'.repeat(32),request:4,role:'guest',...patch.status};
 const globals={stonks_mp_native_status:JSON.stringify(status),stonks_mp_native_load_join_request:7,stonks_mp_client_character_available:1,stonks_mp_client_character_present:0,stonks_mp_application_market_owned:1,...patch.globals};
 Object.assign(m,patch.m);
 attach(m,()=>patch.available!==false,()=>patch.live?{}:undefined,()=>patch.title!==false,k=>k in globals,k=>globals[k],v=>v===undefined,v=>typeof v==='string',v=>Buffer.byteLength(v),JSON.parse,v=>v!==null&&typeof v==='object',v=>v.length,(v,k)=>k in v,(v,n)=>typeof v==='string'&&new RegExp('^[a-fA-F0-9]{'+n+'}$').test(v),(v,min)=>Number.isSafeInteger(v)&&v>=min,()=>{});
 return m;
}
const run=patch=>inspect(patch).native_mode;
const pending="Reconnecting to this character's saved host...";
const failed={m:{session_note:pending},status:{state:'error',running:false,ready:false,role:''}};
assert.match(inspect(failed).session_note,/retry Load Game/);
assert.equal(run(failed),false);
assert.equal(inspect({...failed,status:{...failed.status,running:true}}).session_note,pending);
assert.equal(inspect({...failed,globals:{stonks_mp_native_load_join_request:8}}).session_note,pending);
assert.equal(inspect({...failed,m:{session_note:'Private invite ready.'}}).session_note,'Private invite ready.');
assert(run()); // Authenticated saved title join can request replacement creation.
for(const patch of [
 {title:false},{m:{title_menu:false}},{m:{title_page:'host'}},{m:{native_load_join_seen:0}},
 {globals:{stonks_mp_native_load_join_request:8}},{globals:{stonks_mp_client_character_available:0}},
 {globals:{stonks_mp_native_command:'pending'}},{available:false},
 {status:{ready:false}},{status:{running:false}},{status:{api:2}},
 {status:{session:'invalid'}},{status:{request:-1}},{status:{role:'host'}},
 {m:{session_end:true}},{m:{session_socket:1}},
 {live:true,globals:{stonks_mp_client_character_present:0}}
])assert.equal(run(patch),false,JSON.stringify(patch));
assert(run({live:true,globals:{stonks_mp_client_character_present:1}}));
console.log('PASS actual restored-session function: saved title replacement attaches; authenticated/live/route/role/presence guards retained');
