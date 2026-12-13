// Actual Catspeak UI helpers. No game, network, native load or starting grants.
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const s=fs.readFileSync(require('node:path').resolve(__dirname,'../../../mods/stonks_multiplayer.meow'),'utf8').replace(/\r\n/g,'\n');
function translate(t){let out='',quote='',escape=false,comment=false;for(let i=0;i<t.length;i++){const ch=t[i];if(comment){if(ch==='\n'){comment=false;out+=ch;}continue;}if(quote){out+=ch;if(escape)escape=false;else if(ch==='\\')escape=true;else if(ch===quote)quote='';continue;}if(ch==='-'&&t[i+1]==='-'){comment=true;i++;continue;}if(ch==='"'||ch==="'"){quote=ch;out+=ch;continue;}if(/[a-zA-Z_]/.test(ch)){let e=i+1;while(e<t.length&&/[a-zA-Z_0-9]/.test(t[e]))e++;out+=({fun:'function',and:'&&',or:'||'})[t.slice(i,e)]??t.slice(i,e);i=e-1;}else out+=ch;}return out;}
let globals,writes,labels,notes,buttons,checks=0;
const c=vm.createContext({multiplayer:{},variable_global_exists:k=>globals.has(k),variable_global_get:k=>globals.get(k),
 variable_global_set:(k,v)=>{globals.set(k,v);writes.push([k,v]);},is_real:v=>typeof v==='number'&&Number.isFinite(v),
 mp_guest_native_local:()=>true,mp_guest_native_owned:()=>true,mp_guest_busy:()=>false,mp_guest_financial:()=>false,
 mp_title_panel:()=>{},mp_title_label:(_x,_y,t)=>labels.push(t),mp_title_note:(_x,_y,_w,_h,t)=>notes.push(t),
 mp_title_button:(_x,_y,_w,t,enabled)=>buttons.push({t,enabled})});
for(const name of ['mp_guest_native_rejoin_selected','mp_guest_can_retire','mp_guest_native_character_copy','mp_guest_native_begin','mp_guest_draw','mp_guest_input']){const start=s.indexOf(name+' = fun (');assert(start>=0);const end=/\n}\n/g;end.lastIndex=start;const match=end.exec(s);assert(match);vm.runInContext(translate(s.slice(start,match.index+match[0].length)),c);}
function reset(value){globals=new Map([['stonks_mp_client_character_available',1]]);if(value!==undefined)globals.set('stonks_mp_native_rejoin_selected',value);writes=[];labels=[];notes=[];buttons=[];c.multiplayer={guest_native_requested:false};}
function check(v){checks++;assert(v,'check '+checks);}
for(const value of [undefined,0,2,-1,true,'1',NaN,Infinity,1.5]){reset(value);check(!c.mp_guest_native_rejoin_selected());c.mp_guest_draw('character');check(labels.includes('Your multiplayer character')&&buttons.some(b=>b.t==='Create character')&&notes[0].includes('perks'));}
check(!buttons.some(b=>b.t==='Refresh account'||b.t==='Exchange'));
reset(1);check(c.mp_guest_native_rejoin_selected());c.mp_guest_draw('character');check(labels.includes('Your saved multiplayer character')&&buttons.some(b=>b.t==='Restore character'));check(notes[0].includes('keep your progress')&&!buttons.some(b=>b.t==='Start over'));
check(c.mp_guest_native_begin());check(writes.length===1&&writes[0][0]==='stonks_mp_client_character_request'&&writes[0][1]===1&&c.multiplayer.session_note.includes('Restoring'));check(!c.mp_guest_native_begin()&&writes.length===1);
reset(0);check(c.mp_guest_native_begin()&&c.multiplayer.session_note==='Opening native character creation...');check(writes.length===1&&writes[0][1]===1);
reset(1);c.multiplayer.guest_native_requested=true;c.mp_guest_draw('character');check(buttons.some(b=>b.t==='Restore character'&&!b.enabled));check(writes.length===0);
const press=x=>c.mp_guest_input('character',x,230),phase='stonks_mp_client_character_phase';
for(const state of ['idle','waiting_profile','retiring','opening_native','local_character']){
 reset(1);globals.set(phase,state);press(275);check(!c.multiplayer.retire_confirm&&!writes.length);
}
reset(0);globals.set(phase,'failed');press(275);check(!c.multiplayer.retire_confirm&&!writes.length);
reset(1);globals.set(phase,'failed');c.mp_guest_draw('character');check(buttons.some(b=>b.t==='Start over'&&b.enabled));
press(275);c.mp_guest_draw('character');check(notes.at(-1).includes('permanent')&&buttons.some(b=>b.t==='Cancel')&&!writes.length);
press(275);check(!c.multiplayer.retire_confirm&&!writes.length);
press(275);globals.set(phase,'waiting_profile');press(75);check(!writes.length);
reset(1);globals.set(phase,'failed');press(275);press(75);press(75);press(275);
check(writes.length===1&&writes[0][0]==='stonks_mp_client_character_request'&&writes[0][1]===2&&c.multiplayer.guest_native_requested);
console.log(`${checks} saved-character UI wording/request checks PASS; no native restore/authority proof`);
