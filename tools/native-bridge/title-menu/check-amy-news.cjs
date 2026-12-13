// Actual Catspeak helper behavior translated for a pure fixture. No game calls,
// private payloads, native writes, callbacks or synthetic item grants.
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),assert=require('node:assert/strict');
const source=fs.readFileSync(path.resolve(__dirname,'../../../mods/stonks_multiplayer.meow'),'utf8').replace(/\r\n/g,'\n');
function translate(text){let out='',quote='',escape=false,comment=false;for(let i=0;i<text.length;++i){const c=text[i];
 if(comment){if(c==='\n'){comment=false;out+=c;}continue;}if(quote){out+=c;if(escape)escape=false;else if(c==='\\')escape=true;else if(c===quote)quote='';continue;}
 if(c==='-'&&text[i+1]==='-'){comment=true;++i;continue;}if(c==='"'||c==="'"){quote=c;out+=c;continue;}
 if((c==='='||c==='!')&&text[i+1]==='='){out+=c==='='?'===':'!==';++i;continue;}
 if(/[A-Za-z_]/.test(c)){let e=i+1;while(e<text.length&&/[A-Za-z_0-9]/.test(text[e]))++e;const token=text.slice(i,e);out+=({and:'&&',or:'||',fun:'function',do:'try'})[token]??token;i=e-1;}else out+=c;}return out.replaceAll('catch error {','catch (error) {');}
let gameNow=2500000000,now=100,popups=[],calls=[],destroyed=[],checks=0,expectedDestroyType=1,calendarDay=1,calendarYear=1991,allowHorseBind=false,bindingCalls=[],annualColour=16748032;
const annualText=(name='Tokyo Stonks',colour=annualColour)=>`The year-in-review issue of [d#${colour}]${name}[/colour] is on your desk. Want to read it?`;
const context=vm.createContext({max:Math.max,ceil:Math.ceil,multiplayer:{},global:{},news_game_seconds:()=>gameNow,get_timer:()=>now,host_world_active:()=>true,
 is_undefined:v=>v===undefined,is_real:v=>typeof v==='number'&&Number.isFinite(v),is_string:v=>typeof v==='string',is_array:Array.isArray,
 is_bool:v=>typeof v==='boolean',floor:Math.floor,variable_global_exists:k=>Object.hasOwn(context.global,k),variable_global_get:k=>context.global[k],
 variable_struct_get:(v,k)=>v[k],variable_struct_get_names:v=>Object.keys(v),
 is_struct:v=>v!==null&&typeof v==='object'&&!Array.isArray(v),variable_struct_exists:(v,k)=>Object.hasOwn(v,k),
 variable_instance_exists:(v,k)=>Object.hasOwn(v,k),variable_instance_get:(v,k)=>v[k],variable_instance_set:(v,k,x)=>{assert(k==='deistvie'&&v.typenow===0&&['fishhh','gohomefromfishin2g'].includes(v.deistvie)&&x==='Pusto','Only audited OK callback is detached from native Destroy');v[k]=x;},
 asset_get_index:name=>name,txt:(n,...args)=>{if(n==='np_amy_annual'){assert(args.length===3&&args[0]===0&&args[1]===0&&typeof args[2].np_name==='string'&&Object.keys(args[2]).length===1,'Exact native fourth-argument brand substitution');return annualText(args[2].np_name);}return 'localized-'+n;},instance_exists:v=>v&&v.alive,
 string_length:v=>Array.from(v).length,string_byte_length:v=>Buffer.byteLength(v),string_copy:(v,p,n)=>Array.from(v).slice(p-1,p-1+n).join(''),string_char_at:(v,p)=>Array.from(v)[p-1]??'',string_pos:(a,b)=>b.indexOf(a)+1,string_trim:v=>v.trim(),ord:v=>v.codePointAt(0),
 instance_number:asset=>asset==='o_fade'?Number(context.fadeActive===true):popups.filter(v=>v.alive).length,instance_find:(_asset,i)=>popups.filter(v=>v.alive)[i],
 instance_destroy:popup=>{assert.equal(popup.typenow,expectedDestroyType,'Destroy retains original native type');if(popup.typenow===0&&popup.deistvie!=='Pusto')calls.push({action:popup.deistvie,args:[],fromNativeDestroy:true});destroyed.push(popup);popup.alive=false;},
 array_length:v=>v.length,array_create:n=>new Array(n),array_copy:(a,di,b,si,n)=>{for(let i=0;i<n;++i)a[di+i]=b[si+i];},
 array_insert:(a,i,v)=>a.splice(i,0,v),array_push:(a,v)=>a.push(v),
 news_calendar:()=>({year:calendarYear,month:1,day:calendarDay,ordinal:calendarYear*372+calendarDay}),news_timestamp:()=>'1991-01-01',news_insert_history:n=>context.multiplayer.event_history.push(n),
 write_probe:()=>{},report_unconverted_news_choice:()=>{},news_development_bind_share_introduction:()=>{},string:String,call_answer_apply:v=>{assert(allowHorseBind,'Only horsefinal may retain this fixture binding');bindingCalls.push(v);},
 script_execute_ext:(action,args)=>calls.push({action,args:Array.from(args)}),script_execute:action=>calls.push({action,args:[]})});
for(const name of ['market_news_update','market_replaced_popup','news_noop_decline','news_native_colour_text','news_annual_text_matches','capture_annual_review_notice','vacation_active','pending_vacation_fishing','open_vacation_fishing','update_vacation_toolbar','capture_fishing_tutorial_notice','news_choice_labels','capture_horse_final_bind','news_horse_final_valid','expire_horse_final_before_rollover','classify_host_notice','news_ipo_terms','classify_ipo_notice','classify_native_notice','news_ipo_valid','news_share_introduction_terms','news_share_identity','classify_share_introduction_notice','news_house_valid','news_offer_valid','replace_host_information_notices','run_news_action','acknowledge_news_notice','expire_news_notice','resolve_news_choice','valid_news_share','news_share_result','valid_yakuza_payment','news_day_expired','news_grace_seconds','news_now','news_pending','news_matches_category','filtered_news','mail_focus_arrival']){
 const start=source.indexOf(name+' = fun (');assert(start>=0);const end=/\r?\n}\r?\n/g;end.lastIndex=start;const match=end.exec(source);assert(match);vm.runInContext(translate(source.slice(start,match.index+match[0].length)),context);}
const fixture=()=>({alive:true,title:'localized-218',text:'localized-1926',deistvie:'s_ezda',typenow:1,vidmova:'Pusto',answer_bind:undefined,
 array_arguments_for_deistvie:[],deistvie3:0,buttons:0,scripts_array:0,array_buttons:0,mp_news_ready:true});
function reachBothDeadlines(notice){gameNow=notice.expires;now+=15000000;}
function reset(){calls=[];destroyed=[];popups=[fixture()];gameNow=2500000000;now=100;calendarDay=1;calendarYear=1991;allowHorseBind=false;bindingCalls=[];context.global={};expectedDestroyType=1;context.multiplayer={development_clock_ui:true,news_sequence:0,event_history:[],notices:[],events_open:false};}
function check(value){++checks;assert(value,'check '+checks);}
reset();let candidate=context.classify_host_notice(popups[0]);check(candidate.choice&&!candidate.phone&&!candidate.outing&&candidate.arguments.length===0);
for(const patch of [{text:'other localized offer'},{title:'other sender'},{deistvie:'sd_art'},{deistvie:'invite'},{typenow:4},{typenow:0},
 {vidmova:'other_decline'},{vidmova:'other_decline'},{answer_bind:{}},{answer_bind:()=>{}},{array_arguments_for_deistvie:[0]},
 {array_arguments_for_deistvie:['extra']},{deistvie3:1},{buttons:1},{scripts_array:[]},{array_buttons:[]}]){
 reset();Object.assign(popups[0],patch);check(context.classify_host_notice(popups[0])===undefined);context.replace_host_information_notices();check(destroyed.length===0&&context.multiplayer.notices.length===0);}
for(const missing of ['text','title','deistvie','typenow','vidmova','answer_bind','deistvie3','buttons','scripts_array','array_buttons']){
 reset();delete popups[0][missing];check(context.classify_host_notice(popups[0])===undefined);}
for(const empty of [[],0,undefined]){reset();popups[0].array_arguments_for_deistvie=empty;context.replace_host_information_notices();
 check(destroyed.length===1&&calls.length===0&&context.multiplayer.notices.length===1);const n=context.multiplayer.notices[0];
 check(n.duration===604800&&n.expires===gameNow+604800&&n.choice&&n.amy&&n.category==='Events'&&n.arguments.length===0&&n.answer_bind===undefined);}
reset();popups[0].mp_news_ready=false;context.replace_host_information_notices();check(destroyed.length===0&&context.multiplayer.notices.length===0);
for(const answer of [true,false]){reset();context.replace_host_information_notices();const n=context.multiplayer.notices[0];context.resolve_news_choice(n,answer);
 check(calls.length===1&&calls[0].action===(answer?'s_ezda':'Pusto')&&calls[0].args.length===0);context.resolve_news_choice(n,!answer);context.expire_news_notice(n);check(calls.length===1);}
reset();context.replace_host_information_notices();const n=context.multiplayer.notices[0];
gameNow=n.expires;
check(context.news_pending(n)&&context.news_grace_seconds(n)===15);
now+=14999999;
check(context.news_pending(n)&&context.news_grace_seconds(n)===1);
now+=1;
check(!context.news_pending(n));
context.resolve_news_choice(n,true);
check(n.state==='expired'&&calls.length===1&&calls[0].action==='Pusto');context.expire_news_notice(n);context.resolve_news_choice(n,true);check(calls.length===1);
const art=()=>{reset();Object.assign(popups[0],{title:'localized-1927',text:'localized-1928',deistvie:'sd_art'});};
for(const answer of [true,false]){art();context.replace_host_information_notices();const a=context.multiplayer.notices[0];
 check(destroyed.length===1&&calls.length===0&&a.duration===604800&&a.choice&&a.category==='Events'&&!a.amy&&a.answer_bind===undefined);
 context.resolve_news_choice(a,answer);check(calls.length===1&&calls[0].action===(answer?'sd_art':'Pusto')&&calls[0].args.length===0);
 context.resolve_news_choice(a,!answer);context.expire_news_notice(a);check(calls.length===1);}
art();context.replace_host_information_notices();const a=context.multiplayer.notices[0];reachBothDeadlines(a);context.expire_news_notice(a);context.resolve_news_choice(a,true);
check(a.state==='expired'&&calls.length===1&&calls[0].action==='Pusto');
for(const patch of [{text:'localized-1930'},{title:'localized-218'},{deistvie:'invite'},{typenow:4},{array_arguments_for_deistvie:[1]},
 {vidmova:'other_decline'},{answer_bind:{}},{deistvie3:1},{buttons:1},{scripts_array:[]},{array_buttons:[]}]){art();Object.assign(popups[0],patch);check(context.classify_host_notice(popups[0])===undefined);}
reset();Object.assign(popups[0],{title:'localized-1927',text:'localized-1930',deistvie:'invite'});context.replace_host_information_notices();
check(destroyed.length===0&&context.multiplayer.notices.length===0,'Receiver-dependent invite remains native');
const criticism=()=>{reset();expectedDestroyType=2;Object.assign(popups[0],{text:'localized-1452',deistvie:'s_negpr',typenow:2,vidmova:'s_negpr2'});};
for(const answer of [true,false]){criticism();context.replace_host_information_notices();const c=context.multiplayer.notices[0];
 check(destroyed.length===1&&calls.length===0&&c.duration===604800&&c.choice&&c.amy&&c.category==='Events'&&c.answer_bind===undefined);
 context.resolve_news_choice(c,answer);check(calls.length===1&&calls[0].action===(answer?'s_negpr':'s_negpr2')&&calls[0].args.length===0);
 context.resolve_news_choice(c,!answer);context.expire_news_notice(c);check(calls.length===1);}
criticism();context.replace_host_information_notices();const c=context.multiplayer.notices[0];reachBothDeadlines(c);context.resolve_news_choice(c,true);context.expire_news_notice(c);
check(c.state==='expired'&&calls.length===1&&calls[0].action==='s_negpr2');
for(const patch of [{text:'localized-1446'},{title:'localized-1927'},{deistvie:'s_biog'},{typenow:1},{typenow:4},{array_arguments_for_deistvie:[1]},
 {vidmova:'Pusto'},{vidmova:'other_decline'},{answer_bind:{}},{deistvie3:1},{buttons:1},{scripts_array:[]},{array_buttons:[]}]){criticism();Object.assign(popups[0],patch);check(context.classify_host_notice(popups[0])===undefined);}
const gathering=()=>{reset();Object.assign(popups[0],{title:'localized-162',text:'localized-3785\nlocalized-366',deistvie:'hikari_sbory_go'});};
for(const answer of [true,false]){gathering();context.replace_host_information_notices();const h=context.multiplayer.notices[0];
 check(h.same_day&&h.duration===604800&&context.news_pending(h));context.resolve_news_choice(h,answer);
 check(calls.length===1&&calls[0].action===(answer?'hikari_sbory_go':'Pusto'));context.resolve_news_choice(h,!answer);check(calls.length===1);}
for(const expireByDay of [false,true]){gathering();context.replace_host_information_notices();const h=context.multiplayer.notices[0];
 if(expireByDay)calendarDay=2;else reachBothDeadlines(h);check(!context.news_pending(h));context.resolve_news_choice(h,true);
 check(h.state==='expired'&&calls.length===1&&calls[0].action==='Pusto');context.expire_news_notice(h);check(calls.length===1);}
gathering();context.replace_host_information_notices();const h=context.multiplayer.notices[0];calendarDay=2;
check(context.news_day_expired(h));context.expire_news_notice(h);check(calls.length===1&&calls[0].action==='Pusto');
for(const patch of [{text:'localized-3785 localized-366'},{text:'localized-3785\n\nlocalized-366'},{title:'localized-218'},
 {typenow:2},{deistvie:'s_charity'},{vidmova:'other_decline'},{array_arguments_for_deistvie:[1]},{answer_bind:{}}]){gathering();Object.assign(popups[0],patch);check(context.classify_host_notice(popups[0])===undefined);}
const horse=()=>{reset();expectedDestroyType=2;allowHorseBind=true;context.global={stonks_mp_before_day_rollover_available:1,horse_race_final_pending_year:1991,human_name:['a','b','c'],human_surname:['a','b','c']};Object.assign(popups[0],{title:'native localized contact',text:'localized-horse_final_invite_call',deistvie:'horse_race_final_invite_accept',vidmova:'horse_race_final_invite_decline',typenow:2,answer_bind:{caller:0}});};
for(const answer of [true,false]){horse();context.replace_host_information_notices();const h=context.multiplayer.notices[0];check(h.horse_final&&h.same_day&&h.horse_year===1991&&h.duration===604800&&h.answer_bind===popups[0].answer_bind);context.resolve_news_choice(h,answer);check(h.state===(answer?'accepted':'declined')&&calls.length===1&&calls[0].action===(answer?'horse_race_final_invite_accept':'horse_race_final_invite_decline')&&bindingCalls.length===1&&bindingCalls[0].caller===0);context.expire_horse_final_before_rollover();context.expire_news_notice(h);context.resolve_news_choice(h,!answer);check(calls.length===1&&bindingCalls.length===1);}
for(const mode of ['deadline','before_rollover','stale_day','stale_year','changed_pending']){horse();context.replace_host_information_notices();const h=context.multiplayer.notices[0];if(mode==='deadline')reachBothDeadlines(h);if(mode==='stale_day')calendarDay=2;if(mode==='stale_year')calendarYear=1992;if(mode==='changed_pending')context.global.horse_race_final_pending_year=1992;if(mode==='before_rollover')context.expire_horse_final_before_rollover();else context.resolve_news_choice(h,true);const valid=mode==='deadline'||mode==='before_rollover';check(h.state===(valid?'expired':'unavailable'));check(calls.length===(valid?1:0)&&bindingCalls.length===(valid?1:0));if(valid)check(calls[0].action==='horse_race_final_invite_decline');calendarYear=1992;calendarDay=1;context.expire_horse_final_before_rollover();context.expire_news_notice(h);context.resolve_news_choice(h,true);check(calls.length===(valid?1:0));}
for(const patch of [{text:'other'},{typenow:1},{typenow:4},{deistvie:'s_negpr'},{vidmova:'Pusto'},{answer_bind:undefined},{answer_bind:{}},{answer_bind:{caller:0,extra:1}},{answer_bind:{caller:-1}},{answer_bind:{caller:3}},{answer_bind:{caller:0.5}},{answer_bind:{caller:Infinity}},{answer_bind:{caller:NaN}},{answer_bind:{caller:true}},{answer_bind:{caller:'0'}},{array_arguments_for_deistvie:[1]},{deistvie3:1},{buttons:1},{scripts_array:[]},{array_buttons:[]}]){horse();Object.assign(popups[0],patch);check(context.classify_host_notice(popups[0])===undefined);context.replace_host_information_notices();check(destroyed.length===0&&calls.length===0&&bindingCalls.length===0);}
for(const [key,val] of [['stonks_mp_before_day_rollover_available',0],['stonks_mp_before_day_rollover_available',undefined],['horse_race_final_pending_year',1990],['human_name',[]],['human_surname',[]],['human_name',{}]]){horse();context.global[key]=val;check(context.classify_host_notice(popups[0])===undefined);}
horse();delete context.global.stonks_mp_before_day_rollover_available;check(context.classify_host_notice(popups[0])===undefined);
for(const caller of [0,1,2]){horse();popups[0].answer_bind.caller=caller;check(context.classify_host_notice(popups[0]).horse_final);}
const annual=()=>{reset();expectedDestroyType=10;Object.assign(popups[0],{title:'localized-218',text:annualText(),typenow:10,deistvie:'Pusto',vidmova:'Pusto',deistvie3:'Pusto',human:0,nocross:1,estate:-1,array_buttons:[['localized-np_btn_read','newspaper_reader_open_latest'],['localized-np_btn_later','Pusto']]});};
for(const name of ['Tokyo Stonks','Custom Financial Daily','東京ストンクス'])for(const colour of [0,16748032,16777215]){annual();annualColour=(colour+123)%16777216;popups[0].text=annualText(name,colour);check(context.classify_host_notice(popups[0])?.annual_review);}
annualColour=16748032;
for(const text of [annualText(''),annualText('   '),annualText('x'.repeat(129)),annualText('bad\nname'),annualText('name',16777216),annualText('name',-1),annualText('name','x'),annualText().replace('[/colour]',''),annualText().replace('[d#16748032]','[highlight]'),annualText().replace('[/colour]','[/colour][/colour]'),annualText().replace('year-in-review','first'),annualText()+' extra',annualText().replace('Want to read it?','Want to buy it?')]){annual();popups[0].text=text;check(context.classify_host_notice(popups[0])===undefined);context.replace_host_information_notices();check(destroyed.length===0&&calls.length===0);}
for(const answer of [true,false]){annual();context.multiplayer.events_open=true;context.multiplayer.events_selected=popups[0];context.replace_host_information_notices();const a=context.multiplayer.notices[0];check(a.annual_review&&a.choice&&!a.same_day&&!a.horse_final&&a.duration===604800&&a.action==='newspaper_reader_open_latest'&&a.decline==='Pusto');const labels=context.news_choice_labels(a);check(labels.yes==='localized-np_btn_read'&&labels.no==='localized-np_btn_later');context.resolve_news_choice(a,answer);check(calls.length===1&&calls[0].action===(answer?'newspaper_reader_open_latest':'Pusto')&&calls[0].args.length===0&&bindingCalls.length===0);check(context.multiplayer.events_open===!answer);if(answer)check(context.multiplayer.events_selected===undefined);context.resolve_news_choice(a,!answer);context.expire_news_notice(a);check(calls.length===1);}
annual();context.replace_host_information_notices();const ar=context.multiplayer.notices[0];reachBothDeadlines(ar);context.resolve_news_choice(ar,true);context.expire_news_notice(ar);check(ar.state==='expired'&&calls.length===1&&calls[0].action==='Pusto');
for(const patch of [{typenow:4},{typenow:2},{title:'other'},{text:'localized-np_amy_first'},{text:'custom newspaper name'},{deistvie:'newspaper_reader_open_latest'},{vidmova:0},{deistvie3:0},{buttons:1},{scripts_array:[]},{human:1},{nocross:0},{estate:0},{answer_bind:{}},{array_arguments_for_deistvie:[1]},{array_buttons:0},{array_buttons:[]},{array_buttons:[['localized-np_btn_read','newspaper_reader_open_latest']]},{array_buttons:[['localized-np_btn_later','Pusto'],['localized-np_btn_read','newspaper_reader_open_latest']]},{array_buttons:[['localized-np_btn_read','other'],['localized-np_btn_later','Pusto']]},{array_buttons:[['localized-np_btn_read','newspaper_reader_open_latest'],['localized-np_btn_later','other']]},{array_buttons:[['Read','newspaper_reader_open_latest'],['Later','Pusto']]},{array_buttons:[['localized-np_btn_read','newspaper_reader_open_latest',0],['localized-np_btn_later','Pusto']]}]){annual();Object.assign(popups[0],patch);check(context.classify_host_notice(popups[0])===undefined);context.replace_host_information_notices();check(destroyed.length===0&&calls.length===0);}
for(const key of ['typenow','title','text','deistvie','vidmova','deistvie3','buttons','scripts_array','human','nocross','estate','answer_bind','array_buttons']){annual();delete popups[0][key];check(context.classify_host_notice(popups[0])===undefined);}
check(context.news_choice_labels({phone:false}).yes==='Yes'&&context.news_choice_labels({phone:false}).no==='No');check(context.news_choice_labels({phone:true}).yes==='Answer'&&context.news_choice_labels({phone:true}).no==='Hang up');
// Literal0 is a native empty No action too; it must not invent a callback.
for(const [title,text,action] of [['localized-218','localized-1926','s_ezda'],['localized-1927','localized-1928','sd_art'],['localized-114','localized-1058','golf']])for(const answer of [true,false]){
 reset();Object.assign(popups[0],{title,text,deistvie:action,vidmova:0});context.replace_host_information_notices();check(destroyed.length===1&&calls.length===0);const n=context.multiplayer.notices[0];context.resolve_news_choice(n,answer);context.resolve_news_choice(n,!answer);check(calls.length===(answer?1:0));if(answer)check(calls[0].action===action);
}
reset();Object.assign(popups[0],{title:'localized-114',text:'localized-1058',deistvie:'golf',vidmova:0});context.replace_host_information_notices();const zeroNo=context.multiplayer.notices[0];reachBothDeadlines(zeroNo);context.resolve_news_choice(zeroNo,true);context.expire_news_notice(zeroNo);check(zeroNo.state==='expired'&&calls.length===0);
// Native golf is a deferred personal invitation, never an automatic callback.
const golf=type=>{reset();expectedDestroyType=type;Object.assign(popups[0],{title:'localized-114',text:'localized-1058',deistvie:'golf',typenow:type});};
for(const type of [1,2]){
 for(const answer of [true,false]){golf(type);const c=context.classify_host_notice(popups[0]);check(c.choice&&c.personal_invitation&&!c.same_day&&c.arguments.length===0);context.replace_host_information_notices();check(destroyed.length===1&&calls.length===0);const n=context.multiplayer.notices[0];check(n.category==='Invitations'&&n.invitation&&n.duration===604800);context.resolve_news_choice(n,answer);context.resolve_news_choice(n,!answer);context.expire_news_notice(n);check(calls.length===1&&calls[0].action===(answer?'golf':'Pusto')&&calls[0].args.length===0);}
 golf(type);context.replace_host_information_notices();const n=context.multiplayer.notices[0];reachBothDeadlines(n);context.resolve_news_choice(n,true);context.expire_news_notice(n);check(n.state==='expired'&&calls.length===1&&calls[0].action==='Pusto');
}
for(const patch of [{title:'other'},{text:'other'},{deistvie:'other'},{typenow:0},{typenow:4},{typenow:10},{vidmova:'other'},{answer_bind:{}},{answer_bind:0},{array_arguments_for_deistvie:[1]},{array_arguments_for_deistvie:['stake']},{deistvie3:1},{buttons:1},{scripts_array:[]},{array_buttons:[]}]){golf(1);Object.assign(popups[0],patch);check(context.classify_host_notice(popups[0])===undefined);context.replace_host_information_notices();check(destroyed.length===0&&calls.length===0);}
for(const key of ['title','text','deistvie','typenow','vidmova','answer_bind','deistvie3','buttons','scripts_array','array_buttons']){golf(1);delete popups[0][key];check(context.classify_host_notice(popups[0])===undefined);}
// Vacation acceptance must reveal the original trip UI; decline/expiry never navigate.
const vacation=decline=>{reset();Object.assign(popups[0],{text:'localized-572',deistvie:'go_vacation',vidmova:decline});context.multiplayer.events_open=true;};
for(const decline of [0,'Pusto']){
 for(const answer of [true,false]){vacation(decline);const c=context.classify_host_notice(popups[0]);check(c.choice&&c.personal_invitation&&c.native_navigation&&!c.same_day);context.replace_host_information_notices();const n=context.multiplayer.notices[0];context.multiplayer.events_selected=n;check(n.category==='Invitations'&&n.duration===604800&&n.native_navigation&&destroyed.length===1&&calls.length===0);context.resolve_news_choice(n,answer);context.resolve_news_choice(n,!answer);context.expire_news_notice(n);check(calls.length===(answer||decline?1:0));if(calls.length)check(calls[0].action===(answer?'go_vacation':'Pusto'));check(context.multiplayer.events_open===!answer);if(answer)check(context.multiplayer.events_selected===undefined);}
 vacation(decline);context.replace_host_information_notices();const n=context.multiplayer.notices[0];reachBothDeadlines(n);context.resolve_news_choice(n,true);context.expire_news_notice(n);check(n.state==='expired'&&context.multiplayer.events_open&&calls.length===(decline?1:0));if(calls.length)check(calls[0].action==='Pusto');
}
for(const patch of [{title:'other'},{text:'other'},{deistvie:'other'},{typenow:0},{typenow:2},{typenow:4},{vidmova:'other'},{answer_bind:{}},{array_arguments_for_deistvie:[1]},{deistvie3:1},{buttons:1},{scripts_array:[]},{array_buttons:[]}]){vacation(0);Object.assign(popups[0],patch);check(context.classify_host_notice(popups[0])===undefined);context.replace_host_information_notices();check(destroyed.length===0&&calls.length===0);}
for(const key of ['title','text','deistvie','typenow','vidmova','answer_bind','deistvie3','buttons','scripts_array','array_buttons']){vacation(0);delete popups[0][key];check(context.classify_host_notice(popups[0])===undefined);}
// The first fishing invitation keeps both meaningful native responses and a today lease.
const fishing=()=>{reset();expectedDestroyType=2;Object.assign(popups[0],{text:'localized-3353',typenow:2,deistvie:'go_fishing_first',vidmova:'vidmova_fishing'});context.multiplayer.events_open=true;};
for(const answer of [true,false]){fishing();const c=context.classify_host_notice(popups[0]);check(c.choice&&c.personal_invitation&&c.native_navigation&&c.same_day);context.replace_host_information_notices();const n=context.multiplayer.notices[0];check(n.category==='Invitations'&&n.duration===604800&&n.same_day&&destroyed.length===1&&calls.length===0);context.resolve_news_choice(n,answer);context.resolve_news_choice(n,!answer);context.expire_news_notice(n);check(calls.length===1&&calls[0].action===(answer?'go_fishing_first':'vidmova_fishing'));check(context.multiplayer.events_open===!answer);}
for(const byDate of [true,false]){fishing();context.replace_host_information_notices();const n=context.multiplayer.notices[0];if(byDate)calendarDay=2;else reachBothDeadlines(n);context.resolve_news_choice(n,true);context.expire_news_notice(n);check(n.state==='expired'&&calls.length===1&&calls[0].action==='vidmova_fishing'&&context.multiplayer.events_open);}
for(const patch of [{title:'other'},{text:'other'},{deistvie:'fishhh'},{typenow:0},{typenow:1},{typenow:4},{vidmova:0},{vidmova:'Pusto'},{answer_bind:{}},{array_arguments_for_deistvie:[1]},{deistvie3:1},{buttons:1},{scripts_array:[]},{array_buttons:[]}]){fishing();Object.assign(popups[0],patch);check(context.classify_host_notice(popups[0])===undefined);context.replace_host_information_notices();check(destroyed.length===0&&calls.length===0);}
for(const key of ['title','text','deistvie','typenow','vidmova','answer_bind','deistvie3','buttons','scripts_array','array_buttons']){fishing();delete popups[0][key];check(context.classify_host_notice(popups[0])===undefined);}
// Vacation responses survive a day rollover, but cannot outlive the trip.
for (const ended of [false,true]) {
 fishing();context.global.otpuskdays=2;
 context.replace_host_information_notices();
 const n=context.multiplayer.notices[0];calendarDay++;
 context.global.otpuskdays=ended?-1:1;
 check(context.open_vacation_fishing()===!ended);
 if(!ended)check(context.multiplayer.events_selected===n&&context.multiplayer.events_category==='Invitations');
 context.resolve_news_choice(n,true);
 check(calls.length===1&&calls[0].action===(ended?'vidmova_fishing':'go_fishing_first'));
 check(!context.open_vacation_fishing());
}
// The rod handover is an OK acknowledgement. It never invents a No choice,
// starts fishing during conversion/expiry, or repeats the original callback.
const rod=()=>{reset();expectedDestroyType=0;Object.assign(popups[0],{text:'localized-3356',typenow:0,deistvie:'fishhh',vidmova:0,nocross:1,nobutton:0});context.multiplayer.events_open=true;};
rod();check(context.classify_host_notice(popups[0]).acknowledgement);context.replace_host_information_notices();
{const n=context.multiplayer.notices[0];check(!n.choice&&n.acknowledgement&&n.category==='Events'&&n.duration===604800&&calls.length===0&&destroyed.length===1);context.acknowledge_news_notice(n);context.acknowledge_news_notice(n);context.expire_news_notice(n);check(n.state==='acknowledged'&&calls.length===1&&calls[0].action==='fishhh'&&calls[0].args.length===0&&!context.multiplayer.events_open);}
rod();context.replace_host_information_notices();{const n=context.multiplayer.notices[0];reachBothDeadlines(n);context.acknowledge_news_notice(n);context.acknowledge_news_notice(n);check(n.state==='expired'&&calls.length===0&&context.multiplayer.events_open);}
rod();context.replace_host_information_notices();{const n=context.multiplayer.notices[0],execute=context.script_execute_ext;context.script_execute_ext=()=>{throw Error('local callback failure');};context.acknowledge_news_notice(n);context.script_execute_ext=execute;context.acknowledge_news_notice(n);check(n.state==='failed'&&calls.length===0);}
for(const patch of [{title:'other'},{text:'other'},{deistvie:'other'},{typenow:1},{typenow:2},{typenow:4},{vidmova:'Pusto'},{answer_bind:{}},{array_arguments_for_deistvie:[1]},{nocross:0},{nobutton:1},{deistvie3:1},{buttons:1},{scripts_array:[]},{array_buttons:[]}]){rod();Object.assign(popups[0],patch);check(context.classify_host_notice(popups[0])===undefined);context.replace_host_information_notices();check(destroyed.length===0&&calls.length===0);}
for(const key of ['title','text','deistvie','typenow','vidmova','answer_bind','nocross','nobutton','deistvie3','buttons','scripts_array','array_buttons']){rod();delete popups[0][key];check(context.classify_host_notice(popups[0])===undefined);}
// The return from fishing has a separate OK callback. Never pair the rod
// text with the shop action or launch a scene from an expired trip.
const gear=()=>{rod();Object.assign(popups[0],{text:'localized-3357',deistvie:'gohomefromfishin2g'});};
for(const patch of [{deistvie:'fishhh'},{text:'localized-3356'},{answer_bind:{}},{array_arguments_for_deistvie:[1]}]){
 gear();Object.assign(popups[0],patch);check(context.classify_host_notice(popups[0])===undefined);
}
let visible=true,key5=false;
Object.assign(context,{multiplayer_toolbar_visible:()=>visible,keyboard_check_pressed:k=>key5&&k===53,
 keyboard_clear:k=>{check(k===53);key5=false;},variable_global_set:(k,v)=>context.global[k]=v});
const updateTab=context.update_vacation_toolbar,command='stonks_mp_toolbar_command';
gear();Object.assign(context.global,{otpuskdays:1,vybrano:1,[command]:0});
context.replace_host_information_notices();
{
 const n=context.multiplayer.notices[0];
 key5=true;visible=false;updateTab();check(key5&&!context.multiplayer.events_selected);
 visible=true;updateTab();check(!key5&&context.multiplayer.events_selected===n&&calls.length===0);
 context.global.otpuskdays=-1;context.acknowledge_news_notice(n);check(n.state==='expired'&&calls.length===0);
}
for(const late of [false,true]){
 gear();Object.assign(context.global,{otpuskdays:late?-1:2,vybrano:1,[command]:0});
 context.replace_host_information_notices();
 const n=context.multiplayer.notices[0];check(n.acknowledgement&&!n.choice&&calls.length===0);
 context.acknowledge_news_notice(n);context.acknowledge_news_notice(n);
 check(calls.length===1&&calls[0].action==='gohomefromfishin2g'&&!context.multiplayer.events_open);
 updateTab();now+=1500000;context.global.vybrano=5;
 if(!late){updateTab();check(!context.global[command]);now+=6000000;context.global.otpuskdays=0;}
 context.fadeActive=true;updateTab();check(!context.global[command]);now+=4000000;
 context.fadeActive=false;visible=false;updateTab();check(!context.global[command]);
 visible=true;updateTab();check(context.global[command]===5);
 context.global[command]=0;updateTab();check(!context.global[command]);
}
// First-contact cooperation: preserve both native reputation actions without
// retaining a popup receiver, auto-accepting, or treating decline as a no-op.
const yakuza=()=>{reset();expectedDestroyType=2;Object.assign(popups[0],{title:'localized Yakuza',text:'localized cooperation offer',typenow:2,deistvie:'yakuza_first_yes',vidmova:'yakuza_first_no',nocross:1,nobutton:0});};
for(const answer of [true,false]){yakuza();const c=context.classify_host_notice(popups[0]);check(c.choice&&!c.same_day);context.replace_host_information_notices();const n=context.multiplayer.notices[0];check(n.category==='Events'&&n.duration===604800&&destroyed.length===1&&calls.length===0);context.resolve_news_choice(n,answer);context.resolve_news_choice(n,!answer);context.expire_news_notice(n);check(calls.length===1&&calls[0].action===(answer?'yakuza_first_yes':'yakuza_first_no')&&calls[0].args.length===0);}
yakuza();context.replace_host_information_notices();{const n=context.multiplayer.notices[0];reachBothDeadlines(n);context.resolve_news_choice(n,true);context.expire_news_notice(n);check(n.state==='expired'&&calls.length===1&&calls[0].action==='yakuza_first_no');}
for(const patch of [{deistvie:'other'},{typenow:0},{typenow:1},{typenow:4},{vidmova:0},{vidmova:'Pusto'},{answer_bind:{}},{array_arguments_for_deistvie:[1]},{nocross:0},{nobutton:1},{deistvie3:1},{buttons:1},{scripts_array:[]},{array_buttons:[]}]){yakuza();Object.assign(popups[0],patch);check(context.classify_host_notice(popups[0])===undefined);context.replace_host_information_notices();check(destroyed.length===0&&calls.length===0);}
for(const key of ['text','deistvie','typenow','vidmova','answer_bind','nocross','nobutton','deistvie3','buttons','scripts_array','array_buttons']){yakuza();delete popups[0][key];check(context.classify_host_notice(popups[0])===undefined);}
for(const [yes,no,field] of [['yakuza_prodlevaem','yakuza_stop','money_need_yakuza'],['yakuza_deal','yakuza_not_deal','prc_yakuza2']]){
 const payment=()=>{yakuza();Object.assign(popups[0],{deistvie:yes,vidmova:no});context.global[field]=100;context.global.money=100;};
 for(const answer of [true,false]){payment();context.replace_host_information_notices();const n=context.multiplayer.notices[0];check(n.choice&&n.yakuza_payment.field===field&&n.yakuza_payment.amount===100&&calls.length===0);context.resolve_news_choice(n,answer);context.resolve_news_choice(n,!answer);check(calls.length===1&&calls[0].action===(answer?yes:no));}
 payment();context.replace_host_information_notices();{const n=context.multiplayer.notices[0];reachBothDeadlines(n);context.expire_news_notice(n);context.expire_news_notice(n);check(calls.length===1&&calls[0].action===no);}
 for(const change of [()=>context.global[field]=101,()=>context.global.money=99,()=>context.global.money=NaN,()=>delete context.global[field]]){payment();context.replace_host_information_notices();const n=context.multiplayer.notices[0];change();context.resolve_news_choice(n,true);context.resolve_news_choice(n,false);check(n.state==='unavailable'&&calls.length===1&&calls[0].action===no);}
 for(const amount of [0,-1,NaN,Infinity,1000000000000001,'100',undefined]){payment();context.global[field]=amount;check(context.classify_host_notice(popups[0])===undefined);}
 payment();popups[0].vidmova='other';check(context.classify_host_notice(popups[0])===undefined);
}

// Actual IPO invitation helper bodies, using detached DATA and a local lifetime
// witness only. These fixtures do not run native IPO amount entry or buy shares.
const ordinaryTxt=context.txt,ordinaryNumber=context.instance_number,ordinaryFind=context.instance_find;
let ipoController,ipoColour=1234;
context.chr=String.fromCodePoint;
context.txt=(n,...args)=>n===76?'News':n===217?'The [d#'+ipoColour+']'+context.global.company_name[context.global.newcompany]+'[/colour] is coming.':n===2075?'Minimum '+context.global.ipo_minimum:n===41?'Attend the IPO?':ordinaryTxt(n,...args);
context.instance_number=asset=>asset==='o_control'?(ipoController?.alive?1:0):ordinaryNumber(asset);
context.instance_find=(asset,i)=>asset==='o_control'?ipoController:ordinaryFind(asset,i);
function ipo(){reset();expectedDestroyType=2;ipoController={alive:true};context.multiplayer.native_session_id='1234567890abcdef1234567890abcdef';context.global={stonks_mp_native_available:1,newcompany:1,numberofcompany:3,ipo_minimum:1000000,company_name:['First','IPO company','Third'],stonks_mp_native_company_generations:[1,7,3],stonks_mp_guest_world_applied:1,stonks_mp_client_character_present:1};Object.assign(popups[0],{title:'News',text:context.txt(217)+'\n'+context.txt(2075)+'\n'+context.txt(41),deistvie:'ipo_yes',vidmova:'ipo_no',typenow:2,nocross:1,nobutton:0});}
for(const binding of [0,undefined])for(const answer of [true,false]){ipo();popups[0].answer_bind=binding;context.replace_host_information_notices();const n=context.multiplayer.notices[0];check(destroyed.length===1&&calls.length===0&&n.native_ipo&&n.ipo_quote.slot===1&&n.ipo_quote.generation===7&&n.state==='pending'&&n.duration===604800&&n.answer_bind===undefined);context.resolve_news_choice(n,answer);check(calls.length===1&&calls[0].action===(answer?'ipo_yes':'ipo_no')&&calls[0].args.length===0&&bindingCalls.length===0);context.resolve_news_choice(n,!answer);context.expire_news_notice(n);check(calls.length===1);}
ipo();context.replace_host_information_notices();{const n=context.multiplayer.notices[0];reachBothDeadlines(n);context.expire_news_notice(n);context.expire_news_notice(n);check(n.state==='expired'&&calls.length===1&&calls[0].action==='ipo_no');}
for(const change of [()=>context.global.newcompany=0,()=>context.global.ipo_minimum++,()=>context.global.company_name[1]='Replacement',()=>context.global.stonks_mp_native_company_generations[1]++,()=>context.global.stonks_mp_guest_world_applied=0,()=>context.global.stonks_mp_client_character_present=0,()=>ipoController={alive:true},()=>context.multiplayer.native_session_id='abcdef1234567890abcdef1234567890'])for(const action of ['yes','no','expire']){ipo();context.replace_host_information_notices();const n=context.multiplayer.notices[0];change();if(action==='expire')context.expire_news_notice(n);else context.resolve_news_choice(n,action==='yes');check(n.state==='unavailable'&&calls.length===0);context.resolve_news_choice(n,true);check(calls.length===0);}
for(const patch of [{title:'Other title'},{deistvie:'other_yes'},{vidmova:'other_no'},{typenow:1},{answer_bind:{}},{nocross:0},{nobutton:1},{buttons:1},{scripts_array:[]},{array_buttons:[]},{array_arguments_for_deistvie:[1]}]){ipo();Object.assign(popups[0],patch);check(context.classify_ipo_notice(popups[0])===undefined);}
for(const patch of [{newcompany:-1},{newcompany:30},{newcompany:1.5},{newcompany:'1'},{newcompany:true},{ipo_minimum:0},{ipo_minimum:NaN},{ipo_minimum:Infinity},{ipo_minimum:'1000000'},{ipo_minimum:1000000000000001},{stonks_mp_native_company_generations:[1,0,3]},{stonks_mp_native_company_generations:[1,NaN,3]},{company_name:['First','','Third']},{stonks_mp_guest_world_applied:0}]){ipo();Object.assign(context.global,patch);context.replace_host_information_notices();check(destroyed.length===1&&context.multiplayer.notices[0].state==='unavailable'&&calls.length===0);}
ipo();popups[0].text=popups[0].text.replace('IPO company','Old issuer');context.replace_host_information_notices();check(destroyed.length===1&&context.multiplayer.notices[0].state==='unavailable'&&calls.length===0);
ipo();ipoColour=5678;context.replace_host_information_notices();check(context.multiplayer.notices[0].state==='pending');
context.txt=ordinaryTxt;context.instance_number=ordinaryNumber;context.instance_find=ordinaryFind;

// Observed sdelka1 introduction only. Its original five arguments open the
// separate native contract dialogue; this adapter never buys shares.
let introductionController;
const introduction=()=>{
 reset();introductionController={alive:true,id:91};
 context.multiplayer.native_session_id='a'.repeat(32);
 context.global={numberofcompany:3,company_name:['NEC','Bank','Other'],company_liq:[0,0,0],stonks_mp_native_company_generations:[2,1,1],stonks_mp_client_character_present:1,stonks_mp_guest_world_applied:1};
 Object.assign(popups[0],{title:'Fujita Miki',text:'Shall we sort out the details?',deistvie:'sdelka1',typenow:1,vidmova:0,nocross:1,nobutton:0,array_arguments_for_deistvie:[0,2383,60180000,'NEC',4]});
};
context.instance_number=asset=>asset==='o_control'?1:ordinaryNumber(asset);
context.instance_find=(asset,i)=>asset==='o_control'?introductionController:ordinaryFind(asset,i);
for(const answer of [true,false]){introduction();context.replace_host_information_notices();const offer=context.multiplayer.notices[0];check(destroyed.length===1&&calls.length===0&&offer.native_share_introduction&&offer.category==='Phone Calls'&&offer.duration===604800);const expected=[...offer.arguments];popups[0].array_arguments_for_deistvie[1]=1;context.resolve_news_choice(offer,answer);context.resolve_news_choice(offer,!answer);context.expire_news_notice(offer);check(offer.state===(answer?'accepted':'declined')&&calls.length===(answer?1:0));if(answer)check(calls[0].action==='sdelka1'&&JSON.stringify(calls[0].args)===JSON.stringify(expected)&&!context.multiplayer.events_open);}
introduction();context.replace_host_information_notices();{const offer=context.multiplayer.notices[0];reachBothDeadlines(offer);context.resolve_news_choice(offer,true);context.expire_news_notice(offer);check(offer.state==='expired'&&calls.length===0);}
for(const change of [()=>context.global.stonks_mp_native_company_generations[0]++,()=>context.global.company_name[0]='Replacement',()=>context.global.company_liq[0]=1,()=>context.global.stonks_mp_guest_world_applied=0,()=>context.multiplayer.native_session_id='b'.repeat(32),()=>introductionController={alive:true,id:92}]){introduction();context.replace_host_information_notices();const offer=context.multiplayer.notices[0];change();context.resolve_news_choice(offer,true);check(offer.state==='unavailable'&&calls.length===0);}
for(const patch of [{deistvie:()=>{}},{deistvie:'sdelka2'},{typenow:0},{typenow:2},{typenow:4},{vidmova:'Pusto'},{answer_bind:{}},{nocross:0},{nobutton:1},{deistvie3:1},{buttons:1},{scripts_array:[]},{array_buttons:[]}]){introduction();Object.assign(popups[0],patch);check(context.classify_share_introduction_notice(popups[0])===undefined);}
// The second dialogue buys a fixed number at a fixed total. Never run
// sdelka2 locally while waiting, including a second click or delayed reply.
const contract=(live=true)=>{
 introduction();
 Object.assign(context.global,{money:90000000,stonks_mp_guest_world_applied:Number(live),stonks_mp_share_incarnation:1,stonks_mp_guest_stock_ui_busy:0});
 Object.assign(context,{is_callable:v=>typeof v==='function',company_free_float:()=>3000,money_round:Math.round,variable_global_set:(k,v)=>context.global[k]=v});
 Object.assign(popups[0],{deistvie:'sdelka2',nocross:0});
 context.replace_host_information_notices();
 const item=context.multiplayer.notices[0];
 check(item&&item.share&&item.state==='pending');
 return item;
};
{
 const item=contract();
 context.resolve_news_choice(item,true);context.resolve_news_choice(item,false);
 check(item.state==='processing'&&calls.length===0&&JSON.stringify(context.global.stonks_mp_share_request)===JSON.stringify([item.id,0,2,2383,60180000,1]));
 Object.assign(context.global,{stonks_mp_share_result:item.id+1,stonks_mp_share_filled:1});
 context.news_share_result('Foreign receipt');check(item.state==='processing');
 Object.assign(context.global,{stonks_mp_share_result:item.id,stonks_mp_share_filled:0});
 context.news_share_result('Sold out');check(item.state==='pending'&&item.result_note==='Sold out');
 context.resolve_news_choice(item,true);context.global.stonks_mp_share_filled=1;
 context.news_share_result('Filled');context.resolve_news_choice(item,true);
 check(item.state==='accepted'&&calls.length===0&&context.multiplayer.processing_share===undefined);
}
for(const mutate of [()=>context.global.stonks_mp_native_company_generations[0]++,()=>context.global.stonks_mp_share_incarnation++,()=>context.global.money=0]){
 const item=contract();mutate();context.resolve_news_choice(item,true);
 check(item.state==='unavailable'&&!context.global.stonks_mp_share_request&&calls.length===0);
}
{
 const item=contract(false);context.resolve_news_choice(item,true);
 check(item.state==='pending'&&!context.global.stonks_mp_share_request&&calls.length===0);
 context.global.stonks_mp_guest_world_applied=1;context.resolve_news_choice(item,true);
 check(item.state==='processing'&&context.global.stonks_mp_share_request[0]===item.id);
}
{
 const item=contract();context.resolve_news_choice(item,true);reachBothDeadlines(item);
 Object.assign(context.global,{stonks_mp_share_result:item.id,stonks_mp_share_filled:0});
 context.news_share_result('Rejected');check(item.state==='expired'&&calls.length===0);
}
for(const arguments_ of [[],[0,1,2,'NEC'],[0,1,2,'NEC',4,5],[-1,1,2,'NEC',4],[0,true,2,'NEC',4],[0,1,Infinity,'NEC',4],[0,1,NaN,'NEC',4],[0,1,-1,'NEC',4],[0,1,2,{},4],[0,1,2,'Other',4],[0,1,2,'NEC',()=>{}],[0,1,2,'NEC',-1]]){introduction();popups[0].array_arguments_for_deistvie=arguments_;check(context.classify_share_introduction_notice(popups[0])===undefined&&calls.length===0);}
context.instance_number=ordinaryNumber;context.instance_find=ordinaryFind;

const rollover=source.match(/mp_before_day_rollover: fun \(\) \{([\s\S]*?)\n  },/);
assert(rollover&&rollover[1].includes('expire_horse_final_before_rollover()'),'Old-date native rollover callback wired');
assert(source.includes('or news_day_expired(multiplayer.notices[notice_index])'),'Input-capture expiry loop handles day change without a click');
assert(!source.slice(source.indexOf('replace_host_information_notices = fun ('),source.indexOf('run_news_action = fun (')).includes('variable_instance_set(popup, "typenow"'));
console.log(JSON.stringify({status:'PASS',checks,scope:'exact Osaka/art/criticism/Hikari/horsefinal/annualreview/golf/vacation/first-fishing/Yakuza/IPO and fixed-price News share contracts; caller binding, unchanged native cleanup,seven-day/old-date expiry, stale-year no-effects; no native runtime claim'}));


