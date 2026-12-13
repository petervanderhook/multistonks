#include "native-clock-rate.hpp"
#include <intrin.h>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <limits>
#include <cstddef>
#include <cstring>
#include <utility>

namespace stonks::clockrate {
using namespace Aurie;
using namespace YYTK;
namespace {
using Add = RValue* (__fastcall*)(RValue*, double);
Add original = nullptr;
NativeClockRate* owner = nullptr;
std::atomic<unsigned> calls{0};
constexpr const char* HookName = "StonksMP.Clock.RegularIncrement";
bool ValidTestMultiplier(unsigned value)noexcept{return value==1||value==2||value==3||value==5;}
bool TextAddress(void* address, std::size_t size) {
    MEMORY_BASIC_INFORMATION p{};
    if (!address || !VirtualQuery(address,&p,sizeof(p)) || p.State!=MEM_COMMIT
        || p.Type!=MEM_IMAGE || p.AllocationBase!=GetModuleHandleW(nullptr)
        || (p.Protect&(PAGE_GUARD|PAGE_NOACCESS))) return false;
    const auto access=p.Protect&255;
    const auto start=reinterpret_cast<std::uintptr_t>(address);
    const auto end=reinterpret_cast<std::uintptr_t>(p.BaseAddress)+p.RegionSize;
    return (access==PAGE_EXECUTE_READ || access==PAGE_EXECUTE_READWRITE
        || access==PAGE_EXECUTE_WRITECOPY) && start<=end && size<=end-start;
}
__declspec(noinline) RValue* __fastcall Increment(RValue* target,double value) {
    void* caller=_ReturnAddress();
    ++calls;
    struct Exit {~Exit(){--calls;}} exit;
    if (owner) value=owner->Operand(caller,value,target);
    // A successful hook always has a verified trampoline. Preserve the native
    // operation once, including numeric conversion/error behavior.
    return original(target,value);
}
}
struct NativeClockRate::Impl {
    AurieModule* module;
    bool steam,owned=false,installed=false,failed=false,advanceClock=true;
    DWORD thread=0;
    unsigned depth=0;
    unsigned multiplier=1;
    std::uint64_t scaled=0;
    void* returnAddress=nullptr;
    std::function<void(const std::string&)> log;
    BeforeRollover beforeRollover;bool boundaryActive=false;BoundaryCounts boundaryCounts;
};
NativeClockRate::NativeClockRate(AurieModule* module,bool steam,std::function<void(const std::string&)> log,unsigned testMultiplier,BeforeRollover beforeRollover)
    :impl_(std::make_unique<Impl>()) {impl_->module=module;impl_->steam=steam;impl_->log=std::move(log);
    impl_->multiplier=testMultiplier;impl_->failed=!ValidTestMultiplier(testMultiplier);impl_->beforeRollover=std::move(beforeRollover);}
NativeClockRate::~NativeClockRate()=default;
bool NativeClockRate::Enter(DWORD engineThread,bool advanceClock) {
    auto& s=*impl_;
    if (!engineThread || engineThread!=GetCurrentThreadId() || s.failed || s.depth
        || (s.thread && s.thread!=engineThread) || (owner && owner!=this)) return false;
    s.thread=engineThread;
    if (!s.installed) {
        if (MmHookExists(s.module,HookName)!=AURIE_OBJECT_NOT_FOUND) {
            s.failed=true;s.log("clock_rate hook name already owned");return false;
        }
        auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
        auto* helper=base+(s.steam?0x292720:0x28fb90);
        auto* call=base+(s.steam?0x1c38dec:0x1c05c4c);
        constexpr std::array<unsigned char,16> prologue{0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0xd9,0x8b,0x49,0x0c,0x85,0xc9,0x74,0x6c};
        const std::array<unsigned char,5> expected=s.steam
            ?std::array<unsigned char,5>{0xe8,0x2f,0x99,0x65,0xfe}
            :std::array<unsigned char,5>{0xe8,0x3f,0x9f,0x68,0xfe};
        auto* threshold=base+(s.steam?0x1c39573:0x1c063d3);
        auto* compareTail=base+(s.steam?0x24bbb1:0x249021);
        const std::array<unsigned char,11> expectedThreshold=s.steam
            ?std::array<unsigned char,11>{0x8d,0x57,0x64,0x48,0x8b,0xc8,0xe8,0x02,0x26,0x61,0xfe}
            :std::array<unsigned char,11>{0x8d,0x57,0x64,0x48,0x8b,0xc8,0xe8,0x12,0x2c,0x64,0xfe};
        constexpr std::array<unsigned char,14> greaterTail{0x83,0xf8,0xfe,0x75,0x04,0x32,0xdb,0xeb,0x05,0x85,0xc0,0x0f,0x9f,0xc3};
        if (!TextAddress(helper,prologue.size()) || !TextAddress(call,expected.size())
            || !TextAddress(threshold,expectedThreshold.size()) || !TextAddress(compareTail,greaterTail.size())
            || std::memcmp(threshold,expectedThreshold.data(),expectedThreshold.size()) || std::memcmp(compareTail,greaterTail.data(),greaterTail.size())
            || std::memcmp(helper,prologue.data(),prologue.size())
            || std::memcmp(call,expected.data(),expected.size())) {
            s.failed=true;s.log("clock_rate rejected native increment fingerprint");return false;
        }
        owner=this;s.returnAddress=call+5;
        void* trampoline=nullptr;
        auto result=MmCreateHook(s.module,HookName,helper,reinterpret_cast<void*>(Increment),&trampoline);
        auto exists=MmHookExists(s.module,HookName);
        s.owned=AurieSuccess(result)||AurieSuccess(exists);
        if (!trampoline && s.owned) trampoline=MmGetHookTrampoline(s.module,HookName);
        // Trampolines are executable allocations rather than main-image code.
        MEMORY_BASIC_INFORMATION p{};
        const bool executable=trampoline && VirtualQuery(trampoline,&p,sizeof(p)) && p.State==MEM_COMMIT
            && !(p.Protect&(PAGE_GUARD|PAGE_NOACCESS))
            && ((p.Protect&255)==PAGE_EXECUTE || (p.Protect&255)==PAGE_EXECUTE_READ
                || (p.Protect&255)==PAGE_EXECUTE_READWRITE || (p.Protect&255)==PAGE_EXECUTE_WRITECOPY);
        const bool valid=executable && trampoline!=helper && trampoline!=reinterpret_cast<void*>(Increment)
            && MmGetHookTrampoline(s.module,HookName)==trampoline;
        if (valid) original=reinterpret_cast<Add>(trampoline);
        if (!AurieSuccess(result)||!AurieSuccess(exists)||!valid) {
            s.failed=true;s.log("clock_rate increment hook unavailable");
            if (!Shutdown() && s.owned) {
                // Keep a valid trampoline/pass-through alive if removal fails.
                // Invalid trampolines require restoring the native entry before
                // returning to the game; Aurie's disable status is unreliable,
                // so verify the original bytes directly.
                MmDisableHook(s.module,HookName);
                if (!std::memcmp(helper,prologue.data(),prologue.size())) {
                    s.installed=false;
                    s.log("clock_rate failed hook disabled; module retained");
                } else if (!valid) {
                    // No safe native continuation exists if the hook API both
                    // corrupts its trampoline and refuses removal/disable.
                    RaiseFailFastException(nullptr,nullptr,0);
                }
            }
            return false;
        }
        s.installed=true;s.log("clock_rate ready rate="+std::to_string(ActualRate())+" test_multiplier="+std::to_string(s.multiplier)+" real_time_deadlines=unchanged");
    }
    s.advanceClock=advanceClock;s.depth=1;return true;
}
void NativeClockRate::Leave() noexcept {if(GetCurrentThreadId()==impl_->thread)impl_->depth=0;}
namespace {
struct TimerSnapshot {std::uint64_t raw=0;unsigned kind=0;bool operator==(const TimerSnapshot&)const=default;};
static_assert(sizeof(RValue)==16&&offsetof(RValue,m_i64)==0&&offsetof(RValue,m_Kind)==12);
bool ReadTimer(const RValue* target,TimerSnapshot& out)noexcept{
    MEMORY_BASIC_INFORMATION m{};const auto at=reinterpret_cast<std::uintptr_t>(target);
    if(!at||!VirtualQuery(target,&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    switch(m.Protect&255){case PAGE_READONLY:case PAGE_READWRITE:case PAGE_WRITECOPY:case PAGE_EXECUTE_READ:case PAGE_EXECUTE_READWRITE:case PAGE_EXECUTE_WRITECOPY:break;default:return false;}
    const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>at||m.RegionSize>UINTPTR_MAX-base||sizeof(RValue)>base+m.RegionSize-at)return false;
    out.kind=static_cast<unsigned>(target->m_Kind);
    if(out.kind==VALUE_INT32){std::uint32_t low=0;std::memcpy(&low,target,sizeof(low));out.raw=low;}
    else std::memcpy(&out.raw,target,sizeof(out.raw));return true;
}
}
std::optional<double> detail::TimerNumber(unsigned kind,std::uint64_t raw)noexcept{
    double n=0;
    if(kind==VALUE_REAL)n=std::bit_cast<double>(raw);
    else if(kind==VALUE_INT32)n=static_cast<double>(std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(raw)));
    else if(kind==VALUE_INT64){const auto i=std::bit_cast<std::int64_t>(raw);if(i<-9007199254740991LL||i>9007199254740991LL)return {};n=static_cast<double>(i);}
    else return {};
    if(!std::isfinite(n)||std::abs(n)>9007199254740991.0)return {};return n;
}
bool detail::CrossesDay(double oldTimer,double increment)noexcept{return std::isfinite(oldTimer)&&oldTimer>=0&&std::isfinite(increment)&&increment>0&&oldTimer+increment>100.0;}
void detail::InvokeBeforeRollover(const std::function<void()>& callback,bool& active,BoundaryCounts& counts)noexcept{
    if(!callback)return;if(active){++counts.reentrant;return;}active=true;
    struct Leave {bool& active;~Leave(){active=false;}}leave{active};++counts.callbacks;
    try{callback();}catch(...){++counts.failures;}
}
double NativeClockRate::Operand(void* caller,double value,const RValue* target) noexcept {
    auto& s=*impl_;
    if (GetCurrentThreadId()==s.thread && s.installed && s.depth==1
        && caller==s.returnAddress && value==0.5) {++s.scaled;
        if(!s.advanceClock)return 0.0;
        const auto scaled=0.3*static_cast<double>(s.multiplier);
        if(s.beforeRollover&&!s.boundaryCounts.failures){TimerSnapshot before;const bool readable=ReadTimer(target,before);const auto old=readable?detail::TimerNumber(before.kind,before.raw):std::nullopt;
            if(!old){++s.boundaryCounts.failures;}else if(detail::CrossesDay(*old,scaled)){
                detail::InvokeBeforeRollover(s.beforeRollover,s.boundaryActive,s.boundaryCounts);
                TimerSnapshot after;if(!ReadTimer(target,after)||after!=before)++s.boundaryCounts.failures;
            }}return scaled;}
    return value;
}
std::uint64_t NativeClockRate::ScaledSteps()const noexcept{return impl_->scaled;}
double NativeClockRate::ActualRate()const noexcept{return 0.6*static_cast<double>(impl_->multiplier);}
unsigned NativeClockRate::TestMultiplier()const noexcept{return impl_->multiplier;}
bool NativeClockRate::SetTestMultiplier(DWORD engineThread,unsigned testMultiplier)noexcept {
    auto& s=*impl_;
    if(!ValidTestMultiplier(testMultiplier)||!engineThread||engineThread!=GetCurrentThreadId()
        ||engineThread!=s.thread||s.depth||calls.load()||s.failed)return false;
    s.multiplier=testMultiplier;return true;
}
bool NativeClockRate::SetBeforeRollover(DWORD engineThread,BeforeRollover callback)noexcept{
    auto& s=*impl_;if(!engineThread||engineThread!=GetCurrentThreadId()||(s.thread&&engineThread!=s.thread)||s.depth||calls.load()||s.boundaryActive||s.failed)return false;
    try{s.beforeRollover=std::move(callback);s.thread=engineThread;return true;}catch(...){return false;}
}
BoundaryCounts NativeClockRate::RolloverCounts()const noexcept{return impl_->boundaryCounts;}
bool NativeClockRate::RolloverAvailable()const noexcept{const auto& s=*impl_;return s.installed&&!s.failed&&s.thread&&s.beforeRollover&&!s.boundaryCounts.failures;}
std::uint64_t NativeClockRate::BoundaryFailures()const noexcept{return impl_->boundaryCounts.failures;}
bool NativeClockRate::CanShutdown()const noexcept {
    return !calls.load() && !impl_->depth && (!impl_->thread || GetCurrentThreadId()==impl_->thread);
}
bool NativeClockRate::Shutdown() {
    auto& s=*impl_;if(!CanShutdown())return false;
    if (s.owned) {
        auto status=MmRemoveHook(s.module,HookName);
        if ((status!=AURIE_SUCCESS && status!=AURIE_OBJECT_NOT_FOUND)
            || MmHookExists(s.module,HookName)!=AURIE_OBJECT_NOT_FOUND) return false;
    }
    s.installed=s.owned=false;
    if(owner==this){owner=nullptr;original=nullptr;}
    return true;
}
}
