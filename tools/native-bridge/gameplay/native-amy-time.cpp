#include "native-amy-time.hpp"
#include <bcrypt.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <exception>
#include <limits>

namespace stonks::gameplay {
using namespace YYTK;using namespace Aurie;
namespace {
std::atomic<void*> activeState{nullptr};
constexpr const char* HookId="StonksMP.AmyTime.Osaka";
constexpr unsigned BodySize=0x142b;
constexpr std::array<unsigned char,32> Prologue{{0x48,0x8b,0xc4,0x48,0x89,0x58,0x10,0x4c,0x89,0x40,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0xa8,0x18,0xfe,0xff,0xff,0x48,0x81,0xec}};
bool Memory(const void* p,std::size_t n,bool executable=false){
    auto at=reinterpret_cast<std::uintptr_t>(p);if(!at||n>std::numeric_limits<std::uintptr_t>::max()-at)return false;
    const auto end=at+n;while(at<end){MEMORY_BASIC_INFORMATION m{};
        if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
        const auto a=m.Protect&255;if(executable?(a!=PAGE_EXECUTE_READ&&a!=PAGE_EXECUTE_READWRITE&&a!=PAGE_EXECUTE_WRITECOPY):
            (a!=PAGE_READONLY&&a!=PAGE_READWRITE&&a!=PAGE_WRITECOPY&&a!=PAGE_EXECUTE_READ&&a!=PAGE_EXECUTE_READWRITE&&a!=PAGE_EXECUTE_WRITECOPY))return false;
        const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>std::numeric_limits<std::uintptr_t>::max()-m.RegionSize||base+m.RegionSize<=at)return false;at=base+m.RegionSize;}
    return true;
}
bool Hash(void* entry,const char* expected){std::array<unsigned char,32> bytes{};
    if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,static_cast<PUCHAR>(entry),BodySize,bytes.data(),static_cast<ULONG>(bytes.size()))<0)return false;
    constexpr char h[]="0123456789abcdef";for(std::size_t i=0;i<bytes.size();++i)if(expected[i*2]!=h[bytes[i]>>4]||expected[i*2+1]!=h[bytes[i]&15])return false;return true;
}
bool Numeric(const RValue& v){return (v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64)&&std::isfinite(v.ToDouble());}
bool EqualNumber(const RValue& a,const RValue& b){if(a.m_Kind!=b.m_Kind)return false;
    if(a.m_Kind==VALUE_INT32)return a.m_i32==b.m_i32;if(a.m_Kind==VALUE_INT64)return a.m_i64==b.m_i64;
    return a.m_Kind==VALUE_REAL&&std::memcmp(&a.m_Real,&b.m_Real,sizeof(a.m_Real))==0;
}
double Number(const RValue& v){if(!Numeric(v))throw 1;return v.ToDouble();}
bool Truth(const RValue& v){if(v.m_Kind!=VALUE_BOOL&&!Numeric(v))throw 1;const auto n=v.ToDouble();if(n!=0&&n!=1)throw 1;return n==1;}
std::int64_t Identity(const RValue& v){if(v.m_Kind!=VALUE_REF&&!Numeric(v))throw 1;
    const auto n=v.ToInt64();if(n<0||n>std::numeric_limits<std::int32_t>::max()||(v.m_Kind!=VALUE_REF&&v.ToDouble()!=static_cast<double>(n)))throw 1;return n;
}
RValue& Osaka(CInstance* s,CInstance* o,RValue& r,int n,RValue** a){return NativeAmyTime::Dispatch(s,o,r,n,a);}
}
struct NativeAmyTime::Impl {
    YYTKInterface* engine=nullptr;AurieModule* module=nullptr;bool steam=false,attempted=false,installed=false,enabled=false;
    DWORD thread=0;std::int64_t controller=-1;Scope scope;void* entry=nullptr;PFUNC_YYGMLScript original=nullptr;
    std::atomic<unsigned> calls{0};std::atomic<std::uint64_t> forwarded{0},preserved{0},failures{0};const char* stage="uninstalled";
    RValue Global(const char* name){if(!Truth(engine->CallBuiltin("variable_global_exists",{RValue(name)})))throw 1;return engine->CallBuiltin("variable_global_get",{RValue(name)});}
    RValue Member(const RValue& instance,const char* name){if(!Truth(engine->CallBuiltin("variable_instance_exists",{instance,RValue(name)})))throw 1;return engine->CallBuiltin("variable_instance_get",{instance,RValue(name)});}
    RValue Control(std::int64_t expected){
        if(!scope||!scope()||Number(Global("stonks_mp_native_world_ready"))!=1)throw 1;
        auto object=engine->CallBuiltin("asset_get_index",{RValue("o_control")});Identity(object);
        if(Number(engine->CallBuiltin("instance_number",{object}))!=1)throw 1;
        auto actual=engine->CallBuiltin("instance_find",{object,RValue(0.0)});
        if(!Truth(engine->CallBuiltin("instance_exists",{actual}))||Identity(Member(actual,"object_index"))!=Identity(object)
            ||Identity(Member(actual,"id"))!=expected||Number(Member(actual,"onlyload"))>=0)throw 1;
        return actual;
    }
};
NativeAmyTime::NativeAmyTime(YYTKInterface* e,AurieModule* m,bool steam,Scope scope):impl_(std::make_unique<Impl>()){
    impl_->engine=e;impl_->module=m;impl_->steam=steam;impl_->scope=std::move(scope);
}
NativeAmyTime::~NativeAmyTime(){if(impl_&&impl_->installed){impl_->enabled=false;impl_->scope={};impl_.release();}}
bool NativeAmyTime::Install(DWORD thread,std::int64_t controller){auto& s=*impl_;
    if(!thread||thread!=GetCurrentThreadId()||controller<0||controller>std::numeric_limits<std::int32_t>::max()
        ||!s.engine||!s.module||!s.scope||s.calls.load()||(s.thread&&s.thread!=thread))return false;
    if(s.enabled){if(controller==s.controller)return true;try{s.Control(controller);s.controller=controller;return true;}catch(...){return false;}}
    if(s.attempted)return false;s.attempted=true;s.thread=thread;
    try{s.Control(controller);void* expected=nullptr;if(!activeState.compare_exchange_strong(expected,&s))throw 1;
        auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));if(!base)throw 1;
        auto* entry=base+(s.steam?0x1833c20:0x1801e90);MEMORY_BASIC_INFORMATION m{};
        const auto* hash=s.steam?"035faf0a5b902c0af1a3a67a25064c2772e3cc6dde87abc87a221359e7c24451":"06f659bc7ec92b43b956bd42718b50a8857ef2df28dfcdc593631f35a624a823";
        if(!VirtualQuery(entry,&m,sizeof(m))||m.Type!=MEM_IMAGE||m.AllocationBase!=base||!Memory(entry,BodySize,true)
            ||std::memcmp(entry,Prologue.data(),Prologue.size())||!Hash(entry,hash)||MmHookExists(s.module,HookId)!=AURIE_OBJECT_NOT_FOUND)throw 1;
        s.entry=entry;void* trampoline=nullptr;const auto status=MmCreateHook(s.module,HookId,entry,reinterpret_cast<void*>(Osaka),&trampoline);
        const auto present=MmHookExists(s.module,HookId);s.installed=AurieSuccess(status)||AurieSuccess(present);
        if(!trampoline&&s.installed)trampoline=MmGetHookTrampoline(s.module,HookId);
        if(Memory(trampoline,1,true)&&trampoline!=entry&&trampoline!=reinterpret_cast<void*>(Osaka)
            &&trampoline==MmGetHookTrampoline(s.module,HookId))s.original=reinterpret_cast<PFUNC_YYGMLScript>(trampoline);
        if(!AurieSuccess(status)||!AurieSuccess(present)||!s.original)throw 1;
        s.controller=controller;s.enabled=true;s.stage="mp_amy_time_installed";return true;
    }catch(...){s.enabled=false;s.stage=s.installed?"partial_forward_only_restart_required":"install_rejected";
        if(!s.installed){void* own=&s;activeState.compare_exchange_strong(own,nullptr);}return false;}
}
RValue& NativeAmyTime::Dispatch(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
    auto* s=static_cast<Impl*>(activeState.load());if(!s||!s->original)std::terminate();
    struct Lease {Impl* s;unsigned depth;explicit Lease(Impl* p):s(p),depth(++p->calls){}~Lease(){--s->calls;}} lease{s};
    ++s->forwarded;bool preserve=false;RValue timer;const auto controller=s->controller;
    if(s->enabled&&GetCurrentThreadId()==s->thread&&lease.depth==1&&argc==0){
        try{if(s->scope&&s->scope()){auto actual=s->Control(controller);timer=s->Member(actual,"timer");if(!Numeric(timer))throw 1;preserve=true;}}
        catch(...){++s->failures;}
    }
    auto restore=[&]() noexcept {try{
        if(!s->enabled||GetCurrentThreadId()!=s->thread||s->controller!=controller||s->calls.load()!=1)throw 1;
        auto actual=s->Control(controller);if(!Numeric(s->Member(actual,"timer")))throw 1;
        s->engine->CallBuiltin("variable_instance_set",{actual,RValue("timer"),timer});
        // Verify exact native kind/payload, never fabricate a numeric default.
        const auto restored=s->Member(actual,"timer");if(!EqualNumber(restored,timer))throw 1;
        ++s->preserved;
    }catch(...){++s->failures;}};
    return detail::AmyTimeForward(preserve,[&]()->RValue&{return s->original(self,other,result,argc,args);},restore);
}
bool NativeAmyTime::CanShutdown()const noexcept{return !impl_->installed&&!impl_->calls.load();}
bool NativeAmyTime::Shutdown(){if(!CanShutdown())return false;impl_->enabled=false;return true;}
AmyTimeCounts NativeAmyTime::Counts()const noexcept{return {impl_->forwarded.load(),impl_->preserved.load(),impl_->failures.load()};}
const char* NativeAmyTime::Stage()const noexcept{return impl_->stage;}
}
