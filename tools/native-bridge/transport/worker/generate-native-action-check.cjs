// Tests the actual native action methods/dispatch/reset and Meow submission
// block with detached engine/worker effects. TLS/worker handlers have their own
// real no-socket tests. No production source is changed or reimplemented here.
const fs=require('node:fs'),path=require('node:path');
const root=path.resolve(__dirname,'../..');
const s=fs.readFileSync(path.join(root,'src/native-session-bridge.cpp'),'utf8');
function chunk(a,b){const start=s.indexOf(a),end=s.indexOf(b,start);if(start<0||end<0)throw Error('Native action source markers changed: '+a);return s.slice(start,end);}
const reset=chunk('    void ResetBootstrap(){','    void RequestBootstrap(){');
const bootstrap=chunk('    void RequestBootstrap(){','    void InitializeReceipts()');
const deliver=chunk('    void SendFriendRequest(){','    void Command(std::string& command,');
const getter=chunk('std::optional<JoinBootstrap> NativeSessionBridge::GetJoinBootstrap()const{','bool NativeSessionBridge::SetNativeWorldHandlers');
const methods=chunk('std::optional<std::uint64_t> NativeSessionBridge::SubmitNativeAction(','bool NativeSessionBridge::InitializeFreshActors');
const meow=chunk('        auto action = Take("stonks_mp_native_action_payload"','        auto world = Take("stonks_mp_native_public_world"');
const safe=chunk('bool SafeWorldJson(std::string_view text) {','const char* Note(');
const hex=chunk('void AppendHex(','bool Port(');
const output=String.raw`
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "native-session-bridge.hpp"
#include "actor-bootstrap-protocol.hpp"
#include "session-worker.hpp"
#include "native-world-queue.hpp"
#include "native-day-history.hpp"
#include "player-connection-store.hpp"
#include "player-friends.hpp"
#include <charconv>
#include <cmath>
#include <iostream>
#include <map>
#include <stdexcept>
namespace stonks::transport { Credential::~Credential(){SecureZeroMemory(key.data(),key.size());} }
namespace stonks::game {
namespace net=stonks::transport;
constexpr std::uint64_t MaxExactRevision=net::MaxExactRequestId;
${safe}
${hex}
bool BoundedWorldJson(std::string_view text){return !text.empty()&&text.size()<=net::MaxWorldBytes&&SafeWorldJson(text);}
constexpr int VALUE_STRING=1;
struct RValue {int m_Kind=0;double number=0;std::string text;RValue()=default;RValue(double n):number(n){}RValue(const char* s):m_Kind(VALUE_STRING),text(s){}RValue(std::string s):m_Kind(VALUE_STRING),text(std::move(s)){}bool IsNumberConvertible()const{return m_Kind!=VALUE_STRING;}double ToDouble()const{return number;}std::string ToString()const{return text;}};
struct Submission {net::SessionId session{};std::uint64_t id=0;std::string json;};
struct FakeWorker {net::Status status;std::vector<Submission> submitted;net::ActionResult admission=net::ActionResult::Queued;bool stopped=false;
 net::Status GetStatus()const{return status;}net::ActionResult SubmitGuestAction(const net::SessionId& session,std::uint64_t id,std::string json){if(admission==net::ActionResult::Queued)submitted.push_back({session,id,std::move(json)});return admission;}void Stop(){stopped=true;}};
struct Fixture {
 DWORD pumpThread=GetCurrentThreadId();std::string role="guest";bool ready=true,closing=false;
 SessionApplicationKey joinIdentity{};std::optional<JoinBootstrap> joinBootstrap;
 std::optional<JoinBootstrap> continuing;
 std::optional<friends::Roster> friendRoster;
 std::uint64_t friendRequest=0,friendGeneration=0;
 net::SessionId friendSession{};
 std::optional<net::JoinOptions> pendingJoinCredential;std::optional<playerconnection::Record> reconnectPin;bool connectionRememberAttempted=false;
 std::uint64_t replacementBaselineIncarnation=0;NativeWorldConsumer worldConsumer;NativeWorldOrder worldOrder;
 FakeWorker worker;std::uint64_t localPendingAction=0,lastSubmittedAction=0,bootstrapPendingAction=0,nativePendingAction=0,localPendingGeneration=0;
 std::optional<JoinBootstrap> nativePendingSource;std::optional<NativeActionResult> nativeActionResult;net::SessionId localPendingSession{};
 bool bootstrapRefreshRequested=false,bootstrapWaitingForWorld=true,bootstrapClearPending=false;
 std::optional<net::Event> pendingNativeWorld;std::uint64_t deliveredNativeWorld=0,publishedNativeWorld=0,hostGameSeconds=0;int hostCivilDay=0;bool firstNativeWorldReported=false;
 detail::NativeWorldQueue<net::Event> orderedNativeWorlds;
 dayhistory::Archive publicDays;
 std::map<net::Identity,dayhistory::Archive> historyViews;
 std::uint64_t pendingPageRequest=0,pendingStockRequest=0;
 std::map<std::string,RValue> globals;std::function<void(const std::string&)> log=[](auto&){};
 std::function<void(const net::Event&)> deliver;std::function<void()> reset,bootstrap,meow;
 void Set(const char* n,RValue v){globals.insert_or_assign(n,std::move(v));}RValue Read(const char* n){return globals[n];}
 std::string Take(const char* n,std::size_t bound){auto v=globals[n].text;globals[n]=RValue("");return v.size()<=bound?v:std::string{};}
};
Fixture* fixture=nullptr;
struct NativeSessionBridge::Impl:Fixture {
${reset}
${bootstrap}
 void Failure(net::Reason){ready=false;ResetBootstrap();}
${deliver}
 void Meow(){
${meow}
 }
};
NativeSessionBridge::NativeSessionBridge(YYTK::YYTKInterface*,std::uint8_t,const std::filesystem::path&,std::function<void(const std::string&)>,std::function<bool()>):impl_(std::make_unique<Impl>()){
 fixture=impl_.get();fixture->deliver=[this](const net::Event& e){impl_->DeliverAction(e);};fixture->reset=[this]{impl_->ResetBootstrap();};fixture->bootstrap=[this]{impl_->RequestBootstrap();};fixture->meow=[this]{impl_->Meow();};
}
NativeSessionBridge::~NativeSessionBridge()=default;
${getter}
${methods}
}
namespace {
using namespace stonks::game;namespace net=stonks::transport;unsigned checks=0,failed=0;
void Check(bool v,const char* label){++checks;if(!v){++failed;std::cerr<<"FAIL "<<label<<'\n';}}
struct Case {
 NativeSessionBridge bridge{nullptr,1,{},[](auto&){}};Fixture& f=*fixture;JoinBootstrap source;
 Case(){source.session[0]=1;source.player[0]=2;source.connectionGeneration=7;auto& p=source.permit;p.world[0]=3;p.player=source.player;p.host[0]=4;p.configurationRevision=p.creationEpoch=p.incarnation=1;p.startingCash=250000;p.companyCount=12;p.playerLimit=4;
 f.joinIdentity=source.player;f.joinBootstrap=source;f.worker.status.running=f.worker.status.ready=true;f.worker.status.sessionId=source.session;f.worker.status.peers.push_back({source.player,net::Adapter::Steam,7});}
 net::Event Event(net::EventType type,std::uint64_t id,std::string json="{\"kind\":\"fixture\"}"){net::Event e;e.type=type;e.sessionId=source.session;e.connectionGeneration=7;e.requestId=id;e.messageType=net::MessageType::ActionRequest;e.actionJson=std::move(json);return e;}
 void Meow(std::uint64_t id){f.Set("stonks_mp_native_action_payload",RValue("{\"kind\":\"meow_fixture\"}"));f.Set("stonks_mp_native_action_id",RValue(static_cast<double>(id)));f.Set("stonks_mp_native_action_session",RValue(Hex(source.session.data(),source.session.size())));f.meow();}
};
void Flow(){Case t;auto& f=t.f;const auto id=t.bridge.SubmitNativeAction("{\"kind\":\"native_fixture\"}");Check(id&&*id==1,"native first ID queued");Check(f.localPendingAction==1&&f.localPendingGeneration==7&&f.localPendingSession==t.source.session&&f.nativePendingAction==1,"native source and shared pending binding");Check(f.worker.submitted.size()==1&&f.worker.submitted[0].session==t.source.session,"native submits authenticated session");Check(!t.bridge.SubmitNativeAction("{}"),"native one in flight");f.bootstrapRefreshRequested=true;f.bootstrap();Check(f.worker.submitted.size()==1,"bootstrap waits for native flight");t.Meow(2);Check(f.worker.submitted.size()==1&&f.localPendingAction==1,"Meow waits for native flight");f.globals.erase("stonks_mp_native_action_result");const auto receipt=t.Event(net::EventType::ActionReceipt,1);f.deliver(receipt);
 Check(f.nativeActionResult&&f.nativeActionResult->delivery==NativeActionDelivery::Receipt&&f.nativeActionResult->json==receipt.actionJson,"native exact receipt retained");Check(!f.globals.contains("stonks_mp_native_action_result"),"native receipt exclusively native mailbox");Check(!f.localPendingAction&&!f.nativePendingAction&&!f.localPendingGeneration,"native delivery clears exact flight");Check(!t.bridge.SubmitNativeAction("{}"),"unread native result blocks replacement");const auto result=t.bridge.TakeNativeActionResult();Check(result&&result->source.session==t.source.session&&result->source.player==t.source.player&&result->source.connectionGeneration==7&&result->requestId==1,"native result exact source returned");Check(!t.bridge.TakeNativeActionResult(),"native result consumed once");
 f.bootstrap();Check(f.worker.submitted.size()==2&&f.bootstrapPendingAction==2&&f.localPendingGeneration==7,"bootstrap shares next counter and generation");Check(!t.bridge.SubmitNativeAction("{}"),"bootstrap blocks native flight");const auto permit=EncodeNativeClientPermit(t.source.permit);Check(permit.has_value(),"fixture permit valid");if(permit)f.deliver(t.Event(net::EventType::ActionReceipt,2,*permit));Check(!f.localPendingAction&&!f.nativeActionResult&&f.joinBootstrap.has_value(),"bootstrap routed separately");const auto next=t.bridge.SubmitNativeAction("{}");Check(next&&*next==3,"native counter follows bootstrap");f.deliver(t.Event(net::EventType::ActionFailed,3));const auto unknown=t.bridge.TakeNativeActionResult();Check(unknown&&unknown->delivery==NativeActionDelivery::OutcomeUnknown&&unknown->json.empty(),"failure is unknown never rejection/refund");
}
void Stale(){for(unsigned mode=0;mode<5;++mode){Case t;auto& f=t.f;const auto id=t.bridge.SubmitNativeAction("{}");Check(id.has_value(),"stale fixture native queued");auto event=t.Event(mode==4?net::EventType::ActionFailed:net::EventType::ActionReceipt,*id);if(mode==0)event.connectionGeneration=6;else if(mode==1)event.sessionId[1]=1;else if(mode==2)event.requestId++;else event.connectionGeneration=0;event.actionJson="malformed stale payload";f.deliver(event);Check(f.localPendingAction==*id&&f.nativePendingAction==*id&&!f.nativeActionResult,"stale reply cannot clear/replace pending");Check(!f.globals.contains("stonks_mp_native_action_result")&&!f.worker.stopped,"stale reply discarded before parse and Meow dispatch");f.bootstrapRefreshRequested=true;f.bootstrap();Check(f.worker.submitted.size()==1,"stale reply cannot open concurrent bootstrap");f.deliver(t.Event(net::EventType::ActionReceipt,*id));Check(f.nativeActionResult&&f.nativeActionResult->delivery==NativeActionDelivery::Receipt,"real reply still accepted after stale");const auto saved=f.nativeActionResult->json;f.deliver(event);Check(f.nativeActionResult->json==saved&&!f.globals.contains("stonks_mp_native_action_result"),"stale cannot overwrite retained result");}}
void Reset(){Case t;auto& f=t.f;const auto id=t.bridge.SubmitNativeAction("{}");Check(id.has_value(),"reset fixture queued");f.ready=false;f.reset();Check(f.nativeActionResult&&f.nativeActionResult->delivery==NativeActionDelivery::OutcomeUnknown&&f.nativeActionResult->requestId==*id&&f.nativeActionResult->json.empty(),"reset retains unknown source outcome");Check(!f.nativePendingAction&&!f.nativePendingSource&&!f.joinBootstrap,"reset clears live native source");f.reset();Check(f.nativeActionResult&&f.nativeActionResult->requestId==*id,"repeat reset preserves unknown");const auto before=*f.nativeActionResult;auto late=t.Event(net::EventType::ActionReceipt,*id);f.deliver(late);Check(f.nativeActionResult->delivery==before.delivery&&f.nativeActionResult->json.empty(),"late after reset cannot replace unknown");Check(!f.globals.contains("stonks_mp_native_action_result"),"late native receipt never leaks to Meow");f.pumpThread++;Check(!t.bridge.TakeNativeActionResult()&&f.nativeActionResult.has_value(),"wrong thread cannot consume unknown");f.pumpThread=GetCurrentThreadId();const auto unknown=t.bridge.TakeNativeActionResult();Check(unknown&&unknown->source.player==t.source.player&&unknown->source.connectionGeneration==7,"unknown source survives disconnect");}
void Admission(){Case t;auto& f=t.f;Check(!t.bridge.SubmitNativeAction("not JSON")&&f.worker.submitted.empty(),"malformed native request not queued");f.worker.admission=net::ActionResult::QueueFull;Check(!t.bridge.SubmitNativeAction("{}")&&!f.lastSubmittedAction&&!f.localPendingAction&&!f.nativePendingAction,"worker refusal does not advance counters");f.worker.admission=net::ActionResult::Queued;f.lastSubmittedAction=net::MaxExactRequestId;Check(!t.bridge.SubmitNativeAction("{}"),"exhausted request counter rejected");f.lastSubmittedAction=0;t.Meow(1);Check(f.localPendingAction==1&&f.localPendingGeneration==7,"Meow retains its actual generation");Check(!t.bridge.SubmitNativeAction("{}"),"Meow flight blocks native");f.deliver(t.Event(net::EventType::ActionReceipt,1));Check(f.globals.contains("stonks_mp_native_action_result")&&!f.nativeActionResult,"Meow receipt stays Meow");const auto next=t.bridge.SubmitNativeAction("{}");Check(next&&*next==2,"native counter follows Meow admission");}
void MalformedAndRetained(){Case t;auto& f=t.f;const auto id=t.bridge.SubmitNativeAction("{}");f.deliver(t.Event(net::EventType::ActionReceipt,*id,"not JSON"));Check(f.worker.stopped&&f.nativeActionResult&&f.nativeActionResult->delivery==NativeActionDelivery::OutcomeUnknown,"malformed native response preserves unknown");Check(!f.nativeActionResult->json.size(),"malformed response never forwarded as receipt");Case kept;const auto next=kept.bridge.SubmitNativeAction("{}");kept.f.deliver(kept.Event(net::EventType::ActionReceipt,*next));kept.f.ready=false;kept.f.reset();const auto receipt=kept.bridge.TakeNativeActionResult();Check(receipt&&receipt->delivery==NativeActionDelivery::Receipt,"already retained receipt survives reset");}
}
void FilteredConsumption(){Case t;auto& f=t.f;const auto id=t.bridge.SubmitNativeAction("{}");Check(id.has_value(),"filtered owner request admitted");
 Check(!t.bridge.TakeNativeActionResultFor(*id),"filtered no result remains empty");f.deliver(t.Event(net::EventType::ActionReceipt,*id));
 Check(!t.bridge.TakeNativeActionResultFor(0)&&f.nativeActionResult.has_value(),"zero consumer retains receipt");
 Check(!t.bridge.TakeNativeActionResultFor(*id+1)&&f.nativeActionResult.has_value(),"other coordinator cannot consume receipt");
 f.pumpThread++;Check(!t.bridge.TakeNativeActionResultFor(*id)&&f.nativeActionResult.has_value(),"filtered wrong thread retains receipt");f.pumpThread=GetCurrentThreadId();
 const auto own=t.bridge.TakeNativeActionResultFor(*id);Check(own&&own->requestId==*id&&own->delivery==NativeActionDelivery::Receipt,"exact coordinator consumes own receipt");Check(!t.bridge.TakeNativeActionResultFor(*id),"filtered owner consumes once");
 Case pending;const auto next=pending.bridge.SubmitNativeAction("{}");pending.f.reset();
 Check(!pending.bridge.TakeNativeActionResultFor(*next+1)&&pending.f.nativeActionResult.has_value(),"other coordinator retains disconnected unknown");
 const auto unknown=pending.bridge.TakeNativeActionResultFor(*next);Check(unknown&&unknown->delivery==NativeActionDelivery::OutcomeUnknown&&unknown->source.player==pending.source.player,"filtered owner receives exact unknown source");}
void SavedIdentityPins(){for(unsigned bad=0;bad<5;++bad){Case t;auto& f=t.f;f.joinBootstrap.reset();f.localPendingAction=f.bootstrapPendingAction=9;f.localPendingSession=t.source.session;f.localPendingGeneration=7;
 stonks::playerconnection::Record saved;saved.world=t.source.permit.world;saved.session=t.source.session;saved.host=t.source.permit.host;saved.player.identity=t.source.player;saved.player.key.fill(77);saved.address="127.0.0.1";saved.port=49327;
 if(bad==1)saved.world[1]^=1;if(bad==2)saved.session[1]^=1;if(bad==3)saved.host[1]^=1;if(bad==4)saved.player.identity[1]^=1;f.reconnectPin=std::move(saved);
 const auto permit=EncodeNativeClientPermit(t.source.permit);Check(permit.has_value(),"saved identity fixture permit valid");if(!permit)continue;f.deliver(t.Event(net::EventType::ActionReceipt,9,*permit));
 if(!bad){Check(f.joinBootstrap.has_value()&&f.ready&&!f.worker.stopped,"matching saved authority admitted");}
 else{Check(!f.joinBootstrap&&!f.ready&&f.worker.stopped,"changed saved authority stops before bootstrap delivery");Check(f.globals["stonks_mp_native_actor_bootstrap"].text.empty(),"mismatched authority never reaches GML/bootstrap consumer");}
}}
void History(){
 for(bool refresh:{false,true}){
  Case t;auto& f=t.f;
  const auto id=t.bridge.SubmitNativeAction(stonks::dayhistory::Request(200,0));
  Check(id&&f.pendingPageRequest==*id,"history request bound to native action");
  f.bootstrapRefreshRequested=refresh;
  f.deliver(t.Event(net::EventType::ActionReceipt,1,std::string(stonks::dayhistory::Missing)));
  Check(!f.pendingPageRequest&&f.bootstrapRefreshRequested==refresh,"history does not request or cancel a permit refresh");
  Check(t.bridge.TakeNativeActionResultFor(1).has_value(),"history reply available once");
  f.historyViews[t.source.player].Observe(200,"closed");
  f.reset();
  Check(f.historyViews.empty(),"disconnect releases pinned market history");
 }
 for(bool refresh:{false,true}){
  Case t;auto& f=t.f;
  const auto page=t.bridge.SubmitNativeAction(R"({"kind":"property_catalog","incarnation":1,"generation":0,"page":0})");
  Check(page&&f.pendingPageRequest==*page,"listing page bound to native action");
  f.bootstrapRefreshRequested=refresh;
  f.deliver(t.Event(net::EventType::ActionReceipt,1,R"({"ok":false,"code":"property_catalog_changed"})"));
  Check(!f.pendingPageRequest&&f.bootstrapRefreshRequested==refresh,"listing retry preserves independent refresh");
  Check(t.bridge.TakeNativeActionResultFor(1).has_value(),"listing result available");
  const auto reserve=t.bridge.SubmitNativeAction(R"({"kind":"property_reserve","incarnation":1})");
  Check(reserve&&!f.pendingPageRequest,"reservation never classified as a page");
  f.deliver(t.Event(net::EventType::ActionReceipt,2,R"({"ok":true})"));
  Check(f.bootstrapRefreshRequested,"reservation still triggers permit refresh");
 }
}
void StockRefresh(){
 for(bool refresh:{false,true}){
  for(std::string kind:{"client_local_character","custody_status","custody_quote","custody_execute","custody_recover"}){
   Case t;auto& f=t.f;
   auto id=t.bridge.SubmitNativeAction(R"({"kind":")"+kind+R"(","incarnation":1})");
   Check(id&&f.pendingStockRequest==*id,"stock bound to current request");
   f.bootstrapRefreshRequested=refresh;
   const auto reply=kind=="custody_execute"||kind=="custody_recover"
    ?R"({"kind":"stock_custody_receipt","custodyCommitted":true,"walletValidated":false})"
    :R"({"ok":true,"kind":")"+kind+R"(","schema":1})";
   f.deliver(t.Event(net::EventType::ActionReceipt,2,reply));
   Check(f.pendingStockRequest==1,"stale stock reply cannot consume current request");
   f.deliver(t.Event(net::EventType::ActionReceipt,1,reply));
   Check(!f.pendingStockRequest&&f.bootstrapRefreshRequested==refresh,"stock preserves independent refresh");
   Check(t.bridge.TakeNativeActionResultFor(1).has_value(),"stock receipt retained for validation");
   f.bootstrap();
   Check(f.worker.submitted.size()==(refresh?2u:1u),"no extra bootstrap round trip");
  }
 }
 for(std::string kind:{"native_character_retire","custody_quote","custody_execute","custody_quote_unknown"}){
  Case t;auto& f=t.f;
  auto id=t.bridge.SubmitNativeAction(R"({"kind":")"+kind+R"(","incarnation":1})");
  Check(id.has_value(),"error or lifecycle action submitted");
  f.deliver(t.Event(net::EventType::ActionReceipt,1,kind=="custody_execute"
   ?R"({"kind":"stock_custody_receipt","custodyCommitted":false,"walletValidated":false})"
   :kind=="custody_quote"?R"({"ok":false,"code":"custody_permit_mismatch"})"
   :R"({"ok":true,"kind":"custody_quote","schema":1})"));
  Check(!f.pendingStockRequest&&f.bootstrapRefreshRequested,"errors and non-stock actions still refresh");
 }
}
int main(){try{Flow();History();StockRefresh();Stale();Reset();Admission();MalformedAndRetained();FilteredConsumption();SavedIdentityPins();std::cout<<"native action bridge checks "<<(failed?"FAILED ":"PASS ")<<checks<<" failures="<<failed<<" (actual methods, detached worker/engine effects)\n";return failed?1:0;}catch(const std::exception& e){std::cerr<<"native action fixture failed: "<<e.what()<<'\n';return 1;}catch(...){std::cerr<<"native action fixture failed\n";return 1;}}
`;
const build=path.join(root,'build/join-routing-check');fs.mkdirSync(build,{recursive:true});fs.writeFileSync(path.join(build,'native-action-check.cpp'),output);
console.log('Generated actual native action/reset/Meow methods with detached effects');
