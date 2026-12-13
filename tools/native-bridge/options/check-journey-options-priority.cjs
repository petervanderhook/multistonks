const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const source=fs.readFileSync(path.join(__dirname,'../../../mods/stonks_multiplayer.meow'),'utf8');
// Evaluate the actual early exits, before unrelated per-frame work. Native
// Options and the retirement title can coexist; both need the same precedence.
function prefix(start,end){const at=source.indexOf(start);assert(at>=0);const stop=source.indexOf(end,at);assert(stop>at);return source.slice(at+start.length,stop).replace(/--[^\r\n]*/g,'').replace(/\) return/g,'); return');}
const setup='const multiplayer={},mail_restore_pointer=()=>{},reload_notice=()=>"",draw_reload_notice=()=>{};';
const input=new Function('journey_input','native_options_screen_active','world_palette_step',setup+prefix('  input_capture: fun () {','    journey_sample()')+'return "gameplay";');
const draw=new Function('journey_pending','draw_journey','native_options_screen_active',setup+prefix('  draw_end: fun () {','    let date = mods_get_date()')+'return "gameplay";');
for(const journey of [false,true])for(const options of [false,true]){
 const calls=[];const exists=()=>{calls.push('options');return options};
 const result=input(()=>{calls.push('journey');return journey},exists,visible=>{assert.equal(visible,options);calls.push('palette')});
 assert.equal(calls.includes('palette'),!journey);
 assert.equal(result,journey||options?undefined:'gameplay');assert.equal(calls[0],'journey');assert.equal(calls.includes('options'),!journey);
 const rendered=[];const outcome=draw(()=>journey,gui=>rendered.push(gui),exists);
 assert.equal(outcome,journey||options?undefined:'gameplay');assert.deepEqual(rendered,journey?[false]:[]);
}
const optionsBody=source.match(/native_options_screen_active = fun \(\) \{([\s\S]*?)\r?\n\}/)?.[1];assert(optionsBody);
const optionsScreen=new Function('asset_get_index','instance_number','instance_find','instance_exists','variable_instance_get',optionsBody.replace(/--[^\r\n]*/g,'').replace(/\band\b/g,'&&'));
for(const family of [[],['title'],['replacement','title'],['options'],['title','options']]){
 assert.equal(optionsScreen(()=>17,()=>family.length,(_,i)=>({type:family[i]}),()=>true,w=>w.type==='options'?17:18),family.includes('options'));
}
console.log('PASS actual journey input/draw precedence with and without native Options; ordinary Options/gameplay exits preserved');
