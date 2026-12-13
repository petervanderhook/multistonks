#include "native-global-average-probe.hpp"
#include "native-global-average-policy.hpp"
#include <array>
#include <atomic>
#include <bcrypt.h>
#include <cmath>
#include <cstring>
#include <exception>
#include <intrin.h>
#include <limits>

namespace stonks::actorcontext {
namespace {
using namespace YYTK;using namespace Aurie;
#include "native-global-average-pins.inc"
constexpr const char* HookName="StonksMP.DetachedAverage.DirectMap";
constexpr const char* ScriptName="gml_Script_average_ac_price";
constexpr std::array<const char*,2> Fields{"company_rashod","company_ac_bought_number"};
std::atomic<void*> owner{nullptr};
struct Failure {Code code;};void Need(bool b,Code c=Code::Unsupported){if(!b)throw Failure{c};}
bool Memory(const void* p,std::size_t n,bool executable=false)noexcept {
 auto at=reinterpret_cast<std::uintptr_t>(p);if(!at||n>std::numeric_limits<std::uintptr_t>::max()-at)return false;const auto end=at+n;
 while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
  const auto prot=m.Protect&255;const bool exec=prot==PAGE_EXECUTE_READ||prot==PAGE_EXECUTE_READWRITE||prot==PAGE_EXECUTE_WRITECOPY;
  if(executable?!exec:!(exec||prot==PAGE_READONLY||prot==PAGE_READWRITE||prot==PAGE_WRITECOPY))return false;
  const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(m.RegionSize>std::numeric_limits<std::uintptr_t>::max()-base||base+m.RegionSize<=at)return false;at=base+m.RegionSize;}return true;
}
bool Hash(const void* ptr,unsigned size,const char* expected){std::array<unsigned char,32> out{};if(!Memory(ptr,size,true)||BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<void*>(ptr)),size,out.data(),32)<0)return false;
 constexpr char h[]="0123456789abcdef";for(unsigned i=0;i<32;++i)if(expected[2*i]!=h[out[i]>>4]||expected[2*i+1]!=h[out[i]&15])return false;return true;}
unsigned Rva(const Pin& p,bool steam){return steam?p.steam:p.gog;}
bool PinMatches(const unsigned char* base,const Pin& pin,bool steam){auto* at=base+Rva(pin,steam);MEMORY_BASIC_INFORMATION m{};return VirtualQuery(at,&m,sizeof(m))&&m.Type==MEM_IMAGE&&m.AllocationBase==base&&Hash(at,pin.length,steam?pin.steamHash:pin.gogHash);}
bool ExactName(const char* s,const char* expected){const auto n=std::strlen(expected);return Memory(s,n+1)&&!s[n]&&!std::memcmp(s,expected,n);}
bool Numeric(const RValue& v){if(v.m_Kind!=VALUE_REAL&&v.m_Kind!=VALUE_INT32&&v.m_Kind!=VALUE_INT64)return false;
 if(v.m_Kind==VALUE_INT64&&(v.m_i64<-(1LL<<53)||v.m_i64>(1LL<<53)))return false;return std::isfinite(v.ToDouble());}
struct Cell {std::uint64_t payload=0;RValueType kind=VALUE_UNDEFINED;bool operator==(const Cell&)const=default;};
struct Image {void* array=nullptr;std::array<Cell,30> cells{};bool operator==(const Image&)const=default;};
Image Snapshot(YYTKInterface& e,RValue& value){std::size_t count=0;Need(value.m_Kind==VALUE_ARRAY&&AurieSuccess(e.GetArraySize(value,count))&&count==30);Image out;out.array=value.m_Pointer;
 for(std::size_t i=0;i<count;++i){RValue* c=nullptr;Need(AurieSuccess(e.GetArrayEntry(value,i,c))&&Memory(c,sizeof(*c))&&Numeric(*c));out.cells[i].kind=c->m_Kind;std::memcpy(&out.cells[i].payload,c,8);}return out;}
bool Flag(const RValue& v){Need(v.m_Kind==VALUE_BOOL||v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);const auto n=v.ToDouble();Need(n==0||n==1);return n==1;}
}
struct NativeGlobalAverageProbe::Impl {
 using Find=YYTK::RValue*(*)(YYTK::YYObjectBase*,int);
 YYTK::YYTKInterface* engine=nullptr;Aurie::AurieModule* module=nullptr;bool steam=false,opted=false,attempted=false,probed=false;
 Callbacks callbacks;DWORD thread=0;std::atomic<DWORD> installer{0};std::atomic<unsigned> calls{0};
 std::atomic<Find> original{nullptr};HANDLE ready=nullptr;std::atomic<bool> active{false},retained{false};detail::Lifetime lifetime;
 detail::ReadScope scope;YYTK::RValue* owned[2]{nullptr,nullptr};unsigned redirected=0,mask=0;bool scopeFault=false;const char* stage="disabled";
 std::array<unsigned char,16> installedLeaf{};std::array<unsigned char,32> installedTrampoline{};
 bool OwnsInstalledHook()const noexcept{
  const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
  const auto fn=original.load(std::memory_order_acquire);const auto* leaf=base+Rva(FindPin,steam);
  return lifetime.CanProbe()&&Aurie::MmHookExists(module,HookName)==Aurie::AURIE_SUCCESS
   &&reinterpret_cast<void*>(fn)==Aurie::MmGetHookTrampoline(module,HookName)
   &&Memory(leaf,installedLeaf.size(),true)&&Memory(reinterpret_cast<const void*>(fn),installedTrampoline.size(),true)
   &&!std::memcmp(leaf,installedLeaf.data(),installedLeaf.size())
   &&!std::memcmp(reinterpret_cast<const void*>(fn),installedTrampoline.data(),installedTrampoline.size());
 }
 __declspec(noinline) static YYTK::RValue* Dispatch(YYTK::YYObjectBase* actual,int field){
  const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress());auto* s=static_cast<Impl*>(owner.load(std::memory_order_acquire));if(!s)std::terminate();
  struct Call {Impl& s;explicit Call(Impl& v):s(v){s.calls.fetch_add(1);}~Call(){s.calls.fetch_sub(1);}}call{*s};
  auto original=s->original.load(std::memory_order_acquire);if(!original){
   // MmCreateHook may patch before returning its output. Foreign threads wait
   // until the original is published; they never see a null forwarding target.
   // The installer calls only Aurie/kernel/crypto, never GameMaker: same-thread
   // entry here violates that cold-install contract and must never skip lookup.
   if(GetCurrentThreadId()==s->installer.load()||WaitForSingleObject(s->ready,INFINITE)!=WAIT_OBJECT_0)std::terminate();
   original=s->original.load(std::memory_order_acquire);if(!original)std::terminate();
  }
  if(GetCurrentThreadId()==s->thread&&s->active.load(std::memory_order_acquire)){
   const auto selected=detail::Select(s->scope,reinterpret_cast<std::uintptr_t>(actual),caller,GetCurrentThreadId(),field);
   if(selected>=0){auto* result=s->owned[selected];if(!result)std::terminate();++s->redirected;s->mask|=1u<<static_cast<unsigned>(selected);return result;}
   // Only the exact two desired reads may enter on this invocation's native
   // ARRAY caller. Foreign owner/field cannot be silently treated as proof.
   if(caller==s->scope.caller)s->scopeFault=true;
  }
  return original(actual,field);
 }
 bool Approved(){return callbacks.nativeBuildApproved&&callbacks.nativeBuildApproved();}
 bool Character(){return callbacks.nativeCharacterReady&&callbacks.nativeCharacterReady();}
 void Pins(bool includeFind){const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));Need(base,Code::WrongBuild);
  for(const auto* p:{&AveragePin,&ArrayPin,&CommonPin,&CopyPin})Need(PinMatches(base,*p,steam),Code::WrongBuild);if(includeFind)Need(PinMatches(base,FindPin,steam),Code::WrongBuild);
 }
 PFUNC_YYGMLScript Script(){void* p=nullptr;Need(AurieSuccess(engine->GetNamedRoutinePointer(ScriptName,&p)),Code::WrongBuild);const auto* s=static_cast<const CScript*>(p);
  Need(Memory(s,sizeof(*s))&&Memory(s->m_Functions,sizeof(*s->m_Functions))&&ExactName(s->m_Name,ScriptName)&&ExactName(s->m_Functions->m_Name,ScriptName),Code::WrongBuild);
  const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));Need(reinterpret_cast<const void*>(s->m_Functions->m_ScriptFunction)==base+Rva(AveragePin,steam),Code::WrongBuild);return s->m_Functions->m_ScriptFunction;}
};
NativeGlobalAverageProbe::NativeGlobalAverageProbe(YYTK::YYTKInterface* e,Aurie::AurieModule* m,bool steam,Callbacks cb,bool opted):impl_(std::make_unique<Impl>()){
 impl_->engine=e;impl_->module=m;impl_->steam=steam;impl_->callbacks=std::move(cb);impl_->opted=opted;
}
NativeGlobalAverageProbe::~NativeGlobalAverageProbe(){if(impl_&&impl_->lifetime.patchAttempted){impl_->active.store(false);impl_.release();}else if(impl_&&impl_->ready)CloseHandle(impl_->ready);}
bool NativeGlobalAverageProbe::BindEngineThread(DWORD thread)noexcept {auto& s=*impl_;if(!s.engine||!thread||thread!=GetCurrentThreadId()||s.attempted||(s.thread&&s.thread!=thread))return false;s.thread=thread;return true;}
bool NativeGlobalAverageProbe::Install()noexcept {auto& s=*impl_;if(!s.opted)return false;if(s.lifetime.CanProbe())return s.thread==GetCurrentThreadId();
 if(s.attempted||!s.thread||s.thread!=GetCurrentThreadId()||!s.engine||!s.module||s.calls.load())return false;s.attempted=true;s.stage="cold_install_preflight";
 try{Need(s.Approved(),Code::WrongBuild);Need(!s.Character());s.Pins(true);s.Script();Need(Aurie::MmHookExists(s.module,HookName)==Aurie::AURIE_OBJECT_NOT_FOUND);
  s.ready=CreateEventW(nullptr,TRUE,FALSE,nullptr);Need(s.ready);void* expected=nullptr;Need(owner.compare_exchange_strong(expected,&s));s.installer.store(s.thread);
  // Root must retain this module and YYTK using its existing restart-only
  // lifetime protection. From BEFORE the patch attempt CanShutdown is false,
  // including failures; no detach/free of callbacks or rendezvous is allowed.
  s.retained.store(true);s.lifetime.patchAttempted=true;const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));void* trampoline=nullptr;
  const auto status=Aurie::MmCreateHook(s.module,HookName,const_cast<unsigned char*>(base)+Rva(FindPin,s.steam),reinterpret_cast<void*>(Impl::Dispatch),&trampoline);
  if(!trampoline)trampoline=Aurie::MmGetHookTrampoline(s.module,HookName);
  if(Memory(trampoline,1,true)&&trampoline!=base+Rva(FindPin,s.steam)&&trampoline!=reinterpret_cast<void*>(Impl::Dispatch)){
   s.original.store(reinterpret_cast<Impl::Find>(trampoline),std::memory_order_release);s.lifetime.originalPublished=true;SetEvent(s.ready);
  }
  Need(Aurie::AurieSuccess(status)&&Aurie::MmHookExists(s.module,HookName)==Aurie::AURIE_SUCCESS&&s.lifetime.originalPublished&&trampoline==Aurie::MmGetHookTrampoline(s.module,HookName));
  Need(Memory(base+Rva(FindPin,s.steam),s.installedLeaf.size(),true)&&Memory(trampoline,s.installedTrampoline.size(),true));
  Need(!PinMatches(base,FindPin,s.steam),Code::WrongBuild);
  std::memcpy(s.installedLeaf.data(),base+Rva(FindPin,s.steam),s.installedLeaf.size());
  std::memcpy(s.installedTrampoline.data(),trampoline,s.installedTrampoline.size());
  s.lifetime.installed=true;Need(s.OwnsInstalledHook());s.installer.store(0);s.stage="installed_forward_only";return true;
 }catch(...){s.stage=s.lifetime.patchAttempted?"install_failed_restart_required":"install_rejected";
  if(s.lifetime.patchAttempted){
   // Recover forwarding even if validation after MmCreateHook failed. No
   // already-entered thread remains blocked after this method returns.
   if(!s.original.load()){auto* recovered=Aurie::MmGetHookTrampoline(s.module,HookName);const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
    if(Memory(recovered,1,true)&&recovered!=base+Rva(FindPin,s.steam)&&recovered!=reinterpret_cast<void*>(Impl::Dispatch)){s.original.store(reinterpret_cast<Impl::Find>(recovered),std::memory_order_release);s.lifetime.originalPublished=true;}}
   SetEvent(s.ready);s.installer.store(0);
  }else{void* own=&s;owner.compare_exchange_strong(own,nullptr);}return false;}
}
Result NativeGlobalAverageProbe::Probe()noexcept {Result out;auto& s=*impl_;out.stage=s.stage;if(!s.opted)return out;out.code=Code::Pending;
 if(!s.thread||s.thread!=GetCurrentThreadId()){out.code=Code::WrongThread;return out;}if(s.active.load()){out.code=Code::Reentrant;return out;}if(s.probed||!s.lifetime.CanProbe()){out.code=Code::Unsupported;return out;}
 s.probed=true;
 try{out.stage="live_preflight";Need(s.Approved(),Code::WrongBuild);Need(s.Character());Need(s.OwnsInstalledHook(),Code::WrongBuild);s.Pins(false);s.Script();Need(s.calls.load()==0,Code::Reentrant);
  auto& e=*s.engine;YYTK::CInstance* global=nullptr;Need(Aurie::AurieSuccess(e.GetGlobalInstance(&global))&&Memory(global,sizeof(void*)));const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
  void* singleton=nullptr;const auto* location=base+(s.steam?0x3630e50:0x3634ca0);Need(Memory(location,sizeof(singleton)));std::memcpy(&singleton,location,sizeof(singleton));Need(singleton==global);
  const std::array<unsigned,2> ids=s.steam?std::array<unsigned,2>{0x3562ce0,0x3562a20}:std::array<unsigned,2>{0x3566980,0x3566710};std::array<int,2> fields{};
  // Check existence BEFORE SDK FindAllocSlot, so it cannot create a missing
  // actual global as a side effect. Name/metadata equality is independently pinned.
  std::array<YYTK::RValue,2> actual;std::array<Image,2> before;
  for(unsigned i=0;i<2;++i){Need(Flag(e.CallBuiltin("variable_global_exists",{YYTK::RValue(Fields[i])})));actual[i]=e.CallBuiltin("variable_global_get",{YYTK::RValue(Fields[i])});before[i]=Snapshot(e,actual[i]);
   Need(Memory(base+ids[i],sizeof(int)));std::memcpy(&fields[i],base+ids[i],sizeof(int));Need(fields[i]>=0);int slot=-1;YYTK::RValue object(global);Need(Aurie::AurieSuccess(e.GetVariableSlot(object,Fields[i],slot))&&slot==fields[i]);}
  Need(fields[0]!=fields[1]&&before[0].array!=before[1].array);out.stage="owned_arrays";
  std::array<YYTK::RValue,2> owned;
  for(unsigned i=0;i<2;++i){owned[i]=e.CallBuiltin("array_create",{YYTK::RValue(30.0),YYTK::RValue(0.0)});auto image=Snapshot(e,owned[i]);Need(image.array!=before[0].array&&image.array!=before[1].array);YYTK::RValue* cell=nullptr;Need(Aurie::AurieSuccess(e.GetArrayEntry(owned[i],0,cell))&&Memory(cell,sizeof(*cell)));*cell=YYTK::RValue(i?2.0:42.0);}
  Need(owned[0].m_Pointer!=owned[1].m_Pointer);
  s.scope={reinterpret_cast<std::uintptr_t>(global),reinterpret_cast<std::uintptr_t>(base+(s.steam?0x23795aa:0x237bbfa)),s.thread,{fields[0],fields[1]},1,true};s.owned[0]=&owned[0];s.owned[1]=&owned[1];s.redirected=0;s.mask=0;s.scopeFault=false;
  {struct Scope {Impl& s;explicit Scope(Impl& v):s(v){s.active.store(true,std::memory_order_release);}~Scope(){s.active.store(false,std::memory_order_release);s.scope.active=false;s.scope.depth=0;s.owned[0]=s.owned[1]=nullptr;}}lease{s};
   out.stage="native_average";YYTK::RValue result;++out.originalCalls;const auto status=e.CallGameScriptEx(result,ScriptName,global,global,{YYTK::RValue(0.0)});
   Need(Aurie::AurieSuccess(status),Code::NativeCallFailed);out.ownedResultMatched=result.m_Kind==YYTK::VALUE_REAL&&result.m_Real==21.0;Need(out.ownedResultMatched,Code::ScopeFault);
  }
  out.dispatchRestored=!s.active.load();out.pageProtectionRestored=true;out.redirectedCalls=s.redirected;out.redirectedFieldMask=s.mask;Need(!s.scopeFault&&s.redirected==2&&s.mask==3,Code::ScopeFault);
  out.stage="actual_arrays_readback";for(unsigned i=0;i<2;++i){auto after=e.CallBuiltin("variable_global_get",{YYTK::RValue(Fields[i])});Need(Snapshot(e,after)==before[i],Code::PrivateChanged);}
  Need(s.Approved()&&s.Character()&&s.OwnsInstalledHook(),Code::ScopeFault);out.originalArraysUnchanged=true;out.code=Code::Completed;out.stage="complete";
 }catch(const Failure& f){out.code=f.code;}catch(...){out.code=Code::NativeCallFailed;}
 out.dispatchRestored=!s.active.load();out.redirectedCalls=s.redirected;out.redirectedFieldMask=s.mask;
 // No VirtualProtect is performed by the probe. This legacy result field
 // describes absence of a temporary page-protection lease, not hook removal.
 out.pageProtectionRestored=true;return out;
}
bool NativeGlobalAverageProbe::CanShutdown()const noexcept{return !impl_->retained.load()&&!impl_->calls.load();}
const char* Name(Code c)noexcept {switch(c){
#define C(n) case Code::n:return #n
 C(Disabled);C(Pending);C(Completed);C(WrongThread);C(WrongBuild);C(Unsupported);C(Reentrant);C(ScopeFault);C(NativeCallFailed);C(PrivateChanged);
#undef C
 }return "Unsupported";}
}
