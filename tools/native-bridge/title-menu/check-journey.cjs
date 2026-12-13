// Run the actual Catspeak finance reducer and persistence helpers. This does
// not replace a native Catspeak/UI test.
const vm=require('node:vm');
const assert=require('node:assert/strict');
const {tokens,source}=require('./check-news-mail.cjs');
const globals={};
let date={year:1980,month:1,day:1};
const ctx=vm.createContext({
  global:globals,multiplayer:{session_role:'guest'},mods_get_date:()=>date,news_calendar:()=>date,host_world_active:()=>true,
  variable_global_exists:k=>Object.hasOwn(globals,k),
  variable_global_get:k=>globals[k],variable_global_set:(k,v)=>{globals[k]=v;},
  is_real:v=>typeof v==='number',is_string:v=>typeof v==='string',
  is_struct:v=>v!==null&&typeof v==='object'&&!Array.isArray(v),is_undefined:v=>v===undefined,
  variable_struct_exists:(v,k)=>Object.hasOwn(v,k),variable_struct_get:(v,k)=>v[k],
  array_length:a=>a.length,string:String,string_length:s=>s.length,string_copy:(s,i,n)=>s.slice(i-1,i-1+n),
  floor:Math.floor,min:Math.min,max:Math.max
});
for(const name of ['journey_number','journey_day','journey_advance','journey_live','journey_pending',
  'journey_sample','journey_date','journey_freeze','journey_restore']){
  const start=source.indexOf(name+' = fun (');assert(start>=0,name);
  const tail=source.slice(start),end=tail.search(/\r?\n}\r?\n/);assert(end>0,name);
  vm.runInContext(tokens(tail.slice(0,end)+ '\n}',true),ctx);
}
assert(!ctx.journey_number(NaN));assert(!ctx.journey_number(Infinity));
assert(!ctx.journey_number('12'));assert(!ctx.journey_number(1e16));
assert.equal(ctx.journey_day(1980,3,1)-ctx.journey_day(1980,2,28),2);
assert.equal(ctx.journey_day(1900,3,1)-ctx.journey_day(1900,2,28),1);
assert.equal(ctx.journey_day(2000,3,1)-ctx.journey_day(2000,2,28),2);
Object.assign(globals,{current_save_slot:'saveslot_0',myname:'First life',money:750000,
  fortune:950000,dolg:0,dohod:300,rashod:100,startmode:0,stonks_mp_native_world_ready:1,
  stonks_mp_client_character_available:1,stonks_mp_client_character_present:1,stonks_mp_guest_world_applied:0});
ctx.journey_sample();assert.equal(ctx.journey_live(),undefined,'Setup date is not a lived day');
globals.stonks_mp_guest_world_applied=1;
ctx.journey_sample(); // Do not invent history for an existing character.
assert.equal(ctx.journey_live().income,0);assert.equal(ctx.journey_live().expenses,0);
globals.dohod=800;globals.rashod=350;globals.fortune=1300000;
ctx.journey_sample();ctx.journey_sample();
assert.equal(ctx.journey_live().income,500);assert.equal(ctx.journey_live().expenses,250);
// A loan or stock sale changing cash must never become income by itself.
globals.money+=5000000;globals.dolg=5000000;globals.fortune=900000;
ctx.journey_sample();assert.equal(ctx.journey_live().income,500);
assert.equal(ctx.journey_live().peak,1300000);
date={year:1980,month:2,day:1};globals.dohod=1000;globals.rashod=50;
ctx.journey_sample(); // New-month counters can exceed the prior month's.
assert.equal(ctx.journey_live().income,1500);assert.equal(ctx.journey_live().expenses,300);
assert.equal(ctx.journey_live().last_day-ctx.journey_live().first_day,31);
const persisted=JSON.parse(JSON.stringify({journey:ctx.journey_live()}));
ctx.journey_restore(persisted);ctx.journey_sample();
assert.equal(ctx.journey_live().income,1500,'A reload must not repeat counted income');
for(const patch of [{income:-1},{peak:Infinity},{last_day:-1},{schema:1},{name:'x'.repeat(65)}]){
  ctx.journey_restore({journey:{...persisted.journey,...patch}});
  assert.equal(ctx.journey_live(),undefined,'Reject malformed local history');
}
ctx.journey_restore(persisted);globals.money=-1000;globals.fortune=-1000;
ctx.journey_freeze();const summary=JSON.stringify(globals.stonks_mp_journey_summary);
date.day=3;globals.dohod+=100000;ctx.journey_sample();ctx.journey_freeze();
assert.equal(JSON.stringify(globals.stonks_mp_journey_summary),summary,'Review is an immutable snapshot');
globals.stonks_mp_journey_pending=0;globals.current_save_slot='saveslot_1';globals.myname='Second life';
ctx.journey_sample();assert.equal(ctx.journey_live().income,0);
assert.equal(ctx.journey_live().name,'Second life','Replacement history must be separate');
ctx.journey_restore(undefined);assert.equal(ctx.journey_live(),undefined,'Old saves remain loadable');
console.log(JSON.stringify({status:'PASS',scope:'Actual journey reducer, financial deltas, calendar, persistence, retirement snapshot and replacement isolation',nativeUiRuntime:false}));
