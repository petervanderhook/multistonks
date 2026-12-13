#include "native-daily-stages.hpp"
#include <intrin.h>
#include <atomic>
#include <cstring>
#include <utility>

namespace stonks::timing {
using namespace YYTK;
using namespace Aurie;
namespace {
constexpr char HookName[] = "StonksMP.DailyStages.PerfLap";
constexpr char TraceHookName[] = "StonksMP.DailyStages.DiagnosticTrace";
constexpr char ConsoleHookName[] = "StonksMP.DailyStages.ConsoleOutput";
constexpr std::array<unsigned char,16> ConsoleBuiltinPrologue{
    0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x55};
constexpr std::array<unsigned char,16> ConsoleMethodPrologue{
    0x48,0x89,0x54,0x24,0x10,0x4c,0x89,0x44,0x24,0x18,0x4c,0x89,0x4c,0x24,0x20,0x53};
constexpr std::array<std::uint32_t, DailyMarkerCount> steamCalls{
    0x1ce3447,0x1d02836,0x1d18801,0x1d18b68,0x1d2deb7,
    0x1d2e21e,0x1d54114,0x1d54a33,0x1d54c9c,0x1dede24};
constexpr std::array<std::uint32_t, DailyMarkerCount> gogCalls{
    0x1ce37c7,0x1d02bb6,0x1d18b81,0x1d18ee8,0x1d2e237,
    0x1d2e59e,0x1d54494,0x1d54db3,0x1d5501c,0x1dee1a4};
constexpr std::array<std::uint32_t,CompanyTraceSiteCount> steamCompanyTraceCalls{
    0x1d0f7d3,0x1d0fc2e,0x1d10374,0x1d11e5b,0x1d124d9,0x1d14243,0x1d153ee,0x1d17c2e};
constexpr std::array<std::uint32_t,CompanyTraceSiteCount> gogCompanyTraceCalls{
    0x1d0fb53,0x1d0ffae,0x1d106f4,0x1d121db,0x1d12859,0x1d145c3,0x1d1576e,0x1d17fae};
constexpr std::size_t InvestmentArrayTraceSite=11;
static_assert(SteamQuietTraceCalls[InvestmentArrayTraceSite]==0x1d19b45
    && GogQuietTraceCalls[InvestmentArrayTraceSite]==0x1d19ec5);
static_assert(VALUE_STRING==1 && VALUE_ARRAY==2 && VALUE_UNDEFINED==5);
NativeDailyStages* owner = nullptr;
PFUNC_YYGMLScript original = nullptr;
PFUNC_YYGMLScript traceOriginal = nullptr;
TRoutine consoleOriginal = nullptr;
std::atomic<unsigned> activeCalls{0};
struct CallLease { CallLease(){++activeCalls;} ~CallLease(){--activeCalls;} };
bool Readable(void* address, std::size_t size) {
    MEMORY_BASIC_INFORMATION region{};
    if (!address || !VirtualQuery(address,&region,sizeof(region)) || region.State!=MEM_COMMIT
        || (region.Protect&(PAGE_GUARD|PAGE_NOACCESS)) || (region.Protect&255)==PAGE_EXECUTE) return false;
    const auto start=reinterpret_cast<std::uintptr_t>(address);
    const auto end=reinterpret_cast<std::uintptr_t>(region.BaseAddress)+region.RegionSize;
    return start<=end && size<=end-start;
}
bool Executable(void* address) {
    MEMORY_BASIC_INFORMATION region{};
    if (!address || !VirtualQuery(address,&region,sizeof(region)) || region.State!=MEM_COMMIT
        || (region.Protect&(PAGE_GUARD|PAGE_NOACCESS))) return false;
    const auto access=region.Protect&255;
    return access==PAGE_EXECUTE || access==PAGE_EXECUTE_READ
        || access==PAGE_EXECUTE_READWRITE || access==PAGE_EXECUTE_WRITECOPY;
}
bool NativeText(void* address) {
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    MEMORY_BASIC_INFORMATION region{};
    if (!Executable(address) || !VirtualQuery(address,&region,sizeof(region))
        || region.Type!=MEM_IMAGE || region.AllocationBase!=base) return false;
    if (!Readable(base,sizeof(IMAGE_DOS_HEADER))) return false;
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<=0 || dos->e_lfanew>1048576) return false;
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    if (!Readable(const_cast<IMAGE_NT_HEADERS64*>(nt),sizeof(*nt)) || nt->Signature!=IMAGE_NT_SIGNATURE
        || nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC || nt->FileHeader.NumberOfSections>96) return false;
    const auto* sections=IMAGE_FIRST_SECTION(nt);
    if (!Readable(const_cast<IMAGE_SECTION_HEADER*>(sections),nt->FileHeader.NumberOfSections*sizeof(*sections))) return false;
    const auto rva=reinterpret_cast<unsigned char*>(address)-base;
    for (unsigned i=0;i<nt->FileHeader.NumberOfSections;++i)
        if (!std::memcmp(sections[i].Name,".text\0\0\0",8)
            && (sections[i].Characteristics&IMAGE_SCN_MEM_EXECUTE)
            && rva>=sections[i].VirtualAddress
            && static_cast<std::uint64_t>(rva)-sections[i].VirtualAddress<sections[i].Misc.VirtualSize) return true;
    return false;
}
bool Name(const char* value,const char* expected) {
    const auto length=std::strlen(expected)+1;
    return Readable(const_cast<char*>(value),length) && !std::memcmp(value,expected,length);
}
__declspec(noinline) RValue& PerfLap(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args) {
    void* caller=_ReturnAddress();
    CallLease lease;
    if (owner) owner->Observe(caller,argc,args);
    if (original) return original(self,other,result,argc,args);
    result=RValue();
    return result;
}
__declspec(noinline) RValue& DiagnosticTrace(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args) {
    void* caller=_ReturnAddress();
    CallLease lease;
    if(owner && owner->SuppressDiagnosticTrace(caller,result,argc,args)) return result;
    if(traceOriginal) return traceOriginal(self,other,result,argc,args);
    result=RValue();return result;
}
void Add(std::uint64_t& value,std::uint64_t increment) noexcept {
    constexpr auto maximum=(std::numeric_limits<std::uint64_t>::max)();
    value=increment>maximum-value?maximum:value+increment;
}
// YYTK builtin ABI uses a contiguous RValue argument vector, not script args**.
// The pinned builtin leaves its incoming result unchanged; returning here with
// the strict empty-undefined guard preserves that exact behavior.
void ConsoleOutput(RValue& result,CInstance* self,CInstance* other,int argc,RValue args[]) {
    CallLease lease;
    if(owner&&owner->SuppressConsole(result,argc,args))return;
    if(consoleOriginal)consoleOriginal(result,self,other,argc,args);
}
}
struct NativeDailyStages::Impl {
    YYTKInterface* engine;
    AurieModule* module;
    Edition edition;
    Log log;
    bool allowed=false, installed=false, attempted=false, owned=false;
    bool fastTraceRequested=false, fastCompanyTraceRequested=false, quietSettlementRequested=false, traceOwned=false;
    bool traceSuppressionEnabled=true,reportDirty=false;
    bool loading=false;
    std::uint64_t loadMessages=0;
    bool consoleRequested=false,consoleOwned=false,consoleSuppressionEnabled=false;
    DWORD thread=0;
    unsigned depth=0;
    LONGLONG frequency=0;
    Stamp previous{};
    Stamp finePrevious{};
    StageReport report{};
    std::array<void*,DailyMarkerCount> returns{};
    std::array<void*,DailyFinePhaseCount> phaseStringIds{};
    void* diagnosticReturn=nullptr;
    void* diagnosticTraceReturn=nullptr;
    std::array<void*,CompanyTraceSiteCount> companyTraceReturns{};
    std::array<void*,QuietTraceSiteCount> quietTraceReturns{};
    const auto& Calls() const noexcept { return edition==Edition::Steam?steamCalls:gogCalls; }
    std::uint32_t Entry() const noexcept { return edition==Edition::Steam?0xbc9d70:0xbca0f0; }
    std::uint32_t DiagnosticEntry() const noexcept {return edition==Edition::Steam?0x9b1ad0:0x9b23f0;}
    std::uint32_t DiagnosticCall() const noexcept {return edition==Edition::Steam?0x9b1c0e:0x9b252e;}
    std::uint32_t TraceEntry() const noexcept {return edition==Edition::Steam?0x9b07e0:0x9b1100;}
    std::uint32_t TraceCall() const noexcept {return edition==Edition::Steam?0x9b2241:0x9b2b61;}
    std::uint32_t ConsoleEntry() const noexcept {return edition==Edition::Steam?0x239f2a0:0x23a18f0;}
    std::uint32_t ConsoleObjectGlobal() const noexcept {return edition==Edition::Steam?0x349eaa0:0x34a2aa0;}
    std::uint32_t ConsoleObject() const noexcept {return edition==Edition::Steam?0x349eac0:0x34a2ac0;}
    std::uint32_t ConsoleVtable() const noexcept {return edition==Edition::Steam?0x2ce5cb8:0x2ce8d38;}
    std::uint32_t ConsoleMethod() const noexcept {return edition==Edition::Steam?0x241a1b0:0x241c800;}
    std::uint32_t ConsoleCallback() const noexcept {return edition==Edition::Steam?0x394d890:0x39516e0;}
    TRoutine ResolveConsole() {
        int index=-1;void* pointer=nullptr;
        if(!AurieSuccess(engine->GetNamedRoutineIndex("show_debug_message",&index))||index<0||index>=100000
            ||!AurieSuccess(engine->GetNamedRoutinePointer("show_debug_message",&pointer)))return nullptr;
        auto* expected=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+ConsoleEntry();
        if(pointer!=expected||!NativeText(expected)||!Readable(expected,ConsoleBuiltinPrologue.size())
            ||std::memcmp(expected,ConsoleBuiltinPrologue.data(),ConsoleBuiltinPrologue.size()))return nullptr;
        return reinterpret_cast<TRoutine>(pointer);
    }
    bool StockConsoleSink(bool restoring=false) const noexcept {
        auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
        void* actualObject=nullptr;void* actualVtable=nullptr;void* actualMethod=nullptr;void* callback=nullptr;
        if(!Readable(base+ConsoleObjectGlobal(),sizeof(void*))||!Readable(base+ConsoleObject(),sizeof(void*))
            ||!Readable(base+ConsoleVtable()+0x10,sizeof(void*))||!Readable(base+ConsoleCallback(),sizeof(void*)))return false;
        std::memcpy(&actualObject,base+ConsoleObjectGlobal(),sizeof(void*));
        std::memcpy(&actualVtable,base+ConsoleObject(),sizeof(void*));
        std::memcpy(&actualMethod,base+ConsoleVtable()+0x10,sizeof(void*));
        std::memcpy(&callback,base+ConsoleCallback(),sizeof(void*));
        if(actualObject!=base+ConsoleObject()||actualVtable!=base+ConsoleVtable()
            ||actualMethod!=base+ConsoleMethod())return false;
        // Both supported runners install a built-in rolling debug text buffer.
        // Only a restore may omit it. Preserve every other callback and the
        // stricter no-callback rule during ordinary daily settlement.
        if(callback){
            auto* buffer=base+(edition==Edition::Steam?0x2527150u:0x25297a0u);
            static constexpr unsigned char prologue[]{
                0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,
                0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0xd9,0x48,0x8d,0x2d};
            if(!restoring||callback!=buffer||!NativeText(buffer)||!Readable(buffer,sizeof(prologue))
                ||std::memcmp(buffer,prologue,sizeof(prologue)))return false;
        }
        auto* method=base+ConsoleMethod();return NativeText(method)&&Readable(method,ConsoleMethodPrologue.size())
            &&std::memcmp(method,ConsoleMethodPrologue.data(),ConsoleMethodPrologue.size())==0;
    }
    void Say(const char* text) { if(log) log(std::string("daily_stages ")+text); }
    Stamp Now() noexcept {
        LARGE_INTEGER value{};
        if (!QueryPerformanceCounter(&value) || value.QuadPart<0) { Add(report.rejectedSamples,1); return {}; }
        return {value.QuadPart,true};
    }
    void RecordTo(Aggregate& stat,Stamp& last,Stamp now) noexcept {
        if (!last.valid || !now.valid || now.ticks<last.ticks || frequency<=0) {
            Add(report.rejectedSamples,1); last=now; return;
        }
        constexpr auto maximum=(std::numeric_limits<std::uint64_t>::max)();
        const auto value=static_cast<long double>(now.ticks-last.ticks)*1000000.0L/frequency;
        const auto elapsed=value>=static_cast<long double>(maximum)?maximum:static_cast<std::uint64_t>(value);
        Add(stat.calls,1); Add(stat.totalUs,elapsed);
        if(elapsed>stat.maxUs) stat.maxUs=elapsed;
        if(elapsed>=10000) Add(stat.over10ms,1);
        last=now;
    }
    void Record(std::size_t index,Stamp now) noexcept {RecordTo(report.stages[index],previous,now);}
    void Fine(std::size_t index,Stamp now) noexcept {
        RecordTo(report.fineStages[index],finePrevious,now);
        report.fineSeenMask|=1ull<<index;
    }
    PFUNC_YYGMLScript Resolve(const char* shortName,std::uint32_t entry) {
        const auto fullName=std::string("gml_Script_")+shortName;
        void* pointer=nullptr;
        if (!AurieSuccess(engine->GetNamedRoutinePointer(fullName.c_str(),&pointer))
            || !Readable(pointer,sizeof(CScript))) return nullptr;
        const auto* script=static_cast<const CScript*>(pointer);
        if ((!Name(script->m_Name,fullName.c_str()) && !Name(script->m_Name,shortName))
            || !Readable(script->m_Functions,sizeof(YYGMLFuncs))
            || (!Name(script->m_Functions->m_Name,fullName.c_str())
                && !Name(script->m_Functions->m_Name,shortName))) return nullptr;
        auto* expected=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+entry;
        const auto function=script->m_Functions->m_ScriptFunction;
        return reinterpret_cast<void*>(function)==expected && NativeText(expected)?function:nullptr;
    }
    bool Remove() {
        bool removed=true;
        if(consoleOwned) {
            const auto result=MmRemoveHook(module,ConsoleHookName);
            const auto exists=MmHookExists(module,ConsoleHookName);
            if((result!=AURIE_SUCCESS&&result!=AURIE_OBJECT_NOT_FOUND)||exists!=AURIE_OBJECT_NOT_FOUND)removed=false;
            else {consoleOwned=false;consoleOriginal=nullptr;}
        }
        if(traceOwned) {
            const auto result=MmRemoveHook(module,TraceHookName);
            const auto exists=MmHookExists(module,TraceHookName);
            if((result!=AURIE_SUCCESS && result!=AURIE_OBJECT_NOT_FOUND) || exists!=AURIE_OBJECT_NOT_FOUND) removed=false;
            else {traceOwned=false;traceOriginal=nullptr;}
        }
        if(owned) {
            const auto result=MmRemoveHook(module,HookName);
            const auto exists=MmHookExists(module,HookName);
            if((result!=AURIE_SUCCESS && result!=AURIE_OBJECT_NOT_FOUND) || exists!=AURIE_OBJECT_NOT_FOUND) removed=false;
            else {owned=false;original=nullptr;}
        }
        installed=false;
        if(!owned && !traceOwned&&!consoleOwned) {owner=nullptr;original=nullptr;traceOriginal=nullptr;consoleOriginal=nullptr;}
        return removed;
    }
};
NativeDailyStages::NativeDailyStages(YYTKInterface* engine,AurieModule* module,Edition edition,
    const std::filesystem::path& directory,Log log):impl_(std::make_unique<Impl>()) {
    auto& s=*impl_; s.engine=engine; s.module=module; s.edition=edition; s.log=std::move(log);
    std::error_code error;
    s.allowed=engine && module && (edition==Edition::Steam || edition==Edition::Gog)
        && std::filesystem::is_regular_file(directory/"native-day-timing.enabled",error) && !error;
    std::error_code traceError;
    s.fastTraceRequested=s.allowed
        && std::filesystem::is_regular_file(directory/"native-day-fast-trace.enabled",traceError) && !traceError;
    std::error_code companyError;
    s.fastCompanyTraceRequested=s.fastTraceRequested
        && std::filesystem::is_regular_file(directory/"native-day-fast-company-trace.enabled",companyError) && !companyError;
    std::error_code quietError;
    s.quietSettlementRequested=s.fastCompanyTraceRequested
        && std::filesystem::is_regular_file(directory/"native-day-quiet-settlement.enabled",quietError) && !quietError;
    std::error_code consoleError;
    s.consoleRequested=s.allowed
        && std::filesystem::is_regular_file(directory/"native-day-quiet-console.enabled",consoleError)&&!consoleError;
}
NativeDailyStages::~NativeDailyStages()=default;
bool NativeDailyStages::Install(DWORD thread) {
    auto& s=*impl_;
    if (s.installed) return s.thread==thread && GetCurrentThreadId()==thread;
    if (!s.allowed || s.attempted || !thread || GetCurrentThreadId()!=thread || (owner && owner!=this)) return false;
    s.attempted=true; s.thread=thread;
    try {
        LARGE_INTEGER frequency{};
        if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart<=0) throw 1;
        s.frequency=frequency.QuadPart;
        const auto function=s.Resolve("perf_lap",s.Entry());
        if (!function) throw 1;
        if (!s.Resolve("diag_set",s.DiagnosticEntry())) throw 1;
        auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
        for (std::size_t i=0;i<DailyMarkerCount;++i) {
            auto* call=base+s.Calls()[i];
            if (!NativeText(call) || !Readable(call,5) || call[0]!=0xe8) throw 1;
            std::int32_t displacement=0; std::memcpy(&displacement,call+1,4);
            if (call+5+displacement!=reinterpret_cast<unsigned char*>(function)) throw 1;
            s.returns[i]=call+5;
        }
        auto* diagnosticCall=base+s.DiagnosticCall();
        if (!NativeText(diagnosticCall) || !Readable(diagnosticCall,5) || diagnosticCall[0]!=0xe8) throw 1;
        std::int32_t diagnosticDisplacement=0;std::memcpy(&diagnosticDisplacement,diagnosticCall+1,4);
        if (diagnosticCall+5+diagnosticDisplacement!=reinterpret_cast<unsigned char*>(function)) throw 1;
        s.diagnosticReturn=diagnosticCall+5;
        // These35 native RValues are immutable literal pools identified from
        // original-EXE string constructors, not live player/private data.
        const auto& pools=s.edition==Edition::Steam?SteamPhasePools:GogPhasePools;
        for(std::size_t i=0;i<DailyFinePhaseCount;++i) {
            auto* value=reinterpret_cast<RValue*>(base+pools[i]);
            if(!Readable(value,sizeof(RValue)) || value->m_Kind!=VALUE_STRING || !value->m_Pointer) throw 1;
            s.phaseStringIds[i]=value->m_Pointer;
            for(std::size_t j=0;j<i;++j) if(s.phaseStringIds[j]==s.phaseStringIds[i]) throw 1;
        }
        PFUNC_YYGMLScript traceFunction=nullptr;
        if(s.fastTraceRequested) {
            traceFunction=s.Resolve("trace",s.TraceEntry());
            if(!traceFunction) throw 1;
            auto* call=base+s.TraceCall();
            if(!NativeText(call) || !Readable(call,5) || call[0]!=0xe8) throw 1;
            std::int32_t displacement=0;std::memcpy(&displacement,call+1,4);
            if(call+5+displacement!=reinterpret_cast<unsigned char*>(traceFunction)) throw 1;
            s.diagnosticTraceReturn=call+5;
            if(s.fastCompanyTraceRequested) {
                const auto& calls=s.edition==Edition::Steam?steamCompanyTraceCalls:gogCompanyTraceCalls;
                for(std::size_t i=0;i<CompanyTraceSiteCount;++i) {
                    auto* site=base+calls[i];
                    if(!NativeText(site) || !Readable(site,5) || site[0]!=0xe8) throw 1;
                    std::int32_t relative=0;std::memcpy(&relative,site+1,4);
                    if(site+5+relative!=reinterpret_cast<unsigned char*>(traceFunction)) throw 1;
                    s.companyTraceReturns[i]=site+5;
                }
            }
            if(s.quietSettlementRequested) {
                const auto& calls=s.edition==Edition::Steam?SteamQuietTraceCalls:GogQuietTraceCalls;
                for(std::size_t i=0;i<QuietTraceSiteCount;++i) {
                    auto* site=base+calls[i];
                    if(!NativeText(site) || !Readable(site,5) || site[0]!=0xe8) throw 1;
                    std::int32_t relative=0;std::memcpy(&relative,site+1,4);
                    if(site+5+relative!=reinterpret_cast<unsigned char*>(traceFunction)) throw 1;
                    s.quietTraceReturns[i]=site+5;
                }
            }
            if(MmHookExists(s.module,TraceHookName)!=AURIE_OBJECT_NOT_FOUND) throw 1;
        }
        if (MmHookExists(s.module,HookName)!=AURIE_OBJECT_NOT_FOUND) throw 1;
        TRoutine consoleFunction=nullptr;
        if(s.consoleRequested) {
            consoleFunction=s.ResolveConsole();
            if(!consoleFunction||MmHookExists(s.module,ConsoleHookName)!=AURIE_OBJECT_NOT_FOUND)throw 1;
        }
        owner=this;
        void* trampoline=nullptr;
        const auto status=MmCreateHook(s.module,HookName,reinterpret_cast<void*>(function),reinterpret_cast<void*>(PerfLap),&trampoline);
        const auto present=MmHookExists(s.module,HookName);
        s.owned=AurieSuccess(status)||AurieSuccess(present);
        if (!trampoline && s.owned) trampoline=MmGetHookTrampoline(s.module,HookName);
        original=Executable(trampoline)?reinterpret_cast<PFUNC_YYGMLScript>(trampoline):nullptr;
        if (!AurieSuccess(status) || !AurieSuccess(present) || !original
            || MmGetHookTrampoline(s.module,HookName)!=trampoline
            || trampoline==reinterpret_cast<void*>(function) || trampoline==reinterpret_cast<void*>(PerfLap)) throw 1;
        if(s.fastTraceRequested) {
            void* traceTrampoline=nullptr;
            const auto traceStatus=MmCreateHook(s.module,TraceHookName,reinterpret_cast<void*>(traceFunction),reinterpret_cast<void*>(DiagnosticTrace),&traceTrampoline);
            const auto tracePresent=MmHookExists(s.module,TraceHookName);
            s.traceOwned=AurieSuccess(traceStatus)||AurieSuccess(tracePresent);
            if(!traceTrampoline && s.traceOwned) traceTrampoline=MmGetHookTrampoline(s.module,TraceHookName);
            traceOriginal=Executable(traceTrampoline)?reinterpret_cast<PFUNC_YYGMLScript>(traceTrampoline):nullptr;
            if(!AurieSuccess(traceStatus) || !AurieSuccess(tracePresent) || !traceOriginal
                || MmGetHookTrampoline(s.module,TraceHookName)!=traceTrampoline
                || traceTrampoline==reinterpret_cast<void*>(traceFunction) || traceTrampoline==reinterpret_cast<void*>(DiagnosticTrace)) throw 1;
        }
        if(s.consoleRequested) {
            void* consoleTrampoline=nullptr;
            const auto consoleStatus=MmCreateHook(s.module,ConsoleHookName,reinterpret_cast<void*>(consoleFunction),reinterpret_cast<void*>(ConsoleOutput),&consoleTrampoline);
            const auto consolePresent=MmHookExists(s.module,ConsoleHookName);
            s.consoleOwned=AurieSuccess(consoleStatus)||AurieSuccess(consolePresent);
            if(!consoleTrampoline&&s.consoleOwned)consoleTrampoline=MmGetHookTrampoline(s.module,ConsoleHookName);
            consoleOriginal=Executable(consoleTrampoline)?reinterpret_cast<TRoutine>(consoleTrampoline):nullptr;
            if(!AurieSuccess(consoleStatus)||!AurieSuccess(consolePresent)||!consoleOriginal
                ||MmGetHookTrampoline(s.module,ConsoleHookName)!=consoleTrampoline
                ||consoleTrampoline==reinterpret_cast<void*>(consoleFunction)||consoleTrampoline==reinterpret_cast<void*>(ConsoleOutput))throw 1;
        }
        s.installed=true;
        s.Say(s.quietSettlementRequested?"ready markers=10 phases=35 fast_trace=1 company_trace=1 quiet_settlement=1 investment_array=1 native_perf_flags_unchanged"
            :s.fastCompanyTraceRequested?"ready markers=10 phases=35 fast_trace=1 company_trace=1 quiet_settlement=0 native_perf_flags_unchanged"
            :s.fastTraceRequested?"ready markers=10 phases=35 fast_trace=1 company_trace=0 quiet_settlement=0 native_perf_flags_unchanged"
            :"ready markers=10 phases=35 fast_trace=0 company_trace=0 quiet_settlement=0 native_perf_flags_unchanged");
        if(s.consoleRequested)s.Say("console_hook_ready policy=0 strict_string_result_native_sink_callback_guards=1");
        return true;
    } catch (...) {
        const auto removed=s.Remove();
        s.Say(removed?"unavailable diagnostic_only":"hook_retained_shutdown_required");
        return false;
    }
}
bool NativeDailyStages::Allowed() const noexcept { return impl_->allowed; }
bool NativeDailyStages::Installed() const noexcept { return impl_->installed; }
bool NativeDailyStages::SetTraceSuppression(bool enabled) {
    auto& s=*impl_;
    if(!s.installed||!s.fastTraceRequested||!s.traceOwned||!traceOriginal||owner!=this
        ||GetCurrentThreadId()!=s.thread||s.depth||activeCalls.load()||s.reportDirty
        ||!AurieSuccess(MmHookExists(s.module,TraceHookName)))return false;
    s.traceSuppressionEnabled=enabled;
    // Only the empty interval changes policy; previous reports already carry
    // their original tag and cannot be retroactively relabeled.
    s.report.traceSuppressionEnabled=enabled;return true;
}
bool NativeDailyStages::TraceSuppressionEnabled() const noexcept {return impl_->traceSuppressionEnabled;}
bool NativeDailyStages::SetConsoleSuppression(bool enabled) {
    auto& s=*impl_;
    if(!s.installed||!s.consoleRequested||!s.consoleOwned||!consoleOriginal||owner!=this
        ||GetCurrentThreadId()!=s.thread||s.depth||activeCalls.load()||s.reportDirty
        ||!AurieSuccess(MmHookExists(s.module,ConsoleHookName)))return false;
    s.consoleSuppressionEnabled=enabled;s.report.consoleSuppressionEnabled=enabled;return true;
}
bool NativeDailyStages::ConsoleSuppressionEnabled() const noexcept {return impl_->consoleSuppressionEnabled;}
void NativeDailyStages::BeginSettlement() noexcept {
    auto& s=*impl_;
    if(!s.installed || GetCurrentThreadId()!=s.thread) return;
    s.reportDirty=true;
    ++s.depth;
    if(s.depth==1) s.previous=s.finePrevious=s.Now(); else Add(s.report.nestedSettlements,1);
}
void NativeDailyStages::EndSettlement() noexcept {
    auto& s=*impl_;
    if(!s.installed || GetCurrentThreadId()!=s.thread || !s.depth) return;
    if(s.depth==1) {
        const auto now=s.Now();s.Record(DailyMarkerCount,now);s.Fine(DailyFinePhaseCount,now);
        Add(s.report.completedSettlements,1); s.previous=s.finePrevious={};
    }
    --s.depth;
}
void NativeDailyStages::Observe(void* caller,int argc,RValue** args) noexcept {
    auto& s=*impl_;
    if(!s.installed || s.depth!=1 || GetCurrentThreadId()!=s.thread) return;
    for(std::size_t i=0;i<DailyMarkerCount;++i) if(s.returns[i]==caller) {
        const auto now=s.Now();s.Record(i,now);s.Fine(CoarseFineIndices[i],now);
        s.report.seenMask|=1u<<static_cast<unsigned>(i); return;
    }
    if(caller==s.diagnosticReturn) {
        Add(s.report.diagnosticMarkers,1);
        if(argc==1 && args && args[0] && args[0]->m_Kind==VALUE_STRING) {
            const auto identity=args[0]->m_Pointer;
            for(std::size_t i=0;i<DailyFinePhaseCount;++i) if(identity==s.phaseStringIds[i]) {
                s.Fine(i,s.Now());return;
            }
        }
        Add(s.report.unknownPhaseIds,1);return;
    }
    Add(s.report.unmatchedInsideLease,1);
}
bool NativeDailyStages::SuppressDiagnosticTrace(void* caller,const RValue& result,int argc,RValue** args) noexcept {
    auto& s=*impl_;
    if(!s.installed || !s.fastTraceRequested || !s.traceOwned || s.depth!=1
        || GetCurrentThreadId()!=s.thread) return false;
    const bool diagnostic=caller==s.diagnosticTraceReturn;
    std::size_t companyIndex=CompanyTraceSiteCount;
    if(!diagnostic && s.fastCompanyTraceRequested) {
        for(std::size_t i=0;i<CompanyTraceSiteCount;++i) if(caller==s.companyTraceReturns[i]) {companyIndex=i;break;}
    }
    bool quiet=false;
    std::size_t quietIndex=QuietTraceSiteCount;
    if(!diagnostic && companyIndex==CompanyTraceSiteCount && s.quietSettlementRequested) {
        for(std::size_t i=0;i<QuietTraceSiteCount;++i) if(caller==s.quietTraceReturns[i]) {
            quiet=true;quietIndex=i;break;
        }
    }
    if(!diagnostic && companyIndex==CompanyTraceSiteCount && !quiet) return false;
    if(!s.traceSuppressionEnabled) {
        // This is a deliberate measurement passthrough, not a failed argument
        // guard. Returning false makes the detour call native trace exactly
        // once with its original arguments/result storage, unchanged.
        Add(s.report.policyPassthrough,1);return false;
    }
    // Only the pinned investment-loop site may supply an opaque ARRAY. Its
    // native trace return is unused/undefined; both editions pass global.invest.
    // Preserve all caller storage and array ownership. Every other caller
    // retains its existing string-only guard and original fallback once.
    const bool investmentSite=quiet && quietIndex==InvestmentArrayTraceSite;
    const auto decision=CheckTraceArguments(investmentSite,result,argc,args);
    const bool typed=TraceMaySuppress(decision);
    if(investmentSite) {
        if(typed) Add(s.report.investmentArrayTraceSuppressed,1);
        else {
            Add(s.report.investmentArrayTracePreserved,1);
            const auto reason=static_cast<std::size_t>(decision)-static_cast<std::size_t>(TraceGuardDecision::BadArgumentVector);
            if(reason<TracePreserveReasonCount) Add(s.report.investmentArrayPreserveReasons[reason],1);
        }
    }
    if(diagnostic) {
        if(typed) Add(s.report.diagnosticTraceSuppressed,1);
        else Add(s.report.diagnosticTracePreserved,1);
    } else if(companyIndex!=CompanyTraceSiteCount) {
        if(typed) {Add(s.report.companyTraceSuppressed,1);Add(s.report.companyTraceBySite[companyIndex],1);}
        else Add(s.report.companyTracePreserved,1);
    } else {
        if(typed) Add(s.report.quietTraceSuppressed,1);
        else Add(s.report.quietTracePreserved,1);
    }
    return typed;
}
bool NativeDailyStages::BeginLoadConsoleScope() noexcept {
    auto& s=*impl_;
    if(!s.installed||!s.consoleOwned||!consoleOriginal||owner!=this||GetCurrentThreadId()!=s.thread
        ||s.depth||s.loading)return false;
    s.loading=true;s.loadMessages=0;
    return true;
}
std::uint64_t NativeDailyStages::EndLoadConsoleScope() noexcept {
    auto& s=*impl_;
    s.loading=false;
    return s.loadMessages;
}
bool NativeDailyStages::SuppressConsole(const RValue& result,int argc,RValue* args) noexcept {
    auto& s=*impl_;
    if(!s.installed||!s.consoleRequested||!s.consoleOwned||GetCurrentThreadId()!=s.thread||(!s.loading&&s.depth!=1))return false;
    const bool typed=argc==1&&args&&Readable(args,sizeof(RValue))&&args[0].m_Kind==VALUE_STRING&&args[0].m_Pointer
        &&result.m_Kind==VALUE_UNDEFINED&&!result.m_Pointer&&!result.m_Flags;
    // Large debug strings can block the game thread during restore.
    // Leave the logger, file outputs and settlement policy alone.
    if(s.loading&&!s.depth){
        if(!typed||!s.StockConsoleSink(true))return false;
        Add(s.loadMessages,1);
        return true;
    }
    if(!s.consoleSuppressionEnabled||!typed||!s.StockConsoleSink()) {Add(s.report.consolePreserved,1);return false;}
    // Only console output is omitted. Original trace, optional logger callbacks,
    // profiling counters, file logging and all native simulation still run.
    Add(s.report.consoleSuppressed,1);return true;
}
StageReport NativeDailyStages::TakeReport() noexcept {
    auto& s=*impl_;
    if(!s.installed || s.depth || GetCurrentThreadId()!=s.thread) return {};
    const auto report=s.report;s.report={};s.report.traceSuppressionEnabled=s.traceSuppressionEnabled;
    s.report.consoleSuppressionEnabled=s.consoleSuppressionEnabled;
    s.reportDirty=false;return report;
}
bool NativeDailyStages::CanShutdown() const noexcept {
    const auto& s=*impl_;
    return !activeCalls.load() && !s.depth && (owner!=this || GetCurrentThreadId()==s.thread);
}
bool NativeDailyStages::Shutdown() {
    if (!CanShutdown()) return false;
    auto& s=*impl_; s.allowed=false;
    return owner==this?s.Remove():true;
}
} // namespace stonks::timing
