#include "native-save-evidence.hpp"
#include "../day-transition/native-save-timing.hpp"
#include <intrin.h>
#include <bcrypt.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <vector>
#include <bit>
#pragma comment(lib,"bcrypt.lib")

namespace stonks::saveevidence {
using namespace YYTK;using namespace Aurie;
namespace {
bool Readable(const void* p,std::size_t length)noexcept{
    auto cursor=reinterpret_cast<std::uintptr_t>(p);if(!cursor||length>savewitness::MaxPayload||cursor>UINTPTR_MAX-length)return false;
    const auto finish=cursor+length;while(cursor<finish){MEMORY_BASIC_INFORMATION m{};
        if(!VirtualQuery(reinterpret_cast<void*>(cursor),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
        const auto access=m.Protect&255;if(access!=PAGE_READONLY&&access!=PAGE_READWRITE&&access!=PAGE_WRITECOPY
            &&access!=PAGE_EXECUTE_READ&&access!=PAGE_EXECUTE_READWRITE&&access!=PAGE_EXECUTE_WRITECOPY)return false;
        auto end=reinterpret_cast<std::uintptr_t>(m.BaseAddress)+m.RegionSize;if(end<=cursor)return false;cursor=std::min(end,finish);}
    return true;
}
// SEH is isolated from all C++ objects with destructors. No captured native
// pointer survives this immediate copy. VirtualQuery alone is not a read lease.
bool Copy(void* to,const void* from,std::size_t n)noexcept{
    if(!Readable(from,n))return false;
    __try{std::memcpy(to,from,n);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool CString(const char* from,char* to,std::size_t capacity,std::size_t& length)noexcept{
    length=0;if(!from||!to||!capacity)return false;
    for(std::size_t i=0;i<capacity;++i){char c=0;if(!Copy(&c,from+i,1))return false;to[i]=c;if(!c){length=i;return true;}}return false;
}
bool Text(const void* p)noexcept{
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));MEMORY_BASIC_INFORMATION m{};
    if(!p||!VirtualQuery(p,&m,sizeof(m))||m.State!=MEM_COMMIT||m.Type!=MEM_IMAGE||m.AllocationBase!=base
        ||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;
    auto access=m.Protect&255;if(access!=PAGE_EXECUTE&&access!=PAGE_EXECUTE_READ&&access!=PAGE_EXECUTE_READWRITE&&access!=PAGE_EXECUTE_WRITECOPY)return false;
    IMAGE_DOS_HEADER dos{};if(!Copy(&dos,base,sizeof(dos))||dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<=0||dos.e_lfanew>1048576)return false;
    IMAGE_NT_HEADERS64 nt{};if(!Copy(&nt,base+dos.e_lfanew,sizeof(nt))||nt.Signature!=IMAGE_NT_SIGNATURE||nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC||nt.FileHeader.NumberOfSections>96)return false;
    const auto offset=static_cast<std::uint64_t>(reinterpret_cast<const unsigned char*>(p)-base);
    auto* sections=base+dos.e_lfanew+4+sizeof(IMAGE_FILE_HEADER)+nt.FileHeader.SizeOfOptionalHeader;
    for(unsigned i=0;i<nt.FileHeader.NumberOfSections;++i){IMAGE_SECTION_HEADER section{};
        if(!Copy(&section,sections+i*sizeof(section),sizeof(section)))return false;
        if(!std::memcmp(section.Name,".text\0\0\0",8)&&(section.Characteristics&IMAGE_SCN_MEM_EXECUTE)
            &&offset>=section.VirtualAddress&&offset-section.VirtualAddress<section.Misc.VirtualSize)return true;}return false;
}
bool CodePointer(const void* p)noexcept{MEMORY_BASIC_INFORMATION m{};if(!p||!VirtualQuery(p,&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;
    auto a=m.Protect&255;return a==PAGE_EXECUTE||a==PAGE_EXECUTE_READ||a==PAGE_EXECUTE_READWRITE||a==PAGE_EXECUTE_WRITECOPY;}
bool Name(const char* p,const char* expected)noexcept{std::array<char,128> copied{};auto n=std::strlen(expected);return n<copied.size()&&Copy(copied.data(),p,n+1)&&!std::memcmp(copied.data(),expected,n+1);}
template<class T>bool Nonzero(const T& k){return std::any_of(k.begin(),k.end(),[](auto n){return n!=0;});}
std::optional<double> Numeric(const RValue& v){
    double n=0;if(v.m_Kind==VALUE_REAL)n=v.m_Real;else if(v.m_Kind==VALUE_INT32)n=v.m_i32;
    else if(v.m_Kind==VALUE_INT64){if(v.m_i64>static_cast<std::int64_t>(hostopening::MaxExactId)||v.m_i64< -static_cast<std::int64_t>(hostopening::MaxExactId))return {};n=static_cast<double>(v.m_i64);}else return {};
    return std::isfinite(n)?std::optional<double>(n):std::nullopt;
}
std::optional<std::int64_t> Integer(const RValue& v){auto n=Numeric(v);if(!n||std::floor(*n)!=*n||std::fabs(*n)>static_cast<double>(hostopening::MaxExactId))return {};return static_cast<std::int64_t>(*n);}
bool Flag(const RValue& v){if(v.m_Kind==VALUE_BOOL){auto n=v.ToDouble();if(n!=0&&n!=1)throw 1;return n==1;}
    auto n=Numeric(v);if(!n||(*n!=0&&*n!=1))throw 1;return *n==1;}
std::optional<std::int64_t> InstanceId(const RValue& v){if(v.m_Kind==VALUE_REF){auto n=v.ToInt64();if(n>=0&&static_cast<std::uint64_t>(n)<=hostopening::MaxExactId)return n;return {};}return Integer(v);}
bool Digest(const std::string& bytes,hostopening::Digest& out){return bytes.size()<=hostopening::MaxEncodedBytes&&BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,
    reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),out.data(),static_cast<ULONG>(out.size()))>=0;}
bool Prefix(void* p,const char* hex){std::array<unsigned char,16> actual{},expected{};if(!Copy(actual.data(),p,actual.size()))return false;
    auto nib=[](char c)->unsigned{return c>='0'&&c<='9'?c-'0':c-'a'+10;};for(unsigned i=0;i<16;++i)expected[i]=static_cast<unsigned char>((nib(hex[i*2])<<4)|nib(hex[i*2+1]));return actual==expected;}
void RequireDisposableProfile(bool steam,bool retained=false,bool continuation=false,bool deferred=false){
    namespace fs=std::filesystem;
    wchar_t image[32768]{},tag[32]{},local[1024]{},roaming[1024]{};
    const auto im=GetModuleFileNameW(nullptr,image,32768),n=GetEnvironmentVariableW(L"STONKS_DEV_TEST_NAMESPACE",tag,32);
    if(!im||im>=32768||!n||n>12)throw 1;const std::wstring suffix(tag,n);
    if(suffix.front()<L'a'||suffix.front()>L'z'||suffix.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789-")!=suffix.npos)throw 1;
    const auto root=fs::weakly_canonical(fs::path(image).parent_path());
    const auto flag=root/L"native-full-create.enabled",openingFlag=root/L"native-full-opening.enabled";
    if(root.filename()!=((steam?L"smoke-steam-":L"smoke-gog-")+suffix)||root.parent_path().filename()!=L"build"
        ||!fs::is_regular_file(flag)||!fs::is_regular_file(openingFlag))throw 1;
    const auto ln=GetEnvironmentVariableW(L"LOCALAPPDATA",local,1024),rn=GetEnvironmentVariableW(L"APPDATA",roaming,1024);
    if(!ln||ln>=1024||!rn||rn>=1024)throw 1;
    const auto l=fs::weakly_canonical(fs::path(local)),r=fs::weakly_canonical(fs::path(roaming)),profile=l.parent_path(),native=l/L"STONKS_9800";
    if(l.filename()!=L"l"||r!=profile/L"r"||profile.parent_path()!=root.parent_path()/L"p"
        ||profile.filename().wstring().rfind((steam?L"s-":L"g-")+suffix+L"-",0)!=0)throw 1;
    for(const auto& p:{root,flag,openingFlag,profile,l,r,native}){const auto a=GetFileAttributesW(p.c_str());if(a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT))throw 1;}
    if(retained){const auto marker=root/L"native-retained-characters.enabled";const auto a=GetFileAttributesW(marker.c_str());
        if(!fs::is_regular_file(marker)||a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT))throw 1;}
    if(continuation){const auto marker=root/L"native-retained-continuation.enabled";const auto a=GetFileAttributesW(marker.c_str());
        if(!retained||!fs::is_regular_file(marker)||a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT))throw 1;}
    if(deferred){const auto marker=root/L"native-retained-deferred.enabled";const auto a=GetFileAttributesW(marker.c_str());
        if(!retained||!continuation||!fs::is_regular_file(marker)||a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT))throw 1;}
    for(const auto& entry:fs::directory_iterator(native)){const auto a=GetFileAttributesW(entry.path().c_str());
        if(a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT)||!entry.is_regular_file()||entry.file_size()>1048576)throw 1;
        const auto name=entry.path().filename();
        if(name!=L"settings.ini"&&name!=L"stonks.9800"&&name!=L"skin_unlocks.9800")throw 1;
    }
}
}

struct NativeSaveEvidence::Impl {
    struct Hook {void* source=nullptr;void* original=nullptr;HANDLE ready=nullptr;std::string name;};
    struct WorkerState {
        savewitness::NativeSaveWitness witness;savewitness::Pins writePins;savewitness::Ticket ticket;
        std::atomic<bool> workerFailure{false},captureEnabled{true};
        WorkerState(DWORD thread,hostopening::Edition edition):witness(thread),writePins(*savewitness::NativePins(edition)){}
    };
    struct State:WorkerState {
        hostopening::Provenance provenance;checkpoint::Context context;checkpoint::Stamp stamp;
        checkpoint::NativeSaveCheckpoint observer;
        checkpoint::Pins pins;
        bool sealed=false,invalidated=false;std::uint64_t serial=0,gostart=0,save=0,index=0,disposition=0,async=0,alarm=0;
        std::optional<std::uint64_t> indexGroup,worldJob,latestIndex;
        std::optional<std::uint64_t> readbackAttempted;
        checkpoint::AsyncFields asyncFields;std::optional<savewitness::Completion> completedIndex;
        savewitness::Result writeResult;
        std::unique_ptr<worldwitness::NativeWorldSaveWitness> worldWitness;
        hostopening::Key sealedOpeningReceipt{};
        hostopening::Digest sealedOpeningFingerprint{};
        std::optional<worldwitness::Submission> worldSubmission;
        std::optional<worldwitness::CommitIndex> worldCommit;
        std::optional<worldwitness::IndexRow> worldRow,pendingBeforeCommit;
        std::optional<worldwitness::CommittedIndexRow> committedBeforeIndex;
        std::optional<checkpoint::AsyncFields> completedWorld;
        worldwitness::Result worldResult;
        savewitness::Code worldCode=savewitness::Code::Pending;
        bool worldFailed=false,worldAttempted=false;
        State(DWORD thread,const hostopening::Provenance& p,const std::string& slot):WorkerState(thread,p.edition),provenance(p),observer(thread){
            context={p.world,p.session,p.host,p.creationEpoch,p.controllerId,slot,p.edition};
            stamp={p.world,p.session,p.host,p.creationEpoch,p.controllerId,context.slot};pins=*checkpoint::NativePins(p.edition);writePins=*savewitness::NativePins(p.edition);
        }
        std::uint64_t Next(){if(serial==hostopening::MaxExactId){observer.Invalidate();return 0;}return ++serial;}
    };
    struct ClientState:WorkerState {
        clientcheckpoint::Context context;clientwallet::CompletedFrontier frontier;
        std::optional<hostcheckpoint::Source> hostSource;
        std::optional<hostcheckpoint::Observation> hostObservation;
        clientcheckpoint::Observer observer;clientcheckpoint::NativeClientCheckpointWitness files;
        checkpoint::Pins pins;bool save=false,index=false,commit=false,async=false;
        bool ScriptActive(unsigned which)const noexcept{return which==0?save:which==1?commit:which==3?index:false;}
        std::optional<clientcheckpoint::PrivateReadback> privateReadback;
        std::optional<worldwitness::IndexRow> row,pendingBeforeCommit;
        std::optional<worldwitness::CommittedIndexRow> committedBeforeIndex;
        std::optional<std::uint64_t> indexGroup;
        std::optional<worldwitness::CommitIndex> commitFact;
        checkpoint::AsyncFields asyncFields;std::optional<checkpoint::AsyncFields> worldCompleted;
        std::optional<savewitness::Completion> indexCompleted;
        std::optional<clientcheckpoint::Observation> observation;
        const char* verificationStage="native_boundary";
        ClientState(DWORD thread,clientcheckpoint::Context c,clientwallet::CompletedFrontier f):WorkerState(thread,c.edition),context(std::move(c)),frontier(std::move(f)),observer(context),files(thread,witness,context),pins(*checkpoint::NativePins(context.edition)){}
        ClientState(DWORD thread,const hostcheckpoint::Source& source,std::uint64_t serial):WorkerState(thread,source.edition),context(*hostcheckpoint::WitnessOwner(source,serial)),hostSource(source),observer(source,serial),files(thread,witness,source,serial),pins(*checkpoint::NativePins(source.edition)){}
        bool Complete()const noexcept{return observation.has_value()||hostObservation.has_value();}
        void Fail(savewitness::Code c=savewitness::Code::ConflictingEvidence)noexcept{observer.Fail(c);captureEnabled.store(false);observation.reset();hostObservation.reset();}
    };
    struct WorkerScope {std::shared_ptr<WorkerState> state;savewitness::Token token;WorkerScope* previous=nullptr;bool owned=false;};
    static inline Impl* owner=nullptr;
    static inline std::array<Hook,9> hooks;
    static inline std::atomic<unsigned> active{0};
    static thread_local WorkerScope* worker;
    struct Call {Call(){active.fetch_add(1,std::memory_order_acq_rel);}~Call(){active.fetch_sub(1,std::memory_order_acq_rel);}};
    AurieModule* module;AurieModule* hookOwner=nullptr;AurieModule* yyModule=nullptr;
    HMODULE coreImage=nullptr,yyImage=nullptr,selfImage=nullptr;
    hostopening::Edition edition;YYTKInterface* engine=nullptr;std::atomic<DWORD> thread{0};
    bool lifetime=false,installed=false,attached=false,worldEnabled=false;std::atomic<Stage> stage{Stage::Disabled};
    std::atomic<bool> aborted{false};
    std::atomic<std::shared_ptr<State>> state;
    std::atomic<std::shared_ptr<ClientState>> clientState;
    ClientCheckpointProvider clientProvider;std::filesystem::path clientRoot;bool automaticClientSaves=false;
    const char* clientPreparationStage="not_requested";
    HostCheckpointProvider hostProvider;HostCheckpointCut hostCut;QueueMonthlySave queueMonthly,queueClientMonthly;
    std::filesystem::path hostRoot;std::uint64_t hostCaptureSerial=0;
    struct DisposableScope {CInstance* controller=nullptr;YYObjectBase* global=nullptr;std::int64_t id=-1;DisposableSaveResult result;
        std::optional<hostopening::GenerationIdentity> retainedCreation;bool deferredConstruction=false;};
    std::optional<DisposableScope> disposable;
    bool disposableAttempted=false;
    hostopening::detail::CreationCustody retainedCustody;
    hostopening::detail::CreationCustody constructedCustody;
    std::atomic<bool> disposableActive{false},disposableRejected{false};
    struct RetainedExecution {CInstance* controller=nullptr;YYObjectBase* global=nullptr;std::int64_t id=-1;
        hostopening::GenerationIdentity identity;bool construction=false;};
    std::optional<RetainedExecution> retainedExecution;
    std::atomic<bool> retainedExecutionActive{false};
    std::atomic<unsigned> retainedSaveBoundaries{0};std::atomic<int> retainedFirstSaveScript{-1};
    bool retainedExecutionFailed=false;
    explicit Impl(AurieModule* m,hostopening::Edition e):module(m),edition(e){}
    bool EngineThread()const{return thread&&GetCurrentThreadId()==thread;}
    void Abort(State* s)noexcept{aborted.store(true);if(s){s->captureEnabled.store(false);s->observer.Invalidate();s->writeResult.fileGenerationMatched=false;}stage=Stage::Unavailable;}
    AurieModule* ModuleByBase(HMODULE expected){auto* current=g_ArInitialImage;if(!current)return nullptr;
        for(unsigned i=0;i<256;++i){if(Internal::MdpGetModuleBaseAddress(current)==expected)return current;
            AurieModule* next=nullptr;if(!AurieSuccess(Internal::MdpGetNextModule(current,next))||!next||next==g_ArInitialImage)return nullptr;current=next;}return nullptr;}
    std::uint64_t Rva(const void* p)const{return static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(p)-reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr)));}
    std::array<std::uint64_t,7> Entries()const{
        if(edition==hostopening::Edition::Gog)return {0xcef2e0,0xcca990,0xccc1f0,0xcc1830,0xcc02f0,0x24faec0,0x24fb5b0};
        return {0xceef60,0xcca610,0xccbe70,0xcc14b0,0xcbff70,0x24f8870,0x24f8f60};
    }
    static void* Original(unsigned i)noexcept{
        // Pre-entrypoint-only installation is the publication barrier. The gate
        // additionally prevents any early entry from skipping an original.
        auto& h=hooks[i];WaitForSingleObject(h.ready,INFINITE);return h.original;
    }
    RValue Global(const char* name){if(!Flag(engine->CallBuiltin("variable_global_exists",{RValue(name)})))throw 1;return engine->CallBuiltin("variable_global_get",{RValue(name)});}
    std::int64_t GlobalId(const char* name){auto id=Integer(Global(name));if(!id)throw 1;return *id;}
    bool GlobalFlag(const char* name){return Flag(Global(name));}
    std::string BoundedString(const RValue& value,std::size_t maximum){
        if(value.m_Kind!=VALUE_STRING||maximum>255)throw 1;
        std::array<char,256> copied{};std::size_t size=0;
        if(!CString(value.ToCString(),copied.data(),maximum+1,size))throw 1;return {copied.data(),size};
    }
    bool OwnSaveHook(){const auto& h=hooks[0];return installed&&attached&&hookOwner&&h.source&&h.original&&h.ready
        &&WaitForSingleObject(h.ready,0)==WAIT_OBJECT_0&&CodePointer(h.original)&&h.original!=h.source
        &&MmHookExists(hookOwner,h.name)==AURIE_SUCCESS&&MmGetHookTrampoline(hookOwner,h.name)==h.original
        &&h.source==reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+Entries()[0]&&ScriptMetadata(0);}
    bool OwnRetainedSaveHooks(){
        if(!worldEnabled||!OwnSaveHook())return false;
        for(const auto i:{1u,2u,3u,4u,8u}){const auto& h=hooks[i];
            if(!h.source||!h.original||!h.ready||WaitForSingleObject(h.ready,0)!=WAIT_OBJECT_0
                ||!CodePointer(h.original)||h.source==h.original
                ||MmHookExists(hookOwner,h.name)!=AURIE_SUCCESS||MmGetHookTrampoline(hookOwner,h.name)!=h.original||!ScriptMetadata(i))return false;}
        return true;
    }
    void RequireDisposableIdentity(CInstance* controller,YYObjectBase* global,std::int64_t expectedId,bool preparationRoots=true){
        if(!EngineThread()||!engine||!controller||!global||expectedId<100000||expectedId>INT32_MAX)throw 1;
        CInstance* actualGlobal=nullptr;if(!AurieSuccess(engine->GetGlobalInstance(&actualGlobal))||reinterpret_cast<void*>(actualGlobal)!=global)throw 1;
        auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));const bool steam=edition==hostopening::Edition::Steam;
        YYObjectBase* primary=nullptr;YYObjectBase* exposed=nullptr;
        if(!Copy(&primary,base+(steam?0x3630e50:0x3634ca0),sizeof(primary))||!Copy(&exposed,base+(steam?0x3630d40:0x3634b90),sizeof(exposed))
            ||primary!=global||exposed!=global)throw 1;
        RValue id,type;if(!AurieSuccess(engine->GetBuiltin("id",controller,NULL_INDEX,id))||InstanceId(id)!=expectedId
            ||!AurieSuccess(engine->GetBuiltin("object_index",controller,NULL_INDEX,type)))throw 1;
        const auto control=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        const auto actualType=InstanceId(type),expectedType=InstanceId(control);
        if(!actualType||!expectedType||actualType!=expectedType||Integer(engine->CallBuiltin("instance_number",{control}))!=1
            ||InstanceId(engine->CallBuiltin("instance_find",{control,RValue(0)}))!=expectedId)throw 1;
        for(const char* marker:{"__stonksmp_full_create_started","__stonksmp_full_create_returned"}){
            if(!Flag(engine->CallBuiltin("variable_instance_exists",{id,RValue(marker)}))
                ||Integer(engine->CallBuiltin("variable_instance_get",{id,RValue(marker)}))!=1)throw 1;
        }
        // Completed retained custody and the persistent runtime owner replace
        // these preparation-only roots after Seal. All native identity/alias
        // checks above remain mandatory; callers must first match that custody.
        if(!preparationRoots)return;
        auto held=engine->CallBuiltin("variable_instance_get",{id,RValue("__stonksmp_native_global_owned")});
        auto roots=engine->CallBuiltin("variable_instance_get",{id,RValue("__stonksmp_native_global_roots")});std::size_t size=0;
        if(held.m_Kind!=VALUE_OBJECT||held.m_Pointer!=global||roots.m_Kind!=VALUE_ARRAY||!AurieSuccess(engine->GetArraySize(roots,size))||size!=2)throw 1;
        RValue* original=nullptr;RValue* owned=nullptr;
        if(!AurieSuccess(engine->GetArrayEntry(roots,0,original))||!Readable(original,sizeof(*original))||original->m_Kind!=VALUE_OBJECT
            ||!original->m_Pointer||original->m_Pointer==global||!AurieSuccess(engine->GetArrayEntry(roots,1,owned))||!Readable(owned,sizeof(*owned))
            ||owned->m_Kind!=VALUE_OBJECT||owned->m_Pointer!=global)throw 1;
    }
    RValue& DeferDisposableSave(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args,std::uint64_t caller){
        if(!EngineThread()){disposableRejected.store(true);return result;}
        if(!disposable){disposableRejected.store(true);result=RValue();return result;}auto& scope=*disposable;
        ++scope.result.calls;scope.result.stage="fixed_save_call";
        try{
            if(scope.result.calls!=1||self!=scope.controller||other!=scope.controller
                ||caller!=(edition==hostopening::Edition::Gog?0x87e45cu:0x87db3cu)||!OwnSaveHook())throw 1;
            RequireDisposableIdentity(scope.controller,scope.global,scope.id,!scope.deferredConstruction);
            if(argc!=3||!Readable(args,3*sizeof(*args)))throw 1;
            for(unsigned i=0;i<3;++i)if(!Readable(args[i],sizeof(RValue)))throw 1;
            scope.result.stage="fixed_save_arguments";
            auto slot=BoundedString(*args[0],12),prefix=BoundedString(*args[1],8);
            if(!slot.empty()){
                if(slot.size()<10||slot.compare(0,9,"saveslot_")||!std::all_of(slot.begin()+9,slot.end(),[](unsigned char c){return c>='0'&&c<='9';})
                    ||(slot.size()>10&&slot[9]=='0'))throw 1;
            }
            if(prefix!="auto")throw 1;
            const auto option=Numeric(*args[2]);
            if(args[2]->m_Kind!=VALUE_UNDEFINED&&(!option||*option!=0))throw 1;
            scope.result.intent=DisposableSaveIntent{std::move(slot),std::move(prefix),static_cast<int>(args[2]->m_Kind)};
            scope.result.stage="fixed_save_intent_deferred";
        }catch(...){disposableRejected.store(true);scope.result.rejected=true;}
        // Original Gostart does not use the savegame return value. The typed
        // intent is observation only; no writer/index/async work is submitted.
        result=RValue();return result;
    }
    RValue StructField(const RValue& object,const char* field){
        if(object.m_Kind!=VALUE_OBJECT||!Flag(engine->CallBuiltin("is_struct",{object}))
            ||!Flag(engine->CallBuiltin("variable_struct_exists",{object,RValue(field)})))throw 1;
        return engine->CallBuiltin("variable_struct_get",{object,RValue(field)});
    }
    RValue MapValue(const RValue& map,const std::string& key){
        if(map.m_Kind!=VALUE_REF&&map.m_Kind!=VALUE_REAL&&map.m_Kind!=VALUE_INT32&&map.m_Kind!=VALUE_INT64)throw 1;
        if(!Flag(engine->CallBuiltin("ds_exists",{map,RValue(1.0)}))||!Flag(engine->CallBuiltin("ds_map_exists",{map,RValue(key)})))throw 1;
        return engine->CallBuiltin("ds_map_find_value",{map,RValue(key)});
    }
    worldwitness::IndexRow PendingRow(State& s,const std::string& actualMainPath){
        const auto pending=Global("savedb_pending_save");worldwitness::IndexRow row;
        row.slot=BoundedString(StructField(pending,"slot"),12);row.prefix=BoundedString(StructField(pending,"prefix"),32);
        const auto idx=Integer(StructField(pending,"idx")),seq=Integer(StructField(pending,"seq"));
        if(!idx||*idx<0||!seq||*seq<0||row.slot!=s.context.slot||row.prefix!="auto")throw 1;
        row.index=static_cast<std::uint64_t>(*idx);row.sequence=static_cast<std::uint64_t>(*seq);row.relativeMainPath=actualMainPath;return row;
    }
    worldwitness::CommittedIndexRow CommittedRow(const worldwitness::IndexRow& row){
        auto cache=Global("savedb_cache");std::size_t size=0;RValue* map=nullptr;
        if(cache.m_Kind!=VALUE_ARRAY||!AurieSuccess(engine->GetArraySize(cache,size))||size!=7
            ||!AurieSuccess(engine->GetArrayEntry(cache,4,map))||!map)throw 1;
        worldwitness::CommittedIndexRow out;out.sectionKey=row.slot;
        const auto head=row.slot+"/";if(!row.relativeMainPath.starts_with(head)||!row.relativeMainPath.ends_with(".save"))throw 1;
        const auto tail=row.relativeMainPath.substr(head.size(),row.relativeMainPath.size()-head.size()-5);
        if(tail!=row.prefix+"_"+std::to_string(row.index))throw 1;out.sequenceKey=tail+"_seq";
        const auto section=MapValue(*map,out.sectionKey);const auto pairs=StructField(section,"pairs");
        const auto pair=MapValue(pairs,out.sequenceKey);out.rawSequenceValue=BoundedString(StructField(pair,"val"),16);return out;
    }
    void WorldFailure(State& s,savewitness::Code code)noexcept{s.worldFailed=true;s.worldCode=code;s.worldResult.fileSetGenerationsMatched=false;}
    void TryWorld(State& s){
        if(!worldEnabled||s.worldFailed||s.worldAttempted)return;
        const auto& facts=s.observer.Evidence();
        if(!s.writeResult.fileGenerationMatched||!s.observer.CanRelease()||!facts.worldHandlerReturned||!facts.worldCommitReturned||!facts.alarm1Returned||!s.completedWorld)return;
        if(!ControllerMatches(s)){WorldFailure(s,savewitness::Code::ConflictingEvidence);return;}
        s.worldAttempted=true;if(!s.worldWitness){WorldFailure(s,savewitness::Code::MissingCompletion);return;}
        s.worldResult=s.worldWitness->Verify({*s.completedWorld,facts.worldHandlerReturned,facts.worldCommitReturned,facts.alarm1Returned});
        s.worldCode=s.worldResult.code;if(!s.worldResult.fileSetGenerationsMatched)WorldFailure(s,s.worldCode);
    }
    bool ControllerMatches(const State& s){auto object=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        if(Numeric(engine->CallBuiltin("instance_number",{object}))!=1.0)return false;
        auto control=engine->CallBuiltin("instance_find",{object,RValue(0)});
        auto id=InstanceId(engine->CallBuiltin("variable_instance_get",{control,RValue("id")}));return id&&*id==s.provenance.controllerId;}
    bool CursorMatches(CInstance* self){RValue actual;if(!AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,actual)))return false;
        auto id=InstanceId(actual);if(!id)return false;auto object=engine->CallBuiltin("asset_get_index",{RValue("o_cursor")});
        if(Numeric(engine->CallBuiltin("instance_number",{object}))!=1.0)return false;
        auto cursor=engine->CallBuiltin("instance_find",{object,RValue(0)});
        return InstanceId(engine->CallBuiltin("variable_instance_get",{cursor,RValue("id")}))==id;}
    checkpoint::AsyncFields Async(){RValue map;if(!AurieSuccess(engine->GetBuiltin("async_load",nullptr,NULL_INDEX,map)))throw 1;
        if(map.m_Kind!=VALUE_REF&&map.m_Kind!=VALUE_REAL&&map.m_Kind!=VALUE_INT32&&map.m_Kind!=VALUE_INT64)throw 1;
        if(!Flag(engine->CallBuiltin("ds_exists",{map,RValue(1.0)})))throw 1;
        auto id=Integer(engine->CallBuiltin("ds_map_find_value",{map,RValue("id")}));if(!id||*id<0)throw 1;
        return {static_cast<std::uint64_t>(*id),Numeric(engine->CallBuiltin("ds_map_find_value",{map,RValue("status")})),Numeric(engine->CallBuiltin("ds_map_find_value",{map,RValue("error")}))};}
    bool PrepareClientCheckpoint(unsigned expectedActive){
        clientPreparationStage="runtime_boundary";
        if(disposableAttempted||!retainedCustody.Empty()||!constructedCustody.Empty()||!installed||!attached||!worldEnabled||!EngineThread()||active.load()!=expectedActive||!clientProvider)return false;
        clientPreparationStage="previous_checkpoint";
        if(auto previous=clientState.load();previous&&previous->observer.BlocksRuntime(previous->observation.has_value()))return false;
        clientPreparationStage="creation_checkpoint";
        if(auto creation=state.load();creation&&(creation->captureEnabled.load()||!creation->observer.CanRelease()))return false;
        clientPreparationStage="trade_frontier";
        const auto f=clientProvider();if(!f)return false;
        clientPreparationStage="frontier_binding";
        const auto context=clientcheckpoint::Bind(*f,edition);if(!context)return false;
        auto client=std::make_shared<ClientState>(thread,*context,*f);
        clientPreparationStage="native_character";
        if(!ClientCurrent(*client))return false;
        clientPreparationStage="native_save_queue";
        if(GlobalId("savedb_saveid")!=-1||GlobalFlag("savedb_save_pending")||GlobalFlag("savedb_switch_commit_pending"))return false;
        const checkpoint::Context witnessOwner{context->world,context->session,context->player,clientcheckpoint::WitnessEpoch(*context),context->controller,context->slot,context->edition};
        clientPreparationStage="file_witness";
        const auto armed=client->witness.Arm(witnessOwner,clientRoot);if(armed.code!=savewitness::Code::Accepted)return false;
        client->ticket=armed.ticket;clientState.store(std::move(client),std::memory_order_release);clientPreparationStage="armed";return true;
    }
    bool PrepareHostCheckpoint(unsigned expectedActive){
        if(disposableAttempted||!retainedCustody.Empty()||!constructedCustody.Empty()||!installed||!attached||!worldEnabled||!EngineThread()||active.load()!=expectedActive||!hostProvider||hostCaptureSerial==hostopening::MaxExactId)return false;
        if(auto previous=clientState.load();previous&&(!previous->hostSource||(!previous->Complete()&&!previous->observer.Evidence().failed)))return false;
        if(auto creation=state.load();creation&&(creation->captureEnabled.load()||!creation->observer.CanRelease()))return false;
        const auto source=hostProvider();if(!source||source->edition!=edition||!hostcheckpoint::Valid(*source))return false;
        if(GlobalId("savedb_saveid")!=-1||GlobalFlag("savedb_save_pending")||GlobalFlag("savedb_switch_commit_pending"))return false;
        auto captured=std::make_shared<ClientState>(thread,*source,++hostCaptureSerial);if(!ClientCurrent(*captured))return false;
        const auto& c=captured->context;const checkpoint::Context saveOwner{c.world,c.session,c.player,c.frontierOrdinal,c.controller,c.slot,c.edition};
        const auto armed=captured->witness.Arm(saveOwner,hostRoot);if(armed.code!=savewitness::Code::Accepted)return false;
        captured->ticket=armed.ticket;
        if(hostCut&&(!hostCut(*source,armed.ticket)||hostProvider()!=source))return false;
        clientState.store(std::move(captured),std::memory_order_release);return true;
    }
    bool ClientCurrent(const ClientState& s){
        if(s.hostSource){if(!hostProvider)return false;const auto source=hostProvider();if(!source||!hostcheckpoint::SameOwner(*source,*s.hostSource))return false;}
        else{if(!clientProvider)return false;const auto f=clientProvider();if(!f)return false;const auto c=clientcheckpoint::Bind(*f,edition);if(!c||*c!=s.context)return false;}
        const auto type=engine->CallBuiltin("asset_get_index",{RValue("o_control")});if(Numeric(engine->CallBuiltin("instance_number",{type}))!=1.0)return false;const auto self=engine->CallBuiltin("instance_find",{type,RValue(0)});const auto id=InstanceId(engine->CallBuiltin("variable_instance_get",{self,RValue("id")}));
        return id&&*id==s.context.controller&&BoundedString(Global("current_save_slot"),12)==s.context.slot;
    }
    clientcheckpoint::PrivateReadback ClientPrivate(const ClientState& client){
        clientcheckpoint::PrivateReadback out;const auto cell=[&](const RValue& v){const auto n=Numeric(v);if(!n||(!(client.hostSource&&v.m_Kind==VALUE_REAL)&&std::abs(*n)>static_cast<double>(hostopening::MaxExactId)))throw 1;return clientcheckpoint::Number{static_cast<std::uint64_t>(v.m_Kind),std::bit_cast<std::uint64_t>(*n)};};
        for(const auto* name:clientcheckpoint::ScalarNames){const auto value=Global(name);out.fields.push_back({name,false,{cell(value)}});}
        for(const auto* name:clientcheckpoint::ArrayNames){auto array=Global(name);std::size_t count=0;if(array.m_Kind!=VALUE_ARRAY||!AurieSuccess(engine->GetArraySize(array,count))||!count||count>256)throw 1;clientcheckpoint::Field f{name,true,{}};f.values.reserve(count);for(std::size_t i=0;i<count;++i){RValue* value=nullptr;if(!AurieSuccess(engine->GetArrayEntry(array,i,value))||!value)throw 1;f.values.push_back(cell(*value));}out.fields.push_back(std::move(f));}
        const auto hash=client.hostSource?clientcheckpoint::FingerprintHostPrivate(out.fields):clientcheckpoint::Fingerprint(out.fields);if(!hash)throw 1;out.fingerprint=*hash;return out;
    }
    bool SerializedHostSourceCurrent(const ClientState& s){
        if(!s.hostSource)return true;if(!hostProvider)return false;const auto now=hostProvider();return now&&*now==*s.hostSource;
    }
    worldwitness::IndexRow ClientPending(const ClientState& s,const std::string& path){
        const auto p=Global("savedb_pending_save");worldwitness::IndexRow row;row.slot=BoundedString(StructField(p,"slot"),12);row.prefix=BoundedString(StructField(p,"prefix"),32);const auto index=Integer(StructField(p,"idx")),seq=Integer(StructField(p,"seq"));
        if(!index||*index<0||!seq||*seq<0||row.slot!=s.context.slot||(row.prefix!="auto"&&row.prefix!="manual"&&row.prefix!="quick"))throw 1;row.index=static_cast<std::uint64_t>(*index);row.sequence=static_cast<std::uint64_t>(*seq);row.relativeMainPath=path;return row;
    }
    bool BeforeClientScript(unsigned which,ClientState& s,std::uint64_t caller){
        if(!EngineThread()||s.observer.Evidence().failed||s.Complete())return false;
        if(which==0){if(!CodePointer(reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr))+caller))||!ClientCurrent(s))return false;if(!s.observer.BeforeSave(s.pins.saveEntry,caller))return false;s.save=true;return true;}
        if(which==8)return s.save&&caller==(edition==hostopening::Edition::Gog?0xcf0b9a:0xcf081a);
        if(which==1){if(!s.async||!s.observer.WorldJob()||s.asyncFields.id!=*s.observer.WorldJob())return false;if(!s.observer.BeforeCommit(s.pins.worldCommitEntry,caller))return false;s.commit=true;if(!s.row)throw 1;s.pendingBeforeCommit=ClientPending(s,s.row->relativeMainPath);if(*s.pendingBeforeCommit!=*s.row)throw 1;return true;}
        if(which==2){if(s.async&&s.observer.WorldJob()&&s.asyncFields.id==*s.observer.WorldJob())s.Fail(savewitness::Code::NativeWriteFailure);return false;}
        if(which==3){if(!s.commit)return false;if(!s.observer.BeforeIndex(s.pins.indexEntry,caller,GlobalId("savedb_saveid")))return false;s.index=true;s.indexGroup.reset();if(!s.pendingBeforeCommit)throw 1;s.committedBeforeIndex=CommittedRow(*s.pendingBeforeCommit);return true;}
        return which==4&&((s.save&&caller==s.pins.worldGroupEndReturn)||(s.index&&caller==s.pins.indexGroupEndReturn));
    }
    bool RejectIndexSealForDevelopment(const ClientState& s){
        // Fixed local regression only. No command, path, identity or failure
        // selector is accepted over DATA or from the game UI.
        static bool consumed=false;
        constexpr std::array<unsigned char,16> world{0x5e,0x43,0xec,0x35,0x7c,0x65,0x99,0x92,0x18,0x1a,0x34,0x66,0xf4,0x0e,0xf1,0x7d};
        if(consumed||s.hostSource||s.context.world!=world)return false;
        std::array<wchar_t,32768> image{};const auto n=GetModuleFileNameW(nullptr,image.data(),static_cast<DWORD>(image.size()));if(!n||n>=image.size())return false;
        const auto root=std::filesystem::path(std::wstring(image.data(),n)).parent_path();
        const bool allowed=(edition==hostopening::Edition::Steam&&root.filename()==L"smoke-steam-estate"&&s.context.slot=="saveslot_2"&&s.context.incarnation==3)
            ||(edition==hostopening::Edition::Gog&&root.filename()==L"smoke-gog-stock22"&&s.context.slot=="saveslot_1"&&s.context.incarnation==2);
        WIN32_FILE_ATTRIBUTE_DATA flag{};
        if(!allowed||!GetFileAttributesExW((root/L"native-checkpoint-reject-index-once.enabled").c_str(),GetFileExInfoStandard,&flag)
            ||(flag.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||flag.nFileSizeHigh||flag.nFileSizeLow)return false;
        consumed=true;return true;
    }
    void AfterClientScript(unsigned which,ClientState& s,std::uint64_t caller,const RValue& result){
        if(s.observer.Evidence().failed)return;
        if(which==8){if(s.row||!ClientCurrent(s))throw 1;auto path=BoundedString(result,128);path+=".save";s.row=ClientPending(s,path);if(!s.observer.BindRow(caller,*s.row))throw 1;s.privateReadback=ClientPrivate(s);return;}
        if(which==4){const auto id=Integer(result);if(!id||*id<0||!s.observer.GroupReturned(caller,static_cast<std::uint64_t>(*id)))throw 1;if(s.index)s.indexGroup=static_cast<std::uint64_t>(*id);else{if(!s.privateReadback||!ClientCurrent(s)||!SerializedHostSourceCurrent(s)||ClientPrivate(s)!=*s.privateReadback||!s.observer.Serialized())throw 1;}return;}
        if(which==0){s.save=false;const auto id=GlobalId("saveid");if(id<0||!s.observer.AfterSave(static_cast<std::uint64_t>(id))||!s.row||!s.privateReadback||!ClientCurrent(s)||!SerializedHostSourceCurrent(s)||ClientPrivate(s)!=*s.privateReadback)throw 1;
            const auto code=s.hostSource?s.files.ArmHost({*s.hostSource,s.context.frontierOrdinal,s.ticket,static_cast<std::uint64_t>(id),*s.row,*s.privateReadback}):s.files.Arm({s.context,s.ticket,static_cast<std::uint64_t>(id),*s.row,*s.privateReadback});if(code!=savewitness::Code::Accepted)throw 1;return;}
        if(which==3){s.index=false;const auto id=GlobalId("savedb_saveid");if(id<0||!s.indexGroup||!s.observer.AfterIndex(static_cast<std::uint64_t>(id)))throw 1;
            if(RejectIndexSealForDevelopment(s)){s.verificationStage="development_index_seal_rejection";s.Fail();return;}
            s.verificationStage="index_submission";
            const auto code=s.witness.BindIndexSubmission(s.ticket,s.pins.indexGroupEndReturn,*s.indexGroup,id);if(code!=savewitness::Code::Accepted&&code!=savewitness::Code::Duplicate)throw 1;
            s.verificationStage="index_commit_binding";
            if(!s.observer.WorldJob()||!s.pendingBeforeCommit||!s.committedBeforeIndex)throw 1;s.commitFact=worldwitness::CommitIndex{*s.observer.WorldJob(),*s.indexGroup,s.pins.worldCommitEntry,s.pins.worldCommitReturn,caller,*s.pendingBeforeCommit,*s.committedBeforeIndex};if(s.files.BindCommittedIndex(*s.commitFact)!=savewitness::Code::Accepted)throw 1;return;}
        if(which==1){s.commit=false;if(!s.observer.AfterCommit())throw 1;}
    }
    void AfterFailedClientScript(unsigned which,ClientState& s,std::uint64_t caller)noexcept{
        if(!s.observer.Evidence().failed)return;
        if(which==0&&s.observer.FailedScriptReturned(s.pins.saveEntry,caller))s.save=false;
        if(which==1&&s.observer.FailedScriptReturned(s.pins.worldCommitEntry,caller))s.commit=false;
        if(which==3&&s.observer.FailedScriptReturned(s.pins.indexEntry,caller))s.index=false;
    }
    void TickClient(){auto current=clientState.load();if(!current||!EngineThread()||active.load())return;auto& s=*current;try{
        if(s.Complete())return;if(s.workerFailure.load()||s.observer.Evidence().failed){s.Fail();return;}if(!s.observer.CanRelease())return;
        const auto& f=s.observer.Evidence();if(!f.saveReturned||!f.worldHandlerReturned||!f.commitReturned||!f.indexHandlerReturned||!f.indexQueueIdle||!s.indexCompleted||!s.worldCompleted)return;
        s.verificationStage="native_context";if(!ClientCurrent(s)||!s.row||!s.privateReadback||!s.commitFact)throw 1;
        s.verificationStage="writer_drain";const auto drained=s.witness.Drain(s.ticket);if(drained==savewitness::Code::Pending)return;if(drained!=savewitness::Code::Accepted){s.Fail(drained);return;}
        s.verificationStage="index_file";const auto index=s.witness.VerifyLatest(s.ticket,*s.indexCompleted);if(index.code==savewitness::Code::Pending)return;if(!index.fileGenerationMatched){s.Fail(index.code==savewitness::Code::Accepted?savewitness::Code::ContentMismatch:index.code);return;}
        s.verificationStage="world_file";const auto files=s.files.Verify(f,*s.worldCompleted);if(files.code==savewitness::Code::Pending)return;if(!files.fileSetGenerationsMatched){s.Fail(files.code==savewitness::Code::Accepted?savewitness::Code::ContentMismatch:files.code);return;}if(s.hostSource)s.hostObservation=hostcheckpoint::Observation{*s.hostSource,s.context.frontierOrdinal,s.ticket,*s.row,*s.commitFact,files,f};else s.observation=clientcheckpoint::Observation{s.context,s.frontier,*s.privateReadback,s.ticket,*s.row,*s.commitFact,files,f};s.verificationStage="complete";s.captureEnabled.store(false);
    }catch(...){s.Fail();}}
    bool ScriptMetadata(unsigned i){static constexpr std::array<const char*,5> names{"savegame","savedb_commit_pending_save","savedb_discard_pending_save","savedb_save_async","async_group_end"};
        const auto* name=i==8?"savedb_slot_add_save":names[i];const std::string full=std::string("gml_Script_")+name;void* pointer=nullptr;
        if(!AurieSuccess(engine->GetNamedRoutinePointer(full.c_str(),&pointer))||!Readable(pointer,sizeof(CScript)))return false;
        auto* script=static_cast<CScript*>(pointer);return (Name(script->m_Name,full.c_str())||Name(script->m_Name,name))&&Readable(script->m_Functions,sizeof(YYGMLFuncs))
            &&(Name(script->m_Functions->m_Name,full.c_str())||Name(script->m_Functions->m_Name,name))&&reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction)==hooks[i].source;
    }
    bool BeforeScript(unsigned which,State& s,std::uint64_t caller){
        if(!EngineThread()||s.invalidated)return false;
        if(which==8)return worldEnabled&&s.worldWitness&&s.save&&caller==(edition==hostopening::Edition::Gog?0xcf0b9a:0xcf081a);
        if(which==0){if(caller!=s.pins.creationSaveReturn||!s.sealed||!s.gostart||!ControllerMatches(s))return false;
            auto invocation=s.Next();auto code=s.observer.BeforeNativeSave(s.stamp,invocation,s.pins.saveEntry,caller);if(code!=checkpoint::Code::Accepted)return false;s.save=invocation;return true;}
        if(which==1||which==2){auto commit=which==1;if(!s.async||!s.worldJob||s.asyncFields.id!=*s.worldJob||caller!=(commit?s.pins.worldCommitReturn:s.pins.worldDiscardReturn))return false;
            auto invocation=s.Next();auto code=s.observer.BeforeWorldDisposition(s.stamp,invocation,commit,commit?s.pins.worldCommitEntry:s.pins.worldDiscardEntry,caller);
            if(code!=checkpoint::Code::Accepted)return false;s.disposition=invocation;
            if(worldEnabled&&!s.worldFailed)try{if(!commit||!s.worldRow)throw 1;s.pendingBeforeCommit=PendingRow(s,s.worldRow->relativeMainPath);
                if(*s.pendingBeforeCommit!=*s.worldRow)throw 1;
            }catch(...){WorldFailure(s,savewitness::Code::ConflictingEvidence);}return true;}
        if(which==3){if(!((s.disposition&&caller==s.pins.indexFromCommitReturn)||(s.async&&s.latestIndex&&s.asyncFields.id==*s.latestIndex&&caller==s.pins.indexFromAsyncReturn)))return false;
            auto invocation=s.Next();auto code=s.observer.BeforeIndexSave(s.stamp,invocation,s.pins.indexEntry,caller,GlobalId("savedb_saveid"));
            if(code!=checkpoint::Code::Accepted)return false;s.index=invocation;s.indexGroup.reset();
            if(worldEnabled&&!s.worldFailed)try{if(caller!=s.pins.indexFromCommitReturn||!s.pendingBeforeCommit)throw 1;
                s.committedBeforeIndex=CommittedRow(*s.pendingBeforeCommit);
            }catch(...){WorldFailure(s,savewitness::Code::ConflictingEvidence);}return true;}
        return which==4&&((s.save&&caller==s.pins.worldGroupEndReturn)||(s.index&&caller==s.pins.indexGroupEndReturn));
    }
    void AfterScript(unsigned which,State& s,std::uint64_t caller,const RValue& result){
        if(which==8){if(!s.worldFailed)try{if(s.worldRow)throw 1;auto path=BoundedString(result,128);path+=".save";s.worldRow=PendingRow(s,path);s.worldCode=savewitness::Code::Accepted;
            }catch(...){WorldFailure(s,savewitness::Code::InvalidInput);}return;}
        if(which==0){auto id=GlobalId("saveid");auto invocation=s.save;s.save=0;if(id<0){s.observer.Invalidate();return;}
            if(s.observer.AfterNativeSave(s.stamp,invocation,static_cast<std::uint64_t>(id))==checkpoint::Code::Accepted){s.worldJob=static_cast<std::uint64_t>(id);
                if(worldEnabled&&!s.worldFailed)try{if(!s.worldWitness||!s.worldRow)throw 1;
                    worldwitness::Submission submission{s.context,s.ticket,s.provenance,*s.worldJob,*s.worldJob,s.pins.worldGroupEndReturn,*s.worldRow};
                    s.worldCode=s.worldWitness->Arm(submission);if(s.worldCode!=savewitness::Code::Accepted)WorldFailure(s,s.worldCode);
                    else s.worldSubmission=std::move(submission);
                }catch(...){WorldFailure(s,savewitness::Code::MissingCompletion);}}}
        else if(which==1||which==2){auto invocation=s.disposition;s.disposition=0;s.observer.AfterWorldDisposition(s.stamp,invocation);}
        else if(which==3){auto id=GlobalId("savedb_saveid");auto invocation=s.index;s.index=0;
            auto code=s.observer.AfterIndexSave(s.stamp,invocation,id);
            if(code==checkpoint::Code::Accepted&&s.indexGroup){s.latestIndex=*s.indexGroup;s.completedIndex.reset();s.readbackAttempted.reset();
                auto bound=s.witness.BindIndexSubmission(s.ticket,s.pins.indexGroupEndReturn,*s.indexGroup,id);
                if(bound!=savewitness::Code::Accepted&&bound!=savewitness::Code::Duplicate)s.workerFailure.store(true);
                if(worldEnabled&&!s.worldFailed)try{if(!s.worldWitness||!s.worldJob||!s.pendingBeforeCommit||!s.committedBeforeIndex)throw 1;
                    worldwitness::CommitIndex commit{*s.worldJob,*s.indexGroup,s.pins.worldCommitEntry,s.pins.worldCommitReturn,caller,*s.pendingBeforeCommit,*s.committedBeforeIndex};
                    s.worldCode=s.worldWitness->BindCommittedIndex(commit);if(s.worldCode!=savewitness::Code::Accepted)WorldFailure(s,s.worldCode);
                    else s.worldCommit=std::move(commit);
                }catch(...){WorldFailure(s,savewitness::Code::MissingCompletion);}}}
        else if(which==4){auto group=Integer(result);if(!group||*group<0){s.observer.Invalidate();return;}
            if(s.index){if(s.observer.IndexGroupReturned(s.stamp,caller,static_cast<std::uint64_t>(*group))==checkpoint::Code::Accepted)s.indexGroup=static_cast<std::uint64_t>(*group);}
            else if(s.save)s.observer.WorldGroupReturned(s.stamp,caller,static_cast<std::uint64_t>(*group));}
    }
    [[noreturn]] void DenyRetainedSaveBoundary(unsigned which){
        retainedSaveBoundaries.fetch_add(1,std::memory_order_acq_rel);
        int empty=-1;retainedFirstSaveScript.compare_exchange_strong(empty,static_cast<int>(which));
        throw std::runtime_error("retained_native_save_boundary");
    }
    std::function<RValue*()> retiredHostSaveFlagReader;
    std::uint64_t retiredHostSaveFlagScopes=0;
    struct RetiredSaveFlagScope {
        RValue* cell=nullptr;std::optional<RValue> prior;
        explicit RetiredSaveFlagScope(Impl* state){
            if(!state||!state->EngineThread()||!state->retiredHostSaveFlagReader)return;
            cell=state->retiredHostSaveFlagReader();
            if(!cell)return;
            if(!cell->IsNumberConvertible()||cell->ToDouble()!=0){cell=nullptr;return;}
            prior.emplace(*cell);*cell=RValue(1.0);++state->retiredHostSaveFlagScopes;
        }
        ~RetiredSaveFlagScope(){if(cell)*cell=*prior;}
    };
    template<unsigned Which>__declspec(noinline) static RValue& Script(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
        void* caller=_ReturnAddress();Call call;auto* current=owner;auto saved=current?current->state.load(std::memory_order_acquire):nullptr;
        if(current&&current->retainedExecutionActive.load(std::memory_order_acquire)){
            // Applies to EVERY installed native save Script entry, even a
            // foreign Self/thread. Never forward, defer or return fake success.
            current->DenyRetainedSaveBoundary(Which);
        }
        if(current&&current->disposableActive.load(std::memory_order_acquire)){
            if constexpr(Which==0)return current->DeferDisposableSave(self,other,result,argc,args,current->Rva(caller));
            current->disposableRejected.store(true);
            if(current->EngineThread()&&current->disposable){current->disposable->result.rejected=true;current->disposable->result.stage="unexpected_save_boundary";result=RValue();}
            return result;
        }
        // On both verified runners the one savegame call between newday_autosave
        // and newday_assets discards its result. It precedes the economic
        // frontier for this day. The worker or the client resubmits it after
        // settlement through this same hook, with a different caller.
        if constexpr(Which==0){
            if(current&&current->EngineThread()&&(current->queueMonthly||current->queueClientMonthly)&&active.load()==1
                &&current->Rva(caller)==(current->edition==hostopening::Edition::Steam?0x1ce3a3du:0x1ce3dbdu)){
                bool queued=false;
                try{
                    if(current->queueClientMonthly)queued=current->queueClientMonthly(self,other,argc,args);
                    if(!queued&&current->queueMonthly)queued=current->queueMonthly(self,other,argc,args);
                }catch(...){}
                if(queued){result=RValue();return result;}
            }
        }
        // Covers the complete ordinary save, including synchronous native
        // serialization and its before/after checkpoint observers. Nested
        // save helpers inherit the true loss flag; original still runs once.
        timing::SaveTiming::Scope sample(timing::nativeSaveTiming,Which);
        RetiredSaveFlagScope retiredFlag(Which==0?current:nullptr);
        if constexpr(Which==0){
            // Auto-arm exclusively at a real ordinary native save entry, on
            // its owning engine thread and with this sole observer hook active.
            // Every non-diagnostic save below still forwards exactly once.
            if(current&&(current->automaticClientSaves||current->hostProvider)&&current->EngineThread())try{
                const auto rva=current->Rva(caller);const auto pins=checkpoint::NativePins(current->edition);
                if(pins&&rva!=pins->creationSaveReturn&&CodePointer(caller)){current->PrepareClientCheckpoint(1);current->PrepareHostCheckpoint(1);}
            }catch(...){/* A failed observation never cancels the native save. */}
        }
        auto client=current?current->clientState.load(std::memory_order_acquire):nullptr;bool clientMatching=false;
        const bool clientOnThread=client&&current->EngineThread();
        const bool clientHadScope=clientOnThread&&client->ScriptActive(Which);
        if(client&&current->EngineThread())try{clientMatching=current->BeforeClientScript(Which,*client,current->Rva(caller));}catch(...){client->Fail();}
        // Also retain a scope whose preflight threw AFTER the exact native
        // entry was leased. An already-active outer scope cannot be borrowed
        // by an unobserved/reentrant call just because its caller is similar.
        const bool clientEnteredScope=clientOnThread&&!clientHadScope&&client->ScriptActive(Which);
        bool matching=false;if(saved&&current->EngineThread())try{matching=current->BeforeScript(Which,*saved,current->Rva(caller));}catch(...){saved->observer.Invalidate();}
        auto original=reinterpret_cast<PFUNC_YYGMLScript>(Original(Which));
        return detail::ForwardOriginal(
            [&]()->RValue&{sample.Before();return original(self,other,result,argc,args);},
            [&](RValue& returned){sample.After();if(matching&&!current->aborted.load())try{current->AfterScript(Which,*saved,current->Rva(caller),returned);}catch(...){current->Abort(saved.get());}
                if(clientMatching&&!client->observer.Evidence().failed)try{current->AfterClientScript(Which,*client,current->Rva(caller),returned);}catch(...){client->Fail();}
                if(clientEnteredScope&&client->observer.Evidence().failed)current->AfterFailedClientScript(Which,*client,current->Rva(caller));},
            [&]()noexcept{if(saved&&current->EngineThread())current->Abort(saved.get());if(client&&current->EngineThread())client->Fail();});
    }
    __declspec(noinline) static bool Writer(const char* path,const void* bytes,int length,void* job,void* option){
        void* caller=_ReturnAddress();const auto incomingError=GetLastError();Call call;WorkerScope scope;scope.previous=worker;worker=&scope;
        struct Restore {WorkerScope* value;bool returned=false;~Restore(){if(!returned&&value->owned){value->state->workerFailure.store(true);value->state->captureEnabled.store(false);}Impl::worker=value->previous;}} restore{&scope};
        auto* current=owner;const auto creation=current?current->state.load(std::memory_order_acquire):nullptr;
        if(creation&&creation->captureEnabled.load())scope.state=creation;else if(current)scope.state=current->clientState.load(std::memory_order_acquire);
        if(scope.state&&scope.state->captureEnabled.load())try{
            auto& s=*scope.state;std::int32_t id=-1;unsigned char save=0;
            if(current->Rva(caller)==s.writePins.writerCallerReturn){if(job&&length>0&&static_cast<std::size_t>(length)<=savewitness::MaxPayload
                &&Copy(&id,static_cast<unsigned char*>(job)+0x48,sizeof(id))&&id>=0
                &&Copy(&save,static_cast<unsigned char*>(job)+0x78,1)&&save==1){
                std::vector<std::byte> copied(static_cast<std::size_t>(length));
                if(Copy(copied.data(),bytes,copied.size())){auto begin=s.witness.BeginWrite({s.ticket,static_cast<std::uint64_t>(id),s.writePins.writerEntry,s.writePins.writerCallerReturn,true,copied});
                    scope.owned=begin.code==savewitness::Code::Accepted;scope.token=begin.token;if(!scope.owned)s.workerFailure.store(true);}
                else s.workerFailure.store(true);
            }else s.workerFailure.store(true);}
        }catch(...){scope.state->workerFailure.store(true);}
        auto original=reinterpret_cast<bool(*)(const char*,const void*,int,void*,void*)>(Original(5));
        SetLastError(incomingError);
        bool returned=original(path,bytes,length,job,option); // original arguments, exactly once
        const auto nativeError=GetLastError();if(scope.owned)scope.state->witness.EndWrite(scope.token,returned);
        restore.returned=true;SetLastError(nativeError);return returned;
    }
    __declspec(noinline) static std::uintptr_t Normalizer(char* out,int capacity,const char* input){
        void* caller=_ReturnAddress();const auto incomingError=GetLastError();Call call;auto original=reinterpret_cast<std::uintptr_t(*)(char*,int,const char*)>(Original(6));
        SetLastError(incomingError);
        auto returned=original(out,capacity,input); // do not call normalizer a second time
        const auto nativeError=GetLastError();
        auto* scope=worker;auto* current=owner;
        if(scope&&scope->owned&&current&&current->Rva(caller)==scope->state->writePins.normalizerCallerReturn){
            std::array<char,savewitness::MaxPathBytes+1> copied{};std::size_t n=0;
            if(capacity==0x800&&CString(out,copied.data(),0x800,n)){
                auto code=scope->state->witness.ResolvedPath(scope->token,scope->state->writePins.normalizerEntry,scope->state->writePins.normalizerCallerReturn,{copied.data(),n});
                if(code!=savewitness::Code::Accepted&&code!=savewitness::Code::Duplicate)scope->state->workerFailure.store(true);
            }else scope->state->workerFailure.store(true);
        }
        SetLastError(nativeError);return returned;
    }
    __declspec(noinline) static AurieStatus Unmap(AurieModule* target){
        Call call;auto* current=owner;auto original=reinterpret_cast<detail::UnmapOriginal>(Original(7));
        AurieModule* self=nullptr;AurieModule* dependency=nullptr;
        // A failed-init purge can erase a descriptor without visiting this
        // public API. Reused descriptor addresses must not protect other mods.
        if(current&&target&&(target==current->module||target==current->yyModule)){
            auto actual=Internal::MdpGetModuleBaseAddress(target);
            if(target==current->module&&actual==current->selfImage)self=target;
            if(target==current->yyModule&&actual==current->yyImage)dependency=target;
        }
        return detail::RouteUnmap(target,self,dependency,original);
    }
};
thread_local NativeSaveEvidence::Impl::WorkerScope* NativeSaveEvidence::Impl::worker=nullptr;

NativeSaveEvidence::NativeSaveEvidence(AurieModule* module,hostopening::Edition edition):impl_(std::make_unique<Impl>(module,edition)){}
NativeSaveEvidence::~NativeSaveEvidence(){if(impl_->lifetime)impl_.release();else if(!Impl::owner)for(auto& h:Impl::hooks){if(h.ready)CloseHandle(h.ready);h=Impl::Hook{};}} // installed callbacks never lose state
bool NativeSaveEvidence::Install(bool opted,bool buildVerified,bool worldOpted){auto& s=*impl_;
    if(!opted)return false;if(s.lifetime)return s.installed&&s.worldEnabled==worldOpted;s.worldEnabled=worldOpted;
    if(!s.module||!buildVerified||!checkpoint::NativePins(s.edition)||Impl::owner){s.stage=Stage::GuardRejected;return false;}
    bool suspended=false;if(!AurieSuccess(ElIsProcessSuspended(suspended))||!suspended){s.stage=Stage::NeedsEarlyLaunch;return false;}
    // Loader phase is a caller obligation in addition to the actual suspended
    // entrypoint check: a runtime load into a manually suspended game is denied.
    short major=0,minor=0,patch=0;MmGetFrameworkVersion(&major,&minor,&patch);
    if(major!=2||minor!=0||patch!=2){s.stage=Stage::GuardRejected;return false;}
    s.coreImage=GetModuleHandleW(L"AurieCore.dll");s.yyImage=GetModuleHandleW(L"YYToolkit.dll");s.hookOwner=g_ArInitialImage;
    if(!s.coreImage||!s.yyImage||!s.hookOwner||Internal::MdpGetModuleBaseAddress(s.hookOwner)!=s.coreImage
        ||!(s.yyModule=s.ModuleByBase(s.yyImage))||s.yyModule==s.module){s.stage=Stage::GuardRejected;return false;}
    static constexpr std::array<const char*,7> prefixes{"4c89442418488954241048894c240853","48895c24104c89442418555657415441","48895c24104889742418574883ec4049",
        "48895c24104c89442418555657415441","4c8bdc49895b1049896b184989732057","405556574881ec40080000488d6c2430","4055565741544155415641574881ec70"};
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));auto entries=s.Entries();
    try{
        for(unsigned i=0;i<7;++i){auto& hook=Impl::hooks[i];hook.source=base+entries[i];hook.name="StonksMP.NativeSaveEvidence."+std::to_string(i);
            if(!Text(hook.source)||!Prefix(hook.source,prefixes[i])||MmHookExists(s.hookOwner,hook.name)!=AURIE_OBJECT_NOT_FOUND)throw 1;
            hook.ready=CreateEventW(nullptr,TRUE,FALSE,nullptr);if(!hook.ready)throw 1;}
        if(s.worldEnabled){auto& hook=Impl::hooks[8];hook.source=base+(s.edition==hostopening::Edition::Gog?0xccc7e0:0xccc460);hook.name="StonksMP.NativeSaveEvidence.8";
            if(!Text(hook.source)||!Prefix(hook.source,"488bc44c894018488950104889480855")||MmHookExists(s.hookOwner,hook.name)!=AURIE_OBJECT_NOT_FOUND)throw 1;
            hook.ready=CreateEventW(nullptr,TRUE,FALSE,nullptr);if(!hook.ready)throw 1;}
        auto* core=reinterpret_cast<unsigned char*>(s.coreImage);auto& unload=Impl::hooks[7];
        unload.source=GetProcAddress(s.coreImage,"MdUnmapImage");unload.name="StonksMP.NativeSaveEvidence.RestartOnlyUnmap";
        // Exact supplied Aurie2.0.2 public denial/forwarding stub, initial-owner
        // identity and create-hook trampoline-publication instructions.
        std::array<unsigned char,3> published{};AurieModule* initial=nullptr;
        if(unload.source!=core+0x27580||reinterpret_cast<void*>(GetProcAddress(s.coreImage,"MmCreateHook"))!=core+0x22420
            ||!CodePointer(unload.source)||!Prefix(unload.source,"483b0db10d0c007506b804000000c341b0")
            ||!Prefix(core+0x22420,"48895c240848896c2410488974241857")
            ||!Copy(published.data(),core+0x224e4,published.size())||published!=std::array<unsigned char,3>{0x48,0x89,0x08}
            ||!Copy(&initial,core+0xe8338,sizeof(initial))||initial!=s.hookOwner
            ||MmHookExists(s.hookOwner,unload.name)!=AURIE_OBJECT_NOT_FOUND)throw 1;
        unload.ready=CreateEventW(nullptr,TRUE,FALSE,nullptr);if(!unload.ready)throw 1;
        std::array<void*,9> destinations{reinterpret_cast<void*>(Impl::Script<0>),reinterpret_cast<void*>(Impl::Script<1>),reinterpret_cast<void*>(Impl::Script<2>),reinterpret_cast<void*>(Impl::Script<3>),reinterpret_cast<void*>(Impl::Script<4>),reinterpret_cast<void*>(Impl::Writer),reinterpret_cast<void*>(Impl::Normalizer),reinterpret_cast<void*>(Impl::Unmap),reinterpret_cast<void*>(Impl::Script<8>)};
        HMODULE pin=nullptr;const DWORD flags=GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN;
        auto yyInitializer=GetProcAddress(s.yyImage,"__AurieFrameworkInit");if(!yyInitializer)throw 1;
        if(!GetModuleHandleExW(flags,reinterpret_cast<LPCWSTR>(destinations[5]),&s.selfImage)
            ||!GetModuleHandleExW(flags,reinterpret_cast<LPCWSTR>(core+0x22420),&pin)||pin!=s.coreImage
            ||!GetModuleHandleExW(flags,reinterpret_cast<LPCWSTR>(yyInitializer),&pin)||pin!=s.yyImage
            ||Internal::MdpGetModuleBaseAddress(s.module)!=s.selfImage)throw 1;
        Impl::owner=&s;s.lifetime=true; // before first patch; any partial install vetoes unload
        for(unsigned order=0;order<(s.worldEnabled?9u:8u);++order){const unsigned i=!order?7:order<=7?order-1:8; // narrow loader guard first
            auto& hook=Impl::hooks[i];auto code=MmCreateHook(s.hookOwner,hook.name,hook.source,destinations[i],&hook.original);
            if(CodePointer(hook.original))SetEvent(hook.ready);
            if(!AurieSuccess(code)||MmHookExists(s.hookOwner,hook.name)!=AURIE_SUCCESS||!CodePointer(hook.original)
                ||hook.original==hook.source||hook.original==destinations[i]||MmGetHookTrampoline(s.hookOwner,hook.name)!=hook.original)throw 1;}
        s.installed=true;s.stage=Stage::InstalledAwaitingEngine;return true;
    }catch(...){s.stage=Stage::Unavailable;return false;} // NEVER remove/disable a partially installed hook
}
bool NativeSaveEvidence::AttachEngine(YYTKInterface* engine,std::uint32_t thread){auto& s=*impl_;
    if(!s.installed||!engine||!thread||GetCurrentThreadId()!=thread||s.state.load())return false;
    if(s.attached)return s.engine==engine&&s.thread==thread;
    try{AurieInterfaceBase* registered=nullptr;if(s.ModuleByBase(s.yyImage)!=s.yyModule||!MdIsImageInitialized(s.yyModule)
            ||!AurieSuccess(ObGetInterface("YYTK_ZeusMain",registered))||registered!=engine)throw 1;
        void** table=nullptr;void* first=nullptr;MEMORY_BASIC_INFORMATION allocation{};
        if(!Copy(&table,engine,sizeof(table))||!Copy(&first,table,sizeof(first))||!VirtualQuery(first,&allocation,sizeof(allocation))||allocation.AllocationBase!=s.yyImage)throw 1;
        s.engine=engine;s.thread=thread;for(unsigned i=0;i<5;++i)if(!s.ScriptMetadata(i))throw 1;
        if(s.worldEnabled&&!s.ScriptMetadata(8))throw 1;
        s.attached=true;s.stage=Stage::EngineAttached;return true;}catch(...){s.engine=nullptr;s.thread=0;s.stage=Stage::Unavailable;return false;}
}
DisposableSaveResult NativeSaveEvidence::BeginDisposableOpeningSave(CInstance* controller,YYObjectBase* global,std::int64_t id,
    const hostopening::GenerationIdentity* retainedCreation,bool deferredConstruction)noexcept{
    auto& s=*impl_;DisposableSaveResult rejected;rejected.rejected=true;rejected.stage="disposable_save_preflight";
    if(!s.EngineThread()||!s.attached||!s.installed||Impl::owner!=&s||s.disposableAttempted||s.disposableActive.load()
        ||(!retainedCreation&&!s.retainedCustody.Empty())||s.retainedCustody.Active()||s.retainedExecutionActive.load()
        ||s.state.load()||s.clientState.load()||s.aborted.load()||Impl::active.load())return rejected;
    if((!s.constructedCustody.Empty()&&!deferredConstruction)||(deferredConstruction&&(!retainedCreation
        ||s.retainedExecutionFailed||s.retainedCustody.Contains(*retainedCreation)
        ||!s.constructedCustody.MatchesCompleted(*retainedCreation,reinterpret_cast<std::uintptr_t>(controller),reinterpret_cast<std::uintptr_t>(global),id))))return rejected;
    // An absent diagnostic flag or a normal installation must have no effect
    // on ordinary capture/forwarding, including the one-attempt latch.
    try{rejected.stage="disposable_fresh_profile";RequireDisposableProfile(s.edition==hostopening::Edition::Steam,retainedCreation!=nullptr,deferredConstruction,deferredConstruction);}
    catch(...){return rejected;}
    if(!retainedCreation)s.disposableAttempted=true;
    try{
        s.disposable.emplace();auto& scope=*s.disposable;scope.controller=controller;scope.global=global;scope.id=id;scope.deferredConstruction=deferredConstruction;
        scope.result.stage="disposable_save_hook_custody";if(!s.OwnSaveHook())throw 1;
        if(deferredConstruction&&!s.OwnRetainedSaveHooks())throw 1;
        scope.result.stage="disposable_controller_identity";s.RequireDisposableIdentity(controller,global,id,!deferredConstruction);
        if(retainedCreation){scope.result.stage="retained_save_creation_custody";
            if(!s.retainedCustody.Reserve(*retainedCreation,reinterpret_cast<std::uintptr_t>(controller),reinterpret_cast<std::uintptr_t>(global),id))throw 1;
            scope.retainedCreation=*retainedCreation;scope.result.creationIdentity=*retainedCreation;}
        scope.result.entered=true;scope.result.stage="awaiting_fixed_save_call";
        s.disposableRejected.store(false);s.disposableActive.store(true,std::memory_order_release);return scope.result;
    }catch(...){
        if(s.disposable){s.disposable->result.rejected=true;s.disposable->result.closed=true;
            if(s.disposable->retainedCreation)s.retainedCustody.Close(*s.disposable->retainedCreation,false);
            auto failed=std::move(s.disposable->result);s.disposable.reset();return failed;}
        return rejected;
    }
}
DisposableSaveResult NativeSaveEvidence::EndDisposableOpeningSave()noexcept{
    auto& s=*impl_;DisposableSaveResult rejected;rejected.rejected=true;rejected.stage="disposable_save_scope_missing";
    if(!s.EngineThread()||!s.disposable)return rejected;
    const auto active=s.disposableActive.exchange(false,std::memory_order_acq_rel);auto& scope=*s.disposable;
    scope.result.closed=true;scope.result.rejected=scope.result.rejected||s.disposableRejected.load()
        ||!active||!scope.result.entered||scope.result.calls!=1||!scope.result.intent;
    try{if(s.state.load()||s.clientState.load()||!s.OwnSaveHook())throw 1;s.RequireDisposableIdentity(scope.controller,scope.global,scope.id,!scope.deferredConstruction);}
    catch(...){scope.result.rejected=true;scope.result.stage="disposable_save_scope_changed";}
    if(!scope.result.rejected)scope.result.stage="single_save_intent_deferred";
    if(scope.retainedCreation&&!s.retainedCustody.Close(*scope.retainedCreation,!scope.result.rejected)){
        scope.result.rejected=true;scope.result.stage="retained_save_custody_close_failed";}
    auto out=std::move(scope.result);s.disposable.reset();return out;
}
bool NativeSaveEvidence::BeginRetainedExecution(CInstance* controller,YYObjectBase* global,std::int64_t id,
    const hostopening::GenerationIdentity& key)noexcept{
    return BeginRetainedExecutionScope(controller,global,id,key,false);
}
bool NativeSaveEvidence::RegisterRetainedConstruction(CInstance* controller,YYObjectBase* global,std::int64_t id,
    const hostopening::GenerationIdentity& key)noexcept{
    auto& s=*impl_;
    if(!s.EngineThread()||!s.installed||!s.attached||Impl::owner!=&s||s.disposableAttempted||s.retainedExecutionFailed
        ||s.retainedExecution||s.retainedExecutionActive.load()||s.disposableActive.load()||s.disposable
        ||s.retainedCustody.Active()||s.constructedCustody.Active()||s.retainedCustody.Contains(key)||s.constructedCustody.Contains(key)
        ||s.state.load()||s.clientState.load()||s.aborted.load()||Impl::active.load())return false;
    try{
        RequireDisposableProfile(s.edition==hostopening::Edition::Steam,true,true,true);
        if(!s.OwnRetainedSaveHooks())throw 1;
        s.RequireDisposableIdentity(controller,global,id);
        return s.constructedCustody.Reserve(key,reinterpret_cast<std::uintptr_t>(controller),reinterpret_cast<std::uintptr_t>(global),id)
            &&s.constructedCustody.Close(key,true);
    }catch(...){return false;}
}
bool NativeSaveEvidence::BeginRetainedConstructionExecution(CInstance* controller,YYObjectBase* global,std::int64_t id,
    const hostopening::GenerationIdentity& key)noexcept{
    return BeginRetainedExecutionScope(controller,global,id,key,true);
}
bool NativeSaveEvidence::BeginRetainedExecutionScope(CInstance* controller,YYObjectBase* global,std::int64_t id,
    const hostopening::GenerationIdentity& key,bool construction)noexcept{
    auto& s=*impl_;
    if(!s.EngineThread()||!s.installed||!s.attached||Impl::owner!=&s||s.retainedExecutionFailed
        ||s.retainedExecution||s.retainedExecutionActive.load()||s.disposableActive.load()||s.disposable
        ||s.retainedCustody.Active()||s.constructedCustody.Active()||s.state.load()||s.clientState.load()||s.aborted.load()||Impl::active.load())return false;
    if(construction?s.retainedCustody.Contains(key)||!s.constructedCustody.MatchesCompleted(key,reinterpret_cast<std::uintptr_t>(controller),reinterpret_cast<std::uintptr_t>(global),id)
        :!s.retainedCustody.MatchesCompleted(key,reinterpret_cast<std::uintptr_t>(controller),reinterpret_cast<std::uintptr_t>(global),id))return false;
    try{
        RequireDisposableProfile(s.edition==hostopening::Edition::Steam,true,true,construction);
        if(!s.OwnRetainedSaveHooks())throw 1;
        s.RequireDisposableIdentity(controller,global,id,false);
        s.retainedExecution=Impl::RetainedExecution{controller,global,id,key,construction};
        s.retainedSaveBoundaries.store(0);s.retainedFirstSaveScript.store(-1);
        s.retainedExecutionActive.store(true,std::memory_order_release);return true;
    }catch(...){return false;}
}
RetainedExecutionResult NativeSaveEvidence::EndRetainedExecution()noexcept{
    auto& s=*impl_;RetainedExecutionResult out;
    if(!s.EngineThread()||!s.retainedExecution){out.rejected=true;out.stage="retained_execution_scope_missing";return out;}
    out.entered=true;out.closed=true;out.rejected=!s.retainedExecutionActive.load(std::memory_order_acquire);
    // Keep denial active through native identity readback. The root still has
    // this exact controller and Global selected until End returns.
    try{const auto& scope=*s.retainedExecution;
        if(!s.OwnRetainedSaveHooks())throw 1;
        if(scope.construction?s.retainedCustody.Contains(scope.identity)||!s.constructedCustody.MatchesCompleted(scope.identity,
            reinterpret_cast<std::uintptr_t>(scope.controller),reinterpret_cast<std::uintptr_t>(scope.global),scope.id)
            :!s.retainedCustody.MatchesCompleted(scope.identity,reinterpret_cast<std::uintptr_t>(scope.controller),reinterpret_cast<std::uintptr_t>(scope.global),scope.id))throw 1;
        s.RequireDisposableIdentity(scope.controller,scope.global,scope.id,false);
    }catch(...){out.rejected=true;}
    s.retainedExecutionActive.store(false,std::memory_order_release);
    out.saveBoundaries=s.retainedSaveBoundaries.load();out.firstSaveScript=s.retainedFirstSaveScript.load();
    out.attemptedSaveBoundary=out.saveBoundaries!=0;out.rejected=out.rejected||out.attemptedSaveBoundary;
    out.stage=out.attemptedSaveBoundary?"retained_native_save_boundary_denied":out.rejected?"retained_execution_identity_changed":"retained_execution_closed";
    s.retainedExecutionFailed=s.retainedExecutionFailed||out.rejected;s.retainedExecution.reset();return out;
}
bool NativeSaveEvidence::BindRetiredHostSaveFlagReader(std::function<RValue*()> reader){auto& s=*impl_;
    if(!s.EngineThread()||!s.attached||!s.worldEnabled||!s.OwnRetainedSaveHooks()
        ||s.retiredHostSaveFlagReader||!reader||Impl::active.load())return false;
    s.retiredHostSaveFlagReader=std::move(reader);return true;
}
std::uint64_t NativeSaveEvidence::RetiredHostSaveFlagScopes()const noexcept{return impl_->EngineThread()?impl_->retiredHostSaveFlagScopes:0;}
bool NativeSaveEvidence::Arm(const hostopening::Provenance& p,const creation::Record& creation,const std::filesystem::path& root){auto& s=*impl_;
    if(s.disposableAttempted||!s.retainedCustody.Empty()||!s.constructedCustody.Empty())return false;
    if(auto client=s.clientState.load();client&&client->captureEnabled.load())return false;
    if(!s.attached||!s.EngineThread()||s.aborted.load()||s.state.load()||Impl::active.load()||p.edition!=s.edition
        ||creation.phase!=creation::Phase::CharacterSelecting||!creation.nativeAssigned||creation.context.mappingRevision!=2
        ||p.world!=creation.worldId||p.session!=creation.context.session||p.host!=creation.context.host||p.requestId!=creation.context.requestId)return false;
    try{
        // Codec validation needs a nonempty data root. This local marker is
        // discarded immediately; no raw receipt or actor state is created.
        hostopening::Opening validation;validation.provenance=p;validation.fields.emplace_back("provenanceValidation",hostopening::Value{});
        auto encoded=hostopening::Encode(validation);if(encoded.code!=hostopening::CodecCode::Accepted)return false;
        auto state=std::make_shared<Impl::State>(s.thread,p,creation.context.slotKey);
        if(!s.ControllerMatches(*state)||state->observer.Arm(state->context)!=checkpoint::Code::Accepted)return false;
        auto armed=state->witness.Arm(state->context,root);if(armed.code!=savewitness::Code::Accepted)return false;state->ticket=armed.ticket;
        s.state.store(state,std::memory_order_release);s.stage=Stage::Armed;return true;
    }catch(...){s.stage=Stage::Unavailable;return false;}
}
void NativeSaveEvidence::BeforeGostart()noexcept{auto& s=*impl_;auto state=s.state.load();if(!state||!s.EngineThread())return;
    try{if(!s.ControllerMatches(*state)){state->observer.Invalidate();return;}auto invocation=state->Next();
        if(state->observer.BeforeGostart(state->stamp,invocation,state->pins.gostartEntry)==checkpoint::Code::Accepted)state->gostart=invocation;
    }catch(...){state->observer.Invalidate();}}
void NativeSaveEvidence::AfterGostart()noexcept{auto& s=*impl_;auto state=s.state.load();if(!state||!s.EngineThread()||s.aborted.load()||!state->gostart)return;
    auto invocation=state->gostart;state->gostart=0;state->observer.AfterGostart(state->stamp,invocation);}
bool NativeSaveEvidence::SealOpening(const hostopening::Record& record,std::uint64_t caller)noexcept{auto& s=*impl_;auto state=s.state.load();if(!state||!s.EngineThread()||!state->gostart||state->sealed)return false;
    try{hostopening::Digest fingerprint{};auto encoded=hostopening::Encode(record.opening);
        if(record.phase!=hostopening::Phase::PreparedRawCapture||record.opening.provenance!=state->provenance||!Nonzero(record.receiptId)
            ||encoded.code!=hostopening::CodecCode::Accepted||!Digest(encoded.bytes,fingerprint)||fingerprint!=record.fingerprint||!s.ControllerMatches(*state))throw 1;
        if(state->observer.AfterCreationCallbacks(state->stamp,caller)!=checkpoint::Code::Accepted)throw 1;
        if(s.worldEnabled)state->worldWitness=std::make_unique<worldwitness::NativeWorldSaveWitness>(s.thread.load(),state->witness,record.opening.provenance);
        if(s.worldEnabled){state->sealedOpeningReceipt=record.receiptId;state->sealedOpeningFingerprint=record.fingerprint;}
        state->sealed=true;s.stage=Stage::OpeningSealed;return true;
    }catch(...){state->observer.Invalidate();s.stage=Stage::Unavailable;return false;}}
bool NativeSaveEvidence::BeforeCursorOther72(CInstance* cursor,std::uint64_t entry)noexcept{auto& s=*impl_;if(!s.EngineThread()||!cursor)return false;
    if(auto client=s.clientState.load();client&&!client->Complete()&&!client->observer.Evidence().failed){try{if(!s.CursorMatches(cursor)||!s.ClientCurrent(*client))throw 1;const auto fields=s.Async();if(client->observer.BeforeAsync(entry,fields)){client->asyncFields=fields;client->async=true;return true;}}catch(...){client->Fail();}}
    auto state=s.state.load();if(!state||state->async)return false;
    try{if(!s.ControllerMatches(*state)||!s.CursorMatches(cursor))throw 1;state->asyncFields=s.Async();auto invocation=state->Next();
        auto code=state->observer.BeforeAsync(state->stamp,invocation,entry,state->asyncFields);
        if(code!=checkpoint::Code::Accepted&&code!=checkpoint::Code::MissingProof)return false;state->async=invocation;return true;
    }catch(...){state->observer.Invalidate();return false;}}
void NativeSaveEvidence::AfterCursorOther72()noexcept{auto& s=*impl_;if(!s.EngineThread())return;
    if(auto client=s.clientState.load();client&&client->async){client->async=false;
        if(client->observer.Evidence().failed){client->observer.FailedAsyncReturned(client->pins.asyncEntry);return;}
        try{const auto id=s.GlobalId("savedb_saveid");const auto pending=s.GlobalFlag("savedb_save_pending"),switching=s.GlobalFlag("savedb_switch_commit_pending");if(!client->observer.AfterAsync(id,pending,switching))throw 1;if(client->observer.WorldJob()&&client->asyncFields.id==*client->observer.WorldJob())client->worldCompleted=client->asyncFields;else if(client->observer.IndexJob()&&client->asyncFields.id==*client->observer.IndexJob())client->indexCompleted=savewitness::Completion{client->asyncFields,true,id,pending,switching};}catch(...){client->Fail();client->observer.FailedAsyncReturned(client->pins.asyncEntry);}return;}
    auto state=s.state.load();if(!state||s.aborted.load()||!state->async)return;
    auto invocation=state->async;state->async=0;
    try{auto id=s.GlobalId("savedb_saveid");auto pending=s.GlobalFlag("savedb_save_pending"),switchPending=s.GlobalFlag("savedb_switch_commit_pending");
        auto code=state->observer.AfterAsync(state->stamp,invocation,id,pending,switchPending);
        if(s.worldEnabled&&code==checkpoint::Code::Accepted&&state->worldJob&&state->asyncFields.id==*state->worldJob)state->completedWorld=state->asyncFields;
        if(code==checkpoint::Code::Accepted&&state->latestIndex&&state->asyncFields.id==*state->latestIndex)
            state->completedIndex=savewitness::Completion{state->asyncFields,true,id,pending,switchPending};
    }catch(...){state->observer.Invalidate();}}
bool NativeSaveEvidence::BeforeControlAlarm1(CInstance* control,std::uint64_t entry)noexcept{auto& s=*impl_;auto state=s.state.load();if(!state||!s.EngineThread()||!control||state->alarm)return false;
    try{RValue id;if(!AurieSuccess(s.engine->GetBuiltin("id",control,NULL_INDEX,id))||InstanceId(id)!=state->provenance.controllerId)return false;
        auto invocation=state->Next();if(state->observer.BeforeAlarm1(state->stamp,invocation,entry)!=checkpoint::Code::Accepted)return false;state->alarm=invocation;return true;
    }catch(...){state->observer.Invalidate();return false;}}
void NativeSaveEvidence::AfterControlAlarm1()noexcept{auto& s=*impl_;auto state=s.state.load();if(!state||!s.EngineThread()||s.aborted.load()||!state->alarm)return;
    auto invocation=state->alarm;state->alarm=0;state->observer.AfterAlarm1(state->stamp,invocation);}
void NativeSaveEvidence::OriginalAborted()noexcept{auto& s=*impl_;if(!s.EngineThread())return;if(auto client=s.clientState.load();client&&!client->Complete())client->Fail();auto state=s.state.load();s.Abort(state.get());}
void NativeSaveEvidence::Tick()noexcept{auto& s=*impl_;if(!s.EngineThread()||Impl::active.load())return;s.TickClient();auto state=s.state.load();if(!state)return;
    try{
        // This is one historical file-generation observation, not a live
        // checkpoint monitor. Stop new worker captures after the final result.
        // Already-owned writer/normalizer scopes still finish their own tokens.
        if(s.aborted.load()||state->invalidated||state->workerFailure.load()){state->captureEnabled.store(false);s.stage=Stage::Unavailable;return;}
        const auto& facts=state->observer.Evidence();if(facts.failure!=checkpoint::Failure::None){state->captureEnabled.store(false);s.stage=Stage::Unavailable;return;}
        if(s.stage==Stage::FileGenerationMatched){s.TryWorld(*state);if(!s.worldEnabled||state->worldFailed||state->worldAttempted)state->captureEnabled.store(false);return;}
        if(s.stage==Stage::Unavailable&&!state->captureEnabled.load())return;
        // A failed original can leave logical leases incomplete. Report/disable
        // failure above once physically outside hooks; never invent their posts.
        if(!state->observer.CanRelease())return;
        if(!s.ControllerMatches(*state)){state->captureEnabled.store(false);s.stage=Stage::Unavailable;return;}
        if(!state->sealed||!facts.worldHandlerReturned||!facts.worldCommitReturned||!facts.indexFieldsAccepted||!facts.indexHandlerReturned||!facts.indexQueueIdleObserved||!state->completedIndex){s.stage=Stage::Observing;return;}
        if(state->readbackAttempted==state->latestIndex)return;
        auto drained=state->witness.Drain(state->ticket);
        if(drained!=savewitness::Code::Accepted){if(drained!=savewitness::Code::Pending)state->captureEnabled.store(false);s.stage=drained==savewitness::Code::Pending?Stage::Observing:Stage::Unavailable;return;}
        state->readbackAttempted=state->latestIndex; // one disk attempt, never a per-frame retry loop
        state->writeResult=state->witness.VerifyLatest(state->ticket,*state->completedIndex);
        if(state->writeResult.code!=savewitness::Code::Pending&&(!state->writeResult.fileGenerationMatched||!s.worldEnabled||state->worldFailed))state->captureEnabled.store(false);
        s.stage=state->writeResult.fileGenerationMatched?Stage::FileGenerationMatched:state->writeResult.code==savewitness::Code::Pending?Stage::Observing:Stage::Unavailable;
        if(state->writeResult.fileGenerationMatched){s.TryWorld(*state);if(state->worldFailed||state->worldAttempted)state->captureEnabled.store(false);}
    }catch(...){state->captureEnabled.store(false);state->observer.Invalidate();s.stage=Stage::Unavailable;}}
void NativeSaveEvidence::Invalidate()noexcept{auto& s=*impl_;auto state=s.state.load();if(!s.EngineThread())return;if(auto client=s.clientState.load())client->Fail(savewitness::Code::ConflictingEvidence);if(state){state->captureEnabled.store(false);state->invalidated=true;state->observer.Invalidate();}s.stage=Stage::Invalidated;}
Status NativeSaveEvidence::Evidence()const noexcept{const auto& s=*impl_;Status result;result.stage=s.stage;result.processLifetimeHooks=s.lifetime;
    result.worldEnabled=s.worldEnabled;
    result.originalAborted=s.aborted.load();
    auto state=s.state.load();if(!state||!s.EngineThread())return result;result.openingSealed=state->sealed;result.boundaries=state->observer.Evidence();
    // Keep the immutable result of that completed readback. A later unrelated
    // autosave is not a new observation. Failure/invalidation still gate status.
    result.writeCode=state->writeResult.code;result.fileGenerationMatched=s.stage==Stage::FileGenerationMatched&&!state->workerFailure.load()&&!state->invalidated&&!s.aborted.load()&&state->writeResult.fileGenerationMatched;
    if(result.fileGenerationMatched){result.matchedIndexJob=state->writeResult.jobId;result.expectedBytes=state->writeResult.byteCount;}
    if(s.worldEnabled){result.worldRowCaptured=state->worldRow.has_value();result.worldCommittedRowObserved=state->committedBeforeIndex.has_value();result.worldCode=state->worldCode;
        result.worldFileSetMatched=result.fileGenerationMatched&&!state->worldFailed&&state->worldResult.fileSetGenerationsMatched;
        if(result.worldFileSetMatched){result.worldMembers=2;result.worldMainBytes=state->worldResult.main.byteCount;result.worldSettingsBytes=state->worldResult.settings.byteCount;result.worldIndexBytes=state->worldResult.index.byteCount;}}
    return result;}
std::optional<WorldObservation> NativeSaveEvidence::WorldObservationForPersistence()const noexcept{
    const auto& s=*impl_;
    if(!s.worldEnabled||!s.EngineThread()||Impl::active.load()||s.aborted.load()||s.stage!=Stage::FileGenerationMatched)return {};
    auto state=s.state.load();if(!state||!state->sealed||state->invalidated||state->workerFailure.load()||state->worldFailed
        ||!state->worldAttempted||!state->worldWitness||!state->worldSubmission||!state->worldCommit||!state->observer.CanRelease()
        ||!Nonzero(state->sealedOpeningReceipt)||!Nonzero(state->sealedOpeningFingerprint))return {};
    const auto& facts=state->observer.Evidence();
    if(facts.failure!=checkpoint::Failure::None||!facts.worldHandlerReturned||!facts.worldCommitReturned||!facts.alarm1Returned
        ||!facts.indexFieldsAccepted||!facts.indexHandlerReturned||!facts.indexQueueIdleObserved)return {};
    try{
        const auto actual=state->worldWitness->Evidence();
        if(!actual.fileSetGenerationsMatched||actual.code!=savewitness::Code::FileGenerationMatched
            ||actual.ticket!=state->worldSubmission->ticket||actual.worldJobId!=state->worldSubmission->worldJobId
            ||actual.indexJobId!=state->worldCommit->indexJobId)return {};
        return WorldObservation{state->sealedOpeningReceipt,state->sealedOpeningFingerprint,*state->worldSubmission,*state->worldCommit,actual};
    }catch(...){return {};}
}
bool NativeSaveEvidence::BindClientCheckpointProvider(ClientCheckpointProvider provider,const std::filesystem::path& root,bool automatic,QueueMonthlySave monthly){auto& s=*impl_;try{
    if(s.disposableAttempted||!s.retainedCustody.Empty()||!s.constructedCustody.Empty()||!s.installed||!s.attached||!s.worldEnabled||!s.EngineThread()||Impl::active.load()||s.clientState.load()||s.clientProvider||!provider||!root.is_absolute()||root!=root.lexically_normal())return false;
    s.clientRoot=root;s.clientProvider=std::move(provider);s.automaticClientSaves=automatic;
    if(automatic)s.queueClientMonthly=std::move(monthly);
    return true;
}catch(...){return false;}}
bool NativeSaveEvidence::BindHostCheckpointProvider(HostCheckpointProvider provider,const std::filesystem::path& root,HostCheckpointCut cut,QueueMonthlySave monthly){auto& s=*impl_;try{
    if(s.disposableAttempted||!s.retainedCustody.Empty()||!s.constructedCustody.Empty()||!s.installed||!s.attached||!s.worldEnabled||!s.EngineThread()||Impl::active.load()||s.clientState.load()||s.hostProvider||!provider||!root.is_absolute()||root!=root.lexically_normal())return false;
    s.hostProvider=std::move(provider);s.hostRoot=root;s.hostCut=std::move(cut);s.queueMonthly=std::move(monthly);return true;
}catch(...){return false;}}
std::optional<hostcheckpoint::Observation> NativeSaveEvidence::HostCheckpointObservationForPersistence()const noexcept{const auto& s=*impl_;try{
    if(!s.EngineThread()||Impl::active.load())return {};const auto current=s.clientState.load();
    if(!current||!current->hostSource||!current->hostObservation||current->workerFailure.load()||current->observer.Evidence().failed||!current->observer.CanRelease()||current->captureEnabled.load())return {};
    return current->hostObservation;
}catch(...){return {};}}
std::optional<clientcheckpoint::Facts> NativeSaveEvidence::HostCheckpointEvidence()const noexcept{const auto& s=*impl_;if(!s.EngineThread())return {};const auto current=s.clientState.load();if(!current||!current->hostSource)return {};return current->observer.Evidence();}
bool NativeSaveEvidence::HostCheckpointBusy()const noexcept{const auto& s=*impl_;const auto current=s.clientState.load();if(!current||!current->hostSource)return false;return !s.EngineThread()||Impl::active.load()||(!current->Complete()&&!current->observer.Evidence().failed);}
bool NativeSaveEvidence::ArmClientCheckpoint(){auto& s=*impl_;try{
    return s.PrepareClientCheckpoint(0);
}catch(...){return false;}}
const char* NativeSaveEvidence::ClientCheckpointPreparationStage()const noexcept{return impl_->EngineThread()?impl_->clientPreparationStage:"wrong_thread";}
clientcheckpoint::Facts NativeSaveEvidence::ClientCheckpointEvidence()const noexcept{const auto& s=*impl_;if(!s.EngineThread())return {};const auto client=s.clientState.load();return client?client->observer.Evidence():clientcheckpoint::Facts{};}
bool NativeSaveEvidence::ClientCheckpointBusy()const noexcept{const auto& s=*impl_;const auto client=s.clientState.load();if(!client)return false;return !s.EngineThread()||Impl::active.load()||client->observer.BlocksRuntime(client->observation.has_value());}
std::optional<savewitness::Ticket> NativeSaveEvidence::ClientCheckpointTicket()const noexcept{const auto& s=*impl_;if(!s.EngineThread()||Impl::active.load())return {};const auto client=s.clientState.load();if(!client||client->hostSource||client->observer.Evidence().failed)return {};return client->ticket;}
const char* NativeSaveEvidence::ClientCheckpointFailureStage()const noexcept{const auto& s=*impl_;if(!s.EngineThread())return "wrong_thread";const auto client=s.clientState.load();return client?(std::strcmp(client->verificationStage,"world_file")==0?client->files.VerificationStage():client->verificationStage):"none";}
std::optional<clientcheckpoint::Observation> NativeSaveEvidence::ClientCheckpointObservationForPersistence()const noexcept{const auto& s=*impl_;try{
    if(!s.EngineThread()||Impl::active.load())return {};const auto client=s.clientState.load();if(!client||client->workerFailure.load()||client->observer.Evidence().failed||!client->observer.CanRelease()||client->captureEnabled.load()||client->hostSource||!client->observation)return {};return client->observation;
}catch(...){return {};}}
bool NativeSaveEvidence::CanShutdown()const noexcept{return !impl_->lifetime&&!Impl::active.load()&&!impl_->state.load()&&!impl_->clientState.load();}
bool NativeSaveEvidence::HasLifetimeHooks()const noexcept{return impl_->lifetime;}
bool NativeSaveEvidence::Shutdown()noexcept{return CanShutdown();}
const char* StageName(Stage stage)noexcept{switch(stage){case Stage::Disabled:return "disabled";case Stage::NeedsEarlyLaunch:return "requires_preentrypoint_install";case Stage::GuardRejected:return "pinned_guard_rejected";case Stage::InstalledAwaitingEngine:return "installed_awaiting_engine";case Stage::EngineAttached:return "engine_attached";case Stage::Armed:return "armed";case Stage::OpeningSealed:return "opening_sealed";case Stage::Observing:return "observing_native_boundaries";case Stage::FileGenerationMatched:return "index_file_generation_matched";case Stage::Invalidated:return "invalidated";default:return "unavailable";}}
AurieStatus detail::RouteUnmap(AurieModule* target,AurieModule* self,AurieModule* dependency,UnmapOriginal original){
    if(target&&((self&&target==self)||(dependency&&target==dependency)))return AURIE_ACCESS_DENIED;
    return original(target);
}
#if defined(STONKS_NATIVE_SAVE_EVIDENCE_CHECK)
bool NativeSaveEvidence::CheckOriginalAbortForTest()noexcept{
    if(Impl::owner||Impl::active.load())return false;
    try{
        NativeSaveEvidence evidence(nullptr,hostopening::Edition::Gog);auto& s=*evidence.impl_;s.thread=GetCurrentThreadId();
        hostopening::Provenance p;p.world[0]=1;p.session[0]=2;p.host[0]=3;p.creationEpoch=1;p.controllerId=123;p.edition=hostopening::Edition::Gog;
        auto state=std::make_shared<Impl::State>(GetCurrentThreadId(),p,"saveslot_0");
        if(state->observer.Arm(state->context)!=checkpoint::Code::Accepted
            ||state->observer.BeforeGostart(state->stamp,1,state->pins.gostartEntry)!=checkpoint::Code::Accepted)return false;
        state->gostart=1;s.state.store(state);s.stage=Stage::Observing;
        unsigned originals=0,normalPosts=0,failures=0;int marker=0;bool same=false;volatile bool forceAbort=true;
        try{detail::ForwardOriginal([&]()->int&{++originals;if(forceAbort)throw &marker;return marker;},[&](int&){++normalPosts;},[&]()noexcept{++failures;evidence.OriginalAborted();});}
        catch(int* actual){same=actual==&marker;}catch(...){}
        s.stage=Stage::Observing;evidence.Tick();evidence.OriginalAborted();evidence.AfterGostart();
        return same&&originals==1&&normalPosts==0&&failures==1&&evidence.Evidence().originalAborted&&evidence.Evidence().stage==Stage::Unavailable
            &&!state->captureEnabled.load()&&!state->observer.CanRelease()&&state->gostart==1&&!evidence.Evidence().fileGenerationMatched;
    }catch(...){return false;}
}
bool NativeSaveEvidence::CheckRetainedSaveBoundaryForTest()noexcept{
    if(Impl::owner||Impl::active.load())return false;
    try{
        NativeSaveEvidence evidence(nullptr,hostopening::Edition::Gog);auto& s=*evidence.impl_;
        struct OwnerExit{~OwnerExit(){Impl::owner=nullptr;}}exit;
        Impl::owner=&s;s.retainedExecutionActive.store(true);unsigned thrown=0;
        // The same denial seam called by every real detour. No RValue may be
        // constructed here: its SDK constructor requires a live engine.
        const auto attempt=[&](unsigned which){try{s.DenyRetainedSaveBoundary(which);}catch(const std::runtime_error& error){
            if(std::strcmp(error.what(),"retained_native_save_boundary"))throw; ++thrown;}};
        for(const auto which:{0u,1u,2u,3u,4u,8u})attempt(which);
        return thrown==6&&s.retainedSaveBoundaries.load()==6&&s.retainedFirstSaveScript.load()==0&&!Impl::active.load();
    }catch(...){return false;}
}
bool NativeSaveEvidence::CheckRetiredSaveFlagScopeForTest()noexcept{try{
    NativeSaveEvidence evidence(nullptr,hostopening::Edition::Steam);auto& s=*evidence.impl_;
    unsigned reads=0;s.retiredHostSaveFlagReader=[&]{++reads;return static_cast<RValue*>(nullptr);};
    {Impl::RetiredSaveFlagScope noOwner(nullptr);Impl::RetiredSaveFlagScope noThread(&s);}
    if(reads||s.retiredHostSaveFlagScopes)return false;
    s.thread=GetCurrentThreadId();
    {Impl::RetiredSaveFlagScope unrelated(&s);if(reads!=1||s.retiredHostSaveFlagScopes)return false;}
    // No YYTK private RValue API exists in this standalone process. Inactive
    // scopes must not construct, copy or free any native value at all.
    s.retiredHostSaveFlagReader={};{Impl::RetiredSaveFlagScope unbound(&s);}
    return reads==1&&!s.retiredHostSaveFlagScopes;
}catch(...){return false;}}
#endif
}
