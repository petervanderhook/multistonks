// Exact production-method fixtures + pinned original evidence; no runner calls.
const fs=require('fs'),path=require('path'),assert=require('assert/strict'),crypto=require('crypto'),vm=require('vm');
const dir=__dirname,root=path.resolve(dir,'..'),out=path.join(root,'build/mp-title-load-check');fs.mkdirSync(out,{recursive:true});
const source=fs.readFileSync(path.join(dir,'native-multiplayer-load-guard.cpp'),'utf8'),header=fs.readFileSync(path.join(dir,'native-multiplayer-load-guard.hpp'),'utf8'),meow=fs.readFileSync(path.join(root,'../../mods/stonks_multiplayer.meow'),'utf8').replace(/\r\n/g,'\n');
function body(s,marker){const p=s.indexOf(marker);assert(p>=0,marker);const start=s.indexOf('{',p);let d=1,q='',comment='',i=start+1;for(;i<s.length&&d;++i){const c=s[i],n=s[i+1];if(comment==='line'){if(c==='\n')comment='';continue;}if(comment==='block'){if(c==='*'&&n==='/'){comment='';++i;}continue;}if(q){if(c==='\\'){++i;continue;}if(c===q)q='';continue;}if(c==='/'&&n==='/'){comment='line';++i;continue;}if(c==='/'&&n==='*'){comment='block';++i;continue;}if(c==='"'||c==="'"){q=c;continue;}if(c==='{')++d;if(c==='}')--d;}assert.equal(d,0);return s.slice(start,i);}
let checks=0;const check=(b,m)=>{assert(b,m);++checks;};
const pins=[...source.matchAll(/constexpr ScriptPin \w+\{"([^"]+)",0x([a-f0-9]+),0x([a-f0-9]+),0x([a-f0-9]+),"([a-f0-9]{64})","([a-f0-9]{64})"\}/g)];check(pins.length===6,'six original helper/cleanup body pins');
for(const steam of [false,true]){const b=fs.readFileSync(steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.join(root,'build/smoke-gog/STONKS-9800.exe')),pe=b.readUInt32LE(60),st=pe+24+b.readUInt16LE(pe+20),ss=[];for(let i=0;i<b.readUInt16LE(pe+6);++i){const q=st+40*i;ss.push({r:b.readUInt32LE(q+12),n:b.readUInt32LE(q+16),o:b.readUInt32LE(q+20),name:b.toString('ascii',q,q+8).replace(/\0/g,'')});}const off=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},sha=b=>crypto.createHash('sha256').update(b).digest('hex'),t=ss.find(s=>s.name==='.text');check(sha(b.subarray(t.o,t.o+t.n))===(steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159'),'exact original edition');for(const p of pins){const r=parseInt(p[steam?3:2],16),n=parseInt(p[4],16);check(sha(b.subarray(off(r),off(r)+n))===p[steam?6:5],'complete original '+p[1]);}for(const r of steam?[0x2160913,0x2165ccf]:[0x2130203,0x21355bf]){check(b[off(r)]===0xe8&&r+5+b.readInt32LE(off(r)+1)===(steam?0x980c20:0x973640),'actual native row loadstart edge');const argc=r-25;check(b.subarray(off(argc),off(argc)+6).toString('hex')==='41b902000000','native two arguments');}}
const rejoin=fs.readFileSync(path.join(dir,'native-client-rejoin.cpp'),'utf8'),bridge=fs.readFileSync(path.join(root,'src/bridge.cpp'),'utf8');check(rejoin.includes('callbacks.launchNativeLoad(receiver,path,local->context.slotKey)')&&!rejoin.includes('Call(Launch,'),'rejoin uses checked original owner');check(rejoin.includes('catalog_native_intent_still_exact')&&rejoin.includes('Need(matches==1); // Exact local intent'),'explicit row never substitutes latest');check(bridge.includes('BeforeStartgameStep(std::get<0>(event.Arguments()))')&&bridge.includes('nativeClientRejoin->AllowNativeLoad(path)'),'both existing fences retained');check(bridge.indexOf('ConfigureTitleRouting(')<bridge.indexOf('nativeClientRejoin=std::make_unique'),'route callbacks configured during boot before cold install');
const dispatch=body(source,'RValue& NativeMultiplayerLoadGuard::DispatchStart(');check(!dispatch.includes('variable_global_set')&&!dispatch.includes('instance_destroy'),'native Draw never tears down or publishes UI');check(body(source,'NativeMultiplayerLoadGuard::Tick(').includes('instance_destroy'),'picker cleanup is deferred');
function translate(s){return s.replace(/--[^\n]*/g,'').replace(/\bfun\b/g,'function').replace(/\band\b/g,'&&').replace(/\bor\b/g,'||');}
let globals=new Map(),opens=[];const c=vm.createContext({multiplayer:{native_load_join_seen:0,native_port:"49312"},title_screen_active:()=>true,variable_global_exists:k=>globals.has(k),variable_global_get:k=>globals.get(k),variable_global_set:(k,v)=>globals.set(k,v),mp_title_open:p=>opens.push(p),is_real:n=>typeof n==='number'&&Number.isFinite(n),is_string:s=>typeof s==='string',floor:Math.floor,power:Math.pow,string:String,string_byte_length:s=>Buffer.byteLength(s),instance_exists:()=>true,asset_get_index:()=>1});
for(const name of ['mp_native_load_join_step'])vm.runInContext(name+' = function () '+translate(body(meow,name+' = fun (')),c);
for(const n of [undefined,0,-1,true,'1',1.5,Infinity,NaN,9007199254740001]){globals=new Map();if(n!==undefined)globals.set('stonks_mp_native_load_join_request',n);c.mp_native_load_join_step();check(opens.length===0,'malformed route ignored');}
globals=new Map([['stonks_mp_native_load_join_request',1],['stonks_mp_native_load_join_status','Internet save selected.']]);c.mp_native_load_join_step();check(opens.join()==='join'&&c.multiplayer.session_note==='Internet save selected.','native local intent opens Join only');c.mp_native_load_join_step();check(opens.length===1,'same local request once');globals.set('stonks_mp_native_load_join_request',2);globals.set('stonks_mp_native_load_join_status','x'.repeat(257));c.mp_native_load_join_step();check(opens.length===2&&!c.multiplayer.session_note.includes('xxx'),'oversize native note not displayed');
const badges=[];
Object.assign(c,{variable_instance_get:(p,k)=>p[k],is_array:Array.isArray,array_length:r=>r.length,
  is_struct:o=>o!==null&&typeof o==='object',variable_struct_exists:(o,k)=>Object.hasOwn(o,k),
  mp_save_badge:(...args)=>badges.push(args)});
for(const [name,args] of [['mp_save_bit','mask,slot'],['mp_save_rows','picker,mask,hosts']])
  vm.runInContext(name+' = function ('+args+') '+translate(body(meow,name+' = fun (')),c);
for(const n of [undefined,0,-1,true,'1',1.5,65536,NaN])check(!c.mp_save_bit(n,0),'invalid marker absent');
for(const slot of [undefined,-1,16,1.5,'1',NaN])check(!c.mp_save_bit(65535,slot),'invalid slot absent');
const picker={view_mode:0,slot_scroll:0,_slot_cache:[4,15,2,0,1].map(num=>({num,has_saves:true}))};
function rows(want,mask=32773,hosts=32769){
  badges.length=0;c.mp_save_rows(picker,mask,hosts);assert.deepEqual(badges,want);++checks;
}
rows([[420,107,true],[420,155,false],[420,203,true]]);
picker.slot_scroll=1;picker._slot_cache[2].has_saves=false;
rows([[420,59,true],[420,155,true]]);
rows([],0,65535);
Object.assign(picker,{view_mode:1,selected_slot:'saveslot_0',subsave_scroll:1,
  subsaves_list:[false,false,true,false].map(missing=>({missing}))});
rows([[118,40,true],[118,88,true]]);
picker.selected_slot='saveslot_2';rows([[118,40,false],[118,88,false]]);
for(const key of ['saveslot_1','saveslot_00','saveslot_16','',undefined]){picker.selected_slot=key;rows([]);}
check(!meow.includes('Internet saves:'),'no banner above native picker');
vm.runInContext('news_invite_caption = function (index,count,width) '+translate(body(meow,'news_invite_caption = fun (')),c);
for(const glyph of [4,6,10]){c.string_width=s=>s.length*glyph;for(let count=1;count<=15;++count)for(let index=0;index<count;++index){const text=c.news_invite_caption(index,count,78);check(text.endsWith((index+1)+'/'+count)&&text.length*glyph<=78,'invite identity ordinal fits native button without ellipsis');}}
check(meow.includes('133, "Copy invite "'),'wide title invite label preserved');
const fixture=String.raw`
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <atomic>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <array>
#include <limits>
#include <functional>
#include <iostream>
#include <stdexcept>
constexpr std::size_t MaxPathBytes=240;
enum{VALUE_REAL,VALUE_STRING,VALUE_OBJECT,VALUE_REF};
struct CInstance{std::int64_t id=100;};
struct RValue{int m_Kind=VALUE_REAL;double number=0;std::string text;RValue()=default;RValue(double n):number(n){}RValue(const char*s):m_Kind(VALUE_STRING),text(s){}RValue(std::string s):m_Kind(VALUE_STRING),text(std::move(s)){}RValue(CInstance*s):m_Kind(VALUE_REF),number(static_cast<double>(s->id)){}const char*ToCString()const{return text.c_str();}std::int64_t ToInt64()const{return static_cast<std::int64_t>(number);}};
void Need(bool b){if(!b)throw 1;}bool Memory(const void*p,std::size_t){return p!=nullptr;}std::string Text(const RValue&v){Need(v.m_Kind==VALUE_STRING);return v.text;}bool Flag(const RValue&v){return v.number!=0;}
namespace detail{std::optional<unsigned>NativeSaveSlot(std::string_view slot)`+body(header,'NativeSaveSlot(')+String.raw`}
std::optional<std::string_view>PathData(int argc,RValue**args)`+body(source,'PathData(')+String.raw`
struct NativeLoadSelection{unsigned slot=0;std::string prefix,path;std::uint64_t index=0,sequence=0;bool operator==(const NativeLoadSelection&)const=default;};
enum class HostLoadRoute{Waiting,Started,Rejected};
struct TitleLoadRoute{std::optional<NativeLoadSelection>selection;const char*status="Join";};
std::atomic<void*>active{nullptr};struct Pin{};Pin GetPin,LatestPin,PickerDestroyPin,TitleCleanupPin;void PinnedEvent(bool,Pin){}
class NativeMultiplayerLoadGuard{public:using TaggedSlot=std::function<bool(unsigned)>;using StartHost=std::function<HostLoadRoute(CInstance*,const NativeLoadSelection&)>;using AllowStart=std::function<bool(CInstance*,std::string_view,std::string_view)>;
 struct Impl;Impl*impl_;explicit NativeMultiplayerLoadGuard(Impl&s):impl_(&s){}static RValue&DispatchStart(CInstance*,CInstance*,RValue&,int,RValue**);void Tick(DWORD)noexcept;bool RunTrustedLoadStart(CInstance*,std::string_view,std::string_view);std::optional<TitleLoadRoute>TakeTitleLoadRoute();};
inline bool AurieSuccess(int n){return n==0;}
struct NativeMultiplayerLoadGuard::Impl{std::atomic<bool>mpOnly{true};std::atomic<unsigned>calls{0};DWORD thread=GetCurrentThreadId();bool installed=true,startInstalled=true,picker=true,catalog=true,auth=false,title=false,steam=false;unsigned destroyed=0,titlesDestroyed=0,original=0,writes=0;bool throws=false;CInstance*currentSelf=nullptr;CInstance titleInstance{300};ULONGLONG nextMarkers=std::numeric_limits<ULONGLONG>::max();std::uint16_t markers=0,hostMarkers=0;const char*stage="test";TaggedSlot taggedSlot=[](unsigned n){return n==0;};TaggedSlot hostSlot,ownerHint;StartHost startHost;AllowStart allowStart;struct Pending{std::int64_t picker=-1;CInstance*actualSelf=nullptr;std::pair<std::int64_t,CInstance*>title{-1,nullptr};TitleLoadRoute route;bool host=false;};std::optional<Pending>pending;std::optional<TitleLoadRoute>route;
 struct Engine{Impl*s;int GetInstanceObject(std::int32_t,CInstance*&p){p=s->currentSelf;return 0;}RValue CallBuiltin(const char*n,std::initializer_list<RValue>a){if(std::string_view(n)=="is_struct")return RValue(1.0);if(std::string_view(n)=="instance_destroy"){if(a.begin()->number==300){s->title=false;++s->titlesDestroyed;}else{s->picker=false;s->title=true;++s->destroyed;}return RValue();}if(std::string_view(n)=="instance_exists")return RValue((a.begin()->number==300?s->title:s->picker)?1.0:0.0);return RValue(0.0);}}ownedEngine{this};Engine*engine=&ownedEngine;
 RValue&(*startOriginal)(CInstance*,CInstance*,RValue&,int,RValue**)=nullptr;
 void Policy(){}std::uint64_t Count(const char*n){if(std::string_view(n)=="o_pc_menu")return title?1u:0u;if(std::string_view(n)=="o_saveslots")return picker?1u:0u;return 0;}std::pair<std::int64_t,CInstance*>Title(){if(!title)return {-1,nullptr};return {300,&titleInstance};}RValue Member(const RValue&,const char*){return RValue(1.0);}std::int64_t Picker(const RValue&v){Need(picker&&v.number==100);return 100;}NativeLoadSelection Selection(unsigned slot,std::string_view p){Need(catalog);return {slot,"auto",std::string(p),0,0};}RValue Call(Pin,std::vector<RValue>){RValue row;row.m_Kind=VALUE_OBJECT;return row;}
 RValue Field(const RValue&,const char*n){return std::string_view(n)=="missing"?RValue(catalog?0.0:1.0):RValue("auto_0");}
};
unsigned original=0,writes=0;bool nativeThrows=false;RValue& Original(CInstance*,CInstance*,RValue&r,int n,RValue**){Need(n==2);++original;writes+=3;if(nativeThrows)throw 99;return r;}
RValue& NativeMultiplayerLoadGuard::DispatchStart(CInstance*self,CInstance*other,RValue&result,int argc,RValue**args)`+dispatch+String.raw`
void NativeMultiplayerLoadGuard::Tick(DWORD thread)noexcept`+body(source,'NativeMultiplayerLoadGuard::Tick(')+String.raw`
bool NativeMultiplayerLoadGuard::RunTrustedLoadStart(CInstance*self,std::string_view path,std::string_view slot)`+body(source,'NativeMultiplayerLoadGuard::RunTrustedLoadStart(')+String.raw`
std::optional<TitleLoadRoute>NativeMultiplayerLoadGuard::TakeTitleLoadRoute()`+body(source,'NativeMultiplayerLoadGuard::TakeTitleLoadRoute(')+String.raw`
enum class Phase{Idle,Loading,Failed};
struct RJ{bool onThread=true,startupActive=true,loadConsumed=false,affinity=true,hasController=false;Phase phase=Phase::Loading;std::string path="saveslot_0/auto_0";struct Context{std::string slotKey="saveslot_0";};struct Local{Context context;};std::optional<Local>local{Local{}};
 struct Engine{RValue CallBuiltin(const char*n,std::initializer_list<RValue>){if(std::string_view(n)=="asset_get_index")return RValue(62.0);if(std::string_view(n)=="instance_find")return RValue(100.0);return RValue(1.0);}}owned;Engine*engine=&owned;bool Thread(){return onThread;}bool Affinity(){return affinity;}unsigned Count(const char*n){return std::string_view(n)=="o_saveslots"?1u:0u;}bool Control(){return hasController;}RValue Member(const RValue&v,const char*n){return std::string_view(n)=="id"?v:RValue(62.0);}void Reject(){phase=Phase::Failed;}};
class NativeClientRejoin{public:RJ state;RJ*impl_=&state;bool AllowNativeLoadStart(CInstance*,std::string_view,std::string_view);};
bool NativeClientRejoin::AllowNativeLoadStart(CInstance*self,std::string_view path,std::string_view slot)`+body(rejoin,'bool NativeClientRejoin::AllowNativeLoadStart(')+String.raw`
unsigned checks=0;void Check(bool b){if(!b)throw std::runtime_error("route fixture "+std::to_string(checks));++checks;}
int main(){try{CInstance self;RValue p("saveslot_0/auto_0"),slot("saveslot_0"),r;RValue*args[]{&p,&slot};NativeMultiplayerLoadGuard::Impl s;s.startOriginal=Original;s.currentSelf=&self;active.store(&s);NativeMultiplayerLoadGuard g(s);
 NativeMultiplayerLoadGuard::DispatchStart(&self,&self,r,2,args);Check(original==0&&writes==0&&s.destroyed==0&&s.pending.has_value());p.text="changed-after-call";Check(s.pending->route.selection->path=="saveslot_0/auto_0");g.Tick(s.thread);Check(s.destroyed==1&&!s.picker&&s.title&&original==0&&writes==0&&s.titlesDestroyed==0);auto route=g.TakeTitleLoadRoute();Check(route&&route->selection&&route->selection->sequence==0);Check(!g.TakeTitleLoadRoute());
 s.picker=true;s.catalog=false;p.text="missing";NativeMultiplayerLoadGuard::DispatchStart(&self,&self,r,2,args);Check(s.pending&&!s.pending->route.selection&&original==0);g.Tick(s.thread);Check(g.TakeTitleLoadRoute().has_value()&&s.destroyed==2&&writes==0&&s.title&&s.titlesDestroyed==1);
 s.picker=true;s.catalog=true;s.mpOnly=false;NativeMultiplayerLoadGuard::DispatchStart(&self,&self,r,2,args);Check(original==1&&writes==3&&!s.pending&&s.destroyed==2);s.mpOnly=true;
 s.calls=1;NativeMultiplayerLoadGuard::DispatchStart(&self,&self,r,2,args);Check(original==1&&!s.pending&&s.calls==1);s.calls=0;
 s.thread=GetCurrentThreadId()+1;NativeMultiplayerLoadGuard::DispatchStart(&self,&self,r,2,args);Check(original==1&&!s.pending);s.thread=GetCurrentThreadId();
 s.allowStart=[&](CInstance*actual,std::string_view path,std::string_view k){return s.auth&&actual==&self&&path=="saveslot_0/auto_0"&&k=="saveslot_0";};Check(!g.RunTrustedLoadStart(&self,"saveslot_0/auto_0","saveslot_0")&&original==1);s.auth=true;Check(!g.RunTrustedLoadStart(&self,"other","saveslot_0")&&original==1);Check(!g.RunTrustedLoadStart(&self,"saveslot_0/auto_0","saveslot_1")&&original==1);Check(g.RunTrustedLoadStart(&self,"saveslot_0/auto_0","saveslot_0")&&original==2&&writes==6&&s.calls==0);
 nativeThrows=true;try{g.RunTrustedLoadStart(&self,"saveslot_0/auto_0","saveslot_0");Check(false);}catch(int e){Check(e==99&&s.calls==0&&original==3);}nativeThrows=false;
 for(const auto*bad:{"", "saveslot_", "saveslot_00", "saveslot_16", "saveslot_-1", "saveslot_0/auto_0", "saveslot_1x"})Check(!detail::NativeSaveSlot(bad));for(unsigned i=0;i<16;++i)Check(detail::NativeSaveSlot("saveslot_"+std::to_string(i))==i);
 NativeClientRejoin j;Check(j.AllowNativeLoadStart(&self,"saveslot_0/auto_0","saveslot_0"));Check(!j.AllowNativeLoadStart(&self,"saveslot_0/auto_0","saveslot_1"));Check(!j.AllowNativeLoadStart(&self,"saveslot_1/auto_0","saveslot_0"));j.state.affinity=false;Check(!j.AllowNativeLoadStart(&self,"saveslot_0/auto_0","saveslot_0"));j.state.affinity=true;j.state.phase=Phase::Idle;Check(!j.AllowNativeLoadStart(&self,"saveslot_0/auto_0","saveslot_0"));j.state.phase=Phase::Loading;j.state.loadConsumed=true;Check(!j.AllowNativeLoadStart(&self,"saveslot_0/auto_0","saveslot_0"));j.state.loadConsumed=false;CInstance replaced;replaced.id=101;Check(!j.AllowNativeLoadStart(&replaced,"saveslot_0/auto_0","saveslot_0")&&j.state.phase==Phase::Failed);
 s.picker=true;p.text="saveslot_0/auto_0";NativeMultiplayerLoadGuard::DispatchStart(&self,&self,r,2,args);s.currentSelf=&replaced;const auto before=s.destroyed;g.Tick(s.thread);Check(s.destroyed==before&&s.picker&&g.TakeTitleLoadRoute().has_value());
 s.currentSelf=&self;s.picker=true;s.hostSlot=[](unsigned n){return n==0;};unsigned hostCalls=0;
 s.startHost=[&](CInstance* actual,const NativeLoadSelection& selected){Check(actual==&self&&selected.path=="saveslot_0/auto_0");return ++hostCalls==1?HostLoadRoute::Waiting:HostLoadRoute::Started;};
 const auto beforeHost=s.destroyed;NativeMultiplayerLoadGuard::DispatchStart(&self,&self,r,2,args);Check(s.pending&&s.pending->host&&hostCalls==0);
 g.Tick(s.thread);Check(s.pending&&s.pending->host&&hostCalls==1&&s.destroyed==beforeHost&&!g.TakeTitleLoadRoute());
 g.Tick(s.thread);Check(!s.pending&&hostCalls==2&&s.destroyed==beforeHost&&!g.TakeTitleLoadRoute());
 s.startHost=[&](CInstance*,const NativeLoadSelection&){++hostCalls;return HostLoadRoute::Rejected;};
 NativeMultiplayerLoadGuard::DispatchStart(&self,&self,r,2,args);g.Tick(s.thread);Check(!s.pending&&hostCalls==3&&s.destroyed==beforeHost&&!g.TakeTitleLoadRoute());
 NativeMultiplayerLoadGuard::DispatchStart(&self,&self,r,2,args);s.catalog=false;g.Tick(s.thread);Check(!s.pending&&hostCalls==3&&s.destroyed==beforeHost&&!g.TakeTitleLoadRoute());
 // The local owner also uses a client slot. Only its display hint changes.
 s.picker=true;s.catalog=true;s.mpOnly=true;
 s.taggedSlot=[](unsigned i){return i==0||i==15;};
 s.hostSlot=[](unsigned i){return i==2;};
 unsigned lookups=0;s.ownerHint=[&](unsigned i){++lookups;return i==15;};
 const auto refresh=[&]{s.nextMarkers=0;g.Tick(s.thread);};
 refresh();Check(s.markers==0x8005&&s.hostMarkers==0x8004&&lookups==2);
 refresh();Check(lookups==2&&s.hostMarkers==0x8004);
 s.picker=false;refresh();Check(!s.markers&&!s.hostMarkers);
 s.picker=true;s.catalog=false;refresh();Check(!s.markers&&!s.hostMarkers&&lookups==2);
 s.catalog=true;s.mpOnly=false;refresh();Check(!s.markers&&!s.hostMarkers&&lookups==2);
 std::cout<<checks<<" actual production loadstart/outer-route/launch checks PASS; no native runner\n";return 0;}catch(...){std::cerr<<"FAIL route check "<<checks<<'\n';return 1;}}
`;
fs.writeFileSync(path.join(out,'title-load-route-check.cpp'),fixture);console.log(`${checks} paired source/UI route checks PASS; actual-method C++ fixture generated`);
