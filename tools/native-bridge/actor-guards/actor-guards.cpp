#include "actor-guards.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>
namespace stonks::actors {
using namespace YYTK;using namespace Aurie;
namespace {
constexpr std::array names{"achivka","achivka_process_queue","achiv_global_save","play_sfx","Pusto"};
struct Hook {void* source=nullptr;PFUNC_YYGMLScript original=nullptr;std::string id;bool owned=false;};
std::array<Hook,names.size()> hooks;
std::array<PFUNC_YYGMLScript,names.size()> entries{};
std::array<std::size_t,names.size()> canonical{};
ActorGuards* owner=nullptr;
thread_local unsigned depth=0;
std::atomic<unsigned> activeScopes{0},activeCalls{0};
std::atomic<bool> affinityBroken{false};
std::array<std::atomic<std::uint64_t>,names.size()> intercepted{},forwarded{};
bool Memory(void* address,std::size_t bytes,bool executable=false){
    if(!address||!bytes)return false;MEMORY_BASIC_INFORMATION p{};
    if(!VirtualQuery(address,&p,sizeof(p))||p.State!=MEM_COMMIT||(p.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    auto start=reinterpret_cast<std::uintptr_t>(address),end=reinterpret_cast<std::uintptr_t>(p.BaseAddress)+p.RegionSize;
    if(start>end||bytes>end-start)return false;
    auto access=p.Protect&255;
    if(executable)return access==PAGE_EXECUTE||access==PAGE_EXECUTE_READ||access==PAGE_EXECUTE_READWRITE||access==PAGE_EXECUTE_WRITECOPY;
    return access!=PAGE_EXECUTE;
}
bool ExactName(const char* actual,const char* expected){
    const auto n=std::strlen(expected);
    return Memory(const_cast<char*>(actual),n+1)&&std::memcmp(actual,expected,n+1)==0;
}
bool ScriptName(const char* actual,const char* shortName){
    return ExactName(actual,shortName)||ExactName(actual,(std::string("gml_Script_")+shortName).c_str());
}
bool RunnerText(void* address){
    if(!Memory(address,1,true))return false;
    auto base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    MEMORY_BASIC_INFORMATION page{};if(!VirtualQuery(address,&page,sizeof(page))||page.AllocationBase!=base||page.Type!=MEM_IMAGE)return false;
    if(!Memory(base,sizeof(IMAGE_DOS_HEADER)))return false;
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0||dos->e_lfanew>1048576)return false;
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    if(!Memory(nt,sizeof(*nt))||nt->Signature!=IMAGE_NT_SIGNATURE||nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC||nt->FileHeader.NumberOfSections>96)return false;
    auto sections=IMAGE_FIRST_SECTION(nt);
    if(!Memory(sections,nt->FileHeader.NumberOfSections*sizeof(*sections)))return false;
    auto rva=reinterpret_cast<unsigned char*>(address)-base;
    for(unsigned i=0;i<nt->FileHeader.NumberOfSections;++i){auto& section=sections[i];
        if(std::memcmp(section.Name,".text\0\0\0",8)==0&&(section.Characteristics&IMAGE_SCN_MEM_EXECUTE)&&rva>=section.VirtualAddress&&static_cast<std::uint64_t>(rva)-section.VirtualAddress<section.Misc.VirtualSize)return true;
    }return false;
}
struct CallLease {CallLease(){++activeCalls;}~CallLease(){--activeCalls;}};
template<std::size_t I>RValue& Detour(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
    CallLease lease;
    if(depth&&owner){
        ++intercepted[I];if constexpr(I==0)owner->Capture(argc,args);
        result=RValue(0.0);return result;
    }
    ++forwarded[I];
    if(auto original=hooks[I].original)return original(self,other,result,argc,args);
    result=RValue(0.0);return result; // incomplete install never grants a GuestScope
}
template<std::size_t... I>constexpr auto Destinations(std::index_sequence<I...>){return std::array<PFUNC_YYGMLScript,sizeof...(I)>{&Detour<I>...};}
constexpr auto destinations=Destinations(std::make_index_sequence<names.size()>{});
}
ActorGuards::ActorGuards(YYTKInterface* engine,AurieModule* module,const std::filesystem::path& directory,Log log)
 :engine_(engine),module_(module),log_(std::move(log)){
    std::error_code error;allowed_=engine_&&module_&&std::filesystem::is_regular_file(directory/"native-actor-scope-probe.enabled",error)&&!error;
}
void ActorGuards::Say(const std::string& text){if(log_)log_("actor_guards "+text);}
bool ActorGuards::OnThread(){auto current=GetCurrentThreadId();if(!thread_)thread_=current;return thread_==current;}
bool ActorGuards::Install(){
    if(!allowed_||!OnThread()||failed_||affinityBroken.load()||(owner&&owner!=this))return false;
    if(installed_)return true;owner=this;
    std::array<void*,names.size()> resolved{};
    // ResolveNamedRoutinePointer equivalent in the pinned SDK returns CScript,
    // never reinterpret its address as a native function.
    for(std::size_t i=0;i<names.size();++i){
        void* pointer=nullptr;const auto full=std::string("gml_Script_")+names[i];
        if(!AurieSuccess(engine_->GetNamedRoutinePointer(full.c_str(),&pointer))||!Memory(pointer,sizeof(CScript))){failed_=true;owner=nullptr;Say("script resolution failed: "+full);return false;}
        auto script=static_cast<CScript*>(pointer);
        if(!ScriptName(script->m_Name,names[i])||!Memory(script->m_Functions,sizeof(YYGMLFuncs))||!ScriptName(script->m_Functions->m_Name,names[i])){failed_=true;owner=nullptr;Say("script identity failed: "+full);return false;}
        resolved[i]=reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction);
        if(!RunnerText(resolved[i])){failed_=true;owner=nullptr;Say("script is outside pinned runner text: "+full);return false;}
        entries[i]=script->m_Functions->m_ScriptFunction;
    }
    for(std::size_t i=0;i<names.size();++i){
        canonical[i]=i;
        for(std::size_t j=0;j<i;++j)if(resolved[j]==resolved[i]){
            // Capture versus suppress-only policies cannot share an entry;
            // identical suppress-only aliases need just one owned detour.
            if(j==0){failed_=true;Say("capture-policy script alias rejected");RemoveHooks();return false;}
            canonical[i]=canonical[j];break;
        }
        if(canonical[i]!=i)continue;
        auto& hook=hooks[i];hook.source=resolved[i];hook.id="StonksMP.Actor.Script."+std::to_string(i);
        // Never adopt another module's preexisting hook identifier.
        if(MmHookExists(module_,hook.id)!=AURIE_OBJECT_NOT_FOUND){failed_=true;RemoveHooks();return false;}
        void* trampoline=nullptr;auto status=MmCreateHook(module_,hook.id,hook.source,reinterpret_cast<void*>(destinations[i]),&trampoline);
        auto present=MmHookExists(module_,hook.id);hook.owned=AurieSuccess(status)||AurieSuccess(present);
        if(!trampoline&&hook.owned)trampoline=MmGetHookTrampoline(module_,hook.id);
        hook.original=reinterpret_cast<PFUNC_YYGMLScript>(trampoline);
        if(!AurieSuccess(status)||!AurieSuccess(present)||MmGetHookTrampoline(module_,hook.id)!=trampoline||!Memory(trampoline,1,true)||trampoline==hook.source||trampoline==reinterpret_cast<void*>(destinations[i])){failed_=true;Say("script hook install failed");RemoveHooks();return false;}
    }
    installed_=true;Say("native script guards installed; financial actions remain disabled");return true;
}
bool ActorGuards::RemoveHooks(){
    bool removed=true;
    for(std::size_t i=hooks.size();i-->0;){auto& h=hooks[i];if(!h.owned)continue;
        auto status=MmRemoveHook(module_,h.id);auto exists=MmHookExists(module_,h.id);
        if((status!=AURIE_SUCCESS&&status!=AURIE_OBJECT_NOT_FOUND)||exists!=AURIE_OBJECT_NOT_FOUND){removed=false;Say("hook removal failed; keep module loaded");}else h=Hook{};
    }
    installed_=false;verified_=false;if(removed){owner=nullptr;entries.fill(nullptr);}return removed;
}
ActorGuards::GuestScope::GuestScope(ActorGuards& guards)noexcept:owner_(&guards),thread_(GetCurrentThreadId()),active_(false){
    if(!guards.installed_||guards.failed_||owner!=&guards||thread_!=guards.thread_||affinityBroken.load()||depth==std::numeric_limits<unsigned>::max())return;
    ++depth;++activeScopes;active_=true;
}
ActorGuards::GuestScope::~GuestScope(){if(!active_)return;if(GetCurrentThreadId()!=thread_){affinityBroken=true;return;}--depth;--activeScopes;}
void ActorGuards::Capture(int argc,RValue** args)noexcept{
    if(count_==awards_.size()){++dropped_;captureOverflowed_=true;return;}
    auto& out=awards_[count_++];out=AwardInput{};out.argumentCount=argc>0?static_cast<unsigned>(argc):0;
    out.unsupported=argc<0||argc>4;out.overflow=argc>4;
    out.capturedCount=std::min(out.argumentCount,4u);
    for(unsigned i=0;i<out.capturedCount;++i){
        if(!args||!args[i]){out.unsupported=true;continue;}const auto& value=*args[i];
        if(value.m_Kind==VALUE_STRING){
            const char* text=value.ToCString();bool copied=false;
            for(unsigned j=0;text&&j<129;++j){
                if(!Memory(const_cast<char*>(text+j),1))break;
                if(!text[j]){out.strings[i][j]=0;copied=true;break;}
                if(j<128)out.strings[i][j]=text[j];
            }
            if(copied)out.kinds[i]=AwardInput::Kind::String;
            else {out.unsupported=true;out.overflow=true;out.strings[i].fill(0);}
            continue;
        }
        if(value.m_Kind!=VALUE_REAL&&value.m_Kind!=VALUE_INT32&&value.m_Kind!=VALUE_INT64&&value.m_Kind!=VALUE_BOOL){out.unsupported=true;continue;}
        auto number=value.ToDouble();if(std::isfinite(number)){out.values[i]=number;out.kinds[i]=AwardInput::Kind::Number;}else out.unsupported=true;
    }
}
std::size_t ActorGuards::DrainAwards(std::span<AwardInput> output)noexcept{
    if(GetCurrentThreadId()!=thread_||depth)return 0;auto take=std::min(output.size(),count_);
    std::copy_n(awards_.begin(),take,output.begin());std::move(awards_.begin()+take,awards_.begin()+count_,awards_.begin());count_-=take;return take;
}
bool ActorGuards::Probe(){
    if(!installed_||!OnThread()||depth||affinityBroken.load()||count_==awards_.size())return false;
    CInstance* global=nullptr;if(!AurieSuccess(engine_->GetGlobalInstance(&global))||!global)return false;
    const auto pusto=canonical[4];
    const auto beforeForward=forwarded[pusto].load(),beforePusto=intercepted[pusto].load(),beforeAward=intercepted[0].load();
    const auto beforeCount=count_;
    RValue result;entries[4](global,global,result,0,nullptr);
    {GuestScope scope(*this);if(!scope)return false;entries[4](global,global,result,0,nullptr);
        RValue invalid(-1.0);RValue* args[]{&invalid};entries[0](global,global,result,1,args);}
    bool pass=forwarded[pusto].load()==beforeForward+1&&intercepted[pusto].load()==beforePusto+1&&intercepted[0].load()==beforeAward+1
        &&count_==beforeCount+1&&awards_[beforeCount].capturedCount==1&&awards_[beforeCount].kinds[0]==AwardInput::Kind::Number&&awards_[beforeCount].values[0]==-1;
    // The synthetic invalid ID never becomes a later guest's award input.
    if(count_==beforeCount+1){awards_[beforeCount]=AwardInput{};count_=beforeCount;}
    verified_=pass;
    if(!pass)failed_=true; // actual interception mismatch quarantines future scopes
    Say(pass?"nonmutating native script scope probe passed":"native script scope probe failed");return pass;
}
bool ActorGuards::ProbeVerified()const noexcept{return installed_&&verified_&&!failed_&&!affinityBroken.load();}
bool ActorGuards::CanShutdown()const noexcept{
    return !activeScopes.load()&&!activeCalls.load()&&!affinityBroken.load()
        &&(owner!=this||thread_==GetCurrentThreadId());
}
bool ActorGuards::Shutdown(){
    if(!CanShutdown()){Say("shutdown refused: active/broken scope or wrong engine thread");return false;}
    allowed_=false;return owner==this?RemoveHooks():true;
}
}
