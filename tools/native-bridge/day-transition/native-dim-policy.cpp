#include "native-dim-policy.hpp"
#include <intrin.h>
#include <atomic>
#include <cstring>
#include <limits>
#include <utility>

namespace stonks::timing {
using namespace YYTK;
using namespace Aurie;
namespace {
constexpr char HookName[]="StonksMP.News.LegacyDim";
NativeDimPolicy* owner=nullptr;
PFUNC_YYGMLScript original=nullptr;
std::atomic<unsigned> activeCalls{0};
struct CallLease { CallLease(){++activeCalls;} ~CallLease(){--activeCalls;} };
bool Readable(void* address,std::size_t size) {
    MEMORY_BASIC_INFORMATION region{};
    if(!address || !VirtualQuery(address,&region,sizeof(region)) || region.State!=MEM_COMMIT
        || (region.Protect&(PAGE_GUARD|PAGE_NOACCESS)) || (region.Protect&255)==PAGE_EXECUTE) return false;
    const auto start=reinterpret_cast<std::uintptr_t>(address);
    const auto end=reinterpret_cast<std::uintptr_t>(region.BaseAddress)+region.RegionSize;
    return start<=end && size<=end-start;
}
bool Executable(void* address) {
    MEMORY_BASIC_INFORMATION region{};
    if(!address || !VirtualQuery(address,&region,sizeof(region)) || region.State!=MEM_COMMIT
        || (region.Protect&(PAGE_GUARD|PAGE_NOACCESS))) return false;
    const auto access=region.Protect&255;
    return access==PAGE_EXECUTE || access==PAGE_EXECUTE_READ
        || access==PAGE_EXECUTE_READWRITE || access==PAGE_EXECUTE_WRITECOPY;
}
bool NativeText(void* address) {
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    MEMORY_BASIC_INFORMATION region{};
    if(!Executable(address) || !VirtualQuery(address,&region,sizeof(region))
        || region.Type!=MEM_IMAGE || region.AllocationBase!=base) return false;
    if(!Readable(base,sizeof(IMAGE_DOS_HEADER))) return false;
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<=0 || dos->e_lfanew>1048576) return false;
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    if(!Readable(const_cast<IMAGE_NT_HEADERS64*>(nt),sizeof(*nt)) || nt->Signature!=IMAGE_NT_SIGNATURE
        || nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC || nt->FileHeader.NumberOfSections>96) return false;
    const auto* sections=IMAGE_FIRST_SECTION(nt);
    if(!Readable(const_cast<IMAGE_SECTION_HEADER*>(sections),nt->FileHeader.NumberOfSections*sizeof(*sections))) return false;
    const auto rva=reinterpret_cast<unsigned char*>(address)-base;
    for(unsigned i=0;i<nt->FileHeader.NumberOfSections;++i)
        if(!std::memcmp(sections[i].Name,".text\0\0\0",8)
            && (sections[i].Characteristics&IMAGE_SCN_MEM_EXECUTE)
            && rva>=sections[i].VirtualAddress
            && static_cast<std::uint64_t>(rva)-sections[i].VirtualAddress<sections[i].Misc.VirtualSize) return true;
    return false;
}
bool Name(const char* value,const char* expected) {
    const auto length=std::strlen(expected)+1;
    return Readable(const_cast<char*>(value),length) && !std::memcmp(value,expected,length);
}
void Increment(std::uint64_t& value) noexcept {
    if(value<(std::numeric_limits<std::uint64_t>::max)()) ++value;
}
__declspec(noinline) RValue& Dither(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args) {
    void* caller=_ReturnAddress();
    CallLease lease;
    if(owner && owner->ShouldSuppress(caller,argc)) {
        // Verified helper is draw-only and returns undefined. The native caller
        // ignores that value and retains its original surrounding GPU cleanup.
        result=RValue();
        return result;
    }
    if(original) return original(self,other,result,argc,args);
    result=RValue();
    return result;
}
}
struct NativeDimPolicy::Impl {
    YYTKInterface* engine;
    AurieModule* module;
    DimEdition edition;
    Log log;
    DWORD thread=0;
    bool attempted=false,installed=false,owned=false,suppress=false;
    unsigned depth=0;
    void* expectedReturn=nullptr;
    DimCounters counters{};
    std::uint32_t Entry() const noexcept {return edition==DimEdition::Steam?0x5eb0a0:0x5e7b10;}
    std::uint32_t Call() const noexcept {return edition==DimEdition::Steam?0x1f919da:0x1f5effa;}
    void Say(const char* label) {if(log) log(std::string("legacy_news_dim ")+label);}
    PFUNC_YYGMLScript Resolve() {
        void* pointer=nullptr;
        if(!AurieSuccess(engine->GetNamedRoutinePointer("gml_Script_draw_dither",&pointer))
            || !Readable(pointer,sizeof(CScript))) return nullptr;
        const auto* script=static_cast<const CScript*>(pointer);
        if((!Name(script->m_Name,"gml_Script_draw_dither") && !Name(script->m_Name,"draw_dither"))
            || !Readable(script->m_Functions,sizeof(YYGMLFuncs))
            || (!Name(script->m_Functions->m_Name,"gml_Script_draw_dither")
                && !Name(script->m_Functions->m_Name,"draw_dither"))) return nullptr;
        auto* expected=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+Entry();
        const auto function=script->m_Functions->m_ScriptFunction;
        return reinterpret_cast<void*>(function)==expected && NativeText(expected)?function:nullptr;
    }
    bool Remove() {
        if(!owned) {installed=false;owner=nullptr;original=nullptr;return true;}
        const auto result=MmRemoveHook(module,HookName);
        const auto exists=MmHookExists(module,HookName);
        if((result!=AURIE_SUCCESS && result!=AURIE_OBJECT_NOT_FOUND) || exists!=AURIE_OBJECT_NOT_FOUND) return false;
        installed=owned=false; owner=nullptr; original=nullptr; return true;
    }
};
NativeDimPolicy::NativeDimPolicy(YYTKInterface* engine,AurieModule* module,DimEdition edition,Log log)
    :impl_(std::make_unique<Impl>()) {
    auto& s=*impl_;s.engine=engine;s.module=module;s.edition=edition;s.log=std::move(log);
}
NativeDimPolicy::~NativeDimPolicy()=default;
bool NativeDimPolicy::Install(DWORD thread) {
    auto& s=*impl_;
    if(s.installed) return s.thread==thread && GetCurrentThreadId()==thread;
    if(s.attempted || !s.engine || !s.module || !thread || GetCurrentThreadId()!=thread
        || (s.edition!=DimEdition::Steam && s.edition!=DimEdition::Gog) || (owner && owner!=this)) return false;
    s.attempted=true; s.thread=thread;
    try {
        const auto function=s.Resolve();if(!function) throw 1;
        auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
        auto* call=base+s.Call();
        if(!NativeText(call) || !Readable(call,5) || call[0]!=0xe8) throw 1;
        std::int32_t displacement=0;std::memcpy(&displacement,call+1,4);
        if(call+5+displacement!=reinterpret_cast<unsigned char*>(function)) throw 1;
        s.expectedReturn=call+5;
        if(MmHookExists(s.module,HookName)!=AURIE_OBJECT_NOT_FOUND) throw 1;
        owner=this;
        void* trampoline=nullptr;
        const auto status=MmCreateHook(s.module,HookName,reinterpret_cast<void*>(function),reinterpret_cast<void*>(Dither),&trampoline);
        const auto present=MmHookExists(s.module,HookName);
        s.owned=AurieSuccess(status)||AurieSuccess(present);
        if(!trampoline && s.owned) trampoline=MmGetHookTrampoline(s.module,HookName);
        original=Executable(trampoline)?reinterpret_cast<PFUNC_YYGMLScript>(trampoline):nullptr;
        if(!AurieSuccess(status) || !AurieSuccess(present) || !original
            || MmGetHookTrampoline(s.module,HookName)!=trampoline
            || trampoline==reinterpret_cast<void*>(function) || trampoline==reinterpret_cast<void*>(Dither)) throw 1;
        s.installed=true; s.Say("ready exact_caller_only"); return true;
    } catch(...) {
        const auto removed=s.Remove();
        s.Say(removed?"unavailable native_dimming_preserved":"hook_retained_shutdown_required");
        return false;
    }
}
bool NativeDimPolicy::Installed() const noexcept {return impl_->installed;}
void NativeDimPolicy::BeginDraw(bool suppress) noexcept {
    auto& s=*impl_;
    if(!s.installed || GetCurrentThreadId()!=s.thread) return;
    ++s.depth;
    if(s.depth==1) s.suppress=suppress;
}
void NativeDimPolicy::EndDraw() noexcept {
    auto& s=*impl_;
    if(!s.installed || GetCurrentThreadId()!=s.thread || !s.depth) return;
    if(!--s.depth) s.suppress=false;
}
bool NativeDimPolicy::ShouldSuppress(void* caller,int argc) noexcept {
    auto& s=*impl_;
    if(!s.installed || GetCurrentThreadId()!=s.thread || caller!=s.expectedReturn) return false;
    const bool suppress=s.depth==1 && s.suppress && argc==1;
    if(suppress) Increment(s.counters.suppressed);else Increment(s.counters.preserved);
    return suppress;
}
DimCounters NativeDimPolicy::TakeCounters() noexcept {
    auto& s=*impl_;
    if(!s.installed || s.depth || GetCurrentThreadId()!=s.thread) return {};
    const auto result=s.counters;s.counters={};return result;
}
bool NativeDimPolicy::CanShutdown() const noexcept {
    const auto& s=*impl_;
    return !activeCalls.load() && !s.depth && (owner!=this || GetCurrentThreadId()==s.thread);
}
bool NativeDimPolicy::Shutdown() {
    if(!CanShutdown()) return false;
    return owner==this?impl_->Remove():true;
}
} // namespace stonks::timing
