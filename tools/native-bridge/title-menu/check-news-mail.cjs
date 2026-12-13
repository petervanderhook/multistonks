// Bounded behavior checks of the actual pure Catspeak helper bodies, translated
// token-for-token to JavaScript. This is not a Catspeak parser/runtime test.
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const root = path.resolve(__dirname, '../../..');
const bytes = fs.readFileSync(process.env.STONKS_MEOW_SOURCE || path.join(root, 'mods/stonks_multiplayer.meow'));
const source = bytes.toString('utf8');
function tokens(text, translate = false) {
  let output = '', quote = '', comment = false, escaped = false;
  const stack = [];
  for (let i = 0; i < text.length; ++i) {
    const c = text[i], n = text[i + 1];
    if (comment) { if (c === '\n') { comment = false; output += '\n'; } continue; }
    if (quote) {
      output += c;
      if (escaped) escaped = false;
      else if (c === '\\') escaped = true;
      else if (c === quote) quote = '';
      continue;
    }
    if (c === '-' && n === '-') { comment = true; ++i; continue; }
    if (c === '"' || c === "'") { quote = c; output += c; continue; }
    if ('({['.includes(c)) stack.push(c);
    if (')}]'.includes(c)) assert.equal(stack.pop(), {')':'(',']':'[','}':'{'}[c]);
    if (translate && /[A-Za-z_]/.test(c)) {
      let end = i + 1;
      while (end < text.length && /[A-Za-z_0-9]/.test(text[end])) ++end;
      const word = text.slice(i, end);
      output += ({and:'&&', or:'||', fun:'function'})[word] ?? word;
      i = end - 1;
    } else output += c;
  }
  assert.equal(quote, ''); assert.equal(stack.length, 0);
  return output;
}
tokens(source);
const keywords = new Set(['true','false','undefined','infinity','NaN','and','or','xor',
  'do','catch','if','else','while','for','loop','with','match','let','fun','params',
  'break','continue','return','throw','new','impl','self','other']);
assert.doesNotMatch(tokens(source),/\btry\s*\{/, 'Catspeak requires do before a catch block');
for (const match of tokens(source).matchAll(/\blet\s+([A-Za-z_][A-Za-z_0-9]*)/g))
  assert(!keywords.has(match[1]), 'Reserved Catspeak local: ' + match[1]);
const names = ['market_topic','market_title','market_render','market_local_story','market_mail','market_plain',
  'market_replaced_popup','market_news_reset','market_news_sync','news_timestamp','native_local_host_owner','news_calendar','news_month_days','news_cutoff','news_pending','news_grace_seconds','news_hours_left','news_sample_rate','news_now','news_day_expired','news_horse_final_valid',
  'news_insert_history','news_prune_history','news_categories','news_matches_category',
  'mail_scroll_line','mail_draw_scroll','short_title_note','mail_decisions','mail_decision_click','draw_mail_decisions','news_choice_labels',
  'mail_hover','mail_pick_up','mail_restore_pointer','mail_block_background','mail_open_inbox','mail_scroll','mail_scroll_track','draw_exchange_weekend','forum_icons','draw_forum_icon','draw_forum','forum_click','player_directory_reset','player_owned_count','forum_estate','forum_points','forum_art','forum_arcade','forum_winnings','filtered_news','mail_focus_arrival','mail_select_current','mail_answer','player_medal','draw_medal','forum_history','forum_reset','forum_plot','irc_year_color','acknowledge_news_notice','news_ticker_excerpt','news_plain_text','news_refresh_summary',
  'news_archive_data','news_restore_archive','news_toolbar_geometry','news_toolbar_hit',
  'vacation_active','pending_vacation_fishing','open_vacation_fishing','news_toolbar_layout','multiplayer_toolbar_data','news_ticker_geometry',
  'incoming_phone_layout','incoming_phone_hit','phone_caption',
  'irc_wrap','irc_transcript','mail_fit','mail_text_y','irc_color','draw_irc','irc_reset','irc_receive','irc_send','irc_click','irc_keyboard','mp_setup_index_valid','player_slot','players_refresh','player_phone_action','player_phone_notice','update_player_audio','player_controls','input_players','player_report','player_yen','journey_number','draw_players',
  'news_ticker_reset','news_ticker_enqueue','news_ticker_step','activity_camera_update','activity_busy','world_palette_step','draw_activity_status','draw_news_ticker','mail_x','mail_y','mail_text','mail_line','mail_rectangle','mail_view','draw_host_notice','reload_notice','draw_reload_notice',
  'native_question_owns_input','multiplayer_toolbar_visible','input_host_events','capture_host_speed_inputs'];
let date = {year:1991,month:5,day:31,hour:0}, now = 100, gameNow=2500000000;
let currentFont=9, cameraWidth=480, cameraHeight=300, nativeText={31:'Facilities',3362:'Fishing'};
const initial = () => ({medals:[],folder_start:0,notices:[], event_history:[], events_selected:undefined,
  news_sequence:0, news_dirty:true, news_active_count:0,
  news_ticker_queue:[],news_ticker_last_id:0,news_ticker_x:0,news_ticker_clock:0,
  news_ticker_left:8,news_ticker_right:184,news_ticker_started:false,news_ticker_overflow:false,
  news_pruned_day:-1, news_capacity_warning:false, events_category:'All'});
const context = vm.createContext({
  mouse_wheel_up:()=>false,mouse_wheel_down:()=>false,multiplayer:initial(), mods_get_date:()=>date, news_game_seconds:()=>gameNow,get_timer:()=>now,
  journey_sample:()=>{},journey_live:()=>undefined,
  global:{font:3},string:String,
  variable_global_exists:k=>Object.hasOwn(context.global,k),
  variable_global_get:k=>context.global[k],
  variable_instance_get:(v,k)=>v[k],
  draw_get_font:()=>currentFont, draw_set_font:v=>{currentFont=v;},
  string_width:s=>s.length*(currentFont===3?4:8),
  view_get_camera:()=>0,camera_get_view_width:()=>cameraWidth,camera_get_view_height:()=>cameraHeight,
  txt:k=>nativeText[k],txt_cached:k=>nativeText[k],is_callable:v=>typeof v==='function',
  floor:Math.floor, ceil:Math.ceil, min:Math.min, max:Math.max,
  clamp:(v,a,b)=>Math.max(a,Math.min(b,v)),
  is_real:v=>typeof v==='number' && Number.isFinite(v),
  is_string:v=>typeof v==='string', is_array:Array.isArray,
  is_struct:v=>v!==null && typeof v==='object' && !Array.isArray(v),
  is_undefined:v=>v===undefined,
  variable_struct_exists:(v,k)=>Object.hasOwn(v,k), variable_struct_get:(v,k)=>v[k],
  array_length:v=>v.length, array_create:n=>new Array(n),array_copy:(a,di,b,si,n)=>{for(let i=0;i<n;i++)a[di+i]=b[si+i];},
  string_pos:(needle,s)=>s.indexOf(needle)+1,
  array_insert:(a,i,v)=>a.splice(i,0,v),
  array_push:(a,v)=>a.push(v), array_delete:(a,i,n)=>a.splice(i,n),
  string_split:(s,d)=>s.split(d), string_replace_all:(s,a,b)=>s.split(a).join(b),
  string_length:s=>s.length, string_char_at:(s,i)=>s.charAt(i-1),
  string_copy:(s,i,n)=>s.slice(i-1,i-1+n),
  chr:String.fromCharCode
});
for (const name of names) {
  const start = source.indexOf(name + ' = fun (');
  assert(start >= 0, name);
  const end = source.indexOf('\n}\n', start) >= 0
    ? source.indexOf('\n}\n', start) + 2 : source.indexOf('\r\n}\r\n', start) + 3;
  assert(end > start, name + ' terminator');
  vm.runInContext(tokens(source.slice(start, end), true).replace(/\bdo\s*\{/g,'try {').replace(/catch error/g,'catch (error)'), context);
}
const ordinal = (y,m,d)=>y*372+(m-1)*31+d-1;
assert.equal(context.news_cutoff({year:1991,month:5,day:31}),ordinal(1991,2,28));
assert.equal(context.news_cutoff({year:1980,month:5,day:31}),ordinal(1980,2,29));
assert.equal(context.news_cutoff({year:2000,month:5,day:31}),ordinal(2000,2,29));
assert.equal(context.news_cutoff({year:1900,month:5,day:31}),ordinal(1900,2,28));
assert.equal(context.news_cutoff({year:1991,month:1,day:31}),ordinal(1990,10,31));
function item(id, y,m,d,state='expired', minute=0) {
  return {id,calendar:{year:y,month:m,day:d,minute,ordinal:ordinal(y,m,d)},
    title:'Subject '+id,text:'Full body with eleven words one two three four five six seven eight nine ten eleven.',
    stamp:`${y}-${String(m).padStart(2,'0')}-${String(d).padStart(2,'0')}`,
    category:'News',amy:false,invitation:false,phone:false,choice:false,state,
    result_note:'Outcome retained',duration:30000000,expires:now+30000000,
    action:()=>{throw Error('Must never serialize/run');},arguments:['private native reference']};
}
for (const notice of [item(4,1991,5,1),item(1,1991,2,27),item(3,1991,5,1),item(2,1991,2,28)])
  context.news_insert_history(notice);
context.news_prune_history();
assert.deepEqual(Array.from(context.multiplayer.event_history,n=>n.id),[2,3,4]);
context.news_insert_history(item(5,1991,5,31,'pending'));
context.news_refresh_summary();
assert.equal(context.multiplayer.news_active_count,1);
assert.equal(context.multiplayer.news_ticker_queue.length,1);
assert(context.multiplayer.news_ticker_queue[0].text.includes('Subject 5:'));
assert(!context.multiplayer.news_ticker_queue[0].text.includes('Subject 4:'));
assert.equal(context.news_ticker_excerpt('one  two\nthree four five six seven eight nine ten eleven'),
  'one two three four five six seven eight nine ten...');
assert.equal(context.news_plain_text('[c_red]Hello[/c] world'),'Hello world');
assert.deepEqual(Array.from(context.filtered_news(),n=>n.id),[5]);
context.multiplayer.events_category='Expired';
assert.deepEqual(Array.from(context.filtered_news(),n=>n.id),[4,3,2]);
const saved = JSON.parse(JSON.stringify(context.news_archive_data()));
assert.equal(saved.news_archive.length,4);
assert(!JSON.stringify(saved).includes('private native reference'));
assert(!Object.hasOwn(saved.news_archive[0],'action'));
context.news_restore_archive(saved);
assert.equal(context.multiplayer.notices.length,0);
assert.equal(context.multiplayer.event_history.length,4);
const restored = context.multiplayer.event_history.find(n=>n.id===5);
assert.equal(restored.state,'expired'); assert.equal(restored.action,0);
assert.equal(restored.arguments.length,0); assert.equal(restored.answer_bind,undefined);
assert(restored.result_note.includes('no longer available'));
assert.equal(restored.text,saved.news_archive.find(n=>n.id===5).text);
assert.equal(context.multiplayer.event_history.find(n=>n.id===4).result_note,'Outcome retained');
context.news_refresh_summary();
assert.equal(context.multiplayer.news_active_count,0); assert.equal(context.multiplayer.news_ticker_queue.length,0);
context.news_restore_archive({schema:1,news_archive:[{id:99,calendar:{year:'bad'}}]});
assert.equal(context.multiplayer.event_history.length,0);
context.news_restore_archive(undefined);
assert.equal(context.multiplayer.news_sequence,0);
for (let id=1; id<=240; ++id) context.news_insert_history(item(id,1991,5,31));
context.news_prune_history();
assert.equal(context.multiplayer.event_history.length,240,'Normal three-month history must exceed old 16/100 caps');
context.news_restore_archive(JSON.parse(JSON.stringify(context.news_archive_data())));
assert.equal(context.multiplayer.event_history.length,240,'Archive must round-trip more than 100 records');
assert(!source.includes('array_length(multiplayer.notices) >= 16'));
assert(!source.includes('origin_x + 404, origin_y + 230'));
assert(source.includes('stonks_mp_native_topbar_ready'));
assert(source.includes('let toolbar = news_toolbar_layout(control)'));
// A real arrival may change unread counts but must not rewrite or restart the
// presentation already moving through the viewport.
context.multiplayer=initial();now=100000;
const first=item(1,1991,5,31,'pending');
context.news_insert_history(first);
assert.equal(context.news_ticker_step(8,184,now),true);
assert.equal(context.multiplayer.news_ticker_x,184,'Empty queue enters from right');
now+=45000*20;
context.news_ticker_step(8,184,now);
assert.equal(context.multiplayer.news_ticker_x,164);
const currentText=context.multiplayer.news_ticker_queue[0].text;
const currentClock=context.multiplayer.news_ticker_clock;
context.news_insert_history(item(2,1991,5,31,'pending'));
context.multiplayer.news_dirty=true;context.news_refresh_summary();
assert.equal(context.multiplayer.news_ticker_x,164,'Append leaves current pixel position unchanged');
assert.equal(context.multiplayer.news_ticker_clock,currentClock);
assert.equal(context.multiplayer.news_ticker_queue[0].text,currentText);
assert.deepEqual(Array.from(context.multiplayer.news_ticker_queue,n=>n.id),[1,2]);
first.state='acknowledged';first.expires=0;
context.multiplayer.news_dirty=true;context.news_refresh_summary();
now+=45000;context.news_ticker_step(8,184,now);
assert.equal(context.multiplayer.news_ticker_x,163);
assert.equal(context.multiplayer.news_ticker_queue[0].id,1,'Acknowledgement/expiry never interrupt current item');
assert.equal(context.multiplayer.news_ticker_queue[0].text,currentText);
context.news_insert_history(item(3,1991,5,31,'pending'));
context.news_insert_history(item(2,1991,5,31,'pending'));
assert.deepEqual(Array.from(context.multiplayer.news_ticker_queue,n=>n.id),[1,2,3],'Chronological arrivals append exactly once');
const head=context.multiplayer.news_ticker_queue[0];
const distance=context.multiplayer.news_ticker_x+head.width-8+0.5;
const nextX=context.multiplayer.news_ticker_x+head.advance-distance;
now+=distance*45000;context.news_ticker_step(8,184,now);
assert.equal(context.multiplayer.news_ticker_queue[0].id,2);
assert(Math.abs(context.multiplayer.news_ticker_x-nextX)<1e-7,'Popping head preserves following item position');
now+=1e10;assert.equal(context.news_ticker_step(8,184,now),false);
assert.equal(context.multiplayer.news_ticker_queue.length,0);
context.news_insert_history(item(4,1991,5,31,'pending'));
assert.equal(context.news_ticker_step(8,184,now),true);
assert.equal(context.multiplayer.news_ticker_x,184,'Fresh queue restarts at right edge');
// A new entry must not inherit elapsed time from before it existed.
now+=1e10;context.news_insert_history(item(5,1991,5,31,'pending'));
assert.deepEqual(Array.from(context.multiplayer.news_ticker_queue,n=>n.id),[5]);
context.news_ticker_step(8,184,now);assert.equal(context.multiplayer.news_ticker_x,184);
context.news_restore_archive(saved);
assert.equal(context.multiplayer.news_ticker_queue.length,0,'Expired archive never replays');
assert.equal(context.multiplayer.news_ticker_last_id,5);
context.news_insert_history(item(6,1991,5,31,'pending'));
assert.deepEqual(Array.from(context.multiplayer.news_ticker_queue,n=>n.id),[6]);
context.multiplayer=initial();
for(let id=1;id<=4097;id++)context.news_ticker_enqueue(item(id,1991,5,31,'pending'));
assert.equal(context.multiplayer.news_ticker_queue.length,4096);
assert.equal(context.multiplayer.news_ticker_queue[0].id,1,'Capacity never discards current/head');
assert.equal(context.multiplayer.news_ticker_last_id,4097);
assert.equal(context.multiplayer.news_ticker_overflow,true);
context.news_ticker_reset(4097);
const longEntry=item(4098,1991,5,31,'pending');longEntry.title='x'.repeat(2000);
context.news_ticker_enqueue(longEntry);
assert.equal(context.multiplayer.news_ticker_queue[0].text.length,1024,'Presentation has bounded length');
assert.equal(currentFont,9);
const tickerStateCases=12;
// The row must stay compact across native camera sizes. The old fixed top270
// stretched at height300 and swallowed clicks in newly exposed panel space.
let toolbarCases=0;
for(const [width,height] of [[480,300],[512,288],[640,360],[480,270]])
  for(const count of [6,7]) for(const labelWidth of [24,48,200]){
    const textWidths=[28,42,56,36,92,34,48].slice(0,count);
    const layout=context.news_toolbar_geometry(width,height,labelWidth,textWidths);
    assert.equal(layout.bottom-layout.top,16);
    assert.equal(height-layout.bottom,2);
    assert.equal(layout.top-layout.background_top,4);
    assert.equal(context.news_toolbar_hit(layout,20,layout.top-1),-2,'Panel above the row keeps its input');
    assert.equal(context.news_toolbar_hit(layout,20,layout.bottom+1),-2);
    assert.equal(context.news_toolbar_hit(layout,6,layout.top),-1);
    assert.equal(context.news_toolbar_hit(layout,layout.right,layout.bottom),-1);
    for(let tab=0;tab<count;tab++){
      const button=layout.buttons[tab];
      const x=(button.left+button.right)/2;
      assert.equal(context.news_toolbar_hit(layout,x,layout.top+8),tab);
      assert.equal(context.news_toolbar_hit(layout,button.right,layout.top+8),tab);
      assert(button.left+3+textWidths[tab]*button.text_scale<=button.right-3-button.chart_space+1e-8,'Entire label fits with padding and chart space');
      if(tab)assert.equal(button.left,layout.buttons[tab-1].right,'No hitbox gaps');
      // A GUI twice the camera size must address the same camera-space button.
      assert.equal(context.news_toolbar_hit(layout,(x*2)*width/(width*2),((layout.top+8)*2)*height/(height*2)),tab);
    }
    assert.equal(context.news_toolbar_hit(layout,width-6,layout.bottom),count-1);
    assert.equal(context.news_toolbar_hit(layout,width-5,layout.bottom),-2);
    if(height===300){assert.equal(layout.top,282);assert.equal(context.news_toolbar_hit(layout,20,270),-2);}
    if(height===288)assert.equal(layout.top,270,'Retain existing baseline row');
    assert(layout.buttons[4].right-layout.buttons[4].left>layout.buttons[0].right-layout.buttons[0].left,'Facilities receives more room than Home');
    toolbarCases++;
  }
// Use actual label collection and font measurement, including native prefixes,
// translated Facilities/Fishing replacement and vacation's six-tab cap.
for(const [facilities,fishing] of [['Facilities','Fishing'],['Einrichtungen','Angeln'],['Very long localized facilities label','Localized fishing']]){
  nativeText={31:facilities,3362:fishing};
  const labels=['[1] Home','[2] Stocks','[3] Bank','[4] Jobs','[5] '+facilities,'[6] Estate','[7] More'];
  for(const vacation of [false,true]){
    context.global.otpuskdays=vacation?2:0;context.global.fishing_times=vacation?1:0;
    const control={txtmenu:labels,maxmenu:7};
    const before=JSON.stringify(labels);
    const layout=context.news_toolbar_layout(control);
    assert.equal(currentFont,9,'Measurement restores caller font');
    assert.equal(layout.count,vacation?6:7);
    assert.equal(layout.labels[4],'[5] '+(vacation?fishing:facilities));
    if(vacation){
      context.global.fishing_times=0;
      assert.equal(context.news_toolbar_layout(control).labels[4],'[5] Vacation');
      const offer={vacation_fishing:true,state:'pending',expires:now+1};
      context.multiplayer.notices.push(offer);
      assert.equal(context.news_toolbar_layout(control).labels[4],'[5] '+fishing+' !');
      context.global.fishing_times=1;
      offer.state='acknowledged';
      assert.equal(context.news_toolbar_layout(control).labels[4],'[5] '+fishing);
      context.multiplayer.notices.pop();
    }
    assert.equal(JSON.stringify(labels),before,'Native label array remains unchanged');
    for(let tab=0;tab<layout.count;tab++){
      const button=layout.buttons[tab],measured=layout.labels[tab].length*4;
      assert(button.left+3+measured*button.text_scale<=button.right-3-button.chart_space+1e-8);
      assert.equal(context.news_toolbar_hit(layout,(button.left+button.right)/2,layout.top+8),tab);
    }
    toolbarCases++;
  }
}
const drawStart=source.indexOf('draw_host_events = fun (');
const drawEnd=source.indexOf('input_host_events = fun (',drawStart);
assert(!source.slice(drawStart,drawEnd).includes('origin_y + 270'));
assert(source.includes('origin_y + toolbar.background_top'));
assert(source.includes('let toolbar_hover = news_toolbar_hit(toolbar,'));
assert(source.includes('let toolbar_hit = news_toolbar_hit(toolbar,'));
assert(source.includes('origin_y + bottom - 3, 1.1, selected_chart != dot'));
assert(source.includes('let bounds = toolbar.buttons[button]'));
assert(!source.includes('let left = news_right + button * button_width'));
let tickerCases=0;
for(const width of [480,512,640])for(const textHeight of [8,10,12,16]){
  const layout=context.news_ticker_geometry(width,textHeight);
  assert.equal(layout.left,6);
  assert.equal(layout.top,0,'Paper aligns with native topbar top edge');
  assert.equal(layout.bottom,12,'Paper stays within the compact native top bar');
  assert(layout.right<=width/2-54,'Paper stays before native cash shadow');
  assert(layout.text_left>layout.left&&layout.text_right<layout.right);
  assert(layout.text_y>layout.top&&layout.text_y+textHeight*layout.text_scale_y<layout.bottom,'Glyphs fit vertically inside white backing');
  assert(layout.top>=0,'No top-edge clipping');
  tickerCases++;
}
const tickerBody=source.slice(source.indexOf('draw_news_ticker = fun ('),source.indexOf('news_archive_data = fun ('));
const draws=[];
Object.assign(context,{
  host_world_active:()=>true,variable_global_get:k=>context.global[k],
  camera_get_view_x:()=>0,camera_get_view_y:()=>-15,
  draw_get_color:()=>2,draw_get_alpha:()=>1,draw_get_halign:()=>0,draw_get_valign:()=>0,
  draw_set_color:v=>draws.push(['color',v]),draw_set_alpha:()=>{},
  draw_set_halign:()=>{},draw_set_valign:()=>{},
  draw_rectangle:(...args)=>draws.push(['paper',...args]),
  draw_text_transformed:(...args)=>draws.push(['glyph',...args]),
  string_height:()=>10,news_color:(_name,fallback)=>fallback,make_color_rgb:()=>2,
  pal_swap_set:undefined,pal_swap_reset:undefined,fa_left:0,fa_top:0,c_white:0xffffff
});
context.multiplayer=initial();context.global.stonks_mp_native_topbar_ready=1;
context.draw_news_ticker();
assert.deepEqual(draws.filter(d=>d[0]==='paper'),[['paper',6,-15,186,-3,false]],'Empty queue retains compact white paper in the native camera');
assert(!draws.some(d=>d[0]==='glyph'),'Empty queue draws no message');
draws.length=0;context.global.stonks_mp_native_topbar_ready=0;
context.draw_news_ticker();
assert.equal(draws.length,0,'Hidden native topbar draws neither paper nor glyphs');
{
  const original=context.global;
  const oldDate=date;
  context.global={...original,money:1234567,dohod:2000,pachi_money:42};
  Object.assign(context,{abs:Math.abs,round:Math.round,c_black:0,string_format:(amount,w,places)=>amount.toFixed(places)});
  for(const width of [480,512,640]){
    cameraWidth=width;
    date={year:1980,month:1,day:width===480?9:10,hour:0};
    draws.length=0;
    context.draw_news_ticker(true);
    const labels=draws.filter(d=>d[0]==='glyph');
    assert.deepEqual(labels.map(d=>d[3]),['¥1,234,567','Income ¥2,000',width===480?'1980/01/09':'1980/01/10']);
    for(let i=0;i<2;i++)assert(labels[i][1]+context.string_width(labels[i][3])*labels[i][4]<labels[i+1][1]);
  }
  let y=0,h=270;
  const oldY=context.camera_get_view_y,oldH=context.camera_get_view_height;
  Object.assign(context,{camera_get_view_y:()=>y,camera_get_view_height:()=>h,
      camera_set_view_pos:(_,x,top)=>{y=top;},camera_set_view_size:(_,w,height)=>{h=height;}});
  context.activity_camera_update(true);
  context.activity_camera_update(true);
  assert.deepEqual([y,h,y+h],[-13,283,270]);
  context.activity_camera_update(false);
  assert.deepEqual([y,h],[0,270]);
  context.activity_camera_update(true);
  y=0;context.activity_camera_update(true);
  assert.deepEqual([y,h],[-13,283]);
  context.activity_camera_update(false);
  Object.assign(context,{camera_get_view_y:oldY,camera_get_view_height:oldH});
  Object.assign(context.global,{my_pal_sprite:77,theme:3,themechoose:1,palnumber:4});
  context.world_palette_step(false);context.world_palette_step(true);context.global.theme=0;
  context.world_palette_step(false);assert.equal(context.global.theme,3);
  context.world_palette_step(true);context.global.themechoose=2;context.global.theme=5;
  context.world_palette_step(false);assert.equal(context.global.theme,5);
  context.world_palette_step(true);date.month++;context.global.theme=1;
  context.world_palette_step(false);assert.equal(context.global.theme,1);
  draws.length=0;context.global=original;date=oldDate;cameraWidth=480;
}
context.global.stonks_mp_native_topbar_ready=1;
context.news_ticker_enqueue(item(1,1991,5,31,'pending'));
context.draw_news_ticker();now+=4500000;draws.length=0;context.draw_news_ticker();
assert(draws.some(d=>d[0]==='paper')&&draws.some(d=>d[0]==='glyph'),'Queued text scrolls over the persistent paper');
assert(!tickerBody.includes('global.yoffset')&&!tickerBody.includes('global.y_new_offset'));
assert(tickerBody.includes('draw_set_color(c_white)'));
assert(tickerBody.includes('x >= left and x + glyph_width <= right'));
assert(!tickerBody.includes('let period =')&&!tickerBody.includes('travel / period'),'No whole-stream modulo reset');
assert(source.includes('variable_global_set("stonks_mp_toolbar_command", 1 + toolbar_hit)'));
assert(!source.includes('variable_instance_set(control, "vybr", 1 + toolbar_hit)'));
assert(!source.includes('keyboard_key_press(')&&!source.includes('keyboard_key_release('));
assert(source.indexOf('variable_global_set("stonks_mp_toolbar_command", 0)')<source.indexOf('write_probe = fun ('),'Initialize mailbox on every mod load');
assert(source.includes('reload_development_mod = fun () {\n  variable_global_set("stonks_mp_toolbar_command", 0)')||source.includes('reload_development_mod = fun () {\r\n  variable_global_set("stonks_mp_toolbar_command", 0)'),'Retire queued click before reload closes the session');
assert(source.includes('close_session = fun (note) {\n  variable_global_set("stonks_mp_toolbar_command", 0)')||source.includes('close_session = fun (note) {\r\n  variable_global_set("stonks_mp_toolbar_command", 0)'));
assert(!source.includes('news_invite_hit('),'Direct joins have no invite target');
let mailSizes=0;
for (const [w,h] of [[512,288],[480,270],[480,300],[512,270],[640,360],[512,256]]){
  const row=context.news_toolbar_geometry(w,h,48,[24,32,54]);
  const desk=context.mail_view(w,row.background_top);
  assert(desk.x>=0 && desk.x+512*desk.scale<=w);
  assert(desk.y+15*desk.scale>=15-1e-9);
  assert(desk.y+265*desk.scale<=row.background_top-1+1e-9,'Mail clears toolbar background');
  if(w===512&&h===288)assert.equal(desk.scale,1);
  // Run the reading pane with a nonzero camera origin and a native-size font.
  const text=[], noop=()=>{};
  let body, wrap;
  const renderer={starting_format(){return this},wrap(...a){wrap=a;return this},align(){return this},
    get_page_count:()=>1,page(){return this},draw(...a){body=a}};
  const pane=vm.createContext({multiplayer:{events_open:true,events_selected:{title:'Letter',category:'News',
    state:'Read',stamp:'1980-01-02',result_note:'',page:0},mail_layout:{...desk,x:desk.x-16,y:desk.y-9}},
    multiplayer_toolbar_visible:()=>true,host_world_active:()=>true,is_undefined:x=>x===undefined,
    round:Math.round,floor:Math.floor,max:Math.max,min:Math.min,draw_set_color:noop,draw_get_color:noop,
    draw_set_alpha:noop,draw_get_alpha:noop,draw_get_halign:noop,draw_get_valign:noop,
    draw_set_halign:noop,draw_set_valign:noop,fa_left:0,fa_top:0,draw_get_font:noop,font_get_name:noop,
    news_color:noop,make_color_rgb:noop,news_pending:()=>false,mail_fit:s=>s,string_height:()=>12,
    string_width:s=>6*s.length,draw_text:(...a)=>text.push(a),draw_text_transformed:noop,scribble:()=>renderer});
  for(const fn of ['mail_x','mail_y','mail_text','draw_host_notice'])
    vm.runInContext(fn+'='+context[fn].toString(),pane);
  pane.multiplayer.forum_open=true;
  pane.draw_host_notice(0,0);
  assert(!text.length&&!body,'Mail details stay hidden over the Forum');
  pane.multiplayer.forum_open=false;
  pane.draw_host_notice(0,0);
  assert.deepEqual(text.slice(0,3).map(t=>t[2]),['From','Subject','Date']);
  for(let i=0;i<3;i++){
    assert.equal(text[i][0],body[0]);
    assert.equal(text[i][1],text[i+3][1]);
    assert.equal(text[i+3][0],text[3][0]);
  }
  assert(text[2][1]+12<=pane.mail_y(109)&&body[1]>pane.mail_y(109));
  assert(body[0]+wrap[0]<pane.mail_x(497)&&body[1]+wrap[1]<pane.mail_y(223));
  assert(pane.mail_y(262)+9<=row.background_top-3);
  mailSizes++;
}
// Terminal failures are drawn even when recovery suspends ordinary Step input.
{
  const key='stonks_mp_replay_status';
  const prev=context.multiplayer;
  context.multiplayer=initial();
  for(const state of ['Offline - restart and load','Sync failed - reload']){
    context.global[key]='Reconnecting...';assert.equal(context.reload_notice(),'');
    context.global[key]=state;assert.equal(context.reload_notice(),state);
    const noticeContext=vm.createContext({multiplayer:context.multiplayer,view_get_camera:()=>0,
      camera_get_view_width:()=>512,camera_get_view_height:()=>288,display_get_gui_width:()=>1280,
      display_get_gui_height:()=>720,device_mouse_x_to_gui:()=>640,device_mouse_y_to_gui:()=>460,
      mb_left:1,mouse_check_button_pressed:()=>true,mouse_clear:()=>{},floor:Math.floor});
    vm.runInContext('('+context.draw_reload_notice.toString()+')('+JSON.stringify(state)+')',noticeContext);
    assert.equal(context.reload_notice(),'','OK acknowledges this failure once');
  }
  delete context.global[key];context.multiplayer=prev;
}
// Still-native questions own both fresh and held clicks, even where News or
// its toolbar would normally consume them. No callback/default/Destroy path.
let nativeQuestions=[],pressed=false,held=false,mouseX=100,mouseY=100,cleared=0,coordsRead=0;
Object.assign(context,{
 asset_get_index:name=>name,instance_number:asset=>asset==='o_window_q'?nativeQuestions.length:0,
 variable_instance_exists:(v,k)=>Object.hasOwn(v,k),classify_native_notice:popup=>popup.handled?{}:undefined,
 device_mouse_x_to_gui:()=>{coordsRead++;return mouseX;},device_mouse_y_to_gui:()=>{coordsRead++;return mouseY;},
 mouse_check_button_pressed:()=>pressed,mouse_check_button:()=>held,mouse_clear:()=>{cleared++;},mb_left:1,
 keyboard_check_pressed:()=>{throw Error('Native popup must keep keyboard input');},vk_space:32,
 display_get_gui_width:()=>480,display_get_gui_height:()=>300,
 keep_host_clock_at_normal_speed:()=>{},
 instance_find:(asset,i)=>asset==='o_window_q'?nativeQuestions[i]:({txtmenu:['Home','Stocks','Bank','Jobs','Facilities','More'],maxmenu:6}),
 pending_phone_notice:()=>undefined
});
let popupInputCases=0;
for(const eventsOpen of [false,true])for(const position of [[100,100],[30,290],[290,48]])for(const down of [[true,true],[false,true],[false,false]]){
 Object.assign(context.multiplayer,{events_open:eventsOpen,events_selected:{id:7},events_page:2});
 context.multiplayer.development_clock_ui=true;nativeQuestions=[{mp_news_ready:true,mp_news_dispatched:true}];[mouseX,mouseY]=position;[pressed,held]=down;cleared=0;coordsRead=0;
 context.input_host_events();context.capture_host_speed_inputs();
 assert.equal(cleared,0);assert.equal(coordsRead,0,'Return before any mail hit-test or input clear');
 assert.equal(context.multiplayer.events_open,eventsOpen);assert.equal(context.multiplayer.events_selected.id,7);assert.equal(context.multiplayer.events_page,2);
 assert.equal(context.multiplayer_toolbar_visible(),false,'Hide custom reader/toolbar behind native question without closing it');popupInputCases++;
}
for(const development of [false,true])for(const handled of [false,true])for(const initialized of [false,true]){
 context.multiplayer.development_clock_ui=development;
 nativeQuestions=[{handled,timer:initialized?5:4,mp_news_ready:initialized,mp_news_dispatched:initialized}];
 assert.equal(context.native_question_owns_input(),initialized&&!handled);
 assert.equal(context.multiplayer_toolbar_visible(),!initialized||handled,'Known and pre-draw questions never flash the News/toolbar');popupInputCases++;
}
context.multiplayer.development_clock_ui=true;nativeQuestions=[{mp_news_ready:true,mp_news_dispatched:false}];
assert.equal(context.native_question_owns_input(),false,'Wait for actual bridge initialization/dispatch barrier');popupInputCases++;
nativeQuestions=[];pressed=false;held=true;mouseX=100;mouseY=100;context.multiplayer.events_open=true;cleared=0;
context.input_host_events();assert.equal(cleared,1,'Normal News reader still owns held input after native question closes');popupInputCases++;
assert.equal(context.multiplayer_toolbar_visible(),true,'Normal custom toolbar returns after native question closes');
const phone=context.incoming_phone_layout, phoneHit=context.incoming_phone_hit;
context.global.stonks_mp_native_room_name='RoomMain';
const countInstances=context.instance_number;
assert.equal(context.activity_busy(),false);
for(const name of ['r_pachinko','rm_poker_game','r_golf','r_arcade','r_blackjack','rm_karaoke']){
  context.global.stonks_mp_native_room_name=name;
  assert.equal(context.activity_busy(),true);
}
context.global.stonks_mp_native_room_name='RoomMain';
for(const name of ['o_bar','o_horse','o_blackjack']){
  context.instance_number=asset=>asset===name?1:0;
  assert.equal(context.activity_busy(),true);
}
context.instance_number=asset=>asset==='o_blackjack'?1:countInstances(asset);
assert.equal(context.multiplayer_toolbar_visible(),false,'Bar Blackjack owns its controls even in RoomMain');
for(const speaking of [false,true]){
  context.instance_number=asset=>asset==='o_meeting'?1:countInstances(asset);
  context.global.minigame=Number(speaking);
  assert.equal(context.multiplayer_toolbar_visible(),false);
  const reads=coordsRead;
  context.input_host_events();
  assert.equal(coordsRead,reads,'Keep native shareholder input even while speaking');
}
context.instance_number=countInstances;
assert.equal(context.multiplayer_toolbar_visible(),true,'Home regains the toolbar after Blackjack');
context.global.stonks_mp_native_room_name='rm_poker_game';
const pokerCall=phone(0,false);
assert.equal(context.multiplayer_toolbar_visible(),false);
assert(pokerCall.bottom<=23&&pokerCall.controls+128<200,'Clear of the big blind and Go home');
assert.equal(phoneHit(pokerCall,45,19),1);
assert.equal(phoneHit(pokerCall,107,19),2);
assert.equal(phoneHit(pokerCall,365,40),0,'Leave the opponent cards untouched');
assert.equal(phoneHit(pokerCall,110,274),0,'Leave poker betting controls untouched');
delete context.global.stonks_mp_native_room_name;
for(const tab of [2,3,5]){
  const box=phone(tab,false);
  const [first,last]=tab===2?[16,32]:tab===5?[20,44]:[29,44];
  for(let y=first;y<=last;y++)for(let x=210;x<=466;x++)
    assert.equal(phoneHit(box,x,y),0,'Incoming calls leave the native tab and chart controls clickable');
  assert.equal(phoneHit(box,366,box.buttons+5),1);
  assert.equal(phoneHit(box,432,box.buttons+5),2);
  assert.equal(phoneHit(box,300,box.buttons+5),3,'Caller name cannot accept the call');
  assert.equal(phoneHit(phone(tab,true),290,48),0,'Phone stays clear of Mail tabs');
}
const answers=[];
Object.assign(context,{pending_phone_notice:()=>({id:42}),resolve_news_choice:(n,a)=>answers.push([n.id,a])});
pressed=true;held=true;context.multiplayer.events_open=false;
cameraWidth=512;cameraHeight=288;
for(const [tab,x,y,consumed] of [[3,383,36,0],[2,413,23,0],[5,383,35,0],[3,370,21,1],[2,433,41,1]]){
  context.global.vybrano=tab;mouseX=x*480/cameraWidth;mouseY=y*300/cameraHeight;
  cleared=0;context.input_host_events();assert.equal(cleared,consumed);
}
assert.deepEqual(answers,[[42,true],[42,false]],'Only actual phone controls consume scaled GUI input');
const requests=[];
Object.assign(context,{json_stringify:JSON.stringify,variable_global_set:(key,text)=>{
  assert.equal(key,'stonks_mp_friends_request');requests.push(JSON.parse(text));
}});
context.multiplayer.player_rows=['you','offline','online','sent','incoming','friend','away','unknown']
  .map((state,i)=>({state,token:i+12,slot:i+1}));
for (const [i,op] of [[0,''],[1,''],[2,'ask'],[3,'cancel'],[4,'accept'],[5,'remove'],[6,'remove'],[7,'']]) {
  const first=requests.length;
  context.multiplayer.player_busy=false;
  context.input_players(300,82+i*20+16); // gap below button
  context.input_players(300,82+i*20);
  context.input_players(300,82+i*20); // ignore repeated clicks while sending
  assert.equal(requests.length,first+(op?1:0));
  if(op)assert.deepEqual(requests.at(-1),{kind:'friends',op,slot:i+1,token:i+12});
}
context.input_players(445,82+4*20);
assert.deepEqual(requests.at(-1),{kind:'friends',op:'decline',slot:5,token:16});
Object.assign(context,{abs:Math.abs,round:Math.round,string_format:(amount,w,places)=>amount.toFixed(places),
  journey_pending:()=>false,draw_player_button:()=>{},mail_fit:s=>s,mail_panel:()=>{},draw_news_panel:()=>{},draw_line:()=>{},
  draw_set_color:()=>{},draw_rectangle:()=>{}});
Object.assign(context.global,{stonks_mp_client_character_present:1,stonks_mp_guest_world_applied:1,
  myname:'Matsumoto Takuya',fortune:-1234567.4});
assert.equal(context.player_yen(-1234567),'-¥1,234,567');
assert.equal(context.player_yen(0),'¥0');
assert.equal(context.player_yen(123456789012),'¥123,456,789,012');
context.multiplayer.player_rows=[{state:'online'},{state:'incoming'},{state:'away'}];
assert.deepEqual({...context.player_report()},{kind:'friends',op:'list',name:'Matsumoto Takuya'});
context.multiplayer.player_rows=[{state:'friend',slot:1,name:'Matsumoto Takuya',assets:1234567,seconds:0}];
context.multiplayer.player_share=true;
assert.deepEqual({...context.player_report()},{kind:'friends',op:'list',name:'Matsumoto Takuya',amount:1234567,negative:1});
const details=[];
context.draw_text=(x,y,text)=>details.push(text);
context.multiplayer.player_note='';
context.multiplayer.player_busy=false;
context.draw_players(0,0,1,2,90,87);
assert(details.at(-1).includes('Matsumoto Takuya (Host)')&&details.at(-1).includes('¥1,234,567'));
context.global.stonks_mp_guest_world_applied=0;
assert.deepEqual({...context.player_report()},{kind:'friends',op:'list'});
// Calls use a separate host ticket. The same click never dispatches an NPC
// answer or consumes a friendship request.
for(const player_call of ['dialing','ringing','connected']){
  const title='Matsumoto Takuya'.repeat(4);
  const caption=context.phone_caption({player_call,title,expires:gameNow+172800});
  assert((caption.endsWith(' 48h')===(player_call!=='connected'))&&context.string_width(caption)<=118);
  assert(context.string_width(context.phone_caption({title,expires:gameNow+172800}))<=105);
}
{
  context.multiplayer.mail_sample_at=0;
  context.news_sample_rate(1000,1000000);
  context.news_sample_rate(73000,6000000);
  const call={title:'Aki',expires:gameNow+172800,minimum_until:now+30000000,response_rate:context.multiplayer.mail_rate};
  assert(context.phone_caption(call).endsWith(' 120h'));
  context.news_sample_rate(181000,11000000);
  assert.equal(context.news_hours_left(call),120);
  const later={...call,minimum_until:now+15000000,expires:gameNow-1};
  assert.equal(context.phone_caption(later),'Call: Aki 60h');
  assert.equal(context.news_hours_left({...call,response_rate:0.5}),48);
  assert.equal(context.news_hours_left({...call,expires:gameNow+604800}),168);
}
const peer={slot:2,callId:0,state:'friend',token:22,name:'Kai',phone:'ready',ticket:88,answerBy:0};
context.multiplayer.player_rows=[{state:'you'},peer];
context.multiplayer.player_received=now;
context.multiplayer.player_busy=false;
context.input_players(445,102);
assert.deepEqual(requests.at(-1),{kind:'friends',op:'dial',slot:2,token:88});
assert.equal(context.player_phone_notice(),undefined);
context.pending_phone_notice=context.player_phone_notice;
peer.ticket=89;peer.answerBy=gameNow+172800;context.global.vybrano=3;
for(const [phase,x,op] of [['dialing',370,''],['ringing',370,'answer'],['ringing',433,'hangup'],
                           ['connected',370,''],['connected',433,'hangup']]){
  peer.phone=phase;
  context.multiplayer.player_call=peer;
  const was=requests.length;
  context.multiplayer.player_busy=false;
  mouseX=x*480/cameraWidth;mouseY=21*300/cameraHeight;
  context.input_host_events();context.input_host_events();
  assert.equal(requests.length,was+(op?1:0));
  if(op)assert.deepEqual(requests.at(-1),{kind:'friends',op,slot:2,token:89});
}
assert.equal(answers.length,2);
const intents=[];
context.variable_global_set=(key,value)=>{
  assert.equal(key,'stonks_mp_local_phone');
  intents.push(value);
};
peer.callId=61;
context.multiplayer.hung_up_id=0;
context.update_player_audio(true);
assert.equal(intents.at(-1),61,'Holding Answer cannot open the mic');
mouseX=370*480/cameraWidth;
context.multiplayer.player_busy=false;
context.input_host_events();
context.update_player_audio(true);
assert.equal(intents.at(-1),-61,'Explicit Hold mic arms the active call only');
context.update_player_audio(false);
assert.equal(intents.at(-1),61,'Release mutes');
context.input_host_events();
peer.callId=62;
context.update_player_audio(true);
assert.equal(intents.at(-1),62,'Holding across a call transition cannot talk');
context.multiplayer.player_received=now-30000000;
context.update_player_audio(true);
gameNow+=8*86400;
context.update_player_audio(true);
assert.equal(intents.at(-1),62,'Connected calls have no duration limit');
peer.phone='ringing';peer.callId=0;peer.answerBy=gameNow+172800;
gameNow+=172799;assert(context.player_phone_notice());
gameNow++;context.update_player_audio(false);
assert.equal(intents.at(-1),0,'Ring deadline closes pending call');
assert.equal(context.player_phone_notice(),undefined);
// Exercise the actual mail routes with a scaled camera and a post-1970 game date.
const mp=context.multiplayer;
Object.assign(mp,{events_open:true,native_mode:true,native_session_id:'world',session_ready:true,session_role:'guest',player_busy:false,player_next:now+1000});
context.irc_reset();
const sent=[];
Object.assign(context,{pending_phone_notice:()=>undefined,json_parse:JSON.parse,
  string_byte_length:Buffer.byteLength,variable_global_set:(key,val)=>{context.global[key]=val;if(key==='stonks_mp_friends_request')sent.push(JSON.parse(val));},
  vk_control:17,vk_shift:16,vk_enter:13,vk_escape:27,vk_backspace:8,keyboard_clear:()=>{},keyboard_check:()=>false});
const click=(x,y)=>{mouseX=x*480/512;mouseY=y*300/288;context.input_host_events();};
for (const [w,h] of [[480,270],[512,256],[640,360]]) {
  cameraWidth=w;cameraHeight=h;
  const toolbar=context.news_toolbar_geometry(w,h,48,[24,32]);
  const desktop=context.mail_view(w,toolbar.background_top);
  const hit=(x,y)=>{
    mouseX=(desktop.x+x*desktop.scale)*480/w;
    mouseY=(desktop.y+y*desktop.scale)*300/h;
    context.input_host_events();
  };
  hit(44,48);assert(mp.players_open&&!mp.irc_open);
  hit(209,48);assert(mp.irc_open&&!mp.players_open);
  hit(488,29);assert(!mp.events_open,'Scaled close box');
  mouseX=20*480/w;mouseY=(toolbar.top+3)*300/h;
  context.input_host_events();assert(mp.events_open,'News button stays accessible');
}
cameraWidth=512;cameraHeight=288;
click(44,48);assert(mp.players_open&&!mp.irc_open);
click(209,48);assert(mp.irc_open&&!mp.players_open);
for(const k of [72,73,32,52,50,13,13]){
  context.keyboard_check_pressed=key=>key===k;context.irc_keyboard();
}
assert.deepEqual(sent,[{kind:'friends',op:'chat',text:'hi 42',after:0}]);
const post={id:1,slot:2,minute:780,name:'Kai',text:'hi 42'};
const ringing={state:'online',token:2,seconds:0,phone:'ringing',ticket:88,name:'Mio',callId:0,answerDay:30000,answerSecond:43210};
gameNow=30000*86400+43210-172800;
context.global.stonks_mp_friends_reply=JSON.stringify({code:'posted',chat:[post],rows:[ringing]});
context.players_refresh();
assert(!mp.irc_sending&&mp.irc_draft===''&&mp.irc_after===1);
assert.equal(context.player_phone_notice().expires-gameNow,172800);
const pagedRows=Array.from({length:7},()=>({state:'offline',token:2,seconds:0})).concat(ringing);
context.global.stonks_mp_friends_reply=JSON.stringify({code:'ok',rows:pagedRows,offset:192,total:200,incoming:2,share:true});
context.players_refresh();
assert.equal(context.player_phone_notice().slot,200);
assert.equal(mp.player_incoming,2);
assert.equal(mp.player_share,true);
assert.equal(mp.player_rows.length,1);
assert.equal(context.player_slot(0),200,'Keep the original slot when filtering out empty seats');
context.global.stonks_mp_friends_reply=JSON.stringify({code:'ok',rows:[ringing]});
context.players_refresh();assert.equal(context.player_slot(0),1);
context.irc_receive([post]);assert.equal(mp.irc_rows.length,1);
context.irc_receive([{...post,id:2,text:'x'.repeat(73)}]);assert.equal(mp.irc_after,1);
for(let i=2;i<=35;i++)context.irc_receive([{...post,id:i}]);
assert.equal(mp.irc_rows.length,32);assert.equal(mp.irc_rows[0].id,4);
mp.irc_limit=20;
click(445,72);assert.equal(mp.irc_scroll,0);
context.mouse_wheel_up=()=>true;click(440,120);assert.equal(mp.irc_scroll,2);
context.mouse_wheel_up=()=>false;
click(126,48);assert(!mp.irc_open&&!mp.players_open);
context.mail_scroll(45,90,2);click(45,130);assert.equal(mp.events_category,'Expired');
click(126,48);assert.equal(mp.events_category,'All');
context.mail_scroll(45,90,2);click(45,130);click(209,48);click(126,48);assert.equal(mp.events_category,'All');
assert.equal(mp.events_selected,undefined);
{
const offers=['Invitations','Events','Phone Calls','Amy','Events','Invitations'].map((category,i)=>({
  ...item(i,1991,5,1,'pending'),choice:true,category,phone:i===2,result_note:''}));
mp.event_history=[item(29,1991,5,1,'pending'),...offers,{...offers[2],expires:now},{...offers[1],state:'accepted'}];
const answers=[];
Object.assign(context,{mail_panel:()=>{},draw_set_color:()=>{},draw_line:()=>{},draw_text:()=>{},
  mail_button:()=>{},mail_fit:s=>s,make_color_rgb:()=>0,merge_color:()=>0,
  resolve_news_choice:(n,a)=>{answers.push([n.id,a]);n.state=a?'accepted':'declined';}});
const drawList=()=>context.draw_mail_decisions(0,0,0,0,context.mail_decisions(),1,0);
mp.decision_start=0;
const textFrames=[];
context.draw_text=(x,y,s)=>{if(y===93&&x>=65){assert(x+context.string_width(s)<=288);textFrames.push(s);}};
const hoverList=()=>{textFrames.length=0;context.draw_mail_decisions(0,0,390,90,context.mail_decisions(),1,0);return textFrames.join('');};
const first=hoverList();assert(first.startsWith('Full body'));
now+=500000;assert.equal(hoverList(),first,'Let the player read the first words');
let reachedEnd=false;
for(let n=0;n<280;n++){
  now+=100000;const frame=hoverList();
  if(frame.endsWith('eleven.')){reachedEnd=true;break;}
}
assert(reachedEnd,'Hover reveals the entire message, including its final word');
drawList();assert.equal(mp.decision_hover,undefined);
assert.equal(hoverList(),first,'Re-entering a row starts at the beginning');
context.draw_text=()=>{};
click(390,48);assert(mp.decisions_open&&!mp.players_open&&!mp.irc_open);
assert.equal(context.incoming_phone_hit(context.incoming_phone_layout(0,true),390,48),0);
drawList();assert.deepEqual(Array.from(mp.decision_rows,n=>n.id),[0,1,2,3,4]);
click(478,232);drawList();assert.equal(mp.decision_rows[0],offers[0]);
context.mail_scroll(240,120,1);assert.equal(mp.decision_rows.length,0);
drawList();assert.equal(mp.decision_rows[0],offers[1]);assert.equal(mp.decision_rows[4],offers[5]);
context.mail_scroll(240,120,1);drawList();assert.equal(mp.decision_rows[0],offers[1]);
click(120,202);assert(!mp.decisions_open&&mp.events_selected===offers[5]);
click(390,48);drawList();offers[0].expires=now;
click(390,90);assert.equal(answers.length,0,'Expired since draw must not answer the next row');
click(390,118);drawList();click(464,118);assert.deepEqual(answers,[[1,true]],'Double click did not act on a different offer');
assert(!mp.decisions_open&&mp.events_selected===offers[2]);
now+=450000;click(300,228);assert.deepEqual(answers,[[1,true],[2,false]]);
assert.equal(mp.events_selected,offers[3]);
drawList();click(126,48);assert(!mp.decisions_open);
}
{
  const old=context.resolve_news_choice;
  const r={phone:true,state:'pending'};
  context.resolve_news_choice=(n,yes)=>{assert(yes);n.state='answered'};
  context.mail_pick_up(r);
  assert.equal(mp.events_category,'Phone Calls');assert(mp.events_open&&mp.call_follow);
  context.resolve_news_choice=old;context.mail_open_inbox();
  mp.mail_layout={mx:230,my:231};
  assert(context.mail_hover(180,223,271,241));assert(!context.mail_hover(279,223,370,241));
  context.global.window_mouse_suppress=0;mouseY=150;context.mail_block_background();
  assert.equal(context.global.window_mouse_suppress,1);context.mail_restore_pointer();
  assert.equal(context.global.window_mouse_suppress,0);
  context.global.window_mouse_suppress=1;context.mail_block_background();context.mail_restore_pointer();
  assert.equal(context.global.window_mouse_suppress,1,'Retain an existing native lock');
}
// The displayed row remains bound to its server slot while a scroll is in flight.
{
  const reply=data=>{
    context.global.stonks_mp_friends_reply=JSON.stringify({code:'ok',directory:1,compact:true,
      rows:[],offset:0,total:0,share:false,incoming:0,...data});
    context.players_refresh();
  };
  click(44,48);reply({});assert.equal(mp.player_rows.length,0);
  const entries=Array.from({length:8},(_,i)=>({state:'online',token:3,slot:10+i,name:'Player '+i,seconds:0}));
  reply({rows:entries,total:10,call:{...ringing,slot:200}});
  assert.equal(context.player_phone_notice().slot,200);
  context.mouse_wheel_down=()=>true;click(77,112);context.mouse_wheel_down=()=>false;
  assert.equal(mp.player_start,1);assert.equal(context.player_slot(0),10);
  context.mail_scroll(77,112,7);assert.equal(mp.player_start,2);
  reply({rows:entries.slice(0,1),total:1});assert.equal(mp.player_start,0);
  mp.board=1;click(282,47);assert(mp.forum_open&&!mp.players_open&&!mp.irc_open);
  Object.assign(context.global,{stonks_mp_guest_world_applied:1,houses:3,cars:4});
  const houses=['_0_0_1_10_spraparto_6_8_8_4674144_0_1_0_0_0_0.5_56_'];
  Object.assign(context,{string_trim:s=>s.trim(),real:Number,round:Math.round,
    ds_type_list:2});
  const art=[0,1,2,3].map(t=>JSON.stringify([t,'spr_art_'+t,42,1445000,1445000,0,1445000]));
  const findInstance=context.instance_find;
  const control={...findInstance('o_control',0),toys_list:[[0,3,1],[2,3]].map(series=>series.map(t=>[2994,'s_rs',t]))};
  Object.assign(context,{ds_exists:id=>[3,4,5].includes(id),ds_list_size:id=>id===5?art.length:id===3?houses.length:2,
    ds_list_find_value:(id,i)=>id===5?art[i]:houses[i],instance_find:(asset,i)=>asset==='o_control'?control:findInstance(asset,i),
    instance_exists:v=>!!v});
  Object.assign(context.global,{art_collection:5,gacha_shtuki:[[1,0,1],[3,1,1]],stonks_mp_winnings:125000});
  assert.deepEqual([0,1,2,3,4,-1,0.5,'3'].map(context.forum_points),[1,3,5,9,0,0,0,0]);
  assert.equal(context.forum_arcade(),18);
  mp.out_supported=mp.activity_out=true;
  assert.equal(context.player_report().out,1);
  mp.player_call={phone:'ringing',answerBy:gameNow+86400};
  assert.equal(context.player_phone_notice(),undefined);
  mp.player_call.phone='connected';assert.equal(context.player_phone_notice().player_call,'connected');
  mp.player_call=undefined;mp.activity_out=false;
  assert.equal(context.forum_art(),18);
  art.pop();
  art.push('broken','[]','[99,"invalid",0]');
  assert.equal(context.forum_art(),9);
  assert.equal(context.forum_estate(),4674144);
  houses.push('_0_1_2_18_spraparto__40_15_123456_4000000_0_1_0_0_0_0.5_');
  assert.equal(context.forum_estate(),4797600);
  houses.shift();
  assert.equal(context.forum_estate(),123456);
  houses.pop();
  assert.equal(context.forum_estate(),0);
  houses.push('_0_0_1_10_spraparto_6_8_8_4674144_0_1_0_0_0_0.5_56_');
  assert.deepEqual({...context.player_report()},{kind:'friends',op:'list',name:'Matsumoto Takuya',start:0,board:1,homes:4674144,cars:2,winnings:125000,art:9,arcade:18,worth:1234567,worthNeg:1});
  context.instance_find=findInstance;
  const leaders=[{name:'Maeda',slot:200,count:7}];
  reply({board:1,rankTotal:1,rankOffset:0,leaders});
  assert.equal(mp.leaders[0].count,7);
  click(130,128);assert.equal(mp.focus_slot,0);
  click(130,110);assert.equal(mp.focus_slot,200);
  click(145,73);assert.equal(mp.board,2);assert.equal(mp.leaders.length,0);
  reply({board:1,rankTotal:1,rankOffset:0,leaders});assert.equal(mp.leaders.length,0);
  click(450,73);assert.equal(mp.board,7);
  click(391,73);assert.equal(mp.board,6);
  click(320,73);assert.equal(mp.board,5);
  const cashRows=[{slot:13,name:"Aki",count:420000},{slot:200,name:"Mio",count:-12500}];
  const board={board:5,rankTotal:2,rankOffset:0,leaders:cashRows,day:30010,age:0,focus:13,history:[420000,"",399000]};
  reply(board);assert.equal(mp.focus_slot,13);assert.equal(mp.worth_age,96);
  assert.deepEqual(Array.from(mp.worth_series.points,x=>x.day),[30008,30010]);
  reply({...board,day:30011,age:96,history:[250000]});
  assert.deepEqual(Array.from(mp.worth_series.points,x=>x.day),[29915,30008,30010]);
  assert.equal(mp.worth_age,192);
  click(200,111);assert.equal(mp.focus_slot,200);assert.equal(mp.worth_age,0);
  reply(board);assert(!mp.worth_series,'Late reply cannot steal the user selection');
  reply({...board,focus:200,history:[-12500,0]});assert.equal(mp.worth_series.low,-12500);
  assert.equal(mp.worth_series.high,0);
  reply({...board,leaders:[cashRows[0]],rankTotal:1});assert.equal(mp.focus_slot,13);
  click(120,48);assert(!mp.forum_open&&mp.events_category==='All');
  reply({medals:[13,200,0,200,3,17,0,0,0,0,0,0,0,0,0]});
  assert.equal(context.player_medal(200),1);assert.equal(context.player_medal(17),3);
  assert.equal(context.player_medal(87),4);
  context.make_color_rgb=(r,g,b)=>r*65536+g*256+b;
  assert.equal(new Set(Array.from({length:7},(_,n)=>context.irc_year_color(1980+n))).size,7);
  assert.equal(context.irc_year_color(1987),context.irc_year_color(1980));
  for(const width of [480,512,640]){
    cameraWidth=width;
    const box=phone(2,true);
    assert(box.controls===box.left&&box.buttons>=box.title+11&&box.bottom<41);
    assert.equal(phoneHit(box,box.left+25,box.buttons+4),1);
    assert.equal(phoneHit(box,box.left+92,box.buttons+4),2);
    assert.equal(phoneHit(box,box.left+35,box.title+4),3);
  }
  cameraWidth=512;
}
mp.native_session_id='other';context.players_refresh();assert(!mp.irc_rows.length&&!mp.irc_after);
// Default to the oldest pending item, without changing newest-first list order.
{
  const original=context.multiplayer;
  const inbox=context.multiplayer=initial();
  const rows=Array.from({length:10},(_,i)=>item(i+1,1991,5,1,'pending',i));
  rows[0].expires=now;
  rows[1].state='acknowledged';
  rows[2].category='Events';
  inbox.event_history=rows;
  const select=()=>context.mail_select_current(context.filtered_news());
  select();
  assert.equal(inbox.events_selected.id,3);
  assert.equal(inbox.mail_start,2);
  context.acknowledge_news_notice(inbox.events_selected);
  select();assert.equal(inbox.events_selected.id,4);
  context.mail_scroll(55,183,-1);select();assert.equal(inbox.mail_start,0);
  context.mail_scroll(55,183,1);select();assert.equal(inbox.mail_start,1);
  inbox.events_selected=rows[5];
  inbox.events_selected.page=0;inbox.events_selected.page_count=3;
  context.mail_scroll(190,183,1);assert.equal(inbox.events_selected.page,1);
  context.mail_scroll(55,88,5);assert.equal(inbox.folder_start,2);
  context.mail_scroll(55,88,-3);assert.equal(inbox.folder_start,0);
  rows.push(item(11,1991,5,2,'pending'));select();
  assert.equal(inbox.events_selected.id,6,'new arrivals preserve manual selection');
  inbox.events_selected.expires=now;
  select();assert.equal(inbox.events_selected.id,4,'skip expired selection');
  inbox.events_category='Events';select();
  assert.equal(inbox.events_selected,undefined,'empty folder');
  inbox.events_category='Expired';select();
  assert.equal(inbox.events_selected.id,6,'archive still opens newest first');
  context.multiplayer=original;
}
// The weekend caption belongs only to the closed Exchange trade columns.
{
  const exchange={x:240,y:19,width_draw:225,vkladka:0,holyday:1};
  const labels=[];
  const ui=vm.createContext({...context,multiplayer:initial(),global:{mydata:29000},
    variable_global_exists:()=>true,date_get_weekday:()=>ui.day,asset_get_index:()=>1,
    instance_find:()=>exchange,instance_exists:()=>true,variable_instance_exists:(v,k)=>Object.hasOwn(v,k),
    draw_set_color:()=>{},round:Math.round,draw_text:(x,y,s)=>labels.push([x,y,s]),string_width:s=>6*s.length});
  vm.runInContext('draw_exchange_weekend='+context.draw_exchange_weekend.toString(),ui);
  for (const day of [0,1,2,3,4,5,6]) {
    ui.day=day; labels.length=0; ui.draw_exchange_weekend(0);
    assert.equal(labels.map(l=>l[2]).join(' '),day===0||day===6?'Closed on Weekends':'');
    assert(labels.every(([x,y,s])=>x>=355&&x+6*s.length<=449&&y>48&&y<204));
  }
  labels.length=0;
  exchange.vkladka=2;ui.draw_exchange_weekend(0);
  exchange.vkladka=0;exchange.holyday=0;ui.draw_exchange_weekend(0);
  exchange.holyday=1;ui.multiplayer.events_open=true;ui.draw_exchange_weekend(0);
  assert.equal(labels.length,0);
}
// All seven boards have three distinct sprites inside the 16 x 18 rank gutter.
{
  const icons=context.forum_icons();
  assert.equal(icons.length,21);
  assert.equal(new Set(icons.map(icon=>icon.join(''))).size,21);
  const pixelRows=[];
  const ui=vm.createContext({...context,multiplayer:initial(),make_color_rgb:()=>1,
    draw_set_color:color=>assert(Number.isInteger(color)),
    mail_rectangle:(x,y,right,bottom)=>pixelRows.push([x,y,right,bottom])});
  vm.runInContext('draw_forum_icon='+context.draw_forum_icon.toString(),ui);
  icons.forEach((icon,i)=>{
    assert(icon.every(line=>/^[.#wyrbgs]{16}$/.test(line)));
    pixelRows.length=0;
    ui.draw_forum_icon(0,0,1+Math.floor(i/3),1+i%3);
    assert(pixelRows.length>0&&pixelRows.every(([x,y,r,b])=>x>=0&&r<16&&r>=x&&y>=0&&b<18));
    assert.equal(pixelRows.reduce((sum,[x,,r])=>sum+r-x+1,0),icon.join('').replaceAll('.','').length);
  });
}
// A live arrival may fill an idle reading pane, never take focus away.
{
  const original=context.multiplayer;
  const inbox=context.multiplayer=initial();
  Object.assign(inbox,{events_open:true,events_category:'Phone Calls',event_history:[]});
  context.mail_select_current([]);
  const first=item(1,1991,5,1,'pending');
  const second=item(2,1991,5,2,'pending');
  for (const flag of ['players_open','irc_open','forum_open','decisions_open','events_open']) {
    inbox[flag]=flag!=='events_open';
    context.mail_focus_arrival(first);
    assert.equal(inbox.events_selected,undefined,flag);
    inbox[flag]=flag==='events_open';
  }
  context.mail_focus_arrival(item(0,1991,4,30));
  assert.equal(inbox.events_selected,undefined);
  context.mail_focus_arrival(first);
  assert.equal(inbox.events_category,'All');
  assert.equal(inbox.events_selected,first);
  context.mail_focus_arrival(second);
  assert.equal(inbox.events_selected,first);
  inbox.events_selected=undefined;
  inbox.event_history=[first];
  inbox.mail_start=0;
  context.mail_focus_arrival(second);
  assert.equal(inbox.events_selected,undefined,'folder selection in progress');
  first.state='acknowledged';
  context.mail_focus_arrival(second);
  assert.equal(inbox.events_selected,second);
  context.multiplayer=original;
}
// Use the exact native font widths in the draw path, independent of output scaling.
for (const [w,h] of [[480,270],[512,256],[512,288],[640,360],[2440,1440],[2440,1080]]){
  const toolbar=context.news_toolbar_geometry(w,h,48,[24,32]);
  const desk=context.mail_view(w,toolbar.background_top);
  const drawn=[],noop=()=>{};
  const ui=vm.createContext({...context,multiplayer:{...initial(),mail_layout:desk,
      native_session_id:'test',player_rows:[],player_note:''},round:Math.round,
    string_height:()=>12,string_width:s=>s.length*7,draw_get_font:()=>1,
    draw_text:(x,y,text)=>drawn.push({x,y,text}),make_color_rgb:noop,draw_set_color:noop,
    mail_box:noop,mail_button:noop,mail_panel:noop});
  for(const fn of ['mail_x','mail_y','mail_text_y','mail_fit','irc_color','irc_receive','irc_reset',
      'irc_wrap','irc_transcript','draw_irc','irc_click','mail_scroll','irc_year_color','draw_medal','player_medal','mp_setup_index_valid'])vm.runInContext(fn+'='+context[fn].toString(),ui);
  ui.irc_reset();
  const width=ui.mail_x(491)-ui.mail_x(128);
  const y=ui.mail_text_y(22,37);
  assert(y>=ui.mail_y(22)&&y+12<=ui.mail_y(37)+1);
  const messages=['hello there','x'.repeat(72),'a very long example of a sentence that needs to wrap at word boundaries'];
  const post={id:1,slot:200,minute:780,day:7,month:12,year:1983,name:'A'.repeat(24)};
  for(const text of messages){
    ui.irc_receive([{...post,id:post.id++,text}]);
    const lines=ui.irc_transcript(width);
    const last=lines.slice(lines.map(l=>l.first).lastIndexOf(true));
    assert.equal(last.map(l=>l.text).join(''),text);
    for(const l of last)assert(l.body_x+ui.string_width(l.text)<=width);
  }
  for(let id=5;id<=25;id++)ui.irc_receive([{...post,id,name:'Mio',text:'message '+id}]);
  ui.multiplayer.irc_draft='A'.repeat(72);
  ui.draw_irc(0,0,0,0);
  assert(drawn.some(l=>l.text==='07/12'));
  assert(drawn.some(l=>l.text==='message 25'));
  assert(drawn.some(l=>l.text.endsWith('|')&&l.x+ui.string_width(l.text)<=ui.mail_x(423)));
  assert(drawn.every(l=>Number.isInteger(l.x)&&Number.isInteger(l.y)&&l.x+ui.string_width(l.text)<=ui.mail_x(497)));
  ui.multiplayer.irc_open=true;ui.mail_scroll(300,100,-1);drawn.length=0;ui.draw_irc(0,0,0,0);
  const before=drawn.filter(l=>l.text.startsWith('message')).map(l=>l.text);
  assert(before.length&&!before.includes('message 25'));
  ui.irc_receive([{...post,id:26,text:'x'.repeat(72)}]);
  drawn.length=0;ui.draw_irc(0,0,0,0);
  assert.deepEqual(drawn.filter(l=>l.text.startsWith('message')).map(l=>l.text),before);
}
// A local personal article, a speculative market report and a private fine.
context.multiplayer=initial();
const reader=context.multiplayer;
Object.assign(reader,{native_mode:true,session_role:'guest',session_ready:true});
context.market_news_reset();
const fine={i:1520,t:100,c:-1,d:30000,seq:12,v:{shtraf:4000}};
const prior={i:229,t:76,d:29999,c:0,seq:10,v:{companynm:'MEC'},r:''};
const speculative={...prior,d:30000,seq:11};
const paper={seq:12,journal:[prior,speculative,fine]};
Object.assign(context.global,{newspaper:paper,company_name:['MEC','NT'],numberofcompany:2,mydata:30000.29,
  stonks_mp_market_feed:'[30000,[235,1],[1323,1],[3989,0]]'});
Object.assign(context,{script_execute:(name,i)=>{assert.equal(name,'get_field');return ['Industrial','Technology'][i];},
  string_lower:s=>s.toLowerCase(),txt:(id,a,b,v)=>String(id)+(v?.companynm||v?.sector_name||''),
  variable_instance_exists:(v,k)=>Object.hasOwn(v,k)});
context.market_news_sync();
assert.deepEqual(paper.journal.map(x=>x.i),[229,1520,235,1323,3989]);
assert.equal(paper.journal[0],prior);assert.equal(paper.journal[1],fine);
assert.equal(paper.journal[2].v.companynm,'NT');assert.equal(paper.journal[3].v.sector_name,'technology');
assert.equal(reader.notices.length,3);
assert(context.market_replaced_popup({title:'76',text:'229MEC'}));
assert(!context.market_replaced_popup({title:'100',text:'personal'}));
context.market_news_sync();assert.equal(reader.notices.length,3);
paper.journal.push({...fine,seq:++paper.seq});
context.market_news_sync();assert.equal(reader.notices.length,3);
assert.equal(paper.journal.at(-1).i,1520);
const mail=JSON.parse(JSON.stringify(context.news_archive_data()));
context.news_restore_archive(mail);context.market_news_sync();
assert.equal(reader.event_history.length,3);assert.equal(reader.notices.length,0);
for(const invalid of [[1520,1],[3989,1],[3990,0],[1311,8],[235,2],[236,-1],[235,0.5]]){
  context.global.stonks_mp_market_feed=JSON.stringify([30000,invalid]);
  context.market_news_sync();assert.equal(paper.journal.length,6);
}
context.global.mydata=30001;paper.journal.push({...speculative,d:30001,seq:++paper.seq});
context.global.stonks_mp_market_feed='[30001]';context.market_news_sync();
assert.equal(paper.journal.length,6);assert.equal(paper.journal.at(-1).i,1520);
// Consecutive replay days can settle before the popup's first native draw.
context.global.mydata=30002;context.global.stonks_mp_market_feed='[30002,[231,1]]';
context.market_news_sync();context.market_news_sync();
assert(context.market_replaced_popup({title:'76',text:'229MEC'}));
assert.equal(reader.notices.length,1);assert.equal(paper.journal.at(-1).i,231);
context.global.mydata=30003;context.global.stonks_mp_market_feed='[30003]';
context.market_news_sync();assert(!context.market_replaced_popup({title:'76',text:'229MEC'}));
context.global.mydata=30004;
for(const item of [[4162,0],[4162,0,0],[4162,0,101],[4162,0,2.5],[235,0,5]]){
  context.global.stonks_mp_market_feed=JSON.stringify([30004,item]);
  context.market_news_sync();assert.equal(reader.notices.length,1);
}
context.global.stonks_mp_market_feed='[30004,[4163,0,5]]';
context.market_news_sync();context.market_news_sync();
assert.equal(reader.notices.length,2);
assert.equal(paper.journal.at(-1).v.companyname,'MEC');
assert.equal(paper.journal.at(-1).v.size,'5');
const popupGuard=source.slice(source.indexOf('native_question_owns_input = fun ('),source.indexOf('multiplayer_toolbar_visible = fun ('));
assert(!/script_execute|instance_destroy|variable_instance_set|mouse_clear/.test(popupGuard));
assert(source.includes('multiplayer.events_open and !native_question_owns_input()'));
// Exchange owns the original row buttons and basket. No Meow mouse
// listener, quantity editor or overlay should compete with that window.
assert.doesNotMatch(source,/guest_stock_drawer|mp_guest_stock_(input|draw|request_)|guest_stock_edit/);
console.log(JSON.stringify({status:'PASS',sourceBytes:bytes.length,
  toolbarCases,tickerCases,tickerStateCases,mailSizes,popupInputCases,
  scope:'Actual helper bodies translated to JavaScript, delimiter and source-contract checks',
  nativeCatspeakCompile:false,nativeUiRuntime:false}));
module.exports={tokens,source};

