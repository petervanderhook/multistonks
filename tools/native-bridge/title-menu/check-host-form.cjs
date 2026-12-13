// Execute actual bounded Catspeak helper bodies after token translation.
// This checks the form/bridge contract, not Catspeak compilation or native UI.
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const source = fs.readFileSync(process.env.STONKS_MEOW_SOURCE || path.resolve(__dirname, '../../../mods/stonks_multiplayer.meow'), 'utf8');
function translate(text) {
  let output = '', quote = '', escaped = false, comment = false;
  for (let i = 0; i < text.length; ++i) {
    const c = text[i];
    if (comment) { if (c === '\n') { comment = false; output += c; } continue; }
    if (quote) {
      output += c;
      if (escaped) escaped = false;
      else if (c === '\\') escaped = true;
      else if (c === quote) quote = '';
      continue;
    }
    if (c === '-' && text[i + 1] === '-') { comment = true; ++i; continue; }
    if (c === '"' || c === "'") { quote = c; output += c; continue; }
    if (/[A-Za-z_]/.test(c)) {
      let end = i + 1;
      while (end < text.length && /[A-Za-z_0-9]/.test(text[end])) ++end;
      const word = text.slice(i, end);
      output += ({and:'&&', or:'||', fun:'function'})[word] ?? word;
      i = end - 1;
    } else output += c;
  }
  return output;
}
let globals, writes, started, rejected, commands, nativeAvailable, startSucceeds;
const initial = () => ({setup_loaded:false, setup_draft:undefined, session_role:'',
  session_note:'', native_mode:false, session_ready:false, session_end:false,
  native_session_state:'', native_join_credential:'', native_port:'49312', host_create_expected:0,
  host_create_pending:undefined, host_create_phase:'idle', host_create_note:'',
  title_menu:true, restore_native_submenu:true, native_edit_field:'player_name',
  native_edit_original:'old'});
const context = vm.createContext({
  multiplayer:initial(),
  is_real:v=>typeof v === 'number' && Number.isFinite(v),
  is_string:v=>typeof v === 'string', is_struct:v=>v !== null && typeof v === 'object' && !Array.isArray(v),
  is_undefined:v=>v === undefined, floor:Math.floor, max:Math.max,
  string_length:v=>v.length, string_byte_length:v=>Buffer.byteLength(v),
  string_copy:(s,i,n)=>Array.from(s).slice(i-1,i-1+n).join(''),
  string_trim:v=>v.trim(), string_char_at:(s,i)=>s.charAt(i-1),
  string_pos:(c,s)=>s.indexOf(c)+1, ord:c=>c.charCodeAt(0),
  array_length:a=>a.length, json_stringify:JSON.stringify, string:String, real:Number,
  write_probe:()=>{}, send_native_command:command=>commands.push(command),
  variable_global_exists:k=>globals.has(k), variable_global_get:k=>globals.get(k),
  variable_global_set:(k,v)=>{globals.set(k,v); writes.push([k,v]);},
  variable_struct_exists:(v,k)=>Object.hasOwn(v,k),
  variable_struct_get:(v,k)=>v[k], variable_struct_set:(v,k,x)=>{v[k]=x;},
  native_session_available:()=>nativeAvailable,
  native_hex:(s,n)=>typeof s === 'string' && s.length === n && /^[0-9a-f]+$/.test(s),
  reject_session:note=>{rejected.push(note);context.multiplayer.session_end=true;},
  start_session:role=>{
    started.push(role);
    if (startSucceeds) {
      context.multiplayer.session_role=role;
      context.multiplayer.native_mode=true;
    } else context.multiplayer.session_note='Invalid port.';
  }
});
for (const name of ['native_owned_host_enabled','native_host_creation_available','mp_setup_defaults','mp_setup_index_valid','mp_setup_ensure',
  'mp_setup_save_draft','mp_setup_text_valid','mp_title_validate_host','mp_guest_reset','mp_guest_catalog_reset','mp_guest_native_yield',
  'mp_host_creation_request','mp_owned_host_submit','mp_owned_host_step','mp_host_creation_step','mp_title_connect','mp_title_close','start_native_session']) {
  const start = source.indexOf(name + ' = fun (');
  if(start<0&&name==='mp_guest_catalog_reset')continue;
  assert(start >= 0, name);
  const endMatch = /\r?\n}\r?\n/g;
  endMatch.lastIndex = start;
  const end = endMatch.exec(source);
  assert(end, name + ' terminator');
  vm.runInContext(translate(source.slice(start, end.index + end[0].length)), context);
}
function reset(saved,profile) {
  globals=new Map([['stonks_mp_host_bootstrap_ready',0],['stonks_mp_host_create_available',1]]);
  writes=[]; started=[]; rejected=[]; commands=[]; nativeAvailable=true; startSucceeds=true;
  if (saved) globals.set('stonks_mp_setup_draft',saved);
  if (profile!==undefined) globals.set('stonks_mp_profile_name',profile);
  context.multiplayer=initial(); context.mp_setup_ensure();
}
const plain = v=>JSON.parse(JSON.stringify(v));
for (const [profile,expected] of [['  Tokyo LAN 211 ', 'Tokyo LAN 211'],['', 'Player'],['bad|name','Player'],
  [null,'Player'],['a'.repeat(35),'a'.repeat(24)],['東'.repeat(24),'東'.repeat(21)]]) {
  reset(null,profile);
  assert.equal(context.multiplayer.setup_draft.player_name,expected);
}
reset({schema:2,player_name:'Edited name'},'Profile');
assert.equal(context.multiplayer.setup_draft.player_name,'Edited name');
reset({schema:1,market:1,dividends:1,pace:3,companies:'23',starting_cash:'12345'});
assert.deepEqual(plain(context.multiplayer.setup_draft),{
  schema:2,player_name:'Player',game_name:'My game',difficulty:1,cash_preset:2,
  company_count:12,dividends_option:0,luck_option:0,players:3,listen_scope:0});
reset({schema:2,player_name:'Host',game_name:'World',difficulty:3,cash_preset:3,
  company_count:14,dividends_option:1,luck_option:2,players:2});
assert.deepEqual(plain(context.multiplayer.setup_draft),{schema:2,player_name:'Host',game_name:'World',
  difficulty:3,cash_preset:3,company_count:14,dividends_option:1,luck_option:2,players:2,listen_scope:0});
reset({schema:2,difficulty:4,cash_preset:-1,company_count:18,dividends_option:2,luck_option:3,players:4});
assert.equal(context.multiplayer.setup_draft.company_count,12);
assert.equal(context.multiplayer.setup_draft.difficulty,1);
reset();
let validCombinations=0;
for (let difficulty=0;difficulty<4;++difficulty)
for (let cash_preset=0;cash_preset<4;++cash_preset)
for (const company_count of [6,7,8,9,10,11,12,13,14])
for (let dividends_option=0;dividends_option<2;++dividends_option)
for (let luck_option=0;luck_option<3;++luck_option)
for (let players=0;players<4;++players) {
  Object.assign(context.multiplayer.setup_draft,{difficulty,cash_preset,company_count,dividends_option,luck_option,players});
  assert.equal(context.mp_title_validate_host(),true);
  const request=plain(context.mp_host_creation_request(42));
  assert.deepEqual(request,{schema:1,requestId:42,playerName:'Player',gameName:'My game',
    difficulty,cashPreset:cash_preset,companyCount:company_count,dividendsOption:dividends_option,
    luckOption:luck_option,playerLimit:[3,4,8,200][players],clockRate:0.6});
  assert(Buffer.byteLength(JSON.stringify(request))<=2048);
  ++validCombinations;
}
let invalidCases=0;
for (const [field,values] of Object.entries({difficulty:[-1,4,0.5,'1'],cash_preset:[4,-1],
  company_count:[0,2,5,15,18,24,30,31,12.5,'12'],dividends_option:[2,-1],luck_option:[3,-1],
  players:[4,-1],player_name:['','   ','bad|name','bad\nname','x'.repeat(25)],game_name:['','\t','x'.repeat(25)]})) {
  for (const value of values) {
    reset();context.multiplayer.setup_draft[field]=value;
    assert.equal(context.mp_title_validate_host(),false,field+'='+JSON.stringify(value));++invalidCases;
  }
}
reset();context.mp_title_connect('host');
assert.deepEqual(started,['host']);
assert.equal(context.multiplayer.host_create_expected,1);
assert(context.multiplayer.host_create_pending);
assert.equal(globals.has('stonks_mp_host_create_request'),false,'No request before transport ready');
context.mp_title_connect('host');assert.deepEqual(started,['host'],'Duplicate click cannot restart transport');
context.mp_host_creation_step();assert.equal(globals.has('stonks_mp_host_create_request'),false);
Object.assign(context.multiplayer,{session_ready:true,native_session_state:'hosting'});
context.mp_host_creation_step();assert.equal(globals.has('stonks_mp_host_create_request'),false,'Bootstrap must be ready');
globals.set('stonks_mp_host_bootstrap_ready',1);
for (const state of ['connected','connecting','error']) {
  context.multiplayer.native_session_state=state;context.mp_host_creation_step();
  assert.equal(globals.has('stonks_mp_host_create_request'),false,'Host must be listening');
}
context.multiplayer.native_session_state='hosting';context.multiplayer.session_end=true;
context.mp_host_creation_step();assert.equal(globals.has('stonks_mp_host_create_request'),false);
context.multiplayer.session_end=false;context.mp_host_creation_step();
assert.equal(context.multiplayer.host_create_phase,'queued');
assert.equal(context.multiplayer.host_create_pending,undefined);
assert.equal(JSON.parse(globals.get('stonks_mp_host_create_request')).requestId,1);
for(let i=0;i<5;++i)context.mp_host_creation_step();
assert.equal(writes.filter(([key])=>key==='stonks_mp_host_create_request').length,1,'Exactly one submission');
context.mp_title_close();assert.equal(context.multiplayer.title_menu,true,'Queued request keeps form until native response');
globals.set('stonks_mp_host_create_request_id',2);
globals.set('stonks_mp_host_create_phase','accepted');globals.set('stonks_mp_host_create_status','Accepted');
context.mp_host_creation_step();assert.equal(context.multiplayer.title_menu,true,'Ignore stale or foreign request status');
globals.set('stonks_mp_host_create_request_id',1);
for (const phase of ['idle','bogus']) {
  globals.set('stonks_mp_host_create_phase',phase);context.mp_host_creation_step();
  assert.equal(context.multiplayer.title_menu,true,'Unknown phase cannot close form');
}
globals.set('stonks_mp_host_create_phase','accepted');globals.set('stonks_mp_host_create_status','x'.repeat(513));
context.mp_host_creation_step();assert.equal(context.multiplayer.title_menu,true,'Oversized status refused');
globals.set('stonks_mp_host_create_phase','failed');globals.set('stonks_mp_host_create_status','Native guard refused');
context.mp_host_creation_step();assert.equal(context.multiplayer.title_menu,true);
assert.equal(context.multiplayer.host_create_note,'Native guard refused');
for (const phase of ['accepted','closing_menu','picking_slot','slot_reserved','creating_world','host_character']) {
  Object.assign(context.multiplayer,{title_menu:true,restore_native_submenu:true});
  globals.set('stonks_mp_host_create_phase',phase);context.mp_host_creation_step();
  assert.equal(context.multiplayer.title_menu,false);assert.equal(context.multiplayer.restore_native_submenu,false);
  assert.equal(globals.get('stonks_mp_custom_title_open'),0);
}
context.multiplayer.title_menu=true;context.multiplayer.session_role='guest';context.mp_host_creation_step();
assert.equal(context.multiplayer.title_menu,true,'Prior Host status cannot close guest form');
reset();context.mp_title_connect('host');context.mp_title_close();
assert.equal(context.multiplayer.host_create_pending,undefined);assert.equal(rejected.length,1,'Cancel before submission stops transport');
reset();globals.set('stonks_mp_host_create_counter',4);globals.set('stonks_mp_host_create_request_id',8);
context.mp_title_connect('host');assert.equal(context.multiplayer.host_create_expected,9,'IDs survive reload');
for(const value of [-1,1.5,'1',NaN,9007199254740000]) {
  reset();globals.set('stonks_mp_host_create_counter',value);context.mp_title_connect('host');
  assert.equal(started.length,0,'Invalid counter refuses connection');
}
reset();globals.delete('stonks_mp_host_bootstrap_ready');context.mp_title_connect('host');assert.equal(started.length,0);
for(const available of [0,2,'1',undefined]) {
  reset();globals.set('stonks_mp_host_create_available',available);context.mp_title_connect('host');
  assert.equal(started.length,0,'Unavailable native guards must not open transport');
}
reset();startSucceeds=false;context.mp_title_connect('host');assert.equal(context.multiplayer.host_create_pending,undefined);
reset();context.mp_title_connect('host');
context.multiplayer.host_create_pending.gameName='x'.repeat(2048);
Object.assign(context.multiplayer,{session_ready:true,native_session_state:'hosting'});
globals.set('stonks_mp_host_bootstrap_ready',1);context.mp_host_creation_step();
assert.equal(globals.has('stonks_mp_host_create_request'),false);assert.equal(rejected.length,1);
reset();context.multiplayer.native_join_credential='a'.repeat(96);context.mp_title_connect('guest');
assert.deepEqual(started,['guest']);assert.equal(context.multiplayer.host_create_pending,undefined);
for(let players=0;players<4;++players) {
  reset();context.multiplayer.setup_draft.players=players;context.start_native_session('host');
  assert.deepEqual(commands,['host|49312|'+[3,4,8,200][players]+'|loopback'],'Admission limit and default loopback are in transport request');
  assert.equal(context.multiplayer.native_max_players,[3,4,8,200][players]);
}
for(const [scope,token] of [[0,'loopback'],[1,'all']]){reset();context.multiplayer.setup_draft.listen_scope=scope;context.start_native_session('host');assert.deepEqual(commands,['host|49312|200|'+token]);}
for(const scope of [-1,2,'1',0.5]){reset();context.multiplayer.setup_draft.listen_scope=scope;context.start_native_session('host');assert.equal(commands.length,0);assert.equal(context.mp_title_validate_host(),false);}
reset({schema:2,listen_scope:1});assert.equal(context.multiplayer.setup_draft.listen_scope,1);
reset({schema:2,listen_scope:2});assert.equal(context.multiplayer.setup_draft.listen_scope,0);
for(const port of ['','0','65536','999999','12a']) {
  reset();context.multiplayer.native_port=port;context.start_native_session('host');
  assert.equal(commands.length,0,'Invalid port must not start transport');
}
for(const label of ['"Monthly"','"Yearly"','"Historical"','"Random"'])assert(!source.includes(label));
assert(source.includes('"60% (fixed)", false, false'));
assert(source.includes('mp_host_creation_step()'));
// The ordinary Host button starts a separate world; the visible owner joins
// with normal guest character authority and does not open a second listener.
for (const [choice, humanCount] of [[0,3],[1,4],[2,8],[3,200]]) {
  reset(); globals.set('stonks_mp_owned_host_enabled',1); globals.set('stonks_mp_owned_host_available',1);
  context.multiplayer.setup_draft.players=choice;
  context.mp_title_connect('host');
  assert.equal(started.length,0); assert.equal(commands.length,0);
  assert.equal(context.multiplayer.host_create_phase,'starting_worker');
  const request=JSON.parse(globals.get('stonks_mp_owned_host_request'));
  assert.equal(request.schema,2);
  assert.equal(request.playerLimit,humanCount); assert.equal(request.port,49312);
  assert.equal(request.listenScope,0); assert.equal(Object.keys(request).length,12);
  context.mp_title_connect('host');
  assert.equal(writes.filter(([k])=>k==='stonks_mp_owned_host_request').length,1);
  globals.set('stonks_mp_owned_host_request_id',2); globals.set('stonks_mp_owned_host_phase','connecting_player');
  globals.set('stonks_mp_owned_host_note','Connecting'); context.mp_owned_host_step();
  assert.equal(context.multiplayer.native_mode,false,'Foreign request cannot open the player connection');
  globals.set('stonks_mp_owned_host_request_id',1); context.mp_owned_host_step();
  assert.equal(context.multiplayer.session_role,'guest'); assert.equal(context.multiplayer.native_mode,true);
  assert.equal(context.multiplayer.title_page,'join','Owner reaches the normal native character path');
  assert.equal(context.multiplayer.session_ready,false,'Only authenticated native transport supplies readiness');
}
for (const port of ['','0','65536','12a']) {
  reset(); globals.set('stonks_mp_owned_host_enabled',1); globals.set('stonks_mp_owned_host_available',1);
  context.multiplayer.native_port=port; context.mp_title_connect('host');
  assert(!globals.has('stonks_mp_owned_host_request')); assert.equal(started.length,0);
}
console.log(JSON.stringify({status:'PASS',validCombinations,invalidCases,
  scope:'Actual translated form helpers, native readiness/one-shot/status contract',
  nativeCatspeakCompile:false,nativeUiRuntime:false}));
