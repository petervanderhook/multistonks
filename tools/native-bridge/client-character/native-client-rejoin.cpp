#include "../day-transition/native-day-distance.hpp"
#include "native-client-rejoin.hpp"
#include "private-short-positions.hpp"
#include "native-character-journals.hpp"
#include "client-checkpoint-reconcile-history.hpp"
#include "stock-order-interruption.hpp"
#include "../actor-initialization/client-checkpoint-store.hpp"
#include "../actor-initialization/native-client-checkpoint-canonical.hpp"
#include "../actor-initialization/native-client-checkpoint-restored.hpp"
#include "../actor-initialization/native-client-checkpoint-load.hpp"
#include "../gameplay/native-market.hpp"
#include "client-checkpoint-reconcile-history.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <cwctype>
#include <limits>

namespace stonks::clientrejoin {
// Older builds could mark a finished creation as cancelled when the player
// returned to the title. Recover its original phase in memory only, using
// the authenticated character's durable checkpoint as independent proof.
bool detail::RecoverTicket(creation::Record& r,unsigned slot,const clientcharacter::JoinWorld& j,
                           const std::filesystem::path& nativeRoot)noexcept{try{
 if(EligibleTicket(r,slot,j))return true;
 if(r.phase!=creation::Phase::Cancelled&&r.phase!=creation::Phase::Failed)return false;
 const auto metadata=nativeRoot.parent_path().parent_path()/"client-checkpoints";
 if(!std::filesystem::is_regular_file(metadata/"client-checkpoint.sqlite3"))return false;
 clientcheckpointstore::Store store(metadata,nativeRoot);
 const auto& a=j.authority;
 const auto head=store.LookupResourceHead(a.remoteWorld,a.player,a.incarnation);
 if(head.code!=clientcheckpointstore::Code::Stored||!head.record
    ||!CheckpointTicket(r,slot,j,head.record->observation.frontier.character))return false;
 r.phase=creation::Phase::CharacterSelecting;
 return true;
}catch(...){return false;}}
namespace {
using namespace YYTK;using namespace Aurie;
void Need(bool b){if(!b)throw 1;}
bool Numeric(const RValue& v){return v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64;}
double Number(const RValue& v){Need(Numeric(v));const auto n=v.ToDouble();Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(custody::Max));return n;}
std::uint64_t UInt(const RValue& v){const auto n=Number(v);Need(n>=0&&std::floor(n)==n);return static_cast<std::uint64_t>(n);}
bool Flag(const RValue& v){const auto n=v.m_Kind==VALUE_BOOL?v.ToDouble():Number(v);Need(n==0||n==1);return n==1;}
bool Same(const clientcharacter::JoinWorld& a,const game::JoinBootstrap& b){const auto& p=a.authority;const auto& n=a.nativeRules;const auto& r=b.permit;return p.session==b.session&&p.remoteWorld==r.world&&p.player==b.player&&p.remoteHost==r.host&&p.incarnation==r.incarnation&&p.configurationRevision==r.configurationRevision&&p.creationEpoch==r.creationEpoch&&p.connectionGeneration==b.connectionGeneration
 &&p.playerLimit==r.playerLimit&&n.playerLimit==r.playerLimit&&n.difficulty==r.difficulty&&n.cashPreset==r.cashPreset&&n.companyCount==r.companyCount&&n.dividendsOption==r.dividendsOption&&n.luckOption==r.luckOption&&n.clockRate==0.6&&!n.explicitSeed;}
bool Memory(const void* p,std::size_t size){auto at=reinterpret_cast<std::uintptr_t>(p);if(!at||size>std::numeric_limits<std::uintptr_t>::max()-at)return false;const auto end=at+size;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<const void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;const auto start=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(start>at||m.RegionSize>std::numeric_limits<std::uintptr_t>::max()-start||start+m.RegionSize<=at)return false;at=std::min(start+m.RegionSize,end);}return true;}
bool ScriptName(const char* p,const char* shortName){const auto full="gml_Script_"+std::string(shortName);return (Memory(p,std::strlen(shortName)+1)&&!std::strcmp(p,shortName))||(Memory(p,full.size()+1)&&!std::strcmp(p,full.c_str()));}
struct Pin {const char* name;unsigned gog,steam,size;const char* gh;const char* sh;};
constexpr Pin Get{"savedb_get",0xcc0790,0xcc0410,0x27d,"0fc0c7ca7f46e649774bf0872f6c52479bdd4f4bd99444c7b8b6f4145659dc13","87c5aabf2f9dd9c9e018c81691e229bdee9c207bd00a011bf588cb9342dd7f50"};
constexpr Pin Latest{"savedb_slot_get_latest_info",0xcd3210,0xcd2e90,0x257,"45933ac3c9fa5bce01cc5dddee4a791fb876de055da184017ab3de823330098c","a3f454455e4027f6246e29303efdaaa012d6a6be0da3d64a3aa1471852ba7afa"};
constexpr Pin GetAll{"savedb_slot_get_all_subsaves",0xcd4610,0xcd4290,0x4b32,"c3be817eb33d9b19fa607fb75be49212809b6f6aecdd8c9cb2123d37a869e580","75acbc98a54efac19ade809c4866abf8d1cec57bedde068df423e5c46a84c811"};
constexpr Pin Target{"savedb_slot_click_load_target",0xcd9150,0xcd8dd0,0x358,"dd8f40d0be2714ef5895db4191a1b4073880b1a7f6545aab35aa263baaef83ad","06050eef9fd054a4421dda3bdcc17470fdaffef39f183f65545ec4f1020b5718"};
constexpr Pin Filepath{"savedb_slot_get_filepath",0xcc3190,0xcc2e10,0x776,"936c9360708583e69fda3139c9fc9d7d8c7471905f54c1ab0d1b609f288b93b7","700ca4105aecd78cf02d07ca21e0bb3d706a72c4de0209e02147689a2c295773"};
constexpr Pin Launch{"loadstart",0x984ee0,0x9845c0,0x40e,"4ec98718e21617e83e8dd7c2b80ae86ddc71c16ba3862f61a658e04aa36418a0","45674274501b71d1461b974c5f5581c718fa8f9599172474645fea303b047458"};
constexpr Pin Create{"instance_create",0x9142c0,0x9139a0,0x2f0,"a910e1684f46b18ee6b51f76deb632a9b101a02c3d579592678f6e91ae34040e","6685f38151ded951ccc785a1d5464ac1335c222acc90d001fb3236cd24735159"};
using ReconstructionEvent=detail::ReconstructionEvent;
bool ReconstructionBoundary(CCode* code,bool steam,ReconstructionEvent which){
 const char* name=which==ReconstructionEvent::Step?"gml_Object_o_control_Step_0":which==ReconstructionEvent::Settlement?"gml_Object_o_control_Other_10":"gml_Object_o_control_Alarm_1";
 const auto rva=which==ReconstructionEvent::Step?(steam?0x1ca7530:0x1ca78b0):which==ReconstructionEvent::Settlement?(steam?0x1cc1350:0x1cc16d0):(steam?0x1c8d210:0x1c8d590);
 const std::size_t size=which==ReconstructionEvent::Step?0x6976:which==ReconstructionEvent::Settlement?(steam?0x1a9650:0x1a9650):76432;
 const char* expected=which==ReconstructionEvent::Step?(steam?"b2a8fe0a19ba0c26aa49f55e360ad4fb055aef00629480fc0c63833d37ac2e7d":"8c534e1581be12c6a60b3db34b683d9694ea87452a2fc1c2de8a43767c1357d8")
  :which==ReconstructionEvent::Settlement?(steam?"7445bbd72b49c106d9b12a28644300199c7f88f4e08d5ec8ccd3d7cd7a73b40c":"c363bd23202ccdf0e2ad8757b30bf4e462841e81dd1dc502b5f3255a660dae0f")
  :(steam?"1f698fa7f828adfad52eff9e5eabcdd6470923a05a4f827b74470ad2c4e86db1":"f335ed2308108a1df03be7212af18ab0529e30a466b6fb1241f82745a6fe9a4a");
 if(!Memory(code,sizeof(*code))||!Memory(code->m_Functions,sizeof(YYGMLFuncs)))return false;
 const auto text=code->GetName();auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));auto* entry=base+rva;MEMORY_BASIC_INFORMATION m{};
 if(!base||!Memory(text,std::strlen(name)+1)||std::strcmp(text,name)||reinterpret_cast<void*>(code->m_Functions->m_CodeFunction)!=entry||!Memory(entry,size)
   ||!VirtualQuery(entry,&m,sizeof(m))||m.Type!=MEM_IMAGE||m.AllocationBase!=base)return false;
 std::string bytes(reinterpret_cast<char*>(entry),size);
 if(which==ReconstructionEvent::Step){
  constexpr std::array<unsigned char,2> city{0x75,0x52},cityOwned{0xeb,0x52};
  constexpr std::array<unsigned char,6> speed{0x0f,0x85,0x9e,0x02,0,0},speedOwned{0xe9,0x29,0x05,0,0,0x90};
  const auto matches=[&](std::size_t at,const auto& value){return !std::memcmp(bytes.data()+at,value.data(),value.size());};
  if((!matches(0x298f,city)&&!matches(0x298f,cityOwned))||(!matches(0x180f,speed)&&!matches(0x180f,speedOwned)))return false;
  std::memcpy(bytes.data()+0x298f,city.data(),city.size());std::memcpy(bytes.data()+0x180f,speed.data(),speed.size());
 }
 std::array<unsigned char,32> hash{};if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(bytes.data()),static_cast<ULONG>(bytes.size()),hash.data(),32)<0)return false;
 constexpr char hex[]="0123456789abcdef";for(unsigned i=0;i<32;++i)if(expected[2*i]!=hex[hash[i]>>4]||expected[2*i+1]!=hex[hash[i]&15])return false;return true;
}
}
bool detail::NativeReconstructionBoundary(CCode* code,bool steam,ReconstructionEvent which){return ReconstructionBoundary(code,steam,which);}
struct NativeClientRejoin::Impl {
 YYTKInterface* engine;bool steam; mpprofile::NativeMultiplayerProfile* profile;game::NativeSessionBridge* session;Callbacks callbacks;
 DWORD thread=0;Phase phase=Phase::Idle;const char* stage="idle";unsigned slot=0;std::uint64_t pending=0;bool loadConsumed=false,afterSaveLoad=false,startupActive=false;std::optional<std::int64_t> controller,startupId,titleId;
 std::optional<clientcharacter::JoinWorld> owner;std::optional<clientcustody::Registration> registration;std::optional<creation::Record> local;std::string path;std::optional<clientcharacter::LocalCharacter> character;
 bool traded=false,loadOriginalReturned=false,loadScriptReturned=false;std::uint64_t loadLease=0;
 detail::Reconstruction reconstruction;CInstance* reconstructionSelf=nullptr;CCode* reconstructionCode=nullptr;CCode* reconstructionChildCode=nullptr;CInstance* reconstructionAlarmSelf=nullptr;CCode* reconstructionAlarmCode=nullptr;
 std::unique_ptr<clientcheckpointstore::Store> checkpointStore;
 std::optional<clientcheckpointstore::Record> checkpoint;
 std::optional<clientwallet::OwnerNativeSave> ownerNativeSave;
 std::optional<clientcheckpointstore::History> checkpointHistory;
 clientreconcile::JournalInventory inventory;
 std::optional<stockinterruption::Plan> interruptedOrder;std::uint64_t cancelRequest=0,cancelStarted=0;
 std::optional<nativecheckpointreconcile::PendingAcceptance> acceptedReplay;bool repairSaved=false;
 std::unique_ptr<clientwallet::NativeClientTradeWallet> repairWallet;custody::Digest replayLoadedFingerprint{};
 enum class RepairStage {Reserve,Resolve,Save};RepairStage repairStage=RepairStage::Reserve;std::optional<custody::Key> repairGeneration;
 std::unique_ptr<nativecheckpointreconcile::NativeCheckpointReconcile> reconciliation;
 std::unique_ptr<clientcheckpointload::NativeClientCheckpointLoad> loaded;
 std::optional<clientcheckpointload::Result> postWarmup;
 std::optional<clientwallet::ResumeEpoch> resumedEpoch;
 std::vector<custody::SplitReceipt> pendingTransfers;
 std::vector<ownerrelease::Record> ownerReleases;
 std::optional<ownerrelease::Record> releasing;
 std::optional<ownerrelease::Reduction> reduction;
 std::optional<clientcustody::Status> reductionStatus;
 enum class ReleaseStage {None,Quote,AwaitQuote,Execute,AwaitExecute,Recover,AwaitRecover};
 ReleaseStage releaseStage=ReleaseStage::None;std::uint64_t releaseRequest=0,releaseStarted=0,releaseNextAttempt=0;
 void At(const char* label){stage=label;}void State(Phase next){if(phase==next)return;phase=next;if(callbacks.log)callbacks.log(std::string("native_client_rejoin phase=")+Name(next)+" whole_actor_ready=0");}
 void Reject()noexcept{
  phase=Phase::Failed;reconstruction.failed=true;character.reset();resumedEpoch.reset();if(loaded)loaded->OriginalAborted();
  try{
   if(waitDays&&callbacks.replayStatus)callbacks.replayStatus("Sync failed - reload");
   waitDays=0;
   if(callbacks.log)callbacks.log(std::string("native_client_rejoin rejected stage=")+stage+" whole_actor_ready=0");
  }catch(...){}
 }
 bool Thread()const{return engine&&thread&&GetCurrentThreadId()==thread;}
 std::optional<clientcharacter::JoinWorld> Joined()const{if(!Thread()||!callbacks.joinedWorld)return {};const auto value=callbacks.joinedWorld();const auto source=session->GetJoinBootstrap();return value&&source&&Same(*value,*source)?value:std::nullopt;}
 std::filesystem::path JournalRoot()const{Need(owner.has_value());const auto root=clientjournal::RootForIncarnation(callbacks.tradeJournalRoot,owner->authority.incarnation);Need(root.has_value());return *root;}
 bool Affinity()const{const auto j=Joined();return owner&&j&&j->authority==owner->authority;}
 RValue Global(const char* name){Need(Flag(engine->CallBuiltin("variable_global_exists",{RValue(name)})));return engine->CallBuiltin("variable_global_get",{RValue(name)});}
 RValue Member(const RValue& self,const char* name){Need(Flag(engine->CallBuiltin("variable_instance_exists",{self,RValue(name)})));return engine->CallBuiltin("variable_instance_get",{self,RValue(name)});}
 std::string Text(const RValue& v){Need(v.m_Kind==VALUE_STRING);const auto s=v.ToString();Need(s.size()<=240&&s.find('\0')==s.npos);return s;}
 std::uint64_t Count(const char* asset){return UInt(engine->CallBuiltin("instance_number",{engine->CallBuiltin("asset_get_index",{RValue(asset)})}));}
 std::optional<RValue> Control(std::int64_t* id=nullptr){
  At("control_asset_lookup");const auto type=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
  At("control_instance_count");const auto count=UInt(engine->CallBuiltin("instance_number",{type}));Need(count<=1);if(!count)return {};
  At("control_found_exists");const auto self=engine->CallBuiltin("instance_find",{type,RValue(0)});Need(Flag(engine->CallBuiltin("instance_exists",{self})));
  At("control_object_and_identity_fields");const auto actual=Member(self,"object_index"),identity=Member(self,"id");
  At("control_object_and_identity_types");Need(actual.ToInt64()==type.ToInt64()&&(actual.m_Kind==VALUE_REF||Numeric(actual))&&(identity.m_Kind==VALUE_REF||Numeric(identity)));
  At("control_identity_range");const auto number=identity.ToInt64();Need(number>=0&&number<=INT32_MAX);if(id)*id=number;return self;
 }
 RValue ReconstructionCurrent(CInstance* self){
  At("reconstruction_owner");Need(Thread()&&phase==Phase::Loading&&loadConsumed&&owner&&local&&controller&&Affinity());
  At("reconstruction_premirror_witness");Need(callbacks.nativeBuildApproved&&callbacks.nativeBuildApproved()
   &&callbacks.noGuestFrameApplied&&callbacks.noGuestFrameApplied());
  At("reconstruction_profile_binding");Need(profile->AllowsNativeLoad({owner->authority.remoteWorld,owner->authority.player},slot,owner->authority.incarnation)
   &&detail::EligibleTicket(*local,slot,*owner)&&detail::SafeNativePath(path)&&Text(Global("current_save_slot"))==local->context.slotKey);
  At("reconstruction_control_binding");std::int64_t actual=-1;const auto control=Control(&actual);
  At("reconstruction_control_matches");Need(control&&actual==*controller&&self&&Memory(self,sizeof(CInstance)));RValue id;
  At("reconstruction_callback_id_read");Need(AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,id)));
  At("reconstruction_callback_id_matches");Need((Numeric(id)||id.m_Kind==VALUE_REF)&&id.ToInt64()==actual);return *control;
 }
 bool ReconstructionNativeComplete(const RValue& self){return Ready(self)&&Number(Member(self,"startgame2"))==0&&Number(Member(self,"newday"))==0;}
 RValue Call(Pin pin,const std::vector<RValue>& args,CInstance* actualSelf=nullptr){At("native_script_pin");void* raw=nullptr;const auto name="gml_Script_"+std::string(pin.name);Need(AurieSuccess(engine->GetNamedRoutinePointer(name.c_str(),&raw))&&Memory(raw,sizeof(CScript)));const auto* script=static_cast<CScript*>(raw);Need(ScriptName(script->m_Name,pin.name)&&Memory(script->m_Functions,sizeof(YYGMLFuncs))&&ScriptName(script->m_Functions->m_Name,pin.name));auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));auto* body=reinterpret_cast<unsigned char*>(script->m_Functions->m_ScriptFunction);MEMORY_BASIC_INFORMATION memory{};Need(base&&body==base+(steam?pin.steam:pin.gog)&&Memory(body,pin.size)&&VirtualQuery(body,&memory,sizeof(memory))&&memory.Type==MEM_IMAGE&&memory.AllocationBase==base);const auto access=memory.Protect&255;Need(access==PAGE_EXECUTE_READ||access==PAGE_EXECUTE_READWRITE||access==PAGE_EXECUTE_WRITECOPY);
  std::array<unsigned char,32> hash{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,body,pin.size,hash.data(),32)>=0);const auto* expected=steam?pin.sh:pin.gh;constexpr char h[]="0123456789abcdef";for(std::size_t i=0;i<hash.size();++i)Need(expected[i*2]==h[hash[i]>>4]&&expected[i*2+1]==h[hash[i]&15]);CInstance* receiver=actualSelf;if(!receiver)Need(AurieSuccess(engine->GetGlobalInstance(&receiver))&&receiver);At(pin.name);RValue result;Need(AurieSuccess(engine->CallGameScriptEx(result,name.c_str(),receiver,receiver,args)));return result;
 }
 RValue ClickTarget(const RValue& row){
  // Pinned native helper requires arg0 to be an ARRAY of exactly one row.
  At("catalog_selected_row_array");auto selected=engine->CallBuiltin("array_create",{RValue(1),RValue(0.0)});std::size_t selectedSize=0;RValue* selectedRow=nullptr;Need(selected.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(selected,selectedSize))&&selectedSize==1&&AurieSuccess(engine->GetArrayEntry(selected,0,selectedRow))&&selectedRow);*selectedRow=row;
  return Call(Target,{selected});
 }
 void Catalog(){At("profile_slot_affinity");const auto& a=owner->authority;Need(profile->AllowsNativeLoad({a.remoteWorld,a.player},slot,a.incarnation));if(!traded&&!callbacks.tradedCheckpointResumeEnabled)Need(detail::NoTradeJournals(JournalRoot()));creation::CreationStore journal(callbacks.creationJournalRoot);
  auto saved=journal.LookupSlot("saveslot_"+std::to_string(slot));
  Need(saved.code==creation::Code::Committed&&saved.record&&detail::RecoverTicket(*saved.record,slot,*owner,profile->NativeGameRoot()));
  local=saved.record;
  At("catalog_native_selection");const auto db=Call(Get,{});RValue row;
  const auto nativeSelection=callbacks.selectedNativeLoad?callbacks.selectedNativeLoad():std::nullopt;
  if(nativeSelection)Need(nativeSelection->slot==slot);
  const auto selection=traded&&callbacks.selectedCheckpoint?callbacks.selectedCheckpoint():std::nullopt;
  // Join has no explicit row. An autosave can reach the game's catalog
  // before its transaction checkpoint commits. Resume the active committed
  // generation in that case, never promote the unconfirmed row or move the
  // recovery head. Explicit Load Game choices still require an exact match.
  const bool resumeHead=traded&&!nativeSelection&&!selection;
  auto requiredReceipt=selection;
  if(selection||resumeHead){
   At(resumeHead?"catalog_committed_checkpoint":"catalog_explicit_checkpoint_receipt");
   checkpointStore=std::make_unique<clientcheckpointstore::Store>(profile->NativeGameRoot().parent_path().parent_path()/"client-checkpoints",profile->NativeGameRoot());
   const auto selected=resumeHead?checkpointStore->LookupResourceHead(a.remoteWorld,a.player,a.incarnation):checkpointStore->LookupReceipt(*selection);
   Need(selected.code==clientcheckpointstore::Code::Stored&&selected.record);
   if(resumeHead)requiredReceipt=selected.record->receiptId;
   const auto& expected=selected.record->observation.pendingRow;Need(expected.slot==local->context.slotKey);
   auto rows=Call(GetAll,{db,RValue(local->context.slotKey)});std::size_t count=0;Need(rows.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(rows,count))&&count<=4096);
   unsigned matches=0;for(std::size_t i=0;i<count;++i){RValue* candidate=nullptr;Need(AurieSuccess(engine->GetArrayEntry(rows,i,candidate))&&candidate&&candidate->m_Kind==VALUE_OBJECT&&Flag(engine->CallBuiltin("is_struct",{*candidate})));
    const auto value=[&](const char* name){Need(Flag(engine->CallBuiltin("variable_struct_exists",{*candidate,RValue(name)})));return engine->CallBuiltin("variable_struct_get",{*candidate,RValue(name)});};
    if(Text(value("save_type"))==expected.prefix&&UInt(value("ring_idx"))==expected.index&&UInt(value("seq"))==expected.sequence
     &&Text(value("filepath"))+".save"==expected.relativeMainPath&&!Flag(value("missing"))){row=*candidate;++matches;}
   }
   Need(matches==1); // Reject stale/ambiguous selection; never choose another row.
  }else if(nativeSelection){
   At("catalog_explicit_native_row");auto rows=Call(GetAll,{db,RValue(local->context.slotKey)});std::size_t count=0;Need(rows.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(rows,count))&&count<=4096);unsigned matches=0;
   for(std::size_t i=0;i<count;++i){RValue* candidate=nullptr;Need(AurieSuccess(engine->GetArrayEntry(rows,i,candidate))&&candidate&&candidate->m_Kind==VALUE_OBJECT&&Flag(engine->CallBuiltin("is_struct",{*candidate})));const auto value=[&](const char* name){Need(Flag(engine->CallBuiltin("variable_struct_exists",{*candidate,RValue(name)})));return engine->CallBuiltin("variable_struct_get",{*candidate,RValue(name)});};
    if(!Flag(value("missing"))&&Text(value("save_type"))==nativeSelection->prefix&&UInt(value("ring_idx"))==nativeSelection->index&&UInt(value("seq"))==nativeSelection->sequence&&Text(value("filepath"))==nativeSelection->path){row=*candidate;++matches;}}
   Need(matches==1); // Exact local intent; never substitute latest/another row.
  }else row=Call(Latest,{db,RValue(local->context.slotKey)});
  Need(row.m_Kind==VALUE_OBJECT&&Flag(engine->CallBuiltin("is_struct",{row})));
  const auto field=[&](const char* n){Need(Flag(engine->CallBuiltin("variable_struct_exists",{row,RValue(n)})));return engine->CallBuiltin("variable_struct_get",{row,RValue(n)});};
  At("catalog_missing");Need(!Flag(field("missing")));const auto prefix=Text(field("save_type"));Need(prefix=="auto"||prefix=="manual"||prefix=="quick");const auto index=UInt(field("ring_idx"));const auto sequence=UInt(field("seq"));
  if(nativeSelection){At("catalog_native_intent_still_exact");Need(nativeSelection->prefix==prefix&&nativeSelection->index==index&&nativeSelection->sequence==sequence&&nativeSelection->path==Text(field("filepath")));}
  // The native click helper accepts the selected-row ARRAY (exactly one row),
  // not the row STRUCT returned by latest_info. Its result is filepath unchanged.
  const auto actual=ClickTarget(row);At("catalog_target_text");path=Text(actual);At("catalog_target_path_grammar");Need(detail::SafeNativePath(path));
  const auto generated=Call(Filepath,{RValue(local->context.slotKey),RValue(prefix),RValue(static_cast<double>(index))});At("catalog_generated_text");const auto generatedPath=Text(generated);At("catalog_row_filepath_text");const auto rowPath=Text(field("filepath"));
  At("catalog_target_generated_equal");Need(path==generatedPath);At("catalog_target_row_equal");Need(path==rowPath);At("catalog_native_file_preflight");Need(detail::NativeFilePreflight(profile->NativeGameRoot(),path));
  // New characters can have a real checkpoint before their first trade. Use
  // that exact catalog generation's resume epoch rather than rebinding a new
  // empty wallet on every connection. Older unobserved saves keep their
  // existing no-trade path; a corrupt/conflicting record is never a fallback.
  if(!traded&&callbacks.tradedCheckpointResumeEnabled){
   const auto metadata=profile->NativeGameRoot().parent_path().parent_path()/"client-checkpoints";
   if(std::filesystem::exists(metadata/"client-checkpoint.sqlite3")){
    checkpointStore=std::make_unique<clientcheckpointstore::Store>(metadata,profile->NativeGameRoot());
    const auto found=checkpointStore->LookupNativeRow(a.remoteWorld,a.player,a.incarnation,{local->context.slotKey,prefix,path+".save",index,sequence});
    Need(found.code==clientcheckpointstore::Code::Stored||found.code==clientcheckpointstore::Code::Missing);
    traded=found.code==clientcheckpointstore::Code::Stored;
   }
  }
  if(traded){
   At("checkpoint_exact_native_row");checkpointStore=std::make_unique<clientcheckpointstore::Store>(profile->NativeGameRoot().parent_path().parent_path()/"client-checkpoints",profile->NativeGameRoot());
   const worldwitness::IndexRow selected{local->context.slotKey,prefix,path+".save",index,sequence};
   const auto found=checkpointStore->LookupNativeRow(a.remoteWorld,a.player,a.incarnation,selected);
   if(found.code==clientcheckpointstore::Code::Missing&&nativeSelection&&!selection){
    At("owner_native_save_resource_ancestry");const auto head=checkpointStore->LookupResourceHead(a.remoteWorld,a.player,a.incarnation);Need(head.code==clientcheckpointstore::Code::Stored&&head.record);checkpoint=head.record;
    At("owner_native_save_generation");const auto bytes=detail::ReadNativeFileGeneration(profile->NativeGameRoot(),path);Need(bytes.has_value());
    ownerNativeSave=clientwallet::OwnerNativeSave{selected,bytes->byteCount,bytes->sha256};Need(clientwallet::ValidOwnerNativeSave(*ownerNativeSave,checkpoint->observation.pendingRow));
   }else{Need(found.code==clientcheckpointstore::Code::Stored&&found.record);if(requiredReceipt)Need(found.record->receiptId==*requiredReceipt);checkpoint=found.record;}
   At("checkpoint_selected_native_generation");Need(GenerationMatches());
   At("checkpoint_all_journal_inventory");inventory=clientreconcile::CopyJournalInventory(JournalRoot());Need(inventory.code==clientreconcile::InventoryCode::Copied);
   At("checkpoint_current_native_save");auto parentStatus=checkpointStore->CheckResumeParent(checkpoint->receiptId);
   if(!ownerNativeSave&&parentStatus==clientcheckpointstore::Code::Conflict&&(nativeSelection||selection)){
    // This is the exact pinned native row selected locally above, never a
    // packet/path override or automatic fallback. Personal results belong to
    // this owner; shared actions still require the unchanged complete frontier
    // and the ordinary authenticated host reconciliation/load/readback gates.
    At("checkpoint_explicit_resume_unchanged_frontier");
    parentStatus=checkpointStore->SelectExplicitResumeParent(checkpoint->receiptId,inventory.fingerprints);
    if(parentStatus==clientcheckpointstore::Code::Stored&&callbacks.log)
     callbacks.log("native_client_rejoin explicit_resume_parent_selected=1 later_saves_preserved=1 trade_frontier_unchanged=1");
   }
   if(parentStatus==clientcheckpointstore::Code::Conflict)At("checkpoint_superseded_native_save");
   Need(parentStatus==clientcheckpointstore::Code::Stored);
   if(resumeHead&&callbacks.log)callbacks.log("native_client_rejoin committed_checkpoint_selected=1 explicit_selection=0");
   At("checkpoint_immutable_ancestry");const auto ancestry=checkpointStore->ResolveHistory(checkpoint->receiptId);
   Need(ancestry.code==clientcheckpointstore::Code::Stored&&ancestry.history&&!ancestry.history->records.empty()
    &&ancestry.history->records.back().receiptId==checkpoint->receiptId&&ancestry.history->records.back().fingerprint==checkpoint->fingerprint);
   checkpointHistory=ancestry.history;
   At("checkpoint_interrupted_order_preflight");
   const auto archive=profile->NativeGameRoot().parent_path().parent_path()/"trade-cancelled";
   const auto plan=stockinterruption::Inspect(JournalRoot(),archive,stockinterruption::Reference(*checkpoint),inventory,checkpointHistory->journals);
   Need(plan.code==stockinterruption::Code::NoPending||plan.code==stockinterruption::Code::Prepared||plan.code==stockinterruption::Code::Resolution||plan.code==stockinterruption::Code::Replay);
   if(ownerNativeSave){At("owner_native_save_unchanged_journal_frontier");Need(plan.code==stockinterruption::Code::NoPending&&inventory.fingerprints==checkpointHistory->journals);
    if(callbacks.log)callbacks.log("native_client_rejoin owner_selected_native_source=1 historical_resource_parent_only=1 failed_checkpoint_success_fabricated=0");}
   if(plan.code!=stockinterruption::Code::NoPending){interruptedOrder=plan;cancelStarted=GetTickCount64();}
  }
  if(!traded)Need(detail::NoTradeJournals(JournalRoot()));
 }
 bool GenerationMatches(){if(ownerNativeSave)return ownerNativeSave->row.relativeMainPath==path+".save"&&detail::NativeFileGenerationMatches(profile->NativeGameRoot(),path,ownerNativeSave->byteCount,ownerNativeSave->sha256);return checkpoint&&checkpoint->observation.pendingRow.relativeMainPath==path+".save"
  &&detail::NativeFileGenerationMatches(profile->NativeGameRoot(),path,checkpoint->observation.files.main.byteCount,checkpoint->observation.files.main.expectedSha256);}
 bool InventoryMatches(){const auto actual=clientreconcile::CopyJournalInventory(JournalRoot());return actual.code==clientreconcile::InventoryCode::Copied&&actual.fingerprints==inventory.fingerprints;}
 void LogFinancialDifferences(const clientcheckpointload::Result& result,const char* seam){
  if(!callbacks.log||!result.observed||!checkpoint||ownerNativeSave)return;
  for(const auto& mismatch:result.mismatches){
   if(mismatch.field>=checkpoint->observation.privateReadback.fields.size()||mismatch.field>=result.observed->fields.size())continue;
   const auto& before=checkpoint->observation.privateReadback.fields[mismatch.field];const auto& after=result.observed->fields[mismatch.field];
   std::string line=std::string("native_client_rejoin financial_mismatch seam=")+seam+" field="+before.name+" index="+std::to_string(mismatch.index)+" difference="+std::to_string(static_cast<unsigned>(mismatch.difference));
   if(mismatch.index<before.values.size()&&mismatch.index<after.values.size()){
    const auto& a=before.values[mismatch.index];const auto& b=after.values[mismatch.index];
    line+=" stored_kind="+std::to_string(a.kind)+" actual_kind="+std::to_string(b.kind)
     +" stored_value="+std::to_string(std::bit_cast<double>(a.bits))+" actual_value="+std::to_string(std::bit_cast<double>(b.bits))
     +" stored_bits="+std::to_string(a.bits)+" actual_bits="+std::to_string(b.bits);
   }
   callbacks.log(line); // Bounded financial allowlist in local opt-in diagnostics.
  }
 }
 bool AllowTradedNativeLoad(std::string_view actual){try{
  if(!Thread()||phase!=Phase::Loading||loadConsumed||!Affinity()||!local||actual!=path)return false;
  At("checkpoint_load_generation_and_inventory");Need(loaded&&GenerationMatches()&&InventoryMatches()&&Text(Global("current_save_slot"))==local->context.slotKey);
  std::int64_t id=-1;Need(Control(&id).has_value());
  Need(loaded->ObserveNativeLoad(loadLease,steam?0x9827a0u:0x9830c0u,actual,id)==clientcheckpointload::Code::LoadBound);
  controller=id;loadConsumed=true;return true;
 }catch(...){Reject();return false;}}
 void ObserveTradedAfterSaveLoad(std::int64_t actual){try{
  if(!Thread()||phase!=Phase::Loading)return;At("checkpoint_immediate_restored_finance");
  Need(loaded&&loadConsumed&&controller&&*controller==actual&&Affinity()&&GenerationMatches());
  const auto result=loaded->AfterOriginalAfterSaveLoadReturned(loadLease,actual);
  if(callbacks.log)callbacks.log(std::string("native_client_rejoin immediate_finance code=")+clientcheckpointload::Name(result.code)
   +" compared_fields="+std::to_string(result.comparedFields)+" mismatched_fields="+std::to_string(result.mismatchedFields)+" native_save_correspondence=0");
  LogFinancialDifferences(result,"immediate");
  Need(result.code==(ownerNativeSave?clientcheckpointload::Code::OwnerNativeRestored:clientcheckpointload::Code::RestoredFinancialMatched));afterSaveLoad=true;
 }catch(...){Reject();}}
 custody::Context ReleaseContext()const{Need(owner.has_value());const auto& a=owner->authority;return {a.remoteWorld,a.session,a.player};}
 void BindReleaseRecord(const ownerrelease::Record& r){Need(checkpointHistory&&ownerrelease::Valid(r)&&r.quote.context==ReleaseContext()&&r.quote.incarnation==owner->authority.incarnation);
  const auto matches=[&](const auto& row){return clientreconcile::OwnerReleaseWitnessMatches(*checkpointHistory,row,r);};
  if(std::any_of(checkpointHistory->records.begin(),checkpointHistory->records.end(),matches)||std::any_of(checkpointHistory->releaseWitnesses.begin(),checkpointHistory->releaseWitnesses.end(),matches))return;
  Need(checkpointStore&&checkpointHistory->releaseWitnesses.size()<128);const auto lookup=checkpointStore->LookupReceipt(r.checkpoint);
  Need(lookup.code==clientcheckpointstore::Code::Stored&&lookup.record&&matches(*lookup.record));checkpointHistory->releaseWitnesses.push_back(*lookup.record);
 }
 void StartReconciliation(){Need(checkpoint&&checkpointHistory&&owner);const auto records=ownerrelease::Read(ownerrelease::Root(JournalRoot()),ReleaseContext());Need(records.has_value());ownerReleases=*records;reconciliation.reset();
  for(const auto& r:ownerReleases){BindReleaseRecord(r);if(!r.receipt){Need(phase==Phase::Reconciling||phase==Phase::WaitingWorld||phase==Phase::VerifyingRepair);releasing=r;releaseStage=ReleaseStage::Recover;releaseStarted=GetTickCount64();releaseRequest=0;return;}}
  nativecheckpointreconcile::Callbacks c;c.joinedWorld=callbacks.joinedWorld;c.authenticatedWorldSnapshot=callbacks.checkpointWorld;
  reconciliation=std::make_unique<nativecheckpointreconcile::NativeCheckpointReconcile>(*session,std::move(c));Need(reconciliation->BindEngineThread(thread));
  Need(reconciliation->ArmHistory(*checkpointHistory,inventory,ownerReleases,repairSaved?std::nullopt:acceptedReplay)==nativecheckpointreconcile::Code::Armed);
 }
 void TickOwnerRelease(){At("owner_allocation_release");Need((phase==Phase::Reconciling||phase==Phase::VerifyingRepair)&&checkpoint&&owner&&Affinity()&&GenerationMatches()&&InventoryMatches()&&checkpointStore&&checkpointStore->CheckResumeParent(checkpoint->receiptId)==clientcheckpointstore::Code::Stored);
  const auto now=GetTickCount64();Need(now>=releaseStarted&&now-releaseStarted<180000);if(now<releaseNextAttempt)return;
  const auto finish=[&](){releasing.reset();reduction.reset();reductionStatus.reset();releaseStage=ReleaseStage::None;releaseRequest=0;releaseNextAttempt=now+500;StartReconciliation();};
  if(releaseRequest){const auto response=session->TakeNativeActionResultFor(releaseRequest);if(!response)return;releaseRequest=0;Need(Same(*owner,response->source));
   if(response->delivery!=game::NativeActionDelivery::Receipt){if(releasing)releaseStage=ReleaseStage::Recover;else{finish();return;}releaseNextAttempt=now+500;return;}
   if(releaseStage==ReleaseStage::AwaitQuote){Need(reduction&&reductionStatus);const auto q=clientcustody::ReadQuote(response->json,ReleaseContext());
    if(!q){const auto error=clientcustody::ReadError(response->json);Need(error&&(*error=="market_closed"||*error=="custody_stale_quote_request"||*error=="custody_world_not_ready"));finish();return;}
    const auto& p=*reduction;Need(q->incarnation==owner->authority.incarnation&&q->issuer==p.issuer&&q->generation==p.generation&&q->side==custody::Side::Sell&&q->quantity==p.before-p.after&&q->playerRevision==reductionStatus->revisions.playerRevision&&q->marketRevision==reductionStatus->revisions.marketRevision);
    ownerrelease::Record r;r.checkpoint=checkpoint->receiptId;r.checkpointFingerprint=checkpoint->fingerprint;r.slot=p.slot;r.before=p.before;r.after=p.after;r.quote=*q;BindReleaseRecord(r);
    Need(ownerrelease::Write(ownerrelease::Root(JournalRoot()),r));releasing=std::move(r);releaseStage=ReleaseStage::Execute;
   }else{Need(releasing&&(releaseStage==ReleaseStage::AwaitExecute||releaseStage==ReleaseStage::AwaitRecover));const auto receipt=clientcustody::ReadReceipt(response->json,releasing->quote);
    if(!receipt){const auto error=clientcustody::ReadError(response->json);Need(releaseStage==ReleaseStage::AwaitRecover&&error&&*error=="custody_receipt_missing");releaseStage=ReleaseStage::Execute;}
    else{releasing->receipt=*receipt;Need(ownerrelease::Valid(*releasing)&&ownerrelease::Write(ownerrelease::Root(JournalRoot()),*releasing));if(callbacks.log)callbacks.log(std::string("native_owner_allocation_release committed=")+(receipt->custodyCommitted?"1":"0")+" quantity="+std::to_string(releasing->quote.quantity)+" native_financial_writes=0 native_day_replayed=0");finish();return;}
   }
  }
  if(releaseStage==ReleaseStage::Quote){Need(reduction&&reductionStatus);const auto view=callbacks.checkpointWorld?callbacks.checkpointWorld():std::nullopt;Need(view&&Same(*owner,view->source));if(view->world.clock.marketClosed)return;
   const auto& p=*reduction;Need(p.slot<view->world.companies.size());const auto& issuer=view->world.companies[p.slot];Need(issuer.generation==p.generation&&issuer.liquidation!=1&&!issuer.name.empty()&&gameplay::FreshWorldIssuer(view->world.world,p.slot,p.generation)==p.issuer);
   const auto request=clientcustody::QuoteRequest(p.issuer,custody::Side::Sell,p.before-p.after,owner->authority.incarnation,reductionStatus->revisions.playerRevision,reductionStatus->revisions.marketRevision);const auto id=session->SubmitNativeAction(request);if(id){releaseRequest=*id;releaseStage=ReleaseStage::AwaitQuote;}
  }else if(releaseStage==ReleaseStage::Execute||releaseStage==ReleaseStage::Recover){Need(releasing.has_value());const bool recover=releaseStage==ReleaseStage::Recover;const auto request=recover?clientcustody::RecoverRequest(releasing->quote):clientcustody::ExecuteRequest(releasing->quote);const auto id=session->SubmitNativeAction(request);if(id){releaseRequest=*id;releaseStage=recover?ReleaseStage::AwaitRecover:ReleaseStage::AwaitExecute;}}
 }
 bool ReconciliationDone(){Need(static_cast<bool>(reconciliation));reconciliation->Tick();const auto evidence=reconciliation->Evidence();
  if(evidence.phase==nativecheckpointreconcile::Phase::Failed){
   if(evidence.code==nativecheckpointreconcile::Code::ReconcileMismatch&&evidence.comparison.code==clientreconcile::Code::OwnerDecreaseRequired){Need((phase==Phase::Reconciling||phase==Phase::VerifyingRepair)&&evidence.currentStatus&&evidence.comparison.localJournalHistoryMatched&&evidence.comparison.hostReceiptsMatched&&evidence.comparison.currentCustodyMatched&&!evidence.comparison.ownerReductions.empty()&&evidence.comparison.ownerReductions.size()<=30&&ownerReleases.size()<128);
    reduction=evidence.comparison.ownerReductions.front();reductionStatus=evidence.currentStatus;releaseStage=ReleaseStage::Quote;releaseStarted=GetTickCount64();releaseRequest=0;return false;}
   if(callbacks.log)callbacks.log(std::string("native_client_rejoin reconcile_failed code=")+nativecheckpointreconcile::Name(evidence.code)
    +" comparison="+(evidence.code==nativecheckpointreconcile::Code::ReconcileMismatch?clientreconcile::Name(evidence.comparison.code):"not_run")
    +" journals_matched="+std::to_string(evidence.comparison.localJournalHistoryMatched)
    +" receipts_matched="+std::to_string(evidence.comparison.hostReceiptsMatched)
    +" custody_matched="+std::to_string(evidence.comparison.currentCustodyMatched)
    +" issuers_matched="+std::to_string(evidence.comparison.heldIssuerBindingsMatched));
   At(evidence.stage);throw 1;
  }
  return evidence.phase==nativecheckpointreconcile::Phase::Matched&&evidence.code==nativecheckpointreconcile::Code::Matched;
 }
 void PrepareCanonicalLoad(){Need(checkpoint&&local);At("checkpoint_native_expected");
  Need(callbacks.nativeBuildApproved&&callbacks.nativeBuildApproved());
  if(ownerNativeSave){
   At("owner_native_save_reconciled_resource_source");const auto evidence=reconciliation->Evidence();Need(evidence.code==nativecheckpointreconcile::Code::Matched&&!acceptedReplay);
   do{Need(BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&loadLease),sizeof(loadLease),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0);loadLease&=hostopening::MaxExactId;}while(!loadLease);
   clientcheckpointload::Callbacks c;c.joinedWorld=callbacks.joinedWorld;loaded=std::make_unique<clientcheckpointload::NativeClientCheckpointLoad>(engine,steam,std::move(c));Need(loaded->BindEngineThread(thread));
   Need(GenerationMatches()&&InventoryMatches()&&loaded->ArmOwnerNative(checkpoint->observation,*ownerNativeSave,*local,slot,loadLease,path)==clientcheckpointload::Code::Armed);return;
  }
  clientcheckpointcanonical::NativeClientCheckpointCanonical canonical(engine,steam,{callbacks.nativeBuildApproved});
  Need(canonical.BindEngineThread(thread));const auto expected=canonical.PrepareExpected(checkpoint->observation);Need(expected.code==clientcheckpointcanonical::Code::PreparedSerializedSubset);
  At("checkpoint_native_restored_expected");
  clientcheckpointrestored::NativeClientCheckpointRestored restored(engine,steam,{callbacks.nativeBuildApproved});
  Need(restored.BindEngineThread(thread));const auto nativeRestored=restored.PrepareExpected(checkpoint->observation,expected);
  if(callbacks.log)callbacks.log(std::string("native_client_rejoin restored_expected code=")+clientcheckpointrestored::Name(nativeRestored.code)
   +" compared_slots="+std::to_string(nativeRestored.comparedSlots)+" healed_slots="+std::to_string(nativeRestored.healedSlots)
   +" changed_slots="+std::to_string(nativeRestored.changedSlots)+" native_save_correspondence=0");
  Need(nativeRestored.code==clientcheckpointrestored::Code::PreparedRestoredSubset);
  do{Need(BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&loadLease),sizeof(loadLease),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0);loadLease&=hostopening::MaxExactId;}while(!loadLease);
  clientcheckpointload::Callbacks c;c.joinedWorld=callbacks.joinedWorld;
  loaded=std::make_unique<clientcheckpointload::NativeClientCheckpointLoad>(engine,steam,std::move(c));Need(loaded->BindEngineThread(thread));
  At("checkpoint_arm_restored");
  const auto armed=loaded->ArmRestored(checkpoint->observation,nativeRestored,*local,slot,loadLease,path);
  if(armed!=clientcheckpointload::Code::Armed&&callbacks.log)
   callbacks.log(std::string("native_client_rejoin arm_failed code=")+clientcheckpointload::Name(armed));
  Need(armed==clientcheckpointload::Code::Armed);
 }
 void LaunchLoad(){At("load_start_affinity");Need(Affinity());At("load_start_local_ticket");Need(local.has_value());At("load_start_control_absent");Need(!Control());At("load_start_startgame_absent");Need(Count("o_startgame")==0);At("load_start_menu_unique");Need(Count("o_pc_menu")==1);At("load_start_no_trade_journals");if(!traded)Need(detail::NoTradeJournals(JournalRoot()));else{Need(loaded&&GenerationMatches()&&InventoryMatches());}
  At("load_start_title_identity");const auto titleType=engine->CallBuiltin("asset_get_index",{RValue("o_pc_menu")});const auto title=engine->CallBuiltin("instance_find",{titleType,RValue(0)});const auto titleObject=Member(title,"object_index"),titleIdentity=Member(title,"id");Need((titleObject.m_Kind==VALUE_REF||Numeric(titleObject))&&titleObject.ToInt64()==titleType.ToInt64()&&(titleIdentity.m_Kind==VALUE_REF||Numeric(titleIdentity))&&titleIdentity.ToInt64()>=0&&titleIdentity.ToInt64()<=INT32_MAX);titleId=titleIdentity.ToInt64();
  // Native pc_menu.Step2 retires its exact Self before creating its startup
  // object. Its live Step2 also refreshes preset cash unconditionally;
  // retaining it across a load would overwrite the restored private wallet.
  // Destroy the validated original menu through its native cleanup, never
  // hide it or repair cash afterward. Catalog/row selection is already complete.
  RetireTitle();Need(Count("o_pc_menu")==0);
  // Original saveslots->loadstart has no title startmode prerequisite. Native
  // control.Create initializes it to1; the actual global.load path chooses load.
  // Arm before original startup can enter controller.Create/loadgame. The
  // existing loadguard accepts only this exact original catalog path once.
  // loadstart ends instance_destroy() on its actual caller. The native Load
  // button belongs to o_saveslots; NEVER pass the global instance as that Self.
  At("load_start_saveslots_absent");Need(Count("o_saveslots")==0);const auto type=engine->CallBuiltin("asset_get_index",{RValue("o_saveslots")});const auto picker=Call(Create,{RValue(0.0),RValue(0.0),type});At("load_start_saveslots_identity");Need(Count("o_saveslots")==1&&Flag(engine->CallBuiltin("instance_exists",{picker})));const auto actualType=Member(picker,"object_index"),id=Member(picker,"id");Need((actualType.m_Kind==VALUE_REF||Numeric(actualType))&&actualType.ToInt64()==type.ToInt64()&&(id.m_Kind==VALUE_REF||Numeric(id))&&id.ToInt64()>=0&&id.ToInt64()<=INT32_MAX);CInstance* receiver=nullptr;Need(AurieSuccess(engine->GetInstanceObject(static_cast<std::int32_t>(id.ToInt64()),receiver))&&receiver);Need(Member(RValue(receiver),"id").ToInt64()==id.ToInt64());
  // The cold loadguard owns the full pinned loadstart and checked trampoline.
  // Never accept an arbitrary patched body as the original script.
  Need(detail::SafeNativePath(path));
  // Give the mod-state fallback the same local catalog source as the load
  // lease. It never accepts a network path or depends on a restored global.
  engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_load_source"),RValue(path)});
  static_assert(Launch.size==0x40e);startupActive=true;State(Phase::Loading);At("owned_load_start_route");Need(callbacks.launchNativeLoad&&callbacks.launchNativeLoad(receiver,path,local->context.slotKey));At("native_loading");
 }
 void RetireTitle(){At("loaded_title_retirement");Need(titleId.has_value());const auto count=Count("o_pc_menu");if(!count)return;Need(count==1);const auto type=engine->CallBuiltin("asset_get_index",{RValue("o_pc_menu")});const auto title=engine->CallBuiltin("instance_find",{type,RValue(0)});const auto object=Member(title,"object_index"),id=Member(title,"id");Need((object.m_Kind==VALUE_REF||Numeric(object))&&object.ToInt64()==type.ToInt64()&&(id.m_Kind==VALUE_REF||Numeric(id))&&id.ToInt64()==*titleId);
  // Native menu transition destroys this instance and its owned DS_LISTs.
  // Supply the exact explicit instance: never no-argument global destruction.
  engine->CallBuiltin("instance_destroy",{title});Need(!Flag(engine->CallBuiltin("instance_exists",{title}))&&Count("o_pc_menu")==0);
 }
 bool Ready(const RValue& self){return UInt(Global("stonks_mp_native_world_ready"))==1&&UInt(Global("startmode"))==0&&Number(Member(self,"onlyload"))<0;}
 void EmptyPortfolio(){At("loaded_private_portfolio");for(const auto* name:{"company_ac","company_short","company_short_borrowed","company_pending_shares","company_pending_own"}){auto a=Global(name);std::size_t count=0;Need(a.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(a,count))&&count>=30&&count<=4096);for(std::size_t i=0;i<count;++i){RValue* cell=nullptr;Need(AurieSuccess(engine->GetArrayEntry(a,i,cell))&&cell&&Number(*cell)==0);}}}
 unsigned waitDays=0;
 double savedHostDay=0;
 bool Calendar(const RValue& self,const WorldView& host){At("native_calendar_warmup");const auto global=Global("mydata"),date=Member(self,"mydatetime");const auto a=Number(global),b=Number(date),timer=Number(Member(self,"timer"));Need(timer>=0&&timer<=100);std::array<std::uint64_t,3> parts{};unsigned i=0;for(const auto* getter:{"date_get_year","date_get_month","date_get_day"}){const auto x=UInt(engine->CallBuiltin(getter,{global})),y=UInt(engine->CallBuiltin(getter,{date}));Need(x==y);parts[i++]=x;}Need(parts[0]>=1&&parts[0]<=9999&&parts[1]>=1&&parts[1]<=12&&parts[2]>=1&&parts[2]<=31&&std::floor(a)==std::floor(b));
  const auto hostDate=host.snapshot.clock.nativeDate;Need(std::isfinite(hostDate)&&hostDate>0&&hostDate<=static_cast<double>(custody::Max));
  // A player's later autosave can survive a host restart from its preceding
  // coherent world cut. Keep the original reconstructed character fenced
  // until the authenticated host reaches that day. Never rewind finances,
  // rerun reconstruction, advance the host or reject an otherwise valid save.
  const auto& c=host.snapshot.clock;
  savedHostDay=clientworld::detail::HostSaveDay(hostDate,clientworld::detail::CivilDay(c.year,c.month,c.day),
      clientworld::detail::CivilDay(static_cast<unsigned>(parts[0]),static_cast<unsigned>(parts[1]),static_cast<unsigned>(parts[2])));
  if(savedHostDay>std::floor(hostDate)){
   const auto days=static_cast<unsigned>(savedHostDay-std::floor(hostDate));
   if(!waitDays&&callbacks.log)callbacks.log("native_client_rejoin waiting_host_calendar=1 saved_day="+std::to_string(savedHostDay)+" host_day="+std::to_string(std::floor(hostDate)));
   if(waitDays!=days&&callbacks.replayStatus)callbacks.replayStatus("Host "+std::to_string(days)+(days==1?" day behind":" days behind"));
   waitDays=days;
   return false;
  }
  if(waitDays){
   if(callbacks.log)callbacks.log("native_client_rejoin waiting_host_calendar=0");
   if(callbacks.replayStatus)callbacks.replayStatus({});
   waitDays=0;
  }
  return true;
 }
 void CommitResumedEpoch(){At("checkpoint_commit_epoch");Need(checkpoint&&checkpointStore&&postWarmup&&postWarmup->observed&&postWarmup->code==(ownerNativeSave?clientcheckpointload::Code::OwnerNativeWarmupMatched:clientcheckpointload::Code::PostWarmupMatched)&&owner&&local&&controller&&GenerationMatches()&&InventoryMatches());
  const auto proof=reconciliation->Evidence();Need(proof.code==nativecheckpointreconcile::Code::Matched&&proof.currentStatus&&proof.comparison.code==clientreconcile::Code::Matched);
  const auto handoff=repairSaved?loaded->ObserveRepairedSave(loadLease,checkpoint->observation):loaded->ObserveWalletHandoff(loadLease,*controller);
  if(callbacks.log)callbacks.log(std::string("native_client_rejoin wallet_handoff code=")+clientcheckpointload::Name(handoff.code)+" mismatched_fields="+std::to_string(handoff.mismatchedFields)+" native_save_correspondence=0");
  Need(handoff.code==(ownerNativeSave?clientcheckpointload::Code::OwnerNativeHandoffMatched:clientcheckpointload::Code::WalletHandoffMatched)&&handoff.observed);
  clientwallet::ResumeInputs input;input.parentReceipt=checkpoint->receiptId;input.parentFingerprint=checkpoint->fingerprint;
  input.sourcePrivateFingerprint=checkpoint->observation.privateReadback.fingerprint;
  input.loadedPrivateFingerprint=handoff.observed->fingerprint;input.current={owner->authority,*local,*controller,true,true,false,false};
  auto status=proof.beforePendingAcceptance?*proof.beforePendingAcceptance:*proof.currentStatus;
  pendingTransfers.clear();
  if(proof.checkpointBeforeTransfer){
   At("interrupted_transfer_at_native_save");
   Need(!acceptedReplay&&status.hasSplits&&!status.splits.empty());
   const auto& all=proof.currentStatus->splits;
   // Older checkpoints can predate the transfer, even on the same day.
   // A later save must never reacquire shares sold after that trade.
   Need(savedHostDay>0&&savedHostDay<=all.back().day
        &&UInt(Global("stonks_mp_asset_revision"))<all.back().worldRevision);
   Need(clientcustody::UndoLastTransfer(status));
   pendingTransfers.assign(all.begin()+status.splits.size(),all.end());
   for(const auto& leg:pendingTransfers){
    Need(std::any_of(proof.market.begin(),proof.market.end(),[&](const auto& m){
     return m.slot==leg.swapSlot&&m.issuer==leg.issuer&&m.generation==leg.generation;
    }));
   }
  }
  if(status.hasSplits||proof.checkpointBeforeTransfer){
   At("split_history_at_native_save");
   const auto date=savedHostDay;
   Need(checkpointHistory&&date>0&&date<=4000000);
   while(!status.splits.empty()&&static_cast<double>(status.splits.back().day)>date)
    Need(clientcustody::UndoLastSplit(status));
   const auto exact=clientreconcile::CompareHistory(*checkpointHistory,proof.authenticatedSource,inventory.files,
       proof.recoveredReceipts,status,proof.market,proof.recoveredClosures,proof.recoveredOwnerReleases);
   Need(exact.code==clientreconcile::Code::Matched);
   input.authenticatedSplits=status.splits;
  }
  if(acceptedReplay&&!repairSaved)Need(proof.beforePendingAcceptance&&proof.recoveredPendingAcceptance==acceptedReplay->receipt);
  input.journalRoot=JournalRoot();input.actualVerifiedJournalInventory=inventory.fingerprints;input.authenticatedPlayerRevision=status.revisions.playerRevision;
  input.authenticatedClosures=proof.recoveredClosures;
  input.authenticatedOwnerReleases=proof.recoveredOwnerReleases;
  for(const auto& held:status.positions){const auto issuer=std::find_if(proof.market.begin(),proof.market.end(),[&](const auto& m){return m.issuer==held.issuer&&m.generation==held.generation;});Need(issuer!=proof.market.end());input.authenticatedHeldIssuers.push_back({held.issuer,held.generation,held.quantity,issuer->slot});}
  std::sort(input.authenticatedHeldIssuers.begin(),input.authenticatedHeldIssuers.end(),[](const auto& a,const auto& b){return a.issuer<b.issuer;});
  if(ownerNativeSave){Need(!acceptedReplay&&GenerationMatches());input.ownerNativeSave=ownerNativeSave;
   const auto field=[&](const char* name)->const clientcheckpoint::Field&{const auto& fields=handoff.observed->fields;const auto it=std::find_if(fields.begin(),fields.end(),[&](const auto& f){return f.name==name&&f.array;});Need(it!=fields.end());return *it;};
   const auto quantity=[](const clientcheckpoint::Number& n){const auto v=std::bit_cast<double>(n.bits);Need(std::isfinite(v)&&v>=0&&v<=static_cast<double>(custody::Max)&&std::floor(v)==v);return static_cast<std::uint64_t>(v);};
   const auto& held=field("company_ac").values;Need(held.size()>=30);for(std::size_t i=0;i<held.size();++i){const auto q=quantity(held[i]);if(i<30)input.ownerNativeHeld[i]=q;else Need(q==0);}
   Need(clientcheckpoint::ValidShortPositions(*handoff.observed));
   for(const auto* name:{"company_pending_shares","company_pending_own"})for(const auto& n:field(name).values)Need(quantity(n)==0);input.ownerNativeNoPending=true;
  }
  const clientwallet::ResumeProof sealed(std::move(input));const auto epoch=checkpointStore->BeginResumeEpoch(sealed);
  Need((epoch.code==clientcheckpointstore::Code::Stored||epoch.code==clientcheckpointstore::Code::Duplicate)&&epoch.epoch);
  const auto current=clientcharacter::LocalCharacter{owner->authority,*local,*controller,true,true,false,false};Need(clientwallet::SameCharacter(current,epoch.epoch->Data().character));
  RetireTitle();resumedEpoch.emplace(*epoch.epoch);character=current;
  if(acceptedReplay&&!repairSaved){Need(interruptedOrder&&stockinterruption::BeginReplayAttempt(JournalRoot(),*interruptedOrder,*resumedEpoch));replayLoadedFingerprint=handoff.observed->fingerprint;State(Phase::Repairing);StartPrivateReplay();return;}
  repairWallet.reset();State(Phase::Ready);At("rejoined_checkpoint_native_character");
 }
 std::optional<clientcharacter::LocalCharacter> RepairActual(){
  if(!Thread()||(phase!=Phase::Repairing&&phase!=Phase::VerifyingRepair)||!character||!Affinity())return {};
  std::int64_t id=-1;const auto self=Control(&id);if(!self||id!=character->controller||!Ready(*self)||Text(Global("current_save_slot"))!=character->localCreation.context.slotKey)return {};return character;
 }
 void StartPrivateReplay(){At("accepted_replay_wallet_binding");Need(character&&resumedEpoch&&acceptedReplay&&interruptedOrder);
  clientwallet::Callbacks c;c.journalRoot=callbacks.tradeJournalRoot;c.currentCharacter=[this]{return RepairActual();};
  c.issuerCurrent=[this](const custody::Quote& q,unsigned slot){const auto world=callbacks.checkpointWorld?callbacks.checkpointWorld():std::nullopt;
   return owner&&world&&Same(*owner,world->source)&&slot<world->world.companies.size()&&world->world.world==q.context.world&&world->world.session==q.context.session
    &&world->world.companies[slot].generation==q.generation&&world->world.companies[slot].liquidation!=1&&!world->world.companies[slot].name.empty()&&gameplay::FreshWorldIssuer(q.context.world,slot,q.generation)==q.issuer;};
  repairWallet=std::make_unique<clientwallet::NativeClientTradeWallet>(engine,steam,std::move(c));Need(repairWallet->BindResumed(thread,*character,*resumedEpoch));repairStage=RepairStage::Reserve;
 }
#ifdef STONKS_TEST_STOCK_REPLAY_HOLD
 bool replayHoldReported=false;
 bool HoldPrivateReplayForTest(){
  if(!replayHoldReported&&callbacks.log){
   replayHoldReported=true;
   callbacks.log("native_client_rejoin development_hold point=replay_after_reserve native_replay_complete=0");
  }
  return true;
 }
#else
 static constexpr bool HoldPrivateReplayForTest(){return false;}
#endif
 void TickPrivateReplay(){At("accepted_replay_current_binding");Need(RepairActual()&&acceptedReplay&&interruptedOrder&&repairWallet&&resumedEpoch&&GenerationMatches()&&InventoryMatches());
  if(repairStage==RepairStage::Reserve){const auto prepared=stockinterruption::OriginalPrepared(JournalRoot(),*interruptedOrder);const auto acceptance=stockinterruption::ReadAcceptance(JournalRoot(),acceptedReplay->quote,interruptedOrder->anchor);Need(prepared&&acceptance);
   clientwallet::AcceptedReplayInputs input{acceptedReplay->quote,acceptedReplay->receipt,*prepared,*acceptance,resumedEpoch->Data().id,resumedEpoch->Data().fingerprint,checkpoint->observation.privateReadback.fingerprint,replayLoadedFingerprint};
   const clientwallet::AcceptedReplay grant(std::move(input));const auto result=repairWallet->ReserveRecovered(grant);At(result.stage);Need(result.code==clientwallet::Code::Reserved);
   inventory=clientreconcile::CopyJournalInventory(JournalRoot());Need(inventory.code==clientreconcile::InventoryCode::Copied);repairStage=RepairStage::Resolve;
   if(callbacks.log)callbacks.log("native_client_rejoin accepted_replay_reserved=1 original_terms=1 host_execute=0");return;
  }
  if(repairStage==RepairStage::Resolve){if(HoldPrivateReplayForTest())return;const auto result=repairWallet->Resolve(acceptedReplay->quote,acceptedReplay->receipt);At(result.stage);Need(result.code==clientwallet::Code::Applied||(result.code==clientwallet::Code::Duplicate&&result.applied));
   inventory=clientreconcile::CopyJournalInventory(JournalRoot());Need(inventory.code==clientreconcile::InventoryCode::Copied);repairStage=RepairStage::Save;
   if(callbacks.log)callbacks.log("native_client_rejoin accepted_replay_applied=1 original_terms=1 host_execute=0");return;
  }
  At("accepted_replay_native_postsave");Need(callbacks.beginRepairCheckpoint&&callbacks.repairCheckpoint);
  if(!repairGeneration){repairGeneration=callbacks.beginRepairCheckpoint(*character);return;}
  const auto saved=callbacks.repairCheckpoint(*character,*repairGeneration);if(!saved)return;
  Need(saved->observation.pendingRow.sequence>checkpoint->observation.pendingRow.sequence&&saved->observation.frontier.ordinal==checkpoint->observation.frontier.ordinal+1
   &&saved->observation.frontier.epoch&&saved->observation.frontier.epoch->id==resumedEpoch->Data().id&&saved->observation.frontier.trades.size()==1
   &&saved->observation.frontier.trades[0].quote==acceptedReplay->quote&&saved->observation.frontier.trades[0].receipt==acceptedReplay->receipt);
  checkpoint=*saved;path=checkpoint->observation.pendingRow.relativeMainPath;Need(path.ends_with(".save"));path.resize(path.size()-5);
  const auto history=checkpointStore->ResolveHistory(checkpoint->receiptId);Need(history.code==clientcheckpointstore::Code::Stored&&history.history);checkpointHistory=*history.history;
  Need(inventory.fingerprints==checkpointHistory->journals&&GenerationMatches());repairSaved=true;
  if(callbacks.log)callbacks.log("native_client_rejoin accepted_replay_saved=1 original_native_save=1 host_execute=0");
  StartReconciliation();State(Phase::VerifyingRepair);
 }
 void TickTraded(){if(!owner||phase==Phase::Idle||phase==Phase::Failed)return;At("checkpoint_current_join");Need(Affinity());
  if(phase==Phase::Ready){if(startupActive&&Count("o_startgame")==0)startupActive=false;return;}
  if(phase==Phase::WaitingWorld){const auto view=callbacks.checkpointWorld?callbacks.checkpointWorld():std::nullopt;
   if(!view||!Same(*owner,view->source))return;if(!checkpoint)Catalog();if(interruptedOrder){State(Phase::CancellingOrder);return;}StartReconciliation();State(Phase::Reconciling);return;}
  if(phase==Phase::CancellingOrder){
   At("checkpoint_cancel_interrupted_order");Need(interruptedOrder&&GenerationMatches()&&InventoryMatches()&&GetTickCount64()>=cancelStarted&&GetTickCount64()-cancelStarted<30000);
   if(!cancelRequest){const bool cancellable=interruptedOrder->code==stockinterruption::Code::Prepared;const auto id=session->SubmitNativeAction(cancellable?clientcustody::CancelRequest(interruptedOrder->quote):clientcustody::RecoverRequest(interruptedOrder->quote));if(id)cancelRequest=*id;return;}
   const auto result=session->TakeNativeActionResultFor(cancelRequest);if(!result)return;
   Need(Same(*owner,result->source)&&result->delivery==game::NativeActionDelivery::Receipt);
   const auto receipt=clientcustody::ReadReceipt(result->json,interruptedOrder->quote);
   At("checkpoint_cancel_host_decision");Need(receipt.has_value());
   if(receipt->outcome==custody::Outcome::Accepted&&receipt->custodyCommitted){
    At("checkpoint_retain_accepted_order");Need(stockinterruption::RetainAccepted(JournalRoot(),*interruptedOrder,*receipt));
    acceptedReplay=nativecheckpointreconcile::PendingAcceptance{interruptedOrder->quote,*receipt};cancelRequest=0;
    inventory=clientreconcile::CopyJournalInventory(JournalRoot());Need(inventory.code==clientreconcile::InventoryCode::Copied&&inventory.fingerprints==checkpointHistory->journals);
    if(callbacks.log)callbacks.log("native_client_rejoin accepted_unsaved_order_retained=1 original_journals_archived=1 financial_apply=0");
    StartReconciliation();State(Phase::Reconciling);return;
   }
   Need(receipt->outcome==custody::Outcome::Cancelled&&!receipt->custodyCommitted);
   const auto archive=profile->NativeGameRoot().parent_path().parent_path()/"trade-cancelled";
   At("checkpoint_archive_cancelled_order");Need(stockinterruption::ArchiveCancelled(JournalRoot(),archive,*interruptedOrder,*receipt));
   inventory=clientreconcile::CopyJournalInventory(JournalRoot());Need(inventory.code==clientreconcile::InventoryCode::Copied&&inventory.fingerprints==checkpointHistory->journals);
   interruptedOrder.reset();cancelRequest=0;
   if(callbacks.log)callbacks.log("native_client_rejoin cancelled_unsaved_order=1 native_refund_writes=0 original_journals_archived=1");
   StartReconciliation();State(Phase::Reconciling);return;
  }
  if(phase==Phase::Reconciling){if(releaseStage!=ReleaseStage::None){TickOwnerRelease();return;}if(GetTickCount64()<releaseNextAttempt)return;if(!ReconciliationDone())return;At("checkpoint_reconciled_before_load");PrepareCanonicalLoad();LaunchLoad();return;}
  if(phase==Phase::Loading){std::int64_t id=-1;const auto self=Control(&id);if(!self||!afterSaveLoad||!loadOriginalReturned||!loadScriptReturned||!Ready(*self))return;
   if(!reconstruction.Ready()||!ReconstructionNativeComplete(*self))return;
   At("checkpoint_native_warmup");Need(loadConsumed&&controller&&id==*controller&&local&&Text(Global("current_save_slot"))==local->context.slotKey&&GenerationMatches()&&InventoryMatches());
   const auto view=callbacks.latestAuthenticatedWorld?callbacks.latestAuthenticatedWorld():std::nullopt;Need(view.has_value());if(!Calendar(*self,*view))return;
   postWarmup=loaded->ObservePostWarmup(loadLease,id);if(callbacks.log)callbacks.log(std::string("native_client_rejoin post_warmup code=")+clientcheckpointload::Name(postWarmup->code)+" mismatched_fields="+std::to_string(postWarmup->mismatchedFields)+" native_save_correspondence=0");
   LogFinancialDifferences(*postWarmup,"post_warmup");
   At("checkpoint_post_warmup_finance");
   Need(postWarmup->code==(ownerNativeSave?clientcheckpointload::Code::OwnerNativeWarmupMatched:clientcheckpointload::Code::PostWarmupMatched));StartReconciliation();State(Phase::Rechecking);return;
  }
  if(phase==Phase::Rechecking){if(!ReconciliationDone())return;CommitResumedEpoch();}
  if(phase==Phase::Repairing){TickPrivateReplay();return;}
  if(phase==Phase::VerifyingRepair){if(releaseStage!=ReleaseStage::None){TickOwnerRelease();return;}if(!ReconciliationDone())return;CommitResumedEpoch();}
 }
 void Tick(){
  if(traded){TickTraded();return;}
  if(pending){
   const auto result=session->TakeNativeActionResultFor(pending);if(!result)return;pending=0;
   At("host_registration_reply");Need(owner&&Same(*owner,result->source)&&result->delivery==game::NativeActionDelivery::Receipt);
   registration=clientcustody::ReadRegistration(result->json,{owner->authority.remoteWorld,owner->authority.session,owner->authority.player},owner->authority.incarnation);
   Need(registration.has_value());
   // Native reductions of starter shares advance custody without a manual
   // exchange journal. Require the same checkpoint and holdings reconciliation
   // as a trade before allowing a load. Never use the empty-wallet path here.
   if(registration->playerRevision!=0){
    At("revised_custody_requires_checkpoint");Need(callbacks.tradedCheckpointResumeEnabled);
    traded=true;State(Phase::WaitingWorld);return;
   }
   State(Phase::WaitingWorld);
  }
  if(!owner||phase==Phase::Idle||phase==Phase::Failed)return;At("current_join_affinity");Need(Affinity());if(phase==Phase::Ready){if(startupActive&&Count("o_startgame")==0)startupActive=false;return;}
  if(phase==Phase::WaitingHost){const auto id=session->SubmitNativeAction(clientcustody::RegisterRequest(owner->authority.configurationRevision,owner->authority.incarnation));if(id)pending=*id;return;}
  At("authenticated_world_view");const auto view=callbacks.latestAuthenticatedWorld?callbacks.latestAuthenticatedWorld():std::nullopt;if(!view)return;Need(registration&&detail::NoTradeHostProof(*owner,*registration,*view));
  if(phase==Phase::WaitingWorld){Catalog();if(!traded)LaunchLoad();return;}
  if(phase==Phase::Loading){std::int64_t id=-1;const auto self=Control(&id);if(!self||!afterSaveLoad||!loadOriginalReturned||!loadScriptReturned||!Ready(*self))return;
   if(!reconstruction.Ready()||!ReconstructionNativeComplete(*self))return;At("native_load_lease_completed");Need(loadConsumed&&controller&&id==*controller&&Text(Global("current_save_slot"))==local->context.slotKey);if(!Calendar(*self,*view))return;EmptyPortfolio();Need(detail::NoTradeJournals(JournalRoot()));RetireTitle();character=clientcharacter::LocalCharacter{owner->authority,*local,id,true,true,false,false};State(Phase::Ready);At("rejoined_no_trade_native_character");}
 }
};
NativeClientRejoin::NativeClientRejoin(YYTKInterface* e,bool steam,mpprofile::NativeMultiplayerProfile& p,game::NativeSessionBridge& session,Callbacks c):impl_(std::make_unique<Impl>()){impl_->engine=e;impl_->steam=steam;impl_->profile=&p;impl_->session=&session;impl_->callbacks=std::move(c);}
NativeClientRejoin::~NativeClientRejoin()=default;
bool NativeClientRejoin::Begin(DWORD t,unsigned slot){auto& s=*impl_;try{
 if(!t||GetCurrentThreadId()!=t||(s.thread&&s.thread!=t)||slot>=16||s.pending||s.cancelRequest||s.phase==Phase::Loading||s.phase==Phase::Ready||s.phase==Phase::Reconciling||s.phase==Phase::Rechecking||s.phase==Phase::CancellingOrder||s.phase==Phase::Repairing||s.phase==Phase::VerifyingRepair)return false;
 // A retry cannot discard ownership of a still-existing failed controller.
 // Its native clock/financial actions stay fenced until actual teardown.
 if(s.controller&&OwnsRestoredController(*s.controller))return false;
 s.thread=t;const auto j=s.Joined();s.At("join_permit");Need(j.has_value());s.At("same_profile_binding");
 const auto result=s.profile->Bind({j->authority.remoteWorld,j->authority.player});Need(result==mpprofile::Code::Bound||result==mpprofile::Code::Duplicate);
 s.At("single_matching_profile_slot");Need(detail::SingleMatchingSlot(s.profile->MatchingSlots({j->authority.remoteWorld,j->authority.player},j->authority.incarnation),slot));
 Need(s.profile->AllowsNativeLoad({j->authority.remoteWorld,j->authority.player},slot,j->authority.incarnation));
 // A profile tag reserves a destination, not a finished character. Validate
 // durable native assignment before sending any host registration request.
 s.At("local_creation_before_registration");
 creation::CreationStore creationJournal(s.callbacks.creationJournalRoot);
 auto savedCreation=creationJournal.LookupSlot("saveslot_"+std::to_string(slot));
 const bool missing=savedCreation.code==creation::Code::Missing;
 if(missing){
  // The profile, authenticated permit, checkpoint and actual native file
  // must agree. Never replace a conflicting or unreadable journal entry.
  s.At("missing_creation_checkpoint");
  const auto root=s.profile->NativeGameRoot();
  const auto metadata=root.parent_path().parent_path()/"client-checkpoints";
  Need(s.callbacks.tradedCheckpointResumeEnabled&&std::filesystem::is_regular_file(metadata/"client-checkpoint.sqlite3"));
  clientcheckpointstore::Store store(metadata,root);
  const auto& a=j->authority;
  const auto head=store.LookupResourceHead(a.remoteWorld,a.player,a.incarnation);
  Need(head.code==clientcheckpointstore::Code::Stored&&head.record);
  const auto& observation=head.record->observation;
  const auto& character=observation.frontier.character;
  s.At("missing_creation_owner");
  Need(detail::CheckpointOwner(slot,*j,character)&&observation.pendingRow.slot==character.localCreation.context.slotKey);
  s.At("missing_creation_generation");
  const auto& filename=observation.pendingRow.relativeMainPath;
  const auto& main=observation.files.main;
  Need(filename.ends_with(".save")&&detail::NativeFileGenerationMatches(root,filename.substr(0,filename.size()-5),main.byteCount,main.expectedSha256));
  Need(store.CheckResumeParent(head.record->receiptId)==clientcheckpointstore::Code::Stored);
  s.At("missing_creation_reservation");
  const auto restored=creationJournal.RestoreAssignment(character.localCreation);
  Need(restored.code==creation::Code::Committed||restored.code==creation::Code::Duplicate);
  savedCreation=creationJournal.LookupSlot(character.localCreation.context.slotKey);
  Need(savedCreation.record&&savedCreation.record->worldId==character.localCreation.worldId&&savedCreation.record->context==character.localCreation.context);
  if(s.callbacks.log)s.callbacks.log("native_client_rejoin missing_assignment_restored=1 native_save_modified=0");
 }
 Need(savedCreation.code==creation::Code::Committed&&savedCreation.record);
 const auto phase=savedCreation.record->phase;
 s.At(phase==creation::Phase::Cancelled?"cancelled_creation_checkpoint":
      phase==creation::Phase::Failed?"failed_creation_checkpoint":"creation_ticket_identity");
 Need(detail::RecoverTicket(*savedCreation.record,slot,*j,s.profile->NativeGameRoot()));
 if(phase!=savedCreation.record->phase&&s.callbacks.log)s.callbacks.log("native_client_rejoin saved_ticket_verified_from_checkpoint=1 journal_modified=0");
 s.At("trade_journal_preflight");
 const auto journal=clientjournal::RootForIncarnation(s.callbacks.tradeJournalRoot,j->authority.incarnation);Need(journal.has_value());
 const bool traded=missing||!detail::NoTradeJournals(*journal);Need(!traded||s.callbacks.tradedCheckpointResumeEnabled);
 s.owner=j;s.slot=slot;s.traded=traded;s.registration.reset();s.local.reset();s.character.reset();s.resumedEpoch.reset();s.checkpoint.reset();s.ownerNativeSave.reset();s.checkpointHistory.reset();s.checkpointStore.reset();s.reconciliation.reset();s.loaded.reset();s.postWarmup.reset();s.inventory={};
 s.loadLease=0;s.loadConsumed=false;s.loadOriginalReturned=false;s.loadScriptReturned=false;s.afterSaveLoad=false;s.startupActive=false;s.controller.reset();s.startupId.reset();s.path.clear();
 s.reconstruction={};s.reconstructionSelf=nullptr;s.reconstructionCode=nullptr;s.reconstructionChildCode=nullptr;s.reconstructionAlarmSelf=nullptr;s.reconstructionAlarmCode=nullptr;
 s.State(traded?Phase::WaitingWorld:Phase::WaitingHost);return true;
 }catch(...){s.Reject();return false;}}
void NativeClientRejoin::Tick(DWORD t){auto& s=*impl_;if(!t||t!=s.thread||GetCurrentThreadId()!=t)return;try{s.Tick();}catch(...){s.Reject();}}
bool NativeClientRejoin::OwnsLoadContinuation()const noexcept{return impl_->startupActive&&(impl_->phase==Phase::Loading||impl_->phase==Phase::Ready||impl_->phase==Phase::Rechecking||impl_->phase==Phase::Repairing||impl_->phase==Phase::VerifyingRepair);}
bool NativeClientRejoin::BeforeStartgameStep(CInstance* self){auto& s=*impl_;try{if(!s.Thread()||!OwnsLoadContinuation()||!s.Affinity()||!s.local)return false;s.At("leased_native_startgame");const RValue actual(self);const auto type=s.engine->CallBuiltin("asset_get_index",{RValue("o_startgame")});Need(s.Member(actual,"object_index").ToInt64()==type.ToInt64()&&s.Count("o_startgame")==1&&s.Text(s.Global("current_save_slot"))==s.local->context.slotKey);const auto identity=s.Member(actual,"id");Need(identity.m_Kind==VALUE_REF||Numeric(identity));const auto id=identity.ToInt64();Need(id>=0&&id<=INT32_MAX);if(s.startupId)Need(id==*s.startupId);else s.startupId=id;if(!s.loadConsumed)Need(s.Text(s.Global("load"))==s.path);else{std::int64_t control=-1;Need(s.Control(&control)&&s.controller&&control==*s.controller);}return true;}catch(...){s.Reject();return false;}}
bool NativeClientRejoin::AllowNativeLoad(std::string_view actual){auto& s=*impl_;if(s.traded)return s.AllowTradedNativeLoad(actual);try{if(!s.Thread()||s.phase!=Phase::Loading||s.loadConsumed||!s.Affinity()||!s.local||actual!=s.path)return false;s.At("exact_native_load_lease");Need(s.Text(s.Global("current_save_slot"))==s.local->context.slotKey);s.At("native_load_file_preflight");Need(detail::NativeFilePreflight(s.profile->NativeGameRoot(),s.path));std::int64_t id=-1;Need(s.Control(&id).has_value());s.controller=id;s.loadConsumed=true;return true;}catch(...){s.Reject();return false;}}
bool NativeClientRejoin::AllowNativeLoadStart(CInstance* self,std::string_view path,std::string_view slot){auto& s=*impl_;try{if(!s.Thread()||s.phase!=Phase::Loading||!s.startupActive||s.loadConsumed||!s.Affinity()||!s.local||path!=s.path||slot!=s.local->context.slotKey)return false;Need(self&&s.Count("o_saveslots")==1&&s.Count("o_startgame")==0&&!s.Control());const RValue picker(self);const auto type=s.engine->CallBuiltin("asset_get_index",{RValue("o_saveslots")});Need(Flag(s.engine->CallBuiltin("instance_exists",{picker}))&&s.Member(picker,"object_index").ToInt64()==type.ToInt64());const auto sole=s.engine->CallBuiltin("instance_find",{type,RValue(0.0)});Need(s.Member(sole,"id").ToInt64()==s.Member(picker,"id").ToInt64());return true;}catch(...){s.Reject();return false;}}
void NativeClientRejoin::ObserveAfterSaveLoad(std::int64_t actual)noexcept{auto& s=*impl_;if(s.traded){s.ObserveTradedAfterSaveLoad(actual);return;}try{if(!s.Thread()||s.phase!=Phase::Loading)return;s.At("fresh_native_after_save_load");Need(s.loadConsumed&&s.controller&&actual==*s.controller&&s.Affinity());std::int64_t id=-1;Need(s.Control(&id)&&id==actual&&s.local&&s.Text(s.Global("current_save_slot"))==s.local->context.slotKey);s.afterSaveLoad=true;}catch(...){s.Reject();}}
std::optional<clientcharacter::LocalCharacter> NativeClientRejoin::Current()const{auto& s=*impl_;try{if(!s.Thread()||s.phase!=Phase::Ready||!s.character||!s.Affinity())return {};std::int64_t id=-1;const auto self=s.Control(&id);if(!self||id!=s.character->controller||!s.Ready(*self)||s.Text(s.Global("current_save_slot"))!=s.character->localCreation.context.slotKey)return {};return s.character;}catch(...){return {};}}
bool NativeClientRejoin::OwnsRestoredController(std::int64_t actual)const noexcept{const auto& s=*impl_;try{
 // Clock ownership survives missing/failed restoration witnesses and lost
 // authentication. They gate adoption, never permission to run a second world.
 if(!s.Thread()||!s.loadConsumed||!s.owner||!s.local||!s.controller||*s.controller!=actual
  ||!s.profile->AllowsNativeLoad({s.owner->authority.remoteWorld,s.owner->authority.player},s.slot,s.owner->authority.incarnation))return false;
 std::int64_t id=-1;const auto self=impl_->Control(&id);
 return self&&id==actual&&impl_->Text(impl_->Global("current_save_slot"))==s.local->context.slotKey;
 }catch(...){return false;}}
bool NativeClientRejoin::HoldsRestoredController(std::int64_t actual)const noexcept{try{
 if(!OwnsRestoredController(actual))return false;
 const auto self=impl_->Control();return self&&Number(impl_->Member(*self,"onlyload"))<0;
 }catch(...){return false;}}
bool NativeClientRejoin::RetainsWorldClock()const noexcept{
 return impl_->controller&&OwnsRestoredController(*impl_->controller);
}
OwnedStep NativeClientRejoin::BeginReconstructionStep(CInstance* self,CCode* code)noexcept{auto& s=*impl_;try{
 if(!s.Thread()||!s.loadConsumed||!s.controller||!s.owner||!s.local)return OwnedStep::NotOwned;
 RValue id;if(!self||!Memory(self,sizeof(CInstance))||!AurieSuccess(s.engine->GetBuiltin("id",self,NULL_INDEX,id)))return OwnedStep::Hold;
 if((!Numeric(id)&&id.m_Kind!=VALUE_REF)||id.ToInt64()!=*s.controller)return OwnedStep::NotOwned;
 if(s.phase==Phase::Ready)return OwnedStep::NotOwned;
 if(s.phase!=Phase::Loading||s.reconstruction.failed)return OwnedStep::Hold;
 if(s.reconstruction.Ready())return OwnedStep::Hold; // wait for outer adoption; never run another startup Step
 const auto actual=s.ReconstructionCurrent(self);(void)actual;
 if(!s.afterSaveLoad||!s.loadOriginalReturned||!s.loadScriptReturned)return OwnedStep::Hold;
 s.At("reconstruction_step_boundary");Need(ReconstructionBoundary(code,s.steam,ReconstructionEvent::Step));Need(s.reconstruction.BeginStep());
 s.reconstructionSelf=self;s.reconstructionCode=code;s.reconstructionChildCode=nullptr;return OwnedStep::Forward;
 }catch(...){s.Reject();return OwnedStep::Hold;}}
bool NativeClientRejoin::AllowReconstructionSettlement(CInstance* self,CCode* code)noexcept{auto& s=*impl_;try{
 if(!s.Thread()||!s.loadConsumed||!s.controller||!s.owner||!s.local)return false;
 RValue id;if(!self||!Memory(self,sizeof(CInstance))||!AurieSuccess(s.engine->GetBuiltin("id",self,NULL_INDEX,id))||id.ToInt64()!=*s.controller)return false;
 if(s.phase==Phase::Ready)return false;
 s.At("reconstruction_child_boundary");Need(s.phase==Phase::Loading&&s.reconstruction.stepActive&&self==s.reconstructionSelf&&s.reconstructionCode);
 const auto actual=s.ReconstructionCurrent(self);s.At("reconstruction_child_pin");Need(ReconstructionBoundary(code,s.steam,ReconstructionEvent::Settlement));
 s.At("reconstruction_child_budget");Need(s.reconstruction.BeginChild(Number(s.Member(actual,"onlyload"))<0));s.reconstructionChildCode=code;return true;
 }catch(...){s.Reject();return false;}}
void NativeClientRejoin::AfterReconstructionSettlement(CInstance* self,CCode* code,bool returned)noexcept{auto& s=*impl_;try{
 s.At("reconstruction_child_return");Need(s.Thread()&&s.reconstruction.stepActive&&s.reconstruction.childActive&&self==s.reconstructionSelf&&code==s.reconstructionChildCode);
 const auto actual=s.ReconstructionCurrent(self);(void)actual;s.At("reconstruction_child_return_pin");Need(ReconstructionBoundary(code,s.steam,ReconstructionEvent::Settlement));
 s.At("reconstruction_child_return_state");Need(s.reconstruction.EndChild(returned));s.reconstructionChildCode=nullptr;
 }catch(...){s.Reject();}}
void NativeClientRejoin::AfterReconstructionStep(CInstance* self,CCode* code,bool returned)noexcept{auto& s=*impl_;try{
 s.At("reconstruction_step_return");Need(s.Thread()&&s.reconstruction.stepActive&&self==s.reconstructionSelf&&code==s.reconstructionCode&&!s.reconstruction.childActive);
 const auto actual=s.ReconstructionCurrent(self);s.At("reconstruction_step_return_pin");Need(ReconstructionBoundary(code,s.steam,ReconstructionEvent::Step));
 s.At("reconstruction_step_native_complete");
 const bool complete=s.afterSaveLoad&&s.loadOriginalReturned&&s.loadScriptReturned&&s.ReconstructionNativeComplete(actual);
 s.At("reconstruction_step_return_state");Need(s.reconstruction.EndStep(returned,complete));s.reconstructionSelf=nullptr;s.reconstructionCode=nullptr;s.reconstructionChildCode=nullptr;
 if(s.reconstruction.Ready()&&s.callbacks.log)s.callbacks.log("native_client_rejoin reconstruction_complete=1 whole_step_returned=1 whole_alarm1_returned=1 startgame2_zero=1 newday_zero=1 main_settlements="+std::to_string(s.reconstruction.mainChildren)+" steps="+std::to_string(s.reconstruction.steps)+" host_frame_ever_applied=0 financial_match_pending=1");
 }catch(...){s.Reject();}}
void NativeClientRejoin::ObserveNativeLoadOutcome(std::string_view actual,bool returned)noexcept{auto& s=*impl_;try{
 if(!s.Thread()||!s.loadConsumed||!s.startupActive||actual!=s.path)return;
 if(!returned){s.At("native_loadgame_aborted");s.Reject();return;}s.loadOriginalReturned=true;
 }catch(...){s.Reject();}}
void NativeClientRejoin::ObserveNativeLoadScriptOutcome(bool returned)noexcept{auto& s=*impl_;try{
 if(!s.Thread()||!s.loadConsumed||!s.startupActive)return;
 if(!returned){s.At("native_async_load_script_aborted");s.Reject();return;}
 Need(s.afterSaveLoad);if(s.traded)Need(s.loaded&&s.loaded->Evidence().code==(s.ownerNativeSave?clientcheckpointload::Code::OwnerNativeRestored:clientcheckpointload::Code::RestoredFinancialMatched));s.loadScriptReturned=true;
 }catch(...){s.Reject();}}
bool NativeClientRejoin::BeforeWarmupAlarm1(CInstance* self,CCode* code)noexcept{auto& s=*impl_;try{
 if(!s.Thread()||s.phase!=Phase::Loading||!s.afterSaveLoad)return false;
 if(s.traded&&(!s.loaded||!s.loaded->WantsWarmupAlarm1()))return false;
 s.At("checkpoint_warmup_alarm_before");const auto actual=s.ReconstructionCurrent(self);(void)actual;Need(ReconstructionBoundary(code,s.steam,ReconstructionEvent::Alarm)&&s.reconstruction.BeginAlarm());
 if(s.traded)Need(s.loaded->BeforeWarmupAlarm1(s.loadLease,self,code));s.reconstructionAlarmSelf=self;s.reconstructionAlarmCode=code;return true;
 }catch(...){s.Reject();return false;}}
void NativeClientRejoin::AfterWarmupAlarm1(CInstance* self,CCode* code)noexcept{auto& s=*impl_;try{
 if(!s.Thread()||s.phase!=Phase::Loading||!s.afterSaveLoad||!s.reconstructionAlarmSelf)return;
 s.At("checkpoint_warmup_alarm_returned");Need(self==s.reconstructionAlarmSelf&&code==s.reconstructionAlarmCode);const auto actual=s.ReconstructionCurrent(self);(void)actual;
 Need(ReconstructionBoundary(code,s.steam,ReconstructionEvent::Alarm));if(s.traded)Need(s.loaded&&s.loaded->AfterWarmupAlarm1(s.loadLease,self,code));Need(s.reconstruction.EndAlarm(true));s.reconstructionAlarmSelf=nullptr;s.reconstructionAlarmCode=nullptr;
 if(s.callbacks.log)s.callbacks.log("native_client_rejoin warmup_alarm1 normal_return=1 financial_subset_only=1 native_save_correspondence=0");
 }catch(...){s.Reject();}}
std::optional<clientwallet::ResumeEpoch> NativeClientRejoin::WalletEpoch(const clientcharacter::LocalCharacter& actual)const{
 const auto current=Current();if(!current||!impl_->resumedEpoch||!clientwallet::SameCharacter(*current,actual)||!clientwallet::SameCharacter(actual,impl_->resumedEpoch->Data().character))return {};
 return impl_->resumedEpoch;
}
std::vector<custody::SplitReceipt> NativeClientRejoin::PendingTransfers(const clientcharacter::LocalCharacter& actual)const{
 if(!WalletEpoch(actual))return {};
 return impl_->pendingTransfers;
}
Phase NativeClientRejoin::CurrentPhase()const noexcept{return impl_->phase;}const char* NativeClientRejoin::Stage()const noexcept{return impl_->stage;}
std::optional<clientcharacter::LocalCharacter> NativeClientRejoin::RepairCharacterForSave()const{try{return impl_->RepairActual();}catch(...){return {};}}
std::optional<clientwallet::CompletedFrontier> NativeClientRejoin::RepairFrontierForSave()const{try{if(!impl_->RepairActual()||!impl_->repairWallet)return {};return impl_->repairWallet->CompletedForCheckpoint();}catch(...){return {};}}
void NativeClientRejoin::Invalidate()noexcept{
 // The title loop observes a lost host every frame until a new connection.
 // Abort the old load and report its failure once per attempt.
 if(impl_->phase!=Phase::Failed)impl_->Reject();
}
const char* Name(Phase p)noexcept{switch(p){case Phase::Idle:return "idle";case Phase::WaitingHost:return "waiting_host";case Phase::WaitingWorld:return "waiting_world";case Phase::Loading:return "loading";case Phase::Ready:return "ready_native_character_only";case Phase::Failed:return "failed";case Phase::Reconciling:return "reconciling_checkpoint";case Phase::Rechecking:return "rechecking_checkpoint";case Phase::CancellingOrder:return "cancelling_interrupted_order";case Phase::Repairing:return "replaying_accepted_order";case Phase::VerifyingRepair:return "verifying_repaired_save";}return "failed";}
}
