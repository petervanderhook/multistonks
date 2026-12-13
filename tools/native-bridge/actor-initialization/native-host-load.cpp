#include "native-host-load.hpp"
#include "../day-transition/native-day-distance.hpp"
#include "host-opening-store.hpp"
#include "host-load-readiness.hpp"
#include "../src/native-session-bridge.hpp"
#include <cmath>
#include <climits>
#include <utility>

namespace stonks::hostload {
using namespace YYTK;
namespace {
void Need(bool okay){if(!okay)throw 1;}
bool Numeric(const RValue& v){return v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64;}
double Number(const RValue& v){Need(Numeric(v));const auto n=v.ToDouble();Need(std::isfinite(n));return n;}
std::uint64_t UInt(const RValue& v){const auto n=Number(v);Need(n>=0&&n<=hostopening::MaxExactId&&std::floor(n)==n);return static_cast<std::uint64_t>(n);}
bool Flag(const RValue& v){const auto n=v.m_Kind==VALUE_BOOL?v.ToDouble():Number(v);Need(n==0||n==1);return n==1;}
std::int64_t Id(const RValue& v){Need(Numeric(v)||v.m_Kind==VALUE_REF);const auto n=v.ToInt64();Need(n>=0&&n<=INT32_MAX);return n;}
}
struct NativeHostLoad::Impl {
 YYTKInterface* engine;bool steam;game::NativeSessionBridge* session;Callbacks callbacks;
 DWORD thread=0;Phase phase=Phase::Idle;const char* stage="idle";ULONGLONG started=0;
 std::optional<creation::Record> ticket;std::optional<hostcheckpoint::Anchor> anchor;std::optional<hostopening::Record> savedOpening;
 std::unique_ptr<clientworld::NativeClientWorld> reader;ULONGLONG nextRecovery=0;
 clientcharacter::NativeLoadSelection selection;CInstance* picker=nullptr;std::int64_t pickerId=-1;
 std::optional<std::int64_t> controller,startup;
 bool launched=false,startAllowed=false,consumed=false,afterSave=false,loadReturned=false,scriptReturned=false;
 clientrejoin::detail::Reconstruction warmup;
 CInstance* stepSelf=nullptr;CCode* stepCode=nullptr;CCode* childCode=nullptr;CInstance* alarmSelf=nullptr;CCode* alarmCode=nullptr;
 void At(const char* value){stage=value;}
 void Say(const std::string& value){if(callbacks.log)callbacks.log("native_host_load "+value);}
 void Fail()noexcept{phase=Phase::Failed;warmup.failed=true;try{session->AllowWorldPublication(false);Say(std::string("rejected stage=")+stage+" publication=0");}catch(...) {}}
 bool Thread()const{return thread&&thread==GetCurrentThreadId();}
 RValue Global(const char* n){Need(Flag(engine->CallBuiltin("variable_global_exists",{RValue(n)})));return engine->CallBuiltin("variable_global_get",{RValue(n)});}
 RValue Member(const RValue& self,const char* n){Need(Flag(engine->CallBuiltin("variable_instance_exists",{self,RValue(n)})));return engine->CallBuiltin("variable_instance_get",{self,RValue(n)});}
 std::string Text(const RValue& v){Need(v.m_Kind==VALUE_STRING);const auto text=v.ToString();Need(text.size()<=240&&text.find('\0')==text.npos);return text;}
 RValue Type(const char* n){return engine->CallBuiltin("asset_get_index",{RValue(n)});}
 std::uint64_t Count(const char* n){return UInt(engine->CallBuiltin("instance_number",{Type(n)}));}
 std::optional<RValue> SoleControl(){const auto count=Count("o_control");Need(count<=1);if(!count)return {};
  const auto self=engine->CallBuiltin("instance_find",{Type("o_control"),RValue(0.0)});
  Need(Flag(engine->CallBuiltin("instance_exists",{self}))&&Member(self,"object_index").ToInt64()==Type("o_control").ToInt64());return self;}
 bool Session(){const auto host=session->GetHostBootstrap();return ticket&&host&&host->session==ticket->context.session&&host->hostIdentity==ticket->context.host;}
 bool Generation(){return anchor&&anchor->row.relativeMainPath==selection.path+".save"
  &&clientrejoin::detail::NativeFileGenerationMatches(callbacks.nativeRoot,selection.path,anchor->main.byteCount,anchor->main.expectedSha256);}
 RValue Current(CInstance* actual){At("reconstruction_owner");Need(Thread()&&phase==Phase::Loading&&consumed&&ticket&&anchor&&controller&&Session());
  Need(callbacks.buildApproved&&callbacks.buildApproved()&&Text(Global("current_save_slot"))==ticket->context.slotKey);
  At("reconstruction_actual_control");const auto self=SoleControl();Need(self&&Id(Member(*self,"id"))==*controller&&actual);
  RValue id;Need(Aurie::AurieSuccess(engine->GetBuiltin("id",actual,NULL_INDEX,id))&&Id(id)==*controller);return *self;}
 detail::Readiness Readiness(const RValue& self){return {callbacks.worldWorker,
  static_cast<double>(UInt(Global("stonks_mp_native_world_ready"))),static_cast<double>(UInt(Global("startmode"))),
  Number(Member(self,"onlyload")),Number(Member(self,"startgame2")),Number(Member(self,"newday")),Number(Global("totalbankrupt"))};}
 bool Complete(const RValue& self){return detail::NativeReconstructionComplete(Readiness(self));}
 void Prepare(const clientcharacter::NativeLoadSelection& chosen){
  At("host_creation_ticket");creation::CreationStore creations(callbacks.privateRoot);
  const auto found=creations.LookupSlot("saveslot_"+std::to_string(chosen.slot));
  Need(found.code==creation::Code::Committed&&found.record&&HasAssignedCharacterStage(*found.record));
  ticket=found.record;selection=chosen;
  At("host_opening_receipt");hostopening::Store openings(callbacks.privateRoot);const auto opening=openings.LookupWorld(ticket->worldId);
  Need(opening.code==hostopening::StoreCode::Committed&&opening.record);savedOpening=opening.record;const auto& provenance=opening.record->opening.provenance;
  Need(provenance.world==ticket->worldId&&provenance.session==ticket->context.session&&provenance.host==ticket->context.host
   &&provenance.requestId==ticket->context.requestId);
  At("selected_host_checkpoint");const auto saved=hostcheckpoint::Lookup(callbacks.checkpointRoot,ticket->worldId,chosen.sequence);
  Need(saved.code==hostcheckpoint::StoreCode::Stored&&saved.anchor);anchor=saved.anchor;const auto& source=anchor->source;
  Need(source.world==ticket->worldId&&source.session==ticket->context.session&&source.host==ticket->context.host
   &&source.openingReceipt==opening.record->receiptId&&source.openingFingerprint==opening.record->fingerprint
   &&source.creationEpoch==provenance.creationEpoch
   &&source.edition==(steam?hostopening::Edition::Steam:hostopening::Edition::Gog)&&source.slot==ticket->context.slotKey
   &&source.configurationRevision==1);
  Need(anchor->row.slot==source.slot&&anchor->row.prefix==chosen.prefix&&anchor->row.index==chosen.index
   &&anchor->row.sequence==chosen.sequence);
  At("selected_native_generation");Need(Generation());
 }
};
NativeHostLoad::NativeHostLoad(YYTKInterface* engine,bool steam,game::NativeSessionBridge& session,Callbacks callbacks)
 :impl_(std::make_unique<Impl>()){impl_->engine=engine;impl_->steam=steam;impl_->session=&session;impl_->callbacks=std::move(callbacks);}
NativeHostLoad::~NativeHostLoad()=default;
bool NativeHostLoad::TaggedSlot(unsigned slot)const noexcept{try{const auto& s=*impl_;if(slot>=16)return false;
 creation::CreationStore store(s.callbacks.privateRoot);const auto found=store.LookupSlot("saveslot_"+std::to_string(slot));
 return found.code==creation::Code::Committed&&found.record&&HasAssignedCharacterStage(*found.record);}catch(...){return false;}}
clientcharacter::HostLoadRoute NativeHostLoad::Route(DWORD thread,CInstance* picker,const clientcharacter::NativeLoadSelection& selected,std::uint16_t port,bool allInterfaces){auto& s=*impl_;try{
 if(!thread||thread!=GetCurrentThreadId()||(s.thread&&s.thread!=thread)||!picker||!port||selected.slot>=16)return clientcharacter::HostLoadRoute::Rejected;
 s.thread=thread;if(s.phase==Phase::Failed)return clientcharacter::HostLoadRoute::Rejected;
 if(s.phase==Phase::Idle){s.At("cold_native_selection");Need(s.callbacks.buildApproved&&s.callbacks.buildApproved()&&s.Count("o_control")==0&&s.Count("o_startgame")==0);
  s.Prepare(selected);s.picker=picker;s.pickerId=Id(s.Member(RValue(picker),"id"));
  s.At("cold_after_load_observer");Need(s.callbacks.bindAfterLoad&&s.callbacks.bindAfterLoad());
  s.At("reopen_encrypted_host_session");Need(s.session->StartSavedHost(s.ticket->context.session,port,allInterfaces));
  s.session->AllowWorldPublication(false);s.phase=Phase::WaitingSession;s.started=GetTickCount64();s.Say("session_reopening=1 selected_sequence="+std::to_string(selected.sequence)+" publication=0");
 }
 s.At("waiting_existing_session");Need(s.phase==Phase::WaitingSession&&s.picker==picker&&selected==s.selection&&s.pickerId==Id(s.Member(RValue(picker),"id"))&&GetTickCount64()-s.started<30000);
 if(!s.session->GetHostBootstrap())return clientcharacter::HostLoadRoute::Waiting;
 Need(s.Session());s.At("recheck_selected_native_generation");Need(s.Generation());
 // Native title Step2 refreshes starting cash. Retire exactly its validated
 // instance through native cleanup before original loadstart creates startup.
 s.At("retire_title");const auto titleCount=s.Count("o_pc_menu");Need(titleCount<=1);
 if(titleCount){const auto title=s.engine->CallBuiltin("instance_find",{s.Type("o_pc_menu"),RValue(0.0)});
  const auto titleId=Id(s.Member(title,"id"));(void)titleId;s.engine->CallBuiltin("instance_destroy",{title});Need(s.Count("o_pc_menu")==0);}
 s.phase=Phase::Loading;s.launched=true;s.At("original_loadstart");Need(s.callbacks.launch&&s.callbacks.launch(picker,s.selection.path,s.ticket->context.slotKey));
 s.At("native_loading");s.Say("original_loadstart_returned=1 publication=0");return clientcharacter::HostLoadRoute::Started;
 }catch(...){s.Fail();return clientcharacter::HostLoadRoute::Rejected;}}
void NativeHostLoad::Tick(DWORD thread)noexcept{auto& s=*impl_;if(thread!=s.thread||!s.Thread()||s.phase!=Phase::AwaitingSharedRecovery||GetTickCount64()<s.nextRecovery)return;
 s.nextRecovery=GetTickCount64()+250;try{if(s.callbacks.recover&&s.callbacks.recover()){
  Need(s.phase==Phase::AwaitingSharedRecovery&&s.warmup.Ready()&&s.Session());s.phase=Phase::Ready;s.At("restored_host_adopted");
  s.Say("shared_recovery_complete=1 native_controller_released=1");
 }}catch(...){s.Fail();}}
std::optional<ResumeCandidate> NativeHostLoad::Candidate(){auto& s=*impl_;try{
 if(!s.Thread()||s.phase!=Phase::AwaitingSharedRecovery||!s.warmup.Ready()||!s.afterSave||!s.loadReturned||!s.scriptReturned||!s.ticket||!s.savedOpening||!s.anchor||!s.controller||!s.Session())return {};
 if(!s.anchor->source.receiptRevision){s.At("historical_anchor_without_receipt_revision");return {};}
 const auto sole=s.SoleControl();if(!sole)return {};
 Need(Id(s.Member(*sole,"id"))==*s.controller&&s.Complete(*sole)&&s.Generation());
 const auto expected=clientworld::Decode(s.anchor->source.worldState);Need(expected.has_value());
 auto before=s.Global("stonks_mp_native_company_generations");std::size_t size=0;
 Need(before.m_Kind==VALUE_ARRAY&&Aurie::AurieSuccess(s.engine->GetArraySize(before,size))&&size>=clientworld::MaxCompanies);
 auto generations=s.engine->CallBuiltin("array_create",{RValue(static_cast<double>(size)),RValue(0.0)});
 for(const auto& company:expected->companies){RValue* entry=nullptr;Need(Aurie::AurieSuccess(s.engine->GetArrayEntry(generations,company.slot,entry))&&entry);*entry=RValue(static_cast<double>(company.generation));}
 // Replace only mod metadata, holding the old managed array for rollback.
 const auto timerBefore=s.Member(*sole,"timer");bool timerChanged=false;
 const auto taxBefore=s.Global("nalog");bool taxChanged=false;
 bool applied=false;try{
  // The native retired runner reconstructs with timer=-1. Restore ONLY its
  // canonical world timer from the already verified anchor; no loss/date/
  // market/character setters. Full comparisons below still gate adoption.
  if(Number(timerBefore)<0){s.At("retired_world_saved_timer");
   Need(timerBefore.m_Kind==VALUE_REAL&&detail::CanRestoreRetiredWorldTimer(s.Readiness(*sole),Number(timerBefore),expected->clock.timer));
   timerChanged=true;s.engine->CallBuiltin("variable_instance_set",{*sole,RValue("timer"),RValue(expected->clock.timer)});
   Need(Number(s.Member(*sole,"timer"))==expected->clock.timer);
  }
  s.engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_company_generations"),generations});applied=true;
  // Native loading can reconstruct a different base rate. Use the verified
  // world anchor when it has one, leaving character deductions untouched.
  if(expected->schema==clientworld::Schema&&Number(taxBefore)!=expected->incomeTax){
   s.At("restored_world_income_tax");taxChanged=true;
   s.engine->CallBuiltin("variable_global_set",{RValue("nalog"),RValue(expected->incomeTax)});
  }
  if(!s.reader){s.reader=std::make_unique<clientworld::NativeClientWorld>(s.engine,s.steam,s.callbacks.calendar);
   Need(s.reader->BindEngineThread(s.thread)&&s.reader->BindHost({s.ticket->worldId,s.ticket->context.session,1},*s.controller));}
  clientworld::Result result;const auto observed=s.reader->ReadHost(1,s.anchor->source.custodyRevision,&result);
  if(!observed)s.Say(std::string("resume_native_read_failed stage=")+result.stage+" code="+clientworld::Name(result.code));
  else if(observed->companies!=expected->companies)s.Say("resume_native_company_fields_mismatch=1");
  if(observed)s.Say("resume_public_comparison date="+std::to_string(observed->clock.nativeDate)+" expected_date="+std::to_string(expected->clock.nativeDate)
   +" market="+std::to_string(observed->market)+" expected_market="+std::to_string(expected->market)
   +" trend="+std::to_string(observed->trend)+" expected_trend="+std::to_string(expected->trend)
   +" cpi="+std::to_string(observed->cpiRate)+" expected_cpi="+std::to_string(expected->cpiRate)
   +" tax_restored="+std::to_string(taxChanged)+" tax="+std::to_string(observed->incomeTax)+" expected_tax="+std::to_string(expected->incomeTax)
   +" calendar="+std::to_string(observed->clock.year==expected->clock.year&&observed->clock.month==expected->clock.month&&observed->clock.day==expected->clock.day)
   +" date_exact="+std::to_string(observed->clock.nativeDate==expected->clock.nativeDate)
   +" market_exact="+std::to_string(observed->market==expected->market)+" trend_exact="+std::to_string(observed->trend==expected->trend)+" cpi_exact="+std::to_string(observed->cpiRate==expected->cpiRate));
  // Original load normalizes the raw floating date cache. Require its native
  // calendar parts rather than bitwise equality of that reconstructed cache.
  // Market numbers and company rows still compare exactly; no epsilon/setter.
  s.At("restored_native_public_fields");Need(observed&&observed->world==expected->world&&observed->session==expected->session
   &&observed->clock.year==expected->clock.year&&observed->clock.weekday==expected->clock.weekday
   &&observed->clock.hour==expected->clock.hour
   // Older saves cached a holiday flag. Recompute the current trading rule
   // from the saved date while still checking every calendar component.
   &&observed->clock.marketClosed==clientworld::detail::MarketWeekendClosed(expected->clock.year,expected->clock.month,expected->clock.day)
   &&observed->clock.month==expected->clock.month&&observed->clock.day==expected->clock.day
   &&observed->market==expected->market&&observed->trend==expected->trend&&observed->cpiRate==expected->cpiRate
   &&(expected->schema==clientworld::LegacySchema||observed->incomeTax==expected->incomeTax)
   &&observed->companies==expected->companies);
  if(timerChanged)s.Say("retired_world_clock_restored=1 saved_timer="+std::to_string(expected->clock.timer)+" native_loss_preserved=1 player_financial_writes=0");
  return ResumeCandidate{*s.ticket,*s.savedOpening,*s.anchor,*s.controller,*observed};
 }catch(...){
  if(taxChanged)s.engine->CallBuiltin("variable_global_set",{RValue("nalog"),taxBefore});
  if(timerChanged)s.engine->CallBuiltin("variable_instance_set",{*sole,RValue("timer"),timerBefore});if(applied)s.engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_company_generations"),before});throw;}
 }catch(...){s.Fail();return {};}}
bool NativeHostLoad::AllowStart(CInstance* self,std::string_view path,std::string_view slot){auto& s=*impl_;try{
 if(!s.Thread()||s.phase!=Phase::Loading||!s.launched||s.startAllowed||s.consumed||!s.ticket||self!=s.picker||path!=s.selection.path||slot!=s.ticket->context.slotKey)return false;
 Need(s.Session()&&s.Generation()&&s.Count("o_saveslots")==1&&s.Count("o_startgame")==0&&s.Count("o_control")==0
  &&Id(s.Member(RValue(self),"id"))==s.pickerId&&s.Member(RValue(self),"object_index").ToInt64()==s.Type("o_saveslots").ToInt64());
 s.startAllowed=true;return true;}catch(...){s.Fail();return false;}}
bool NativeHostLoad::BeforeStartup(CInstance* self){auto& s=*impl_;try{
 if(!s.Thread()||s.phase!=Phase::Loading||!s.launched||!s.startAllowed||!s.Session())return false;
 Need(self&&s.Count("o_startgame")==1);const auto actual=s.engine->CallBuiltin("instance_find",{s.Type("o_startgame"),RValue(0.0)});
 const auto id=Id(s.Member(actual,"id"));RValue own;Need(Aurie::AurieSuccess(s.engine->GetBuiltin("id",self,NULL_INDEX,own))&&Id(own)==id);
 if(s.startup)Need(*s.startup==id);else s.startup=id;
 if(!s.consumed)Need(s.Text(s.Global("load"))==s.selection.path);else{const auto control=s.SoleControl();Need(control&&s.controller&&Id(s.Member(*control,"id"))==*s.controller);}return true;}catch(...){s.Fail();return false;}}
void NativeHostLoad::BeforeControllerCreate(CInstance* self)noexcept{auto& s=*impl_;try{
 s.At("owned_load_controller_allocation");Need(s.Thread()&&s.phase==Phase::Loading&&s.startAllowed&&!s.consumed&&s.ticket&&s.Session()&&self);
 RValue id;Need(Aurie::AurieSuccess(s.engine->GetBuiltin("id",self,NULL_INDEX,id)));const auto actual=Id(id);
 const auto sole=s.SoleControl();Need(sole&&Id(s.Member(*sole,"id"))==actual&&!s.controller);s.controller=actual;
 }catch(...){s.Fail();}}
bool NativeHostLoad::AllowLoad(std::string_view path){auto& s=*impl_;try{
 if(!s.Thread()||s.phase!=Phase::Loading||!s.startAllowed||s.consumed||path!=s.selection.path)return false;
 s.At("native_loadgame_generation");Need(s.Session()&&s.Generation()&&s.ticket&&s.Text(s.Global("current_save_slot"))==s.ticket->context.slotKey);
 const auto self=s.SoleControl();Need(self&&s.controller&&Id(s.Member(*self,"id"))==*s.controller);s.consumed=true;return true;
 }catch(...){s.Fail();return false;}}
void NativeHostLoad::AfterSaveLoad(std::int64_t id)noexcept{auto& s=*impl_;try{if(!s.Thread()||s.phase!=Phase::Loading)return;
 s.At("native_after_save_load");Need(s.consumed&&s.controller&&id==*s.controller&&s.Session()&&s.Generation());
 const auto self=s.SoleControl();Need(self&&Id(s.Member(*self,"id"))==id&&s.ticket&&s.Text(s.Global("current_save_slot"))==s.ticket->context.slotKey);
 s.afterSave=true;s.Say("after_save_load_returned=1 publication=0");}catch(...){s.Fail();}}
void NativeHostLoad::LoadReturned(std::string_view path,bool normal)noexcept{auto& s=*impl_;if(!s.Thread()||s.phase!=Phase::Loading||!s.consumed||path!=s.selection.path)return;
 if(!normal){s.At("loadgame_aborted");s.Fail();return;}s.loadReturned=true;}
void NativeHostLoad::ScriptReturned(bool normal)noexcept{auto& s=*impl_;if(!s.Thread()||s.phase!=Phase::Loading||!s.consumed)return;
 if(!normal||!s.afterSave){s.At("load_script_aborted");s.Fail();return;}s.scriptReturned=true;s.Say("native_load_script_returned=1 publication=0");}
clientrejoin::OwnedStep NativeHostLoad::BeginStep(CInstance* self,CCode* code)noexcept{auto& s=*impl_;try{
 if(!s.Thread()||!s.launched||!s.controller)return clientrejoin::OwnedStep::NotOwned;
 RValue id;if(!self||!Aurie::AurieSuccess(s.engine->GetBuiltin("id",self,NULL_INDEX,id)))return clientrejoin::OwnedStep::Hold;
 if(Id(id)!=*s.controller)return clientrejoin::OwnedStep::NotOwned;
 if(s.phase==Phase::Ready)return clientrejoin::OwnedStep::NotOwned;
 if(s.phase!=Phase::Loading||s.warmup.failed||s.warmup.Ready())return clientrejoin::OwnedStep::Hold;
 if(!s.afterSave||!s.loadReturned||!s.scriptReturned)return clientrejoin::OwnedStep::Hold;
 s.Current(self);s.At("whole_native_step_pin");Need(clientrejoin::detail::NativeReconstructionBoundary(code,s.steam,clientrejoin::detail::ReconstructionEvent::Step)&&s.warmup.BeginStep());
 s.stepSelf=self;s.stepCode=code;s.childCode=nullptr;return clientrejoin::OwnedStep::Forward;
 }catch(...){s.Fail();return clientrejoin::OwnedStep::Hold;}}
void NativeHostLoad::EndStep(CInstance* self,CCode* code,bool normal)noexcept{auto& s=*impl_;try{
 s.At("whole_native_step_return");Need(s.Thread()&&self==s.stepSelf&&code==s.stepCode&&!s.warmup.childActive);
 const auto actual=s.Current(self);Need(clientrejoin::detail::NativeReconstructionBoundary(code,s.steam,clientrejoin::detail::ReconstructionEvent::Step));
 Need(s.warmup.EndStep(normal,s.Complete(actual)));s.stepSelf=nullptr;s.stepCode=nullptr;s.childCode=nullptr;
 if(s.warmup.steps==64&&!s.warmup.Ready())try{
  s.Say("reconstruction_wait steps=64 world_ready="+std::to_string(UInt(s.Global("stonks_mp_native_world_ready")))
   +" startmode="+std::to_string(UInt(s.Global("startmode")))
   +" onlyload="+std::to_string(Number(s.Member(actual,"onlyload")))
   +" startgame2="+std::to_string(Number(s.Member(actual,"startgame2")))
   +" newday="+std::to_string(Number(s.Member(actual,"newday")))
   +" bankrupt="+std::to_string(Number(s.Global("totalbankrupt")))
   +" timer="+std::to_string(Number(s.Member(actual,"timer"))));
 }catch(...){/* A read-only diagnostic must not change reconstruction. */}
 if(s.warmup.Ready()){s.phase=Phase::AwaitingSharedRecovery;s.At("awaiting_shared_state_recovery");
  if(s.callbacks.worldWorker&&Number(s.Member(actual,"newday"))==1)
   s.Say("world_only_retired_reconstruction=1 native_loss_preserved=1 private_player_authority=0 native_flag_setters=0");
  s.Say("native_reconstruction_complete=1 steps="+std::to_string(s.warmup.steps)+" main_settlements="+std::to_string(s.warmup.mainChildren)
   +" native_date="+std::to_string(Number(s.Member(actual,"mydatetime")))+" publication=0 shared_recovery_complete=0");}
 }catch(...){s.Fail();}}
bool NativeHostLoad::BeginChild(CInstance* self,CCode* code)noexcept{auto& s=*impl_;try{
 if(!s.Thread()||!s.controller||!s.consumed)return false;RValue id;if(!self||!Aurie::AurieSuccess(s.engine->GetBuiltin("id",self,NULL_INDEX,id))||Id(id)!=*s.controller)return false;
 const auto actual=s.Current(self);s.At("whole_native_settlement_pin");Need(self==s.stepSelf&&s.stepCode&&s.warmup.stepActive
  &&clientrejoin::detail::NativeReconstructionBoundary(code,s.steam,clientrejoin::detail::ReconstructionEvent::Settlement));
 Need(s.warmup.BeginChild(Number(s.Member(actual,"onlyload"))<0));s.childCode=code;return true;
 }catch(...){s.Fail();return false;}}
void NativeHostLoad::EndChild(CInstance* self,CCode* code,bool normal)noexcept{auto& s=*impl_;try{
 Need(s.Thread()&&self==s.stepSelf&&code==s.childCode);s.Current(self);
 Need(clientrejoin::detail::NativeReconstructionBoundary(code,s.steam,clientrejoin::detail::ReconstructionEvent::Settlement)&&s.warmup.EndChild(normal));s.childCode=nullptr;
 }catch(...){s.Fail();}}
bool NativeHostLoad::BeginAlarm(CInstance* self,CCode* code)noexcept{auto& s=*impl_;try{
 if(!s.Thread()||s.phase!=Phase::Loading||!s.afterSave)return false;s.Current(self);s.At("whole_native_alarm_pin");
 Need(clientrejoin::detail::NativeReconstructionBoundary(code,s.steam,clientrejoin::detail::ReconstructionEvent::Alarm)&&s.warmup.BeginAlarm());s.alarmSelf=self;s.alarmCode=code;return true;
 }catch(...){s.Fail();return false;}}
void NativeHostLoad::EndAlarm(CInstance* self,CCode* code,bool normal)noexcept{auto& s=*impl_;try{
 Need(s.Thread()&&self==s.alarmSelf&&code==s.alarmCode);s.Current(self);
 Need(clientrejoin::detail::NativeReconstructionBoundary(code,s.steam,clientrejoin::detail::ReconstructionEvent::Alarm)&&s.warmup.EndAlarm(normal));s.alarmSelf=nullptr;s.alarmCode=nullptr;
 s.Say("warmup_alarm_returned=1 publication=0");}catch(...){s.Fail();}}
bool NativeHostLoad::OwnsContinuation()const noexcept{return impl_->launched;}
bool NativeHostLoad::Loading()const noexcept{return impl_->phase==Phase::Loading;}
bool NativeHostLoad::Ready()const noexcept{return impl_->phase==Phase::Ready;}
bool NativeHostLoad::OwnsController(std::int64_t id)const noexcept{return impl_->launched&&impl_->controller&&*impl_->controller==id;}
std::optional<creation::Record> NativeHostLoad::Ticket()const{return impl_->ticket;}
Phase NativeHostLoad::CurrentPhase()const noexcept{return impl_->phase;}
const char* NativeHostLoad::Stage()const noexcept{return impl_->stage;}
void NativeHostLoad::Invalidate()noexcept{impl_->Fail();}
}
