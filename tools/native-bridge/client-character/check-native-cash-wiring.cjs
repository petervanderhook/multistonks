// Detached fixtures compile the ACTUAL current bootstrap branch and native
// post-Create method. No game is launched and no runtime profile is accessed.
const fs=require('node:fs'),path=require('node:path');
const root=path.resolve(__dirname,'..'),out=path.join(root,'build/native-cash-grant');fs.mkdirSync(out,{recursive:true});
const gameplay=fs.readFileSync(path.join(root,'gameplay/native-gameplay.cpp'),'utf8');
const ncc=fs.readFileSync(path.join(__dirname,'native-client-character.cpp'),'utf8');
function body(text,marker){let at=text.indexOf(marker);if(at<0)throw Error('missing source marker');const start=text.indexOf('{',at);let depth=1,i=start+1,quote='',comment='';for(;i<text.length&&depth;i++){const c=text[i],next=text[i+1];if(comment==='line'){if(c==='\n')comment='';continue;}if(comment==='block'){if(c==='*'&&next==='/'){comment='';i++;}continue;}if(quote){if(c==='\\'){i++;continue;}if(c===quote)quote='';continue;}if(c==='/'&&next==='/'){comment='line';i++;continue;}if(c==='/'&&next==='*'){comment='block';i++;continue;}if(c==='"'||c==="'"){quote=c;continue;}if(c==='{')depth++;if(c==='}')depth--;}if(depth)throw Error('unbalanced source');return text.slice(start,i);}
const boot=body(gameplay,'if(configured&&ticket&&source&&nativeClientOwnedAllowed)');
const registration=body(gameplay,'if(kind=="client_local_character")');
const seam=body(ncc,'bool AfterControllerCreate(DWORD t)');
const continuation=body(ncc,'bool ContinueBegin(DWORD t)');
const creation=fs.readFileSync(path.join(root,'title-menu/host-creation.cpp'),'utf8');
const bindingSource=fs.readFileSync(path.join(root,'title-menu/host-creation-binding.cpp'),'utf8');
const opening=fs.readFileSync(path.join(root,'actor-initialization/native-host-opening.cpp'),'utf8');
const coreFail=body(creation,'bool NativeHostCreation::FailClientCreation()');
const allow=body(bindingSource,'bool HostCreationBinding::AllowGostart()');
const detour=body(opening,'RValue& Gostart(');
const allows=body(opening,'bool NativeHostOpening::AllowsGostart()');
if(!gameplay.includes('cashgrant::ObserveDaily')||!gameplay.includes('*kind=="native_cash_grant"')||!ncc.includes('phase!=Phase::WaitingGrant')||!ncc.includes('cashgrant::Matches(*fact,GrantContext(*active))'))throw Error('grant wiring missing');
const fixture=String.raw`
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../../client-character/native-client-cash-grant.hpp"
#include "../../src/native-client-permit.hpp"
#include "../../ledger/shared-stock-custody.hpp"
#include "../../ledger/opening-shares.hpp"
#include "../../gameplay/action-json.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <iostream>
#include <map>
#include <stdexcept>
namespace cg=stonks::cashgrant;namespace cashgrant=stonks::cashgrant;namespace ledger=stonks::ledger;namespace game=stonks::game;
namespace custody=stonks::custody;namespace aj=stonks::gameplay::actionjson;
constexpr std::uint64_t NativeConfigurationRevision=1;
unsigned passed=0;void Check(bool v,const char* n){if(!v)throw std::runtime_error(n);++passed;std::cout<<"PASS "<<n<<'\n';}
ledger::Key Key(unsigned char n){ledger::Key k{};k[0]=n;return k;}
void Need(bool b){if(!b)throw 1;}
std::uint64_t Money(double n){Need(std::isfinite(n)&&n>=0&&n<=9007199254740991.0&&std::floor(n)==n);return static_cast<std::uint64_t>(n);}
std::uint64_t UInt(const aj::Object& o,const char* key){const auto n=aj::Integer(o,key);Need(n.has_value());return *n;}
std::string Error(const char* code){return code;}
const std::string& Str(const aj::Object& o,const char* name){const auto* value=aj::String(o,name);Need(value);return *value;}
struct MarketFixture {struct Row{unsigned slot;bool active;std::uint64_t generation;};std::vector<Row> issuers{{0,true,1}};};
ledger::Key FreshWorldIssuer(const ledger::Key& world,unsigned slot,std::uint64_t generation){Need(world==Key(90)&&slot==0&&generation==1);return Key(50);}
namespace stonks::game {
enum class ActorBootstrapPhase{WaitingWorld,Unavailable,NativeClientOwned};
struct ActorBootstrap{ActorBootstrapPhase phase=ActorBootstrapPhase::WaitingWorld;std::optional<NativeClientPermit> nativePermit;};
struct AuthenticatedActionContext{ledger::Key session{},player{};};
}
struct Rules{ledger::Key session{},host{};double startingCash=750000;unsigned requestedDifficulty=1,cashPreset=2,companyCount=12,dividendsOption=0,luckOption=0,playerLimit=4;};
struct Ticket{ledger::Key worldId{};Rules context;};
struct Source{struct{struct{std::uint64_t creationEpoch=12;}provenance;}opening;};
struct Registered{std::uint64_t incarnation=1;bool retired=false;};
struct Custody{bool present=false;std::optional<Registered> ReadPlayer(const ledger::Key&,const ledger::Key&){return present?std::optional<Registered>{Registered{}}:std::nullopt;}};
struct Roster{ledger::Key session{};std::vector<ledger::Key> approvedActors;};
struct Session{Roster roster;std::optional<Roster> GetHostBootstrap(){return roster;}};
struct BootstrapFixture{
 bool configured=true,nativeClientOwnedAllowed=true;std::optional<Ticket> ticket;std::optional<Source> source{Source{}};ledger::ReceiptStore* receiptStore;Session* session;Custody* custodyStore;
 ledger::ReceiptStore* Store(){return receiptStore;}bool OwnedWorld(){return true;}
 game::ActorBootstrap Bootstrap(const game::AuthenticatedActionContext& c){game::ActorBootstrap out;`+`
 if(configured&&ticket&&source&&nativeClientOwnedAllowed)${boot}
 return out;}
};
`+String.raw`
struct RegistrationFixture{std::optional<Ticket> ticket;std::optional<Source> source{Source{}};ledger::ReceiptStore* receiptStore;custody::Store* custodyStore;bool stockProtectionRequired=false;
 std::optional<MarketFixture> frame=MarketFixture{};std::uint64_t playerChangeSerial=0;
 ledger::ReceiptStore* Store(){return receiptStore;}std::string CustodyStatus(const game::AuthenticatedActionContext&,const char*,bool){return "registered";}
 std::string Register(const game::AuthenticatedActionContext& c,const aj::Object& o){const auto incarnation=UInt(o,"incarnation");const std::string kind="client_local_character";
`+`if(kind=="client_local_character")${registration}
return {};}
};
`+String.raw`
constexpr int VALUE_REAL=0,VALUE_STRING=1,VALUE_BOOL=2,VALUE_UNDEFINED=3;
struct RValue{int m_Kind=VALUE_UNDEFINED;double n=0;std::string s;RValue()=default;explicit RValue(double v):m_Kind(VALUE_REAL),n(v){}explicit RValue(std::string v):m_Kind(VALUE_STRING),s(std::move(v)){}double ToDouble()const{return n;}std::string ToString()const{return s;}};
bool Numeric(const RValue& v){return v.m_Kind==VALUE_REAL;}
namespace titlemenu{enum class CreationAuthorityKind{HostWorld,ClientLocal};enum class HostCreationPhase{HostCharacter,CreatingWorld,Failed};}
namespace creation{using Key=ledger::Key;}
struct Affinity{ledger::Key session{},remoteWorld{},player{};std::uint64_t configurationRevision=1,creationEpoch=12,incarnation=1;};
struct JoinWorld{Affinity authority;struct Request{std::uint64_t requestId=0;}nativeRules;};
cg::Context GrantContext(const JoinWorld& j){const auto& a=j.authority;return {a.session,a.remoteWorld,a.player,a.configurationRevision,a.creationEpoch,a.incarnation,750000};}
std::optional<unsigned> Slot(const std::string& s){return s=="saveslot_0"?std::optional<unsigned>{0}:std::nullopt;}
struct LocalTicket{ledger::Key worldId{};struct{ledger::Key session{},host{};std::string slotKey="saveslot_0";}context;};
struct Binding{titlemenu::CreationAuthorityKind kind=titlemenu::CreationAuthorityKind::ClientLocal;titlemenu::HostCreationPhase phase=titlemenu::HostCreationPhase::HostCharacter;std::optional<LocalTicket> ticket;unsigned begins=0;
 auto AuthorityKind(){return kind;}auto Phase(){return phase;}auto PendingLocalCharacter(){return ticket;}bool BeginTrustedClient(DWORD,const JoinWorld::Request&){++begins;return true;}};
enum class Phase{WaitingGrant,Failed,OpeningNative};
struct Callbacks{std::function<std::optional<cg::Fact>(const JoinWorld&)>readCashGrant;std::function<bool(const JoinWorld&)>requestCashGrant;std::function<std::optional<std::string>(const JoinWorld&)>cashGrantFailure;};
struct NativeSeam{
 DWORD thread=GetCurrentThreadId();bool valid=true;std::optional<JoinWorld> active;Binding* binding;std::optional<cg::Fact> cashGrant;std::optional<std::int64_t> grantAppliedController;std::optional<creation::Key> grantAppliedTicket;std::map<std::string,RValue> values;unsigned writes=0,throwWriteAt=0,corruptWriteAt=0;std::int64_t controller=500;Callbacks callbacks;Phase phase=Phase::WaitingGrant;std::uint64_t localRequest=0;
 bool OnThread(){return GetCurrentThreadId()==thread;}bool Authority(){return valid;}void At(const char*){}void State(Phase p,const char*){phase=p;}std::optional<int> Control(std::int64_t* id){*id=controller;return 1;}RValue Global(const char* name){return values[name];}void Set(const char* name,const RValue& value){++writes;if(throwWriteAt==writes)throw 1;values[name]=value;if(corruptWriteAt==writes)values[name]=RValue(123.0);}
 bool ContinueBegin(DWORD t)`+continuation+String.raw`
 bool AfterControllerCreate(DWORD t)`+seam+String.raw`
};
using CreationAuthorityKind=titlemenu::CreationAuthorityKind;using HostCreationPhase=titlemenu::HostCreationPhase;
struct CoreFailure{bool ownsEpoch_=true;std::optional<int>clientAuthority_{1};titlemenu::HostCreationPhase phase_=titlemenu::HostCreationPhase::HostCharacter;bool OnThread(){return true;}bool Fail(const char*){phase_=titlemenu::HostCreationPhase::Failed;return false;}
 bool FailClientCreation()`+coreFail+String.raw`
};
struct Decision{bool owned=true;CreationAuthorityKind kind=CreationAuthorityKind::ClientLocal;HostCreationPhase phase=HostCreationPhase::Failed;bool OwnsContinuation()const{return owned;}auto AuthorityKind()const{return kind;}auto Phase()const{return phase;}
 bool AllowGostart()const noexcept`+allow+String.raw`
};
struct NativeHostOpening{struct CustodyGate{bool empty=true;bool Empty()const{return empty;}};struct Impl{DWORD thread=GetCurrentThreadId();std::function<bool()>continuationGate;bool disposableAttempted=false;CustodyGate retainedCustody,constructedCustody;}state;Impl*impl_=&state;unsigned before=0,after=0;bool returned=false;
 bool AllowsGostart()const noexcept`+allows+String.raw`
 void BeforeGostart(){++before;}void AfterGostart(bool value){++after;returned=value;}
};
struct CInstance{};unsigned originals=0,leases=0;struct CallLease{CallLease(){++leases;}~CallLease(){--leases;}};NativeHostOpening* owner=nullptr;
RValue& Original(CInstance*,CInstance*,RValue& result,int,RValue**){++originals;result=RValue(7.0);return result;}
struct Hook{decltype(&Original) original=&Original;};Hook hooks[1];
RValue& Gostart(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args)`+detour+String.raw`
bool Throws(auto fn){try{fn();return false;}catch(...){return true;}}
int wmain(int argc,wchar_t** argv){try{if(argc!=2)throw std::runtime_error("fresh fixture path required");const auto dir=std::filesystem::absolute(argv[1]);if(std::filesystem::exists(dir))throw std::runtime_error("existing fixture directory");std::filesystem::create_directories(dir);
 ledger::ReceiptStore db(dir/"fixture.sqlite3");Need(db.BeginSession(Key(1))==ledger::ResultCode::Committed);for(unsigned char player=2;player<4;++player)Need(db.AddActor(Key(player),"{\"state\":\"uninitialized\"}")==ledger::ResultCode::Committed);Need(db.ConfigureOnboarding(Key(1),{Key(90),{1980,1,1},750000})==ledger::ResultCode::Committed);
 Session session{{Key(1),{Key(2),Key(9)}}};Custody custody;BootstrapFixture view;view.ticket=Ticket{Key(90),{Key(1),Key(9)}};view.receiptStore=&db;view.session=&session;view.custodyStore=&custody;game::AuthenticatedActionContext auth{Key(1),Key(2)};
 auto before=view.Bootstrap(auth);Check(before.phase==game::ActorBootstrapPhase::NativeClientOwned&&before.nativePermit&&before.nativePermit->startingCash==750000,"actual native bootstrap branch emits preset permit before grant");
 custody::Store custodyLedger(dir/"custody.sqlite3");Need(custodyLedger.Configure(Key(90),Key(9))==custody::Code::Committed);RegistrationFixture registering{view.ticket,Source{},&db,&custodyLedger};const auto registrationRequest=aj::Parse("{\"kind\":\"client_local_character\",\"configurationRevision\":1,\"incarnation\":1}");Need(registrationRequest.has_value());
 Check(registering.Register(auth,*registrationRequest)=="native_cash_grant_required"&&!custodyLedger.ReadPlayer(Key(90),Key(2)),"actual registration refuses native character report without durable NCG1 grant");
 Need(cg::ObserveDaily(db,Key(1),Key(90),{1,{1980,2,1},{{Key(50),10}}})==ledger::ResultCode::Committed);Need(cg::ObserveDaily(db,Key(1),Key(90),{2,{1980,2,2},{{Key(50),20}}})==ledger::ResultCode::Committed);
 const cg::Context context{Key(1),Key(90),Key(2),1,12,1,750000};auto grant=cg::Acquire(db,context,false);Need(grant.fact.has_value());Check(db.ReadActor(Key(2))->revision==1,"durable NCG1 grant advanced actual actor revision");
 custody::OpeningShares opening{};opening[0]={2,7};auto perk=*registrationRequest;perk["openingShares"]=custody::EncodeOpeningShares(opening);
 Check(registering.Register(auth,perk)=="opening_market_changed"&&!custodyLedger.ReadPlayer(Key(90),Key(2)),"stale opening issuer cannot register");
 opening[0]={1,7};perk["openingShares"]=custody::EncodeOpeningShares(opening);
 const custody::Issuer issuer{Key(50),1,20,15,true};Need(custodyLedger.PublishMarket(Key(90),custodyLedger.ReadWorld()->revision,1,{&issuer,1})==custody::Code::Committed);
 Check(registering.Register(auth,perk)=="registered"&&custodyLedger.ReadPlayer(Key(90),Key(2))->positions.at(0).quantity==5,"opening shares capped at free supply");
 const auto custodyBefore=custodyLedger.ReadWorld()->revision;
 Check(registering.Register(auth,perk)=="registered"&&custodyLedger.ReadWorld()->revision==custodyBefore,"opening share retry cannot repeat the allotment");
 const auto grantRevision=db.WorldRevision();Check(registering.Register(auth,*registrationRequest)=="registered"&&custodyLedger.ReadPlayer(Key(90),Key(2))&&db.WorldRevision()==grantRevision,"actual registration verifies existing NCG1 without minting another grant");
 Check(registering.Register(auth,*registrationRequest)=="registered"&&db.WorldRevision()==grantRevision,"actual returning registration is idempotent");
 auto otherIncarnation=*registrationRequest;otherIncarnation["incarnation"]=std::uint64_t{2};Check(registering.Register(auth,otherIncarnation)=="custody_permit_mismatch","actual registration rejects another incarnation");
 auto legacy=auth;legacy.player=Key(3);Need(custodyLedger.RegisterPlayer(Key(90),Key(3),1)==custody::Code::Committed);Check(registering.Register(legacy,*registrationRequest)=="registered"&&!db.ReadCharacter(Key(3)),"actual verified legacy custody return creates no retroactive cash grant");
 auto after=view.Bootstrap(auth);Check(after.phase==game::ActorBootstrapPhase::NativeClientOwned&&after.nativePermit==before.nativePermit,"actual post-grant bootstrap keeps native permit despite NCG1 and actor revision");Check(game::EncodeNativeClientPermit(*after.nativePermit).has_value(),"native preset permit remains canonical and valid");
 auto wrong=auth;wrong.player=Key(8);Check(view.Bootstrap(wrong).phase==game::ActorBootstrapPhase::Unavailable,"unapproved peer cannot recover a permit");
 Binding binding;binding.ticket=LocalTicket{Key(70),{Key(1),Key(2),"saveslot_0"}};NativeSeam local;local.binding=&binding;local.active=JoinWorld{{Key(1),Key(90),Key(2)}};local.cashGrant=grant.fact;local.values={{"startmode",RValue(1.0)},{"money",RValue(750000.0)},{"start_money",RValue(750000.0)},{"current_save_slot",RValue(std::string("saveslot_0"))}};
 const auto fresh=local;Check(local.AfterControllerCreate(local.thread)&&local.values["money"].n==1500000&&local.values["start_money"].n==1500000&&local.writes==2,"actual post-Create method applies grant only to two native cash fields");
 local.values["money"]=RValue(100000.0);Check(local.AfterControllerCreate(local.thread)&&local.values["money"].n==100000&&local.writes==2,"repeat callback preserves later native TrueBusinessman cash override");
 local.controller++;Check(Throws([&]{local.AfterControllerCreate(local.thread);})&&local.writes==2,"different controller cannot reuse applied grant");
 auto failed=fresh;failed.valid=false;Check(Throws([&]{failed.AfterControllerCreate(failed.thread);})&&failed.writes==0,"disconnected authority cannot apply cash");
 failed=fresh;failed.values["startmode"]=RValue(0.0);Check(Throws([&]{failed.AfterControllerCreate(failed.thread);})&&failed.writes==0,"post-perk or loaded controller cannot apply cash");
 failed=fresh;failed.values["money"]=RValue(1.0);Check(Throws([&]{failed.AfterControllerCreate(failed.thread);})&&failed.writes==0,"changed native preset fails before writes");
 failed=fresh;failed.values["money"].m_Kind=VALUE_BOOL;Check(Throws([&]{failed.AfterControllerCreate(failed.thread);})&&failed.writes==0,"native bool cannot masquerade as cash");
 failed=fresh;failed.values["start_money"]=RValue();Check(Throws([&]{failed.AfterControllerCreate(failed.thread);})&&failed.writes==0,"missing native cash field not fabricated");
 failed=fresh;failed.values["current_save_slot"]=RValue(std::string("saveslot_1"));Check(Throws([&]{failed.AfterControllerCreate(failed.thread);})&&failed.writes==0,"other slot cannot receive grant");
 failed=fresh;failed.cashGrant->player=Key(3);Check(Throws([&]{failed.AfterControllerCreate(failed.thread);})&&failed.writes==0,"other player grant fails before writes");
 failed=fresh;failed.active.reset();Check(failed.AfterControllerCreate(failed.thread)&&failed.writes==0,"unrelated host and SP Create untouched");
 for(unsigned at=1;at<=2;++at){failed=fresh;failed.throwWriteAt=at;Check(Throws([&]{failed.AfterControllerCreate(failed.thread);})&&failed.values["money"].n==750000&&failed.values["start_money"].n==750000&&!failed.grantAppliedController,"either native setter exception restores both original fields");}
 failed=fresh;failed.corruptWriteAt=2;Check(Throws([&]{failed.AfterControllerCreate(failed.thread);})&&failed.values["money"].n==750000&&failed.values["start_money"].n==750000&&!failed.grantAppliedController,"native readback mismatch restores both original fields");
 auto waiting=fresh;waiting.callbacks.readCashGrant=[](const auto&)->std::optional<cg::Fact>{return {};};unsigned requested=0;waiting.callbacks.requestCashGrant=[&](const auto&){++requested;return true;};Check(waiting.ContinueBegin(waiting.thread)&&requested==1&&waiting.phase==Phase::WaitingGrant&&binding.begins==0,"actual continuation waits for authenticated fact without opening native flow");
 waiting.callbacks.cashGrantFailure=[](const auto&)->std::optional<std::string>{return "Load your existing multiplayer character.";};Check(!waiting.ContinueBegin(waiting.thread)&&waiting.phase==Phase::Failed&&binding.begins==0,"actual Returning/fatal callback terminates wait without native cash mutation");
 waiting=fresh;waiting.callbacks.readCashGrant=[&](const auto&){return grant.fact;};waiting.callbacks.requestCashGrant=[](const auto&){return true;};Check(waiting.ContinueBegin(waiting.thread)&&waiting.phase==Phase::OpeningNative&&binding.begins==1&&waiting.writes==1&&waiting.values["money"].n==750000,"actual valid grant opens ORIGINAL native flow without early cash writes");
 custody.present=true;const auto revision=db.WorldRevision();Check(cg::Acquire(db,context,true).code==cg::Code::Returning&&db.WorldRevision()==revision&&view.Bootstrap(auth).phase==game::ActorBootstrapPhase::NativeClientOwned,"registered returning flow preserves original native permit without regrant");
 CoreFailure core;Check(core.FailClientCreation()&&core.ownsEpoch_&&core.phase_==HostCreationPhase::Failed,"actual core failure retains owned epoch while terminal journal can persist");
 core.clientAuthority_.reset();core.phase_=HostCreationPhase::HostCharacter;Check(!core.FailClientCreation()&&core.phase_==HostCreationPhase::HostCharacter,"actual client failure API cannot fail host or SP continuation");
 NativeHostOpening capture;Decision decision;capture.state.continuationGate=[&]{return decision.AllowGostart();};owner=&capture;RValue result;Gostart(nullptr,nullptr,result,0,nullptr);Check(originals==0&&capture.before==0&&capture.after==0&&leases==0,"actual detour blocks owned failed ClientLocal before capture/original");
 decision.kind=CreationAuthorityKind::HostWorld;Gostart(nullptr,nullptr,result,0,nullptr);Check(originals==1&&capture.before==1&&capture.after==1&&capture.returned&&result.n==7&&leases==0,"actual detour forwards failed Host original exactly once");
 decision.kind=CreationAuthorityKind::ClientLocal;decision.owned=false;Gostart(nullptr,nullptr,result,0,nullptr);Check(originals==2&&capture.before==2&&capture.after==2,"actual detour forwards unrelated SP/unowned original exactly once");
 decision.owned=true;decision.phase=HostCreationPhase::HostCharacter;Gostart(nullptr,nullptr,result,0,nullptr);Check(originals==3&&capture.before==3&&capture.after==3,"actual detour forwards healthy native client original exactly once");
 capture.state.continuationGate={};Gostart(nullptr,nullptr,result,0,nullptr);Check(originals==4&&capture.before==4&&capture.after==4,"actual unarmed default gate forwards original exactly once");
 capture.state.disposableAttempted=true;Gostart(nullptr,nullptr,result,0,nullptr);Check(originals==4,"disposable creation never reopens ordinary finalization");capture.state.disposableAttempted=false;capture.state.retainedCustody.empty=false;Gostart(nullptr,nullptr,result,0,nullptr);Check(originals==4,"retained creation never reopens ordinary finalization");capture.state.retainedCustody.empty=true;capture.state.constructedCustody.empty=false;Gostart(nullptr,nullptr,result,0,nullptr);Check(originals==4,"constructed creation never reopens ordinary finalization");
 std::cout<<passed<<" actual-source cash wiring checks passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
`;
fs.writeFileSync(path.join(out,'cash-wiring-check.cpp'),fixture);
console.log('Generated actual-source bootstrap and post-Create fixtures.');
