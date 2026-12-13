const fs=require('node:fs'),path=require('node:path');
const root=path.resolve(__dirname,'..'),out=path.join(root,'build/custody-recovery');fs.mkdirSync(out,{recursive:true});
const source=fs.readFileSync(path.join(__dirname,'native-gameplay.cpp'),'utf8');
function body(marker){const at=source.indexOf(marker);if(at<0)throw Error('missing marker');const start=source.indexOf('{',at);let i=start+1,d=1,q='',comment='';for(;i<source.length&&d;i++){let c=source[i],n=source[i+1];if(comment==='line'){if(c==='\n')comment='';continue;}if(comment==='block'){if(c==='*'&&n==='/'){comment='';i++;}continue;}if(q){if(c==='\\'){i++;continue;}if(c===q)q='';continue;}if(c==='/'&&n==='/'){comment='line';i++;continue;}if(c==='/'&&n==='*'){comment='block';i++;continue;}if(c==='"'||c==="'"){q=c;continue;}if(c==='{')d++;if(c==='}')d--;}if(d)throw Error('unbalanced');return source.slice(start,i);}
const action=body('std::string CustodyAction('),start=action.indexOf('std::optional<custody::Intent> executeIntent;'),end=action.indexOf('Need(ticket&&custodyStore);');if(start<0||end<start)throw Error('missing stock recovery/fresh execution boundary');const prefix=action.slice(start,end);
if(!source.includes('if(!custodyExecutionGate||!custodyExecutionGate(c,intent))'))throw Error('execution gate absent');
fs.writeFileSync(path.join(out,'routing-check.cpp'),String.raw`
#include "../../ledger/shared-stock-custody.hpp"
#include "../../gameplay/action-json.hpp"
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <stdexcept>
namespace custody=stonks::custody;namespace aj=stonks::gameplay::actionjson;
using Key=custody::Key;void Need(bool b){if(!b)throw 1;}
bool Nonzero(const Key& k){return std::any_of(k.begin(),k.end(),[](auto b){return b!=0;});}
Key ReadKey(std::string_view text)`+body('Key ReadKey(')+String.raw`
std::uint64_t UInt(const aj::Object& o,const char* name)`+body('std::uint64_t UInt(')+String.raw`
const std::string& Str(const aj::Object& o,const char* name)`+body('const std::string& Str(')+String.raw`
custody::Intent CustodyIntent(const aj::Object& o)`+body('custody::Intent CustodyIntent(')+String.raw`
std::string Error(const char* code){return std::string("error:")+code;}
namespace game{struct AuthenticatedActionContext{Key session{},player{};std::uint64_t connectionGeneration=1;};}
struct Roster{Key session{},hostIdentity{};std::vector<Key>approvedActors;};
struct Session{std::optional<Roster> roster;auto GetHostBootstrap(){return roster;}
 std::uint64_t requiredChange=0;
 void RequireStockCheckpoint(std::uint64_t change){requiredChange=change;}};
struct Database{bool actorPresent=true;std::optional<int> ReadActor(const Key&){return actorPresent?std::optional<int>{1}:std::nullopt;}};
struct Ticket{Key worldId{};struct{Key session{},host{};}context;};
struct Adapter{bool nativeClientOwnedAllowed=true,configured=true,failed=true,owned=false,syncOkay=false;std::optional<Ticket> ticket;std::optional<int>source{1};custody::Store* custodyStore;Session*session;Database*database;unsigned syncCalls=0,ownedCalls=0;
 std::uint64_t playerChangeSerial=17;
 Database*Store(){return database;}bool OwnedWorld(){++ownedCalls;return owned;}bool Sync(){++syncCalls;return syncOkay;}
 bool CustodyIdentity(const game::AuthenticatedActionContext& c)`+body('bool CustodyIdentity(')+String.raw`
 bool CustodyContext(const game::AuthenticatedActionContext& c)`+body('bool CustodyContext(')+String.raw`
 std::string CustodyAction(const game::AuthenticatedActionContext& c,const aj::Object& o,const std::string& kind){`+prefix+String.raw`
 return "fresh_execution_path";}
};
unsigned checks=0;void Check(bool b,const char* label){if(!b)throw std::runtime_error(label);++checks;std::cout<<"PASS "<<label<<'\n';}
Key Id(unsigned char n){Key k{};k[0]=n;return k;}std::string Hex(const Key& k){constexpr char h[]="0123456789abcdef";std::string s;for(auto b:k){s+=h[b>>4];s+=h[b&15];}return s;}
aj::Object Intent(const custody::Quote& q){return {{"kind",std::string("custody_execute")},{"quote",Hex(q.id)},{"issuer",Hex(q.issuer)},{"generation",q.generation},{"side",std::string("buy")},{"quantity",q.quantity},{"incarnation",q.incarnation},{"playerRevision",q.playerRevision},{"worldRevision",q.worldRevision},{"marketRevision",q.marketRevision},{"issuerRevision",q.issuerRevision}};}
custody::Quote Quote(custody::Store& s,unsigned char id){const auto w=*s.ReadWorld();const auto p=*s.ReadPlayer(Id(1),Id(4));const auto i=*s.ReadIssuer(Id(1),Id(6));custody::Quote q;q.context={Id(1),Id(3),Id(4)};q.id=Id(id);q.issuer=Id(6);q.nativeInputFingerprint[0]=1;q.incarnation=1;q.generation=1;q.playerRevision=p.revision;q.worldRevision=w.revision;q.marketRevision=w.marketRevision;q.issuerRevision=i.revision;q.quantity=2;q.gross=200;q.issuedAtMs=100;q.expiresAtMs=200;return q;}
custody::Intent Typed(const custody::Quote& q){return {q.id,q.issuer,q.incarnation,q.generation,q.quantity,q.playerRevision,q.worldRevision,q.marketRevision,q.issuerRevision,q.side};}
int main(int argc,char**argv){try{if(argc!=2)throw std::runtime_error("fresh fixture directory");const auto dir=std::filesystem::absolute(argv[1]);if(std::filesystem::exists(dir))throw std::runtime_error("existing fixture directory");std::filesystem::create_directories(dir);custody::Store store(dir/"custody.sqlite3");Need(store.Configure(Id(1),Id(2))==custody::Code::Committed);Need(store.RegisterPlayer(Id(1),Id(4),1)==custody::Code::Committed);const custody::Issuer issuer{Id(6),1,100,10,true};Need(store.PublishMarket(Id(1),store.ReadWorld()->revision,1,{&issuer,1})==custody::Code::Committed);
 const auto q=Quote(store,20);Need(store.PublishQuote(q,100)==custody::Code::Committed);const auto committed=store.Execute(q.context,Typed(q),101);Need(committed.receipt.has_value());const auto wire=*custody::ReceiptJson(*committed.receipt);const auto order=Intent(q);
 Session session{Roster{Id(3),Id(2),{Id(4),Id(5)}}};Database database;Adapter a;a.ticket=Ticket{Id(1),{Id(3),Id(2)}};a.custodyStore=&store;a.session=&session;a.database=&database;game::AuthenticatedActionContext auth{Id(3),Id(4),7};
 Check(a.CustodyAction(auth,order,"custody_execute")==wire&&a.syncCalls==0&&a.ownedCalls==0,"actual adapter recovers durable decision while failed/controller unavailable before Sync");
 Check(a.CustodyAction(auth,order,"custody_cancel")==wire&&a.syncCalls==0,"cancellation cannot reverse an already accepted decision");
 const auto cancelQuote=Quote(store,22);Need(store.PublishQuote(cancelQuote,100)==custody::Code::Committed);const auto cancelOrder=Intent(cancelQuote);auto foreign=auth;foreign.player=Id(5);
 Check(a.CustodyAction(foreign,cancelOrder,"custody_cancel")=="error:Conflict","approved peer cannot cancel another owner's quote");
 const auto cancelledWire=a.CustodyAction(auth,cancelOrder,"custody_cancel");const auto cancelled=store.LookupExecuted(cancelQuote.context,Typed(cancelQuote));
 Check(cancelled.receipt&&cancelled.receipt->outcome==custody::Outcome::Cancelled&&cancelledWire==*custody::ReceiptJson(*cancelled.receipt)&&a.syncCalls==0,"actual authenticated adapter durably cancels an undecided quote without native readiness");
 Check(a.CustodyAction(auth,cancelOrder,"custody_execute")==cancelledWire&&a.syncCalls==0,"delayed execution receives cancellation through the same authenticated adapter");
 const auto revision=store.ReadWorld()->revision;for(unsigned n=0;n<3;++n)Check(a.CustodyAction(auth,order,"custody_execute")==wire&&store.ReadWorld()->revision==revision,"exact adapter retry never executes or advances revision");
 auto altered=order;altered["quantity"]=std::uint64_t{3};Check(a.CustodyAction(auth,altered,"custody_execute")=="error:Conflict"&&a.syncCalls==0,"changed semantic intent gets no recovery receipt");
 auto wrong=auth;wrong.player=Id(5);Check(a.CustodyAction(wrong,order,"custody_execute")=="error:Conflict","another approved actor cannot recover someone else's quote");wrong=auth;wrong.player=Id(99);Check(a.CustodyAction(wrong,order,"custody_execute")=="error:custody_world_not_ready","unapproved actor rejected before lookup");wrong=auth;wrong.session=Id(8);Check(a.CustodyAction(wrong,order,"custody_execute")=="error:custody_world_not_ready","wrong current authenticated session rejected");wrong=auth;wrong.connectionGeneration=0;Check(a.CustodyAction(wrong,order,"custody_execute")=="error:custody_world_not_ready","unbound connection generation rejected");wrong=auth;wrong.player=Id(2);Check(a.CustodyAction(wrong,order,"custody_execute")=="error:custody_world_not_ready","host cannot retrieve guest decision");
 database.actorPresent=false;Check(a.CustodyAction(auth,order,"custody_execute")=="error:custody_world_not_ready","missing authenticated ledger roster actor rejected");database.actorPresent=true;
 a.ticket->worldId=Id(9);Check(a.CustodyAction(auth,order,"custody_execute")=="error:WrongWorld","trusted world binding mismatch rejected by store");a.ticket->worldId=Id(1);
 auto unpublished=order;unpublished["quote"]=Hex(Id(90));Check(a.CustodyAction(auth,unpublished,"custody_execute")=="error:custody_world_not_ready"&&a.syncCalls==0,"Missing cannot bypass suspended new-execution readiness");
 a.failed=false;a.owned=true;a.syncOkay=false;Check(a.CustodyAction(auth,unpublished,"custody_execute")=="error:custody_world_not_ready"&&a.syncCalls==1,"Missing still requires successful current Sync");a.syncOkay=true;Check(a.CustodyAction(auth,unpublished,"custody_execute")=="fresh_execution_path"&&a.syncCalls==2,"Missing reaches original execution gates only after current readiness");
 const auto rejected=Quote(store,21);Need(store.PublishQuote(rejected,100)==custody::Code::Committed);const auto rejection=store.Execute(rejected.context,Typed(rejected),201);Need(rejection.receipt&&rejection.receipt->outcome==custody::Outcome::QuoteExpired);a.failed=true;const auto rejectWire=*custody::ReceiptJson(*rejection.receipt);Check(a.CustodyAction(auth,Intent(rejected),"custody_execute")==rejectWire&&a.syncCalls==2,"only actual durable rejection is returned for native refund");
 std::cout<<checks<<" actual-source recovery routing checks passed; no native engine execution\n";return 0;}catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}catch(...){std::cerr<<"FAIL unexpected source guard\n";return 1;}}
`);
console.log('Generated actual authenticated recovery prefix and parsing fixtures.');
