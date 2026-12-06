#include "native-clock-rate.hpp"
#include <intrin.h>
#include <array>
#include <atomic>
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
    if (owner) value=owner->Operand(caller,value);
    // A successful hook always has a verified trampoline. Preserve the native
    // operation once, including numeric conversion/error behavior.
    return original(target,value);
}
}
struct NativeClockRate::Impl {
    AurieModule* module;
    bool steam,owned=false,installed=false,failed=false;
    DWORD thread=0;
    unsigned depth=0;
    std::uint64_t scaled=0;
    void* returnAddress=nullptr;
    std::function<void(const std::string&)> log;
};
NativeClockRate::NativeClockRate(AurieModule* module,bool steam,std::function<void(const std::string&)> log)
    :impl_(std::make_unique<Impl>()) {impl_->module=module;impl_->steam=steam;impl_->log=std::move(log);}
NativeClockRate::~NativeClockRate()=default;
bool NativeClockRate::Enter(DWORD engineThread) {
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
        if (!TextAddress(helper,prologue.size()) || !TextAddress(call,expected.size())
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
        s.installed=true;s.log("clock_rate ready rate=0.6 real_time_deadlines=unchanged");
    }
    s.depth=1;return true;
}
void NativeClockRate::Leave() noexcept {if(GetCurrentThreadId()==impl_->thread)impl_->depth=0;}
double NativeClockRate::Operand(void* caller,double value) noexcept {
    auto& s=*impl_;
    if (s.installed && s.depth==1 && GetCurrentThreadId()==s.thread
        && caller==s.returnAddress && value==0.5) {++s.scaled;return 0.3;}
    return value;
}
std::uint64_t NativeClockRate::ScaledSteps()const noexcept{return impl_->scaled;}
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
