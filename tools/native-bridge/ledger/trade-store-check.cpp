#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "receipt-store.hpp"
#include <algorithm>
#include <barrier>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

namespace l=stonks::ledger;namespace t=stonks::trade;namespace o=stonks::onboarding;
namespace {
unsigned checks=0,serial=0;std::filesystem::path cases;
void Check(bool good,const char* text){if(!good)throw std::runtime_error(text);++checks;std::cout<<"PASS "<<text<<'\n';}
l::Key Id(unsigned n){l::Key id{};id[0]=static_cast<unsigned char>(n);id[1]=static_cast<unsigned char>(n>>8);return id;}
bool Accepted(const l::Result& r){return r.code==l::ResultCode::Committed&&r.receipt&&r.receipt->bytes.find("\"ok\":true")!=std::string::npos;}
bool Rejected(const l::Result& r,const char* code){return r.code==l::ResultCode::Committed&&r.receipt&&r.receipt->bytes.find(std::string("\"code\":\"")+code+'"')!=std::string::npos;}
struct Sql {
 HMODULE dll=nullptr;void* db=nullptr;int(*open)(const char*,void**,int,const char*)=nullptr;int(*close)(void*)=nullptr;
 int(*exec)(void*,const char*,int(*)(void*,int,char**,char**),void*,char**)=nullptr;
 explicit Sql(const std::filesystem::path& file){dll=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!dll)throw std::runtime_error("fixture SQLite");
  open=reinterpret_cast<decltype(open)>(GetProcAddress(dll,"sqlite3_open_v2"));close=reinterpret_cast<decltype(close)>(GetProcAddress(dll,"sqlite3_close_v2"));exec=reinterpret_cast<decltype(exec)>(GetProcAddress(dll,"sqlite3_exec"));
  const auto path=file.u8string();if(!open||!close||!exec||open(reinterpret_cast<const char*>(path.c_str()),&db,2,nullptr))throw std::runtime_error("fixture SQL open");}
 ~Sql(){if(db)close(db);if(dll)FreeLibrary(dll);}
 bool Run(const char* text){return exec(db,text,nullptr,nullptr,nullptr)==0;}
 unsigned Count(const char* text){unsigned count=999;auto callback=[](void* p,int n,char** value,char**)->int{if(n!=1||!value[0])return 1;*static_cast<unsigned*>(p)=static_cast<unsigned>(std::stoul(value[0]));return 0;};
  if(exec(db,text,callback,&count,nullptr))throw std::runtime_error("fixture SQL count");return count;}
};
struct Fixture {
 std::filesystem::path path;std::unique_ptr<l::ReceiptStore> store;
 l::Key session=Id(1),world=Id(2),a=Id(3),b=Id(4),issuer=Id(5);unsigned quoteId=100;
 explicit Fixture(std::uint64_t cash=1000000){path=cases/("case-"+std::to_string(++serial)+".sqlite3");store=std::make_unique<l::ReceiptStore>(path);
  if(store->BeginSession(session)!=l::ResultCode::Committed||store->ConfigureOnboarding(session,{world,{1980,1,1},cash})!=l::ResultCode::Committed)throw std::runtime_error("fixture world");
  if(store->ConfigureTrading(session,world)!=l::ResultCode::Committed)throw std::runtime_error("fixture trading");
  if(store->AddActor(a,"{\"state\":\"uninitialized\"}")!=l::ResultCode::Committed||store->AddActor(b,"{\"state\":\"uninitialized\"}")!=l::ResultCode::Committed)throw std::runtime_error("fixture actors");
  for(auto player:{a,b}){l::CharacterRequest request;request.session=session;request.player=player;request.world=world;request.id=1;request.canonicalSelection="synthetic-selected-character";request.selectionFingerprint=l::Fingerprint(request.canonicalSelection);
   auto result=store->InitializeCharacter(request,[](std::uint64_t money){return *t::Encode({1,money,0,{}});});if(result.code!=l::ResultCode::Committed)throw std::runtime_error("fixture grant");}
  Publish(1,{1980,1,1},100,0);Enable(a);Enable(b);
 }
 void Publish(std::uint64_t revision,o::Date date,std::uint64_t issued,std::uint64_t outside,std::uint64_t issuerRevision=1){const t::Issuer item{issuer,issuerRevision,issued,outside,true};
  if(store->PublishTradingMarket(session,world,store->WorldRevision(),{revision,date,{{issuer,10.}}},{&item,1})!=l::ResultCode::Committed)throw std::runtime_error("fixture settled market");}
 t::Authorization Auth(l::Key player){return {{session,world,player},1,store->ReadActor(player)->revision,store->WorldRevision(),Id(20),l::Fingerprint("trusted financial origin"),true,true,true,true};}
 void Enable(l::Key player){if(store->EnableFinancialTrading(Auth(player))!=l::ResultCode::Committed)throw std::runtime_error("fixture capability");}
 t::FinancialState State(l::Key player){auto actor=store->ReadActor(player);if(!actor)throw std::runtime_error("fixture state");auto decoded=t::Decode(actor->bytes);if(!decoded)throw std::runtime_error("fixture state codec");return *decoded;}
 t::Quote Quote(l::Key player,t::Side side,std::uint64_t quantity,std::uint64_t gross,std::uint64_t fee=0){t::Quote quote;
  quote.context={session,world,player};quote.id=Id(++quoteId);quote.issuer=issuer;quote.incarnation=1;quote.actorRevision=store->ReadActor(player)->revision;
  quote.worldRevision=store->WorldRevision();quote.marketRevision=store->TradingMarketRevision();quote.issuerRevision=store->ReadIssuer(issuer)->revision;
  quote.quantity=quantity;quote.gross=gross;quote.fee=fee;quote.issuedAtMs=100;quote.expiresAtMs=1100;quote.nativeInputFingerprint=l::Fingerprint("synthetic server quote proof");quote.side=side;
  if(store->PublishTradeQuote(quote,100)!=l::ResultCode::Committed)throw std::runtime_error("fixture quote");return quote;}
 t::Intent Intent(const t::Quote& q,std::uint64_t id){return {id,q.incarnation,q.actorRevision,q.worldRevision,q.marketRevision,q.issuerRevision,q.issuer,q.id,q.quantity,q.side};}
 l::Result Execute(const t::Quote& q,std::uint64_t id=10,std::uint64_t now=100){return store->ExecuteTrade(q.context,Intent(q,id),now);}
};
void CodecTests(){
 t::FinancialState original{1,123,0,{{Id(9),3,101}}};auto encoded=t::Encode(original);Check(encoded&&t::Decode(*encoded)==original,"canonical binary financial state roundtrips without whole actor claims");
 auto bytes=*encoded;bytes.push_back(0);Check(!t::Decode(bytes),"financial codec rejects trailing bytes");bytes=*encoded;bytes[6]=1;Check(!t::Decode(bytes),"financial codec rejects elevated claim flags");
 auto bad=original;bad.positions.push_back(bad.positions[0]);Check(!t::Encode(bad),"typed financial codec rejects duplicate issuer positions");bad=original;bad.cash=t::Max+1;Check(!t::Encode(bad),"financial codec rejects inexact monetary bounds");
 bad=original;bad.positions[0].quantity=0;Check(!t::Encode(bad),"zero positions cannot hide nonzero cost basis");
 t::IssuerState issuer;issuer.id=Id(9);issuer.revision=1;issuer.issued=3;issuer.available=0;
 t::Quote quote;quote.context={Id(1),Id(2),Id(3)};quote.id=Id(4);quote.issuer=Id(9);quote.incarnation=1;quote.actorRevision=1;quote.worldRevision=1;quote.marketRevision=1;quote.issuerRevision=1;quote.quantity=1;quote.gross=10;quote.fee=1;quote.expiresAtMs=100;quote.nativeInputFingerprint=l::Fingerprint("proof");quote.side=t::Side::Sell;
 auto result=t::Apply(original,issuer,quote);Check(result.outcome==t::Outcome::Accepted&&result.state.cash==132&&result.state.positions[0].quantity==2&&result.state.positions[0].costBasis==68,"partial sale allocates exact floor proportional basis and retains residue");
 auto maxState=original;maxState.cash=0;maxState.positions[0]={Id(9),t::Max,t::Max};issuer.issued=t::Max;quote.quantity=t::Max-1;
 result=t::Apply(maxState,issuer,quote);Check(result.outcome==t::Outcome::Accepted&&result.state.positions[0].quantity==1&&result.state.positions[0].costBasis==1,"large proportional basis arithmetic is exact without floating or overflow");
 auto qbytes=t::EncodeQuote(quote);Check(qbytes&&t::DecodeQuote(*qbytes)==quote,"host fixed quote codec preserves all authenticated and economic bindings");quote.fee=quote.gross+1;Check(!t::EncodeQuote(quote),"host quote cannot credit negative net sale proceeds");quote.fee=0;quote.expiresAtMs=30001;Check(!t::EncodeQuote(quote),"host quote lifetime is bounded to thirty seconds");
}
l::FinancialDay Day(Fixture& f,o::Date date={1980,1,2}){
 l::FinancialDay day;day.session=f.session;day.world=f.world;day.expectedWorldRevision=f.store->WorldRevision();day.nativeExecutionFingerprint=l::Fingerprint("synthetic owned native output, not an actual native execution");
 day.market={f.store->TradingMarketRevision()+1,date,{{f.issuer,10.}}};day.issuers.push_back(static_cast<const t::Issuer&>(*f.store->ReadIssuer(f.issuer)));
 for(const auto& player:{f.a,f.b}){const auto grant=f.store->ReadCharacter(player);if(!grant||grant->retired)continue;const auto actor=*f.store->ReadActor(player);day.actors.push_back({player,actor.revision,l::Fingerprint(actor.bytes),f.State(player)});}return day;
}
void FinancialDayTests(){
 {
  Fixture f;const auto state=*f.store->ReadActor(f.a);f.store.reset();{Sql sql(f.path);Check(sql.Run("DROP TABLE financial_day_actors;DROP TABLE financial_days;PRAGMA user_version=8"),"fixture reconstructs actual schema eight before daily storage migration");}
  std::barrier ready(3);bool oneOpened=false,twoOpened=false;
  auto open=[&](bool& opened){ready.arrive_and_wait();try{l::ReceiptStore store(f.path);opened=store.ReadActor(f.a)->bytes==state.bytes;}catch(...){}};
  std::thread one([&]{open(oneOpened);}),two([&]{open(twoOpened);});ready.arrive_and_wait();one.join();two.join();
  Check(oneOpened&&twoOpened,"two concurrent opens migrate schema eight once and both retain the actor");
 }
 {
  Fixture f;Check(Accepted(f.Execute(f.Quote(f.a,t::Side::Buy,2,20))),"day flow starts with first character's committed stock purchase");
  Check(Accepted(f.Execute(f.Quote(f.b,t::Side::Buy,3,30))),"same owner commits second character's separate cash and holdings");
  const auto oldQuote=f.Quote(f.a,t::Side::Buy,1,10);auto day=Day(f);day.actors[0].after.cash+=7;day.actors[1].after.cash-=9;
  for(auto& a:day.actors)a.after.positions[0].quantity*=2;day.issuers[0].issued=200;day.issuers[0].revision=2;day.market.companies[0].unitPrice=5;
  const auto oldWorld=f.store->WorldRevision();auto result=f.store->CommitFinancialDay(day);
  Check(result.code==l::ResultCode::Committed&&result.receipt&&result.receipt->worldRevision==oldWorld+1&&result.receipt->actors.size()==2,"one atomic day commits both financial actors and one economic revision");
  Check(f.State(f.a).cash==999987&&f.State(f.b).cash==999961&&f.State(f.a).positions[0].quantity==4&&f.State(f.b).positions[0].quantity==6&&f.store->ReadIssuer(f.issuer)->available==190,"supplied daily outputs update cash holdings and split supply together");
  Check(f.store->ReadActor(f.a)->revision==day.actors[0].expectedRevision+1&&f.store->ReadActor(f.b)->revision==day.actors[1].expectedRevision+1,"each participating incarnation settles once");
  Check(Rejected(f.Execute(oldQuote,11),"StaleActor"),"quote prepared before day cannot spend an obsolete actor balance");
  Check(Accepted(f.Execute(f.Quote(f.b,t::Side::Buy,1,5),11)),"post-settlement trade uses the same updated cash and share owner");
  auto reordered=day;std::reverse(reordered.actors.begin(),reordered.actors.end());
  const auto retry=f.store->CommitFinancialDay(reordered);Check(retry.code==l::ResultCode::Duplicate&&retry.receipt==result.receipt,"historical exact day retry wins after later trades and accepts canonical roster order");
  auto changed=day;changed.actors[0].after.cash++;Check(f.store->CommitFinancialDay(changed).code==l::ResultCode::Conflict,"same day with changed financial output cannot settle twice");
  changed=day;changed.nativeExecutionFingerprint=l::Fingerprint("different native run");Check(f.store->CommitFinancialDay(changed).code==l::ResultCode::Conflict,"same day cannot substitute a different execution witness");
  const auto aState=*f.store->ReadActor(f.a),bState=*f.store->ReadActor(f.b);f.store.reset();f.store=std::make_unique<l::ReceiptStore>(f.path);
  Check(f.store->ReadActor(f.a)->bytes==aState.bytes&&f.store->ReadActor(f.b)->bytes==bState.bytes&&f.store->ReadFinancialDay(f.world,day.market.date)==result.receipt,"reopen recovers financial actors and the same durable day frontier");
  Check(f.store->CommitFinancialDay(day).code==l::ResultCode::Duplicate,"reopened ledger never reapplies daily cash or split holdings");
  const auto marketWorld=f.store->WorldRevision();const t::Issuer currentIssuer=static_cast<const t::Issuer&>(*f.store->ReadIssuer(f.issuer));
  Check(f.store->PublishTradingMarket(f.session,f.world,marketWorld,{3,{1980,1,3},{{f.issuer,5.}}},{&currentIssuer,1})==l::ResultCode::Conflict&&f.store->WorldRevision()==marketWorld,"market-only publication cannot bypass participating actor settlement after daily authority starts");
  const auto other=*f.store->ReadActor(f.b);const auto beforeSupply=f.store->ReadIssuer(f.issuer)->available;const auto quantity=f.State(f.a).positions[0].quantity;
  l::Request loss{f.session,f.a,90,l::Fingerprint("synthetic host actor loss")};const auto retired=f.store->RetireCharacter(loss,1,f.store->ReadActor(f.a)->revision,"disposed estate");
  Check(retired.code==l::ResultCode::Committed&&f.store->ReadCharacter(f.a)->retired&&f.store->ReadIssuer(f.issuer)->available==beforeSupply+quantity,"retirement returns this financial owner's long shares to shared supply atomically");
  Check(f.store->ReadActor(f.b)->revision==other.revision&&f.store->ReadActor(f.b)->bytes==other.bytes,"retiring host identity does not mutate the other financial character");
  Check(f.store->RetireCharacter(loss,1,0,"disposed estate").code==l::ResultCode::Duplicate&&f.store->ReadIssuer(f.issuer)->available==beforeSupply+quantity,"loss retry cannot return the same shares twice");
  l::CharacterRequest replacement;replacement.session=f.session;replacement.player=f.a;replacement.world=f.world;replacement.id=91;replacement.previousIncarnation=1;replacement.expectedActorRevision=f.store->ReadActor(f.a)->revision;replacement.canonicalSelection="synthetic replacement";replacement.selectionFingerprint=l::Fingerprint(replacement.canonicalSelection);
  Check(f.store->InitializeCharacter(replacement,[](auto cash){return *t::Encode({2,cash,0,{}});}).code==l::ResultCode::Committed,"replacement creates a fresh incarnation without resetting market or day history");
  auto auth=f.Auth(f.a);auth.incarnation=2;Check(f.store->EnableFinancialTrading(auth)==l::ResultCode::Committed&&f.State(f.a).positions.empty(),"replacement has an empty book and its own financial capability");
  auto next=Day(f,{1980,1,3});next.actors[0].after.cash-=1;Check(f.store->CommitFinancialDay(next).code==l::ResultCode::Committed&&f.State(f.a).incarnation==2&&f.store->ReadFinancialDay(f.world,day.market.date)==result.receipt,"next day settles replacement and survivor while preserving retired day receipts");
  const auto retryOld=f.store->CommitFinancialDay(day);Check(retryOld.code==l::ResultCode::Duplicate&&retryOld.receipt==result.receipt,"old-incarnation day retry remains historical and never changes replacement");
  Sql sql(f.path);Check(!sql.Run("UPDATE financial_days SET world_revision=1")&&!sql.Run("DELETE FROM financial_day_actors"),"daily receipt and per-character frontier are immutable");
 }
 {
  Fixture f;auto day=Day(f);const auto oldWorld=f.store->WorldRevision();const auto a=*f.store->ReadActor(f.a);const auto b=*f.store->ReadActor(f.b);
  auto missing=day;missing.actors.pop_back();Check(f.store->CommitFinancialDay(missing).code==l::ResultCode::Conflict,"day cannot silently skip another active character");
  auto duplicate=day;duplicate.actors.push_back(duplicate.actors[0]);Check(f.store->CommitFinancialDay(duplicate).code==l::ResultCode::InvalidInput,"duplicated actor in daily output rejected");
  auto skipped=day;skipped.market.date.day=3;Check(f.store->CommitFinancialDay(skipped).code==l::ResultCode::Conflict,"day cannot skip a calendar settlement");
  auto stale=day;stale.actors[1].beforeFingerprint=l::Fingerprint("wrong private input");Check(f.store->CommitFinancialDay(stale).code==l::ResultCode::Conflict,"native result must match exact pre-execution private state");
  Check(f.store->ReadActor(f.a)->bytes==a.bytes&&f.store->ReadActor(f.b)->bytes==b.bytes&&f.store->WorldRevision()==oldWorld,"invalid daily output changes neither player nor world");
  auto quote=f.Quote(f.a,t::Side::Buy,1,10);Check(Accepted(f.Execute(quote)),"trade wins before prepared daily result");
  Check(f.store->CommitFinancialDay(day).code==l::ResultCode::Conflict&&f.State(f.a).cash==999990,"stale daily result cannot overwrite an intervening committed trade");
 }
 {
  Fixture f;f.Publish(2,{1980,1,31},100,0);auto day=Day(f,{1980,2,1});day.actors[0].after.cash-=3;day.actors[1].after.cash+=4;
  const auto a=*f.store->ReadActor(f.a),b=*f.store->ReadActor(f.b);const auto world=f.store->WorldRevision();Sql sql(f.path);
  Check(sql.Run("CREATE TRIGGER synthetic_day_failure BEFORE INSERT ON financial_day_actors WHEN NEW.player=x'04000000000000000000000000000000' BEGIN SELECT RAISE(ABORT,'synthetic'); END"),"fixture injects failure after both actors market reference and first day receipt writes");
  Check(f.store->CommitFinancialDay(day).code==l::ResultCode::StorageFailure,"late daily receipt failure reports no committed day");
  Check(f.store->ReadActor(f.a)->bytes==a.bytes&&f.store->ReadActor(f.a)->revision==a.revision&&f.store->ReadActor(f.b)->bytes==b.bytes&&f.store->ReadActor(f.b)->revision==b.revision&&f.store->WorldRevision()==world&&!f.store->ReadOnboarding()->reference&&!f.store->ReadFinancialDay(f.world,day.market.date)&&f.store->TradingMarketRevision()==2,"late failure rolls back both finances calendar market month reference and receipts");
  Check(sql.Count("SELECT count(*) FROM financial_days")==0&&sql.Count("SELECT count(*) FROM financial_day_actors")==0,"failed day leaves no partial durable frontier");
  Check(sql.Run("DROP TRIGGER synthetic_day_failure"),"remove daily rollback fixture");Check(f.store->CommitFinancialDay(day).code==l::ResultCode::Committed&&f.store->ReadOnboarding()->reference.has_value(),"retry after proven rollback commits month reference and both actors once");
 }
 {
  Fixture f;Check(Accepted(f.Execute(f.Quote(f.a,t::Side::Buy,2,20))),"retirement rollback starts with owned shares");const auto before=*f.store->ReadActor(f.a);const auto world=f.store->WorldRevision();Sql sql(f.path);
  Check(sql.Run("CREATE TRIGGER synthetic_loss_failure BEFORE INSERT ON character_retirements BEGIN SELECT RAISE(ABORT,'synthetic'); END"),"inject estate failure after financial share release");l::Request loss{f.session,f.a,90,l::Fingerprint("synthetic loss rollback")};
  Check(f.store->RetireCharacter(loss,1,before.revision,"estate").code==l::ResultCode::StorageFailure,"estate failure rolls back financial retirement");
  Check(!f.store->ReadCharacter(f.a)->retired&&f.store->ReadFinancialCapability(f.a)->regularLongTrading&&f.State(f.a).positions[0].quantity==2&&f.store->ReadIssuer(f.issuer)->available==98&&f.store->WorldRevision()==world,"failed retirement preserves actor capability book and shared supply together");
 }
 {
  Fixture f;auto day=Day(f);const auto before=*f.store->ReadActor(f.b);l::Request loss{f.session,f.b,90,l::Fingerprint("synthetic cooperative switch")};
  Check(f.store->RetireCharacter(loss,1,before.revision,"estate").code==l::ResultCode::Committed,"cooperative adoption fixture retires prior financial incarnation");
  l::CharacterRequest request;request.session=f.session;request.player=f.b;request.world=f.world;request.id=91;request.previousIncarnation=1;request.expectedActorRevision=f.store->ReadActor(f.b)->revision;
  Check(f.store->InitializeCharacter(request,[](auto){return std::string("NCG1 grant evidence only");}).code==l::ResultCode::Committed,"fixture creates grant marker without financial authority");
  day.expectedWorldRevision=f.store->WorldRevision();day.actors[1].after.incarnation=2;day.actors[1].expectedRevision=f.store->ReadActor(f.b)->revision;day.actors[1].beforeFingerprint=l::Fingerprint(f.store->ReadActor(f.b)->bytes);
  Check(f.store->CommitFinancialDay(day).code==l::ResultCode::Conflict&&!f.store->ReadFinancialDay(f.world,day.market.date),"daily commit never promotes or skips an active cooperative wallet/grant marker");
 }
 {
  Fixture f;auto day=Day(f);l::ReceiptStore left(f.path),right(f.path);l::FinancialDayResult a,b;
  std::thread one([&]{a=left.CommitFinancialDay(day);}),two([&]{b=right.CommitFinancialDay(day);});one.join();two.join();
  Check((a.code==l::ResultCode::Committed&&b.code==l::ResultCode::Duplicate)||(b.code==l::ResultCode::Committed&&a.code==l::ResultCode::Duplicate),"concurrent daily retries produce one commit and one saved receipt");
  Check(a.receipt==b.receipt&&f.store->WorldRevision()==day.expectedWorldRevision+1,"concurrent daily settlement advances one world frontier only");
 }
}
void StoreTests(){
 {
  Fixture f;Check(f.store->ReadIssuer(f.issuer)->ordinaryLongLimit==t::Max,"legacy issuer fixtures retain explicit maximum default custody limit");
  t::Issuer issuer{f.issuer,2,100,0,true,5};o::Market live{2,{1980,1,1},{{f.issuer,10.}}};
  auto refresh=[&]{return f.store->RefreshTradingMarket(f.session,f.world,f.store->WorldRevision(),live,{&issuer,1});};
  Check(refresh()==l::ResultCode::Committed&&f.store->ReadIssuer(f.issuer)->ordinaryLongLimit==5,"trusted native custody allowance persists with same transaction as live issuer revision");
  auto first=f.Quote(f.a,t::Side::Buy,5,50);Check(Accepted(f.Execute(first)),"ordinary private actor can buy exactly its total custody allowance");
  auto over=f.Quote(f.a,t::Side::Buy,1,10);const auto actor=*f.store->ReadActor(f.a);const auto world=f.store->WorldRevision();
  const auto rejected=f.Execute(over,11);Check(Rejected(rejected,"CustodyExceeded"),"atomic trade rejects extra holdings above current ordinary custody allowance");
  Check(f.store->ReadActor(f.a)->bytes==actor.bytes&&f.store->ReadActor(f.a)->revision==actor.revision&&f.store->WorldRevision()==world&&f.store->ReadIssuer(f.issuer)->available==95,"custody rejection changes no private cash holdings supply or economic revision");
  auto retry=f.Execute(over,11);Check(retry.code==l::ResultCode::Duplicate&&retry.receipt->bytes==rejected.receipt->bytes,"custody rejection uses ordinary durable semantic deduplication");
  issuer.ordinaryLongLimit=2;live.revision=3;Check(refresh()==l::ResultCode::Conflict,"changed native custody allowance requires newer issuer revision");issuer.revision=3;
  Check(refresh()==l::ResultCode::Committed,"native limit may decrease below surviving private holdings without confiscation");
  auto sell=f.Quote(f.a,t::Side::Sell,1,10);Check(Accepted(f.Execute(sell,12))&&f.State(f.a).positions[0].quantity==4,"sale remains allowed while holdings still exceed newly reduced custody allowance");
  auto forbidden=f.Quote(f.a,t::Side::Buy,1,10);Check(Rejected(f.Execute(forbidden,13),"CustodyExceeded"),"existing holdings above lowered allowance cannot buy more");
  issuer.ordinaryLongLimit=0;issuer.revision=4;live.revision=4;Check(refresh()==l::ResultCode::Committed,"zero native ordinary custody allowance is a valid explicit policy");
  auto zero=f.Quote(f.b,t::Side::Buy,1,10);Check(Rejected(f.Execute(zero,14),"CustodyExceeded"),"zero ordinary allowance blocks first buy despite cash and free shares");
  issuer.ordinaryLongLimit=t::Max+1;issuer.revision=5;live.revision=5;Check(refresh()==l::ResultCode::InvalidInput,"native custody source is bounded to exact integer shares");
  l::ReceiptStore reopened(f.path);Check(reopened.ReadIssuer(f.issuer)->ordinaryLongLimit==0,"custody allowance survives store reopen");
  Sql sql(f.path);Check(!sql.Run("UPDATE trade_issuers SET ordinary_long_limit=-1")&&!sql.Run("UPDATE trade_issuers SET ordinary_long_limit='invalid'"),"SQLite custody column independently rejects negative and nonnumeric values");
 }
 {
  Fixture f;f.store.reset();{Sql sql(f.path);Check(sql.Run("DROP TABLE financial_day_actors;DROP TABLE financial_days;ALTER TABLE trade_issuers DROP COLUMN ordinary_long_limit")&&sql.Run("PRAGMA user_version=7"),"fixture constructs pre-custody schema seven ledger");}
  f.store=std::make_unique<l::ReceiptStore>(f.path);Sql sql(f.path);
  Check(sql.Count("PRAGMA user_version")==9&&f.store->ReadIssuer(f.issuer)->ordinaryLongLimit==t::Max,"schema seven migrates atomically through custody and financial day storage");
 }
 {
  Fixture f;auto buy=f.Quote(f.a,t::Side::Buy,3,30);Check(Accepted(f.Execute(buy)),"intraday fixture has existing private holdings");
  const auto policy=*f.store->ReadOnboarding();const auto actor=*f.store->ReadActor(f.a);const auto economic=f.store->WorldRevision();
  t::Issuer issuer{f.issuer,2,110,5,true};o::Market live{2,{1980,1,1},{{f.issuer,20.}}};
  auto refresh=[&]{return f.store->RefreshTradingMarket(f.session,f.world,f.store->WorldRevision(),live,{&issuer,1});};
  Check(refresh()==l::ResultCode::Committed,"explicit native intraday refresh accepts same-date newer live revision");
  Check(f.store->WorldRevision()==economic+1&&f.store->TradingMarketRevision()==2,"intraday refresh advances economic revision once and separate live market revision");
  Check(*f.store->ReadOnboarding()==policy&&f.store->ReadActor(f.a)->bytes==actor.bytes&&f.store->ReadActor(f.a)->revision==actor.revision,"intraday prices leave settled onboarding policy and private financial state byte-identical");
  Check(f.store->ReadIssuer(f.issuer)->available==102&&f.store->ReadIssuer(f.issuer)->revision==2,"intraday refresh conserves private holdings with actual issued and outside ownership");
  Check(refresh()==l::ResultCode::Conflict,"intraday refresh requires strictly newer live revision even on exact retry");
  live.revision=3;live.date={1980,1,2};Check(refresh()==l::ResultCode::Conflict,"intraday API cannot advance settled date");
  live.date={1979,12,31};Check(refresh()==l::ResultCode::Conflict,"intraday API cannot roll back settled date");live.date={1980,1,1};
  live.companies[0].unitPrice=std::numeric_limits<double>::quiet_NaN();Check(refresh()==l::ResultCode::InvalidInput,"intraday prices reject nonfinite units");
  live.companies[0].unitPrice=0;Check(refresh()==l::ResultCode::InvalidInput,"intraday prices reject zero units");live.companies[0].unitPrice=20;
  live.companies[0].company=Id(90);Check(refresh()==l::ResultCode::InvalidInput,"intraday frame must match actual active issuer identities");live.companies[0].company=f.issuer;
  issuer.issued=7;Check(refresh()==l::ResultCode::Conflict,"intraday issuance cannot undercut existing private holdings plus outside owners");issuer.issued=110;
  issuer.revision=1;Check(refresh()==l::ResultCode::Conflict,"intraday issuer revision cannot regress");issuer.revision=3;
  Check(f.store->RefreshTradingMarket(f.session,f.world,economic,live,{&issuer,1})==l::ResultCode::Conflict,"intraday refresh rejects stale economic revision");
  Sql sql(f.path);Check(sql.Run("CREATE TRIGGER synthetic_refresh_failure BEFORE UPDATE OF market_revision ON trade_world BEGIN SELECT RAISE(ABORT,'synthetic'); END"),"fixture injects intraday failure after issuer writes");
  const auto before=*f.store->ReadIssuer(f.issuer);const auto revision=f.store->WorldRevision();issuer.outsideOwned=6;
  Check(refresh()==l::ResultCode::StorageFailure&&*f.store->ReadIssuer(f.issuer)==before&&f.store->WorldRevision()==revision&&f.store->TradingMarketRevision()==2&&*f.store->ReadOnboarding()==policy,"intraday failure rolls back supply market and economic revision with policy untouched");
  Check(sql.Run("DROP TRIGGER synthetic_refresh_failure")&&refresh()==l::ResultCode::Committed,"intraday refresh can commit after rolled-back failure");
  f.Publish(4,{1980,1,2},110,6,3);Check(f.store->ReadOnboarding()->latest->date==o::Date{1980,1,2}&&f.store->ReadOnboarding()->latest->revision==4,"next actual settled snapshot remains independently publishable after intraday refreshes");
  f.Publish(5,{1980,2,1},110,6,3);const auto boundary=*f.store->ReadOnboarding();live={6,{1980,2,1},{{f.issuer,50.}}};issuer.revision=3;
  Check(refresh()==l::ResultCode::Committed&&*f.store->ReadOnboarding()==boundary&&f.store->ReadOnboarding()->reference->companies[0].unitPrice==10.,"intraday refresh cannot replace exact month-boundary starting-cash reference");
 }
 {
  Fixture f;auto quote=f.Quote(f.a,t::Side::Buy,3,101,7);const auto world=f.store->WorldRevision();auto accepted=f.Execute(quote);
  Check(Accepted(accepted),"real SQLite trade atomically accepts server-priced buy");auto state=f.State(f.a);
  Check(state.cash==1000000-108&&state.positions.size()==1&&state.positions[0].quantity==3&&state.positions[0].costBasis==101,"private actor cash shares and integer basis change together");
  Check(f.store->ReadIssuer(f.issuer)->available==97&&f.store->WorldRevision()==world+1&&f.store->TradingMarketRevision()==1,"shared free supply and economic world advance once while market revision stays separate");
  auto repeated=f.Execute(quote);Check(repeated.code==l::ResultCode::Duplicate&&repeated.receipt->bytes==accepted.receipt->bytes&&f.State(f.a)==state,"exact accepted retry returns original receipt without second debit or reservation");
  auto changed=f.Intent(quote,10);changed.quantity=4;Check(f.store->ExecuteTrade(quote.context,changed,100).code==l::ResultCode::Conflict,"same request ID with changed semantic intent conflicts");
  auto sell=f.Quote(f.a,t::Side::Sell,1,70,5);Check(Accepted(f.Execute(sell,11)),"regular sale credits only host-priced net proceeds");state=f.State(f.a);Check(state.cash==1000000-108+65&&state.positions[0].quantity==2&&state.positions[0].costBasis==68,"sale conserves cash fees quantity and remaining basis");
  auto last=f.Quote(f.a,t::Side::Sell,2,140,10);Check(Accepted(f.Execute(last,12))&&f.State(f.a).positions.empty()&&f.store->ReadIssuer(f.issuer)->available==100,"final sale removes all basis and returns shares to shared supply");
  const auto before=f.store->WorldRevision();f.Publish(2,{1980,1,2},100,0);Check(f.store->WorldRevision()==before+1&&f.store->TradingMarketRevision()==2,"new native market revision can be below economic revision without counter desynchronization");
  l::ReceiptStore reopened(f.path);Check(reopened.ReadActor(f.a)->bytes==f.store->ReadActor(f.a)->bytes&&reopened.ReadIssuer(f.issuer)->available==100,"reopen retains sole private state and shared supply");
  Check(reopened.ReadCharacterSelection(f.a,1)=="synthetic-selected-character","character selection is durably tied to actual grant transaction");
  Check(reopened.ExecuteTrade(quote.context,f.Intent(quote,10),100).code==l::ResultCode::Duplicate,"durable original receipt wins before all stale actor world and market checks");
 }
 {
  Fixture f;auto a=f.Quote(f.a,t::Side::Buy,60,600),b=f.Quote(f.b,t::Side::Buy,60,600);Check(Accepted(f.Execute(a)),"first competing buyer reserves issued shares");
  Check(Rejected(f.Execute(b),"StaleWorld"),"second prequoted buyer rejects stale shared economic revision");auto fresh=f.Quote(f.b,t::Side::Buy,60,600);Check(Rejected(f.Execute(fresh,11),"SupplyExceeded"),"fresh quote cannot push all players above one hundred percent issued supply");
  Check(f.State(f.b).cash==1000000&&f.State(f.b).positions.empty()&&f.store->ReadIssuer(f.issuer)->available==40,"rejected oversubscription changes no cash holdings or shared supply");
  auto all=f.Quote(f.b,t::Side::Buy,40,400);Check(Accepted(f.Execute(all,12))&&f.store->ReadIssuer(f.issuer)->available==0,"exact remaining issuance can be bought without exceeding cap");
 }
 {
  Fixture f;auto a=f.Quote(f.a,t::Side::Buy,60,600),b=f.Quote(f.b,t::Side::Buy,60,600);l::ReceiptStore left(f.path),right(f.path);l::Result first,second;
  std::thread one([&]{first=left.ExecuteTrade(a.context,f.Intent(a,10),100);}),two([&]{second=right.ExecuteTrade(b.context,f.Intent(b,10),100);});one.join();two.join();
  Check(static_cast<unsigned>(Accepted(first))+static_cast<unsigned>(Accepted(second))==1,"simultaneous separate SQLite connections cannot both allocate competing issued shares");
  Check(f.store->ReadIssuer(f.issuer)->available==40&&f.State(f.a).positions.size()+f.State(f.b).positions.size()==1,"concurrent supply serialization preserves one winner and exact shared remainder");
 }
 {
  Fixture f;auto q=f.Quote(f.a,t::Side::Buy,2,20);l::ReceiptStore left(f.path),right(f.path);l::Result first,second;
  std::thread one([&]{first=left.ExecuteTrade(q.context,f.Intent(q,10),100);}),two([&]{second=right.ExecuteTrade(q.context,f.Intent(q,10),100);});one.join();two.join();
  Check((first.code==l::ResultCode::Duplicate&&Accepted(second))||(second.code==l::ResultCode::Duplicate&&Accepted(first)),"simultaneous duplicate request returns one committed trade and one saved receipt");
  Check(first.receipt&&second.receipt&&first.receipt->bytes==second.receipt->bytes&&f.State(f.a).cash==999980&&f.store->ReadIssuer(f.issuer)->available==98,"concurrent duplicate changes private cash and free supply once");
 }
 {
  Fixture f(50);auto expensive=f.Quote(f.a,t::Side::Buy,1,49,2);const auto world=f.store->WorldRevision();auto rejected=f.Execute(expensive);
  Check(Rejected(rejected,"InsufficientCash")&&f.store->WorldRevision()==world&&f.State(f.a).cash==50,"fee-inclusive insufficient cash is durably rejected without revision change");
  Check(f.Execute(expensive).code==l::ResultCode::Duplicate,"economic rejection is idempotent with identical saved receipt");auto emptySell=f.Quote(f.a,t::Side::Sell,1,10);Check(Rejected(f.Execute(emptySell,11),"InsufficientShares"),"naked regular sale cannot borrow or fabricate holdings");
 }
 {
  Fixture f;auto quote=f.Quote(f.a,t::Side::Buy,1,10);Check(Rejected(f.Execute(quote,10,1101),"QuoteExpired"),"expired fixed native quote cannot execute");
  auto mismatch=f.Quote(f.a,t::Side::Buy,1,10);auto intent=f.Intent(mismatch,11);intent.quantity=2;Check(Rejected(f.store->ExecuteTrade(mismatch.context,intent,100),"QuoteMismatch"),"guest quantity cannot multiply or alter fixed quote terms");
  auto oldIssuer=f.Quote(f.a,t::Side::Buy,1,10);intent=f.Intent(oldIssuer,12);++intent.issuerRevision;Check(Rejected(f.store->ExecuteTrade(oldIssuer.context,intent,100),"StaleIssuer"),"stale or invented issuer revision is refused");
  auto foreign=f.Quote(f.a,t::Side::Buy,1,10);auto context=foreign.context;context.player=f.b;Check(Rejected(f.store->ExecuteTrade(context,f.Intent(foreign,13),100),"QuoteMismatch"),"quote belonging to another authenticated actor cannot be used");
  context=foreign.context;context.session=Id(99);Check(f.store->ExecuteTrade(context,f.Intent(foreign,14),100).code==l::ResultCode::WrongSession,"wrong transport session cannot reach financial mutation");
  auto altered=foreign;altered.gross=1;Check(f.store->PublishTradeQuote(altered,100)==l::ResultCode::Conflict,"host quote identifier cannot be reused with changed prices");
 }
 {
  Fixture f;auto quote=f.Quote(f.a,t::Side::Buy,2,20);const auto actor=*f.store->ReadActor(f.a);const auto world=f.store->WorldRevision();Sql sql(f.path);
  Check(sql.Run("CREATE TRIGGER synthetic_trade_failure BEFORE INSERT ON receipts WHEN NEW.request_id=10 BEGIN SELECT RAISE(ABORT,'synthetic'); END"),"fixture injects failure after actor and supply writes");
  Check(f.Execute(quote).code==l::ResultCode::StorageFailure,"late transaction failure reports no committed trade");
  Check(f.store->ReadActor(f.a)->bytes==actor.bytes&&f.store->ReadActor(f.a)->revision==actor.revision&&f.store->WorldRevision()==world&&f.store->ReadIssuer(f.issuer)->available==100,"rollback restores actor shares supply quote consumption and world revision together");
  Check(sql.Count("SELECT count(*) FROM receipts WHERE request_id=10")==0,"failed trade leaves no committed receipt");Check(sql.Run("DROP TRIGGER synthetic_trade_failure"),"fixture clears rollback fault");Check(Accepted(f.Execute(quote)),"same quote and request can execute once after proven rollback");
  auto blocked=f.Quote(f.b,t::Side::Buy,1,10);Check(sql.Run("BEGIN IMMEDIATE"),"fixture holds competing database writer");Check(f.Execute(blocked,11).code==l::ResultCode::Busy,"busy writer yields bounded nonmutation result");Check(sql.Run("ROLLBACK"),"fixture releases competing writer");
 }
 {
  Fixture f;auto auth=f.Auth(f.a);auth.sourceFinancialsVerified=false;Check(f.store->EnableFinancialTrading(auth)==l::ResultCode::InvalidInput,"Partial capture cannot substitute for explicit trusted financial proof");
  auto quote=f.Quote(f.a,t::Side::Buy,1,10);Check(f.store->DisableFinancialTrading(f.a)==l::ResultCode::Committed&&!f.store->ReadFinancialCapability(f.a)->regularLongTrading,"host can revoke financial capability without rewriting character state");
  Check(Rejected(f.Execute(quote),"FinancialDisabled"),"revoked capability blocks an otherwise valid saved quote");Check(f.store->EnableFinancialTrading(f.Auth(f.a))==l::ResultCode::Conflict,"revoked source proof cannot silently reenable trading");
  l::Mutation bypass{f.store->ReadActor(f.b)->revision,f.store->WorldRevision(),*t::Encode({1,9999999,0,{}}),1};l::Request request{f.session,f.b,70,l::Fingerprint("generic bypass")};
  Check(f.store->Record(request,"bypass",bypass).code==l::ResultCode::Conflict,"generic ledger replacement cannot bypass sole trading authority");
  Check(f.store->RecordSettledMarket(f.session,f.store->WorldRevision(),{2,{1980,1,2},{{f.issuer,10.}}})==l::ResultCode::Conflict,"legacy market API cannot reset economic world revision to native market revision");
 }
 {
  Fixture f;Sql sql(f.path);Check(!sql.Run("UPDATE character_selections SET payload=X'00'")&&!sql.Run("DELETE FROM character_selections"),"canonical character selections cannot be updated or deleted");
  l::CharacterRequest request;request.session=f.session;request.player=f.a;request.world=f.world;request.id=90;request.canonicalSelection="different payload";request.selectionFingerprint=l::Fingerprint("wrong");
  Check(f.store->InitializeCharacter(request,[](auto cash){return *t::Encode({1,cash,0,{}});}).code==l::ResultCode::InvalidInput,"character selection payload must match host fingerprint before any grant");
 }
}
}
int wmain(int argc,wchar_t** argv){try{if(argc!=2)throw std::runtime_error("expected fresh fixture root");cases=std::filesystem::absolute(argv[1]);if(std::filesystem::exists(cases))throw std::runtime_error("fixture root exists");std::filesystem::create_directories(cases);
    CodecTests();StoreTests();FinancialDayTests();std::cout<<checks<<" trade domain checks PASS; synthetic ledgers only, no native quote or playable integration claim\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}catch(...){std::cerr<<"FAIL fixed trade fixture error\n";return 1;}}
