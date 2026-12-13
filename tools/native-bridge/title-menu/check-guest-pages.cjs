// Executes actual bounded Catspeak helpers after token translation. No engine,
// network, credentials, game saves or synthetic financial grants are involved.
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),assert=require('node:assert/strict');
const source=fs.readFileSync(process.env.STONKS_MEOW_SOURCE || path.resolve(__dirname,'../../../mods/stonks_multiplayer.meow'),'utf8');
const perksUI=source.includes('mp_guest_catalog_reset = fun (');
function translate(text){let out='',quote='',escaped=false,comment=false;for(let i=0;i<text.length;i++){const c=text[i];
 if(comment){if(c==='\n'){comment=false;out+=c;}continue;}if(quote){out+=c;if(escaped)escaped=false;else if(c==='\\')escaped=true;else if(c===quote)quote='';continue;}
 if(c==='-'&&text[i+1]==='-'){comment=true;i++;continue;}if(c==='"'||c==="'"){quote=c;out+=c;continue;}
 if(/[A-Za-z_]/.test(c)){let e=i+1;while(e<text.length&&/[A-Za-z_0-9]/.test(text[e]))e++;let w=text.slice(i,e);out+=({and:'&&',or:'||',fun:'function'})[w]??w;i=e-1;}else out+=c;}return out;}
let globals,writes,opened,edited,checks=0,clock=100;const key=x=>x.repeat(32),plain=x=>JSON.parse(JSON.stringify(x));
const context=vm.createContext({multiplayer:{},is_real:x=>typeof x==='number'&&Number.isFinite(x),is_string:x=>typeof x==='string',
 is_struct:x=>x!==null&&typeof x==='object'&&!Array.isArray(x),is_array:Array.isArray,is_undefined:x=>x===undefined,is_bool:x=>typeof x==='boolean',
 floor:Math.floor,min:Math.min,max:Math.max,real:Number,string:String,string_length:x=>x.length,string_byte_length:x=>Buffer.byteLength(x),
 string_trim:x=>x.trim(),string_char_at:(x,i)=>x.charAt(i-1),string_pos:(x,s)=>s.indexOf(x)+1,ord:x=>x.charCodeAt(0),
 array_length:x=>x.length,array_push:(a,v)=>a.push(v),array_delete:(a,i,n)=>a.splice(i,n),string_repeat:(s,n)=>s.repeat(n),get_timer:()=>clock,json_stringify:JSON.stringify,json_parse:JSON.parse,
 native_hex:(x,n)=>typeof x==='string'&&x.length===n&&/^[0-9a-f]+$/.test(x),
 variable_global_exists:k=>globals.has(k),variable_global_get:k=>globals.get(k),variable_global_set:(k,v)=>{globals.set(k,v);writes.push([k,v]);},
 variable_struct_exists:(x,k)=>Object.hasOwn(x,k),variable_struct_get:(x,k)=>x[k],title_screen_active:()=>true,
 mp_title_open:page=>{context.multiplayer.title_page=page;opened.push(page);},begin_native_edit:field=>edited.push(field),
 reject_session:()=>{throw Error('guest page must not reject transport');}});
const names=['mp_guest_integer','mp_guest_busy','mp_guest_refresh','mp_guest_reset','mp_guest_financial','mp_guest_bootstrap_valid',
 'mp_guest_send','mp_guest_select','mp_guest_company','mp_guest_market_revision','mp_guest_quote_request','mp_guest_quote_valid','mp_guest_confirm',
 'mp_guest_receive_action','mp_guest_step','mp_guest_input','mp_setup_text_valid'];
if(perksUI)names.push('mp_guest_known_perk','mp_guest_catalog_reset','mp_guest_perk_row_valid','mp_guest_catalog_receive','mp_guest_catalog_sync_binding','mp_guest_catalog_step',
 'mp_guest_perk_selected','mp_guest_perk_find','mp_guest_perks_valid','mp_guest_perk_toggle','mp_guest_visible_perks','mp_guest_perks_input');
for(const name of names){const start=source.indexOf(name+' = fun (');assert(start>=0,name);const end=/\r?\n}\r?\n/g;end.lastIndex=start;const found=end.exec(source);assert(found,name);vm.runInContext(translate(source.slice(start,found.index+found[0].length)),context);}
const pending=()=>({kind:'actor_bootstrap',schema:1,phase:'selection_pending',financialEnabled:false,financialProfile:'none',wholeActorReady:false,
 world:key('b'),player:key('c'),actor:key('c'),incarnation:0,actorRevision:0,configurationRevision:1,worldRevision:0,private:{}});
const financial=()=>({...pending(),phase:'financial_initialized',financialEnabled:true,financialProfile:'cash_long_shares_v1',incarnation:1,actorRevision:2,worldRevision:3,
 private:{name:'Ada',cash:750000,debt:0,positions:[{issuer:key('d'),quantity:3,costBasis:300}]}});
function reset(state=pending()){globals=new Map([['stonks_mp_native_action_next_id',1],['stonks_mp_native_action_pending',0]]);writes=[];opened=[];edited=[];
 context.multiplayer={native_mode:true,session_role:'guest',session_ready:true,native_session_id:key('a'),native_action_pending:false,
 guest_bootstrap:state,guest_bootstrap_seen:'',guest_action:undefined,guest_quote:undefined,guest_character_name:'Ada',guest_company:0,guest_company_page:0,
 guest_trade_side:'buy',guest_trade_quantity:'10',session_note:'',title_menu:true,title_page:'join',guest_world:{revision:100,marketRevision:5,companies:[{id:key('d'),name:'Acme',report_price:100,capitalization:10000}]}};
 if(perksUI)Object.assign(context.multiplayer,{guest_catalog_session:key('a'),guest_catalog:{world:key('b'),configurationRevision:1,catalogFingerprint:'e'.repeat(64),factoryAvailable:true},
 guest_catalog_rows:['bookworm','driver','corporate_insider','gambler'].map(id=>({id,label:'Native fixture '+id,description:'Actual fixture description',unlockHint:'',visible:true,unlocked:true,factorySupported:true,incompatibleWith:[]})),
 guest_catalog_complete:true,guest_catalog_next:4,guest_catalog_retry_at:0,guest_perks:['bookworm'],guest_perk_focus:0,guest_perk_page:0,guest_perk_text_page:0,guest_perk_text_pages:1});}
function check(value){checks++;assert(value,'check '+checks);}function payload(){return JSON.parse(globals.get('stonks_mp_native_action_payload'));}
reset();check(context.mp_guest_bootstrap_valid(pending()));check(context.mp_guest_bootstrap_valid(financial()));
for(const patch of [{wholeActorReady:true},{actor:key('e')},{configurationRevision:0},{phase:'ready'},{financialEnabled:true}])check(!context.mp_guest_bootstrap_valid({...pending(),...patch}));
for(const patch of [{financialEnabled:false},{financialProfile:'full_actor'},{incarnation:0},{actorRevision:NaN},{private:{name:'Ada',cash:-1,debt:0,positions:[]}}])check(!context.mp_guest_bootstrap_valid({...financial(),...patch}));
check(!context.mp_setup_text_valid('trade_quantity','1.5'));check(!context.mp_setup_text_valid('trade_quantity','abc'));check(context.mp_setup_text_valid('trade_quantity','123'));
check(!context.mp_setup_text_valid('actor_name','x'.repeat(65)));check(context.mp_setup_text_valid('actor_name','Ada'));
context.mp_guest_select();check(context.multiplayer.native_action_pending);
if(perksUI){assert.deepEqual(Object.keys(payload()).sort(),['actorRevision','catalogFingerprint','configurationRevision','kind','name','previousIncarnation','schema','selectedPerks'].sort());
 assert.deepEqual(payload(),{kind:'actor_select',schema:2,name:'Ada',selectedPerks:['bookworm'],configurationRevision:1,catalogFingerprint:'e'.repeat(64),previousIncarnation:0,actorRevision:0});}
else assert.deepEqual(payload(),{kind:'actor_select',name:'Ada',choice:0,configurationRevision:1,previousIncarnation:0,actorRevision:0});
const before=writes.length;context.mp_guest_select();check(writes.length===before);
check(context.mp_guest_receive_action({request:1,session:key('a'),result:{ok:true,code:'committed'}}));check(!context.multiplayer.native_action_pending);
check(context.multiplayer.guest_bootstrap.phase==='selection_pending');check(globals.get('stonks_mp_native_actor_refresh')===1);
for(const next of [0,-1,1.5,9007199254740992]){reset();globals.set('stonks_mp_native_action_next_id',next);check(!context.mp_guest_send({kind:'probe'},'probe'));check(!globals.has('stonks_mp_native_action_payload'));}
reset();globals.set('stonks_mp_native_action_pending',1);check(!context.mp_guest_send({kind:'probe'},'probe'));
reset(financial());context.mp_guest_quote_request();const request=payload();assert.deepEqual(Object.keys(request).sort(),['kind','issuer','side','quantity','incarnation','actorRevision','marketRevision'].sort());
check(request.marketRevision===5&&request.actorRevision===2&&request.quantity===10&&request.issuer===key('d'));
const quote={ok:true,code:'quote',quote:key('e'),issuer:key('d'),side:'buy',quantity:10,gross:1000,fee:5,worldRevision:3,marketRevision:5,issuerRevision:0,actorRevision:2,incarnation:1,expiresAtMs:100000};
check(context.mp_guest_quote_valid(quote,context.multiplayer.guest_action));
for(const patch of [{issuer:key('f')},{side:'sell'},{quantity:11},{gross:-1},{fee:Infinity},{marketRevision:4},{actorRevision:1},{incarnation:2},{quote:'bad'},{expiresAtMs:0}])check(!context.mp_guest_quote_valid({...quote,...patch},context.multiplayer.guest_action));
check(!context.mp_guest_receive_action({request:9,session:key('a'),result:quote}));check(context.multiplayer.native_action_pending);
check(!context.mp_guest_receive_action({request:1,session:key('b'),result:quote}));
check(context.mp_guest_receive_action({request:1,session:key('a'),result:quote}));check(context.multiplayer.guest_quote.quote===quote.quote);
globals.set('stonks_mp_native_action_next_id',2);context.mp_guest_confirm();const execution=payload();
assert.deepEqual(Object.keys(execution).sort(),['kind','quote','issuer','side','quantity','incarnation','actorRevision','worldRevision','marketRevision','issuerRevision'].sort());
check(execution.quote===quote.quote&&execution.worldRevision===3);check(context.multiplayer.guest_quote===undefined);
check(context.mp_guest_receive_action({request:2,session:key('a'),result:{ok:true,code:'accepted'}}));check(globals.get('stonks_mp_native_actor_refresh')===1);
check(context.multiplayer.guest_bootstrap.private.cash===750000&&context.multiplayer.guest_bootstrap.private.positions[0].quantity===3);
reset(financial());context.multiplayer.guest_quote=quote;context.multiplayer.guest_world.revision=101;context.mp_guest_step();check(context.multiplayer.guest_quote===quote);
context.multiplayer.guest_world.marketRevision=6;context.mp_guest_step();check(context.multiplayer.guest_quote===undefined);
for(const revision of [undefined,0,-1,1.5,Infinity]){reset(financial());context.multiplayer.guest_world.marketRevision=revision;check(context.mp_guest_market_revision()===0);context.mp_guest_quote_request();check(!globals.has('stonks_mp_native_action_payload'));}
for(const text of ['','0','-1','NaN','1.5']){reset(financial());context.multiplayer.guest_trade_quantity=text;context.mp_guest_quote_request();check(!globals.has('stonks_mp_native_action_payload'));}
reset();globals.set('stonks_mp_native_actor_bootstrap',JSON.stringify(financial()));context.mp_guest_step();check(context.multiplayer.title_page==='exchange');check(!globals.has('stonks_mp_native_action_payload'));
context.multiplayer.title_page='character';globals.set('stonks_mp_native_actor_bootstrap',JSON.stringify({...financial(),actorRevision:3}));context.mp_guest_step();check(context.multiplayer.title_page==='character');
reset(financial());context.multiplayer.title_page='exchange';globals.set('stonks_mp_native_actor_bootstrap',JSON.stringify({...pending(),phase:'retired',incarnation:1}));context.mp_guest_step();check(context.multiplayer.title_page==='character');
reset(financial());context.multiplayer.guest_world.companies=Array.from({length:12},(_,i)=>({id:key('d'),name:'Company'+i}));context.mp_guest_input('exchange',220,185);check(context.multiplayer.guest_company_page===1);
context.mp_guest_input('exchange',50,100);check(context.multiplayer.guest_company===6);context.mp_guest_input('exchange',400,135);check(context.multiplayer.guest_trade_side==='sell');
context.mp_guest_input('exchange',300,170);check(edited.includes('trade_quantity'));context.mp_guest_input('character',50,98);check(!edited.includes('actor_name'));
reset();context.mp_guest_input('character',50,perksUI?90:98);check(edited.includes('actor_name'));
let perkChecks=0;
if(perksUI){const startChecks=checks;
 const row=id=>({id,label:'Native fixture label '+id,description:'Actual fixture native description',unlockHint:'Native fixture hint',visible:true,unlocked:true,factorySupported:false,incompatibleWith:[]});
 const page=(cursor,rows,complete=false,patch={})=>({ok:true,kind:'perk_catalog',schema:1,world:key('b'),configurationRevision:1,catalogFingerprint:'e'.repeat(64),minSelected:1,maxSelected:3,factoryAvailable:false,page:cursor,nextPage:cursor+rows.length,complete,perks:rows,...patch});
 reset();context.multiplayer.title_page='character';context.mp_guest_catalog_reset();clock=100;context.mp_guest_catalog_step();
 assert.deepEqual(payload(),{kind:'perk_catalog',page:0,configurationRevision:0,catalogFingerprint:''});check(context.multiplayer.native_action_pending);
 check(context.mp_guest_receive_action({request:1,session:key('a'),result:page(0,[row('bookworm'),row('driver')])}));
 check(context.multiplayer.guest_catalog_rows.length===2&&!context.multiplayer.guest_catalog_complete);
 globals.set('stonks_mp_native_action_next_id',2);context.mp_guest_catalog_step();check(payload().page===2&&payload().configurationRevision===1&&payload().catalogFingerprint==='e'.repeat(64));
 check(context.mp_guest_receive_action({request:2,session:key('a'),result:page(2,[row('corporate_insider'),row('gambler'),row('frugal')],true)}));
 check(context.multiplayer.guest_catalog_complete&&context.multiplayer.guest_catalog_rows.length===5);
 context.mp_guest_perk_toggle(0);check(context.multiplayer.guest_perks[0]==='bookworm'&&context.mp_guest_perks_valid(false));
 check(!context.mp_guest_perks_valid(true));const count=writes.length;context.mp_guest_select();check(writes.length===count&&!context.multiplayer.native_action_pending);
 context.mp_guest_perk_toggle(1);context.mp_guest_perk_toggle(2);check(context.multiplayer.guest_perks.length===3);context.mp_guest_perk_toggle(3);check(context.multiplayer.guest_perks.length===3);
 context.mp_guest_perk_toggle(1);check(context.multiplayer.guest_perks.length===2);
 context.multiplayer.guest_catalog_rows[3].unlocked=false;context.mp_guest_perk_toggle(3);check(!context.multiplayer.guest_perks.includes('gambler'));
 context.multiplayer.guest_perks=[];context.multiplayer.guest_catalog_rows[0].incompatibleWith=['driver'];context.mp_guest_perk_toggle(1);context.mp_guest_perk_toggle(0);check(context.multiplayer.guest_perks.length===1&&context.multiplayer.guest_perks[0]==='driver');
 context.multiplayer.guest_perks=[];context.mp_guest_perk_toggle(0);context.mp_guest_perk_toggle(1);check(context.multiplayer.guest_perks.length===1&&context.multiplayer.guest_perks[0]==='bookworm');
 context.multiplayer.guest_catalog_rows[0].visible=false;check(!plain(context.mp_guest_visible_perks()).includes(0));context.multiplayer.guest_perks=[];context.mp_guest_perk_toggle(0);check(context.multiplayer.guest_perks.length===0);
 context.mp_guest_perks_input(210,194);check(context.multiplayer.guest_perk_page===0); // four visible rows fit first page
 context.multiplayer.guest_perk_text_pages=3;context.mp_guest_perks_input(420,194);check(context.multiplayer.guest_perk_text_page===1);
 for(const patch of [{configurationRevision:2},{catalogFingerprint:'f'.repeat(64)},{world:key('c')},{factoryAvailable:true}]){
   reset();context.mp_guest_catalog_reset();check(context.mp_guest_catalog_receive(page(0,[row('bookworm')]),{page:0}));
   check(!context.mp_guest_catalog_receive(page(1,[row('driver')],true,patch),{page:1}));check(context.multiplayer.guest_catalog_rows.length===0&&!context.multiplayer.guest_catalog_complete);
 }
 reset();context.mp_guest_catalog_reset();check(context.mp_guest_catalog_receive(page(0,[row('bookworm')]),{page:0}));
 check(!context.mp_guest_catalog_receive(page(1,[row('bookworm')],true),{page:1}));check(context.multiplayer.guest_catalog_retry_at>clock);
 for(const bad of [{...row('bookworm'),id:'invented_effect'},{...row('bookworm'),unlocked:1},{...row('bookworm'),description:'x'.repeat(1025)},
  {...row('bookworm'),incompatibleWith:['driver','driver']},{...row('bookworm'),incompatibleWith:['bookworm']}])check(!context.mp_guest_perk_row_valid(bad));
 check(context.mp_guest_known_perk('gambler')&&!context.mp_guest_known_perk('host_effect_callback'));
 reset();context.multiplayer.title_page='character';const savedCatalog=context.multiplayer.guest_catalog,savedRows=context.multiplayer.guest_catalog_rows;
 globals.set('stonks_mp_native_actor_bootstrap',JSON.stringify({...pending(),phase:'unavailable',world:'0'.repeat(32),configurationRevision:0}));context.mp_guest_step();
 check(context.multiplayer.guest_catalog===savedCatalog&&context.multiplayer.guest_catalog_rows===savedRows&&context.multiplayer.guest_perks[0]==='bookworm');
 context.multiplayer.guest_catalog_complete=false;context.multiplayer.guest_catalog_next=4;context.multiplayer.guest_catalog_retry_at=clock+100;context.mp_guest_step();
 check(context.multiplayer.guest_catalog_rows===savedRows&&context.multiplayer.guest_catalog_next===4&&context.multiplayer.guest_perks[0]==='bookworm');
 context.multiplayer.guest_world.world=key('f');context.mp_guest_catalog_sync_binding();check(context.multiplayer.guest_catalog===undefined&&context.multiplayer.guest_perks.length===0);
 reset();context.multiplayer.native_session_id=key('f');context.mp_guest_catalog_sync_binding();check(context.multiplayer.guest_catalog===undefined&&context.multiplayer.guest_perks.length===0);
 reset();context.multiplayer.guest_catalog.factoryAvailable=false;context.mp_guest_select();check(!globals.has('stonks_mp_native_action_payload'));
 reset();context.multiplayer.guest_catalog_complete=false;context.mp_guest_select();check(!globals.has('stonks_mp_native_action_payload'));
 reset();context.multiplayer.guest_catalog.world=key('f');context.mp_guest_select();check(!globals.has('stonks_mp_native_action_payload'));
 reset();context.multiplayer.guest_catalog.configurationRevision=2;context.mp_guest_select();check(!globals.has('stonks_mp_native_action_payload'));
 assert(!source.includes('"Ordinary profile"'));assert(!source.includes('kind: "actor_select", name: name, choice: 0'));
 assert(source.includes('renderer.page(multiplayer.guest_perk_text_page).draw(253, 126)'));
 assert(source.includes('inflation: global.cpi_rate'));assert(!source.includes('inflation: global.inflation'));
 perkChecks=checks-startChecks;
}
for(const name of names){const start=source.indexOf(name+' = fun (');const end=/\r?\n}\r?\n/g;end.lastIndex=start;const found=end.exec(source);const body=source.slice(start,found.index);
 assert(!/gostart|start_game\(|room_goto|global\.(money|dolg|company_ac)\s*=|variable_global_set\("(money|dolg|company_ac)"/.test(body),name+' may not create/write native world');}
assert(source.includes('mp_market_issuer_id = fun (slot)')&&source.includes('stonks_mp_authoritative_issuer_ids'));
console.log(JSON.stringify({status:'PASS',checks,perkChecks,scope:'actual guest helpers; authenticated mailbox, native catalog paging/locks/compatibility/factory gate, immutable quotes, no native state writes',nativeCatspeakCompile:false,nativeUiRuntime:false}));
