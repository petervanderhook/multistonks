#include "native-stock-time.hpp"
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
struct Hook {PFUNC_YYGMLScript original=nullptr;void* entry=nullptr;bool installed=false;};
constexpr std::array<const char*,2> Ids{{"StonksMP.StockTime.Add","StonksMP.StockTime.Refund"}};
constexpr std::array<unsigned,2> Sizes{{0x1a8,0x4ac}};
constexpr std::array<const char*,2> SteamHash{{"dd198bdf19c0ba2cf11d5e7a765d9f7dac90bbe787eaed3466fd76ea6b6a9211","43e30c0f97e65b3a0b5b5484f5469bf05bd35bd7ce3a4f4cea08c9f4870c5f4d"}};
constexpr std::array<const char*,2> GogHash{{"0d7130ff2d014e9e3aabba532541990895987741835cef192b57297f857101fd","60afbb4c7d8b3ae463fe4f84b472c9fc3d0b015b31078e2c804d81d9b2528410"}};
constexpr std::array<unsigned char,32> AddPrologue{{0x48,0x89,0x5c,0x24,0x10,0x4c,0x89,0x44,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8b,0xec,0x48,0x83,0xec,0x70,0x45,0x8b,0xe1,0x4c}};
constexpr std::array<unsigned char,32> RefundPrologue{{0x48,0x8b,0xc4,0x48,0x89,0x58,0x10,0x48,0x89,0x70,0x18,0x48,0x89,0x78,0x20,0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0x68,0xa9,0x48,0x81,0xec,0xe0}};
bool Memory(const void* p,std::size_t n,bool executable=false){
    auto at=reinterpret_cast<std::uintptr_t>(p);if(!at||n>std::numeric_limits<std::uintptr_t>::max()-at)return false;
    const auto end=at+n;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
        const auto access=m.Protect&255;
        if(executable?(access!=PAGE_EXECUTE_READ&&access!=PAGE_EXECUTE_READWRITE&&access!=PAGE_EXECUTE_WRITECOPY):
            (access!=PAGE_READONLY&&access!=PAGE_READWRITE&&access!=PAGE_WRITECOPY&&access!=PAGE_EXECUTE_READ&&access!=PAGE_EXECUTE_READWRITE&&access!=PAGE_EXECUTE_WRITECOPY))return false;
        const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>std::numeric_limits<std::uintptr_t>::max()-m.RegionSize||base+m.RegionSize<=at)return false;at=base+m.RegionSize;}
    return true;
}
bool Hash(void* p,unsigned size,const char* expected){
    std::array<unsigned char,32> digest{};
    if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,static_cast<PUCHAR>(p),size,digest.data(),static_cast<ULONG>(digest.size()))<0)return false;
    constexpr char h[]="0123456789abcdef";for(std::size_t i=0;i<digest.size();++i)if(expected[i*2]!=h[digest[i]>>4]||expected[i*2+1]!=h[digest[i]&15])return false;return true;
}
bool Truth(const RValue& v){if(v.m_Kind!=VALUE_BOOL&&v.m_Kind!=VALUE_REAL&&v.m_Kind!=VALUE_INT32&&v.m_Kind!=VALUE_INT64)throw 1;const auto n=v.ToDouble();if(n!=0&&n!=1)throw 1;return n==1;}
bool Numeric(const RValue& v){return (v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64)&&std::isfinite(v.ToDouble());}
std::int64_t Identity(const RValue& v){if(v.m_Kind!=VALUE_REF&&!Numeric(v))throw 1;const auto n=v.ToInt64();if(n<0||n>std::numeric_limits<std::int32_t>::max())throw 1;return n;}
RValue& Add(CInstance* s,CInstance* o,RValue& r,int n,RValue** a){return NativeStockTime::Dispatch(0,s,o,r,n,a);}
RValue& Refund(CInstance* s,CInstance* o,RValue& r,int n,RValue** a){return NativeStockTime::Dispatch(1,s,o,r,n,a);}
}
struct NativeStockTime::Impl {
    YYTKInterface* engine=nullptr;AurieModule* module=nullptr;bool steam=false,attempted=false,enabled=false;
    DWORD thread=0;Scope scope;std::array<Hook,2> hooks{};
    bool waitingForExchange=false;
    std::atomic<unsigned> calls{0};std::atomic<std::uint64_t> forwarded{0},adds{0},refunds{0},failures{0};
    const char* stage="uninstalled";
    bool Any()const{return hooks[0].installed||hooks[1].installed;}
    bool Closed(){const auto object=engine->CallBuiltin("asset_get_index",{RValue("o_birza")});Identity(object);return !Truth(engine->CallBuiltin("instance_exists",{object}));}
    void ValidateSelf(CInstance* self){if(!Memory(self,sizeof(*self)))throw 1;RValue instance(self);
        const auto object=engine->CallBuiltin("variable_instance_get",{instance,RValue("object_index")});
        if(Identity(object)!=Identity(engine->CallBuiltin("asset_get_index",{RValue("o_birza")})))throw 1;
    }
    void RefundUi(CInstance* self){RValue instance(self);
        // Validate BOTH known native fields before changing either one. The
        // world timer is neither read nor written on the MP suppression path.
        for(const auto* name:{"basket_time_spent","timeout"}){
            if(!Truth(engine->CallBuiltin("variable_instance_exists",{instance,RValue(name)}))||!Numeric(engine->CallBuiltin("variable_instance_get",{instance,RValue(name)})))throw 1;
        }
        for(const auto* name:{"basket_time_spent","timeout"})engine->CallBuiltin("variable_instance_set",{instance,RValue(name),RValue(0.0)});
    }
};
NativeStockTime::NativeStockTime(YYTKInterface* e,AurieModule* m,bool steam,Scope scope):impl_(std::make_unique<Impl>()){
    impl_->engine=e;impl_->module=m;impl_->steam=steam;impl_->scope=std::move(scope);
}
NativeStockTime::~NativeStockTime(){if(impl_&&impl_->Any()){
    // Root's restart-only lifetime protection must outlive both hooks. Never
    // detach them or free their forwarding originals on partial installation.
    impl_->enabled=false;impl_->scope={};impl_.release();
}}
bool NativeStockTime::Install(DWORD thread){auto& s=*impl_;
    if(s.enabled)return thread==s.thread&&GetCurrentThreadId()==thread;
    if(s.attempted||!thread||thread!=GetCurrentThreadId()||!s.engine||!s.module||!s.scope||s.calls.load())return false;
    s.waitingForExchange=false;
    try{
        if(!s.Closed()){s.waitingForExchange=true;return false;}
        s.attempted=true;s.thread=thread;
        void* expected=nullptr;if(!activeState.compare_exchange_strong(expected,&s))throw 1;
        auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));if(!base)throw 1;
        const std::array<unsigned,2> entries=s.steam?std::array<unsigned,2>{0x1b781a0,0x1b787f0}:std::array<unsigned,2>{0x1b78520,0x1b78b70};
        for(unsigned i=0;i<2;++i){auto* p=base+entries[i];MEMORY_BASIC_INFORMATION m{};
            if(!VirtualQuery(p,&m,sizeof(m))||m.Type!=MEM_IMAGE||m.AllocationBase!=base||!Memory(p,Sizes[i],true)
                ||std::memcmp(p,(i?RefundPrologue:AddPrologue).data(),32)||!Hash(p,Sizes[i],(s.steam?SteamHash:GogHash)[i])
                ||MmHookExists(s.module,Ids[i])!=AURIE_OBJECT_NOT_FOUND)throw 1;s.hooks[i].entry=p;
        }
        const std::array<PFUNC_YYGMLScript,2> destinations{{Add,Refund}};
        for(unsigned i=0;i<2;++i){auto& h=s.hooks[i];void* trampoline=nullptr;
            const auto status=MmCreateHook(s.module,Ids[i],h.entry,reinterpret_cast<void*>(destinations[i]),&trampoline);
            const auto present=MmHookExists(s.module,Ids[i]);h.installed=AurieSuccess(status)||AurieSuccess(present);
            if(!trampoline&&h.installed)trampoline=MmGetHookTrampoline(s.module,Ids[i]);
            if(Memory(trampoline,1,true))h.original=reinterpret_cast<PFUNC_YYGMLScript>(trampoline);
            if(!AurieSuccess(status)||!AurieSuccess(present)||!h.original||trampoline!=MmGetHookTrampoline(s.module,Ids[i])
                ||trampoline==h.entry||trampoline==reinterpret_cast<void*>(destinations[i]))throw 1;
        }
        s.enabled=true;s.stage="mp_stock_time_installed";return true;
    }catch(...){s.attempted=true;s.enabled=false;s.stage=s.Any()?"partial_forward_only_restart_required":"install_rejected";
        if(!s.Any()){void* own=&s;activeState.compare_exchange_strong(own,nullptr);}return false;}
}
RValue& NativeStockTime::Dispatch(unsigned which,CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
    auto* s=static_cast<Impl*>(activeState.load());if(!s||which>1||!s->hooks[which].original)std::terminate();
    struct Lease {Impl* s;Lease(Impl* p):s(p){++s->calls;}~Lease(){--s->calls;}} lease{s};
    bool suppress=false;if(s->enabled&&GetCurrentThreadId()==s->thread){try{suppress=s->scope();}catch(...){++s->failures;suppress=true;}}
    return detail::StockTimeForward(suppress,[&]()->RValue&{
        ++s->forwarded;return s->hooks[which].original(self,other,result,argc,args);
    },[&]()->RValue&{
        try{s->ValidateSelf(self);if(which)s->RefundUi(self);}catch(...){++s->failures;}
        // Both pinned originals initialize output as VALUE_UNDEFINED. Use the
        // attached SDK assignment to release any preexisting result normally.
        result=RValue();if(which)++s->refunds;else ++s->adds;return result;
    });
}
bool NativeStockTime::WaitingForExchange()const noexcept{return impl_->waitingForExchange;}
bool NativeStockTime::CanShutdown()const noexcept{return !impl_->Any()&&!impl_->calls.load();}
bool NativeStockTime::Shutdown(){if(!CanShutdown())return false;impl_->enabled=false;return true;}
StockTimeCounts NativeStockTime::Counts()const noexcept{return {impl_->forwarded.load(),impl_->adds.load(),impl_->refunds.load(),impl_->failures.load()};}
const char* NativeStockTime::Stage()const noexcept{return impl_->stage;}
}
