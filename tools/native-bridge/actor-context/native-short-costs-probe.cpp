#include "native-short-costs-probe.hpp"
#include "native-short-costs-policy.hpp"
#include <array>
#include <atomic>
#include <bcrypt.h>
#include <cmath>
#include <cstring>
#include <exception>
#include <intrin.h>
#include <limits>

namespace stonks::actorcontext::shortcosts {
namespace {
using namespace YYTK;using namespace Aurie;
#include "native-short-costs-pins.inc"
constexpr const char* HookNames[]{"StonksMP.DetachedShortCosts.Get","StonksMP.DetachedShortCosts.Find"};
constexpr const char* AverageHookName="StonksMP.DetachedAverage.DirectMap";
constexpr const char* Fields[]{"company_short_costs","company_short"};
std::atomic<void*> Owner{nullptr};
struct Failure{Code code;};void Need(bool value,Code code=Code::Unsupported){if(!value)throw Failure{code};}
bool Memory(const void* ptr,std::size_t size,bool code=false)noexcept{auto at=reinterpret_cast<std::uintptr_t>(ptr);if(!at||size>UINTPTR_MAX-at)return false;const auto end=at+size;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;const auto a=m.Protect&255;const bool x=a==PAGE_EXECUTE_READ||a==PAGE_EXECUTE_READWRITE||a==PAGE_EXECUTE_WRITECOPY;if(code?!x:!(x||a==PAGE_READONLY||a==PAGE_READWRITE||a==PAGE_WRITECOPY))return false;const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>at||m.RegionSize>UINTPTR_MAX-base||base+m.RegionSize<=at)return false;at=base+m.RegionSize;}return true;}
unsigned Rva(const Pin& p,bool steam){return steam?p.steam:p.gog;}
bool Hash(const unsigned char* base,const Pin& p,bool steam){auto* at=base+Rva(p,steam);MEMORY_BASIC_INFORMATION m{};if(!Memory(at,p.length,true)||!VirtualQuery(at,&m,sizeof(m))||m.Type!=MEM_IMAGE||m.AllocationBase!=base)return false;std::array<unsigned char,32> out{};if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<unsigned char*>(at),p.length,out.data(),32)<0)return false;const auto* expected=steam?p.sh:p.gh;constexpr char hex[]="0123456789abcdef";for(unsigned i=0;i<32;++i)if(expected[2*i]!=hex[out[i]>>4]||expected[2*i+1]!=hex[out[i]&15])return false;return true;}
bool ExactName(const char* text,const char* expected){const auto n=std::strlen(expected);return Memory(text,n+1)&&text[n]==0&&!std::memcmp(text,expected,n);}
bool Numeric(const RValue& v){if(v.m_Kind!=VALUE_REAL&&v.m_Kind!=VALUE_INT32&&v.m_Kind!=VALUE_INT64)return false;if(v.m_Kind==VALUE_INT64&&(v.m_i64<-(1LL<<53)||v.m_i64>(1LL<<53)))return false;return std::isfinite(v.ToDouble());}
bool Flag(const RValue& v){Need(v.m_Kind==VALUE_BOOL||Numeric(v));const auto n=v.ToDouble();Need(n==0||n==1);return n==1;}
struct Cell {std::uint64_t bits=0;RValueType kind=VALUE_UNDEFINED;bool operator==(const Cell&)const=default;};
struct Image {void* array=nullptr;std::array<Cell,30> cells{};bool operator==(const Image&)const=default;};
Image Snapshot(YYTKInterface& engine,RValue& array){std::size_t n=0;Need(array.m_Kind==VALUE_ARRAY&&AurieSuccess(engine.GetArraySize(array,n))&&n==30);Image out;out.array=array.m_Pointer;for(unsigned i=0;i<30;++i){RValue* value=nullptr;Need(AurieSuccess(engine.GetArrayEntry(array,i,value))&&Memory(value,sizeof(*value))&&Numeric(*value));out.cells[i].kind=value->m_Kind;std::memcpy(&out.cells[i].bits,value,8);}return out;}
}
struct NativeShortCostsProbe::Impl {
 using Lookup=RValue*(*)(YYObjectBase*,int);
 YYTKInterface* engine=nullptr;AurieModule* module=nullptr;bool steam=false,opted=false,attempted=false,probed=false,enabled=false;DWORD thread=0;Callbacks callbacks;
 std::atomic<DWORD> installer{0};std::atomic<unsigned> calls{0};std::atomic<bool> retained{false},active{false};
 std::array<std::atomic<Lookup>,2> originals{};HANDLE ready=nullptr;detail::Lifetime lifetime;
 std::array<std::array<unsigned char,16>,2> leaves{};std::array<std::array<unsigned char,32>,2> trampolines{};
 detail::Scope scope;RValue* owned[2]{nullptr,nullptr};unsigned reads=0,writes=0,readMask=0,writeMask=0;bool scopeFault=false;const char* stage="disabled";
 bool Approved(){return callbacks.nativeBuildApproved&&callbacks.nativeBuildApproved();}
 bool Character(){return callbacks.nativeCharacterReady&&callbacks.nativeCharacterReady();}
 bool Conflict(){return !callbacks.conflictingProbeConfigured||callbacks.conflictingProbeConfigured()||MmHookExists(module,AverageHookName)!=AURIE_OBJECT_NOT_FOUND;}
 const Pin& HookPin(unsigned i)const{return i?FindPin:GetPin;}
 bool Owns(){if(!lifetime.CanProbe())return false;auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));for(unsigned i=0;i<2;++i){const auto fn=originals[i].load(std::memory_order_acquire);const auto* entry=base+Rva(HookPin(i),steam);if(MmHookExists(module,HookNames[i])!=AURIE_SUCCESS||reinterpret_cast<void*>(fn)!=MmGetHookTrampoline(module,HookNames[i])||!Memory(entry,leaves[i].size(),true)||!Memory(reinterpret_cast<void*>(fn),trampolines[i].size(),true)||std::memcmp(entry,leaves[i].data(),leaves[i].size())||std::memcmp(reinterpret_cast<void*>(fn),trampolines[i].data(),trampolines[i].size()))return false;}return true;}
 static RValue* Dispatch(unsigned hook,YYObjectBase* actual,int field,void* actualCaller){auto* s=static_cast<Impl*>(Owner.load(std::memory_order_acquire));if(!s||hook>=2)std::terminate();struct Call{Impl& s;explicit Call(Impl& p):s(p){++s.calls;}~Call(){--s.calls;}}call{*s};auto original=s->originals[hook].load(std::memory_order_acquire);
  if(!original){if(GetCurrentThreadId()==s->installer.load()||WaitForSingleObject(s->ready,INFINITE)!=WAIT_OBJECT_0)std::terminate();original=s->originals[hook].load(std::memory_order_acquire);if(!original)std::terminate();}
  const auto caller=reinterpret_cast<std::uintptr_t>(actualCaller);const auto kind=hook?detail::Hook::Find:detail::Hook::Get;
  const bool scoped=GetCurrentThreadId()==s->thread&&s->active.load(std::memory_order_acquire);const auto selected=scoped?detail::Select(s->scope,kind,reinterpret_cast<std::uintptr_t>(actual),caller,GetCurrentThreadId(),field):-1;
  if(scoped&&selected<0&&detail::ExpectedCaller(s->scope,kind,caller))s->scopeFault=true;
  return detail::Route(selected,[&]{return original(actual,field);},[&](unsigned i){auto* result=s->owned[i];if(!result)std::terminate();if(hook){++s->writes;s->writeMask|=1u<<i;}else{++s->reads;s->readMask|=1u<<i;}return result;});
 }
 __declspec(noinline) static RValue* Get(YYObjectBase* self,int field){return Dispatch(0,self,field,_ReturnAddress());}
 __declspec(noinline) static RValue* Find(YYObjectBase* self,int field){return Dispatch(1,self,field,_ReturnAddress());}
 void Pins(bool originalHooks){auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));Need(base,Code::WrongBuild);if(originalHooks){Need(Hash(base,GetPin,steam)&&Hash(base,FindPin,steam),Code::WrongBuild);}for(const auto& p:Scripts){Need(Hash(base,p,steam),Code::WrongBuild);void* raw=nullptr;Need(AurieSuccess(engine->GetNamedRoutinePointer(p.name,&raw)),Code::WrongBuild);const auto* script=static_cast<const CScript*>(raw);Need(Memory(script,sizeof(*script))&&ExactName(script->m_Name,p.name)&&Memory(script->m_Functions,sizeof(YYGMLFuncs))&&ExactName(script->m_Functions->m_Name,p.name)&&reinterpret_cast<const void*>(script->m_Functions->m_ScriptFunction)==base+Rva(p,steam),Code::WrongBuild);}
  for(const auto& p:Runtime)Need(Hash(base,p,steam),Code::WrongBuild);for(const auto& p:Builtins){Need(Hash(base,p,steam),Code::WrongBuild);void* actual=nullptr;Need(AurieSuccess(engine->GetNamedRoutinePointer(p.name,&actual))&&actual==base+Rva(p,steam),Code::WrongBuild);}}
 CInstance* Global(){CInstance* global=nullptr;Need(AurieSuccess(engine->GetGlobalInstance(&global))&&Memory(global,sizeof(void*)));const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));const auto* location=base+(steam?0x3630e50:0x3634ca0);Need(Memory(location,sizeof(void*)));void* expected=nullptr;std::memcpy(&expected,location,sizeof(expected));Need(expected==global);void** table=nullptr;std::memcpy(&table,global,sizeof(table));Need(Memory(table,3*sizeof(*table))&&Memory(table[0],1,true)&&table[0]!=table[1]&&table[0]!=table[2]);Need(table[1]==base+Rva(GetPin,steam)&&table[2]==base+Rva(Runtime[0],steam),Code::WrongBuild);return global;}
 void Publish(unsigned i,void* trampoline){const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));const auto replacement=i?reinterpret_cast<void*>(Find):reinterpret_cast<void*>(Get);if(Memory(trampoline,1,true)&&trampoline!=base+Rva(HookPin(i),steam)&&trampoline!=replacement){originals[i].store(reinterpret_cast<Lookup>(trampoline),std::memory_order_release);lifetime.published|=1u<<i;}}
};
NativeShortCostsProbe::NativeShortCostsProbe(YYTKInterface* e,AurieModule* m,bool steam,Callbacks callbacks,bool opted):impl_(std::make_unique<Impl>()){impl_->engine=e;impl_->module=m;impl_->steam=steam;impl_->callbacks=std::move(callbacks);impl_->opted=opted;}
NativeShortCostsProbe::~NativeShortCostsProbe(){if(impl_&&impl_->lifetime.patchAttempted){impl_->active.store(false);impl_.release();}else if(impl_&&impl_->ready)CloseHandle(impl_->ready);}
bool NativeShortCostsProbe::BindEngineThread(DWORD thread)noexcept{auto& s=*impl_;if(!s.engine||!thread||GetCurrentThreadId()!=thread||s.attempted||(s.thread&&s.thread!=thread))return false;s.thread=thread;return true;}
bool NativeShortCostsProbe::Install()noexcept{auto& s=*impl_;if(!s.opted)return false;if(s.enabled)return s.thread==GetCurrentThreadId();if(s.attempted||!s.thread||s.thread!=GetCurrentThreadId()||!s.engine||!s.module||s.calls.load())return false;s.attempted=true;
 try{s.stage="cold_install_preflight";Need(s.Approved(),Code::WrongBuild);Need(!s.Character());Need(!s.Conflict(),Code::Conflict);s.Pins(true);s.Global();for(const auto* name:HookNames)Need(MmHookExists(s.module,name)==AURIE_OBJECT_NOT_FOUND,Code::Conflict);s.ready=CreateEventW(nullptr,TRUE,FALSE,nullptr);Need(s.ready);void* expected=nullptr;Need(Owner.compare_exchange_strong(expected,&s),Code::Conflict);s.installer.store(s.thread);s.retained.store(true);s.lifetime.patchAttempted=true;
  // From here, Aurie/kernel/crypto ONLY: no GameMaker call before both
  // forwarding trampolines are published. Root's unload veto already holds.
  auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));for(unsigned i=0;i<2;++i){void* trampoline=nullptr;const auto replacement=i?reinterpret_cast<void*>(Impl::Find):reinterpret_cast<void*>(Impl::Get);const auto status=MmCreateHook(s.module,HookNames[i],base+Rva(s.HookPin(i),s.steam),replacement,&trampoline);if(!trampoline)trampoline=MmGetHookTrampoline(s.module,HookNames[i]);s.Publish(i,trampoline);if(AurieSuccess(MmHookExists(s.module,HookNames[i])))s.lifetime.installed|=1u<<i;Need(AurieSuccess(status)&&(s.lifetime.installed&(1u<<i))&&(s.lifetime.published&(1u<<i))&&trampoline==MmGetHookTrampoline(s.module,HookNames[i]));Need(!Hash(base,s.HookPin(i),s.steam),Code::WrongBuild);Need(Memory(base+Rva(s.HookPin(i),s.steam),s.leaves[i].size(),true)&&Memory(trampoline,s.trampolines[i].size(),true));std::memcpy(s.leaves[i].data(),base+Rva(s.HookPin(i),s.steam),s.leaves[i].size());std::memcpy(s.trampolines[i].data(),trampoline,s.trampolines[i].size());}
  Need(s.Owns(),Code::WrongBuild);s.enabled=true;SetEvent(s.ready);s.installer.store(0);s.stage="installed_forward_only";return true;
 }catch(...){s.enabled=false;if(s.lifetime.patchAttempted){for(unsigned i=0;i<2;++i)if(!s.originals[i].load())s.Publish(i,MmGetHookTrampoline(s.module,HookNames[i]));SetEvent(s.ready);s.installer.store(0);s.stage="partial_install_restart_required";}else{void* own=&s;Owner.compare_exchange_strong(own,nullptr);s.stage="install_rejected";}return false;}}
Result NativeShortCostsProbe::Probe()noexcept{Result out;auto& s=*impl_;out.stage=s.stage;if(!s.opted)return out;out.code=Code::Pending;if(!s.thread||s.thread!=GetCurrentThreadId()){out.code=Code::WrongThread;return out;}if(s.active.load()){out.code=Code::Reentrant;return out;}if(s.probed||!s.enabled||!s.lifetime.CanProbe()){out.code=Code::Unsupported;return out;}s.probed=true;
 try{out.stage="live_preflight";Need(s.Approved(),Code::WrongBuild);Need(s.Character());Need(!s.Conflict(),Code::Conflict);Need(s.Owns(),Code::WrongBuild);s.Pins(false);Need(s.calls.load()==0,Code::Reentrant);auto& engine=*s.engine;auto* global=s.Global();const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));const unsigned metadata[2]{s.steam?0x35e4798u:0x35e8fd8u,s.steam?0x35cc488u:0x35d0d58u};std::array<int,2> fields{};std::array<RValue,2> actual;std::array<Image,2> before;
  for(unsigned i=0;i<2;++i){Need(Flag(engine.CallBuiltin("variable_global_exists",{RValue(Fields[i])})));actual[i]=engine.CallBuiltin("variable_global_get",{RValue(Fields[i])});before[i]=Snapshot(engine,actual[i]);Need(Memory(base+metadata[i],sizeof(int)));std::memcpy(&fields[i],base+metadata[i],sizeof(int));Need(fields[i]>=0);int slot=-1;RValue object(global);Need(AurieSuccess(engine.GetVariableSlot(object,Fields[i],slot))&&slot==fields[i]);}Need(fields[0]!=fields[1]&&before[0].array!=before[1].array);
  out.stage="owned_numeric_arrays";std::array<RValue,2> owned;std::array<Image,2> ownedBefore;for(unsigned i=0;i<2;++i){owned[i]=engine.CallBuiltin("array_create",{RValue(30.0),RValue(0.0)});auto view=Snapshot(engine,owned[i]);Need(view.array!=before[0].array&&view.array!=before[1].array);if(i==0){RValue* cell=nullptr;Need(AurieSuccess(engine.GetArrayEntry(owned[i],0,cell))&&Memory(cell,sizeof(*cell)));*cell=RValue(42.0);}ownedBefore[i]=Snapshot(engine,owned[i]);}Need(ownedBefore[0].array!=ownedBefore[1].array);
  s.scope={reinterpret_cast<std::uintptr_t>(global),{reinterpret_cast<std::uintptr_t>(base+(s.steam?0x18d2b5f:0x18d2edf)),reinterpret_cast<std::uintptr_t>(base+(s.steam?0x18d2b85:0x18d2f05))},reinterpret_cast<std::uintptr_t>(base+(s.steam?0x237a432:0x237ca82)),s.thread,{fields[0],fields[1]},1,true};s.owned[0]=&owned[0];s.owned[1]=&owned[1];s.reads=s.writes=s.readMask=s.writeMask=0;s.scopeFault=false;
  {struct ScopeEnd{Impl& s;explicit ScopeEnd(Impl& p):s(p){s.active.store(true,std::memory_order_release);}~ScopeEnd(){s.active.store(false,std::memory_order_release);s.scope.active=false;s.scope.depth=0;s.owned[0]=s.owned[1]=nullptr;}}lease{s};out.stage="native_short_costs_reset";RValue result;++out.originalCalls;const auto status=engine.CallGameScriptEx(result,Scripts[0].name,global,global,{RValue(0.0)});Need(AurieSuccess(status),Code::NativeCallFailed);Need(result.m_Kind==VALUE_UNDEFINED,Code::ScopeFault);}
  Need(!s.scopeFault&&s.reads==2&&s.writes==1&&s.readMask==3&&s.writeMask==1,Code::ScopeFault);out.stage="owned_write_and_alias_readback";const auto costs=Snapshot(engine,owned[0]),shorts=Snapshot(engine,owned[1]);Need(costs.array!=before[0].array&&costs.array!=before[1].array&&shorts.array!=before[0].array&&shorts.array!=before[1].array&&costs.array!=shorts.array,Code::ScopeFault);auto expected=ownedBefore[0];expected.array=costs.array;expected.cells[0]={0,VALUE_REAL};Need(costs==expected&&shorts==ownedBefore[1],Code::ScopeFault);out.ownedWriteMatched=true;
  out.stage="real_native_arrays_unchanged";for(unsigned i=0;i<2;++i){auto now=engine.CallBuiltin("variable_global_get",{RValue(Fields[i])});Need(Snapshot(engine,now)==before[i]&&Snapshot(engine,actual[i])==before[i],Code::PrivateChanged);}Need(s.Approved()&&s.Character()&&!s.Conflict()&&s.Owns()&&s.Global()==global,Code::ScopeFault);out.originalArraysUnchanged=true;out.code=Code::Completed;out.stage="complete";
 }catch(const Failure& failure){out.code=failure.code;}catch(...){out.code=Code::NativeCallFailed;}
 out.scopeClosed=!s.active.load();out.readRedirects=s.reads;out.writeRedirects=s.writes;out.readMask=s.readMask;out.writeMask=s.writeMask;return out;}
bool NativeShortCostsProbe::CanShutdown()const noexcept{return !impl_->retained.load()&&!impl_->calls.load();}
const char* Name(Code code)noexcept{switch(code){
#define C(n) case Code::n:return #n
 C(Disabled);C(Pending);C(Completed);C(WrongThread);C(WrongBuild);C(Conflict);C(Unsupported);C(Reentrant);C(ScopeFault);C(NativeCallFailed);C(PrivateChanged);
#undef C
 }return "Unsupported";}
}
