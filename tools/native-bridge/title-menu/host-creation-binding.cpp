#include "../session-limits.hpp"
#include "host-creation-binding.hpp"
#include "host-creation-hooks.hpp"
#include "creation-store.hpp"
#include "../actor-initialization/native-worker-selection.hpp"
#include <cmath>
#include <limits>
#include <set>
#include <sstream>
#include <utility>

namespace stonks::titlemenu {
using namespace YYTK;using namespace Aurie;
namespace {
bool Numeric(const RValue& v){return v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64;}
const char* PhaseName(HostCreationPhase phase){switch(phase){
case HostCreationPhase::Idle:return "idle";case HostCreationPhase::ClosingMenu:return "closing_menu";
case HostCreationPhase::PickingSlot:return "picking_slot";case HostCreationPhase::SlotReserved:return "slot_reserved";
case HostCreationPhase::CreatingWorld:return "creating_world";case HostCreationPhase::HostCharacter:return "host_character";
case HostCreationPhase::Cancelled:return "cancelled";default:return "failed";}}
bool DurableSuccess(creation::Code c){return c==creation::Code::Committed||c==creation::Code::Duplicate;}
constexpr std::array<const char*,2> TitleAnimationFields{"newgame","x_move"};
}
struct HostCreationBinding::Impl {
    YYTKInterface* engine;AurieModule* module;bool steam;std::filesystem::path privateRoot;
    NativeHostCreation::BootstrapReader bootstrapReader;
    NativeHostCreation::ClientAuthorityReader clientReader;
    NativeHostCreation::PrepareClientSlot clientSlotPreparer;
    std::function<void(const std::string&)> logger;
    std::function<void()> cancelUnassignedTransport;
    std::function<bool()> profileOnly;
    bool unassignedTransportCancelled=false;
    DWORD thread=0;bool attempted=false,available=false;
    bool dedicatedWorldWorker=false,workerSlotAttempted=false,workerFinalizerAttempted=false;
    std::function<bool()> workerCaptureReady;
    const char* workerStage="not_started";
    const char* clientBeginStage="not_started";
    CInstance* workerController=nullptr; // actual owned Create callback, never a decoded REF
    std::uint64_t handledRequest=0;
    std::unique_ptr<NativeHostCreation> creation;
    std::unique_ptr<HostCreationSlotGuards> guards;
    std::unique_ptr<creation::CreationStore> store;
    std::filesystem::path clientJournalRoot;
    std::unique_ptr<creation::CreationStore> clientStore;
    std::optional<creation::Record> ticket;
    std::optional<creation::Key> savedLocalTicket;
    // Independent scalar copy, never an alias of a runner array belonging to
    // the menu that native startup destroys. Cancellation may create a new
    // menu ID; its native preference/return-state array can be empty.
    std::array<double,14> savedTitleRules{};
    std::array<double,TitleAnimationFields.size()> savedTitleAnimation{};
    RValue savedTitleMode;
    bool savedTitleSettings=false;
    std::string error,terminalPhase,terminalStatus,lastDiagnostic;
    RValue Global(const char* name){if(!engine->CallBuiltin("variable_global_exists",{RValue(name)}).ToBoolean())return {};return engine->CallBuiltin("variable_global_get",{RValue(name)});}
    void Set(const char* name,const RValue& value){engine->CallBuiltin("variable_global_set",{RValue(name),value});}
    RValue* Member(CInstance* self,const char* name){RValue* value=nullptr;
        if(!self||!AurieSuccess(engine->GetInstanceMember(RValue(self),name,value))||!value)throw 1;return value;
    }
    CInstance* CleanTitle(){
        for(const char* name:{"o_control","o_startgame","o_slot_picker"})
            if(engine->CallBuiltin("instance_exists",{engine->CallBuiltin("asset_get_index",{RValue(name)})}).ToBoolean())return nullptr;
        const auto asset=engine->CallBuiltin("asset_get_index",{RValue("o_pc_menu")});
        const auto count=engine->CallBuiltin("instance_number",{asset});if(!Numeric(count)||count.ToDouble()!=1)return nullptr;
        const auto instance=engine->CallBuiltin("instance_find",{asset,RValue(0)});
        const auto id=instance.ToInt64();if(id<0||id>std::numeric_limits<int>::max())return nullptr;
        CInstance* menu=nullptr;if(!AurieSuccess(engine->GetInstanceObject(static_cast<int>(id),menu))||!menu)return nullptr;
        RValue index;if(!AurieSuccess(engine->GetBuiltin("object_index",menu,NULL_INDEX,index))||index.ToInt64()!=asset.ToInt64())return nullptr;
        return menu;
    }
    void SaveTitleSettings(){
        clientBeginStage="title_lookup";
        auto* menu=CleanTitle();if(!menu)throw 1;
        clientBeginStage="title_rules";
        auto levels=*Member(menu,"level_diff");std::size_t count=0;
        if(levels.m_Kind!=VALUE_ARRAY||!AurieSuccess(engine->GetArraySize(levels,count))||count!=savedTitleRules.size())throw 1;
        std::array<double,14> values{};
        for(std::size_t i=0;i<values.size();++i){RValue* value=nullptr;
            if(!AurieSuccess(engine->GetArrayEntry(levels,i,value))||!value||!Numeric(*value)
                ||!std::isfinite(value->ToDouble())||std::floor(value->ToDouble())!=value->ToDouble())throw 1;
            values[i]=value->ToDouble();
        }
        clientBeginStage="title_mode";
        auto mode=*Member(menu,"gamemodecomp");if(!Numeric(mode)||!std::isfinite(mode.ToDouble()))throw 1;
        clientBeginStage="title_animation";
        std::array<double,TitleAnimationFields.size()> animation{};
        for(std::size_t i=0;i<animation.size();++i){const auto& value=*Member(menu,TitleAnimationFields[i]);
            if(!Numeric(value)||!std::isfinite(value.ToDouble()))throw 1;animation[i]=value.ToDouble();}
        savedTitleRules=values;savedTitleMode=mode;savedTitleAnimation=animation;savedTitleSettings=true;
    }
    bool ResetTerminalAtTitle(){
        if(!creation||!savedTitleSettings)return false;
        // A prepared/assigned actor ticket outlives the native continuation.
        // Only a cancelled picker with no reservation may tear down transport;
        // character loss/replacement must retain its multiplayer world clock.
        const bool cancelUnassigned=creation->Phase()==HostCreationPhase::Cancelled&&!ticket
            &&creation->AuthorityKind()==CreationAuthorityKind::HostWorld;
        auto* menu=CleanTitle();if(!menu)return false;
        auto* levels=Member(menu,"level_diff");auto* mode=Member(menu,"gamemodecomp");
        constexpr const char* navigation[]{"newgamemenu","menunow","podmenu","activepodmenu","endpc","slot_picker_shown"};
        std::array<RValue*,6> fields{};
        for(std::size_t i=0;i<fields.size();++i){fields[i]=Member(menu,navigation[i]);if(!Numeric(*fields[i])&&fields[i]->m_Kind!=VALUE_BOOL)return false;}
        std::array<RValue*,TitleAnimationFields.size()> animation{};
        for(std::size_t i=0;i<animation.size();++i){animation[i]=Member(menu,TitleAnimationFields[i]);
            if(!Numeric(*animation[i])||!std::isfinite(animation[i]->ToDouble()))return false;}
        if(fields[4]->ToDouble()!=0)return false; // still animating a native transition
        auto restored=engine->CallBuiltin("array_create",{RValue(14),RValue(0)});std::size_t count=0;
        if(restored.m_Kind!=VALUE_ARRAY||!AurieSuccess(engine->GetArraySize(restored,count))||count!=savedTitleRules.size())return false;
        for(std::size_t i=0;i<savedTitleRules.size();++i){RValue* value=nullptr;
            if(!AurieSuccess(engine->GetArrayEntry(restored,i,value))||!value)return false;*value=RValue(savedTitleRules[i]);}
        // Preflight/allocation above precede reset. Repair before and after its
        // legacy same-ID restoration: neither an old aliased snapshot nor a new
        // native menu's empty preference array may reach menu_update_diff_values.
        *levels=restored;*mode=savedTitleMode;
        const bool reset=creation->ResetAtTitle();
        *levels=restored;*mode=savedTitleMode;
        if(!reset)return false;
        // Return to the actual native main title, rather than leaving the
        // canceled new-game/settings continuation selected on the new menu.
        constexpr double values[]{0,1,0,0,0,0};
        for(std::size_t i=0;i<fields.size();++i)*fields[i]=RValue(values[i]);
        // Native EndStep drives newgame to -888 while opening the picker.
        // Draw lerps x_move toward 53+newgame and derives panel alpha from it.
        // Clearing endpc alone therefore leaves the title permanently hidden.
        // Restore the actual pre-Host target/position, never guessed geometry.
        for(std::size_t i=0;i<animation.size();++i)*animation[i]=RValue(savedTitleAnimation[i]);
        savedTitleSettings=false;savedTitleMode=RValue();
        if(logger)logger("host_creation native_title_restored rules=14 animation=2");
        if(cancelUnassigned&&!unassignedTransportCancelled&&cancelUnassignedTransport){
            unassignedTransportCancelled=true; // callback is attempted exactly once even if it throws
            try{cancelUnassignedTransport();if(logger)logger("host_creation unassigned_transport_cancelled");}
            catch(...){if(logger)logger("host_creation unassigned_transport_cancel_failed");}
        }
        return true;
    }
    void Status(){
        Set("stonks_mp_host_create_available",RValue(available?1.0:0.0));
        const bool bootstrap=available&&bootstrapReader&&bootstrapReader().has_value()&&(!creation||!creation->OwnsContinuation());
        Set("stonks_mp_host_bootstrap_ready",RValue(bootstrap?1.0:0.0));
        Set("stonks_mp_host_create_request_id",RValue(static_cast<double>(handledRequest)));
        const auto phase=creation?creation->Phase():HostCreationPhase::Failed;
        const auto diagnostic=std::string("host_creation phase=")+PhaseName(phase)
            +" continue_mask="+std::to_string(creation?creation->ContinueMask():0)
            +" rule_match_mask="+std::to_string(creation?creation->RuleMatchMask():0);
        if(logger&&diagnostic!=lastDiagnostic){lastDiagnostic=diagnostic;logger(diagnostic);}
        Set("stonks_mp_host_create_phase",RValue(!error.empty()?"failed":!terminalPhase.empty()?terminalPhase:PhaseName(phase)));
        Set("stonks_mp_host_create_status",RValue(!error.empty()?error:!terminalPhase.empty()?terminalStatus:creation?creation->Status():"Native Host creation unavailable."));
        Set("stonks_mp_host_world_pending",RValue(creation&&creation->OwnsContinuation()?1.0:0.0));
    }
    RValue Field(const RValue& object,const char* name){
        if(!engine->CallBuiltin("variable_struct_exists",{object,RValue(name)}).ToBoolean())throw 1;
        return engine->CallBuiltin("variable_struct_get",{object,RValue(name)});
    }
    std::uint64_t Integer(const RValue& object,const char* name,std::uint64_t maximum){auto v=Field(object,name);
        if(!Numeric(v)||!std::isfinite(v.ToDouble())||v.ToDouble()<0||v.ToDouble()>static_cast<double>(maximum)||std::floor(v.ToDouble())!=v.ToDouble())throw 1;
        return static_cast<std::uint64_t>(v.ToDouble());
    }
    std::string Text(const RValue& object,const char* name,std::size_t maximum){auto v=Field(object,name);if(v.m_Kind!=VALUE_STRING)throw 1;
        auto text=v.ToString();if(text.empty()||text.size()>maximum||text.find('\0')!=std::string::npos)throw 1;return text;
    }
    HostCreationRequest Parse(const std::string& json){
        auto object=engine->CallBuiltin("json_parse",{RValue(json)});
        if(!engine->CallBuiltin("is_struct",{object}).ToBoolean())throw 1;
        auto names=engine->CallBuiltin("variable_struct_get_names",{object});std::size_t count=0;
        if(names.m_Kind!=VALUE_ARRAY||!AurieSuccess(engine->GetArraySize(names,count))||count!=11)throw 1;
        const std::set<std::string> allowed{"schema","requestId","playerName","gameName","difficulty","cashPreset","companyCount","dividendsOption","luckOption","playerLimit","clockRate"};
        for(std::size_t i=0;i<count;++i){RValue* name=nullptr;if(!AurieSuccess(engine->GetArrayEntry(names,i,name))||!name||name->m_Kind!=VALUE_STRING||!allowed.contains(name->ToString()))throw 1;}
        if(Integer(object,"schema",1)!=1)throw 1;
        HostCreationRequest r;r.requestId=Integer(object,"requestId",9007199254740000ULL);
        // Keep the submitted identifier available even if another field fails,
        // so the matching form can display a rejection instead of waiting.
        if(!r.requestId||r.requestId<=handledRequest)throw 1;
        handledRequest=r.requestId;
        r.playerName=Text(object,"playerName",64);r.gameName=Text(object,"gameName",96);
        r.difficulty=static_cast<unsigned>(Integer(object,"difficulty",3));
        r.cashPreset=static_cast<unsigned>(Integer(object,"cashPreset",3));
        r.companyCount=static_cast<unsigned>(Integer(object,"companyCount",30));
        r.dividendsOption=static_cast<unsigned>(Integer(object,"dividendsOption",1));
        r.luckOption=static_cast<unsigned>(Integer(object,"luckOption",2));
        r.playerLimit=static_cast<unsigned>(Integer(object,"playerLimit",stonks::PlayerCapacity));
        auto clock=Field(object,"clockRate");if(!Numeric(clock)||clock.ToDouble()!=0.6)throw 1;r.clockRate=0.6;
        NativeHostRules rules;std::string message;if(!BuildNativeHostRules(r,1,rules,message))throw 1;
        return r;
    }
    bool Prepare(const game::HostBootstrap& bootstrap,const HostCreationRequest& request,const NativeHostRules& rules,const std::string& slot){
        if(!store)store=std::make_unique<creation::CreationStore>(privateRoot);
        creation::Context c;c.session=bootstrap.session;c.host=bootstrap.hostIdentity;c.requestId=request.requestId;
        c.slotKey=slot;c.playerName=request.playerName;c.gameName=request.gameName;c.requestedDifficulty=request.difficulty;
        c.cashPreset=request.cashPreset;c.companyCount=rules.companyCount;c.dividendsOption=request.dividendsOption;
        c.luckOption=request.luckOption;c.playerLimit=request.playerLimit;c.clockRate=rules.clockRate;
        c.startingCash=rules.startingCash;c.nativeRules=rules.level;
        const auto result=store->Prepare(c);
        // A durable duplicate cannot prove the native assignment never ran.
        // Only the first committed reservation authorizes that destructive call.
        if(result.code!=creation::Code::Committed||!result.record)return false;
        ticket=result.record;return true;
    }
    bool PrepareClient(const ClientLocalAuthority& authority,const HostCreationRequest& request,const NativeHostRules& rules,const std::string& slot){
        if(!clientReader||!clientSlotPreparer)return false;const auto current=clientReader();
        if(!current||*current!=authority||!clientSlotPreparer(authority,request,rules,slot))return false;
        // The local native creation journal is not the remote world's identity.
        // Player is the local creator; the independent profile/slot tag retains
        // authority.remoteWorld and is not a HostBootstrap or server actor grant.
        if(!clientStore){if(clientJournalRoot.empty())return false;clientStore=std::make_unique<creation::CreationStore>(clientJournalRoot);}
        creation::Context c;c.session=authority.session;c.host=authority.player;c.requestId=request.requestId;
        c.slotKey=slot;c.playerName=request.playerName;c.gameName=request.gameName;c.requestedDifficulty=request.difficulty;
        c.cashPreset=request.cashPreset;c.companyCount=rules.companyCount;c.dividendsOption=request.dividendsOption;
        c.luckOption=request.luckOption;c.playerLimit=request.playerLimit;c.clockRate=rules.clockRate;
        c.startingCash=rules.startingCash;c.nativeRules=rules.level;
        const auto prepared=clientStore->Prepare(c);if(prepared.code!=creation::Code::Committed||!prepared.record)return false;
        ticket=prepared.record;return true;
    }
    bool Transition(HostCreationPhase phase){
        auto* activeStore=creation&&creation->AuthorityKind()==CreationAuthorityKind::ClientLocal?clientStore.get():store.get();
        if(!activeStore||!ticket)return false;
        creation::Result result;
        if(phase==HostCreationPhase::SlotReserved)result=activeStore->MarkNativeAssigned(ticket->worldId,ticket->context.session,ticket->context.host);
        else if(phase==HostCreationPhase::HostCharacter)result=activeStore->MarkCharacterSelecting(ticket->worldId,ticket->context.session,ticket->context.host);
        else return true;
        if(!DurableSuccess(result.code)||!result.record)return false;ticket=result.record;return true;
    }
    void PersistTerminal(){
        if(!ticket||!creation)return;
        // Native creation owns the continuation until the title returns.
        // Its cancellation at that point ends an already playable session,
        // not the saved character. Retirement has its own host-confirmed path.
        if(creation->AuthorityKind()==CreationAuthorityKind::ClientLocal&&savedLocalTicket==ticket->worldId)return;
        auto* activeStore=creation->AuthorityKind()==CreationAuthorityKind::ClientLocal?clientStore.get():store.get();if(!activeStore)return;
        if(creation->Phase()!=HostCreationPhase::Failed&&creation->Phase()!=HostCreationPhase::Cancelled)return;
        const auto result=activeStore->CancelFailure(ticket->worldId,ticket->context.session,ticket->context.host,
            creation->Phase()==HostCreationPhase::Cancelled?creation::FailureKind::Cancelled:creation::FailureKind::Failed);
        if(DurableSuccess(result.code)&&result.record)ticket=result.record;
    }
    void Install(DWORD engineThread){
        if(attempted)return;attempted=true;thread=engineThread;
        creation=std::make_unique<NativeHostCreation>(engine,steam,thread,bootstrapReader,
            [this](const auto& b,const auto& r,const auto& n,const auto& s){return Prepare(b,r,n,s);},
            [this](auto phase){return Transition(phase);},profileOnly);
        if(clientReader&&clientSlotPreparer&&!creation->SetClientLocalCallbacks(clientReader,
            [this](const auto& a,const auto& r,const auto& n,const auto& s){return PrepareClient(a,r,n,s);})){
            error="Native local character authority could not be bound.";return;
        }
        guards=std::make_unique<HostCreationSlotGuards>(engine,module,steam,thread,*creation);
        available=guards->Install();creation->SetContinuationGuardsReady(available);
        if(!available)error="Native Host slot guards are unavailable for this build.";
    }
    bool BeginClient(DWORD engineThread,const HostCreationRequest& request){
        clientBeginStage="engine_thread";
        if(!engineThread||GetCurrentThreadId()!=engineThread||!clientReader||!clientSlotPreparer)return false;
        if(!request.requestId||request.requestId>9007199254740000ULL)return false;
        clientBeginStage="install_guards";Install(engineThread);if(thread!=engineThread||!available||!creation)return false;
        clientBeginStage="authority";
        const auto authority=clientReader();if(!authority)return false;
        HostCreationRequest issued=request;
        clientBeginStage="creation_journal";try{
            if(!clientStore){if(clientJournalRoot.empty())return false;clientStore=std::make_unique<creation::CreationStore>(clientJournalRoot);}
            const auto next=clientStore->NextRequestId(authority->session,authority->player);
            if(!next||handledRequest>=9007199254740000ULL)return false;
            if(issued.requestId<*next)issued.requestId=*next;
            if(issued.requestId<=handledRequest)issued.requestId=handledRequest+1;
            if(issued.requestId>9007199254740000ULL)return false;
        }catch(...){return false;}
        clientBeginStage="prior_continuation";if(creation->OwnsContinuation()){
            if((creation->Phase()!=HostCreationPhase::Failed&&creation->Phase()!=HostCreationPhase::Cancelled)||!ResetTerminalAtTitle())return false;
            ticket.reset();
        }
        error.clear();terminalPhase.clear();terminalStatus.clear();SaveTitleSettings();
        clientBeginStage="native_begin";
        handledRequest=issued.requestId;
        if(!creation->BeginClientLocal(issued)){
            error=creation->Status().empty()?"Multiplayer character creation was not accepted.":creation->Status();
            if(!creation->OwnsContinuation()){savedTitleSettings=false;savedTitleMode=RValue();}
            Status();return false;
        }
        Status();return true;
    }
    bool BeginWorldWorker(DWORD engineThread,const HostCreationRequest& request,std::function<bool()> captureReady){
        if(!engineThread||GetCurrentThreadId()!=engineThread||dedicatedWorldWorker||!captureReady||!bootstrapReader||!bootstrapReader())return false;
        Install(engineThread);if(thread!=engineThread||!available||!creation||creation->OwnsContinuation())return false;
        NativeHostRules rules;std::string message;
        if(request.requestId<=handledRequest||!BuildNativeHostRules(request,1,rules,message))return false;
        SaveTitleSettings();error.clear();terminalPhase.clear();terminalStatus.clear();
        handledRequest=request.requestId;unassignedTransportCancelled=false;
        if(!creation->BeginWorldWorker(request)){error=creation->Status();
            if(logger)logger("native_world_worker native_creation_rejected reason="+error);return false;}
        workerCaptureReady=std::move(captureReady);dedicatedWorldWorker=true;Status();return true;
    }
    void AdvanceWorldWorker(){
        workerStage="advance_phase";
        if(!dedicatedWorldWorker||!creation||creation->AuthorityKind()!=CreationAuthorityKind::HostWorld)return;
        if(creation->Phase()==HostCreationPhase::PickingSlot&&!workerSlotAttempted){
            // Assignment's existing durable/empty-slot detour remains the
            // authority. Never search for, select or overwrite an occupied
            // slot; this process must have a fresh isolated native profile.
            const auto asset=engine->CallBuiltin("asset_get_index",{RValue("o_slot_picker")});
            if(engine->CallBuiltin("instance_number",{asset}).ToDouble()!=1)return;
            const auto found=engine->CallBuiltin("instance_find",{asset,RValue(0)});
            const auto id=engine->CallBuiltin("variable_instance_get",{found,RValue("id")}).ToInt64();
            if(id<0||id>std::numeric_limits<int>::max())throw 1;
            CInstance* picker=nullptr;if(!AurieSuccess(engine->GetInstanceObject(static_cast<int>(id),picker))||!picker)throw 1;
            workerStage="assign_empty_slot";workerSlotAttempted=true;RValue result;
            if(!AurieSuccess(engine->CallGameScriptEx(result,"gml_Script_savedb_assign_slot_for_new_game",picker,picker,{RValue("saveslot_0")}))
                ||creation->Phase()!=HostCreationPhase::SlotReserved){
                if(logger)logger("native_world_worker assignment_rejected reason="+creation->Status());throw 1;}
            workerStage="continue_original_picker";
            if(!AurieSuccess(engine->CallGameScriptEx(result,"gml_Script__slot_picker_start_game",picker,picker,{})))throw 1;
            if(logger)logger("native_world_worker empty_slot_assigned=1 original_picker_continued=1");
        }
        if(creation->Phase()!=HostCreationPhase::HostCharacter||workerFinalizerAttempted)return;
        workerStage="await_opening_capture";
        if(!workerCaptureReady||!workerCaptureReady())return;
        const auto mode=Global("startmode");if(!Numeric(mode)||mode.ToDouble()!=1)return;
        const auto asset=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        if(engine->CallBuiltin("instance_number",{asset}).ToDouble()!=1)return;
        workerStage="lookup_native_controller";
        const auto found=engine->CallBuiltin("instance_find",{asset,RValue(0)});
        const auto foundId=engine->CallBuiltin("variable_instance_get",{found,RValue("id")});
        auto* control=workerController;RValue id,object;
        if(!control||!AurieSuccess(engine->GetBuiltin("id",control,NULL_INDEX,id))
            ||!AurieSuccess(engine->GetBuiltin("object_index",control,NULL_INDEX,object))
            ||id.m_Kind!=foundId.m_Kind||id.ToInt64()!=foundId.ToInt64()||object.ToInt64()!=asset.ToInt64())throw 1;
        workerStage="read_native_selection";
        const auto field=[&](const char* name){return engine->CallBuiltin("variable_instance_get",{id,RValue(name)});};
        const auto loading=field("onlyload"),starting=field("startgame2"),newday=field("newday");
        // Native selection is startgame2=1. The original finalizer, rather
        // than a fabricated field write, moves it to the playable state.
        if(!Numeric(loading)||!Numeric(starting)||!Numeric(newday)
            ||loading.ToDouble()>=0||starting.ToDouble()!=1||newday.ToDouble()!=0)return;
        // The worker has no human character/perks. Leave the native default
        // selection untouched and run its complete original finalizer once.
        // Publication still requires the ordinary opening/origin capture.
        workerStage="prepare_native_empty_selection";workerFinalizerAttempted=true;
        if(!hostopening::PrepareWorldWorkerSelection(engine,control,steam))throw 1;
        workerStage="run_original_finalizer";RValue result;
        if(!AurieSuccess(engine->CallGameScriptEx(result,"gml_Script_gostart",control,control,{})))throw 1;
        const auto completed=Global("startmode");if(!Numeric(completed)||completed.ToDouble()!=0)throw 1;
        if(logger)logger("native_world_worker original_finalizer_returned=1 visible_player_created=0");
    }
    void Tick(DWORD engineThread){
        if(!engineThread||GetCurrentThreadId()!=engineThread)return;
        Install(engineThread);if(thread!=engineThread)return;
        if(creation)creation->Poll();PersistTerminal();
        if(creation&&creation->OwnsContinuation()
            &&(creation->Phase()==HostCreationPhase::Cancelled||creation->Phase()==HostCreationPhase::Failed)) {
            const std::string savedPhase=PhaseName(creation->Phase()),savedStatus=creation->Status();
            // Release Host-only guards only at a verified clean native title.
            // Keep terminal status visible; the durable slot record remains.
            if(ResetTerminalAtTitle()){terminalPhase=savedPhase;terminalStatus=savedStatus;ticket.reset();}
        }
        if(dedicatedWorldWorker){
            // An attempted native call is never retried after uncertain
            // failure, nor may local UI replace the worker's owned epoch.
            if(error.empty())try{AdvanceWorldWorker();}catch(...){error="Dedicated world startup could not continue.";
                if(logger)logger(std::string("native_world_worker startup_rejected stage=")+workerStage+" no_retry=1");}
            Status();return;
        }
        auto local=Global("stonks_mp_host_create_request");
        if(local.m_Kind==VALUE_STRING){auto json=local.ToString();if(!json.empty()){
            Set("stonks_mp_host_create_request",RValue(""));error.clear();
            try{
                if(json.size()>2048||json.find('\0')!=std::string::npos)throw 1;
                const auto request=Parse(json);terminalPhase.clear();terminalStatus.clear();
                if(!available||!bootstrapReader||!bootstrapReader())throw 1;
                if(creation->OwnsContinuation()){
                    if((creation->Phase()!=HostCreationPhase::Failed&&creation->Phase()!=HostCreationPhase::Cancelled)||!ResetTerminalAtTitle())throw 1;
                    ticket.reset();
                }
                SaveTitleSettings();
                unassignedTransportCancelled=false;
                if(!creation->Begin(request)){
                    error=creation->Status().empty()?"Host creation was not accepted.":creation->Status();
                    if(!creation->OwnsContinuation()){savedTitleSettings=false;savedTitleMode=RValue();}
                }
            }catch(...){error="Host request was not accepted. Check the session and supported world rules.";}
        }}
        Status();
    }
};
HostCreationBinding::HostCreationBinding(YYTKInterface* engine,AurieModule* module,bool steam,const std::filesystem::path& root,NativeHostCreation::BootstrapReader reader,std::function<void(const std::string&)> logger,std::function<void()> cancelUnassignedTransport,std::function<bool()> profileOnly)
    :impl_(std::make_unique<Impl>()){impl_->engine=engine;impl_->module=module;impl_->steam=steam;impl_->privateRoot=root;impl_->bootstrapReader=std::move(reader);impl_->logger=std::move(logger);impl_->cancelUnassignedTransport=std::move(cancelUnassignedTransport);impl_->profileOnly=std::move(profileOnly);}
HostCreationBinding::~HostCreationBinding()=default;
void HostCreationBinding::Tick(DWORD thread){try{impl_->Tick(thread);}catch(...){impl_->error="Native Host adapter could not continue.";try{impl_->Status();}catch(...){}}}
bool HostCreationBinding::OwnsContinuation()const noexcept{return impl_->creation&&impl_->creation->OwnsContinuation();}
bool HostCreationBinding::BeforeStartgameStep(CInstance* self){return !impl_->creation||impl_->creation->AllowStartgameStep(self);}
void HostCreationBinding::BeforeControllerCreate(CInstance* self){auto& s=*impl_;if(s.creation){
    s.creation->ObserveControllerCreateBefore(self);
    if(s.dedicatedWorldWorker&&s.creation->AuthorityKind()==CreationAuthorityKind::HostWorld
        &&s.creation->Phase()==HostCreationPhase::CreatingWorld)s.workerController=self;
}}
void HostCreationBinding::AfterControllerCreate(){if(impl_->creation)impl_->creation->AfterControllerCreate();}
bool HostCreationBinding::FailClientCreation(){auto& s=*impl_;try{
    if(!s.thread||GetCurrentThreadId()!=s.thread||!s.creation||!s.creation->FailClientCreation())return false;
    s.PersistTerminal();return true;
}catch(...){s.error="Native multiplayer character opening failed.";return false;}}
bool HostCreationBinding::AllowGostart()const noexcept{return !OwnsContinuation()
    ||AuthorityKind()!=CreationAuthorityKind::ClientLocal||Phase()!=HostCreationPhase::Failed;}
std::optional<creation::Record> HostCreationBinding::PendingHostCharacter()const{
    const auto& s=*impl_;
    if(!s.thread||GetCurrentThreadId()!=s.thread||!s.creation||!s.ticket
        ||s.creation->Phase()!=HostCreationPhase::HostCharacter
        ||s.ticket->phase!=creation::Phase::CharacterSelecting||!s.ticket->nativeAssigned
        ||s.ticket->context.mappingRevision!=2||!s.bootstrapReader
        ||s.creation->AuthorityKind()!=CreationAuthorityKind::HostWorld)return std::nullopt;
    const auto bootstrap=s.bootstrapReader();
    if(!bootstrap||bootstrap->session!=s.ticket->context.session
        ||bootstrap->hostIdentity!=s.ticket->context.host)return std::nullopt;
    return s.ticket;
}
std::optional<creation::Record> HostCreationBinding::PendingHostConstruction()const{
    const auto& s=*impl_;
    if(!s.thread||GetCurrentThreadId()!=s.thread||!s.creation||!s.ticket
        ||s.creation->Phase()!=HostCreationPhase::CreatingWorld
        ||s.ticket->phase!=creation::Phase::NativeAssigned||!s.ticket->nativeAssigned
        ||s.ticket->context.mappingRevision!=2||!s.bootstrapReader
        ||s.creation->AuthorityKind()!=CreationAuthorityKind::HostWorld)return {};
    const auto bootstrap=s.bootstrapReader();
    if(!bootstrap||bootstrap->session!=s.ticket->context.session
        ||bootstrap->hostIdentity!=s.ticket->context.host)return {};
    return s.ticket;
}
bool HostCreationBinding::BindClientLocalAuthority(NativeHostCreation::ClientAuthorityReader reader,NativeHostCreation::PrepareClientSlot prepare,const std::filesystem::path& journalRoot){
    auto& s=*impl_;if(!reader||!prepare||journalRoot.empty()||(s.clientStore&&s.clientJournalRoot!=journalRoot)||(s.creation&&s.creation->OwnsContinuation()))return false;
    if(s.creation&&!s.creation->SetClientLocalCallbacks(reader,[p=&s](const auto& a,const auto& r,const auto& n,const auto& k){return p->PrepareClient(a,r,n,k);}))return false;
    s.clientReader=std::move(reader);s.clientSlotPreparer=std::move(prepare);s.clientJournalRoot=journalRoot;return true;
}
bool HostCreationBinding::BeginTrustedClient(DWORD thread,const HostCreationRequest& request){auto& s=*impl_;try{
    const bool accepted=s.BeginClient(thread,request);
    if(!accepted&&s.logger)s.logger(std::string("native_client_begin rejected stage=")+s.clientBeginStage+" reason="+(s.error.empty()?(s.creation?s.creation->Status():"unavailable"):s.error));
    return accepted;
}catch(...){s.error="Native multiplayer character could not start.";if(s.logger)s.logger(std::string("native_client_begin exception stage=")+s.clientBeginStage);return false;}}
bool HostCreationBinding::BeginTrustedWorldWorker(DWORD thread,const HostCreationRequest& request,std::function<bool()> ready){try{return impl_->BeginWorldWorker(thread,request,std::move(ready));}catch(...){impl_->error="Dedicated world startup was not accepted.";return false;}}
bool HostCreationBinding::ClearClientLocalAuthority(){auto& s=*impl_;if(s.creation&&!s.creation->ClearClientLocalCallbacks())return false;s.clientReader={};s.clientSlotPreparer={};return true;}
bool HostCreationBinding::ConfirmLocalSave(const creation::Record& saved){
    const auto pending=PendingLocalCharacter();
    if(!pending||pending->worldId!=saved.worldId||pending->context!=saved.context)return false;
    impl_->savedLocalTicket=pending->worldId;
    return true;
}
std::optional<creation::Record> HostCreationBinding::PendingLocalCharacter()const{
    const auto& s=*impl_;if(!s.thread||GetCurrentThreadId()!=s.thread||!s.creation||!s.ticket||!s.clientReader
        ||s.creation->AuthorityKind()!=CreationAuthorityKind::ClientLocal||s.creation->Phase()!=HostCreationPhase::HostCharacter
        ||s.ticket->phase!=creation::Phase::CharacterSelecting||!s.ticket->nativeAssigned||s.ticket->context.mappingRevision!=2)return {};
    const auto authority=s.clientReader();if(!authority||s.ticket->context.session!=authority->session||s.ticket->context.host!=authority->player)return {};
    return s.ticket;
}
CreationAuthorityKind HostCreationBinding::AuthorityKind()const noexcept{return impl_->creation?impl_->creation->AuthorityKind():CreationAuthorityKind::HostWorld;}
HostCreationPhase HostCreationBinding::Phase()const noexcept{
    const auto& s=*impl_;if(!s.error.empty())return HostCreationPhase::Failed;
    if(s.terminalPhase=="cancelled")return HostCreationPhase::Cancelled;
    if(s.terminalPhase=="failed")return HostCreationPhase::Failed;
    return s.creation?s.creation->Phase():HostCreationPhase::Idle;
}
bool HostCreationBinding::CanShutdown()const noexcept{return !impl_->guards||impl_->guards->CanShutdown();}
bool HostCreationBinding::Shutdown(){return !impl_->guards||impl_->guards->Shutdown();}
}
