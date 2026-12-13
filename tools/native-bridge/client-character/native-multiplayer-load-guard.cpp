#include "native-multiplayer-load-guard.hpp"
#include <array>
#include <atomic>
#include <bcrypt.h>
#include <cmath>
#include <cstring>
#include <exception>
#include <limits>
#include <optional>
#include <string>
#include <vector>
#include <utility>

namespace stonks::clientcharacter {
using namespace YYTK;using namespace Aurie;
namespace {
std::atomic<void*> active{nullptr};
constexpr const char* HookId="StonksMP.NativeMultiplayer.LoadGuard";
constexpr const char* StartHookId="StonksMP.NativeMultiplayer.LoadStart";
constexpr std::size_t BodySize=0xa14,MaxPathBytes=240;
constexpr std::array<unsigned char,32> Prologue{{0x4c,0x89,0x44,0x24,0x18,0x48,0x89,0x54,0x24,0x10,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0x6c,0x24,0xb8,0x48,0x81,0xec,0x48,0x01}};
bool Memory(const void* p,std::size_t n,bool code=false){auto at=reinterpret_cast<std::uintptr_t>(p);if(!at||n>std::numeric_limits<std::uintptr_t>::max()-at)return false;
 const auto end=at+n;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<const void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;
  const auto a=m.Protect&255;if(code?(a!=PAGE_EXECUTE_READ&&a!=PAGE_EXECUTE_READWRITE&&a!=PAGE_EXECUTE_WRITECOPY):
   (a!=PAGE_READONLY&&a!=PAGE_READWRITE&&a!=PAGE_WRITECOPY&&a!=PAGE_EXECUTE_READ&&a!=PAGE_EXECUTE_READWRITE&&a!=PAGE_EXECUTE_WRITECOPY))return false;
  const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>std::numeric_limits<std::uintptr_t>::max()-m.RegionSize||base+m.RegionSize<=at)return false;at=base+m.RegionSize;
 }return true;
}
bool Name(const char* p,const char* name){const auto n=std::strlen(name)+1;return Memory(p,n)&&!std::memcmp(p,name,n);}
bool ScriptName(const char* p){return Name(p,"loadgame")||Name(p,"gml_Script_loadgame");}
bool Hash(void* p,bool steam){std::array<unsigned char,32> hash{};if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,static_cast<PUCHAR>(p),static_cast<ULONG>(BodySize),hash.data(),static_cast<ULONG>(hash.size()))<0)return false;
 const char* expected=steam?"e42cac0709331667606175e013e562ff616f0eb2347468151825044c0315330a":"644c89744a6ce227c00d8fbc1485952c43c26c8421a4003be38161e219e5cc5e";
 constexpr char hex[]="0123456789abcdef";for(std::size_t i=0;i<hash.size();++i)if(expected[i*2]!=hex[hash[i]>>4]||expected[i*2+1]!=hex[hash[i]&15])return false;return true;
}
std::optional<std::string_view> PathData(int argc,RValue** args){
 if(argc<1||argc>2||!Memory(args,sizeof(*args)*static_cast<std::size_t>(argc))||!Memory(args[0],sizeof(RValue))||args[0]->m_Kind!=VALUE_STRING)return {};
 const char* text=args[0]->ToCString();if(!text)return {};std::size_t n=0;while(n<=MaxPathBytes){if(!Memory(text+n,1))return {};if(!text[n])break;if(static_cast<unsigned char>(text[n])<32)return {};++n;}
 if(!n||n>MaxPathBytes||MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,static_cast<int>(n),nullptr,0)<=0)return {};
 // No filename construction, normalization or guessed native format. An
 // optional future allow callback must bind this ACTUAL input to a tagged save.
 return std::string_view(text,n);
}
RValue& Load(CInstance* s,CInstance* o,RValue& r,int n,RValue** a){return NativeMultiplayerLoadGuard::Dispatch(s,o,r,n,a);}
RValue& Start(CInstance* s,CInstance* o,RValue& r,int n,RValue** a){return NativeMultiplayerLoadGuard::DispatchStart(s,o,r,n,a);}
struct ScriptPin {const char* name;unsigned gog,steam,size;const char* gh;const char* sh;};
constexpr ScriptPin StartPin{"loadstart",0x973640,0x980c20,0x40e,"b285c6fd4fea43ea347b895ee41090e7d698947f042d3c7e8280313b16666044","294f18f5af2da43c2b56b83952aa526f5940b7107570ee2358d8ceca7cec142a"};
constexpr ScriptPin GetPin{"savedb_get",0xc9d8a0,0xcae970,0x27d,"a35276d06c0babaa35448b8c63eb1f0ff850d053745d3c8a042d23fd702fa5c5","420785b4417b14e197bd0ecfbb6cbb9a80e0263f18c2c9ade6ae4eab09de7bfa"};
constexpr ScriptPin LatestPin{"savedb_slot_get_latest_info",0xcb0320,0xcc13f0,0x257,"a19655add162756b25ae340819abcd6cbf4c3a93d286219852b94e3bed644dd2","cfc0c154692549fdc7b5ee3a5949268c3d7509d8242d2c4e56099704de55e8e0"};
constexpr ScriptPin AllPin{"savedb_slot_get_all_subsaves",0xcb1720,0xcc27f0,0x4b32,"25e0de22ce681d3bc7a49d43ea90649dc40ba28e3f094cf1efb9e2f0cc4129d8","25a1e68ffead101625cead02ee50b74534a975cc27e962bc56881b75526fc680"};
constexpr ScriptPin PickerDestroyPin{"gml_Object_o_saveslots_Destroy_0",0x2125f90,0x21566a0,0x7eb,"66b99121443eb9274c25d3bd0f56cd798ab0a2152fb7c7a2c71e736da076fd0c","b2303218550a96fe2ab1ed743aa15266336e142ef8760dca43905fd16da91d9d"};
constexpr ScriptPin TitleCleanupPin{"gml_Object_o_pc_menu_CleanUp_0",0x20e1610,0x2111d20,0x1a6,"a3f7d1c84cd7f25f2916360b2fb91836443b6a2a144570ec5c3926ca2d8ae4cf","bca61713fc359f2bee7a8e6c8ec3351344ccf322a252c70720d0cfbdf52ec549"};
void Need(bool okay){if(!okay)throw 1;}
bool Numeric(const RValue& v){return v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64;}
std::uint64_t UInt(const RValue& v){Need(Numeric(v));const auto n=v.ToDouble();Need(std::isfinite(n)&&n>=0&&n<=9007199254740991.0&&std::floor(n)==n);return static_cast<std::uint64_t>(n);}
bool Flag(const RValue& v){const auto n=v.m_Kind==VALUE_BOOL?v.ToDouble():static_cast<double>(UInt(v));Need(n==0||n==1);return n==1;}
std::string Text(const RValue& v){Need(v.m_Kind==VALUE_STRING);const char* p=v.ToCString();Need(p!=nullptr);std::size_t n=0;for(;n<=MaxPathBytes;++n){Need(Memory(p+n,1));if(!p[n])break;Need(static_cast<unsigned char>(p[n])>=32);}Need(n&&n<=MaxPathBytes);return std::string(p,n);}
void* Pinned(YYTKInterface* engine,bool steam,const ScriptPin& p){void* value=nullptr;const auto full="gml_Script_"+std::string(p.name);Need(AurieSuccess(engine->GetNamedRoutinePointer(full.c_str(),&value))&&Memory(value,sizeof(CScript)));const auto* script=static_cast<CScript*>(value);Need((Name(script->m_Name,p.name)||Name(script->m_Name,full.c_str()))&&Memory(script->m_Functions,sizeof(YYGMLFuncs)));Need(Name(script->m_Functions->m_Name,p.name)||Name(script->m_Functions->m_Name,full.c_str()));auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));auto* body=reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction);MEMORY_BASIC_INFORMATION m{};Need(base&&body==base+(steam?p.steam:p.gog)&&Memory(body,p.size,true)&&VirtualQuery(body,&m,sizeof(m))&&m.Type==MEM_IMAGE&&m.AllocationBase==base);std::array<unsigned char,32> h{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,static_cast<PUCHAR>(body),p.size,h.data(),32)>=0);const auto* expected=steam?p.sh:p.gh;constexpr char hex[]="0123456789abcdef";for(std::size_t i=0;i<h.size();++i)Need(expected[2*i]==hex[h[i]>>4]&&expected[2*i+1]==hex[h[i]&15]);return body;}
void PinnedEvent(bool steam,const ScriptPin& p){auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));Need(base);auto* body=base+(steam?p.steam:p.gog);MEMORY_BASIC_INFORMATION m{};Need(Memory(body,p.size,true)&&VirtualQuery(body,&m,sizeof(m))&&m.Type==MEM_IMAGE&&m.AllocationBase==base);std::array<unsigned char,32> h{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,body,p.size,h.data(),32)>=0);const auto* expected=steam?p.sh:p.gh;constexpr char hex[]="0123456789abcdef";for(std::size_t i=0;i<h.size();++i)Need(expected[2*i]==hex[h[i]>>4]&&expected[2*i+1]==hex[h[i]&15]);}
}
struct NativeMultiplayerLoadGuard::Impl {
 YYTKInterface* engine=nullptr;AurieModule* module=nullptr;bool steam=false,attempted=false,installed=false;
 DWORD thread=0;ProfileOnly profileOnly;AllowPath allowPath;ObserveOutcome observeOutcome;void* entry=nullptr;PFUNC_YYGMLScript original=nullptr;
 std::atomic<bool> mpOnly{true};std::atomic<unsigned> calls{0};
 std::atomic<std::uint64_t> forwarded{0},blocked{0},policyFailures{0},pathRejected{0},scopeRejected{0};
 const char* stage="uninstalled";
 TaggedSlot taggedSlot,hostSlot,ownerHint;AllowStart allowStart;StartHost startHost;bool startInstalled=false;void* startEntry=nullptr;PFUNC_YYGMLScript startOriginal=nullptr;
 struct Pending {std::int64_t picker=-1;CInstance* actualSelf=nullptr;std::pair<std::int64_t,CInstance*> title{-1,nullptr};TitleLoadRoute route;bool host=false;};std::optional<Pending> pending;std::optional<TitleLoadRoute> route;
 std::uint16_t markers=0,hostMarkers=0;ULONGLONG nextMarkers=0;
 RValue Member(const RValue& instance,const char* n){return engine->CallBuiltin("variable_instance_get",{instance,RValue(n)});}
 std::int64_t Picker(const RValue& instance){const auto type=engine->CallBuiltin("asset_get_index",{RValue("o_saveslots")});Need(UInt(engine->CallBuiltin("instance_number",{type}))==1&&Flag(engine->CallBuiltin("instance_exists",{instance})));const auto actual=Member(instance,"object_index"),id=Member(instance,"id");Need((actual.m_Kind==VALUE_REF||Numeric(actual))&&actual.ToInt64()==type.ToInt64()&&(id.m_Kind==VALUE_REF||Numeric(id))&&id.ToInt64()>=0&&id.ToInt64()<=INT32_MAX);const auto sole=engine->CallBuiltin("instance_find",{type,RValue(0.0)});Need(Member(sole,"id").ToInt64()==id.ToInt64());return id.ToInt64();}
 std::uint64_t Count(const char* n){return UInt(engine->CallBuiltin("instance_number",{engine->CallBuiltin("asset_get_index",{RValue(n)})}));}
 std::pair<std::int64_t,CInstance*> Title(){const auto type=engine->CallBuiltin("asset_get_index",{RValue("o_pc_menu")});const auto count=UInt(engine->CallBuiltin("instance_number",{type}));Need(count<=1);if(!count)return {-1,nullptr};const auto title=engine->CallBuiltin("instance_find",{type,RValue(0.0)}),id=Member(title,"id"),object=Member(title,"object_index");Need((id.m_Kind==VALUE_REF||Numeric(id))&&id.ToInt64()>=0&&id.ToInt64()<=INT32_MAX&&(object.m_Kind==VALUE_REF||Numeric(object))&&object.ToInt64()==type.ToInt64());CInstance* actual=nullptr;Need(AurieSuccess(engine->GetInstanceObject(static_cast<std::int32_t>(id.ToInt64()),actual))&&actual);return {id.ToInt64(),actual};}
 RValue Call(const ScriptPin& pin,std::vector<RValue> args){Pinned(engine,steam,pin);CInstance* global=nullptr;Need(AurieSuccess(engine->GetGlobalInstance(&global))&&global);RValue result;const auto name="gml_Script_"+std::string(pin.name);Need(AurieSuccess(engine->CallGameScriptEx(result,name.c_str(),global,global,args)));return result;}
 RValue Field(const RValue& row,const char* n){Need(row.m_Kind==VALUE_OBJECT&&Flag(engine->CallBuiltin("is_struct",{row}))&&Flag(engine->CallBuiltin("variable_struct_exists",{row,RValue(n)})));return engine->CallBuiltin("variable_struct_get",{row,RValue(n)});}
 NativeLoadSelection Selection(unsigned slot,std::string_view path){const auto db=Call(GetPin,{});auto rows=Call(AllPin,{db,RValue("saveslot_"+std::to_string(slot))});std::size_t n=0;Need(rows.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(rows,n))&&n<=4096);std::optional<NativeLoadSelection> found;for(std::size_t i=0;i<n;++i){RValue* row=nullptr;Need(AurieSuccess(engine->GetArrayEntry(rows,i,row))&&row);if(Flag(Field(*row,"missing"))||Text(Field(*row,"filepath"))!=path)continue;Need(!found);const auto prefix=Text(Field(*row,"save_type"));Need(prefix=="auto"||prefix=="manual"||prefix=="quick");found=NativeLoadSelection{slot,prefix,std::string(path),UInt(Field(*row,"ring_idx")),UInt(Field(*row,"seq"))};}Need(found.has_value());return *found;}
 void Policy()noexcept{try{mpOnly.store(profileOnly&&profileOnly());}catch(...){mpOnly.store(true);++policyFailures;}}
};
NativeMultiplayerLoadGuard::NativeMultiplayerLoadGuard(YYTKInterface* engine,AurieModule* module,bool steam,ProfileOnly policy,AllowPath allow,ObserveOutcome outcome)
 :impl_(std::make_unique<Impl>()){impl_->engine=engine;impl_->module=module;impl_->steam=steam;impl_->profileOnly=std::move(policy);impl_->allowPath=std::move(allow);impl_->observeOutcome=std::move(outcome);}
NativeMultiplayerLoadGuard::~NativeMultiplayerLoadGuard(){if(impl_&&(impl_->installed||impl_->startInstalled)){impl_->profileOnly={};impl_->allowPath={};impl_->observeOutcome={};impl_->taggedSlot={};impl_->hostSlot={};impl_->startHost={};impl_->allowStart={};impl_->mpOnly.store(true);impl_.release();}}
bool NativeMultiplayerLoadGuard::Install(DWORD thread){auto& s=*impl_;
 if(!thread||thread!=GetCurrentThreadId()||!s.engine||!s.module||s.calls.load()||(s.thread&&s.thread!=thread))return false;
 if(s.installed&&s.original&&s.startInstalled&&s.startOriginal){s.Policy();return true;}if(s.attempted)return false;s.attempted=true;s.thread=thread;s.Policy();
 try{
  void* expectedState=nullptr;if(!active.compare_exchange_strong(expectedState,&s))throw 1;
  s.startEntry=Pinned(s.engine,s.steam,StartPin);Pinned(s.engine,s.steam,GetPin);Pinned(s.engine,s.steam,LatestPin);Pinned(s.engine,s.steam,AllPin);
  PinnedEvent(s.steam,PickerDestroyPin);PinnedEvent(s.steam,TitleCleanupPin);
  void* pointer=nullptr;if(!AurieSuccess(s.engine->GetNamedRoutinePointer("gml_Script_loadgame",&pointer))||!Memory(pointer,sizeof(CScript)))throw 1;
  const auto* script=static_cast<CScript*>(pointer);auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));if(!base)throw 1;
  auto* entry=base+(s.steam?0x97ee00:0x971820);MEMORY_BASIC_INFORMATION memory{};
  if(!base||!ScriptName(script->m_Name)||!Memory(script->m_Functions,sizeof(YYGMLFuncs))||!ScriptName(script->m_Functions->m_Name)
   ||reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction)!=entry||!VirtualQuery(entry,&memory,sizeof(memory))||memory.Type!=MEM_IMAGE||memory.AllocationBase!=base
   ||!Memory(entry,BodySize,true)||std::memcmp(entry,Prologue.data(),Prologue.size())||!Hash(entry,s.steam)||MmHookExists(s.module,HookId)!=AURIE_OBJECT_NOT_FOUND)throw 1;
  s.entry=entry;void* trampoline=nullptr;const auto status=MmCreateHook(s.module,HookId,entry,reinterpret_cast<void*>(Load),&trampoline);const auto exists=MmHookExists(s.module,HookId);
  s.installed=AurieSuccess(status)||AurieSuccess(exists);if(!trampoline&&s.installed)trampoline=MmGetHookTrampoline(s.module,HookId);
  if(Memory(trampoline,1,true)&&trampoline!=entry&&trampoline!=reinterpret_cast<void*>(Load)&&MmGetHookTrampoline(s.module,HookId)==trampoline)s.original=reinterpret_cast<PFUNC_YYGMLScript>(trampoline);
  if(!AurieSuccess(status)||!AurieSuccess(exists)||!s.original)throw 1;
  Need(MmHookExists(s.module,StartHookId)==AURIE_OBJECT_NOT_FOUND);void* startTrampoline=nullptr;const auto startStatus=MmCreateHook(s.module,StartHookId,s.startEntry,reinterpret_cast<void*>(Start),&startTrampoline);const auto startExists=MmHookExists(s.module,StartHookId);s.startInstalled=AurieSuccess(startStatus)||AurieSuccess(startExists);if(!startTrampoline&&s.startInstalled)startTrampoline=MmGetHookTrampoline(s.module,StartHookId);if(Memory(startTrampoline,1,true)&&startTrampoline!=s.startEntry&&startTrampoline!=reinterpret_cast<void*>(Start)&&MmGetHookTrampoline(s.module,StartHookId)==startTrampoline)s.startOriginal=reinterpret_cast<PFUNC_YYGMLScript>(startTrampoline);Need(AurieSuccess(startStatus)&&AurieSuccess(startExists)&&s.startOriginal);
  s.stage="native_multiplayer_load_guard_installed";return true;
 }catch(...){
  s.stage="install_rejected";
  if(s.startInstalled){const auto removed=MmRemoveHook(s.module,StartHookId);if((AurieSuccess(removed)||removed==AURIE_OBJECT_NOT_FOUND)&&MmHookExists(s.module,StartHookId)==AURIE_OBJECT_NOT_FOUND){s.startInstalled=false;s.startOriginal=nullptr;}else{s.stage="partial_load_start_restart_required";if(!s.startOriginal)RaiseFailFastException(nullptr,nullptr,0);}}
  if(s.installed){
   const auto removed=MmRemoveHook(s.module,HookId);if((AurieSuccess(removed)||removed==AURIE_OBJECT_NOT_FOUND)&&MmHookExists(s.module,HookId)==AURIE_OBJECT_NOT_FOUND){s.installed=false;s.original=nullptr;}
   else{s.stage="partial_load_guard_restart_required";if(!s.original)RaiseFailFastException(nullptr,nullptr,0);}
  }
  if(!s.installed&&!s.startInstalled){void* own=&s;active.compare_exchange_strong(own,nullptr);}return false;
 }
}
void NativeMultiplayerLoadGuard::Tick(DWORD thread)noexcept{auto& s=*impl_;if(!thread||thread!=s.thread||thread!=GetCurrentThreadId()||s.calls.load())return;s.Policy();const bool hostPending=s.pending&&s.pending->host;try{
 if(s.pending){auto pending=std::move(*s.pending);s.pending.reset();Need(s.mpOnly&&s.Count("o_control")==0&&s.Count("o_startgame")==0&&s.Title()==pending.title);const RValue picker(static_cast<double>(pending.picker));Need(s.Picker(picker)==pending.picker&&Flag(s.Member(picker,"load")));CInstance* actual=nullptr;Need(AurieSuccess(s.engine->GetInstanceObject(static_cast<std::int32_t>(pending.picker),actual))&&actual&&actual==pending.actualSelf);
  if(pending.host){
   Need(pending.route.selection&&s.hostSlot&&s.startHost&&s.hostSlot(pending.route.selection->slot)
    &&s.Selection(pending.route.selection->slot,pending.route.selection->path)==*pending.route.selection);
   const auto outcome=s.startHost(actual,*pending.route.selection);
   if(outcome==HostLoadRoute::Waiting){s.pending=std::move(pending);s.stage="title_load_host_waiting";}
   else s.stage=outcome==HostLoadRoute::Started?"title_load_host_started":"title_load_host_rejected";
  }else{
  PinnedEvent(s.steam,PickerDestroyPin);PinnedEvent(s.steam,TitleCleanupPin);
  // Native saveslots.Destroy(load=1) recreates pc_menu when there is no
  // startup/controller. Retire a still-existing captured title first, using
  // its original DS-list cleanup; then keep the newly recreated title.
  if(pending.title.first>=0){const RValue title(static_cast<double>(pending.title.first));s.engine->CallBuiltin("instance_destroy",{title});Need(!Flag(s.engine->CallBuiltin("instance_exists",{title}))&&s.Count("o_pc_menu")==0);}
  s.engine->CallBuiltin("instance_destroy",{picker});Need(!Flag(s.engine->CallBuiltin("instance_exists",{picker}))&&s.Count("o_pc_menu")==1);s.route=std::move(pending.route);s.stage="title_load_join_redirect";}}
 }catch(...){s.pending.reset();if(!hostPending)s.route=TitleLoadRoute{{},"This multiplayer save could not be selected. Its files have been preserved."};s.stage="title_load_route_rejected";}
 try{
  const auto now=GetTickCount64();
  if(now<s.nextMarkers)return;
  s.nextMarkers=now+100;
  if(!s.mpOnly||(!s.taggedSlot&&!s.hostSlot)||s.Count("o_saveslots")!=1){
   s.markers=s.hostMarkers=0;
   return;
  }
  // Resolve ownership once per open picker. Sorting and deletion are
  // reflected in its live row cache, without reopening private records.
  if(s.markers)return;
  s.nextMarkers=now+1000;
  const auto db=s.Call(GetPin,{});
  for(unsigned i=0;i<16;++i){
   const bool tagged=s.taggedSlot&&s.taggedSlot(i);
   const bool legacyHost=!tagged&&s.hostSlot&&s.hostSlot(i);
   if(!tagged&&!legacyHost)continue;
   const auto row=s.Call(LatestPin,{db,RValue("saveslot_"+std::to_string(i))});
   if(row.m_Kind!=VALUE_OBJECT||!Flag(s.engine->CallBuiltin("is_struct",{row}))
      ||Flag(s.Field(row,"missing"))||Text(s.Field(row,"filepath")).empty())continue;
   const auto bit=static_cast<std::uint16_t>(1u<<i);
   s.markers|=bit;
   if(legacyHost||(s.ownerHint&&s.ownerHint(i)))s.hostMarkers|=bit;
  }
 }catch(...){s.markers=s.hostMarkers=0;}
}
bool NativeMultiplayerLoadGuard::ConfigureTitleRouting(TaggedSlot tagged,AllowStart allow,TaggedSlot host,StartHost start,TaggedSlot ownerHint){auto& s=*impl_;if(s.attempted||s.calls.load())return false;s.taggedSlot=std::move(tagged);s.allowStart=std::move(allow);s.hostSlot=std::move(host);s.startHost=std::move(start);s.ownerHint=std::move(ownerHint);return true;}
std::optional<TitleLoadRoute> NativeMultiplayerLoadGuard::TakeTitleLoadRoute(){auto& s=*impl_;if(!s.thread||GetCurrentThreadId()!=s.thread||s.calls.load())return {};auto result=std::move(s.route);s.route.reset();return result;}
std::uint16_t NativeMultiplayerLoadGuard::NativeSaveMarkerMask()const noexcept{return impl_->markers;}
std::uint16_t NativeMultiplayerLoadGuard::NativeHostMarkerMask()const noexcept{return impl_->hostMarkers;}
bool NativeMultiplayerLoadGuard::RunTrustedLoadStart(CInstance* self,std::string_view path,std::string_view slot){auto& s=*impl_;if(!s.installed||!s.startInstalled||!s.startOriginal||!s.thread||GetCurrentThreadId()!=s.thread||s.calls.load()||!s.mpOnly||!s.allowStart)return false;
 try{Need(detail::NativeSaveSlot(slot).has_value()&&!path.empty()&&path.size()<=MaxPathBytes&&s.Picker(RValue(self))>=0&&s.allowStart(self,path,slot));}catch(...){return false;}
 struct Lease{Impl& s;Lease(Impl& p):s(p){++s.calls;}~Lease(){--s.calls;}}lease{s};RValue p{std::string(path)},k{std::string(slot)},result;RValue* args[]{&p,&k};s.startOriginal(self,self,result,2,args);return true;}
RValue& NativeMultiplayerLoadGuard::DispatchStart(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){auto* s=static_cast<Impl*>(active.load());if(!s||!s->startOriginal)std::terminate();struct Lease{Impl* s;unsigned depth;Lease(Impl* p):s(p),depth(++p->calls){}~Lease(){--s->calls;}}lease{s};if(!s->mpOnly.load())return s->startOriginal(self,other,result,argc,args);
 // MP native clicks are local intents only, even while an authenticated flow
 // exists. Only RunTrustedLoadStart may invoke the verified original.
 if(GetCurrentThreadId()==s->thread&&lease.depth==1&&!s->pending&&!s->route)try{
  const auto path=PathData(argc,args);Need(argc==2&&path&&Memory(args[1],sizeof(RValue)));
  const std::string copiedPath(*path);const auto slot=detail::NativeSaveSlot(Text(*args[1]));Need(slot.has_value());
  const bool host=s->hostSlot&&s->hostSlot(*slot);
  Need(host||(s->taggedSlot&&s->taggedSlot(*slot)));
  const auto picker=s->Picker(RValue(self));Need(s->Count("o_control")==0&&s->Count("o_startgame")==0);
  s->pending=Impl::Pending{picker,self,s->Title(),TitleLoadRoute{s->Selection(*slot,copiedPath),
   "Internet save selected. Join its original host using the same private invite identity."},host};
  s->stage=host?"title_load_host_queued":"title_load_join_queued";
 }catch(...){s->stage="unowned_load_start_rejected";try{const auto picker=s->Picker(RValue(self));s->pending=Impl::Pending{picker,self,s->Title(),TitleLoadRoute{{},"This save is not a valid tagged multiplayer selection. Its files have been preserved."}};}catch(...){}}
 result=RValue();return result;}
RValue& NativeMultiplayerLoadGuard::Dispatch(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
 auto* s=static_cast<Impl*>(active.load());if(!s||!s->original)std::terminate();
 struct Lease{Impl* s;unsigned depth;explicit Lease(Impl* p):s(p),depth(++p->calls){}~Lease(){--s->calls;}} lease{s};
 const bool mpOnly=s->mpOnly.load();bool allowed=!mpOnly;
 std::array<char,MaxPathBytes> copiedPath{};std::size_t copiedSize=0;
 if(!allowed){
  if(GetCurrentThreadId()!=s->thread||lease.depth!=1)++s->scopeRejected;
  else if(s->allowPath){try{const auto path=PathData(argc,args);if(path){
      // Keep no RValue/string alias across original or permission callbacks.
      std::memcpy(copiedPath.data(),path->data(),path->size());copiedSize=path->size();
      allowed=s->allowPath(*path);
     }if(!path||!allowed)++s->pathRejected;}catch(...){++s->policyFailures;}}
  else ++s->pathRejected;
 }
 const bool observe=detail::ObservePermittedLoad(mpOnly,allowed,GetCurrentThreadId()==s->thread,lease.depth,copiedSize!=0,static_cast<bool>(s->observeOutcome));
 // Notification runs before the native-call lease releases, so a recursive MP
 // load from the observer still fails the existing depth1 permission boundary.
 return detail::ForwardNativeLoadObserved(allowed,observe,[&]()->RValue&{++s->forwarded;return s->original(self,other,result,argc,args);},
  [&]()->RValue&{++s->blocked;result=RValue();return result;},
  [&](bool returned){s->observeOutcome(std::string_view(copiedPath.data(),copiedSize),returned);});
}
bool NativeMultiplayerLoadGuard::CanShutdown()const noexcept{return !impl_->calls.load()&&(!impl_->thread||impl_->thread==GetCurrentThreadId());}
bool NativeMultiplayerLoadGuard::Shutdown(){auto& s=*impl_;if(!CanShutdown())return false;if(s.installed){const auto removed=MmRemoveHook(s.module,HookId);
 if((!AurieSuccess(removed)&&removed!=AURIE_OBJECT_NOT_FOUND)||MmHookExists(s.module,HookId)!=AURIE_OBJECT_NOT_FOUND)return false;s.installed=false;s.original=nullptr;}
 if(s.startInstalled){const auto removed=MmRemoveHook(s.module,StartHookId);if((!AurieSuccess(removed)&&removed!=AURIE_OBJECT_NOT_FOUND)||MmHookExists(s.module,StartHookId)!=AURIE_OBJECT_NOT_FOUND)return false;s.startInstalled=false;s.startOriginal=nullptr;}
 void* own=&s;active.compare_exchange_strong(own,nullptr);s.profileOnly={};s.allowPath={};s.observeOutcome={};s.taggedSlot={};s.hostSlot={};s.ownerHint={};s.startHost={};s.allowStart={};s.pending.reset();s.route.reset();s.markers=s.hostMarkers=0;s.mpOnly.store(true);s.stage="shutdown";return true;
}
LoadGuardCounts NativeMultiplayerLoadGuard::Counts()const noexcept{const auto& s=*impl_;return{s.forwarded.load(),s.blocked.load(),s.policyFailures.load(),s.pathRejected.load(),s.scopeRejected.load()};}
const char* NativeMultiplayerLoadGuard::Stage()const noexcept{return impl_->stage;}
}
