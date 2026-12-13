#include "native-guest-company-delete.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <bcrypt.h>
#include <intrin.h>

namespace stonks::guestcompany {
using namespace YYTK;using namespace Aurie;
namespace {
constexpr std::array<const char*,4> HookNames{"StonksMP.GuestCompany.Delete","StonksMP.GuestCompany.Bankruptcy","StonksMP.GuestCompany.Merger","StonksMP.GuestCompany.Split"};
constexpr char RoundName[]="StonksMP.GuestCompany.ForcedSale";
std::atomic<void*> Active{nullptr};
void Need(bool yes){if(!yes)throw 1;}
bool Memory(const void* p,std::size_t n){auto at=reinterpret_cast<std::uintptr_t>(p);if(!at||n>UINTPTR_MAX-at)return false;const auto end=at+n;
 while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
  const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>at||m.RegionSize>UINTPTR_MAX-base||base+m.RegionSize<=at)return false;at=std::min(end,base+m.RegionSize);}return true;
}
bool Named(const char* p,const detail::Boundary& pin){const auto full=std::strlen(pin.name)+1,shortSize=std::strlen(pin.shortName)+1;
 return (Memory(p,full)&&!std::memcmp(p,pin.name,full))||(Memory(p,shortSize)&&!std::memcmp(p,pin.shortName,shortSize));
}
__declspec(noinline) RValue& Hook(CInstance* s,CInstance* o,RValue& r,int n,RValue** a){return NativeGuestCompanyDelete::Delete(s,o,r,n,a,_ReturnAddress());}
__declspec(noinline) RValue& BankruptcyHook(CInstance* s,CInstance* o,RValue& r,int n,RValue** a){return NativeGuestCompanyDelete::Bankruptcy(s,o,r,n,a,_ReturnAddress());}
__declspec(noinline) RValue& SplitHook(CInstance* s,CInstance* o,RValue& r,int n,RValue** a){return NativeGuestCompanyDelete::Split(s,o,r,n,a,_ReturnAddress());}
__declspec(noinline) RValue& MergerHook(CInstance* s,CInstance* o,RValue& r,int n,RValue** a){return NativeGuestCompanyDelete::Merger(s,o,r,n,a,_ReturnAddress());}
}
struct NativeGuestCompanyDelete::Impl {
 YYTKInterface* engine;AurieModule* module;bool steam;Callbacks callbacks;DWORD thread=0;
 TRoutine round=nullptr;
 const void* forcedSaleReturn=nullptr;
 bool attempted=false,installed=false,enabled=false;std::array<PFUNC_YYGMLScript,4> originals{};
 std::atomic<unsigned> calls{0};
 Impl(YYTKInterface* e,AurieModule* m,bool s,Callbacks c):engine(e),module(m),steam(s),callbacks(std::move(c)){}
};
NativeGuestCompanyDelete::NativeGuestCompanyDelete(YYTKInterface* e,AurieModule* m,bool s,Callbacks c):impl_(std::make_unique<Impl>(e,m,s,std::move(c))){}
NativeGuestCompanyDelete::~NativeGuestCompanyDelete(){if(impl_->installed){impl_->enabled=false;impl_->callbacks={};impl_.release();}}
bool NativeGuestCompanyDelete::Install(DWORD thread)noexcept{auto& s=*impl_;if(s.enabled)return thread==s.thread&&GetCurrentThreadId()==thread;
 if(s.attempted||!thread||GetCurrentThreadId()!=thread||!s.engine||!s.module||!s.callbacks.guestDay||!s.callbacks.owner||!s.callbacks.fault)return false;s.attempted=true;s.thread=thread;
 try{
  auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
  // Validate all four entire original bodies and their automatic native callers
  // before installing any detour. All pins are compiled, never peer DATA.
  for(const auto operation:{Operation::Delete,Operation::Bankruptcy,Operation::Merger,Operation::Split}){
   const auto pin=detail::Pin(s.steam,operation);auto* entry=base+pin.entry;MEMORY_BASIC_INFORMATION m{};
   Need(Memory(entry,pin.size)&&VirtualQuery(entry,&m,sizeof(m))&&m.Type==MEM_IMAGE&&m.AllocationBase==base);
   std::array<unsigned char,32> hash{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,entry,pin.size,hash.data(),32)>=0);
   constexpr char digits[]="0123456789abcdef";for(unsigned i=0;i<32;++i)Need(pin.hash[2*i]==digits[hash[i]>>4]&&pin.hash[2*i+1]==digits[hash[i]&15]);
   void* raw=nullptr;Need(AurieSuccess(s.engine->GetNamedRoutinePointer(pin.name,&raw))&&Memory(raw,sizeof(CScript)));
   const auto* script=static_cast<CScript*>(raw);Need(Named(script->m_Name,pin)&&Memory(script->m_Functions,sizeof(YYGMLFuncs))&&Named(script->m_Functions->m_Name,pin)&&reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction)==entry);
   for(const auto caller:pin.calls)if(caller){Need(Memory(base+caller,5)&&base[caller]==0xe8);std::int32_t offset=0;std::memcpy(&offset,base+caller+1,4);Need(base+caller+5+offset==entry);}
   Need(MmHookExists(s.module,HookNames[static_cast<unsigned>(operation)])==AURIE_OBJECT_NOT_FOUND);
  }
  // Its entire automatic caller proves the literal undefined default and the
  // separate native global issuer selection; a matching CALL opcode alone
  // would not qualify the argument contract.
  {const auto pin=detail::BankruptcyCaller(s.steam);auto* entry=base+pin.entry;MEMORY_BASIC_INFORMATION m{};
   Need(Memory(entry,pin.size)&&VirtualQuery(entry,&m,sizeof(m))&&m.Type==MEM_IMAGE&&m.AllocationBase==base);
   std::array<unsigned char,32> hash{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,entry,pin.size,hash.data(),32)>=0);
   constexpr char digits[]="0123456789abcdef";for(unsigned i=0;i<32;++i)Need(pin.hash[2*i]==digits[hash[i]>>4]&&pin.hash[2*i+1]==digits[hash[i]&15]);
  }
  // Other_10 rounds the desired quantity before comparing it with the
  // actual holding. The next two round calls are for inventory, not debt.
  const auto* sale=base+(s.steam?0x1d3d468:0x1d3d7e8);
  Need(Memory(sale,5)&&sale[0]==0xe8);
  std::int32_t rel=0;std::memcpy(&rel,sale+1,4);
  Need(sale+5+rel==base+(s.steam?0x23770a0:0x23796f0));
  s.forcedSaleReturn=sale+5;
  void* round=nullptr;MEMORY_BASIC_INFORMATION image{};
  Need(AurieSuccess(s.engine->GetNamedRoutinePointer("round",&round))&&Memory(round,1)
      &&VirtualQuery(round,&image,sizeof(image))&&image.Type==MEM_IMAGE&&image.AllocationBase==base
      &&MmHookExists(s.module,RoundName)==AURIE_OBJECT_NOT_FOUND);
  void* empty=nullptr;Need(Active.compare_exchange_strong(empty,&s));
  const std::array<void*,4> hooks{reinterpret_cast<void*>(Hook),reinterpret_cast<void*>(BankruptcyHook),reinterpret_cast<void*>(MergerHook),reinterpret_cast<void*>(SplitHook)};
  for(unsigned i=0;i<hooks.size();++i){const auto pin=detail::Pin(s.steam,static_cast<Operation>(i));auto* entry=base+pin.entry;void* trampoline=nullptr;
   const auto status=MmCreateHook(s.module,HookNames[i],entry,hooks[i],&trampoline);
   const bool installed=AurieSuccess(status)||AurieSuccess(MmHookExists(s.module,HookNames[i]));s.installed=s.installed||installed;
   if(!trampoline&&installed)trampoline=MmGetHookTrampoline(s.module,HookNames[i]);
   if(Memory(trampoline,1))s.originals[i]=reinterpret_cast<PFUNC_YYGMLScript>(trampoline);
   Need(AurieSuccess(status)&&installed&&s.originals[i]&&trampoline==MmGetHookTrampoline(s.module,HookNames[i])&&trampoline!=entry&&trampoline!=hooks[i]);
  }
  void* trampoline=nullptr;
  const auto status=MmCreateHook(s.module,RoundName,round,reinterpret_cast<void*>(RoundShareCount),&trampoline);
  if(!trampoline)trampoline=MmGetHookTrampoline(s.module,RoundName);
  if(Memory(trampoline,1))s.round=reinterpret_cast<TRoutine>(trampoline);
  Need(AurieSuccess(status)&&s.round&&trampoline!=round&&trampoline==MmGetHookTrampoline(s.module,RoundName));
  s.enabled=true;return true;
 }catch(...){s.enabled=false;if(!s.installed){void* own=&s;Active.compare_exchange_strong(own,nullptr);}return false;}
}
void NativeGuestCompanyDelete::RoundShareCount(RValue& result,CInstance* self,CInstance* other,int count,RValue* args){
 auto* s=static_cast<Impl*>(Active.load());
 if(!s||!s->round)std::terminate();
 s->round(result,self,other,count,args);
 if(count!=1||!args||args->m_Kind!=VALUE_REAL||!(args->m_Real>0&&args->m_Real<=0.5)
    ||result.m_Kind!=VALUE_REAL||result.m_Real!=0||GetCurrentThreadId()!=s->thread||!s->enabled)return;
 try{
  if(!s->callbacks.guestDay()||!s->callbacks.owner(self))return;
  // The builtin's direct caller is GameMaker's common dispatcher. Only
  // inspect a short stack for a positive fraction rounded down to zero.
  void* frames[5]{};
  const auto n=CaptureStackBackTrace(0,5,frames,nullptr);
  if(std::find(frames,frames+n,s->forcedSaleReturn)!=frames+n)result=RValue(1.0);
 }catch(...){/* Keep native rounding when the character cannot be verified. */}
}
RValue& NativeGuestCompanyDelete::Delete(CInstance* self,CInstance* other,RValue& result,int count,RValue** args,void* caller){return Dispatch(Operation::Delete,self,other,result,count,args,caller);}
RValue& NativeGuestCompanyDelete::Bankruptcy(CInstance* self,CInstance* other,RValue& result,int count,RValue** args,void* caller){return Dispatch(Operation::Bankruptcy,self,other,result,count,args,caller);}
RValue& NativeGuestCompanyDelete::Split(CInstance* self,CInstance* other,RValue& result,int count,RValue** args,void* caller){return Dispatch(Operation::Split,self,other,result,count,args,caller);}
RValue& NativeGuestCompanyDelete::Merger(CInstance* self,CInstance* other,RValue& result,int count,RValue** args,void* caller){return Dispatch(Operation::Merger,self,other,result,count,args,caller);}
RValue& NativeGuestCompanyDelete::Dispatch(Operation operation,CInstance* self,CInstance* other,RValue& result,int count,RValue** args,void* caller){auto* s=static_cast<Impl*>(Active.load());const auto index=static_cast<unsigned>(operation);if(!s||!s->originals[index])std::terminate();const auto original=s->originals[index];
 struct Lease{Impl& s;Lease(Impl& v):s(v){++s.calls;}~Lease(){--s.calls;}}lease{*s};
 if(!s->enabled||GetCurrentThreadId()!=s->thread)return original(self,other,result,count,args);
 bool scoped=false;try{scoped=s->callbacks.guestDay();}catch(...){std::terminate();}if(operation==Operation::Split){
  // Only the world worker rolls splits. A speculative local split also
  // changes private basis and shorts, which a price refresh cannot undo.
  if(!scoped){
   bool defer=false;
   const auto address=reinterpret_cast<std::uintptr_t>(caller),base=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
   if(s->callbacks.deferReverseSplit&&address>=base&&detail::KnownCaller(s->steam,operation,address-base)
       &&count==4&&Memory(args,4*sizeof(*args))){
    const auto number=[](const RValue* v){
     return Memory(v,sizeof(RValue))&&(v->m_Kind==VALUE_REAL||v->m_Kind==VALUE_INT32||v->m_Kind==VALUE_INT64);
    };
    // The two pinned daily calls pass issuer, direction, factor, then options.
    if(number(args[0])&&number(args[1])&&number(args[2])){
     const auto slot=args[0]->ToDouble(),factor=args[2]->ToDouble();
     if(detail::ReverseSplit(count,slot,args[1]->ToDouble(),factor))
      defer=s->callbacks.deferReverseSplit(self,static_cast<unsigned>(slot),static_cast<unsigned>(factor));
    }
   }
   if(!defer)return original(self,other,result,count,args);
  }
  result=RValue();return result;
 }
 if(!scoped){
  bool observe=false;const auto address=reinterpret_cast<std::uintptr_t>(caller),base=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
  const auto observer=[&](bool returned,const RValue* output){
   if(operation==Operation::Merger)return s->callbacks.hostMerge&&s->callbacks.hostMerge(self,other,count,args,address-base,returned,output);
   return operation==Operation::Delete&&s->callbacks.hostDelete&&s->callbacks.hostDelete(self,other,count,args,address-base,returned);
  };
  const auto expected=operation==Operation::Merger?3:5;
  if(operation!=Operation::Bankruptcy&&address>=base&&count==expected&&Memory(args,expected*sizeof(*args))){
   bool readable=true;for(int i=0;i<expected;++i)readable=readable&&Memory(args[i],sizeof(RValue));
   if(readable)try{observe=observer(false,nullptr);}catch(...){observe=false;}
  }
  // An observer cannot override/replace the original or alter its result. A
  // throwing original has no normal-return notification and no stored fact.
  auto& out=original(self,other,result,count,args);
  if(observe)try{observer(true,&out);}catch(...){}
  return out;
 }
 const auto address=reinterpret_cast<std::uintptr_t>(caller),base=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
 const bool known=address>=base&&detail::KnownCaller(s->steam,operation,address-base);
 bool owner=false,arguments=false;int firstKind=-1;unsigned slot=0;try{
  const auto expectedCount=operation==Operation::Delete?5:operation==Operation::Merger?3:1;
  owner=self&&other==self&&s->callbacks.owner(self);if(count==expectedCount&&Memory(args,expectedCount*sizeof(*args))){bool readable=true;for(int i=0;i<expectedCount;++i)readable=readable&&Memory(args[i],sizeof(RValue));
   if(readable)firstKind=static_cast<int>(args[0]->m_Kind);
   if(readable&&operation==Operation::Bankruptcy)arguments=detail::BankruptcyDefault(count,args[0]->m_Kind==VALUE_UNDEFINED);
   else if(readable&&operation==Operation::Merger){
    const auto numeric=[](const RValue& v){return v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64;};
    arguments=numeric(*args[0])&&numeric(*args[1])&&detail::MergerSlots(count,args[0]->ToDouble(),args[1]->ToDouble());
   }else if(readable&&(args[0]->m_Kind==VALUE_REAL||args[0]->m_Kind==VALUE_INT32||args[0]->m_Kind==VALUE_INT64)){
    const auto value=args[0]->ToDouble();arguments=detail::Slot(count,value);if(arguments)slot=static_cast<unsigned>(value);
   }}
 }catch(...){owner=false;}
 const auto decision=detail::Decide(true,true,known,owner,arguments);
 // The earlier bankruptcy boundary prevents
 // all its shared writes, offers, merger and private effects for guest RNG.
 // Host canonical dispositions still require their own retained delivery seam.
 // A merger normally returns a boolean. A suppressed speculative call does
 // not claim success; faults still fence the complete guest day.
 result=operation==Operation::Merger?RValue(false):RValue();
 try{if(decision==Decision::Fault){
   if(s->callbacks.faultDetails)s->callbacks.faultDetails({known,other==self,owner,arguments,count,firstKind,address>=base?address-base:0,operation});
   s->callbacks.fault();
  }else if(operation==Operation::Bankruptcy){if(s->callbacks.bankruptcySuppressed)s->callbacks.bankruptcySuppressed();}
  else if(operation==Operation::Delete&&s->callbacks.suppressed)s->callbacks.suppressed(slot);}
 catch(...){s->callbacks.fault();}
 return result;
}
bool NativeGuestCompanyDelete::Installed()const noexcept{return impl_->enabled;}
bool NativeGuestCompanyDelete::CanShutdown()const noexcept{return !impl_->installed&&!impl_->calls.load();}
}
