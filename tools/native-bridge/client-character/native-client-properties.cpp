#include "native-client-properties.hpp"
#include "client-custody-protocol.hpp"
#include "property-preapply-recovery.hpp"
#include "property-release-recovery.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <atomic>
#include <charconv>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <set>

namespace stonks::clientproperties {
using namespace YYTK;using namespace Aurie;namespace pc=propertycatalog;using custody::Key;
namespace {
void Need(bool value){if(!value)throw 1;}
bool Nonzero(const Key& k){return std::any_of(k.begin(),k.end(),[](auto b){return b!=0;});}
struct Pin{const char* name;unsigned entry,size;const char* hash;};
#include "native-property-pins.inc"
constexpr const char* HookNames[]{"StonksMP.Property.Buy","StonksMP.Property.Delete","StonksMP.Property.Draw","StonksMP.Shop.Car","StonksMP.Shop.Art","StonksMP.Shop.ArtAll"};
std::atomic<void*> Active{nullptr};
bool Memory(const void* p,std::size_t n){auto at=reinterpret_cast<std::uintptr_t>(p);if(!at||n>UINTPTR_MAX-at)return false;const auto end=at+n;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>at||m.RegionSize>UINTPTR_MAX-base||base+m.RegionSize<=at)return false;at=std::min(end,base+m.RegionSize);}return true;}
double Number(const RValue& v){Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64||v.m_Kind==VALUE_BOOL);const auto n=v.ToDouble();Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(custody::Max));return n;}
std::uint64_t Integer(const RValue& v){const auto n=Number(v);Need(n>=0&&std::floor(n)==n);return static_cast<std::uint64_t>(n);}
Key Random(){Key k{};Need(BCryptGenRandom(nullptr,k.data(),16,BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0&&Nonzero(k));return k;}
bool Same(const titlemenu::ClientLocalAuthority& a,const game::JoinBootstrap& b){return a.remoteWorld==b.permit.world&&a.remoteHost==b.permit.host&&a.player==b.player&&a.session==b.session&&a.incarnation==b.permit.incarnation&&a.connectionGeneration==b.connectionGeneration;}
Key ParseKey(std::string_view s){Need(s.size()==32);Key k{};auto digit=[](char c)->unsigned{if(c>='0'&&c<='9')return c-'0';Need(c>='a'&&c<='f');return c-'a'+10;};for(unsigned i=0;i<16;++i)k[i]=static_cast<unsigned char>((digit(s[i*2])<<4)|digit(s[i*2+1]));return k;}
struct Handle{HANDLE h=INVALID_HANDLE_VALUE;explicit Handle(HANDLE v):h(v){}~Handle(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}Handle(const Handle&)=delete;};
}
struct NativeClientProperties::Impl {
 YYTKInterface* engine;AurieModule* module;bool steam;game::NativeSessionBridge* session;Callbacks callbacks;DWORD thread=0;
 bool attempted=false,installed=false,enabled=false,fault=false;PFUNC_YYGMLScript originals[std::size(HookNames)]{};const char* stage="initial";const char* purchaseStage="initial";
 std::vector<Key> appliedUsed;std::vector<std::uint64_t> appliedRemaining;bool mirrored=false;
 std::optional<clientcharacter::LocalCharacter> character;std::vector<Key> ownership;std::string prefix;
 std::optional<pc::CatalogPage> assembly,market;std::uint64_t catalogRequest=0,nextCatalog=0;unsigned nextPage=0;
 double facilitiesDay=-1;
 std::uint64_t retryFacilities=0;
 bool requestingFacilities=false;
 std::string facilitiesFailure;
 std::string hostSales;
 std::uint64_t refreshShop=0;
 struct Quote {custody::PropertyOffer offer;std::uint64_t generation;double price,index;std::string title;};
 std::int64_t buyDialog=-1;
 std::optional<Quote> quote;
 std::array<ULONGLONG,custody::MaxPropertyOffers> flashes{};
 void UpdateSales(const pc::CatalogPage& next){
  if(!market||market->generation!=next.generation){flashes={};return;}
  const auto& before=market->availability.otherPurchases;
  const auto& after=next.availability.otherPurchases;
  for(const auto& o:next.offers){
   if(std::find(after.begin(),after.end(),o.id)==after.end())flashes[o.slot]=0;
   else if(std::find(before.begin(),before.end(),o.id)==before.end())flashes[o.slot]=GetTickCount64();
  }
 }
 // Use the native card's own coordinates after sorting, filtering and paging.
 // The underlying BOUGHT state and all input remain native throughout.
 void DrawSale(int count,RValue** args){
  if(count<3||!args||!args[0]||!args[1]||!args[2])return;
  const auto slot=Integer(*args[0]);if(slot>=flashes.size()||!flashes[slot])return;
  const auto elapsed=GetTickCount64()-flashes[slot];
  if(elapsed>=1250){flashes[slot]=0;return;}
  const double x=Number(*args[1]),y=Number(*args[2]);
  const auto fill=std::min(1.0,elapsed/220.0);
  const auto fade=std::clamp((elapsed-330.0)/920.0,0.0,1.0);
  const auto top=y+186-184*fill*(2-fill);
  const auto saved=engine->CallBuiltin("draw_get_alpha",{});
  const auto alpha=Number(saved);if(alpha<0||alpha>1)return;
  struct Restore{YYTKInterface* engine;RValue alpha;~Restore(){try{engine->CallBuiltin("draw_set_alpha",{alpha});}catch(...){}}} restore{engine,saved};
  engine->CallBuiltin("draw_set_alpha",{RValue(alpha*.86*(1-fade)*(1-fade))});
  const RValue red(0x3333ed);
  engine->CallBuiltin("draw_roundrect_color",{RValue(x+2),RValue(top),RValue(x+118),RValue(y+186),red,red,RValue(false)});
 }
 static RValue& Draw(CInstance* self,CInstance* other,RValue& out,int count,RValue** args){
  auto* s=static_cast<Impl*>(Active.load());if(!s||!s->originals[2])std::terminate();
  auto& result=s->originals[2](self,other,out,count,args);
  if(s->enabled&&GetCurrentThreadId()==s->thread&&s->character&&s->market&&!s->fault){
   try{s->DrawSale(count,args);}catch(...){/* A cosmetic failure cannot affect a purchase. */}
  }
  return result;
 }
 using Phase=recovery::PurchasePhase;
 struct Purchase{Key request{},checkpoint{};custody::PropertyOffer offer;std::uint64_t generation=0;double price=0;std::int64_t self=-1,other=-1;Phase phase=Phase::Reserve;std::uint64_t wire=0;std::optional<custody::PropertyAllocation> allocation;};
 struct Release{Key id{},request{},checkpoint{};std::uint64_t wire=0;bool checkpointed=false,restored=false,cancel=false;};
 struct Recovering{recovery::Record record;std::optional<custody::PropertyAllocation> allocation;std::uint64_t wire=0;recovery::RestoredAction action=recovery::RestoredAction::Cancel;};
 std::deque<Recovering> recoveries;
 bool holdChecked=false,holdReported=false;std::string holdPoint;
 std::optional<Purchase> purchase;std::deque<Release> releases;
 std::uint64_t mutationSequence=0;
 bool boundThisTick=false,houseAnswerReady=false;
 void PublishHouseReady(bool ready){
  if(houseAnswerReady==ready)return;
  Set("stonks_mp_house_answer_ready",RValue(ready?1.0:0.0));
  houseAnswerReady=ready;
 }
 Impl(YYTKInterface* e,AurieModule* m,bool s,game::NativeSessionBridge& b,Callbacks c):engine(e),module(m),steam(s),session(&b),callbacks(std::move(c)){}
 void Log(const std::string& s){if(callbacks.log)callbacks.log("native_property "+s);}
 void Status(const char* text){Set("stonks_mp_guest_trade_status",RValue(text));CInstance* global=nullptr;if(AurieSuccess(engine->GetGlobalInstance(&global))&&global){RValue out;engine->CallGameScriptEx(out,"gml_Script_mods_call_event",global,global,{RValue("mp_native_trade_notice"),RValue(global)});}}
 RValue Get(const char* key){return engine->CallBuiltin("variable_global_get",{RValue(key)});}
 void Set(const char* key,const RValue& value){engine->CallBuiltin("variable_global_set",{RValue(key),value});}
 bool Exists(const char* key){return engine->CallBuiltin("variable_global_exists",{RValue(key)}).ToBoolean();}
 std::size_t Houses(){const auto list=Get("houses");const auto size=Integer(engine->CallBuiltin("ds_list_size",{list}));Need(size<=10000);return static_cast<std::size_t>(size);}
 std::int64_t Instance(CInstance* value){Need(value);RValue id;Need(AurieSuccess(engine->GetBuiltin("id",value,NULL_INDEX,id)));const auto n=id.ToInt64();Need(n>=100000&&n<=INT32_MAX);CInstance* found=nullptr;Need(AurieSuccess(engine->GetInstanceObject(static_cast<int>(n),found))&&found==value);return n;}
 CInstance* Instance(std::int64_t id){
  if(id<100000||id>INT32_MAX)return nullptr;CInstance* out=nullptr;
  if(!AurieSuccess(engine->GetInstanceObject(static_cast<int>(id),out)))out=nullptr;
  // Native confirmation UIs can deactivate o_control. Resolve only the current
  // character's engine-observed controller, with fresh identity/type checks.
  if(!out&&character&&id==character->controller&&callbacks.controller)out=callbacks.controller(id);
  if(!out||!Memory(out,sizeof(CInstance)))return nullptr;RValue actual,type;
  if(!AurieSuccess(engine->GetBuiltin("id",out,NULL_INDEX,actual))||actual.ToInt64()!=id
   ||!AurieSuccess(engine->GetBuiltin("object_index",out,NULL_INDEX,type))
   ||type.ToInt64()!=engine->CallBuiltin("asset_get_index",{RValue("o_control")}).ToInt64())return nullptr;
  return out;
 }
 bool Current(){const auto now=callbacks.character?callbacks.character():std::nullopt;const auto join=session->GetJoinBootstrap();return character&&now&&join&&Same(now->affinity,*join)&&now->affinity==character->affinity&&now->controller==character->controller;}
 bool Quiet(){return recoveries.empty()&&Current()&&callbacks.quiet&&callbacks.quiet();}
 bool NativeOpening()noexcept{try{Need(static_cast<bool>(callbacks.character));return !callbacks.character().has_value();}catch(...){fault=true;return false;}}
 std::string OwnershipValue()const{Need(ownership.size()<=10000);std::string value=prefix;for(const auto& k:ownership)value+=pc::KeyHex(k);return value;}
 void SaveOwnership(){const auto value=OwnershipValue();Set("stonks_mp_property_ownership",RValue(value));Need(Get("stonks_mp_property_ownership").ToString()==value);}
 void Bind(const clientcharacter::LocalCharacter& c){
  facilitiesDay=-1;retryFacilities=0;requestingFacilities=false;facilitiesFailure.clear();
  hostSales.clear();refreshShop=0;shopDialog=-1;dialogTerms.reset();shop.reset();
  buyDialog=-1;quote.reset();flashes={};
  Need(!purchase&&releases.empty()&&recoveries.empty());character=c;prefix="NPM1:"+pc::KeyHex(c.affinity.remoteWorld)+":"+pc::KeyHex(c.affinity.player)+":"+std::to_string(c.affinity.incarnation)+":";ownership.clear();market.reset();assembly.reset();catalogRequest=0;nextCatalog=0;nextPage=0;mirrored=false;buyDialog=-1;quote.reset();
  RestoreShop(c);
  const auto count=Houses();std::string saved;if(Exists("stonks_mp_property_ownership")){const auto value=Get("stonks_mp_property_ownership");Need(value.m_Kind==VALUE_STRING);saved=value.ToString();}
  Log("restore_probe saved_bytes="+std::to_string(saved.size())+" rows="+std::to_string(count)
   +" load_stage="+std::to_string(Exists("stonks_mp_property_restore_stage")?Integer(Get("stonks_mp_property_restore_stage")):0)
   +" last_event="+std::to_string(Exists("stonks_mp_property_restore_event")?Integer(Get("stonks_mp_property_restore_event")):0)
   +" calls="+std::to_string(Exists("stonks_mp_property_restore_calls")?Integer(Get("stonks_mp_property_restore_calls")):0)
   +" shape="+std::to_string(Exists("stonks_mp_property_restore_shape")?Integer(Get("stonks_mp_property_restore_shape")):0)
   +" peak_bytes="+std::to_string(Exists("stonks_mp_property_restore_peak")?Integer(Get("stonks_mp_property_restore_peak")):0));
  const auto stem=pc::KeyHex(c.affinity.remoteWorld)+"-"+pc::KeyHex(c.affinity.player)+"-"+std::to_string(c.affinity.incarnation)+"-";std::map<std::string,std::vector<recovery::Record>> requests;std::map<std::string,std::vector<release_recovery::Record>> saleRequests;std::size_t files=0;
  for(const auto& file:std::filesystem::directory_iterator(callbacks.journalRoot)){Need(++files<=100000);const auto name=file.path().filename().string();if(!name.starts_with(stem))continue;Need(!file.is_symlink()&&file.is_regular_file()&&name.size()>stem.size()+33);
   Handle h(CreateFileW(file.path().c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));BY_HANDLE_FILE_INFORMATION info{};LARGE_INTEGER size{};Need(h.h!=INVALID_HANDLE_VALUE&&GetFileInformationByHandle(h.h,&info)&&!(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&info.nNumberOfLinks==1&&GetFileSizeEx(h.h,&size)&&size.QuadPart>0&&size.QuadPart<=1024);
   std::string bytes(static_cast<std::size_t>(size.QuadPart),'\0');DWORD read=0;Need(ReadFile(h.h,bytes.data(),static_cast<DWORD>(bytes.size()),&read,nullptr)&&read==bytes.size());
   if(file.path().extension()==L".npr"){const auto record=release_recovery::Decode(name,bytes);Need(record&&record->world==c.affinity.remoteWorld&&record->player==c.affinity.player&&record->incarnation==c.affinity.incarnation);saleRequests[pc::KeyHex(record->request)].push_back(*record);}
   else{const auto record=recovery::Decode(name,bytes);Need(record&&record->world==c.affinity.remoteWorld&&record->player==c.affinity.player&&record->incarnation==c.affinity.incarnation);requests[pc::KeyHex(record->request)].push_back(*record);}
  }
  std::deque<Recovering> pendingRecoveries;
  // A missing map cannot turn an incarnation with market history into grants.
  // Preserve its host allocations until the native saved provenance is restored.
  Need(!saved.empty()||(requests.empty()&&saleRequests.empty()));
  if(saved.empty()){ownership.resize(count);SaveOwnership();}else{Need(saved.starts_with(prefix)&&saved.size()==prefix.size()+count*32);std::set<Key> unique;for(std::size_t i=prefix.size();i<saved.size();i+=32){const auto k=ParseKey(std::string_view(saved).substr(i,32));Need(!Nonzero(k)||unique.insert(k).second);ownership.push_back(k);}}
  for(const auto& [request,records]:requests){(void)request;const auto decision=recovery::Classify(records);Need(decision!=recovery::Decision::Invalid);if(decision==recovery::Decision::Terminal)continue;auto record=records.front();bool applied=false,checkpointed=false;for(const auto& r:records){if(Nonzero(r.allocation))record=r;applied=applied||r.phase=="applied";checkpointed=checkpointed||r.phase=="checkpointed";}
   const bool savedAllocation=Nonzero(record.allocation)&&std::find(ownership.begin(),ownership.end(),record.allocation)!=ownership.end();const bool verified=callbacks.verifiedRestore&&callbacks.verifiedRestore(c);const auto action=recovery::AfterRestore(decision,verified,savedAllocation,applied,checkpointed);if(action==recovery::RestoredAction::Fence)Log("ambiguous_native_attempt retained=1 verified_checkpoint_required=1 native_replay_forbidden=1");Need(action!=recovery::RestoredAction::Fence);pendingRecoveries.push_back({record,{},0,action});}
  recoveries=std::move(pendingRecoveries);if(!recoveries.empty())Log("preapply_recovery_pending count="+std::to_string(recoveries.size())+" native_original_calls=0");
  std::set<Key> pendingSales;
  for(const auto& [request,records]:saleRequests){(void)request;const auto decision=release_recovery::Classify(records);Need(decision!=release_recovery::Decision::Invalid);if(decision==release_recovery::Decision::Terminal)continue;
   const auto& record=records.front();Need(pendingSales.insert(record.allocation).second);const bool savedAllocation=std::find(ownership.begin(),ownership.end(),record.allocation)!=ownership.end();
   const auto action=release_recovery::AfterRestore(decision,callbacks.verifiedRestore&&callbacks.verifiedRestore(c),savedAllocation);Need(action!=release_recovery::Action::Fence);
   Release r;r.id=record.allocation;r.request=record.request;r.checkpointed=decision==release_recovery::Decision::Checkpointed;r.restored=true;r.cancel=action==release_recovery::Action::Cancel;releases.push_back(r);
  }
  if(!releases.empty())Log("sale_recovery_pending count="+std::to_string(releases.size())+" native_original_calls=0");
  Log("character_bound market_owned="+std::to_string(std::count_if(ownership.begin(),ownership.end(),Nonzero))+" crash_recovery_complete=0");
 }
 // Immutable phase evidence. Recovery never replays a native original:
 // verified saved ownership decides confirmation versus unsaved rollback.
 void WriteJournal(const std::string& name,const std::string& bytes){
  const auto root=callbacks.journalRoot;Need(root.is_absolute()&&root==root.lexically_normal()&&root.native().size()<200);
  std::vector<std::unique_ptr<Handle>> pins;auto at=root.root_path();std::vector<std::filesystem::path> paths{at};for(const auto& part:root.relative_path()){Need(part!=L".."&&part!=L".");at/=part;paths.push_back(at);}
  for(const auto& dir:paths){auto h=std::make_unique<Handle>(CreateFileW(dir.c_str(),FILE_READ_ATTRIBUTES|FILE_TRAVERSE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));BY_HANDLE_FILE_INFORMATION info{};Need(h->h!=INVALID_HANDLE_VALUE&&GetFileInformationByHandle(h->h,&info)&&(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&!(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT));pins.push_back(std::move(h));}
  Need(name.find_first_of("/\\:")==name.npos);const auto file=root/name;Need(file.native().size()<300&&bytes.size()<1024);
  Handle h(CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_WRITE_THROUGH,nullptr));Need(h.h!=INVALID_HANDLE_VALUE);DWORD written=0;Need(WriteFile(h.h,bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr)&&written==bytes.size()&&FlushFileBuffers(h.h));
 }
 void Journal(const Purchase& p,const char* phase){
  const auto& a=character->affinity;const auto name=pc::KeyHex(a.remoteWorld)+"-"+pc::KeyHex(a.player)+"-"+std::to_string(a.incarnation)+"-"+pc::KeyHex(p.request)+"-"+phase+".npp";
  WriteJournal(name,"NPP1\n"+pc::KeyHex(a.remoteWorld)+"\n"+pc::KeyHex(a.player)+"\n"+std::to_string(a.incarnation)+"\n"+pc::KeyHex(p.request)+"\n"+pc::KeyHex(p.offer.id)+"\n"+std::to_string(p.generation)+"\n"+phase+"\n"+(p.allocation?pc::KeyHex(p.allocation->id):std::string(32,'0'))+"\n");
 }
 void ReleaseJournal(const Release& r,const char* phase){
  const auto& a=character->affinity;const auto name=pc::KeyHex(a.remoteWorld)+"-"+pc::KeyHex(a.player)+"-"+std::to_string(a.incarnation)+"-"+pc::KeyHex(r.request)+"-"+phase+".npr";
  WriteJournal(name,"NPR1\n"+pc::KeyHex(a.remoteWorld)+"\n"+pc::KeyHex(a.player)+"\n"+std::to_string(a.incarnation)+"\n"+pc::KeyHex(r.request)+"\n"+pc::KeyHex(r.id)+"\n"+phase+"\n");
 }
 void PollRecovery(){
  Need(!recoveries.empty()&&Current());auto& r=recoveries.front();
  auto finish=[&]{Purchase p;p.request=r.record.request;p.offer.id=r.record.offer;p.generation=r.record.generation;p.allocation=r.allocation;const auto action=r.action;Journal(p,action==recovery::RestoredAction::Confirm?"confirmed":action==recovery::RestoredAction::Rollback?"rolledback":"cancelled");recoveries.pop_front();Log(std::string(action==recovery::RestoredAction::Confirm?"saved_purchase_recovery_confirmed":action==recovery::RestoredAction::Rollback?"unsaved_purchase_recovery_rolled_back":"preapply_recovery_cancelled")+" native_original_calls=0 financial_writes=0");nextCatalog=0;};
  if(r.wire){const auto result=session->TakeNativeActionResultFor(r.wire);if(!result)return;r.wire=0;Need(Same(character->affinity,result->source));if(result->delivery!=game::NativeActionDelivery::Receipt)return;
   if(const auto error=clientcustody::ReadError(result->json)){Need(r.action==recovery::RestoredAction::Cancel&&!r.allocation&&!Nonzero(r.record.allocation)&&(*error=="Missing"||*error=="Conflict"||*error=="Capacity"));finish();return;}
   const auto a=pc::ReadAllocation(result->json,character->affinity.remoteWorld,character->affinity.player,character->affinity.incarnation);Need(a&&a->request==r.record.request&&a->offer==r.record.offer&&a->generation==r.record.generation&&(!Nonzero(r.record.allocation)||a->id==r.record.allocation)&&(!r.allocation||a->id==r.allocation->id));
   if(r.action==recovery::RestoredAction::Confirm){Need(a->state==custody::PropertyState::Reserved||a->state==custody::PropertyState::Owned);r.allocation=a;if(a->state==custody::PropertyState::Owned){finish();return;}}
   else{Need(a->state==custody::PropertyState::Reserved||(a->state==custody::PropertyState::Released&&a->release==custody::PropertyRelease::Cancelled));r.allocation=a;if(a->state==custody::PropertyState::Released){finish();return;}}
  }
  const auto request=r.allocation?"{\"kind\":\""+std::string(r.action==recovery::RestoredAction::Confirm?"property_confirm":"property_release")+"\",\"incarnation\":"+std::to_string(character->affinity.incarnation)+",\"allocation\":\""+pc::KeyHex(r.allocation->id)+"\""+(r.action==recovery::RestoredAction::Confirm?"}":",\"reason\":1}"):"{\"kind\":\"property_reserve\",\"incarnation\":"+std::to_string(character->affinity.incarnation)+",\"offer\":\""+pc::KeyHex(r.record.offer)+"\",\"request\":\""+pc::KeyHex(r.record.request)+"\"}";
  if(const auto wire=session->SubmitNativeAction(request))r.wire=*wire;
 }
 bool DevelopmentHold(const char* point="before_apply"){
  if(!holdChecked){holdChecked=true;std::array<wchar_t,1024> image{};const auto n=GetModuleFileNameW(nullptr,image.data(),static_cast<DWORD>(image.size()));
   if(n&&n<image.size()&&character&&character->affinity.incarnation==2){
    const auto root=std::filesystem::path(std::wstring(image.data(),n)).parent_path();
    // Fixed local fault-test cohorts only; neither a peer nor a marker can
    // choose a world, player, incarnation, executable, or native operation.
    const auto world=pc::KeyHex(character->affinity.remoteWorld),player=pc::KeyHex(character->affinity.player);
    const bool target=(!steam&&root.filename()==L"smoke-gog-estate"&&world=="546dc010aaf3180f0e5f649b91b39346"&&player=="409fe2b821a5e19bbe464f3e29962305")
     ||(steam&&root.filename()==L"smoke-steam-estate"&&world=="08ac9d42215240b9661012b0168d592e"&&player=="05c6172f3aa370b4a570b0acd59b3e90");
    if(target){
     const std::pair<const wchar_t*,const char*> markers[]={{L"native-property-hold-before-apply.enabled","before_apply"},{L"native-property-hold-after-apply.enabled","after_apply"},{L"native-property-hold-after-checkpoint.enabled","after_checkpoint"},{L"native-property-hold-confirm-receipt.enabled","confirm_receipt"},{L"native-property-hold-after-delete.enabled","after_delete"},{L"native-property-hold-after-sale-checkpoint.enabled","after_sale_checkpoint"},{L"native-property-hold-release-receipt.enabled","release_receipt"}};
     for(const auto& [file,name]:markers){const auto attrs=GetFileAttributesW((root/file).c_str());if(attrs!=INVALID_FILE_ATTRIBUTES&&!(attrs&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))){Need(holdPoint.empty());holdPoint=name;}}}}}
  const bool hold=holdPoint==point;if(hold&&!holdReported){holdReported=true;Log(std::string("development_hold point=")+point+" native_replay=0");}return hold;
 }
#include "native-client-shop.inc"
 bool Install(){if(attempted)return enabled;attempted=true;auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
  for(unsigned i=0;i<std::size(HookNames);++i){const auto& p=PropertyPins[steam?0:1][i];auto* entry=base+p.entry;MEMORY_BASIC_INFORMATION m{};Need(Memory(entry,p.size)&&VirtualQuery(entry,&m,sizeof(m))&&m.Type==MEM_IMAGE&&m.AllocationBase==base);custody::Digest hash{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,entry,p.size,hash.data(),32)>=0);constexpr char digits[]="0123456789abcdef";for(unsigned j=0;j<32;++j)Need(p.hash[j*2]==digits[hash[j]>>4]&&p.hash[j*2+1]==digits[hash[j]&15]);void* raw=nullptr;Need(AurieSuccess(engine->GetNamedRoutinePointer(p.name,&raw))&&Memory(raw,sizeof(CScript)));const auto* script=static_cast<CScript*>(raw);Need(Memory(script->m_Functions,sizeof(YYGMLFuncs))&&reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction)==entry);Need(MmHookExists(module,HookNames[i])==AURIE_OBJECT_NOT_FOUND);}
  void* empty=nullptr;Need(Active.compare_exchange_strong(empty,this));void* hooks[]{reinterpret_cast<void*>(NativeClientProperties::Buy),reinterpret_cast<void*>(NativeClientProperties::Delete),reinterpret_cast<void*>(Draw),reinterpret_cast<void*>(Shop<3>),reinterpret_cast<void*>(Shop<4>),reinterpret_cast<void*>(Shop<5>)};
  for(unsigned i=0;i<std::size(HookNames);++i){void* trampoline=nullptr;const auto status=MmCreateHook(module,HookNames[i],base+PropertyPins[steam?0:1][i].entry,hooks[i],&trampoline);installed=installed||AurieSuccess(MmHookExists(module,HookNames[i]));if(!trampoline&&installed)trampoline=MmGetHookTrampoline(module,HookNames[i]);originals[i]=reinterpret_cast<PFUNC_YYGMLScript>(trampoline);Need(AurieSuccess(status)&&originals[i]&&trampoline!=hooks[i]);}enabled=true;Log("hooks_installed native_buy_applied=0");return true;
 }
 void Mirror(){Need(market&&Current()&&!purchase);const auto world=callbacks.world();
  if(!world){market.reset();nextCatalog=0;return;}
  Need(world->world==market->world);if(world->clock.nativeDate!=market->catalog.nativeDate)return;
  const auto& c=market->catalog;const auto previous=pc::Capture(*engine,thread);if(mirrored&&previous&&previous->fingerprint==c.fingerprint&&previous->priceBuilding==c.priceBuilding&&appliedUsed==market->availability.unavailableOffers&&appliedRemaining==market->availability.available)return;
  std::size_t count=0;for(const auto& l:c.lots)count=std::max<std::size_t>(count,l.slot+1);const char* names[]{"building_type","building_bukva","building_rooms","building_size","building_sprite","building_image","building_komfort","building_price","building_com","building_class","building_rare","building_mnozh","building_buyed"};std::vector<RValue> values;for(unsigned i=0;i<13;++i)values.push_back(engine->CallBuiltin("array_create",{RValue(static_cast<double>(i==0?count:200)),RValue(0.0)}));
  for(std::size_t i=0;i<c.lots.size();++i){const auto& l=c.lots[i];const auto& offer=market->offers[i];const bool used=std::find(market->availability.unavailableOffers.begin(),market->availability.unavailableOffers.end(),offer.id)!=market->availability.unavailableOffers.end()||market->availability.available[l.region*2+(l.commercial?1:0)]==0;
   const RValue row[]{RValue(l.type),RValue(l.region),RValue(l.rooms),RValue(l.size),RValue(l.sprite),RValue(l.image),RValue(l.comfort),RValue(l.price),RValue(l.commercial?1.0:0.0),RValue(l.grade),RValue(l.rare),RValue(l.multiplier),RValue(used?1.0:0.0)};
   for(unsigned j=0;j<13;++j){RValue* cell=nullptr;Need(AurieSuccess(engine->GetArrayEntry(values[j],l.slot,cell))&&cell);*cell=row[j];}}
  for(unsigned i=0;i<13;++i)Set(names[i],values[i]);Set("price_building",RValue(c.priceBuilding));auto pools=engine->CallBuiltin("array_create",{RValue(5.0),RValue(0.0)});for(unsigned region=0;region<5;++region){auto row=engine->CallBuiltin("array_create",{RValue(2.0),RValue(0.0)});for(unsigned kind=0;kind<2;++kind){RValue* cell=nullptr;Need(AurieSuccess(engine->GetArrayEntry(row,kind,cell))&&cell);*cell=RValue(static_cast<double>(c.pools[region*2+kind].capacity));}RValue* cell=nullptr;Need(AurieSuccess(engine->GetArrayEntry(pools,region,cell))&&cell);*cell=row;}Set("b_sector",pools);
  const auto actual=pc::Capture(*engine,thread);Need(actual&&actual->fingerprint==c.fingerprint&&actual->priceBuilding==c.priceBuilding);mirrored=true;appliedUsed=market->availability.unavailableOffers;appliedRemaining=market->availability.available;Log("catalog_applied generation="+std::to_string(market->generation)+" lots="+std::to_string(c.lots.size())+" private_houses_unchanged=1");
 }
 void PollFacilities(){
  const auto result=session->TakeNativeActionResultFor(catalogRequest);
  if(!result)return;
  requestingFacilities=false;catalogRequest=0;
  Need(Current()&&Same(character->affinity,result->source));
  retryFacilities=GetTickCount64()+1000;
  const auto world=callbacks.world();
  if(!world||world->world!=character->affinity.remoteWorld||result->delivery!=game::NativeActionDelivery::Receipt)return;
  const auto offers=pc::ReadFacilities(result->json,world->world,world->clock.nativeDate);
  const char* part="reply";
  if(!offers||!pc::ApplyFacilities(*engine,thread,*offers,part)){
   const auto reason=clientcustody::ReadError(result->json).value_or(part);
   if(facilitiesFailure!=reason)Log("facility_catalog unavailable stage="+reason);
   facilitiesFailure=reason;
   return;
  }
  if(facilitiesDay<0||!facilitiesFailure.empty())Log("facility_catalog applied cars=24 art=20");
  hostSales=pc::SoldOffers(world->world,*offers).value_or("");
  // While browsing Facilities, refresh yesterday's property prices as soon
  // as the first shop receipt for the new day frees the shared action slot.
  if(facilitiesDay!=offers->day&&market&&market->catalog.nativeDate!=offers->day
     &&Number(Get("vybrano"))==5)nextCatalog=0;
  facilitiesDay=offers->day;retryFacilities=GetTickCount64()+100;facilitiesFailure.clear();
  refreshShop=GetTickCount64()+1000;
 }
 void PollCatalog(){
  if(requestingFacilities){PollFacilities();return;}
  if(catalogRequest){const auto result=session->TakeNativeActionResultFor(catalogRequest);if(!result)return;catalogRequest=0;Need(Current()&&Same(character->affinity,result->source));if(result->delivery!=game::NativeActionDelivery::Receipt){assembly.reset();nextPage=0;nextCatalog=GetTickCount64()+1000;return;}const auto page=pc::ReadPage(result->json,character->affinity.remoteWorld);if(!page){assembly.reset();nextPage=0;nextCatalog=GetTickCount64()+1000;return;}
   if(!nextPage)assembly=page;else{if(!assembly||page->page!=nextPage||page->generation!=assembly->generation||page->catalog.fingerprint!=assembly->catalog.fingerprint||page->catalog.priceBuilding!=assembly->catalog.priceBuilding||page->catalog.nativeDate!=assembly->catalog.nativeDate||page->total!=assembly->total||page->catalog.pools!=assembly->catalog.pools||page->availability.available!=assembly->availability.available){assembly.reset();nextPage=0;nextCatalog=0;return;}assembly->catalog.lots.insert(assembly->catalog.lots.end(),page->catalog.lots.begin(),page->catalog.lots.end());assembly->offers.insert(assembly->offers.end(),page->offers.begin(),page->offers.end());assembly->availability.unavailableOffers.insert(assembly->availability.unavailableOffers.end(),page->availability.unavailableOffers.begin(),page->availability.unavailableOffers.end());assembly->availability.otherPurchases.insert(assembly->availability.otherPurchases.end(),page->availability.otherPurchases.begin(),page->availability.otherPurchases.end());}
   if(++nextPage>=page->pages){Need(assembly&&assembly->catalog.lots.size()==assembly->total&&pc::Fingerprint(assembly->catalog)==std::optional(assembly->catalog.fingerprint));const auto bound=pc::Bind(assembly->world,assembly->generation,assembly->catalog);Need(bound&&bound->offers==assembly->offers);UpdateSales(*assembly);market=assembly;assembly.reset();nextPage=0;nextCatalog=GetTickCount64()+2000;if(!purchase)Mirror();}}
  // The session accepts one native action at a time. After consuming our
  // receipt, let pending wallet, stock and shop operations use that slot
  // before asking for more pages. With long RTT another page is already due.
  if(shop||!Quiet())return;
  if(!catalogRequest&&!purchase&&releases.empty()&&!nextPage&&GetTickCount64()>=retryFacilities){
   const auto world=callbacks.world();
   const bool browsing=GetTickCount64()>=refreshShop&&Number(Get("vybrano"))==5;
   if(world&&world->world==character->affinity.remoteWorld&&(world->clock.nativeDate!=facilitiesDay||browsing)){
    std::string request="{\"kind\":\"facility_catalog\",\"incarnation\":"+std::to_string(character->affinity.incarnation);
    const char* part="capture";
    if(const auto local=pc::CaptureFacilities(*engine,thread,part)){
     const auto sold=pc::SoldOffers(world->world,*local);
     if(sold&&!sold->empty()&&*sold!=hostSales){
      const auto split=std::min<std::size_t>(816,sold->size());
      request+=",\"sales0\":\""+sold->substr(0,split)+"\",\"sales1\":\""+sold->substr(split)+"\"";
     }
    }
    const auto id=session->SubmitNativeAction(request+"}");
    if(id){catalogRequest=*id;requestingFacilities=true;}
    else retryFacilities=GetTickCount64()+100;
    return;
   }
   retryFacilities=GetTickCount64()+100;
  }
  if(!catalogRequest&&!purchase&&releases.empty()&&GetTickCount64()>=nextCatalog){
   // Character binding can precede the first live market by many frames.
   // Keep recovery receipts flowing, but wait to request current listings.
   if(!callbacks.world())return;
   const auto gen=assembly?assembly->generation:0;
   const auto id=session->SubmitNativeAction("{\"kind\":\"property_catalog\",\"incarnation\":"+std::to_string(character->affinity.incarnation)+",\"generation\":"+std::to_string(gen)+",\"page\":"+std::to_string(nextPage)+"}");
   if(id)catalogRequest=*id;
  }
 }
 double Price(CInstance* self,CInstance* other,unsigned slot){
  // The second argument includes the listing's active sale multiplier.
  // Passing false quotes the crossed-out price and rejects affordable deals.
  RValue out;
  Need(AurieSuccess(engine->CallGameScriptEx(out,"gml_Script_get_estate_price",self,other,{RValue(slot),RValue(1.0)})));
  const auto n=Number(out);Need(n>0);return n;
 }
 // The native question keeps just a slot index. That slot can refer to a
 // different house after a monthly refresh while the question stays open.
 std::int64_t BuyDialog(const char* script="buyhouse"){
  const auto object=engine->CallBuiltin("asset_get_index",{RValue("o_window_q")});
  if(Integer(engine->CallBuiltin("instance_number",{object}))!=1)return -1;
  const auto window=engine->CallBuiltin("instance_find",{object,RValue(0.0)});
  const auto action=engine->CallBuiltin("variable_instance_get",{window,RValue("deistvie")});
  const auto buy=engine->CallBuiltin("asset_get_index",{RValue(script)});
  if(action.m_Kind!=VALUE_REF||buy.m_Kind!=VALUE_REF||action.m_i64!=buy.m_i64)return -1;
  const auto id=engine->CallBuiltin("variable_instance_get",{window,RValue("id")}).ToInt64();
  Need(id>=100000&&id<=INT32_MAX);return id;
 }
 void ObserveQuote(){
  // Pin the lot before PollCatalog can replace the arrays. A daily index
  // update can reprice that lot, but never switch a dialog to a new one.
  try{
   const auto id=BuyDialog();
   if(id==buyDialog)return;
   buyDialog=id;quote.reset();if(id<0)return;
   Need(market&&mirrored&&!purchase);
   const auto slot=Integer(Get("buyedhouse"));
   const auto found=std::find_if(market->offers.begin(),market->offers.end(),[&](const auto& o){return o.slot==slot;});
   Need(found!=market->offers.end());
   const auto local=pc::Capture(*engine,thread);
   Need(local&&local->fingerprint==market->catalog.fingerprint);
   const auto title=engine->CallBuiltin("variable_instance_get",{RValue(static_cast<double>(id)),RValue("title")});
   Need(title.m_Kind==VALUE_STRING);
   quote=Quote{*found,market->generation,0,0,title.ToString()};
  }catch(...){quote.reset();}
 }
 void RefreshQuote(){
  if(!quote||!market||purchase||quote->generation!=market->generation
     ||quote->index==market->catalog.priceBuilding)return;
  try{
   auto& q=*quote;
   Need(std::find(market->offers.begin(),market->offers.end(),q.offer)!=market->offers.end());
   const auto local=pc::Capture(*engine,thread);
   if(!local||local->fingerprint!=market->catalog.fingerprint||local->priceBuilding!=market->catalog.priceBuilding)return;
   auto* controller=Instance(character->controller);Need(controller);
   const double price=Price(controller,controller,q.offer.slot);
   auto amount=std::to_string(static_cast<std::uint64_t>(std::ceil(price)));
   for(auto i=amount.size();i>3;i-=3)amount.insert(i-3,",");
   const auto title=q.title+" - "+amount+" yen";
   engine->CallBuiltin("variable_instance_set",{RValue(static_cast<double>(buyDialog)),RValue("title"),RValue(title.c_str())});
   q.price=price;q.index=local->priceBuilding;
  }catch(...){quote.reset();}
 }
 const char* PurchaseFailure()const{
  const std::string_view reason=purchaseStage;
  if(reason=="funds")return "Not enough cash for this property.";
  if(reason=="availability")return "That property is no longer available.";
  if(reason=="selection"||reason=="quoted_offer")return "Listings changed. Select a current property.";
  if(reason=="quoted_price"||reason=="catalog_price")return "Price changed. Check the new price and try again.";
  if(reason=="ready"&&(purchase||shop||!releases.empty()))return "Another transaction is still processing.";
  if(reason=="owned_rows"||reason=="journal")return "Could not save the purchase. No charge.";
  return "Property offers are refreshing. Select the property again.";
 }
 // The native confirmation dialog is destroyed after its callback. The audited buyhouse body uses globals and explicit with scopes; deferred execution uses the live local character controller, never a retained dialog pointer.
 void Begin(CInstance* self,CInstance* other,int count){purchaseStage="ready";Need(enabled&&!fault&&count==0&&Quiet()&&!shop&&!purchase&&releases.empty()&&market);purchaseStage="selection";const auto slot=Integer(Get("buyedhouse"));const auto found=std::find_if(market->offers.begin(),market->offers.end(),[&](const auto& o){return o.slot==slot;});Need(found!=market->offers.end());purchaseStage="native_catalog";const char* captureStage="initial";const auto local=pc::Capture(*engine,thread,&captureStage);if(!local){purchaseStage=captureStage;Need(false);}purchaseStage="catalog_fingerprint";Need(local->fingerprint==market->catalog.fingerprint);purchaseStage="catalog_price";Need(local->priceBuilding==market->catalog.priceBuilding);purchaseStage="availability";Need(std::find(market->availability.unavailableOffers.begin(),market->availability.unavailableOffers.end(),found->id)==market->availability.unavailableOffers.end());
  purchaseStage="dialog";Need(quote&&buyDialog>=0&&BuyDialog()==buyDialog);
  const auto selected=*quote;quote.reset();
  purchaseStage="quoted_offer";Need(selected.generation==market->generation&&selected.offer==*found);
  Purchase p;p.request=Random();p.offer=*found;p.generation=market->generation;purchaseStage="callback_context";Instance(self);Instance(other);p.self=character->controller;p.other=character->controller;purchaseStage="controller";Need(Instance(p.self));purchaseStage="native_price";p.price=Price(self,other,p.offer.slot);
  purchaseStage="quoted_price";Need(p.price==selected.price);
  purchaseStage="funds";Need(Number(Get("money"))>=p.price);purchaseStage="owned_rows";Need(Houses()==ownership.size());purchaseStage="journal";Journal(p,"requested");purchase=p;PublishHouseReady(false);Log("purchase_requested slot="+std::to_string(slot)+" native_effect=0");Status("Reserving this property with the host...");}
 void PollPurchase(){if(!purchase)return;auto& p=*purchase;
  if(p.phase==Phase::Confirm&&p.wire&&DevelopmentHold("confirm_receipt"))return;
  if(p.wire){const auto result=session->TakeNativeActionResultFor(p.wire);if(!result)return;p.wire=0;Need(Current()&&Same(character->affinity,result->source));if(result->delivery!=game::NativeActionDelivery::Receipt)return;
   if(const auto error=clientcustody::ReadError(result->json)){Need(p.phase==Phase::Reserve);Journal(p,"cancelled");purchase.reset();nextCatalog=0;Status("That property is no longer available.");return;}
   const auto a=pc::ReadAllocation(result->json,character->affinity.remoteWorld,character->affinity.player,character->affinity.incarnation);Need(a&&a->request==p.request&&a->offer==p.offer.id&&a->generation==p.generation&&a->slot==p.offer.slot&&a->fingerprint==p.offer.fingerprint);
   if(p.phase==Phase::Reserve){Need(a->state==custody::PropertyState::Reserved);p.allocation=a;Journal(p,"reserved");p.phase=Phase::Apply;}
   else{Need(p.allocation&&a->id==p.allocation->id);if(p.phase==Phase::Confirm){Need(a->state==custody::PropertyState::Owned);Journal(p,"confirmed");Log("purchase_confirmed slot="+std::to_string(p.offer.slot)+" native_original_calls=1");Status("Property purchased.");}else{Need(p.phase==Phase::Cancel&&a->state==custody::PropertyState::Released);Journal(p,"cancelled");Status("The offer changed before purchase. Please select it again.");}purchase.reset();nextCatalog=0;return;}
  }
  if(p.phase==Phase::Apply){if(DevelopmentHold()||!Quiet())return;auto* self=Instance(p.self);auto* other=Instance(p.other);const auto local=pc::Capture(*engine,thread);if(!self||!other||!local||!market||local->fingerprint!=market->catalog.fingerprint||local->priceBuilding!=market->catalog.priceBuilding||Price(self,other,p.offer.slot)!=p.price||Number(Get("money"))<p.price){p.phase=Phase::Cancel;}
   else{
    Need(p.allocation&&Houses()==ownership.size());
    const auto before=Houses();const auto selection=Get("buyedhouse");
    Set("buyedhouse",RValue(p.offer.slot));Journal(p,"attempted");
    RValue out;auto& returned=originals[0](self,other,out,0,nullptr);
    Set("buyedhouse",selection);
    Need(&returned==&out&&out.m_Kind==VALUE_UNDEFINED&&Houses()==before+1);
    ownership.push_back(p.allocation->id);SaveOwnership();Journal(p,"applied");
    p.phase=Phase::Checkpoint;
    MarkMutation();
    Log("purchase_native_applied slot="+std::to_string(p.offer.slot)+" native_original_calls=1");
    return;
   }
  }
  if(p.phase==Phase::Checkpoint){
   if(DevelopmentHold("after_apply"))return;
   if(!Nonzero(p.checkpoint)){
    if(!Quiet()||!HostAdvanced())return;
    Need(p.allocation&&!ownership.empty()&&ownership.back()==p.allocation->id&&Houses()==ownership.size()
     &&Get("stonks_mp_property_ownership").ToString()==OwnershipValue());
   }
   if(!EnsureCheckpoint(p.checkpoint,"purchase_checkpoint_requested native_original_calls=1"))return;
   Journal(p,"checkpointed");p.phase=Phase::Confirm;Log("purchase_native_checkpoint_committed native_original_calls=1");
  }
  if(p.phase==Phase::Confirm&&DevelopmentHold("after_checkpoint"))return;
  if(p.wire)return;std::string request;if(p.phase==Phase::Reserve)request="{\"kind\":\"property_reserve\",\"incarnation\":"+std::to_string(character->affinity.incarnation)+",\"offer\":\""+pc::KeyHex(p.offer.id)+"\",\"request\":\""+pc::KeyHex(p.request)+"\"}";
  else if(p.phase==Phase::Confirm||p.phase==Phase::Cancel){Need(p.allocation.has_value());request="{\"kind\":\""+std::string(p.phase==Phase::Confirm?"property_confirm":"property_release")+"\",\"incarnation\":"+std::to_string(character->affinity.incarnation)+",\"allocation\":\""+pc::KeyHex(p.allocation->id)+"\""+(p.phase==Phase::Cancel?",\"reason\":1}":"}");}if(!request.empty())if(const auto id=session->SubmitNativeAction(request))p.wire=*id;
 }
 bool Durable(const Key& ticket)const{
  return Nonzero(ticket)&&callbacks.checkpointCommitted&&callbacks.checkpointCommitted(*character,ticket);
 }
 // A local engine step alone says nothing about the link. Start the blocking
 // serializer after another authenticated host frame, or via ResumeProperty
 // after the same owner has rejoined. Never resubmit the native mutation.
 void MarkMutation(){
  const auto world=callbacks.world();
  mutationSequence=world?world->sequence:0;
 }
 bool HostAdvanced()const{
  const auto world=callbacks.world();
  return world&&world->world==character->affinity.remoteWorld&&world->sequence>mutationSequence;
 }
 bool EnsureCheckpoint(Key& ticket,const char* message){
  Need(callbacks.beginCheckpoint&&callbacks.checkpointCommitted);
  if(!Nonzero(ticket)){
   const auto generation=callbacks.beginCheckpoint(*character);
   if(!generation)return false;
   Need(Nonzero(*generation));ticket=*generation;Log(message);
  }
  return Durable(ticket);
 }
 void ResumeProperty(){
  Need(!shop&&Houses()==ownership.size()&&Get("stonks_mp_property_ownership").ToString()==OwnershipValue());
  if(purchase){
   // Convert only after reauthentication. Draining can run multiple times
   // while the old connection stops. No native buy callback is retained.
   auto& p=*purchase;
   Need(!p.wire&&recoveries.empty()&&releases.empty()&&Nonzero(p.request)&&Nonzero(p.offer.id));
   const Key id=p.allocation?p.allocation->id:Key{};
   if(p.allocation)Need(Nonzero(id)&&p.allocation->state==custody::PropertyState::Reserved);
   const bool owned=Nonzero(id)&&std::find(ownership.begin(),ownership.end(),id)!=ownership.end();
   // Native mutation and starting its save can be frames apart. While the
   // calendar is frozen, finish that save without re-entering the buy body.
   if(p.phase==Phase::Checkpoint){
    Need(owned);
    if(!EnsureCheckpoint(p.checkpoint,"purchase_reconnected_checkpoint_requested native_replay=0"))return;
   }
   const auto action=recovery::InterruptedPurchase(p.phase,p.allocation.has_value(),owned,Nonzero(p.checkpoint),Durable(p.checkpoint));
   Need(action!=recovery::RestoredAction::Fence);
   if(p.phase==Phase::Checkpoint)Journal(p,"checkpointed");
   const auto& a=character->affinity;
   recovery::Record record{a.remoteWorld,a.player,p.request,p.offer.id,id,a.incarnation,p.generation,
     owned?"checkpointed":p.allocation?"reserved":"requested"};
   recoveries.push_back({record,p.allocation,0,action});
   purchase.reset();
  }
  if(!recoveries.empty()){
   const bool paid=recoveries.front().action==recovery::RestoredAction::Confirm;
   PollRecovery();
   if(recoveries.empty())Status(paid?"Property purchased.":"Property reservation cancelled. No charge.");
   return;
  }
  Need(releases.size()==1);
  auto& r=releases.front();
  Need(!r.cancel&&!r.restored&&Nonzero(r.id)&&Nonzero(r.request));
  Need(std::find(ownership.begin(),ownership.end(),r.id)==ownership.end());
  if(!r.checkpointed){
   if(!EnsureCheckpoint(r.checkpoint,"sale_reconnected_checkpoint_requested native_replay=0"))return;
   ReleaseJournal(r,"checkpointed");r.checkpointed=true;
  }else Need(Durable(r.checkpoint));
  PollRelease();
  if(releases.empty())Status("Property sold.");
 }
 void PollRelease(){if(releases.empty()||purchase)return;auto& r=releases.front();
  if(!r.cancel&&!r.checkpointed){
   if(!r.restored&&DevelopmentHold("after_delete"))return;
   if(!r.restored&&(!Quiet()||(!Nonzero(r.checkpoint)&&!HostAdvanced())||!EnsureCheckpoint(r.checkpoint,"sale_checkpoint_requested native_replay=0")))return;
   ReleaseJournal(r,"checkpointed");r.checkpointed=true;Log("sale_native_checkpoint_committed native_replay=0");
  }
  if(!r.restored&&!r.cancel&&DevelopmentHold("after_sale_checkpoint"))return;
  if(r.wire&&DevelopmentHold("release_receipt"))return;
  if(r.wire){const auto result=session->TakeNativeActionResultFor(r.wire);if(!result)return;r.wire=0;Need(Current()&&Same(character->affinity,result->source));if(result->delivery!=game::NativeActionDelivery::Receipt)return;
   const auto a=pc::ReadAllocation(result->json,character->affinity.remoteWorld,character->affinity.player,character->affinity.incarnation);Need(a&&a->id==r.id&&(r.cancel?a->state==custody::PropertyState::Owned:(a->state==custody::PropertyState::Released&&a->release==custody::PropertyRelease::Sold)));
   ReleaseJournal(r,r.cancel?"cancelled":"released");const auto restored=r.restored,cancel=r.cancel;releases.pop_front();nextCatalog=0;
   Log(cancel?"unsaved_sale_recovery_cancelled native_original_calls=0 financial_writes=0":restored?"saved_sale_recovery_released native_original_calls=0 financial_writes=0":"market_house_returned native_delete_observed=1 native_save_committed=1");return;
  }
  const auto kind=r.cancel?"property_confirm":"property_release";if(const auto id=session->SubmitNativeAction("{\"kind\":\""+std::string(kind)+"\",\"incarnation\":"+std::to_string(character->affinity.incarnation)+",\"allocation\":\""+pc::KeyHex(r.id)+"\""+(r.cancel?"}":",\"reason\":2}")))r.wire=*id;
 }
 void Tick(DWORD t){Need(t&&t==GetCurrentThreadId()&&(!thread||thread==t));thread=t;stage="install";if(!Install()||fault||session->Hosting())return;const auto current=callbacks.character?callbacks.character():std::nullopt;const auto join=session->GetJoinBootstrap();if(!current||!join||!Same(current->affinity,*join))return;stage="character_binding";
  if(!character||current->affinity.remoteWorld!=character->affinity.remoteWorld||current->affinity.player!=character->affinity.player||current->affinity.incarnation!=character->affinity.incarnation||current->controller!=character->controller||current->localCreation.worldId!=character->localCreation.worldId)Bind(*current);else character=current;
  if(!Current())return;
  boundThisTick=true;
  if(!recoveries.empty()){stage="preapply_recovery";PollRecovery();return;}const auto count=Houses();Need(count>=ownership.size());if(count>ownership.size()){ownership.resize(count);SaveOwnership();}stage="catalog";ObserveQuote();ObserveShopDialog();if(catalogRequest)PollCatalog();RefreshQuote();if(shop){stage="shop";if(!catalogRequest)PollShop();return;}stage="purchase";PollPurchase();stage="release";PollRelease();stage="catalog";if(!catalogRequest&&!purchase&&releases.empty())PollCatalog();
 }
};
NativeClientProperties::NativeClientProperties(YYTKInterface* e,AurieModule* m,bool steam,game::NativeSessionBridge& s,Callbacks c):impl_(std::make_unique<Impl>(e,m,steam,s,std::move(c))){}
NativeClientProperties::~NativeClientProperties(){if(impl_->installed){impl_->enabled=false;impl_->callbacks={};impl_.release();}}
void NativeClientProperties::Tick(DWORD t)noexcept{
 auto& s=*impl_;
 try{
  s.boundThisTick=false;
  s.Tick(t);
  // A deferred Yes can run delete_house. Keep it out of another native
  // purchase, sale, save or character handoff.
  s.PublishHouseReady(s.boundThisTick&&Quiescent()&&s.callbacks.quiet&&s.callbacks.quiet());
 }catch(...){
  if(!s.fault){
   s.fault=true;
   try{s.PublishHouseReady(false);s.Log(std::string("recovery_fence=1 stage=")+s.stage+" native_replay_forbidden=1");}catch(...){}
  }
 }
}
bool NativeClientProperties::Quiescent()const noexcept{return !impl_->fault&&!impl_->shop&&!impl_->purchase&&impl_->releases.empty()&&impl_->recoveries.empty();}
NativeClientProperties::Disconnect NativeClientProperties::DrainDisconnectedRequests(const game::JoinBootstrap& owner)noexcept{try{
 auto& s=*impl_;
 if(!s.thread||GetCurrentThreadId()!=s.thread||s.fault||!s.recoveries.empty())return Disconnect::Reload;
 if(s.catalogRequest&&!s.session->TakeNativeActionResultFor(s.catalogRequest))return Disconnect::Waiting;
 s.catalogRequest=0;s.requestingFacilities=false;s.assembly.reset();s.nextPage=0;
 s.nextCatalog=s.retryFacilities=0;s.facilitiesDay=-1;
 if(!s.shop&&!s.purchase&&s.releases.empty())return Disconnect::Ready;
 if(!s.character||!Same(s.character->affinity,owner)||s.nestedArt)return Disconnect::Reload;
 if(unsigned(s.shop.has_value())+unsigned(s.purchase.has_value())+s.releases.size()!=1)return Disconnect::Reload;
 auto& wire=s.shop?s.shop->wire:s.purchase?s.purchase->wire:s.releases.front().wire;
 if(wire){
  const auto old=s.session->TakeNativeActionResultFor(wire);
  if(!old)return Disconnect::Waiting;
  if(old->source!=owner)return Disconnect::Reload;
  wire=0;
 }
 if(!s.shop)return Disconnect::Checkout;
 auto& p=*s.shop;
 if(p.restoring||!Nonzero(p.order)||!p.mask||(p.acquired&~p.mask))return Disconnect::Reload;
 // The original grant may have reached the host, even when its response
 // was lost. Cancel unpaid holds. For a paid order only repeat settlement
 // with the exact subset that made it into the native save.
 if(p.acquired){
  if(!p.finishing||!s.Durable(p.checkpoint))return Disconnect::Reload;
  const auto receipt=s.prefix+pc::KeyHex(p.order)+":"+std::to_string(p.acquired);
  if(s.Get("stonks_mp_shop_receipt").ToString()!=receipt)return Disconnect::Reload;
  p.saveRequired=false;
 }else if(p.saveRequired||Nonzero(p.checkpoint))return Disconnect::Reload;
 p.finishing=true;
 return Disconnect::Checkout;
}catch(...){return Disconnect::Reload;}}
bool NativeClientProperties::ContinueCheckout(DWORD t)noexcept{try{
 auto& s=*impl_;
 if(!t||t!=s.thread||t!=GetCurrentThreadId()||s.fault||!s.Current())return false;
 if(!s.shop){s.ResumeProperty();return true;}
 if(!s.shop->finishing||s.shop->restoring||s.shop->saveRequired)return false;
 const bool paid=s.shop->acquired!=0;
 s.PollShop();
 if(!s.shop){
  s.Log(std::string("shop_reconnected paid=")+(paid?"1":"0")+" native_replay=0");
  if(!paid)s.Status("Purchase cancelled after disconnect. No charge.");
 }
 return true;
}catch(...){return false;}}
bool NativeClientProperties::FacilitiesReady(const custody::Key& world,double day)const noexcept{
 return impl_->character&&impl_->character->affinity.remoteWorld==world&&impl_->facilitiesDay==day;
}
bool NativeClientProperties::CheckpointSafe()const noexcept{return !impl_->fault&&(!impl_->shop||impl_->shop->finishing)&&impl_->recoveries.empty()&&(!impl_->purchase||impl_->purchase->phase==Impl::Phase::Checkpoint)&&(impl_->releases.empty()||(!impl_->purchase&&!impl_->releases.front().checkpointed&&!impl_->releases.front().cancel));}
bool NativeClientProperties::CanShutdown()const noexcept{return !impl_->installed;}
RValue& NativeClientProperties::Buy(CInstance* self,CInstance* other,RValue& out,int count,RValue** args){auto* s=static_cast<Impl*>(Active.load());if(!s||!s->originals[0])std::terminate();if(!s->enabled||GetCurrentThreadId()!=s->thread||s->session->Hosting()||!s->session->GetJoinBootstrap()||s->NativeOpening())return s->originals[0](self,other,out,count,args);out=RValue();try{s->Begin(self,other,count);}catch(...){s->Log(std::string("purchase_not_prepared stage=")+s->purchaseStage+" native_effect=0");try{s->Status(s->PurchaseFailure());}catch(...){}}return out;}
RValue& NativeClientProperties::Delete(CInstance* self,CInstance* other,RValue& out,int count,RValue** args){auto* s=static_cast<Impl*>(Active.load());if(!s||!s->originals[1])std::terminate();if(!s->enabled||GetCurrentThreadId()!=s->thread||s->session->Hosting()||!s->session->GetJoinBootstrap()||s->NativeOpening())return s->originals[1](self,other,out,count,args);
 bool observe=false;std::size_t index=0;Key id{};Impl::Release release;try{Need(!s->fault&&s->Current()&&!s->purchase&&s->recoveries.empty()&&count==1&&Memory(args,sizeof(*args))&&Memory(args[0],sizeof(RValue)));index=static_cast<std::size_t>(Integer(*args[0]));Need(index<s->ownership.size()&&s->Houses()==s->ownership.size());id=s->ownership[index];if(Nonzero(id)){release.id=id;release.request=Random();s->ReleaseJournal(release,"intent");}observe=true;}catch(...){s->fault=true;s->Log("delete_provenance_unavailable native_original_preserved=1");}
 auto& returned=s->originals[1](self,other,out,count,args);if(observe)try{Need(s->Houses()+1==s->ownership.size());s->ownership.erase(s->ownership.begin()+index);s->SaveOwnership();if(Nonzero(id)){Need(s->releases.size()<10000);s->releases.push_back(release);s->MarkMutation();s->PublishHouseReady(false);}s->Log(Nonzero(id)?"market_delete_observed return_pending=1":"grant_delete_observed shared_supply_change=0");}catch(...){s->fault=true;s->Log("delete_readback_failed replay_forbidden=1");}return returned;
}
}
