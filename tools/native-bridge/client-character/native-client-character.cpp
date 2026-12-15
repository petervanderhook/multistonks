#include "../session-limits.hpp"
#include "native-client-character.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace stonks::clientcharacter {
using namespace YYTK;using namespace Aurie;
namespace {
bool Numeric(const RValue& v){return v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64;}
template<class T>bool Nonzero(const T& v){return std::any_of(v.begin(),v.end(),[](auto x){return x!=0;});}
bool Integer(std::uint64_t v){return v&&v<=9007199254740000ull;}
bool Valid(const JoinWorld& p){const auto& a=p.authority;titlemenu::NativeHostRules rules;std::string error;auto request=p.nativeRules;request.requestId=1;
 return Nonzero(a.session)&&Nonzero(a.remoteWorld)&&Nonzero(a.player)&&Nonzero(a.remoteHost)
  &&Integer(a.configurationRevision)&&Integer(a.creationEpoch)&&Integer(a.incarnation)&&Integer(a.connectionGeneration)
  &&a.playerLimit>=2&&a.playerLimit<=stonks::PlayerCapacity&&a.playerLimit==p.nativeRules.playerLimit
  &&titlemenu::BuildNativeHostRules(request,0,rules,error);
}
bool SameRules(const titlemenu::HostCreationRequest& a,const titlemenu::HostCreationRequest& b){
 return a.playerName==b.playerName&&a.gameName==b.gameName&&a.difficulty==b.difficulty&&a.cashPreset==b.cashPreset
  &&a.companyCount==b.companyCount&&a.dividendsOption==b.dividendsOption&&a.luckOption==b.luckOption
  &&a.playerLimit==b.playerLimit&&a.clockRate==b.clockRate&&a.explicitSeed==b.explicitSeed;
}
cashgrant::Context GrantContext(const JoinWorld& p){constexpr std::uint64_t cash[]{250000,500000,750000,1000000};if(p.nativeRules.cashPreset>3)throw 1;
 const auto& a=p.authority;return {a.session,a.remoteWorld,a.player,a.configurationRevision,a.creationEpoch,a.incarnation,cash[p.nativeRules.cashPreset]};}
bool Memory(const void* p,std::size_t n,bool execute=false){MEMORY_BASIC_INFORMATION r{};if(!p||!VirtualQuery(p,&r,sizeof(r))||r.State!=MEM_COMMIT||(r.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;
 const auto a=reinterpret_cast<std::uintptr_t>(p),s=reinterpret_cast<std::uintptr_t>(r.BaseAddress);if(a<s||a-s>r.RegionSize||n>r.RegionSize-(a-s))return false;
 const auto protection=r.Protect&255;return !execute||protection==PAGE_EXECUTE||protection==PAGE_EXECUTE_READ||protection==PAGE_EXECUTE_READWRITE||protection==PAGE_EXECUTE_WRITECOPY;
}
bool ScriptName(const char* p,const std::string& shortName){const auto full="gml_Script_"+shortName;
 return (Memory(p,shortName.size()+1)&&!std::memcmp(p,shortName.c_str(),shortName.size()+1))
  ||(Memory(p,full.size()+1)&&!std::memcmp(p,full.c_str(),full.size()+1));
}
std::optional<unsigned> Slot(std::string_view key){constexpr std::string_view prefix="saveslot_";if(!key.starts_with(prefix)||key.size()<=prefix.size()||key.size()>prefix.size()+2)return {};
 const auto digits=key.substr(prefix.size());if(digits.size()>1&&digits[0]=='0')return {};unsigned n=0;for(auto c:digits){if(c<'0'||c>'9')return {};n=n*10+static_cast<unsigned>(c-'0');}if(n>15)return {};return n;
}
}
struct NativeClientCharacter::Impl {
 YYTKInterface* engine;titlemenu::HostCreationBinding* binding;Callbacks callbacks;
 DWORD thread=0;bool bound=false,invalidated=false;Phase phase=Phase::Idle;
 std::optional<JoinWorld> active;std::optional<LocalCharacter> character;
 std::optional<cashgrant::Fact> cashGrant;std::optional<std::int64_t> grantAppliedController;std::optional<creation::Key> grantAppliedTicket;
 std::uint64_t localRequest=0;ULONGLONG nextSaveCheck=0;unsigned saveChecks=0;
 std::string diagnostic,status="Join a multiplayer world to create a character.";
 const char* stage="idle";int diagnosticKind=-1;std::uint32_t diagnosticStatus=0;
 void At(const char* label,const RValue* value=nullptr)noexcept{stage=label;diagnosticKind=value?static_cast<int>(value->m_Kind):-1;diagnosticStatus=0;}
 void Reject()noexcept{try{if(callbacks.log)callbacks.log(std::string("native_client_character rejected stage=")+stage+" kind="+std::to_string(diagnosticKind)+" native_status="+std::to_string(diagnosticStatus));}catch(...){}}
 bool OnThread()const{return engine&&thread&&GetCurrentThreadId()==thread;}
 RValue Global(const char* name){if(!engine->CallBuiltin("variable_global_exists",{RValue(name)}).ToBoolean())return {};return engine->CallBuiltin("variable_global_get",{RValue(name)});}
 void Set(const char* name,const RValue& value){engine->CallBuiltin("variable_global_set",{RValue(name),value});}
 void State(Phase p,const char* text){phase=p;status=text;const std::string line=std::string("native_client_character phase=")+Name(p)+" authority=client_local";
  if(callbacks.log&&line!=diagnostic){diagnostic=line;try{callbacks.log(line);}catch(...){}}}
 std::optional<JoinWorld> Joined()const{if(!callbacks.joinedWorld)return {};const auto value=callbacks.joinedWorld();return value&&Valid(*value)?value:std::nullopt;}
 std::optional<titlemenu::ClientLocalAuthority> Authority()const{
  if(!OnThread()||invalidated||!active)return {};const auto value=Joined();if(!value||value->authority!=active->authority||!SameRules(value->nativeRules,active->nativeRules))return {};return value->authority;
 }
 bool Reserve(const titlemenu::ClientLocalAuthority& authority,const titlemenu::HostCreationRequest& request,const titlemenu::NativeHostRules& rules,const std::string& key){
  if(!Authority()||!active||active->authority!=authority||!SameRules(request,active->nativeRules)||!callbacks.reserveSlot)return false;
  titlemenu::NativeHostRules expected;std::string error;if(!titlemenu::BuildNativeHostRules(request,rules.level[11],expected,error)
   ||expected.level!=rules.level||expected.companyCount!=rules.companyCount||expected.startingCash!=rules.startingCash||expected.clockRate!=rules.clockRate)return false;
  const auto slot=Slot(key);return slot&&callbacks.reserveSlot(authority,*slot);
 }
 bool Bind(DWORD t){if(!t||GetCurrentThreadId()!=t||(thread&&thread!=t))return false;thread=t;if(bound)return true;
  if(callbacks.creationJournalRoot.empty()||!callbacks.joinedWorld||!callbacks.bindProfile||!callbacks.reserveSlot)return false;
  bound=binding->BindClientLocalAuthority([this]{return Authority();},[this](const auto& a,const auto& r,const auto& n,const auto& s){return Reserve(a,r,n,s);},callbacks.creationJournalRoot);return bound;
 }
 std::optional<RValue> Member(const RValue& self,const char* name){
  if(!engine->CallBuiltin("variable_instance_exists",{self,RValue(name)}).ToBoolean())return {};
  return engine->CallBuiltin("variable_instance_get",{self,RValue(name)});
 }
 std::optional<RValue> Control(std::int64_t* out=nullptr){At("control_asset");const auto asset=engine->CallBuiltin("asset_get_index",{RValue("o_control")});At("control_asset_kind",&asset);
  At("control_count");const auto count=engine->CallBuiltin("instance_number",{asset});At("control_count_expected_one",&count);
  if(!Numeric(count)||count.ToDouble()!=1)return {};At("control_instance_find");const auto found=engine->CallBuiltin("instance_find",{asset,RValue(0)});
  At("control_instance_exists",&found);if(!engine->CallBuiltin("instance_exists",{found}).ToBoolean())return {};
  At("control_id_read");const auto identity=Member(found,"id");if(!identity)return {};At("control_id_kind",&*identity);
  if(identity->m_Kind!=VALUE_REF&&(!Numeric(*identity)||!std::isfinite(identity->ToDouble())||identity->ToDouble()<0||identity->ToDouble()>INT32_MAX||std::floor(identity->ToDouble())!=identity->ToDouble()))return {};
  const auto id=identity->ToInt64();if(id<0||id>INT32_MAX)return {};
  At("control_object_index");const auto actual=Member(found,"object_index");if(!actual)return {};At("control_object_identity_match",&*actual);
  if(actual->m_Kind!=VALUE_REF&&(!Numeric(*actual)||!std::isfinite(actual->ToDouble())||actual->ToDouble()<0||actual->ToDouble()>INT32_MAX||std::floor(actual->ToDouble())!=actual->ToDouble()))return {};
  if(actual->ToInt64()!=asset.ToInt64())return {};
  // Keep the actual native instance reference. SDK GetInstanceObject walks
  // active instances only and cannot resolve deactivated character/UI owners.
  if(out)*out=id;return found;
 }
 bool Ready(const RValue& self){
  // Native start_game clears this signal; after_creating_character sets it
  // only after actual perk effects/callbacks. A permissive menu/load scalar
  // alone must not trigger native save queries while character forms are up.
  At("ready_native_completion");const auto complete=Global("stonks_mp_native_world_ready");At("ready_native_completion_expected_one",&complete);if(!Numeric(complete)||complete.ToDouble()!=1)return false;
  At("ready_startmode");const auto mode=Global("startmode");At("ready_startmode_expected_zero",&mode);if(!Numeric(mode)||mode.ToDouble()!=0)return false;
  At("ready_onlyload");const auto load=Member(self,"onlyload");if(!load)return false;
  At("ready_onlyload_negative",&*load);return Numeric(*load)&&std::isfinite(load->ToDouble())&&load->ToDouble()<0;
 }
 bool OpeningComplete(const RValue& self){
  // after_creating_character permits native save queries, but the first
  // ordinary native Step/Other10 must also finish before handing the actor to
  // the host-world mirror. Observe these native flags; never clear them here.
  for(const auto* name:{"startgame2","newday"}){
   At(name);const auto value=Member(self,name);if(!value)return false;At(name,&*value);
   if(!Numeric(*value)||!std::isfinite(value->ToDouble())||value->ToDouble()!=0)return false;
  }
  return true;
 }
 RValue Script(const char* shortName,std::uint32_t gogRva,std::uint32_t steamRva,std::initializer_list<RValue> args){
  const auto* queryStage=stage;At("savedb_stable_global_context");CInstance* stable=nullptr;const auto global=engine->GetGlobalInstance(&stable);diagnosticStatus=static_cast<std::uint32_t>(global);if(!AurieSuccess(global)||!stable)throw 1;At(queryStage);
  void* pointer=nullptr;const auto full="gml_Script_"+std::string(shortName);
  const auto resolved=engine->GetNamedRoutinePointer(full.c_str(),&pointer);diagnosticStatus=static_cast<std::uint32_t>(resolved);if(!AurieSuccess(resolved)||!Memory(pointer,sizeof(CScript)))throw 1;
  auto* script=static_cast<CScript*>(pointer);const auto* expected=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+(GlobalEditionSteam()?steamRva:gogRva);
  if(!ScriptName(script->m_Name,shortName)||!Memory(script->m_Functions,sizeof(YYGMLFuncs))||!ScriptName(script->m_Functions->m_Name,shortName)
   ||reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction)!=expected||!Memory(expected,1,true))throw 1;
  // These two pinned queries use savedb global/argument DATA, not controller
  // members. Their original native slot-picker caller also has no controller.
  RValue result;const auto called=engine->CallGameScriptEx(result,full.c_str(),stable,stable,std::vector<RValue>(args));diagnosticKind=static_cast<int>(result.m_Kind);diagnosticStatus=static_cast<std::uint32_t>(called);if(!AurieSuccess(called))throw 1;return result;
 }
 // Edition is supplied from the bridge's pinned module profile, not an
 // untrusted global. Kept in Impl to avoid a second executable scanner.
 bool steam=false;bool GlobalEditionSteam()const noexcept{return steam;}
 void Publish(){const auto joined=Joined();Set("stonks_mp_client_character_available",RValue(bound&&joined?1.0:0.0));
  Set("stonks_mp_client_character_phase",RValue(Name(phase)));Set("stonks_mp_client_character_status",RValue(status));
  Set("stonks_mp_client_character_present",RValue(character&&phase==Phase::LocalCharacter?1.0:0.0));
 }
 bool Begin(DWORD t){if(!Bind(t)||!OnThread())return false;const auto joined=Joined();if(!joined){State(Phase::Failed,"Join a multiplayer world first.");return false;}
  if(active&&(phase!=Phase::Cancelled&&phase!=Phase::Failed&&phase!=Phase::WaitingProfile&&phase!=Phase::Idle))return false;
  if(!callbacks.bindProfile(joined->authority)){State(Phase::WaitingProfile,"Profile mismatch. Open New profile in the launcher for a new world.");return false;}
  active=joined;invalidated=false;character.reset();cashGrant.reset();grantAppliedController.reset();grantAppliedTicket.reset();saveChecks=0;nextSaveCheck=0;
  State(Phase::WaitingGrant,"Waiting for the host's character opening grant...");
  if(callbacks.requestCashGrant)callbacks.requestCashGrant(*active);
  return ContinueBegin(t);
 }
 bool ContinueBegin(DWORD t){
  if(!OnThread()||!Authority()||!active||phase!=Phase::WaitingGrant)return false;
  if(!callbacks.readCashGrant||!callbacks.requestCashGrant){State(Phase::Failed,"The host's native character grant service is unavailable.");return false;}
  auto fact=callbacks.readCashGrant(*active);if(!fact){
   if(callbacks.cashGrantFailure){const auto failure=callbacks.cashGrantFailure(*active);if(failure){
    const auto& text=*failure;if(text.empty()||text.size()>192||text.find('\0')!=text.npos)throw 1;
    State(Phase::Failed,text.c_str());return false;
   }}
   callbacks.requestCashGrant(*active);return true;
  }
  At("cash_grant_affinity");if(!cashgrant::Matches(*fact,GrantContext(*active)))throw 1;cashGrant=*fact;
  const auto handled=Global("stonks_mp_host_create_request_id");if(Numeric(handled)&&std::isfinite(handled.ToDouble())&&handled.ToDouble()>=0&&handled.ToDouble()<=9007199254739999.0&&std::floor(handled.ToDouble())==handled.ToDouble())localRequest=std::max(localRequest,static_cast<std::uint64_t>(handled.ToDouble()));
  if(localRequest>=9007199254739999ull){State(Phase::Failed,"A new multiplayer session is required.");return false;}
  auto request=active->nativeRules;request.requestId=++localRequest;
  // Native continuation expects the dedicated MP page to own title input.
  Set("stonks_mp_custom_title_open",RValue(1.0));
  if(!binding->BeginTrustedClient(t,request)){State(Phase::Failed,"The native character screen could not open. Return to Multiplayer and try again.");return false;}
  State(Phase::OpeningNative,"Choose an empty multiplayer save slot, then create your character.");return true;
 }
 bool AfterControllerCreate(DWORD t){
  if(!OnThread()||t!=thread)return false;
  // Host/SP controllers are outside this adapter's authority and untouched.
  if(!active||binding->AuthorityKind()!=titlemenu::CreationAuthorityKind::ClientLocal)return true;
  At("cash_grant_live_authority");if(!Authority()||!cashGrant||!cashgrant::Matches(*cashGrant,GrantContext(*active)))throw 1;
  At("cash_grant_native_phase");if(binding->Phase()!=titlemenu::HostCreationPhase::HostCharacter)throw 1;
  const auto ticket=binding->PendingLocalCharacter();At("cash_grant_native_ticket");if(!ticket||ticket->context.session!=active->authority.session||ticket->context.host!=active->authority.player||!Slot(ticket->context.slotKey))throw 1;
  std::int64_t id=-1;At("cash_grant_native_controller");if(!Control(&id))throw 1;
  if(grantAppliedController){At("cash_grant_once");if(*grantAppliedController!=id||!grantAppliedTicket||*grantAppliedTicket!=ticket->worldId)throw 1;return true;}
  At("cash_grant_before_perks");const auto mode=Global("startmode");if(!Numeric(mode)||mode.ToDouble()!=1)throw 1;
  At("cash_grant_native_slot");const auto slot=Global("current_save_slot");if(slot.m_Kind!=VALUE_STRING||slot.ToString()!=ticket->context.slotKey)throw 1;
  At("cash_grant_native_preset");const auto money=Global("money"),start=Global("start_money");
  if(!Numeric(money)||!Numeric(start)||money.ToDouble()!=static_cast<double>(cashGrant->presetCash)||start.ToDouble()!=static_cast<double>(cashGrant->presetCash))throw 1;
  try{
   At("cash_grant_apply");const RValue amount(static_cast<double>(cashGrant->startingCash));Set("money",amount);Set("start_money",amount);
   At("cash_grant_readback");const auto actual=Global("money"),actualStart=Global("start_money");if(!Numeric(actual)||!Numeric(actualStart)||actual.ToDouble()!=amount.ToDouble()||actualStart.ToDouble()!=amount.ToDouble())throw 1;
  }catch(...){
   // Fresh post-Create opening only, not a running wallet/refund. Restore BOTH
   // original typed values even if either setter throws; never keep half a
   // grant. A failed restore still poisons the owned continuation below.
   bool restored=true;try{Set("money",money);}catch(...){restored=false;}
   try{Set("start_money",start);}catch(...){restored=false;}
   try{const auto a=Global("money"),b=Global("start_money");if(a.m_Kind!=money.m_Kind||b.m_Kind!=start.m_Kind||!Numeric(a)||!Numeric(b)||a.ToDouble()!=money.ToDouble()||b.ToDouble()!=start.ToDouble())restored=false;}catch(...){restored=false;}
   At(restored?"cash_grant_apply_failed_restored":"cash_grant_restore_failed");throw;
  }
  grantAppliedController=id;grantAppliedTicket=ticket->worldId;return true;
 }
 void Tick(DWORD t){At("bind");if(!Bind(t)||!OnThread())return;
  At("local_request");
  auto requested=Global("stonks_mp_client_character_request");if(Numeric(requested)&&std::isfinite(requested.ToDouble())&&requested.ToDouble()>0&&requested.ToDouble()<=9007199254740000.0&&std::floor(requested.ToDouble())==requested.ToDouble()){
   Set("stonks_mp_client_character_request",RValue(0.0));
   // Only a normal creation request can open a new character here.
   if(requested.ToDouble()==1)Begin(t);
  }
  At("joined_authority");if(active&&!Authority()){invalidated=true;character.reset();State(Phase::Failed,"The multiplayer connection changed. Rejoin this world to continue.");}
  if(active&&!invalidated&&phase==Phase::WaitingGrant)ContinueBegin(t);
  if(active&&!invalidated&&phase!=Phase::WaitingGrant&&phase!=Phase::Failed&&phase!=Phase::Cancelled&&phase!=Phase::LocalCharacter){
   At("native_phase");const auto nativePhase=binding->Phase();
   if(nativePhase==titlemenu::HostCreationPhase::Cancelled){character.reset();State(Phase::Cancelled,"Character creation cancelled. Your multiplayer connection is still open.");}
   else if(nativePhase==titlemenu::HostCreationPhase::Failed){character.reset();State(Phase::Failed,"Native character creation could not continue.");}
   else if(nativePhase==titlemenu::HostCreationPhase::PickingSlot)State(Phase::PickingSlot,"Choose an empty multiplayer save slot.");
   At("native_ticket");const auto ticket=binding->PendingLocalCharacter();if(ticket){
    At("ticket_slot");const auto slot=Slot(ticket->context.slotKey);if(!slot)throw 1;
    At("ticket_session_match");if(ticket->context.session!=active->authority.session)throw 1;
    At("ticket_player_match");if(ticket->context.host!=active->authority.player)throw 1;
    std::int64_t id=-1;const auto control=Control(&id);if(!control)throw 1;
    if(!character)character=LocalCharacter{active->authority,*ticket,id};
    At("same_live_controller");if(character->controller!=id)throw 1;At("same_local_ticket");if(character->localCreation.worldId!=ticket->worldId||character->localCreation.context!=ticket->context)throw 1;
    At("current_save_slot_read");const auto current=Global("current_save_slot");At("current_save_slot_string",&current);if(current.m_Kind!=VALUE_STRING)throw 1;
    At("current_save_slot_match",&current);if(current.ToString()!=ticket->context.slotKey)throw 1;
    if(!Ready(*control))State(Phase::Selecting,"Choose your name, birthday and perks in the native character screens.");
    else{
     character->nativeCharacterPresent=true;State(Phase::WaitingNativeSave,"Saving your multiplayer character...");
     if(OpeningComplete(*control)&&GetTickCount64()>=nextSaveCheck&&saveChecks<40){++saveChecks;nextSaveCheck=GetTickCount64()+250;
      At("savedb_get");const auto db=Script("savedb_get",0xcc0790,0xcc0410,{});
      At("savedb_slot_has_saves");const auto listed=Script("savedb_slot_has_saves",0xcd22c0,0xcd1f40,{db,RValue(ticket->context.slotKey)});
      if((Numeric(listed)||listed.m_Kind==VALUE_BOOL)&&listed.ToDouble()==1&&OpeningComplete(*control)){
       At("seal_local_creation");if(!binding->ConfirmLocalSave(*ticket))throw 1;
       character->nativeSaveListed=true;State(Phase::LocalCharacter,"Your multiplayer character is ready.");
      }
     }
    }
   }
  }
  At("publish_status");Publish();
 }
};
NativeClientCharacter::NativeClientCharacter(YYTKInterface* engine,bool steam,titlemenu::HostCreationBinding& binding,Callbacks callbacks)
 :impl_(std::make_unique<Impl>()){impl_->engine=engine;impl_->steam=steam;impl_->binding=&binding;impl_->callbacks=std::move(callbacks);}
NativeClientCharacter::~NativeClientCharacter()=default;
void NativeClientCharacter::Tick(DWORD thread){try{impl_->Tick(thread);}catch(...){impl_->Reject();impl_->character.reset();impl_->State(Phase::Failed,"The multiplayer character could not be verified.");try{impl_->Publish();}catch(...){}}}
bool NativeClientCharacter::Begin(DWORD thread){try{return impl_->Begin(thread);}catch(...){impl_->Reject();impl_->State(Phase::Failed,"The multiplayer character screen could not open.");return false;}}
bool NativeClientCharacter::AfterControllerCreate(DWORD thread){try{return impl_->AfterControllerCreate(thread);}catch(...){impl_->Reject();impl_->invalidated=true;impl_->character.reset();try{impl_->binding->FailClientCreation();}catch(...){}impl_->State(Phase::Failed,"The native character opening grant could not be verified.");return false;}}
void NativeClientCharacter::Invalidate()noexcept{impl_->invalidated=true;impl_->character.reset();}
Phase NativeClientCharacter::CurrentPhase()const noexcept{return impl_->phase;}
bool NativeClientCharacter::OwnsLocalCreation()const noexcept{return impl_->active&&impl_->binding->OwnsContinuation()&&impl_->binding->AuthorityKind()==titlemenu::CreationAuthorityKind::ClientLocal;}
std::optional<LocalCharacter> NativeClientCharacter::Current()const{
 auto& s=*impl_;if(!s.OnThread()||!s.Authority()||s.phase!=Phase::LocalCharacter||!s.character)return {};
 std::int64_t id=-1;const auto control=s.Control(&id);if(!control||id!=s.character->controller||!s.Ready(*control))return {};
 const auto slot=s.Global("current_save_slot");if(slot.m_Kind!=VALUE_STRING||slot.ToString()!=s.character->localCreation.context.slotKey)return {};return s.character;
}
bool NativeClientCharacter::CanShutdown()const noexcept{return !impl_->bound||(!OwnsLocalCreation()&&(!impl_->thread||GetCurrentThreadId()==impl_->thread));}
bool NativeClientCharacter::Shutdown(){if(!CanShutdown())return false;if(impl_->bound&&!impl_->binding->ClearClientLocalAuthority())return false;impl_->bound=false;impl_->active.reset();impl_->character.reset();impl_->invalidated=true;return true;}
const char* Name(Phase p)noexcept{switch(p){case Phase::Idle:return "idle";case Phase::WaitingProfile:return "waiting_profile";case Phase::WaitingGrant:return "waiting_grant";case Phase::OpeningNative:return "opening_native";case Phase::PickingSlot:return "picking_slot";case Phase::Selecting:return "selecting";case Phase::WaitingNativeSave:return "waiting_save";case Phase::LocalCharacter:return "local_character";case Phase::Cancelled:return "cancelled";case Phase::Failed:return "failed";}return "failed";}
}
