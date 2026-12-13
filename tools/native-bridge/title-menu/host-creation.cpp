#include "../session-limits.hpp"
#include "host-creation.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace stonks::titlemenu {
using namespace YYTK;using namespace Aurie;
namespace {
bool Number(const RValue& v){return v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64||v.m_Kind==VALUE_BOOL;}
bool EqualNumber(const RValue& v,double n){return Number(v)&&std::isfinite(v.ToDouble())&&v.ToDouble()==n;}
bool Label(const std::string& s,std::size_t limit){
    if(s.empty()||s.size()>limit)return false;bool visible=false;
    for(unsigned char c:s){if(c<32||c==127||c=='|')return false;if(c!=' ')visible=true;}return visible;
}
bool SlotKey(const std::string& s){
    constexpr char prefix[]="saveslot_";
    if(s.size()<10||s.size()>12||s.compare(0,9,prefix)!=0)return false;
    if(s.size()>10&&s[9]=='0')return false;
    return std::all_of(s.begin()+9,s.end(),[](unsigned char c){return c>='0'&&c<='9';});
}
bool Nonzero(const std::array<unsigned char,16>& id){return std::any_of(id.begin(),id.end(),[](auto c){return c!=0;});}
bool Readable(const void* pointer,std::size_t size){MEMORY_BASIC_INFORMATION region{};
    if(!pointer||!VirtualQuery(pointer,&region,sizeof(region))||region.State!=MEM_COMMIT
        ||(region.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    const auto start=reinterpret_cast<std::uintptr_t>(pointer),base=reinterpret_cast<std::uintptr_t>(region.BaseAddress);
    return start>=base&&start-base<=region.RegionSize&&size<=region.RegionSize-(start-base);
}
bool ScriptName(const char* pointer,const char* name){const auto full=std::string("gml_Script_")+name;
    return (Readable(pointer,std::strlen(name)+1)&&!std::strcmp(pointer,name))
        ||(Readable(pointer,full.size()+1)&&!std::strcmp(pointer,full.c_str()));}
}
bool BuildNativeHostRules(const HostCreationRequest& r,unsigned preserved11,NativeHostRules& out,std::string& error){
    error.clear();
    if(!r.requestId||r.requestId>9007199254740000ull||!Label(r.playerName,64)||!Label(r.gameName,96)){
        error="A bounded request ID, player name and game name are required.";return false;}
    if(r.difficulty>3||r.cashPreset>3||r.dividendsOption>1||r.luckOption>2||preserved11>1){
        error="Unsupported native option index.";return false;}
    if(r.companyCount<6||r.companyCount>14){
        error="The native new-world setting supports 6 through 14 companies.";return false;}
    if(r.playerLimit<2||r.playerLimit>stonks::PlayerCapacity){error="Player limit must be between 2 and 200.";return false;}
    if(r.clockRate!=0.6||r.explicitSeed){error="Only normal native world RNG and the current 60% clock adapter are wired.";return false;}
    // Native menu_handle_diff_input presets, verified from raw imm64 bytes.
    // They leave company count, game mode and the private option11 unchanged.
    constexpr std::array<std::array<unsigned,10>,4> presets{{
        {{0,2,3,3,0,0,0,0,0,0}},{{0,1,2,2,1,1,1,0,1,1}},
        {{0,1,1,1,2,1,2,1,1,1}},{{1,0,0,0,3,1,3,2,2,2}}}};
    constexpr std::array<unsigned,10> indices{{1,2,3,4,6,7,8,10,12,13}};
    NativeHostRules result;result.level={{r.difficulty,0,1,1,2,2,1,1,1,0,0,preserved11,1,1}};
    for(std::size_t i=0;i<indices.size();++i)result.level[indices[i]]=presets[r.difficulty][i];
    result.level[5]=r.companyCount-6;result.level[9]=0; // native count is6+option; Free Mode only
    if(result.level[1]!=r.dividendsOption||result.level[4]!=r.cashPreset||result.level[10]!=r.luckOption)
        result.level[0]=4; // native Custom marker, exactly as native option edits
    result.level[1]=r.dividendsOption;result.level[4]=r.cashPreset;result.level[10]=r.luckOption;
    constexpr double cash[]{250000,500000,750000,1000000};
    result.startingCash=cash[r.cashPreset];result.companyCount=r.companyCount;result.clockRate=r.clockRate;
    out=result;return true;
}
NativeHostCreation::NativeHostCreation(YYTKInterface* engine,bool steam,DWORD thread,BootstrapReader reader,PrepareSlot prepare,TransitionObserver observer,std::function<bool()> profileOnly)
    :engine_(engine),steam_(steam),thread_(thread),bootstrapReader_(std::move(reader)),prepareSlot_(std::move(prepare)),transitionObserver_(std::move(observer)),profileOnly_(std::move(profileOnly)){}
bool NativeHostCreation::OnThread()const noexcept{return engine_&&thread_&&GetCurrentThreadId()==thread_;}
void NativeHostCreation::SetContinuationGuardsReady(bool ready)noexcept{if(OnThread()&&!Active())guards_=ready;}
bool NativeHostCreation::Active()const noexcept{return phase_==HostCreationPhase::ClosingMenu||phase_==HostCreationPhase::PickingSlot
    ||phase_==HostCreationPhase::SlotReserved||phase_==HostCreationPhase::CreatingWorld||phase_==HostCreationPhase::HostCharacter;}
HostCreationPhase NativeHostCreation::Phase()const noexcept{return phase_;}
bool NativeHostCreation::OwnsContinuation()const noexcept{return ownsEpoch_.load();}
const std::string& NativeHostCreation::Status()const noexcept{return status_;}
const std::optional<NativeHostRules>& NativeHostCreation::AcceptedRules()const noexcept{return rules_;}
bool NativeHostCreation::CurrentSession()const{
    if(clientAuthority_){if(!clientReader_)return false;const auto current=clientReader_();return current&&*current==*clientAuthority_;}
    if(!bootstrap_||!bootstrapReader_)return false;const auto current=bootstrapReader_();
    return current&&current->session==bootstrap_->session&&current->hostIdentity==bootstrap_->hostIdentity;
}
bool NativeHostCreation::UnownedNativeAllowed()const noexcept{try{return !profileOnly_||!profileOnly_();}catch(...){return false;}}
RValue NativeHostCreation::Global(const char* key){return engine_->CallBuiltin("variable_global_get",{RValue(key)});}
RValue* NativeHostCreation::Member(CInstance* instance,const char* key){RValue* value=nullptr;
    if(!instance||!AurieSuccess(engine_->GetInstanceMember(RValue(instance),key,value))||!value)throw 1;return value;}
RValue NativeHostCreation::Call(const char* name,CInstance* self,std::initializer_list<RValue> args){
    RValue result;if(!AurieSuccess(engine_->CallGameScriptEx(result,name,self,self,std::vector<RValue>(args))))throw 1;return result;}
bool NativeHostCreation::OneInstance(const char* name,RValue* id){
    const auto asset=engine_->CallBuiltin("asset_get_index",{RValue(name)});
    if(!EqualNumber(engine_->CallBuiltin("instance_number",{asset}),1))return false;
    if(id)*id=engine_->CallBuiltin("instance_find",{asset,RValue(0)});return true;
}
bool NativeHostCreation::InstanceIs(CInstance* self,const char* name){RValue actual;
    return self&&AurieSuccess(engine_->GetBuiltin("object_index",self,NULL_INDEX,actual))
        &&actual.ToInt64()==engine_->CallBuiltin("asset_get_index",{RValue(name)}).ToInt64();}
bool NativeHostCreation::Fail(const char* reason){status_=reason;phase_=HostCreationPhase::Failed;assignmentInFlight_=false;return false;}
bool NativeHostCreation::SetClientLocalCallbacks(ClientAuthorityReader reader,PrepareClientSlot prepare){
    if(!OnThread()||ownsEpoch_||Active()||!reader||!prepare)return false;
    clientReader_=std::move(reader);prepareClientSlot_=std::move(prepare);return true;
}
bool NativeHostCreation::ClearClientLocalCallbacks(){if(!OnThread()||ownsEpoch_||Active())return false;clientReader_={};prepareClientSlot_={};return true;}
bool NativeHostCreation::Begin(const HostCreationRequest& request){return BeginWithAuthority(request,false);}
bool NativeHostCreation::BeginWorldWorker(const HostCreationRequest& request){return BeginWithAuthority(request,false,true);}
bool NativeHostCreation::BeginClientLocal(const HostCreationRequest& request){return BeginWithAuthority(request,true);}
bool NativeHostCreation::BeginWithAuthority(const HostCreationRequest& request,bool clientLocal,bool dedicatedWorker){
    if(!OnThread()||ownsEpoch_||Active()||request.requestId<=lastRequest_)return false;
    if(!guards_||(clientLocal?(!clientReader_||!prepareClientSlot_):(!prepareSlot_||!bootstrapReader_)))return Fail("Native slot/controller guards and durable slot preparation are not installed.");
    try{
        std::optional<game::HostBootstrap> context;
        std::optional<ClientLocalAuthority> client;
        if(clientLocal){
            client=clientReader_();
            if(!client||!Nonzero(client->session)||!Nonzero(client->remoteWorld)||!Nonzero(client->player)||!Nonzero(client->remoteHost)
                ||!client->configurationRevision||client->configurationRevision>9007199254740000ull
                ||!client->creationEpoch||client->creationEpoch>9007199254740000ull||!client->incarnation||client->incarnation>9007199254740000ull
                ||!client->connectionGeneration||client->connectionGeneration>9007199254740000ull
                ||client->playerLimit!=request.playerLimit)return Fail("An authenticated current multiplayer world and local player are required.");
        }else{
            context=bootstrapReader_();if(!context||!Nonzero(context->session)||!Nonzero(context->hostIdentity))
                return Fail("An authenticated current host transport is required.");
            if(context->approvedActors.size()!=request.playerLimit)
                return Fail("The session player limit changed. Close the session and host again.");
        }
        if(!OneInstance("o_pc_menu")||engine_->CallBuiltin("instance_exists",{engine_->CallBuiltin("asset_get_index",{RValue("o_control")})}).ToBoolean()
            ||engine_->CallBuiltin("instance_exists",{engine_->CallBuiltin("asset_get_index",{RValue("o_startgame")})}).ToBoolean()
            ||engine_->CallBuiltin("instance_exists",{engine_->CallBuiltin("asset_get_index",{RValue("o_slot_picker")})}).ToBoolean())
            return Fail("Host creation requires the title menu with no existing controller or slot picker.");
        if(!dedicatedWorker&&!EqualNumber(Global("stonks_mp_custom_title_open"),1))return Fail("Submit the dedicated Host form first.");
        RValue menuId;OneInstance("o_pc_menu",&menuId);CInstance* menu=nullptr;
        if(!AurieSuccess(engine_->GetInstanceObject(menuId.ToInt32(),menu))||!InstanceIs(menu,"o_pc_menu"))throw 1;
        if(!EqualNumber(*Member(menu,"endpc"),0)||!EqualNumber(*Member(menu,"slot_picker_shown"),0))
            return Fail("Another native new-game transition is already in progress.");
        auto* workerPane=dedicatedWorker?Member(menu,"menunow"):nullptr;
        if(workerPane&&!EqualNumber(*workerPane,0)&&!EqualNumber(*workerPane,1))
            return Fail("Dedicated startup requires the native intro or main title pane.");
        auto oldLevels=*Member(menu,"level_diff");std::size_t size=0;
        if(oldLevels.m_Kind!=VALUE_ARRAY||!AurieSuccess(engine_->GetArraySize(oldLevels,size))||size!=14)throw 1;
        RValue* privateOption=nullptr;if(!AurieSuccess(engine_->GetArrayEntry(oldLevels,11,privateOption))||!privateOption
            ||!Number(*privateOption)||privateOption->ToDouble()!=std::floor(privateOption->ToDouble()))throw 1;
        NativeHostRules accepted;std::string error;
        if(!BuildNativeHostRules(request,static_cast<unsigned>(privateOption->ToInt64()),accepted,error)){status_=std::move(error);return false;}
        auto cash=*Member(menu,"start_money");if(cash.m_Kind!=VALUE_ARRAY||!AurieSuccess(engine_->GetArraySize(cash,size))||size!=4)throw 1;
        constexpr double nativeCash[]{250000,500000,750000,1000000};
        for(std::size_t i=0;i<4;++i){RValue* entry=nullptr;if(!AurieSuccess(engine_->GetArrayEntry(cash,i,entry))||!entry||!EqualNumber(*entry,nativeCash[i]))throw 1;}
        // Named script identity and independently mapped edition address.
        void* pointer=nullptr;if(!AurieSuccess(engine_->GetNamedRoutinePointer("gml_Script_start_dem",&pointer))||!pointer)throw 1;
        auto* script=static_cast<CScript*>(pointer);const auto expected=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+(steam_?0x1920f40:0x19212c0);
        if(!Readable(script,sizeof(*script))||!ScriptName(script->m_Name,"start_dem")
            ||!Readable(script->m_Functions,sizeof(YYGMLFuncs))||!ScriptName(script->m_Functions->m_Name,"start_dem")
            ||reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction)!=expected)throw 1;
        auto next=engine_->CallBuiltin("array_create",{RValue(14),RValue(0)});
        for(std::size_t i=0;i<14;++i){RValue* entry=nullptr;if(!AurieSuccess(engine_->GetArrayEntry(next,i,entry))||!entry)throw 1;*entry=RValue(static_cast<double>(accepted.level[i]));}
        // All validation precedes the first native-menu mutation.
        savedMenuLevels_=oldLevels;savedGameMode_=*Member(menu,"gamemodecomp");menuSnapshot_=true;
        bootstrap_=context;clientAuthority_=client;rules_=accepted;request_=request;lastRequest_=request.requestId;menuId_=menuId.ToInt64();slot_.clear();
        pickerContinueInFlight_=false;pickerContinued_=false;
        ownsEpoch_=true;
        // Native EndStep advances start_dem only outside the interactive intro.
        // Select the same main-title pane used by our guarded title restoration;
        // no keyboard state, OS input or foreground window is needed.
        if(workerPane)*workerPane=RValue(1.0);
        *Member(menu,"level_diff")=next;*Member(menu,"gamemodecomp")=RValue(0.0);
        engine_->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_world_ready"),RValue(0)});
        engine_->CallBuiltin("variable_global_set",{RValue("stonks_mp_custom_title_open"),RValue(0)});
        phase_=HostCreationPhase::ClosingMenu;status_="Choose an empty multiplayer save slot.";
        Call("gml_Script_start_dem",menu,{});return true;
    }catch(...){return Fail("Native Host menu/config binding failed before world readiness.");}
}
void NativeHostCreation::Poll(){
    if(!OnThread()||!Active())return;
    try{if(!CurrentSession()){Fail("Host session changed during world creation.");return;}
        if(phase_==HostCreationPhase::ClosingMenu&&OneInstance("o_slot_picker"))phase_=HostCreationPhase::PickingSlot;
        else if((phase_==HostCreationPhase::PickingSlot
            ||(phase_==HostCreationPhase::SlotReserved&&!pickerContinued_&&!pickerContinueInFlight_))
            &&!OneInstance("o_slot_picker")&&OneInstance("o_pc_menu"))Cancel();
        else if(phase_==HostCreationPhase::HostCharacter&&OneInstance("o_pc_menu")
            &&!engine_->CallBuiltin("instance_exists",{engine_->CallBuiltin("asset_get_index",{RValue("o_control")})}).ToBoolean()
            &&!engine_->CallBuiltin("instance_exists",{engine_->CallBuiltin("asset_get_index",{RValue("o_startgame")})}).ToBoolean()
            &&!engine_->CallBuiltin("instance_exists",{engine_->CallBuiltin("asset_get_index",{RValue("o_slot_picker")})}).ToBoolean())Cancel();
    }catch(...){Fail("Native Host continuation could not be checked.");}
}
bool NativeHostCreation::BeforeAssignment(CInstance* self,int argc,RValue** args){
    if(!ownsEpoch_)return UnownedNativeAllowed(); // default preserves original SP
    if(!OnThread())return false;
    try{
        if(phase_==HostCreationPhase::ClosingMenu&&OneInstance("o_slot_picker"))phase_=HostCreationPhase::PickingSlot;
        if(phase_!=HostCreationPhase::PickingSlot||assignmentInFlight_||!CurrentSession()||argc!=1||!args||!args[0]
            ||args[0]->m_Kind!=VALUE_STRING||!OneInstance("o_slot_picker"))return false;
        const std::string key=args[0]->ToCString();if(!SlotKey(key))return false;
        const auto db=Call("gml_Script_savedb_get",self,{});
        const auto occupied=Call("gml_Script_savedb_slot_has_saves",self,{db,RValue(key)});
        if(!EqualNumber(occupied,0)){status_="Choose an empty slot; existing saves are preserved.";return false;}
        const bool prepared=clientAuthority_?prepareClientSlot_&&prepareClientSlot_(*clientAuthority_,request_,*rules_,key)
            :bootstrap_&&prepareSlot_&&prepareSlot_(*bootstrap_,request_,*rules_,key);
        if(!prepared){status_="Could not prepare multiplayer save provenance.";return false;}
        slot_=key;assignmentInFlight_=true;return true;
    }catch(...){status_="Slot safety could not be verified; no assignment was allowed.";return false;}
}
void NativeHostCreation::AfterAssignment(){
    if(!OnThread()||!Active()||!assignmentInFlight_)return;assignmentInFlight_=false;
    try{auto current=Global("current_save_slot");if(current.m_Kind!=VALUE_STRING||slot_!=current.ToCString())throw 1;
        phase_=HostCreationPhase::SlotReserved;status_="Creating host world.";
        if(transitionObserver_&&!transitionObserver_(phase_))Fail("Could not durably record the assigned multiplayer slot.");
    }catch(...){Fail("Native slot assignment did not match the prepared multiplayer slot.");}
}
void NativeHostCreation::ResetPickerConfirmation(){RValue picker;
    if(OneInstance("o_slot_picker",&picker))engine_->CallBuiltin("variable_instance_set",{picker,RValue("confirmed"),RValue(false)});
}
bool NativeHostCreation::VerifyCopiedRules(){
    ruleMatchMask_=0;if(!rules_)return false;
    constexpr const char* fields[]{"money","numberofcompany","diff_divident","mode","noluck","diff_limits","diff_fsa","diff_limit_stonks","diff_invest","diff_economy"};
    const double expected[]{rules_->startingCash,static_cast<double>(rules_->companyCount),static_cast<double>(rules_->level[1]),0,
        static_cast<double>(rules_->level[10]),static_cast<double>(rules_->level[6]),static_cast<double>(rules_->level[7]),
        static_cast<double>(static_cast<int>(rules_->level[8])-1),static_cast<double>(rules_->level[12]),static_cast<double>(rules_->level[13])};
    for(unsigned i=0;i<10;++i)if(EqualNumber(Global(fields[i]),expected[i]))ruleMatchMask_|=1u<<i;
    return ruleMatchMask_==1023;
}
bool NativeHostCreation::AllowPickerContinue(CInstance* self,int argc){
    if(!ownsEpoch_)return UnownedNativeAllowed();
    if(!OnThread())return false;
    try{continueMask_=0;
        if(phase_==HostCreationPhase::SlotReserved)continueMask_|=1;
        if(!pickerContinueInFlight_&&!pickerContinued_)continueMask_|=2;
        if(argc==0)continueMask_|=4;
        if(InstanceIs(self,"o_slot_picker"))continueMask_|=8;
        if(CurrentSession())continueMask_|=16;
        if(VerifyCopiedRules())continueMask_|=32;
        if(continueMask_==63){
                pickerContinueInFlight_=true;return true;}
        status_="Native Host startup validation is waiting; the world has not been created.";
        ResetPickerConfirmation();return false;
    }catch(...){return Fail("Host config/slot continuation validation failed.");}
}
void NativeHostCreation::AfterPickerContinue(){if(OnThread()&&phase_==HostCreationPhase::SlotReserved&&pickerContinueInFlight_){
    pickerContinueInFlight_=false;pickerContinued_=true;status_="Opening host character creation.";}}
bool NativeHostCreation::AllowStartgameStep(CInstance* self){
    if(!ownsEpoch_)return UnownedNativeAllowed();
    if(!OnThread())return false;
    try{
        // The native startup object may need a subsequent Step to retire
        // itself. With the initialized controller still present its original
        // existence check cannot construct a second controller.
        if(phase_==HostCreationPhase::HostCharacter&&CurrentSession()&&InstanceIs(self,"o_startgame")
            &&OneInstance("o_startgame")&&OneInstance("o_control"))return true;
        if(phase_!=HostCreationPhase::SlotReserved||!pickerContinued_||pickerContinueInFlight_||!CurrentSession()||!VerifyCopiedRules())
            return Fail("Host world construction was not authorized.");
        if(!InstanceIs(self,"o_startgame")||!OneInstance("o_startgame"))return Fail("Unexpected host startup instance.");
        const auto current=Global("current_save_slot");if(current.m_Kind!=VALUE_STRING||slot_!=current.ToCString())return Fail("Host save slot changed.");
        return true;
    }catch(...){return Fail("Host startup precondition could not be verified.");}
}
void NativeHostCreation::ObserveControllerCreateBefore(CInstance* self){
    if(!ownsEpoch_||!OnThread())return;
    try{
        if(phase_!=HostCreationPhase::SlotReserved||!pickerContinued_||!CurrentSession()
            ||!InstanceIs(self,"o_control")||!VerifyCopiedRules()){
            Fail("Unexpected controller creation during the Host startup epoch.");return;}
        phase_=HostCreationPhase::CreatingWorld;
    }catch(...){Fail("Host controller observation failed.");}
}
void NativeHostCreation::AfterControllerCreate(){
    if(!OnThread()||phase_!=HostCreationPhase::CreatingWorld)return;
    try{if(!CurrentSession()||!OneInstance("o_control")||!EqualNumber(Global("startmode"),1))throw 1;
        phase_=HostCreationPhase::HostCharacter;status_=clientAuthority_?"Create your multiplayer character with the native forms and perks.":"Create the host character. Private actor commit is still required.";
        if(transitionObserver_&&!transitionObserver_(phase_))Fail("Could not durably record host character selection.");
    }catch(...){Fail("Native host character screen was not reached.");}
}
void NativeHostCreation::Cancel(){if(!OnThread()||!Active())return;
    phase_=HostCreationPhase::Cancelled;status_="Host creation cancelled.";assignmentInFlight_=false;
}
bool NativeHostCreation::FailClientCreation(){
    if(!OnThread()||!ownsEpoch_||!clientAuthority_||phase_!=HostCreationPhase::HostCharacter)return false;
    Fail("The native multiplayer character opening grant could not be verified.");return true;
}
bool NativeHostCreation::ResetAtTitle(){
    if(!OnThread())return false;
    try{
        if(!OneInstance("o_pc_menu")||engine_->CallBuiltin("instance_exists",{engine_->CallBuiltin("asset_get_index",{RValue("o_control")})}).ToBoolean()
            ||engine_->CallBuiltin("instance_exists",{engine_->CallBuiltin("asset_get_index",{RValue("o_startgame")})}).ToBoolean()
            ||engine_->CallBuiltin("instance_exists",{engine_->CallBuiltin("asset_get_index",{RValue("o_slot_picker")})}).ToBoolean())return false;
        if(menuSnapshot_){
            RValue current;OneInstance("o_pc_menu",&current);
            if(current.ToInt64()==menuId_){CInstance* menu=nullptr;
                if(!AurieSuccess(engine_->GetInstanceObject(static_cast<int>(menuId_),menu))||!InstanceIs(menu,"o_pc_menu"))return false;
                *Member(menu,"level_diff")=savedMenuLevels_;*Member(menu,"gamemodecomp")=savedGameMode_;
            }
            savedMenuLevels_=RValue();savedGameMode_=RValue();menuSnapshot_=false;
        }
        ownsEpoch_=false;phase_=HostCreationPhase::Idle;bootstrap_.reset();clientAuthority_.reset();rules_.reset();slot_.clear();assignmentInFlight_=false;
        pickerContinueInFlight_=false;pickerContinued_=false;
        status_.clear();return true;
    }catch(...){return false;}
}
}
