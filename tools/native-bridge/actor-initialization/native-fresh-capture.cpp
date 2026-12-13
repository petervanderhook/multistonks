#include "native-fresh-capture.hpp"
#include <intrin.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <utility>
namespace stonks::initialization {
using namespace YYTK;using namespace Aurie;
namespace {
struct Hook {void* source=nullptr;PFUNC_YYGMLScript original=nullptr;std::string id;bool owned=false;};
std::array<Hook,2> hooks;
NativeFreshCapture* owner=nullptr;
std::atomic<unsigned> calls{0};
struct CallLease {CallLease(){++calls;}~CallLease(){--calls;}};
bool Readable(void* address,std::size_t size){MEMORY_BASIC_INFORMATION p{};
    if(!address||!VirtualQuery(address,&p,sizeof(p))||p.State!=MEM_COMMIT||(p.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    const auto start=reinterpret_cast<std::uintptr_t>(address),end=reinterpret_cast<std::uintptr_t>(p.BaseAddress)+p.RegionSize;
    return start<=end&&size<=end-start&&(p.Protect&255)!=PAGE_EXECUTE;
}
bool Executable(void* address){MEMORY_BASIC_INFORMATION p{};if(!address||!VirtualQuery(address,&p,sizeof(p))||p.State!=MEM_COMMIT||(p.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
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
    for(unsigned i=0;i<nt->FileHeader.NumberOfSections;++i)if(std::memcmp(sections[i].Name,".text\0\0\0",8)==0&&(sections[i].Characteristics&IMAGE_SCN_MEM_EXECUTE)&&rva>=sections[i].VirtualAddress&&static_cast<std::uint64_t>(rva)-sections[i].VirtualAddress<sections[i].Misc.VirtualSize)return true;
    return false;
}
bool Name(const char* actual,const std::string& expected){return Readable(const_cast<char*>(actual),expected.size()+1)&&std::memcmp(actual,expected.c_str(),expected.size()+1)==0;}
bool Number(const RValue& v){return v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64||v.m_Kind==VALUE_BOOL;}
double Finite(const RValue& v){if(!Number(v)||!std::isfinite(v.ToDouble()))throw std::runtime_error("unsupported numeric field");return v.ToDouble();}
bool ValidKey(const Key& key){return std::any_of(key.begin(),key.end(),[](auto b){return b!=0;});}
RValue& Gostart(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
    CallLease call;auto* current=owner;if(current)current->BeforeGostart();
    struct Exit {NativeFreshCapture* value;~Exit(){if(value)value->AfterGostart();}} exit{current};
    if(hooks[0].original)return hooks[0].original(self,other,result,argc,args);
    result=RValue();return result;
}
__declspec(noinline) RValue& Mods(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
    void* returnAddress=_ReturnAddress();CallLease call;if(owner)owner->BeforeMods(self,argc,args,returnAddress);
    if(hooks[1].original)return hooks[1].original(self,other,result,argc,args);
    result=RValue();return result;
}
}
struct NativeFreshCapture::Impl {
    YYTKInterface* engine;AurieModule* module;Edition edition;Log log;
    bool allowed=false,installed=false,failed=false,armed=false,attempted=false,inGostart=false,captured=false,invalidated=false;
    DWORD thread=0;unsigned depth=0;const char* stage="disabled";
    Key session{},seed{};std::uint64_t nonce=0;std::vector<Key> approved;std::vector<ActorRecord> records;
    FreshInitializer initializer;Selection selection;std::int64_t controllerId=-1;
    PFUNC_YYGMLScript level=nullptr;
    std::uint64_t Entry()const{return edition==Edition::Steam?0x8797e0:0x87a100;}
    std::uint64_t EventCall()const{return edition==Edition::Steam?0x87da93:0x87e3b3;}
    std::uint64_t ModsEntry()const{return edition==Edition::Steam?0x9e0bf0:0x9e0f70;}
    void Say(const char* label){if(log)log(std::string("native_fresh_capture ")+label);}
    void Reject()noexcept{armed=false;failed=true;initializer.Invalidate();try{Say(stage);}catch(...) {}}
    RValue Global(const char* name){stage=name;
        if(!engine->CallBuiltin("variable_global_exists",{RValue(name)}).ToBoolean())throw 1;
        return engine->CallBuiltin("variable_global_get",{RValue(name)});
    }
    RValue Member(const RValue& self,const char* name){stage=name;
        if(!engine->CallBuiltin("variable_instance_exists",{self,RValue(name)}).ToBoolean())throw 1;
        return engine->CallBuiltin("variable_instance_get",{self,RValue(name)});
    }
    std::size_t Size(RValue& v,std::size_t maximum){std::size_t size=0;
        if(v.m_Kind!=VALUE_ARRAY||!AurieSuccess(engine->GetArraySize(v,size))||size>maximum)throw 1;return size;
    }
    RValue Element(RValue& value,std::size_t index){RValue* entry=nullptr;if(!AurieSuccess(engine->GetArrayEntry(value,index,entry))||!entry)throw 1;return *entry;}
    template<std::size_t N>std::array<double,N> Array(const char* name){auto v=Global(name);if(Size(v,4096)<N)throw 1;std::array<double,N> out;
        for(std::size_t i=0;i<N;++i)out[i]=Finite(Element(v,i));return out;
    }
    RValue Control(){stage="single_controller";auto object=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        if(Finite(engine->CallBuiltin("instance_number",{object}))!=1)throw 1;
        auto instance=engine->CallBuiltin("instance_find",{object,RValue(0)});if(!engine->CallBuiltin("instance_exists",{instance}).ToBoolean())throw 1;return instance;
    }
    std::int64_t Id(const RValue& instance){auto v=Member(instance,"id");if(v.m_Kind==VALUE_REF){auto id=v.ToInt64();if(id>=0&&static_cast<std::uint64_t>(id)<=MaxExact)return id;throw 1;}
        auto value=Finite(v);if(value<0||value>static_cast<double>(MaxExact)||std::floor(value)!=value)throw 1;return static_cast<std::int64_t>(value);
    }
    std::int64_t LiveId(CInstance* self){stage="live_completion_self_id";RValue value;
        if(!self||!AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,value)))throw 1;
        if(value.m_Kind==VALUE_REF){auto id=value.ToInt64();if(id>=0&&static_cast<std::uint64_t>(id)<=MaxExact)return id;throw 1;}
        auto id=Finite(value);if(id<0||id>static_cast<double>(MaxExact)||std::floor(id)!=id)throw 1;return static_cast<std::int64_t>(id);
    }
    std::uint64_t Traits(){auto traits=Global("traits");stage="canonical_traits_struct";
        if(!engine->CallBuiltin("is_struct",{traits}).ToBoolean())throw 1;
        auto names=engine->CallBuiltin("variable_struct_get_names",{traits});auto count=Size(names,256);std::uint64_t selected=0;
        for(std::size_t i=0;i<count;++i){auto key=Element(names,i);if(key.m_Kind!=VALUE_STRING)throw 1;
            auto value=Finite(engine->CallBuiltin("variable_struct_get",{traits,key}));if(value!=0&&value!=1)throw 1;if(value==1)++selected;
        }return selected;
    }
    std::uint64_t EmptyAssets(const RValue& control,const char* name){auto value=Member(control,name);return static_cast<std::uint64_t>(Size(value,4096));}
    void ZeroSelection(const RValue& control){
        for(const char* name:{"money_plus","money_debt"})if(Finite(Member(control,name))!=0)throw 1;
        auto bonuses=Member(control,"t_bonus_rep");stage="t_bonus_rep";if(Size(bonuses,128)!=CharacterStats)throw 1;
        for(std::size_t i=0;i<CharacterStats;++i)if(Finite(Element(bonuses,i))!=0)throw 1;
        if(Finite(Global("startcompany_mode"))!=0||Traits()!=0)throw 1;
    }
    PFUNC_YYGMLScript Resolve(const char* shortName,std::uint64_t expected){
        std::string full=std::string("gml_Script_")+shortName;void* pointer=nullptr;
        if(!AurieSuccess(engine->GetNamedRoutinePointer(full.c_str(),&pointer))||!Readable(pointer,sizeof(CScript)))throw 1;
        auto script=static_cast<CScript*>(pointer);if((!Name(script->m_Name,full)&&!Name(script->m_Name,shortName))||!Readable(script->m_Functions,sizeof(YYGMLFuncs))||(!Name(script->m_Functions->m_Name,full)&&!Name(script->m_Functions->m_Name,shortName)))throw 1;
        auto fn=script->m_Functions->m_ScriptFunction;auto address=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+expected;
        if(reinterpret_cast<void*>(fn)!=address||!Text(address))throw 1;return fn;
    }
    bool Remove(){bool removed=true;for(std::size_t i=hooks.size();i-->0;){auto& h=hooks[i];if(!h.owned)continue;
        auto status=MmRemoveHook(module,h.id);auto exists=MmHookExists(module,h.id);
        if((status!=AURIE_SUCCESS&&status!=AURIE_OBJECT_NOT_FOUND)||exists!=AURIE_OBJECT_NOT_FOUND)removed=false;else h=Hook{};
        }installed=false;if(removed)owner=nullptr;return removed;
    }
    bool Install(NativeFreshCapture* adapter){
        if(owner&&owner!=adapter)return false;owner=adapter;
        try{stage="resolve_native_entries";
            std::array<PFUNC_YYGMLScript,2> sources{Resolve("gostart",Entry()),Resolve("mods_call_event",ModsEntry())};
            level=Resolve("check_level_rep",edition==Edition::Steam?0x500920:0x501240);
            auto base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr)),call=base+EventCall();stage="verified_completion_call";
            if(!Text(call)||!Readable(call,5)||call[0]!=0xe8)throw 1;std::int32_t relative=0;std::memcpy(&relative,call+1,4);
            if(call+5+relative!=reinterpret_cast<unsigned char*>(sources[1]))throw 1;
            std::array<PFUNC_YYGMLScript,2> destinations{Gostart,Mods};
            for(std::size_t i=0;i<2;++i){auto& h=hooks[i];h.source=reinterpret_cast<void*>(sources[i]);h.id="StonksMP.Fresh.Script."+std::to_string(i);
                if(MmHookExists(module,h.id)!=AURIE_OBJECT_NOT_FOUND)throw 1;void* trampoline=nullptr;
                auto status=MmCreateHook(module,h.id,h.source,reinterpret_cast<void*>(destinations[i]),&trampoline);auto present=MmHookExists(module,h.id);
                h.owned=AurieSuccess(status)||AurieSuccess(present);if(!trampoline&&h.owned)trampoline=MmGetHookTrampoline(module,h.id);
                h.original=Executable(trampoline)?reinterpret_cast<PFUNC_YYGMLScript>(trampoline):nullptr;
                if(!AurieSuccess(status)||!AurieSuccess(present)||!Executable(trampoline)||MmGetHookTrampoline(module,h.id)!=trampoline||trampoline==h.source||trampoline==reinterpret_cast<void*>(destinations[i]))throw 1;
            }installed=true;stage="armed_waiting_gostart";Say(stage);return true;
        }catch(...){failed=true;Say(stage);Remove();return false;}
    }
};
NativeFreshCapture::NativeFreshCapture(YYTKInterface* engine,AurieModule* module,Edition edition,const std::filesystem::path& directory,Log log):impl_(std::make_unique<Impl>()){
    impl_->engine=engine;impl_->module=module;impl_->edition=edition;impl_->log=std::move(log);impl_->records.reserve(MaxActors);impl_->approved.reserve(MaxActors);
    std::error_code error;impl_->allowed=engine&&module&&(edition==Edition::Steam||edition==Edition::Gog)&&std::filesystem::is_regular_file(directory/"native-fresh-actor-probe.enabled",error)&&!error;
    if(impl_->allowed)impl_->stage="opt_in_waiting_host_arm";
}
NativeFreshCapture::~NativeFreshCapture()=default;
bool NativeFreshCapture::Arm(const Key& session,const Key& seed,std::uint64_t nonce,std::span<const Key> roster){
    auto& s=*impl_;if(!s.allowed||s.invalidated||s.armed||s.attempted||s.failed||s.installed||!ValidKey(session)||!ValidKey(seed)||!nonce||nonce>MaxExact||roster.empty()||roster.size()>MaxActors)return false;
    for(std::size_t i=0;i<roster.size();++i){if(!ValidKey(roster[i]))return false;for(std::size_t j=0;j<i;++j)if(roster[i]==roster[j])return false;}
    s.thread=GetCurrentThreadId();s.session=session;s.seed=seed;s.nonce=nonce;s.approved.assign(roster.begin(),roster.end());
    s.armed=s.Install(this);return s.armed;
}
void NativeFreshCapture::BeforeGostart(){auto& s=*impl_;if(GetCurrentThreadId()!=s.thread)return;++s.depth;
    if(s.depth>1&&s.attempted&&!s.captured&&!s.failed){s.stage="nested_gostart_rejected";s.Reject();return;}
    if(!s.armed||s.invalidated||s.failed||s.attempted||s.depth!=1)return;
    s.attempted=true;
    try{auto control=s.Control();s.controllerId=s.Id(control);s.ZeroSelection(control);
        s.selection={true,true,true,true,true,Finite(s.Global("money")),s.nonce};
        // Each true field above is conditional on ZeroSelection and the actual
        // native gostart entry, never supplied by a packet or inferred from cash.
        if(s.initializer.BeginFresh(s.session,s.seed,s.nonce,s.selection,s.approved)!=Code::Armed)throw 1;
        s.inGostart=true;s.stage="trusted_gostart_active";
    }catch(...){s.Reject();}
}
void NativeFreshCapture::AfterGostart()noexcept{auto& s=*impl_;if(GetCurrentThreadId()!=s.thread)return;if(s.depth)--s.depth;
    if(!s.depth){s.inGostart=false;if(s.attempted&&!s.captured&&!s.failed){
        if(!s.invalidated)s.stage="verified_completion_not_observed";s.Reject();}}
}
void NativeFreshCapture::BeforeMods(CInstance* self,int argc,RValue** args,void* caller){auto& s=*impl_;
    if(!s.inGostart||s.depth!=1||s.invalidated||s.failed||s.captured||GetCurrentThreadId()!=s.thread)return;
    if(caller!=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+s.EventCall()+5)return;
    try{s.stage="completion_name";if(argc!=3||!args||!args[0]||args[0]->m_Kind!=VALUE_STRING||!Name(args[0]->ToCString(),"after_creating_character"))throw 1;
        auto control=s.Control();if(s.Id(control)!=s.controllerId||s.LiveId(self)!=s.controllerId)throw 1;
        s.ZeroSelection(control);NativeSnapshot snap;
        snap.cash=Finite(s.Global("money"));snap.debt=Finite(s.Global("dolg"));snap.income=Finite(s.Global("dohod"));snap.spending=Finite(s.Global("rashod"));
        snap.commission=Finite(s.Global("kommisia"));snap.shortMultiplier=Finite(s.Global("short_procent"));
        snap.nativeTimer=Finite(s.Member(control,"timer"));snap.newday=Finite(s.Member(control,"newday"));snap.newgameFirstTurn=Finite(s.Global("newgame_first_turn"));
        snap.holdings=s.Array<Slots>("company_ac");snap.average=s.Array<Slots>("company_ac_average");snap.purchased=s.Array<Slots>("company_ac_bought_number");snap.companySpending=s.Array<Slots>("company_rashod");
        snap.perkLimit=s.Array<Slots>("company_limit_kil_perk");snap.regulatoryLimit=s.Array<Slots>("company_limit_kil");snap.shortOwned=s.Array<Slots>("company_short");snap.borrowed=s.Array<Slots>("company_short_borrowed");
        snap.character=s.Array<CharacterStats>("char");snap.backingCapacity=Slots;
        snap.selectedTraits=s.Traits();snap.ownedHouses=s.EmptyAssets(control,"myhouses");snap.ownedCars=s.EmptyAssets(control,"mycar");
        auto list=s.Global("logs");s.stage="logs_ds_list";if(!s.engine->CallBuiltin("ds_exists",{list,RValue(2.0)}).ToBoolean())throw 1;
        auto entries=Finite(s.engine->CallBuiltin("ds_list_size",{list}));if(entries<0||entries>static_cast<double>(MaxExact)||std::floor(entries)!=entries)throw 1;snap.logEntries=static_cast<std::uint64_t>(entries);
        s.stage="native_reputation_levels";
        for(int i=0;i<static_cast<int>(CharacterStats);++i){RValue category(static_cast<double>(i)),result;RValue* values[]{&category};s.level(self,self,result,1,values);
            auto level=Finite(result);if(level<0||level>=5||std::floor(level)!=level)throw 1;
        }
        // Native exchange defaults bonus=0 and only changes it at level>=5;
        // every supported category was just proven below that native threshold.
        snap.quoteBonus=0;snap.derivedQuoteInputsVerified=true;
        s.stage="ordinary_profile_access";
        // Profile eligibility is independent of today's world market hours.
        // ZeroSelection already proved no company-start/trait/debt extras;
        // actual long/short/debt snapshot predicates remain mandatory below.
        const bool noBankruptcy=Finite(s.Global("totalbankrupt"))==0;
        const bool noInsiderSpecial=Finite(s.Global("insader_zaborona"))==0;
        const auto zero=[](double value){return value==0;};
        snap.ordinaryAccess=noBankruptcy&&noInsiderSpecial&&snap.debt==0
            &&std::all_of(snap.shortOwned.begin(),snap.shortOwned.end(),zero)
            &&std::all_of(snap.borrowed.begin(),snap.borrowed.end(),zero);
        snap.eligibilityVerified=true; // all required profile fields were typed/read
        Completion evidence{s.edition,s.Entry(),s.EventCall(),s.nonce,s.nonce,GetTickCount64(),s.controllerId};
        s.stage="typed_seed_capture";if(s.initializer.Capture(evidence,snap)!=Code::Captured)throw 1;
        for(const auto& identity:s.approved){auto result=s.initializer.Mint(identity);if(result.code!=Code::Minted||!result.actor)throw 1;s.records.push_back(std::move(*result.actor));}
        s.captured=true;s.armed=false;s.stage="nonspendable_native_seed_records_observed";s.Say(s.stage);
    }catch(...){s.records.clear();s.Reject();}
}
std::span<const ActorRecord> NativeFreshCapture::ObservedRecords()const noexcept{return impl_->records;}
void NativeFreshCapture::Invalidate()noexcept{auto& s=*impl_;
    // Lifecycle callers are on the established engine thread, never workers.
    // Do not poison an object merely because no host has armed it yet.
    if(!s.installed&&!s.armed&&!s.attempted&&!s.captured)return;
    if(GetCurrentThreadId()!=s.thread)return;
    const bool pending=s.armed&&!s.captured;
    s.invalidated=true;s.armed=false;s.initializer.Invalidate();
    // Keep depth/inGostart intact: the original native call and RAII exit must
    // finish normally even if a nested callback invalidates the creation epoch.
    if(pending){s.stage="session_or_world_invalidated";try{s.Say(s.stage);}catch(...) {}}
}
bool NativeFreshCapture::CanShutdown()const noexcept{return !calls.load()&&!impl_->depth&&!impl_->inGostart&&(owner!=this||GetCurrentThreadId()==impl_->thread);}
bool NativeFreshCapture::Shutdown(){auto& s=*impl_;if(!CanShutdown())return false;s.allowed=false;s.armed=false;s.initializer.Invalidate();return owner==this?s.Remove():true;}
bool NativeFreshCapture::Allowed()const noexcept{return impl_->allowed;}
const char* NativeFreshCapture::Stage()const noexcept{return impl_->stage;}
}
