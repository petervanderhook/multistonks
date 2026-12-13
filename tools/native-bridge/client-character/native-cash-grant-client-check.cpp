#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "native-cash-grant-client.hpp"
#include <iostream>
#include <stdexcept>
namespace g=stonks::game;namespace c=stonks::cashgrant;namespace n=stonks::clientcharacter;namespace l=stonks::ledger;
namespace {
struct Effects {std::optional<g::JoinBootstrap> live;std::optional<g::NativeActionResult> reply;std::vector<std::string> requests;std::uint64_t next=0;};
Effects* effects=nullptr;
l::Key Key(unsigned char x){l::Key k{};k[0]=x;return k;}
unsigned checks=0;void Check(bool v,const char* message){++checks;if(!v)throw std::runtime_error(message);}
}
namespace stonks::game {
struct NativeSessionBridge::Impl:Effects{};
NativeSessionBridge::NativeSessionBridge(YYTK::YYTKInterface*,std::uint8_t,const std::filesystem::path&,std::function<void(const std::string&)>,std::function<bool()>)
    :impl_(std::make_unique<Impl>()){effects=impl_.get();}
NativeSessionBridge::~NativeSessionBridge()=default;
std::optional<JoinBootstrap> NativeSessionBridge::GetJoinBootstrap()const{return impl_->live;}
std::optional<std::uint64_t> NativeSessionBridge::SubmitNativeAction(std::string_view json){impl_->requests.emplace_back(json);return ++impl_->next;}
std::optional<NativeActionResult> NativeSessionBridge::TakeNativeActionResultFor(std::uint64_t id){if(!id||!impl_->reply||impl_->reply->requestId!=id)return {};auto r=std::move(impl_->reply);impl_->reply.reset();return r;}
}
namespace {
struct Case {
    g::NativeSessionBridge session{nullptr,1,{},[](auto&){}};Effects& io=*effects;c::NativeCashGrantClient client{session};g::JoinBootstrap source;n::JoinWorld join;
    Case(){source.session=Key(1);source.player=Key(2);source.connectionGeneration=7;auto& p=source.permit;p.world=Key(90);p.player=source.player;p.host=Key(3);p.configurationRevision=1;p.creationEpoch=12;p.incarnation=1;p.startingCash=750000;p.cashPreset=2;p.companyCount=12;p.playerLimit=4;
        auto& a=join.authority;a.session=source.session;a.player=source.player;a.remoteWorld=p.world;a.remoteHost=p.host;a.connectionGeneration=source.connectionGeneration;a.configurationRevision=p.configurationRevision;a.creationEpoch=p.creationEpoch;a.incarnation=p.incarnation;a.playerLimit=p.playerLimit;io.live=source;
    }
    void Bind(){client.Tick(GetCurrentThreadId());}
    void Reply(std::string text,g::NativeActionDelivery kind=g::NativeActionDelivery::Receipt){io.reply=g::NativeActionResult{source,io.next,kind,std::move(text)};}
};
c::Fact Fact(const std::filesystem::path& root){l::ReceiptStore db(root/"grant.sqlite3");Check(db.BeginSession(Key(1))==l::ResultCode::Committed,"grant fixture session");Check(db.AddActor(Key(2),"{\"state\":\"uninitialized\"}")==l::ResultCode::Committed,"grant fixture roster");Check(db.ConfigureOnboarding(Key(1),{Key(90),{1980,1,1},750000})==l::ResultCode::Committed,"grant fixture preset");
    const c::Context ctx{Key(1),Key(90),Key(2),1,12,1,750000};const auto result=c::Acquire(db,ctx,false);Check(result.fact.has_value(),"real immutable schema4 grant fixture");return *result.fact;
}
void Run(const c::Fact& fact){const auto wire=c::Encode(fact);Check(wire.has_value(),"actual grant codec");
    {Case t;Check(!t.client.Request(t.join)&&t.io.requests.empty(),"no native request before engine-thread bind");t.Bind();auto wrong=t.join;wrong.authority.remoteWorld[1]=1;Check(!t.client.Request(wrong)&&t.io.requests.empty(),"unmatched join cannot request grant");Check(t.client.Request(t.join)&&t.io.requests.size()==1,"authenticated grant request queued");Check(t.io.requests[0].find("native_cash_grant")!=std::string::npos&&t.io.requests[0].find("startingCash")==std::string::npos,"request contains no peer-selected cash");Check(t.client.Request(t.join)&&t.io.requests.size()==1,"inflight grant request not duplicated");
        t.Reply(*wire);++t.io.reply->requestId;t.client.Tick(GetCurrentThreadId());Check(t.io.reply.has_value()&&!t.client.Read(t.join),"foreign native coordinator result retained");--t.io.reply->requestId;t.client.Tick(GetCurrentThreadId());Check(t.client.Read(t.join)==fact&&!t.client.Failure(t.join),"only exact matching fact becomes available");Check(t.client.Request(t.join)&&t.io.requests.size()==1,"accepted fact not requested again");Check(!t.client.Read(wrong),"grant cannot cross world affinity");
        ++t.source.connectionGeneration;++t.join.authority.connectionGeneration;t.io.live=t.source;Check(!t.client.Read(t.join),"old connection fact unavailable after reconnect");Check(t.client.Request(t.join)&&t.io.requests.size()==2,"new authenticated connection reattests same durable grant");t.Reply(*wire);t.client.Tick(GetCurrentThreadId());Check(t.client.Read(t.join)==fact,"reconnect gets identical fact without local cash application");}
    {Case t;t.Bind();t.client.Request(t.join);t.Reply({},g::NativeActionDelivery::OutcomeUnknown);t.client.Tick(GetCurrentThreadId());Check(!t.client.Read(t.join)&&!t.client.Failure(t.join),"unknown grant outcome is not a rejection or applied cash");Check(!t.client.Request(t.join)&&t.io.requests.size()==1,"unknown outcome retry is paced");Sleep(510);Check(t.client.Request(t.join)&&t.io.requests.size()==2,"unknown outcome retries same semantic grant request");Check(t.io.requests[0]==t.io.requests[1],"delivery retry cannot change creation identity");t.Reply(*wire);t.client.Tick(GetCurrentThreadId());Check(t.client.Read(t.join)==fact,"unknown retry recovers immutable grant");}
    {Case t;t.Bind();t.client.Request(t.join);t.Reply("{\"ok\":false,\"code\":\"native_cash_grant_returning\"}");t.client.Tick(GetCurrentThreadId());Check(!t.client.Read(t.join)&&t.client.Failure(t.join).has_value(),"returning character cannot receive another applicable grant");Check(!t.client.Request(t.join)&&t.io.requests.size()==1,"returning character request stops before native creation");}
    {Case t;t.Bind();t.client.Request(t.join);t.Reply("{\"startingCash\":999999999}");t.client.Tick(GetCurrentThreadId());Check(!t.client.Read(t.join)&&t.client.Failure(t.join).has_value(),"unverified arbitrary cash response rejected");}
    {Case t;t.Bind();t.client.Request(t.join);t.Reply(*wire);++t.io.reply->source.connectionGeneration;t.client.Tick(GetCurrentThreadId());Check(!t.client.Read(t.join)&&t.client.Failure(t.join).has_value(),"wrong authenticated response source rejected");}
    {Case t;t.Bind();t.client.Request(t.join);t.io.live.reset();t.Reply(*wire);t.client.Tick(GetCurrentThreadId());Check(!t.client.Read(t.join)&&!t.client.Failure(t.join),"retained receipt cannot activate disconnected creation");}
}
}
int main(int argc,char** argv){try{if(argc!=2)return 2;const std::filesystem::path root(argv[1]);std::filesystem::create_directories(root);Run(Fact(root));std::cout<<"native cash grant client PASS "<<checks<<" (actual client/codec, detached transport; no native cash writes)\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
