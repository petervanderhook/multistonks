#include "native-host-opening.hpp"
#include "native-worker-selection.hpp"
#include "native-save-evidence.hpp"
#include "actor-state.hpp"
#include "actor-field-schema.hpp"
#include "actor-identity-schema.hpp"
#include "actor-portfolio-schema.hpp"
#include "actor-wellbeing-schema.hpp"
#include "actor-legal-schema.hpp"
#include "native-inventory-observation.hpp"
#include "native-actor-base.hpp"
#include "character-selection.hpp"
#include "native-perk-draft.hpp"
#include <bcrypt.h>
#include <intrin.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <set>

namespace stonks::hostopening {
using namespace YYTK;using namespace Aurie;
namespace {
struct Hook {void* source=nullptr;PFUNC_YYGMLScript original=nullptr;std::string id;bool owned=false;};
std::array<Hook,2> hooks;
NativeHostOpening* owner=nullptr;
std::atomic<unsigned> calls{0};
struct CallLease {CallLease(){++calls;}~CallLease(){--calls;}};
thread_local unsigned modsDepth=0;
struct ModsLease {ModsLease(){++modsDepth;}~ModsLease(){--modsDepth;}};
namespace loadpost {
struct Identity {CInstance* self=nullptr;std::int64_t id=-1,object=-1;bool operator==(const Identity&)const=default;};
struct Lease {Identity cursor,controller;std::uint64_t returnRva=0;bool diagnostic=false;};
bool Site(bool steam,std::uint64_t rva)noexcept{return steam?(rva==0x99f6f0||rva==0x99f7ec):(rva==0x9a0010||rva==0x9a010c);}
bool ControllerSite(bool steam,std::uint64_t rva)noexcept{return rva==(steam?0x99f6f0u:0x9a0010u);}
bool Bindable(DWORD bound,DWORD requested,DWORD actual,unsigned active,unsigned depth,bool gostart,bool callback,bool engine,bool module)noexcept{
    return requested&&requested==actual&&(!bound||bound==requested)&&!active&&!depth&&!gostart&&callback&&engine&&module;
}
bool Eligible(bool steam,std::uint64_t rva,int argc,bool eventName,bool undefined1,bool undefined2,
    unsigned depth,bool engineThread,bool observer,bool observing)noexcept{
    return ControllerSite(steam,rva)&&argc==3&&eventName&&undefined1&&undefined2&&depth==1&&engineThread&&observer&&!observing;
}
bool Stable(const Identity& first,const Identity& last)noexcept{return first.self&&first.id>=0&&first.id<=INT32_MAX&&first.object>=0&&first.object<=INT32_MAX&&first==last;}
bool StablePair(const Lease& first,const Lease& last)noexcept{
    return first.returnRva==last.returnRva&&Stable(first.cursor,last.cursor)&&Stable(first.controller,last.controller)
        &&first.cursor.self!=first.controller.self&&first.cursor.id!=first.controller.id&&first.cursor.object!=first.controller.object;
}
template<class Provider>CInstance* CursorPointer(bool supplied,Provider&& provider){
    if(!supplied)return nullptr;auto* actual=provider();if(!actual)throw 1;return actual;
}
template<class Lookup>CInstance* ActualOrSdk(CInstance* actual,Lookup&& lookup){
    if(actual)return actual;CInstance* resolved=nullptr;if(!lookup(resolved)||!resolved)throw 1;return resolved;
}
template<class Original,class Post>decltype(auto) Forward(Original&& original,Post&& post){
    // Both actual detour and DATA fixtures use this exact once-only order.
    decltype(auto) output=original();post();return output;
}
template<class Callback>void Notify(bool& active,Callback&& callback)noexcept{
    if(active)return;active=true;struct Leave{bool& value;~Leave(){value=false;}}leave{active};
    try{callback();}catch(...){} // Observation never changes native output/unwind.
}
}
bool Readable(const void* address,std::size_t size){MEMORY_BASIC_INFORMATION p{};
    if(!address||!VirtualQuery(address,&p,sizeof(p))||p.State!=MEM_COMMIT||(p.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    const auto start=reinterpret_cast<std::uintptr_t>(address),end=reinterpret_cast<std::uintptr_t>(p.BaseAddress)+p.RegionSize;
    return start<=end&&size<=end-start&&(p.Protect&255)!=PAGE_EXECUTE;
}
bool Executable(const void* address){MEMORY_BASIC_INFORMATION p{};
    if(!address||!VirtualQuery(address,&p,sizeof(p))||p.State!=MEM_COMMIT||(p.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    auto access=p.Protect&255;return access==PAGE_EXECUTE||access==PAGE_EXECUTE_READ||access==PAGE_EXECUTE_READWRITE||access==PAGE_EXECUTE_WRITECOPY;
}
bool Text(void* address){
    if(!Executable(address))return false;auto base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));MEMORY_BASIC_INFORMATION p{};
    if(!VirtualQuery(address,&p,sizeof(p))||p.Type!=MEM_IMAGE||p.AllocationBase!=base)return false;
    if(!Readable(base,sizeof(IMAGE_DOS_HEADER)))return false;auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0||dos->e_lfanew>1048576)return false;
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    if(!Readable(nt,sizeof(*nt))||nt->Signature!=IMAGE_NT_SIGNATURE||nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC||nt->FileHeader.NumberOfSections>96)return false;
    auto sections=IMAGE_FIRST_SECTION(nt);if(!Readable(sections,nt->FileHeader.NumberOfSections*sizeof(*sections)))return false;
    auto rva=reinterpret_cast<unsigned char*>(address)-base;
    for(unsigned i=0;i<nt->FileHeader.NumberOfSections;++i)
        if(std::memcmp(sections[i].Name,".text\0\0\0",8)==0&&(sections[i].Characteristics&IMAGE_SCN_MEM_EXECUTE)
            &&rva>=sections[i].VirtualAddress&&static_cast<std::uint64_t>(rva)-sections[i].VirtualAddress<sections[i].Misc.VirtualSize)return true;
    return false;
}
bool Name(const char* actual,const std::string& expected){return Readable(actual,expected.size()+1)&&std::memcmp(actual,expected.c_str(),expected.size()+1)==0;}
bool Numeric(const RValue& v){return v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64||v.m_Kind==VALUE_BOOL;}
double Number(const RValue& v){if(!Numeric(v)||!std::isfinite(v.ToDouble()))throw 1;return v.ToDouble();}
template<class T>bool Nonzero(const T& key){return std::any_of(key.begin(),key.end(),[](auto b){return b!=0;});}
Digest Hash(const std::string& bytes){Digest out{};
    if(bytes.size()>MaxEncodedBytes||BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,
        reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),out.data(),static_cast<ULONG>(out.size()))<0)throw 1;
    return out;
}
enum class DisposableScript:unsigned {SetSelected,IsSelected,GetDefinition,GetTraits,ApplyEffects,CountSelected,UnlockEvaluator,AchievementPredicate,AchievementRead};
struct DisposableScriptPin {const char* name;std::uint32_t gog,steam,size;const char* gogHash;const char* steamHash;};
constexpr std::array<DisposableScriptPin,9> disposableScripts{{
    {"trait_set_selected",0x85c540,0x85bc20,1247,"e1bddeb97926350fe5ece3b2d1b6f17df94c182344678bbba2df45b2659cb4b5","5aaeedb104cfbcccb2209a38c8a2bf8ede3ac836108986c5c7c109b4f964c66e"},
    {"trait_is_selected",0x85ca20,0x85c100,1390,"f3a8da99746c0e132702f89e27331ffa92dc9dab347da78ccf6e2dd49b8ab919","a7085bb28a2f41052831af64162e2f868e43dbe353015a2d1282a68035823921"},
    {"trait_get_definition",0x85ae90,0x85a570,1187,"cea336aa3eac3059cdf789c1988d8249988d361534be7fc1ea3cd2b3f0fd25b1","fe27745831cea4b6a2bcc93ac31b765faecb7941e5a407268e48dc3ed3d1cd5e"},
    {"get_traits",0x860250,0x85f930,982,"66b5ecd6ff37d025e51c52cae5d0eddc339101cf75b2e9e534efb4f155e0cf33","b457c25e5537c56569f30cca17accb26ee49971ca3db573fe21dda89fb79e376"},
    {"trait_apply_effects",0x84ae40,0x84a520,6417,"4576bbc58abdff4eabfd446aff346bc0a7233a8b08adc47e41c27fe66077f86e","e76b1293aeda0391d8d3c7ed92d8297656a91ed453ac064ddd08b210e8822690"},
    {"trait_count_selected",0x85cf90,0x85c670,2022,"ac57a83d8f8f9244971046b1fceca590a560c459a52b8815f806fccb3cc7463f","9f7b1c214bb93d8fb492b5dbd2893fef24d68750e87abdc61c1106f1e01079da"},
    {"trait_evaluate_callable",0x848a50,0x848130,512,"72280a23f19a30f5d7c073253e1a3449010d8fe8e9f20770da0000347cfcecbf","4c72be6a0158bf6b10e3792bf3cc50d36194e349ba473b99517bc44f5ba64c3c"},
    {"anon@1291@trait_lock_by_achievement@get_traits",0x8498b0,0x848f90,351,"022b08ee809db6efd0f4c6d3f6db578ee592c0522f874eb8db80b13f7a665cee","5c0ea6374fcc01e5c3f26d613ab83ecfab08110fd1563dac3a40814e6d78da0d"},
    {"get_global_achivka_level",0x340840,0x340540,395,"e86fb02edc8be2d72c7951a5f9caa9f64febf39de3957194919272260cedfc3b","865c7b179982db7b228abd1884b761371807f6be49997ed612bee3c3290af0df"}
}};
// Complete selected-handler RESET region (not the renderer): two empty text
// fields, REAL0 money totals and seven REAL0 reputation accumulators. This
// source pin qualifies the fixed lowering below; the region is never executed.
constexpr std::array<DisposableScriptPin,2> disposableUiSetup{{
    {"SelectionUiSetup",0x1f38886,0x1f38506,490,"7d26e73aa113b16812f82dbab99a2a09db047e75ced0ac34608ea145bb7ed450","91e3770ffe212a9185dc3f9bf0c7c0b8161a1f8175eca77b12edeae50e6d97e4"},
    {"NativeAssignIntAsReal",0x102eb0,0x102bb0,77,"bc75e1da362474e079a9b6f5fd35a8a97ea0bafb028117a60841b5e5e0ceb3fc","bc75e1da362474e079a9b6f5fd35a8a97ea0bafb028117a60841b5e5e0ceb3fc"}
}};
bool DisposableHashMatches(void* code,std::size_t bytes,const char* expected){
    if(!Text(code)||!Readable(code,bytes))return false;
    const auto digest=Hash(std::string(static_cast<const char*>(code),bytes));constexpr char hex[]="0123456789abcdef";
    for(std::size_t i=0;i<digest.size();++i)if(expected[2*i]!=hex[digest[i]>>4]||expected[2*i+1]!=hex[digest[i]&15])return false;return true;
}
RValue& Gostart(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
    CallLease call;auto* current=owner;
    if(current&&!current->AllowsGostart()){result=RValue();return result;}
    if(current)current->BeforeGostart();
    struct Exit {NativeHostOpening* value;bool returned=false;~Exit(){if(value)value->AfterGostart(returned);}} exit{current};
    if(hooks[0].original){auto& output=hooks[0].original(self,other,result,argc,args);exit.returned=true;return output;}
    result=RValue();return result;
}
__declspec(noinline) RValue& Mods(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
    void* caller=_ReturnAddress();CallLease call;ModsLease mods;auto* current=owner;
    const bool matching=current&&current->BeforeMods(self,argc,args,caller);
    // Capture only after the real callbacks have returned normally. Exceptions
    // unwind through Gostart's lease; no partial post-callback receipt is made.
    struct Exit {NativeHostOpening* value;CInstance* self;bool matching,finished=false;
        ~Exit(){if(value&&!finished)value->AfterMods(self,matching,false);}} exit{current,self,matching};
    if(!hooks[1].original)return result;
    return loadpost::Forward([&]()->RValue&{return hooks[1].original(self,other,result,argc,args);},[&]{
        exit.finished=true;if(current)current->AfterMods(self,matching,true);
    });
}
// Bounded, read-only copying. Container identity is checked only on the active
// path: acyclic aliases are retained, cycles fail. No engine handle is coerced
// into a numeric/string value. Undefined/accessors/scripts/references fail.
struct Reader {
    YYTKInterface* engine;std::size_t nodes=0,bytes=0;std::set<const void*> active;
    std::size_t Size(RValue& v){std::size_t size=0;
        if(v.m_Kind!=VALUE_ARRAY||!AurieSuccess(engine->GetArraySize(v,size))||size>MaxContainerItems)throw 1;return size;
    }
    RValue Element(RValue& v,std::size_t i){RValue* p=nullptr;if(!AurieSuccess(engine->GetArrayEntry(v,i,p))||!p)throw 1;return *p;}
    std::string String(const RValue& v,std::size_t maximum){
        if(v.m_Kind!=VALUE_STRING)throw 1;
        const double size=Number(engine->CallBuiltin("string_byte_length",{v}));
        if(size<0||size>static_cast<double>(maximum)||std::floor(size)!=size)throw 1;
        const auto n=static_cast<std::size_t>(size);const char* p=v.ToCString();
        if(!Readable(p,n+1)||p[n]!=0||std::memchr(p,0,n))throw 1;
        bytes+=n;if(bytes>MaxEncodedBytes)throw 1;return std::string(p,n);
    }
    Value Read(RValue value,std::size_t depth=0){
        if(depth>MaxDepth||++nodes>MaxNodes)throw 1;
        Value out;
        switch(value.m_Kind){
        case VALUE_NULL:out.data=std::monostate{};return out;
        case VALUE_BOOL:{const auto b=value.ToDouble();if(b!=0&&b!=1)throw 1;out.data=b==1;return out;}
        case VALUE_INT32:out.data=value.m_i32;return out;
        case VALUE_INT64:out.data=value.m_i64;return out;
        case VALUE_REAL:if(!std::isfinite(value.m_Real))throw 1;out.data=value.m_Real;return out;
        case VALUE_STRING:out.data=String(value,MaxStringBytes);return out;
        case VALUE_ARRAY:case VALUE_OBJECT:break;
        default:throw 1;
        }
        const void* identity=value.m_Pointer;if(!identity||!active.insert(identity).second)throw 1;
        struct Pop {std::set<const void*>& active;const void* value;~Pop(){active.erase(value);}} pop{active,identity};
        if(value.m_Kind==VALUE_ARRAY){Value::Array values;const auto size=Size(value);values.reserve(size);
            for(std::size_t i=0;i<size;++i)values.push_back(Read(Element(value,i),depth+1));out.data=std::move(values);return out;}
        if(!engine->CallBuiltin("is_struct",{value}).ToBoolean())throw 1;
        auto names=engine->CallBuiltin("variable_struct_get_names",{value});const auto size=Size(names);
        Value::Object values;values.reserve(size);std::set<std::string> keys;
        for(std::size_t i=0;i<size;++i){auto name=Element(names,i);auto key=String(name,MaxFieldNameBytes);
            if(key.empty()||!keys.insert(key).second)throw 1;
            auto field=engine->CallBuiltin("variable_struct_get",{value,name});values.emplace_back(std::move(key),Read(field,depth+1));}
        out.data=std::move(values);return out;
    }
};
}
struct NativeHostOpening::Impl {
    YYTKInterface* engine;AurieModule* module;bool steam;std::filesystem::path privateRoot;Log log;
    bool installed=false,armed=false,attempted=false,failed=false,invalidated=false,captured=false,inGostart=false;
    std::function<bool()> continuationGate;
    std::function<void(CInstance*,std::uint64_t)> afterSaveLoadObserver;
    std::function<CInstance*()> afterSaveLoadCursor;
    std::optional<loadpost::Lease> loadObservation;bool observingLoad=false;
    std::atomic<unsigned> loadDiagnosticCount{0};
    DWORD thread=0;unsigned depth=0;std::string stage="waiting_host_character";
    std::optional<creation::Record> ticket;std::unique_ptr<Store> store;
    std::optional<Record> capturedOpening;
    std::unique_ptr<actorbase::NativeActorBase> baseCapture;
    std::optional<actorbase::Record> capturedBase;
    bool basePersistenceAttempted=false;
    saveevidence::NativeSaveEvidence* saveEvidence=nullptr;
    std::filesystem::path nativeProfileRoot;
    bool saveEvidenceArmed=false;
    bool disposableAttempted=false,disposableProgramActive=false;
    detail::CreationCustody retainedCustody;
    detail::CreationCustody constructedCustody;
    struct ConstructedOrigin {GenerationIdentity key;std::uintptr_t originalGlobalIdentity=0;};
    // Opaque equality tokens only; never dereference after preparation ends.
    std::vector<ConstructedOrigin> constructedOrigins;
    std::uintptr_t ConstructedOriginal(const GenerationIdentity& key,CInstance* controller,YYObjectBase* global,std::int64_t id)const{
        if(!constructedCustody.MatchesCompleted(key,reinterpret_cast<std::uintptr_t>(controller),reinterpret_cast<std::uintptr_t>(global),id))throw 1;
        for(const auto& origin:constructedOrigins)if(origin.key==key){
            if(!origin.originalGlobalIdentity||origin.originalGlobalIdentity==reinterpret_cast<std::uintptr_t>(global))throw 1;
            return origin.originalGlobalIdentity;
        }
        throw 1;
    }
    bool retainedExecutionActive=false,retainedExecutionFailed=false;
    bool assetPreparationAttempted=false;
    Provenance provenance;Value::Object selection;
    std::uint64_t Entry()const{return steam?0x8797e0:0x87a100;}
    std::uint64_t EventCall()const{return steam?0x87da93:0x87e3b3;}
    std::uint64_t ModsEntry()const{return steam?0x9e0bf0:0x9e0f70;}
    std::uint64_t SaveCall()const{return steam?0x87db37:0x87e457;}
    std::uint64_t SaveEntry()const{return steam?0xceef60:0xcef2e0;}
    void VerifyLoadCalls(){auto target=Resolve("mods_call_event",ModsEntry());for(const auto rva:steam?std::array<std::uint64_t,2>{0x99f6f0,0x99f7ec}:std::array<std::uint64_t,2>{0x9a0010,0x9a010c})VerifyCall(rva-5,target);}
    static std::int64_t NativeObjectId(const RValue& v){
        if(v.m_Kind==VALUE_REF){const auto n=v.ToInt64();if(n<0||n>INT32_MAX)throw 1;return n;}
        if(v.m_Kind!=VALUE_REAL&&v.m_Kind!=VALUE_INT32&&v.m_Kind!=VALUE_INT64)throw 1;
        const auto n=v.ToDouble();if(!std::isfinite(n)||n<0||n>INT32_MAX||std::floor(n)!=n)throw 1;return static_cast<std::int64_t>(n);
    }
    struct IdentityProbe {const char* step="not_run";int kind=-1;bool referenceHigh=false;};
    static void ProbeIdentity(IdentityProbe* probe,const char* step,const RValue* value=nullptr)noexcept{
        if(!probe)return;probe->step=step;probe->kind=value?static_cast<int>(value->m_Kind):-1;
        probe->referenceHigh=value&&value->m_Kind==VALUE_REF&&(static_cast<std::uint64_t>(value->m_i64)>>32)!=0;
    }
    loadpost::Identity LoadIdentity(const char* objectName,CInstance* actual,const std::optional<loadpost::Identity>& expected={},IdentityProbe* probe=nullptr){
        // A callback may destroy either instance. Check captured native IDs
        // before resolving/dereferencing either old pointer. No ready poll.
        ProbeIdentity(probe,"expected_pointer");if(expected){if(actual&&actual!=expected->self)throw 1;RValue key(expected->id);
            ProbeIdentity(probe,"expected_native_identity");
            if(!engine->CallBuiltin("instance_exists",{key}).ToBoolean()
                ||NativeObjectId(engine->CallBuiltin("variable_instance_get",{key,RValue("id")}))!=expected->id
                ||NativeObjectId(engine->CallBuiltin("variable_instance_get",{key,RValue("object_index")}))!=expected->object)throw 1;
        }
        ProbeIdentity(probe,"asset_get");auto object=engine->CallBuiltin("asset_get_index",{RValue(objectName)});
        ProbeIdentity(probe,"asset_identity",&object);const auto objectId=NativeObjectId(object);
        ProbeIdentity(probe,"count_get");const auto count=engine->CallBuiltin("instance_number",{object});
        ProbeIdentity(probe,"count_numeric",&count);if(count.m_Kind!=VALUE_REAL&&count.m_Kind!=VALUE_INT32&&count.m_Kind!=VALUE_INT64)throw 1;
        if(count.ToDouble()!=1)throw 1;ProbeIdentity(probe,"find_get");auto sole=engine->CallBuiltin("instance_find",{object,RValue(0)});
        ProbeIdentity(probe,"find_exists",&sole);
        if(!engine->CallBuiltin("instance_exists",{sole}).ToBoolean())throw 1;
        ProbeIdentity(probe,"member_id_get");const auto identity=engine->CallBuiltin("variable_instance_get",{sole,RValue("id")});
        ProbeIdentity(probe,"member_id_identity",&identity);const auto ownId=NativeObjectId(identity);
        ProbeIdentity(probe,"member_object_get");const auto nativeObject=engine->CallBuiltin("variable_instance_get",{sole,RValue("object_index")});
        ProbeIdentity(probe,"member_object_identity",&nativeObject);if(NativeObjectId(nativeObject)!=objectId)throw 1;
        ProbeIdentity(probe,actual?"actual_pointer":"sdk_resolve");
        CInstance* resolved=loadpost::ActualOrSdk(actual,[&](CInstance*& result){return AurieSuccess(engine->GetInstanceObject(static_cast<std::int32_t>(ownId),result));});
        if(expected&&(ownId!=expected->id||objectId!=expected->object||resolved!=expected->self))throw 1;
        ProbeIdentity(probe,"resolved_readable");if(!Readable(resolved,sizeof(CInstance)))throw 1;RValue id;
        ProbeIdentity(probe,"builtin_id_get");if(!AurieSuccess(engine->GetBuiltin("id",resolved,NULL_INDEX,id)))throw 1;
        ProbeIdentity(probe,"builtin_id_identity",&id);if(NativeObjectId(id)!=ownId)throw 1;
        ProbeIdentity(probe,"matched");
        return {resolved,ownId,objectId};
    }
    void BeforeLoadMods(CInstance* self,int argc,RValue** args,void* caller)noexcept{
        const auto base=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr)),address=reinterpret_cast<std::uintptr_t>(caller);
        const auto rva=address>=base?address-base:0;bool eventName=false;std::array<int,3> kinds{-1,-1,-1};
        if(argc>0&&argc<=16&&Readable(args,sizeof(*args))&&Readable(args[0],sizeof(RValue))){
            kinds[0]=static_cast<int>(args[0]->m_Kind);if(args[0]->m_Kind==VALUE_STRING){const auto text=args[0]->ToCString();
                constexpr char event[]="after_save_load";eventName=Readable(text,sizeof(event))&&!std::memcmp(text,event,sizeof(event));}
        }
        if(argc>=3&&argc<=16&&Readable(args,3*sizeof(*args)))for(unsigned i=1;i<3;++i)if(Readable(args[i],sizeof(RValue)))kinds[i]=static_cast<int>(args[i]->m_Kind);
        bool diagnostic=false;if(eventName){auto count=loadDiagnosticCount.load();while(count<4){if(loadDiagnosticCount.compare_exchange_weak(count,count+1)){diagnostic=true;break;}}}
        const char* diagnosticStage="scope";bool caught=false;unsigned identityFlags=0;IdentityProbe cursorProbe,controllerProbe;
        struct Report {Impl* value;bool enabled;const char*& stage;bool& caught;std::uint64_t rva;int argc;const std::array<int,3>& kinds;const unsigned& identityFlags;const IdentityProbe& cursor;const IdentityProbe& controller;
            ~Report(){if(!enabled)return;try{value->Say(std::string("load_post_probe stage=")+stage+" caught="+std::to_string(caught)
                +" rva="+std::to_string(rva)+" argc="+std::to_string(argc)+" kind0="+std::to_string(kinds[0])+" kind1="+std::to_string(kinds[1])+" kind2="+std::to_string(kinds[2])
                +" thread_ok="+std::to_string(GetCurrentThreadId()==value->thread)+" depth="+std::to_string(modsDepth)
                +" observer="+std::to_string(static_cast<bool>(value->afterSaveLoadObserver))+" observing="+std::to_string(value->observingLoad)
                +" cursor_resolved="+std::to_string((identityFlags&1)!=0)+" controller_resolved="+std::to_string((identityFlags&2)!=0)
                +" self_cursor="+std::to_string((identityFlags&4)!=0)+" self_controller="+std::to_string((identityFlags&8)!=0)
                +" cursor_step="+cursor.step+" cursor_kind="+std::to_string(cursor.kind)+" cursor_ref_high="+std::to_string(cursor.referenceHigh)
                +" controller_step="+controller.step+" controller_kind="+std::to_string(controller.kind)+" controller_ref_high="+std::to_string(controller.referenceHigh));}catch(...){}}
        } report{this,diagnostic,diagnosticStage,caught,rva,argc,kinds,identityFlags,cursorProbe,controllerProbe};
        if(GetCurrentThreadId()!=thread||modsDepth!=1||!afterSaveLoadObserver||observingLoad)return;
        loadObservation.reset();try{
            diagnosticStage="site";if(address<base||!loadpost::Site(steam,rva))return;
            diagnosticStage="arguments";
            if(argc!=3||!Readable(args,3*sizeof(*args)))return;for(unsigned i=0;i<3;++i)if(!Readable(args[i],sizeof(RValue)))return;
            if(!loadpost::Eligible(steam,rva,argc,eventName,args[1]->m_Kind==VALUE_UNDEFINED,args[2]->m_Kind==VALUE_UNDEFINED,modsDepth,true,true,observingLoad))return;
            diagnosticStage="verify_load_calls";VerifyLoadCalls();
            diagnosticStage="cursor_provider";const auto actualCursor=loadpost::CursorPointer(static_cast<bool>(afterSaveLoadCursor),[&]{return afterSaveLoadCursor();});
            if(diagnostic){try{const auto cursor=LoadIdentity("o_cursor",actualCursor,{},&cursorProbe);identityFlags|=1;if(cursor.self==self)identityFlags|=4;}catch(...){}
                try{const auto controller=LoadIdentity("o_control",self,{},&controllerProbe);identityFlags|=2;if(controller.self==self)identityFlags|=8;}catch(...) {}}
            diagnosticStage="cursor_identity";const auto cursor=LoadIdentity("o_cursor",actualCursor);
            diagnosticStage="controller_identity";const auto controller=LoadIdentity("o_control",self);
            diagnosticStage="pair";loadpost::Lease lease{cursor,controller,rva,diagnostic};
            if(loadpost::StablePair(lease,lease)){loadObservation=lease;diagnosticStage="armed";}
        }catch(...){caught=true;loadObservation.reset();}
    }
    void AfterLoadMods(CInstance* self,bool returned)noexcept{
        if(GetCurrentThreadId()!=thread||modsDepth!=1)return;auto lease=std::move(loadObservation);loadObservation.reset();
        if(!returned&&lease&&lease->diagnostic)Say("load_post_probe stage=post_original_aborted caught=1");
        if(!returned||!lease||observingLoad||!afterSaveLoadObserver)return;
        const char* diagnosticStage="post_cursor_provider";
        try{const auto actualCursor=loadpost::CursorPointer(static_cast<bool>(afterSaveLoadCursor),[&]{return afterSaveLoadCursor();});
            diagnosticStage="post_cursor_identity";const auto cursor=LoadIdentity("o_cursor",actualCursor,lease->cursor);diagnosticStage="post_controller_identity";
            const auto controller=LoadIdentity("o_control",self,lease->controller);diagnosticStage="post_pair";
            const loadpost::Lease after{cursor,controller,lease->returnRva};
            if(!loadpost::StablePair(*lease,after))return;
            loadpost::Notify(observingLoad,[&]{afterSaveLoadObserver(after.controller.self,lease->returnRva);});
            if(lease->diagnostic)Say("load_post_probe stage=post_notified caught=0");
        }catch(...){if(lease->diagnostic)try{Say(std::string("load_post_probe stage=")+diagnosticStage+" caught=1");}catch(...){}} // Observation never alters native output.
    }
    void Say(const std::string& label)noexcept{try{if(log)log(std::string("native_host_opening ")+label);}catch(...) {}}
    void Reject(const char* label=nullptr)noexcept{if(label){try{stage=label;}catch(...) {}}armed=false;failed=true;Say(stage);}
    RValue Global(const char* name){
        // Names here come exclusively from the fixed reader allowlist below;
        // no player/struct field values are ever included in diagnostics.
        stage=std::string("read_global_")+name;
        if(!engine->CallBuiltin("variable_global_exists",{RValue(name)}).ToBoolean())throw 1;
        return engine->CallBuiltin("variable_global_get",{RValue(name)});
    }
    RValue Member(const RValue& self,const char* name){
        stage=std::string("read_controller_")+name;
        if(!engine->CallBuiltin("variable_instance_exists",{self,RValue(name)}).ToBoolean())throw 1;
        return engine->CallBuiltin("variable_instance_get",{self,RValue(name)});
    }
    RValue Control(){stage="single_controller_asset";auto object=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        stage="single_controller_count";
        if(Number(engine->CallBuiltin("instance_number",{object}))!=1)throw 1;
        stage="single_controller_instance";
        auto instance=engine->CallBuiltin("instance_find",{object,RValue(0)});
        if(!engine->CallBuiltin("instance_exists",{instance}).ToBoolean())throw 1;return instance;
    }
    std::int64_t Id(const RValue& v){
        if(v.m_Kind==VALUE_REF){const auto n=v.ToInt64();if(n<0||static_cast<std::uint64_t>(n)>MaxExactId)throw 1;return n;}
        auto n=Number(v);if(n<0||n>static_cast<double>(MaxExactId)||std::floor(n)!=n)throw 1;return static_cast<std::int64_t>(n);
    }
    std::int64_t ControllerId(const RValue& control){return Id(Member(control,"id"));}
    std::int64_t LiveId(CInstance* self){RValue value;if(!self||!AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,value)))throw 1;return Id(value);}
    void SameController(const RValue& control){const auto id=ControllerId(control);stage="same_host_controller_identity";if(id!=provenance.controllerId)throw 1;}
    Value NumericField(Reader& reader,RValue value){stage+="_numeric";Number(value);stage+="_copy";return reader.Read(value);}
    Value NumericArray(Reader& reader,RValue value,std::size_t minimum,std::size_t maximum){
        stage+="_array_size";const auto size=reader.Size(value);if(size<minimum||size>maximum)throw 1;
        stage+="_numeric_entries";for(std::size_t i=0;i<size;++i)Number(reader.Element(value,i));stage+="_copy";return reader.Read(value);
    }
    Value Traits(Reader& reader){auto value=Global("traits");stage="traits_canonical_struct";
        if(value.m_Kind!=VALUE_OBJECT||!engine->CallBuiltin("is_struct",{value}).ToBoolean())throw 1;
        stage="traits_field_names_array";auto names=engine->CallBuiltin("variable_struct_get_names",{value});const auto n=reader.Size(names);
        stage="traits_named_zero_one_values";
        for(std::size_t i=0;i<n;++i){auto name=reader.Element(names,i);if(name.m_Kind!=VALUE_STRING)throw 1;
            const auto field=Number(engine->CallBuiltin("variable_struct_get",{value,name}));if(field!=0&&field!=1)throw 1;}
        stage="traits_struct_copy";return reader.Read(value);
    }
    Value DurableList(Reader& reader,const char* name){
        auto handle=Global(name);stage+="_ds_list_handle_type";
        // Modern runner builds can return typed DS references. Pass that
        // opaque native value only to DS builtins; NEVER coerce or serialize
        // its numeric payload. Data rows still go through Reader's REF deny.
        if(handle.m_Kind!=VALUE_REF&&handle.m_Kind!=VALUE_REAL
            &&handle.m_Kind!=VALUE_INT32&&handle.m_Kind!=VALUE_INT64)throw 1;
        stage=std::string("read_global_")+name+"_ds_list_exists";
        if(!engine->CallBuiltin("ds_exists",{handle,RValue(2.0)}).ToBoolean())throw 1;
        stage+="_bounded_size";
        const auto n=Number(engine->CallBuiltin("ds_list_size",{handle}));
        if(n<0||n>static_cast<double>(MaxContainerItems)||std::floor(n)!=n)throw 1;
        Value::Array values;values.reserve(static_cast<std::size_t>(n));
        stage+="_data_rows";for(std::size_t i=0;i<static_cast<std::size_t>(n);++i){
            auto value=engine->CallBuiltin("ds_list_find_value",{handle,RValue(static_cast<double>(i))});
            values.push_back(reader.Read(value,1));
        }
        Value out;out.data=std::move(values);return out;
    }
    Value::Object ReadSelection(const RValue& control){Reader reader{engine};Value::Object fields;
        fields.emplace_back("traits",Traits(reader));
        // Seven meaningful categories are known; native backing capacity was
        // never proven to equal seven. Preserve every bounded numeric entry.
        fields.emplace_back("char",NumericArray(reader,Global("char"),7,MaxContainerItems));
        fields.emplace_back("startcompany_mode",NumericField(reader,Global("startcompany_mode")));
        for(const char* name:{"money_plus","money_debt"})fields.emplace_back(name,NumericField(reader,Member(control,name)));
        fields.emplace_back("t_bonus_rep",NumericArray(reader,Member(control,"t_bonus_rep"),7,7));return fields;
    }
    template<std::size_t Count>void ReadFinancialGroup(Reader& reader,
        const std::array<actorfields::Descriptor,Count>& descriptors,Value::Object& fields,Value::Array& unavailable){
        static_assert(actorfields::MaxFinancialRows<=MaxContainerItems);
        for(const auto& descriptor:descriptors){
            // Only immutable schema literals reach these native getters. A
            // failed builtin (UNSET) is not evidence that a field is absent.
            const char* name=descriptor.name.data();stage="financial_observation_exists";
            auto exists=engine->CallBuiltin("variable_global_exists",{RValue(name)});
            const auto present=Number(exists);if(present!=0&&present!=1)throw 1;
            RValue value;
            if(present==1){stage="financial_observation_get";value=engine->CallBuiltin("variable_global_get",{RValue(name)});}
            if(present==0||value.m_Kind==VALUE_UNDEFINED){
                stage="financial_observation_unavailable_name";
                unavailable.push_back(reader.Read(RValue(name),3));continue;
            }
            if(descriptor.kind==actorfields::Kind::FiniteNumber){
                stage="financial_observation_scalar_type";if(!Numeric(value))throw 1;
                stage="financial_observation_scalar_nonfinite";Number(value);
            }else{
                stage="financial_observation_array_type";if(value.m_Kind!=VALUE_ARRAY)throw 1;
                stage="financial_observation_array_size";const auto size=reader.Size(value);
                if(size>actorfields::MaxFinancialRows)throw 1;
                stage="financial_observation_row_struct";
                for(std::size_t i=0;i<size;++i){auto row=reader.Element(value,i);
                    if(row.m_Kind!=VALUE_OBJECT||Number(engine->CallBuiltin("is_struct",{row}))!=1)throw 1;}
            }
            // Same aggregate Reader as globals/assets. Preserve exact scalar
            // kinds and every safe bounded row member; no sanitize/defaults,
            // native writes, handles, truncation or numeric coercion.
            stage="financial_observation_data_copy";
            fields.emplace_back(std::string(descriptor.name),reader.Read(value,3));
        }
    }
    Value FinancialObservations(Reader& reader){Value::Object privateFields,rates,observations;
        Value::Array unavailablePrivate,unavailableRates;
        ReadFinancialGroup(reader,actorfields::PrivateFinancialFields,privateFields,unavailablePrivate);
        ReadFinancialGroup(reader,actorfields::SharedRateDependencies,rates,unavailableRates);
        Value schema;schema.data=std::int32_t(actorfields::FinancialObservationSchema);observations.emplace_back("schema",std::move(schema));
        Value coverage;coverage.data=std::string("Partial");observations.emplace_back("coverage",std::move(coverage));
        Value boundary;boundary.data=std::string("after_callbacks_before_native_save");observations.emplace_back("boundary",std::move(boundary));
        Value pv;pv.data=std::move(privateFields);observations.emplace_back("private",std::move(pv));
        Value rv;rv.data=std::move(rates);observations.emplace_back("sharedRateDependencies",std::move(rv));
        Value up;up.data=std::move(unavailablePrivate);observations.emplace_back("unavailablePrivate",std::move(up));
        Value ur;ur.data=std::move(unavailableRates);observations.emplace_back("unavailableSharedRateDependencies",std::move(ur));
        Value out;out.data=std::move(observations);return out;
    }
    std::optional<RValue> IdentityGlobal(const char* name){
        stage="identity_observation_exists";
        const auto present=Number(engine->CallBuiltin("variable_global_exists",{RValue(name)}));
        if(present!=0&&present!=1)throw 1;if(present==0)return std::nullopt;
        stage="identity_observation_get";auto value=engine->CallBuiltin("variable_global_get",{RValue(name)});
        if(value.m_Kind==VALUE_UNDEFINED)return std::nullopt;return value;
    }
    Value IdentityObservation(Reader& reader){
        static_assert(actoridentity::MaxNameBytes==MaxStringBytes);
        static_assert(actoridentity::MaxPortraitStringBytes==MaxStringBytes);
        static_assert(actoridentity::MaxPortraitPartItems<=MaxContainerItems);
        static_assert(actoridentity::PortraitSourceIndex==0);
        Value::Object globals,portrait,observation;Value::Array unavailableGlobals,unavailablePortrait;
        auto absent=[&](Value::Array& names,const char* name){stage="identity_observation_unavailable_name";
            names.push_back(reader.Read(RValue(name),3));};
        for(const auto& descriptor:actoridentity::GlobalFields){const char* name=descriptor.name.data();
            auto value=IdentityGlobal(name);if(!value){absent(unavailableGlobals,name);continue;}
            if(descriptor.kind==actoridentity::Kind::String){stage="identity_observation_name_type";
                if(value->m_Kind!=VALUE_STRING)throw 1;
            }else{stage="identity_observation_scalar_type";if(!Numeric(*value))throw 1;
                stage="identity_observation_scalar_nonfinite";Number(*value);}
            stage="identity_observation_global_copy";
            globals.emplace_back(std::string(descriptor.name),reader.Read(*value,3));
        }
        for(const auto& descriptor:actoridentity::PortraitFields){const auto field=descriptor.name;const char* name=field.data();
            auto backing=IdentityGlobal(name);if(!backing){absent(unavailablePortrait,name);continue;}
            stage="identity_observation_portrait_array_type";if(backing->m_Kind!=VALUE_ARRAY)throw 1;
            // These backing arrays include the shared NPC world. Query only
            // whether row0 exists; never bound/copy/iterate the entire array.
            stage="identity_observation_portrait_backing_size";std::size_t size=0;
            if(!AurieSuccess(engine->GetArraySize(*backing,size)))throw 1;
            if(!size){absent(unavailablePortrait,name);continue;}
            stage="identity_observation_portrait_row_zero";auto value=reader.Element(*backing,actoridentity::PortraitSourceIndex);
            if(value.m_Kind==VALUE_UNDEFINED){absent(unavailablePortrait,name);continue;}
            // The field name is from the fixed eight-name schema; only the
            // RValue TYPE tag is diagnostic. Never format its private payload.
            const auto typeContext=std::string(" field=")+std::string(field)+" kind="+std::to_string(static_cast<unsigned>(value.m_Kind));
            if(descriptor.kind==actoridentity::Kind::FiniteNumber){
                stage="identity_observation_portrait_numeric_type"+typeContext;if(!Numeric(value))throw 1;
                stage="identity_observation_portrait_nonfinite"+typeContext;Number(value);
            }else if(descriptor.kind==actoridentity::Kind::ArrayData){
                stage="identity_observation_portrait_part_array_type"+typeContext;if(value.m_Kind!=VALUE_ARRAY)throw 1;
                stage="identity_observation_portrait_part_array_size"+typeContext;
                if(reader.Size(value)>actoridentity::MaxPortraitPartItems)throw 1;
            }else{
                stage="identity_observation_portrait_string_type"+typeContext;if(value.m_Kind!=VALUE_STRING)throw 1;
            }
            stage="identity_observation_portrait_data_copy"+typeContext;
            portrait.emplace_back(std::string(field),reader.Read(value,3));
        }
        Value schema;schema.data=std::int32_t(actoridentity::ObservationSchema);observation.emplace_back("schema",std::move(schema));
        Value coverage;coverage.data=std::string("Partial");observation.emplace_back("coverage",std::move(coverage));
        Value boundary;boundary.data=std::string("after_callbacks_before_native_save");observation.emplace_back("boundary",std::move(boundary));
        Value index;index.data=std::int32_t(actoridentity::PortraitSourceIndex);observation.emplace_back("portraitSourceIndex",std::move(index));
        Value gv;gv.data=std::move(globals);observation.emplace_back("globals",std::move(gv));
        Value pv;pv.data=std::move(portrait);observation.emplace_back("portrait",std::move(pv));
        Value ug;ug.data=std::move(unavailableGlobals);observation.emplace_back("unavailableGlobals",std::move(ug));
        Value up;up.data=std::move(unavailablePortrait);observation.emplace_back("unavailablePortrait",std::move(up));
        Value out;out.data=std::move(observation);return out;
    }
    Value PortfolioObservations(Reader& reader){
        static_assert(actorportfolio::MaxCapturedSlots<=MaxContainerItems);
        Value::Object values,observation;Value::Array unavailable,unavailableHistoryMembers;
        for(const auto& descriptor:actorportfolio::PrivateFields){
            // Only the six accepted missing observations. Existing eight,
            // shared issuer dependencies and deferred fields are not reread.
            if(descriptor.status!=actorportfolio::Status::ProposedPartial)continue;
            const char* name=descriptor.name.data();stage="portfolio_observation_exists";
            const auto present=Number(engine->CallBuiltin("variable_global_exists",{RValue(name)}));
            if(present!=0&&present!=1)throw 1;
            RValue value;if(present==1){stage="portfolio_observation_get";
                value=engine->CallBuiltin("variable_global_get",{RValue(name)});}
            if(present==0||value.m_Kind==VALUE_UNDEFINED){stage="portfolio_observation_unavailable_name";
                unavailable.push_back(reader.Read(RValue(name),3));continue;}
            if(descriptor.kind==actorportfolio::Kind::NumericArray){
                stage="portfolio_observation_array_type";if(value.m_Kind!=VALUE_ARRAY)throw 1;
                stage="portfolio_observation_array_size";const auto size=reader.Size(value);
                if(size>actorportfolio::MaxCapturedSlots)throw 1;
                stage="portfolio_observation_array_numeric_entries";
                for(std::size_t i=0;i<size;++i){auto entry=reader.Element(value,i);if(!Numeric(entry))throw 1;Number(entry);}
            }else if(descriptor.kind==actorportfolio::Kind::FiniteNumber){
                stage="portfolio_observation_scalar_type";if(!Numeric(value))throw 1;
                stage="portfolio_observation_scalar_nonfinite";Number(value);
            }else{
                stage="portfolio_observation_history_struct";
                if(value.m_Kind!=VALUE_OBJECT||Number(engine->CallBuiltin("is_struct",{value}))!=1)throw 1;
                stage="portfolio_observation_history_items_exists";
                const auto exists=Number(engine->CallBuiltin("variable_struct_exists",{value,RValue("items")}));
                if(exists!=0&&exists!=1)throw 1;
                if(exists==1){stage="portfolio_observation_history_items_type";
                    auto items=engine->CallBuiltin("variable_struct_get",{value,RValue("items")});
                    if(items.m_Kind!=VALUE_ARRAY)throw 1;
                    stage="portfolio_observation_history_items_size";reader.Size(items);
                }else{stage="portfolio_observation_history_items_unavailable";
                    unavailableHistoryMembers.push_back(reader.Read(RValue("items"),3));}
            }
            // Full safe bounded DATA under the SAME Reader/aggregate budgets.
            // Exact native scalar kinds, no integer/unit guesses or sanitizers.
            stage="portfolio_observation_data_copy";
            values.emplace_back(std::string(descriptor.name),reader.Read(value,3));
        }
        Value schema;schema.data=std::int32_t(actorportfolio::ObservationSchema);observation.emplace_back("schema",std::move(schema));
        Value coverage;coverage.data=std::string("Partial");observation.emplace_back("coverage",std::move(coverage));
        Value boundary;boundary.data=std::string("after_callbacks_before_native_save");observation.emplace_back("boundary",std::move(boundary));
        // Native array index is source provenance, never a durable issuer ID.
        Value ordinal;ordinal.data=std::string("native_slot_ordinal");observation.emplace_back("sourceIndexMeaning",std::move(ordinal));
        Value binding;binding.data=false;observation.emplace_back("stableIssuerIdentityProved",std::move(binding));
        Value gv;gv.data=std::move(values);observation.emplace_back("globals",std::move(gv));
        Value uv;uv.data=std::move(unavailable);observation.emplace_back("unavailable",std::move(uv));
        Value um;um.data=std::move(unavailableHistoryMembers);observation.emplace_back("unavailableHistoryMembers",std::move(um));
        Value out;out.data=std::move(observation);return out;
    }
    Value WellbeingObservations(Reader& reader){
        Value::Object globals,observation;Value::Array unavailable;
        for(const auto& descriptor:actorwellbeing::Fields){const auto field=descriptor.name;const char* name=field.data();
            stage="wellbeing_observation_exists";const auto present=Number(engine->CallBuiltin("variable_global_exists",{RValue(name)}));
            if(present!=0&&present!=1)throw 1;
            RValue value;if(present==1){stage="wellbeing_observation_get";value=engine->CallBuiltin("variable_global_get",{RValue(name)});}
            if(present==0||value.m_Kind==VALUE_UNDEFINED){stage="wellbeing_observation_unavailable_name";
                unavailable.push_back(reader.Read(RValue(name),3));continue;}
            // Fixed field/type diagnostics only. In particular hospital and
            // alcoholic are not coerced to BOOL because of their names.
            const auto context=std::string(" field=")+std::string(field)+" kind="+std::to_string(static_cast<unsigned>(value.m_Kind));
            stage="wellbeing_observation_numeric_type"+context;
            if(value.m_Kind!=VALUE_REAL&&value.m_Kind!=VALUE_INT32&&value.m_Kind!=VALUE_INT64)throw 1;
            stage="wellbeing_observation_nonfinite"+context;Number(value);
            stage="wellbeing_observation_data_copy"+context;globals.emplace_back(std::string(field),reader.Read(value,3));
        }
        Value schema;schema.data=std::int32_t(actorwellbeing::ObservationSchema);observation.emplace_back("schema",std::move(schema));
        Value coverage;coverage.data=std::string("Partial");observation.emplace_back("coverage",std::move(coverage));
        Value boundary;boundary.data=std::string("after_callbacks_before_native_save");observation.emplace_back("boundary",std::move(boundary));
        Value gv;gv.data=std::move(globals);observation.emplace_back("globals",std::move(gv));
        Value uv;uv.data=std::move(unavailable);observation.emplace_back("unavailable",std::move(uv));
        Value out;out.data=std::move(observation);return out;
    }
    Value LegalObservations(Reader& reader){
        Value::Object globals,observation;Value::Array unavailable;
        for(const auto& descriptor:actorlegal::Fields){const auto field=descriptor.name;const char* name=field.data();
            stage="legal_observation_exists";const auto present=Number(engine->CallBuiltin("variable_global_exists",{RValue(name)}));
            if(present!=0&&present!=1)throw 1;
            RValue value;if(present==1){stage="legal_observation_get";value=engine->CallBuiltin("variable_global_get",{RValue(name)});}
            if(present==0||value.m_Kind==VALUE_UNDEFINED){stage="legal_observation_unavailable_name";
                unavailable.push_back(reader.Read(RValue(name),3));continue;}
            // Only allowlisted names and native kind tags enter diagnostics.
            // A callback-supplied BOOL/string is unavailable numeric evidence;
            // never coerce it or infer semantics from a legal-state label.
            const auto context=std::string(" field=")+std::string(field)+" kind="+std::to_string(static_cast<unsigned>(value.m_Kind));
            if(value.m_Kind==VALUE_BOOL||value.m_Kind==VALUE_STRING){stage="legal_observation_unavailable_scalar_kind"+context;
                unavailable.push_back(reader.Read(RValue(name),3));continue;}
            stage="legal_observation_numeric_type"+context;
            if(value.m_Kind!=VALUE_REAL&&value.m_Kind!=VALUE_INT32&&value.m_Kind!=VALUE_INT64)throw 1;
            stage="legal_observation_nonfinite"+context;
            if(value.m_Kind==VALUE_REAL&&!std::isfinite(value.m_Real))throw 1;
            // Preserve full INT64/INT32/REAL kinds and negative native values
            // under the same aggregate Reader; no clamp/default/native write.
            stage="legal_observation_data_copy"+context;globals.emplace_back(std::string(field),reader.Read(value,3));
        }
        Value schema;schema.data=std::int32_t(actorlegal::ObservationSchema);observation.emplace_back("schema",std::move(schema));
        Value coverage;coverage.data=std::string("Partial");observation.emplace_back("coverage",std::move(coverage));
        Value boundary;boundary.data=std::string("after_callbacks_before_native_save");observation.emplace_back("boundary",std::move(boundary));
        Value complete;complete.data=false;observation.emplace_back("complete",std::move(complete));
        Value ready;ready.data=false;observation.emplace_back("ready",std::move(ready));
        Value gv;gv.data=std::move(globals);observation.emplace_back("globals",std::move(gv));
        Value uv;uv.data=std::move(unavailable);observation.emplace_back("unavailable",std::move(uv));
        Value out;out.data=std::move(observation);return out;
    }
    Value::Object ReadAfterCallbacks(const RValue& control){Reader reader{engine};Value::Object globals,controller,fields;
        for(const char* name:{"money","dolg","dohod","rashod","kommisia","short_procent","newgame_first_turn",
            "startcompany_mode","totalbankrupt","insader_zaborona"})globals.emplace_back(name,NumericField(reader,Global(name)));
        for(const char* name:{"company_ac","company_ac_average","company_ac_bought_number","company_rashod",
            "company_limit_kil_perk","company_limit_kil","company_short","company_short_borrowed"})
            globals.emplace_back(name,NumericArray(reader,Global(name),30,MaxContainerItems));
        globals.emplace_back("char",NumericArray(reader,Global("char"),7,MaxContainerItems));globals.emplace_back("traits",Traits(reader));
        // Native savegame explicitly serializes these durable DS lists. Copy
        // their DATA rows, not handles; controller views below remain distinct.
        for(const char* name:{"houses","cars"})globals.emplace_back(name,DurableList(reader,name));
        for(const char* name:{"money_plus","money_debt","timer","newday","mydatetime"})controller.emplace_back(name,NumericField(reader,Member(control,name)));
        controller.emplace_back("t_bonus_rep",NumericArray(reader,Member(control,"t_bonus_rep"),7,7));
        for(const char* name:{"myhouses","mycar"}){auto value=Member(control,name);reader.Size(value);controller.emplace_back(name,reader.Read(value));}
        // logs is a DS-list HANDLE, never a serializable player scalar. Retain
        // only the previously proven bounded count; full log semantics remain
        // outside this explicitly partial field schema.
        auto logs=Global("logs");stage="logs_ds_list_exists";
        if(!engine->CallBuiltin("ds_exists",{logs,RValue(2.0)}).ToBoolean())throw 1;
        stage="logs_bounded_count";
        auto count=engine->CallBuiltin("ds_list_size",{logs});const auto n=Number(count);
        if(n<0||n>static_cast<double>(MaxExactId)||std::floor(n)!=n)throw 1;
        globals.emplace_back("logsEntryCount",reader.Read(count));
        Value gv;gv.data=std::move(globals);fields.emplace_back("globals",std::move(gv));
        Value cv;cv.data=std::move(controller);fields.emplace_back("controller",std::move(cv));
        fields.emplace_back("financialObservations",FinancialObservations(reader));
        fields.emplace_back("identityObservation",IdentityObservation(reader));
        fields.emplace_back("portfolioObservations",PortfolioObservations(reader));
        fields.emplace_back("wellbeingObservations",WellbeingObservations(reader));
        fields.emplace_back("inventoryObservations",actorinventory::Observe(*engine,reader,stage,thread));
        fields.emplace_back("legalObservations",LegalObservations(reader));
        Value sv;sv.data=selection;fields.emplace_back("selectionBeforeGostart",std::move(sv));return fields;
    }
    PFUNC_YYGMLScript Resolve(const char* shortName,std::uint64_t expected){
        const std::string full=std::string("gml_Script_")+shortName;void* pointer=nullptr;
        if(!AurieSuccess(engine->GetNamedRoutinePointer(full.c_str(),&pointer))||!Readable(pointer,sizeof(CScript)))throw 1;
        auto script=static_cast<CScript*>(pointer);
        if((!Name(script->m_Name,full)&&!Name(script->m_Name,shortName))||!Readable(script->m_Functions,sizeof(YYGMLFuncs))
            ||(!Name(script->m_Functions->m_Name,full)&&!Name(script->m_Functions->m_Name,shortName)))throw 1;
        auto fn=script->m_Functions->m_ScriptFunction;auto address=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+expected;
        if(reinterpret_cast<void*>(fn)!=address||!Text(address))throw 1;return fn;
    }
    void VerifyCall(std::uint64_t rva,PFUNC_YYGMLScript destination){
        auto call=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+rva;
        if(!Text(call)||!Readable(call,5)||call[0]!=0xe8)throw 1;std::int32_t relative=0;std::memcpy(&relative,call+1,4);
        if(call+5+relative!=reinterpret_cast<unsigned char*>(destination))throw 1;
    }
    bool Remove(){bool removed=true;
        for(std::size_t i=hooks.size();i-->0;){auto& h=hooks[i];if(!h.owned)continue;
            const auto status=MmRemoveHook(module,h.id),present=MmHookExists(module,h.id);
            if((status!=AURIE_SUCCESS&&status!=AURIE_OBJECT_NOT_FOUND)||present!=AURIE_OBJECT_NOT_FOUND)removed=false;else h=Hook{};}
        installed=!removed;if(removed)owner=nullptr;return removed;
    }
    bool Install(NativeHostOpening* adapter){
        if(owner&&owner!=adapter)return false;owner=adapter;
        try{stage="resolve_pinned_entries";
            for(unsigned i=0;i<2;++i)if(MmHookExists(module,"StonksMP.Fresh.Script."+std::to_string(i))!=AURIE_OBJECT_NOT_FOUND)throw 1;
            std::array<PFUNC_YYGMLScript,2> sources{Resolve("gostart",Entry()),Resolve("mods_call_event",ModsEntry())};
            VerifyCall(EventCall(),sources[1]);VerifyCall(SaveCall(),Resolve("savegame",SaveEntry()));
            std::array<PFUNC_YYGMLScript,2> destinations{Gostart,Mods};
            for(std::size_t i=0;i<2;++i){auto& h=hooks[i];h.source=reinterpret_cast<void*>(sources[i]);h.id="StonksMP.HostOpening.Script."+std::to_string(i);
                if(MmHookExists(module,h.id)!=AURIE_OBJECT_NOT_FOUND)throw 1;void* trampoline=nullptr;
                auto status=MmCreateHook(module,h.id,h.source,reinterpret_cast<void*>(destinations[i]),&trampoline);const auto present=MmHookExists(module,h.id);
                h.owned=AurieSuccess(status)||AurieSuccess(present);if(!trampoline&&h.owned)trampoline=MmGetHookTrampoline(module,h.id);
                h.original=Executable(trampoline)?reinterpret_cast<PFUNC_YYGMLScript>(trampoline):nullptr;
                if(!AurieSuccess(status)||!AurieSuccess(present)||!Executable(trampoline)||MmGetHookTrampoline(module,h.id)!=trampoline
                    ||trampoline==h.source||trampoline==reinterpret_cast<void*>(destinations[i]))throw 1;
            }
            installed=true;stage="armed_waiting_native_gostart";Say(stage);return true;
        }catch(...){Reject();Remove();return false;}
    }
};
NativeHostOpening::NativeHostOpening(YYTKInterface* engine,AurieModule* module,bool steam,const std::filesystem::path& root,Log log)
    :impl_(std::make_unique<Impl>()){impl_->engine=engine;impl_->module=module;impl_->steam=steam;impl_->privateRoot=root;impl_->log=std::move(log);
    // Explicit local observation only; this does not enable a guest factory.
    if(std::filesystem::is_regular_file(root.parent_path()/"native-actor-base.enabled"))
        impl_->baseCapture=std::make_unique<actorbase::NativeActorBase>(engine,steam);
}
NativeHostOpening::~NativeHostOpening()=default;
bool NativeHostOpening::BindSaveEvidence(saveevidence::NativeSaveEvidence* evidence,const std::filesystem::path& root){
    auto& s=*impl_;if(s.ticket||s.attempted||s.installed||!evidence||root.empty())return false;
    s.nativeProfileRoot=root;s.saveEvidence=evidence;return true;
}
bool NativeHostOpening::BindContinuationGate(DWORD thread,std::function<bool()> allow){auto& s=*impl_;
    if(!thread||GetCurrentThreadId()!=thread||(s.thread&&s.thread!=thread)||!allow||calls.load()||s.depth||s.inGostart||!s.engine||!s.module)return false;
    s.thread=thread;if(!s.installed&&!s.Install(this))return false;s.continuationGate=std::move(allow);return true;
}
bool NativeHostOpening::BindAfterSaveLoadObserver(DWORD thread,std::function<void(CInstance*,std::uint64_t)> observer,std::function<CInstance*()> currentLoadCursor){auto& s=*impl_;
    if(!loadpost::Bindable(s.thread,thread,GetCurrentThreadId(),calls.load(),s.depth,s.inGostart,
        static_cast<bool>(observer),s.engine!=nullptr,s.module!=nullptr)||s.afterSaveLoadObserver)return false;
    try{s.VerifyLoadCalls();s.thread=thread;if(!s.installed&&!s.Install(this))return false;
        s.afterSaveLoadCursor=std::move(currentLoadCursor);s.afterSaveLoadObserver=std::move(observer);return true;
    }catch(...){return false;}
}
bool NativeHostOpening::AllowsGostart()const noexcept{const auto& s=*impl_;if(s.disposableAttempted||!s.retainedCustody.Empty()||!s.constructedCustody.Empty())return false;if(!s.continuationGate)return true;
    try{return s.thread&&GetCurrentThreadId()==s.thread&&s.continuationGate();}catch(...){return false;}}
bool NativeHostOpening::DisposableProgramActive()const noexcept{const auto& s=*impl_;
    return s.thread&&GetCurrentThreadId()==s.thread&&owner==this&&s.disposableProgramActive;}
bool NativeHostOpening::BeginRetainedExecution(CInstance* controller,YYObjectBase* global,std::int64_t id,const GenerationIdentity& key)noexcept{
    return BeginRetainedExecutionScope(controller,global,id,key,false);
}
bool NativeHostOpening::RegisterRetainedConstruction(CInstance* controller,YYObjectBase* global,std::int64_t id,const GenerationIdentity& key)noexcept{
    auto& s=*impl_;
    if(!s.thread||GetCurrentThreadId()!=s.thread||owner!=this||!s.installed||!s.saveEvidence||s.disposableAttempted
        ||s.retainedExecutionActive||s.retainedExecutionFailed||s.disposableProgramActive||s.retainedCustody.Active()||s.constructedCustody.Active()
        ||s.failed||s.invalidated||s.captured||s.ticket||s.armed||s.attempted||s.inGostart||s.depth||s.saveEvidenceArmed||calls.load()||modsDepth
        ||s.retainedCustody.Contains(key)||s.constructedCustody.Contains(key))return false;
    try{
        if(!s.saveEvidence->RegisterRetainedConstruction(controller,global,id,key))return false;
        // Capture only the original identity while the independent save owner
        // has validated both aliases and these still-live preparation roots.
        auto roots=s.engine->CallBuiltin("variable_instance_get",{RValue(id),RValue("__stonksmp_native_global_roots")});
        std::size_t size=0;RValue* original=nullptr;RValue* owned=nullptr;
        if(roots.m_Kind!=VALUE_ARRAY||!AurieSuccess(s.engine->GetArraySize(roots,size))||size!=2
            ||!AurieSuccess(s.engine->GetArrayEntry(roots,0,original))||!Readable(original,sizeof(*original))
            ||original->m_Kind!=VALUE_OBJECT||!original->m_Pointer||original->m_Pointer==global
            ||!AurieSuccess(s.engine->GetArrayEntry(roots,1,owned))||!Readable(owned,sizeof(*owned))
            ||owned->m_Kind!=VALUE_OBJECT||owned->m_Pointer!=global)return false;
        const auto originalIdentity=reinterpret_cast<std::uintptr_t>(original->m_Pointer);
        if(!s.constructedCustody.Reserve(key,reinterpret_cast<std::uintptr_t>(controller),reinterpret_cast<std::uintptr_t>(global),id)
            ||!s.constructedCustody.Close(key,true))return false;
        s.constructedOrigins.push_back({key,originalIdentity});return true;
    }catch(...){return false;}
}
bool NativeHostOpening::BeginRetainedConstructionExecution(CInstance* controller,YYObjectBase* global,std::int64_t id,const GenerationIdentity& key)noexcept{
    return BeginRetainedExecutionScope(controller,global,id,key,true);
}
bool NativeHostOpening::BeginRetainedExecutionScope(CInstance* controller,YYObjectBase* global,std::int64_t id,const GenerationIdentity& key,bool construction)noexcept{
    auto& s=*impl_;
    if(!s.thread||GetCurrentThreadId()!=s.thread||owner!=this||!s.installed||!s.saveEvidence
        ||s.retainedExecutionActive||s.retainedExecutionFailed||s.disposableProgramActive||s.retainedCustody.Active()||s.constructedCustody.Active()
        ||s.failed||s.invalidated||s.captured||s.ticket||s.armed||s.inGostart||s.depth||s.saveEvidenceArmed||calls.load()||modsDepth)return false;
    if(construction?s.retainedCustody.Contains(key)||!s.constructedCustody.MatchesCompleted(key,reinterpret_cast<std::uintptr_t>(controller),reinterpret_cast<std::uintptr_t>(global),id)
        :!s.retainedCustody.MatchesCompleted(key,reinterpret_cast<std::uintptr_t>(controller),reinterpret_cast<std::uintptr_t>(global),id))return false;
    if(construction?!s.saveEvidence->BeginRetainedConstructionExecution(controller,global,id,key)
        :!s.saveEvidence->BeginRetainedExecution(controller,global,id,key))return false;
    s.retainedExecutionActive=true;s.disposableProgramActive=true;return true;
}
RetainedExecutionResult NativeHostOpening::EndRetainedExecution()noexcept{
    auto& s=*impl_;RetainedExecutionResult out;
    if(!s.thread||GetCurrentThreadId()!=s.thread||owner!=this||!s.retainedExecutionActive||!s.saveEvidence){
        out.rejected=true;out.stage="retained_opening_execution_scope_missing";return out;}
    out=s.saveEvidence->EndRetainedExecution();s.retainedExecutionActive=false;s.disposableProgramActive=false;
    s.retainedExecutionFailed=s.retainedExecutionFailed||out.rejected||!out.entered||!out.closed;return out;
}
DisposableGostartResult NativeHostOpening::RunDisposableGostart(CInstance* controller,YYObjectBase* global,std::int64_t id)noexcept{
    return RunFixedGostart(controller,global,id,nullptr);
}
DisposableGostartResult NativeHostOpening::RunRetainedGostart(CInstance* controller,YYObjectBase* global,std::int64_t id,const RetainedOpeningSpec& spec)noexcept{
    return RunFixedGostart(controller,global,id,&spec);
}
DisposableGostartResult NativeHostOpening::RunFixedGostart(CInstance* controller,YYObjectBase* global,std::int64_t id,const RetainedOpeningSpec* retainedSpec)noexcept{
    auto& s=*impl_;DisposableGostartResult out;out.stage="disposable_gostart_preflight";bool saveEntered=false;
    std::optional<RetainedOpeningSpec> retained;
    try{if(retainedSpec)retained=*retainedSpec;}catch(...){out.stage="retained_creation_spec_snapshot_failed";return out;}
    const bool withPerks=!retained||retained->declaredCase==RetainedOpeningCase::DriverDebtor;
    const std::size_t expectedPerks=withPerks?2u:0u;
    std::string expectedName;
    try{expectedName=retained?retained->selection.name:"MULTISTONKS PROBE";}catch(...){out.stage="retained_creation_name_snapshot_failed";return out;}
    const auto expectedBirthday=retained&&retained->selection.birthday?*retained->selection.birthday:characterselection::Birthday{6,15};
    if(!s.thread){out.stage="disposable_gostart_thread_unbound";return out;}
    if(GetCurrentThreadId()!=s.thread){out.stage="disposable_gostart_wrong_thread";return out;}
    if(owner!=this){out.stage="disposable_gostart_owner_mismatch";return out;}
    if(!s.installed){out.stage="disposable_gostart_hooks_uninstalled";return out;}
    if(!s.engine){out.stage="disposable_gostart_engine_missing";return out;}
    if(!s.module){out.stage="disposable_gostart_module_missing";return out;}
    if(!s.saveEvidence){out.stage="disposable_gostart_save_owner_unbound";return out;}
    if(s.disposableAttempted){out.stage="disposable_gostart_diagnostic_spent";return out;}
    if(!retained&&!s.retainedCustody.Empty()){out.stage="disposable_gostart_retained_mode_used";return out;}
    if(!s.constructedCustody.Empty()&&(!retained||!retained->deferUntilWarmup)){out.stage="constructed_creation_requires_deferred_finalizer";return out;}
    if(s.retainedCustody.Active()||s.disposableProgramActive){out.stage="retained_creation_overlap";return out;}
    if(retained){
        out.stage="retained_creation_declared_spec";
        if(!detail::CreationCustody::Valid(retained->identity)||!retained->selection.birthday
            ||!characterselection::ValidBirthday(expectedBirthday)
            ||(retained->declaredCase!=RetainedOpeningCase::DriverDebtor&&retained->declaredCase!=RetainedOpeningCase::NativeNoPerks))return out;
        // Match the existing typed selection's bounded UTF8/name semantics;
        // the fixed no-perk case is diagnostic-only, never a canonical-policy fallback.
        if(expectedName.empty()||expectedName.size()>characterselection::MaxNameBytes||expectedName.front()==' '||expectedName.back()==' ')return out;
        for(const auto c:expectedName)if(static_cast<unsigned char>(c)<32||static_cast<unsigned char>(c)==127)return out;
        wchar_t decoded[128]{};const auto chars=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,expectedName.data(),static_cast<int>(expectedName.size()),decoded,128);
        if(chars<=0)return out;for(int i=0;i<chars;++i)if(decoded[i]==0x85||decoded[i]==0x2028||decoded[i]==0x2029)return out;
        const auto& perks=retained->selection.selectedPerks;
        if(withPerks){if(perks.size()!=2||std::count(perks.begin(),perks.end(),"driver")!=1||std::count(perks.begin(),perks.end(),"debtor")!=1)return out;}
        else if(!perks.empty())return out;
    }
    if(s.ticket){out.stage="disposable_gostart_ticket_present";return out;}
    if(s.armed){out.stage="disposable_gostart_capture_armed";return out;}
    if(s.attempted){out.stage="disposable_gostart_capture_attempted";return out;}
    if(s.failed){out.stage="disposable_gostart_capture_failed";return out;}
    if(s.invalidated){out.stage="disposable_gostart_capture_invalidated";return out;}
    if(s.captured){out.stage="disposable_gostart_capture_present";return out;}
    if(s.inGostart){out.stage="disposable_gostart_native_active";return out;}
    if(s.depth){out.stage="disposable_gostart_observer_active";return out;}
    if(s.saveEvidenceArmed){out.stage="disposable_gostart_save_armed";return out;}
    if(calls.load()){out.stage="disposable_gostart_hook_calls_active";return out;}
    if(modsDepth){out.stage="disposable_gostart_mod_callbacks_active";return out;}
    try{if(retained?(s.continuationGate&&!s.continuationGate()):!AllowsGostart()){out.stage="disposable_gostart_continuation_denied";return out;}}
    catch(...){out.stage="disposable_gostart_continuation_denied";return out;}
    struct ProgramExit {bool& active;~ProgramExit(){active=false;}} programExit{s.disposableProgramActive};
    try{
        if(retained&&retained->deferUntilWarmup){
            out.stage="retained_constructed_identity";
            if(s.retainedExecutionFailed||s.retainedCustody.Contains(retained->identity)
                ||!s.constructedCustody.MatchesCompleted(retained->identity,reinterpret_cast<std::uintptr_t>(controller),reinterpret_cast<std::uintptr_t>(global),id))throw 1;
            out.stage="retained_natural_selection_boundary";
            const auto onlyload=s.engine->CallBuiltin("variable_instance_get",{RValue(id),RValue("onlyload")});
            const auto startgame2=s.engine->CallBuiltin("variable_instance_get",{RValue(id),RValue("startgame2")});
            const auto newday=s.engine->CallBuiltin("variable_instance_get",{RValue(id),RValue("newday")});
            // Existing native selection capture requires startmode1; the
            // mirror/control completion boundary requires negative onlyload.
            // The selection Step exits before Other10: constructor startgame2
            // remains1 and newday remains0. Host calendar import is permitted.
            // These are observations, never repaired to manufacture readiness.
            if(Number(onlyload)>=0||Number(s.Global("startmode"))!=1||Number(startgame2)!=1||Number(newday)!=0)throw 1;
        }
        out.stage="disposable_gostart_hook_custody";auto& hook=hooks[0];
        if(!hook.owned||hook.id!="StonksMP.HostOpening.Script.0"||!hook.original||hook.original==Gostart
            ||reinterpret_cast<void*>(hook.original)==hook.source||!Executable(reinterpret_cast<void*>(hook.original))
            ||hook.source!=reinterpret_cast<void*>(s.Resolve("gostart",s.Entry()))
            ||MmHookExists(s.module,hook.id)!=AURIE_SUCCESS
            ||MmGetHookTrampoline(s.module,hook.id)!=reinterpret_cast<void*>(hook.original))throw 1;
        s.VerifyCall(s.SaveCall(),s.Resolve("savegame",s.SaveEntry()));s.VerifyCall(s.EventCall(),s.Resolve("mods_call_event",s.ModsEntry()));
        out.stage="disposable_perk_script_pins";
        std::array<PFUNC_YYGMLScript,disposableScripts.size()> functions{};
        for(std::size_t i=0;i<disposableScripts.size();++i){const auto& pin=disposableScripts[i];
            functions[i]=s.Resolve(pin.name,s.steam?pin.steam:pin.gog);
            if(!DisposableHashMatches(reinterpret_cast<void*>(functions[i]),pin.size,s.steam?pin.steamHash:pin.gogHash))throw 1;
        }
        s.VerifyCall(s.steam?0x849075:0x849995,functions[static_cast<unsigned>(DisposableScript::AchievementRead)]);
        const auto* image=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
        for(const auto& pin:disposableUiSetup)if(!DisposableHashMatches(const_cast<unsigned char*>(image)+(s.steam?pin.steam:pin.gog),pin.size,s.steam?pin.steamHash:pin.gogHash))throw 1;
        out.stage="disposable_save_scope";out.save=s.saveEvidence->BeginDisposableOpeningSave(controller,global,id,retained?&retained->identity:nullptr,retained&&retained->deferUntilWarmup);
        saveEntered=out.save.entered;if(!saveEntered)throw 1;
        if(retained){out.stage="retained_opening_creation_custody";
            if(!s.retainedCustody.Reserve(retained->identity,reinterpret_cast<std::uintptr_t>(controller),reinterpret_cast<std::uintptr_t>(global),id))throw 1;
            out.retainedCustodyReserved=true;out.creationIdentity=retained->identity;
        }else s.disposableAttempted=true;
        s.disposableProgramActive=true;
        const auto builtin=[&](const char* name,std::initializer_list<RValue> args){return s.engine->CallBuiltin(name,std::vector<RValue>(args));};
        const auto member=[&](const char* name){return builtin("variable_instance_get",{RValue(id),RValue(name)});};
        const auto setMember=[&](const char* name,const RValue& value){builtin("variable_instance_set",{RValue(id),RValue(name),value});};
        const auto flag=[](const RValue& v){const auto n=v.m_Kind==VALUE_BOOL?v.ToDouble():Number(v);if(n!=0&&n!=1)throw 1;return n==1;};
        const auto isStruct=[&](const RValue& v){return v.m_Kind==VALUE_OBJECT&&flag(builtin("is_struct",{v}));};
        const auto property=[&](const RValue& object,const char* name)->std::optional<RValue>{
            if(!isStruct(object))throw 1;if(!flag(builtin("variable_struct_exists",{object,RValue(name)})))return {};
            return builtin("variable_struct_get",{object,RValue(name)});
        };
        const auto required=[&](const RValue& object,const char* name){auto value=property(object,name);if(!value)throw 1;return *value;};
        const auto text=[](const RValue& value,std::size_t max){if(value.m_Kind!=VALUE_STRING)throw 1;auto str=value.ToString();
            if(str.size()>max||str.find('\0')!=str.npos)throw 1;return str;};
        const auto size=[&](RValue& array,std::size_t max){std::size_t n=0;if(array.m_Kind!=VALUE_ARRAY||!AurieSuccess(s.engine->GetArraySize(array,n))||n>max)throw 1;return n;};
        const auto entry=[&](RValue& array,std::size_t i){RValue* value=nullptr;if(!AurieSuccess(s.engine->GetArrayEntry(array,i,value))||!Readable(value,sizeof(*value)))throw 1;return *value;};
        // Fixed, source-enrolled entries only. No supplied native callback or
        // method/slot/context key chooses what may execute in this diagnostic.
        const auto script=[&](DisposableScript which,std::initializer_list<RValue> args){
            std::vector<RValue> values(args);std::vector<RValue*> argv;argv.reserve(values.size());for(auto& value:values)argv.push_back(&value);
            RValue result;functions[static_cast<unsigned>(which)](controller,controller,result,static_cast<int>(values.size()),argv.data());return result;
        };
        const auto selected=[&](std::string_view value){return withPerks&&(value=="driver"||value=="debtor");};
        out.stage="disposable_registry_init_flag";
        const auto initialized=s.Global("trait_registry_initialized");out.registryValueKind=static_cast<int>(initialized.m_Kind);
        if(!flag(initialized))throw 1;
        out.stage="disposable_registry_limit";
        const auto limit=s.Global("trait_limit");out.registryValueKind=static_cast<int>(limit.m_Kind);
        if(Number(limit)!=3)throw 1;
        out.stage="disposable_registry_definitions_count";
        auto definitions=s.Global("trait_definitions");out.registryValueKind=static_cast<int>(definitions.m_Kind);std::size_t definitionCount=0;
        if(definitions.m_Kind!=VALUE_ARRAY||!AurieSuccess(s.engine->GetArraySize(definitions,definitionCount)))throw 1;
        out.countedDefinitions=static_cast<unsigned>(std::min<std::size_t>(definitionCount,UINT_MAX));
        if(definitionCount!=19)throw 1;
        struct Definition {std::string id;RValue value;};std::vector<Definition> registry;std::set<std::string> ids;
        for(unsigned i=0;i<19;++i){
            out.registryIndex=static_cast<int>(i);out.registryPerkId="none";out.registryValueKind=-1;
            out.stage="disposable_registry_entry_struct";
            auto definition=entry(definitions,i);out.registryValueKind=static_cast<int>(definition.m_Kind);if(!isStruct(definition))throw 1;
            out.stage="disposable_registry_entry_id";
            const auto keyValue=required(definition,"id");out.registryValueKind=static_cast<int>(keyValue.m_Kind);const auto key=text(keyValue,64);
            out.registryPerkId=characterselection::KnownNativePerk(key)?key:"unknown";
            out.stage="disposable_registry_known_id";
            if(!characterselection::KnownNativePerk(key)||!ids.insert(key).second)throw 1;
            if(selected(key)){
                out.stage="disposable_registry_hidden";out.registryValueKind=-1;
                const auto hidden=property(definition,"hidden");if(hidden){out.registryValueKind=static_cast<int>(hidden->m_Kind);if(flag(*hidden))throw 1;}
                out.stage="disposable_registry_unlock";out.registryValueKind=-1;
                const auto condition=property(definition,"unlock_condition");
                if(condition)out.registryValueKind=static_cast<int>(condition->m_Kind);
                if(key=="driver"){
                    // Native trait_get_lock_state calls this evaluator on the
                    // condition, and locks when its result differs from BOOL1.
                    // Enroll only the read-only achievement predicate; its
                    // method receiver is an actual achievement closure, never
                    // a borrowed Global ScriptRef or a supplied callback.
                    out.stage="disposable_registry_unlock_method";
                    if(!condition||!flag(builtin("is_method",{*condition})))throw 1;
                    auto index=builtin("method_get_index",{*condition});out.registryValueKind=static_cast<int>(index.m_Kind);
                    std::uint64_t bits=0;std::memcpy(&bits,&index,sizeof(bits));
                    const auto nativeIndex=perkdraft::detail::BoundScriptIndex(static_cast<unsigned>(index.m_Kind),bits);
                    CScript* predicate=nullptr;
                    if(!nativeIndex||!AurieSuccess(s.engine->GetScriptData(*nativeIndex-100000,predicate))||!Readable(predicate,sizeof(*predicate))
                        ||!Readable(predicate->m_Functions,sizeof(YYGMLFuncs))
                        ||predicate->m_Functions->m_ScriptFunction!=functions[static_cast<unsigned>(DisposableScript::AchievementPredicate)])throw 1;
                    out.stage="disposable_registry_unlock_receiver";
                    const auto receiver=builtin("method_get_self",{*condition});out.registryValueKind=static_cast<int>(receiver.m_Kind);
                    bool receiverIsOriginal=false;
                    if(retained&&retained->deferUntilWarmup){
                        const auto originalIdentity=s.ConstructedOriginal(retained->identity,controller,global,id);
                        receiverIsOriginal=reinterpret_cast<std::uintptr_t>(receiver.m_Pointer)==originalIdentity;
                    }else{
                        auto roots=member("__stonksmp_native_global_roots");if(size(roots,2)!=2)throw 1;
                        const auto original=entry(roots,0);receiverIsOriginal=receiver.m_Pointer==original.m_Pointer;
                    }
                    if(!isStruct(receiver)||receiver.m_Pointer==global||receiverIsOriginal)throw 1;
                    const auto achievement=Number(required(receiver,"achievement_index"));
                    if(achievement<0||achievement>INT32_MAX||std::floor(achievement)!=achievement)throw 1;
                    out.stage="disposable_registry_unlock_native_result";
                    const auto unlocked=script(DisposableScript::UnlockEvaluator,{*condition});++out.nativeUnlockPredicates;
                    out.registryValueKind=static_cast<int>(unlocked.m_Kind);
                    if(unlocked.m_Kind!=VALUE_BOOL||!flag(unlocked))throw 1;
                    out.driverUnlockMatched=true;
                }else if(condition&&(condition->m_Kind!=VALUE_BOOL||!flag(*condition)))throw 1;
                out.stage="disposable_registry_incompatibilities";out.registryValueKind=-1;
                auto incompatible=required(definition,"incompatible_with");out.registryValueKind=static_cast<int>(incompatible.m_Kind);
                const auto n=size(incompatible,18);std::set<std::string> seen;
                for(std::size_t j=0;j<n;++j){out.stage="disposable_registry_incompatible_id";
                    const auto otherValue=entry(incompatible,j);out.registryValueKind=static_cast<int>(otherValue.m_Kind);const auto other=text(otherValue,64);
                    if(!characterselection::KnownNativePerk(other)||other==key||!seen.insert(other).second||selected(other))throw 1;
                }
                out.stage="disposable_registry_definition_identity";out.registryValueKind=-1;
                auto actual=script(DisposableScript::GetDefinition,{RValue(key)});out.registryValueKind=static_cast<int>(actual.m_Kind);
                if(actual.m_Kind!=VALUE_OBJECT||actual.m_Pointer!=definition.m_Pointer)throw 1;
            }
            registry.push_back({key,std::move(definition)});
        }
        out.stage="disposable_registry_selected_ids";
        if(!ids.contains("driver")||!ids.contains("debtor")||out.nativeUnlockPredicates!=(withPerks?1u:0u)||(withPerks&&!out.driverUnlockMatched))throw 1;
        const auto at=[&](const char* stage,int index=-1){out.stage=stage;out.registryIndex=index;out.registryValueKind=-1;out.numericComparison=false;out.observedNumber=0;out.expectedNumber=0;};
        const auto observedNumber=[&](const RValue& value){out.registryValueKind=static_cast<int>(value.m_Kind);const auto n=Number(value);out.observedNumber=n;return n;};
        const auto expectNumber=[&](const RValue& value,double expected){out.expectedNumber=expected;out.numericComparison=true;if(observedNumber(value)!=expected)throw 1;};
        const auto expectSize=[&](RValue& array,std::size_t expected){out.registryValueKind=static_cast<int>(array.m_Kind);out.expectedNumber=static_cast<double>(expected);out.numericComparison=true;
            std::size_t n=0;if(array.m_Kind!=VALUE_ARRAY||!AurieSuccess(s.engine->GetArraySize(array,n)))throw 1;
            out.observedNumber=static_cast<double>(n);if(n!=expected)throw 1;};
        out.registryPerkId="none";
        at("disposable_fresh_money_plus_unset");const auto freshPlus=member("money_plus");out.registryValueKind=static_cast<int>(freshPlus.m_Kind);if(freshPlus.m_Kind!=VALUE_UNDEFINED)throw 1;
        at("disposable_fresh_money_debt_unset");const auto freshDebt=member("money_debt");out.registryValueKind=static_cast<int>(freshDebt.m_Kind);if(freshDebt.m_Kind!=VALUE_UNDEFINED)throw 1;
        at("disposable_fresh_reputation_count");auto reps=member("t_bonus_rep");expectSize(reps,7);
        for(unsigned i=0;i<7;++i){at("disposable_fresh_reputation_value",static_cast<int>(i));expectNumber(entry(reps,i),0);}
        at("disposable_fresh_selection_struct");auto selection=member("chevck");out.registryValueKind=static_cast<int>(selection.m_Kind);if(!isStruct(selection))throw 1;
        at("disposable_fresh_selection_count");expectNumber(script(DisposableScript::CountSelected,{selection}),0);
        for(const char* name:{"t_descr","t_bonus"}){at(name[2]=='d'?"disposable_fresh_description_unset":"disposable_fresh_bonus_unset");
            const auto value=member(name);out.registryValueKind=static_cast<int>(value.m_Kind);
            if(value.m_Kind!=VALUE_UNDEFINED&&(value.m_Kind!=VALUE_STRING||!text(value,1).empty()))throw 1;
        }
        // Lower exactly the qualified normal selection-UI reset values on this
        // newly constructed C. Create does not initialize its money totals.
        // Public setters use the runner-managed RValue/string assignment path;
        // no mid-function entry or guessed fallback default is executed. The
        // fresh constructor-owned reputation array was verified zero above;
        // its seven fixed entries receive the same native REAL0 representation.
        at("disposable_native_ui_setup_description");setMember("t_descr",RValue(""));
        at("disposable_native_ui_setup_bonus");setMember("t_bonus",RValue(""));
        at("disposable_native_ui_setup_money_plus");setMember("money_plus",RValue(0.0));
        at("disposable_native_ui_setup_money_debt");setMember("money_debt",RValue(0.0));
        for(unsigned i=0;i<7;++i){at("disposable_native_ui_setup_reputation",static_cast<int>(i));RValue* value=nullptr;
            if(!AurieSuccess(s.engine->GetArrayEntry(reps,i,value))||!Readable(value,sizeof(*value)))throw 1;*value=RValue(0.0);
        }
        out.nativeUiSetupApplied=true;
        at("disposable_fresh_money_plus");expectNumber(member("money_plus"),0);
        at("disposable_fresh_money_debt");expectNumber(member("money_debt"),0);
        at("disposable_fresh_loan_count");auto loansBefore=s.Global("loans");expectSize(loansBefore,0);
        at("disposable_fresh_total_debt");expectNumber(s.Global("dolg"),0);
        at("disposable_fresh_car_list");const auto cars=s.Global("cars");out.registryValueKind=static_cast<int>(cars.m_Kind);
        expectNumber(builtin("ds_exists",{cars,RValue(2.0)}),1);
        at("disposable_fresh_car_count");const auto carCountBefore=observedNumber(builtin("ds_list_size",{cars}));
        if(carCountBefore<0||carCountBefore>4096||std::floor(carCountBefore)!=carCountBefore)throw 1;
        at("disposable_fresh_cash");out.cashBefore=observedNumber(s.Global("money"));
        at("disposable_declared_name");
        builtin("variable_global_set",{RValue("myname"),RValue(expectedName)});
        at("disposable_declared_birthday_month");builtin("variable_global_set",{RValue("birthday_month"),RValue(static_cast<double>(expectedBirthday.month))});
        at("disposable_declared_birthday_day");builtin("variable_global_set",{RValue("birthday_day"),RValue(static_cast<double>(expectedBirthday.day))});
        RValue yes(1.0);yes.m_Kind=VALUE_BOOL;
        for(const auto& definition:registry)if(selected(definition.id)){
            out.registryPerkId=definition.id;at("disposable_native_perk_selection");
            selection=script(DisposableScript::SetSelected,{selection,RValue(definition.id),yes});
            out.registryValueKind=static_cast<int>(selection.m_Kind);if(!isStruct(selection))throw 1;
            at("disposable_native_selection_store");setMember("chevck",selection);++out.selectedPerks;
        }
        at("disposable_selected_accumulation_count");expectNumber(RValue(static_cast<double>(out.selectedPerks)),static_cast<double>(expectedPerks));
        at("disposable_selected_native_count");expectNumber(script(DisposableScript::CountSelected,{selection}),static_cast<double>(expectedPerks));
        for(const auto& definition:registry){out.registryPerkId=definition.id;at("disposable_selected_native_flag");
            expectNumber(script(DisposableScript::IsSelected,{RValue(definition.id),selection}),selected(definition.id)?1:0);}
        out.selectionMatched=true;
        for(const auto& definition:registry)if(selected(definition.id)){
            out.registryPerkId=definition.id;at("disposable_native_perk_accumulation");
            const auto result=script(DisposableScript::GetTraits,{RValue(definition.id)});out.registryValueKind=static_cast<int>(result.m_Kind);if(result.m_Kind!=VALUE_UNDEFINED)throw 1;
        }
        out.registryPerkId="none";at("disposable_accumulated_money_plus");out.moneyPlus=observedNumber(member("money_plus"));
        at("disposable_accumulated_money_debt");out.moneyDebt=observedNumber(member("money_debt"));if(withPerks?out.moneyDebt<=0:out.moneyDebt!=0)throw 1;
        // This diagnostic deliberately stays outside normal capture Arm and its
        // ticket/grant/checkpoint state. The fixed original belongs to this
        // existing detour owner; no generic callback or overlapping hook exists.
        at("disposable_original_gostart");
        {
            CallLease lease;RValue result;out.originalCalls=1;
            hook.original(controller,controller,result,0,nullptr);
            out.originalReturned=true;
        }
        at("disposable_result_traits_struct");const auto traits=s.Global("traits");out.registryValueKind=static_cast<int>(traits.m_Kind);if(!isStruct(traits))throw 1;
        at("disposable_result_traits_count");expectNumber(script(DisposableScript::CountSelected,{traits}),static_cast<double>(expectedPerks));
        for(const auto& definition:registry){out.registryPerkId=definition.id;at("disposable_result_trait_flag");
            expectNumber(script(DisposableScript::IsSelected,{RValue(definition.id),traits}),selected(definition.id)?1:0);}
        out.registryPerkId="none";at("disposable_result_name");const auto actualName=s.Global("myname");out.registryValueKind=static_cast<int>(actualName.m_Kind);
        if(text(actualName,64)!=expectedName)throw 1;
        at("disposable_result_birthday_month");expectNumber(s.Global("birthday_month"),expectedBirthday.month);
        at("disposable_result_birthday_day");expectNumber(s.Global("birthday_day"),expectedBirthday.day);out.nameBirthdayMatched=true;
        at("disposable_result_car_list");const auto carsAfter=s.Global("cars");expectNumber(builtin("ds_exists",{carsAfter,RValue(2.0)}),1);
        at("disposable_result_car_count");expectNumber(builtin("ds_list_size",{carsAfter}),carCountBefore+(withPerks?1:0));out.driverCarMatched=true;
        at("disposable_result_cash");out.cashAfter=observedNumber(s.Global("money"));expectNumber(RValue(out.cashAfter),out.cashBefore+out.moneyPlus);
        at("disposable_result_debt");out.debtAfter=observedNumber(s.Global("dolg"));expectNumber(RValue(out.debtAfter),out.moneyDebt);
        at("disposable_result_loan_count");auto loans=s.Global("loans");expectSize(loans,withPerks?1u:0u);
        if(withPerks){
        at("disposable_result_loan_struct",0);const auto loan=entry(loans,0);out.registryValueKind=static_cast<int>(loan.m_Kind);if(!isStruct(loan))throw 1;
        at("disposable_result_loan_initial_principal",0);expectNumber(required(loan,"p0"),out.moneyDebt);
        at("disposable_result_loan_principal",0);expectNumber(required(loan,"p"),out.moneyDebt);
        at("disposable_result_loan_term",0);expectNumber(required(loan,"n"),36);
        at("disposable_result_loan_remaining_term",0);expectNumber(required(loan,"left"),36);
        at("disposable_result_loan_rate",0);expectNumber(required(loan,"r"),0.03);out.debtorLoanMatched=true;
        }else out.debtorLoanMatched=true; // exact declared baseline: no loan/debt/perk effect
    }catch(...){/* Failed or partial initialization remains disposable only. */}
    if(saveEntered){out.save=s.saveEvidence->EndDisposableOpeningSave();out.scopeClosed=out.save.closed;}
    s.disposableProgramActive=false;
    out.saveDeferred=out.originalReturned&&out.originalCalls==1&&out.save.entered&&out.save.closed&&!out.save.rejected
        &&out.save.calls==1&&out.save.intent.has_value()&&!out.save.nativeSaveExecuted;
    if(out.saveDeferred&&out.selectionMatched&&out.nameBirthdayMatched&&out.driverCarMatched&&out.debtorLoanMatched)
        out.stage="complete_native_driver_debtor_gostart_save_deferred";
    if(retained&&out.retainedCustodyReserved){const bool completed=out.saveDeferred&&out.selectionMatched&&out.nameBirthdayMatched&&out.driverCarMatched&&out.debtorLoanMatched;
        out.retainedCustodyCompleted=s.retainedCustody.Close(retained->identity,completed)&&completed;
        if(out.retainedCustodyCompleted)out.stage="complete_native_retained_gostart_save_deferred";}
    return out;
}
bool PrepareWorldWorkerSelection(YYTKInterface* engine,CInstance* control,bool steam)noexcept{try{
    if(!engine||!control)return false;
    const auto builtin=[&](const char* name,std::initializer_list<RValue> args){return engine->CallBuiltin(name,std::vector<RValue>(args));};
    RValue nativeId;if(!AurieSuccess(engine->GetBuiltin("id",control,NULL_INDEX,nativeId)))return false;
    const auto id=nativeId.ToInt64();if(id<0||static_cast<std::uint64_t>(id)>MaxExactId)return false;
    const auto field=[&](const char* name){return builtin("variable_instance_get",{nativeId,RValue(name)});};
    const auto global=[&](const char* name){return builtin("variable_global_get",{RValue(name)});};
    const auto type=builtin("asset_get_index",{RValue("o_control")});
    if(Number(builtin("instance_number",{type}))!=1||field("object_index").ToInt64()!=type.ToInt64()
        ||Number(global("startmode"))!=1||Number(field("onlyload"))>=0
        ||Number(field("startgame2"))!=1||Number(field("newday"))!=0)return false;
    const auto* image=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    for(const auto& pin:disposableUiSetup)
        if(!DisposableHashMatches(const_cast<unsigned char*>(image)+(steam?pin.steam:pin.gog),pin.size,steam?pin.steamHash:pin.gogHash))return false;
    const auto& pin=disposableScripts[static_cast<unsigned>(DisposableScript::CountSelected)];
    void* raw=nullptr;if(!AurieSuccess(engine->GetNamedRoutinePointer("gml_Script_trait_count_selected",&raw))||!Readable(raw,sizeof(CScript)))return false;
    const auto* script=static_cast<CScript*>(raw);if(!Readable(script->m_Functions,sizeof(YYGMLFuncs)))return false;
    auto* function=reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction);
    if(function!=image+(steam?pin.steam:pin.gog)||!DisposableHashMatches(function,pin.size,steam?pin.steamHash:pin.gogHash))return false;
    const auto selection=field("chevck");RValue count;
    if(!builtin("is_struct",{selection}).ToBoolean()
        ||!AurieSuccess(engine->CallGameScriptEx(count,"gml_Script_trait_count_selected",control,control,{selection}))||Number(count)!=0)return false;
    if(field("money_plus").m_Kind!=VALUE_UNDEFINED||field("money_debt").m_Kind!=VALUE_UNDEFINED)return false;
    for(const char* name:{"t_descr","t_bonus"}){const auto text=field(name);
        if(text.m_Kind!=VALUE_UNDEFINED&&(text.m_Kind!=VALUE_STRING||!text.ToString().empty()))return false;}
    auto reputation=field("t_bonus_rep");std::size_t size=0;
    if(reputation.m_Kind!=VALUE_ARRAY||!AurieSuccess(engine->GetArraySize(reputation,size))||size!=7)return false;
    std::array<RValue*,7> entries{};
    for(std::size_t i=0;i<entries.size();++i)
        if(!AurieSuccess(engine->GetArrayEntry(reputation,i,entries[i]))||!Readable(entries[i],sizeof(RValue))||Number(*entries[i])!=0)return false;
    // All source/identity/untouched-selection checks precede mutation. These
    // are the already-qualified native selection UI resets, not finances.
    for(const char* name:{"t_descr","t_bonus"})builtin("variable_instance_set",{nativeId,RValue(name),RValue("")});
    for(const char* name:{"money_plus","money_debt"})builtin("variable_instance_set",{nativeId,RValue(name),RValue(0.0)});
    for(auto* entry:entries)*entry=RValue(0.0);
    builtin("variable_global_set",{RValue("myname"),RValue("World worker")});
    builtin("variable_global_set",{RValue("birthday_month"),RValue(6.0)});
    builtin("variable_global_set",{RValue("birthday_day"),RValue(15.0)});
    return true;
}catch(...){return false;}}
bool NativeHostOpening::ReadyForFinalization(const creation::Record& record)const noexcept{const auto& s=*impl_;
    return GetCurrentThreadId()==s.thread&&s.ticket&&s.ticket->worldId==record.worldId&&s.ticket->context==record.context
        &&s.armed&&s.installed&&!s.failed&&!s.invalidated&&!s.inGostart&&!s.depth&&!calls.load();
}
bool NativeHostOpening::Arm(const creation::Record& record){auto& s=*impl_;
    if(s.disposableAttempted||!s.retainedCustody.Empty()||!s.constructedCustody.Empty())return false;
    if(s.ticket)return GetCurrentThreadId()==s.thread&&s.ticket->worldId==record.worldId&&s.ticket->context==record.context
        &&record.phase==creation::Phase::CharacterSelecting&&record.nativeAssigned&&!s.failed&&!s.invalidated;
    if((s.thread&&GetCurrentThreadId()!=s.thread)||s.attempted||s.failed||s.invalidated||!s.engine||!s.module||record.context.mappingRevision!=2
        ||record.phase!=creation::Phase::CharacterSelecting||!record.nativeAssigned||!record.context.requestId
        ||!Nonzero(record.worldId)||!Nonzero(record.context.session)||!Nonzero(record.context.host))return false;
    s.thread=GetCurrentThreadId();
    try{s.stage="verify_host_character_controller";auto control=s.Control();
        auto startmode=s.Global("startmode");s.stage="arm_startmode_expected_one";if(Number(startmode)!=1)throw 1;
        s.provenance.world=record.worldId;s.provenance.session=record.context.session;s.provenance.host=record.context.host;
        s.provenance.requestId=record.context.requestId;s.provenance.controllerId=s.ControllerId(control);
        s.provenance.edition=s.steam?Edition::Steam:Edition::Gog;s.provenance.gostartEntryRva=s.Entry();
        s.provenance.afterCreationReturnRva=s.EventCall()+5;s.provenance.nativeSaveCallRva=s.SaveCall();
        do {if(BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&s.provenance.creationEpoch),sizeof(s.provenance.creationEpoch),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)throw 1;
            s.provenance.creationEpoch&=MaxExactId;}while(!s.provenance.creationEpoch);
        s.ticket=record;s.store=std::make_unique<Store>(s.privateRoot);s.armed=s.installed||s.Install(this);return s.armed;
    }catch(...){s.Reject();return false;}
}
void NativeHostOpening::BeforeGostart(){auto& s=*impl_;if(GetCurrentThreadId()!=s.thread)return;++s.depth;
    if(s.depth>1&&s.attempted&&!s.captured&&!s.failed){s.Reject("nested_gostart_rejected");return;}
    if(!s.armed||s.invalidated||s.failed||s.attempted||s.depth!=1)return;s.attempted=true;
    try{s.stage="read_actual_selection";auto control=s.Control();s.SameController(control);
        auto startmode=s.Global("startmode");s.stage="gostart_entry_startmode_expected_one";if(Number(startmode)!=1)throw 1;
        s.selection=s.ReadSelection(control);
        // Canonical selection framing includes trusted provenance; the fixed
        // nonzero placeholder is replaced by its actual SHA256 below.
        Opening selected;selected.provenance=s.provenance;selected.provenance.selectionFingerprint[0]=1;selected.fields=s.selection;
        s.stage="actual_selection_canonical_encoding";auto bytes=Encode(selected);if(bytes.code!=CodecCode::Accepted)throw 1;
        s.stage="actual_selection_fingerprint";
        s.provenance.selectionFingerprint=Hash(bytes.bytes);s.inGostart=true;s.stage="owned_native_gostart_active";
        if(s.baseCapture&&s.ticket){try{
            const auto bound=s.baseCapture->BindEngineThread(s.thread);
            auto base=bound?s.baseCapture->CaptureBeforeGostart(*s.ticket,s.provenance):actorbase::Result{};
            s.Say(std::string("actor_base_capture code=")+actorbase::Name(base.code)+" stage="+actorbase::Name(base.diagnostic.stage)
                +" field="+std::to_string(base.diagnostic.field)+" kind="+std::to_string(base.diagnostic.nativeKind)+" whole_actor_ready=0");
            for(const auto& unavailable:base.unavailable)s.Say(std::string("actor_base_unavailable stage=")+actorbase::Name(unavailable.stage)
                +" field="+std::to_string(unavailable.field)+" kind="+std::to_string(unavailable.nativeKind));
            if(base.record)s.capturedBase=std::move(base.record);
        }catch(...){s.Say("actor_base_capture unavailable whole_actor_ready=0");}}
        if(s.saveEvidence&&s.ticket){
            s.saveEvidenceArmed=s.saveEvidence->Arm(s.provenance,*s.ticket,s.nativeProfileRoot);
            if(s.saveEvidenceArmed)s.saveEvidence->BeforeGostart();
            s.Say(s.saveEvidenceArmed?"save_evidence_armed":"save_evidence_arm_unavailable");
        }
    }catch(...){s.Reject();}
}
void NativeHostOpening::AfterGostart(bool returned)noexcept{auto& s=*impl_;if(GetCurrentThreadId()!=s.thread)return;
    if(s.depth==1&&s.saveEvidenceArmed){if(returned)s.saveEvidence->AfterGostart();else s.saveEvidence->OriginalAborted();}
    if(s.depth)--s.depth;
    if(!s.depth){s.inGostart=false;if(s.attempted&&!s.captured&&!s.failed)s.Reject("matching_after_creation_not_observed");}}
bool NativeHostOpening::BeforeMods(CInstance* self,int argc,RValue** args,void* caller){auto& s=*impl_;
    s.BeforeLoadMods(self,argc,args,caller);
    if(GetCurrentThreadId()!=s.thread||!s.inGostart||s.depth!=1||s.failed||s.invalidated||s.captured
        ||caller!=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+s.EventCall()+5)return false;
    try{s.stage="verify_exact_after_creation_boundary";
        if(argc!=3||!args||!args[0]||args[0]->m_Kind!=VALUE_STRING||!Name(args[0]->ToCString(),"after_creating_character"))throw 1;
        auto control=s.Control();s.SameController(control);if(s.LiveId(self)!=s.provenance.controllerId)throw 1;return true;
    }catch(...){s.Reject();return false;}
}
void NativeHostOpening::AfterMods(CInstance* self,bool matching,bool returned)noexcept{auto& s=*impl_;
    s.AfterLoadMods(self,returned);if(!returned)return;
    if(!matching||GetCurrentThreadId()!=s.thread||!s.inGostart||s.depth!=1||s.failed||s.invalidated||s.captured)return;
    try{s.stage="read_partial_after_callback_fields";auto control=s.Control();s.SameController(control);
        if(s.LiveId(self)!=s.provenance.controllerId)throw 1;
        Opening opening;opening.provenance=s.provenance;opening.fields=s.ReadAfterCallbacks(control);
        s.stage="persist_prepared_raw_capture";auto result=s.store->Prepare(opening);
        if((result.code!=StoreCode::Committed&&result.code!=StoreCode::Duplicate)||!result.record)throw 1;
        s.capturedOpening=std::move(result.record);
        if(s.saveEvidenceArmed&&!s.saveEvidence->SealOpening(*s.capturedOpening,s.EventCall()+5))s.Say("save_evidence_seal_unavailable");
        s.captured=true;s.armed=false;s.stage="prepared_partial_raw_capture_stored";s.Say(s.stage);
    }catch(...){s.Reject();}
}
void NativeHostOpening::Tick(){auto& s=*impl_;if(!s.ticket||GetCurrentThreadId()!=s.thread||s.failed||s.invalidated)return;
    if(s.captured){
        if(s.capturedBase&&!s.basePersistenceAttempted&&!s.inGostart&&!s.depth&&!calls.load()){
            s.basePersistenceAttempted=true;
            const auto stored=actorbase::PersistDetached(*s.capturedBase,s.privateRoot/"actor-bases");
            s.Say(std::string("actor_base_store code=")+actorbase::Name(stored.code)+" stage="+stored.stage
                +" error="+std::to_string(stored.error)+" bytes="+std::to_string(stored.bytes)+" whole_actor_ready=0");
        }
        // Derive identities from the immutable committed DATA receipt only,
        // after the native creation/callback stack has fully unwound. This
        // never reparses native handles, edits inventory or publishes an actor.
        if(s.assetPreparationAttempted||s.inGostart||s.depth||calls.load())return;
        s.assetPreparationAttempted=true;
        try{
            if(!s.capturedOpening)throw 1;
            actorstate::AssetIdentityStore assets(s.privateRoot);
            const auto result=assets.Prepare(*s.capturedOpening,s.provenance.host);
            if((result.code==actorstate::Code::Committed||result.code==actorstate::Code::Duplicate)&&result.assets){
                s.stage="prepared_partial_asset_identities_stored";s.Say(s.stage);
            }else{
                s.stage="prepared_raw_capture_asset_identities_unavailable";
                s.Say(s.stage+" code="+actorstate::CodeName(result.code));
            }
        }catch(...){s.stage="prepared_raw_capture_asset_identities_unavailable";s.Say(s.stage);}
        // A sidecar failure preserves the raw receipt. No per-frame retry or
        // native creation replay; recovery can retry the same receipt safely.
        s.capturedOpening.reset();return;
    }
    try{auto control=s.Control();s.SameController(control);if(!s.inGostart&&Number(s.Global("startmode"))!=1)s.Reject("character_epoch_ended_without_capture");}
    catch(...){s.Reject("host_controller_changed");}
}
void NativeHostOpening::Invalidate()noexcept{auto& s=*impl_;if(!s.ticket||GetCurrentThreadId()!=s.thread)return;
    if(s.saveEvidenceArmed)s.saveEvidence->Invalidate();
    s.invalidated=true;s.armed=false;if(!s.captured&&!s.failed)s.Reject("trusted_host_epoch_invalidated");}
bool NativeHostOpening::Reset(){auto& s=*impl_;
    if(s.disposableAttempted||!s.retainedCustody.Empty()||!s.constructedCustody.Empty()||!CanShutdown()||(s.thread&&GetCurrentThreadId()!=s.thread))return false;
    try{
        // Copy potentially allocating configuration first. In particular a
        // failing path/function copy must leave the old ticket/hooks intact.
        auto replacement=std::make_unique<Impl>();replacement->engine=s.engine;replacement->module=s.module;
        replacement->steam=s.steam;replacement->privateRoot=s.privateRoot;replacement->log=s.log;
        replacement->saveEvidence=s.saveEvidence;replacement->nativeProfileRoot=s.nativeProfileRoot;
        replacement->continuationGate=s.continuationGate;
        replacement->afterSaveLoadObserver=s.afterSaveLoadObserver;
        replacement->afterSaveLoadCursor=s.afterSaveLoadCursor;
        replacement->loadDiagnosticCount.store(s.loadDiagnosticCount.load());
        if(s.baseCapture)replacement->baseCapture=std::make_unique<actorbase::NativeActorBase>(s.engine,s.steam);
        if(owner==this&&(s.continuationGate||s.afterSaveLoadObserver)){replacement->thread=s.thread;replacement->installed=s.installed;}
        else if(owner==this&&!s.Remove())return false;
        impl_.swap(replacement);return true;
    }catch(...){return false;}
}
bool NativeHostOpening::CanShutdown()const noexcept{return !calls.load()&&!impl_->depth&&!impl_->inGostart
    &&!impl_->disposableProgramActive&&!impl_->retainedCustody.Active()&&(owner!=this||GetCurrentThreadId()==impl_->thread);}
bool NativeHostOpening::Shutdown(){auto& s=*impl_;if(!CanShutdown())return false;s.armed=false;s.invalidated=true;return owner==this?s.Remove():true;}
const char* NativeHostOpening::Stage()const noexcept{return impl_->stage.c_str();}
}
