#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "native-client-cash-grant.hpp"
#include "../ledger/shared-stock-custody.hpp"
#include "../gameplay/action-json.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>
namespace cg=stonks::cashgrant;namespace db=stonks::ledger;namespace cash=stonks::onboarding;
namespace {
unsigned passed=0;
void Check(bool b,const char* label){if(!b)throw std::runtime_error(label);++passed;std::cout<<"PASS "<<label<<'\n';}
db::Key Key(unsigned char n){db::Key k{};k[0]=n;return k;}
cg::Context Context(unsigned char p=2){return {Key(1),Key(90),Key(p),1,12,1,750000};}
cash::Market Market(cash::Date date,double p){return {800,date,{{Key(50),p},{Key(51),p*3}}};}
void Sql(const std::filesystem::path& path,const char* text){auto mod=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!mod)throw std::runtime_error("sqlite loader");
 auto open=reinterpret_cast<int(*)(const char*,void**,int,const char*)>(GetProcAddress(mod,"sqlite3_open_v2"));auto exec=reinterpret_cast<int(*)(void*,const char*,void*,void*,void*)>(GetProcAddress(mod,"sqlite3_exec"));auto close=reinterpret_cast<int(*)(void*)>(GetProcAddress(mod,"sqlite3_close_v2"));void* handle=nullptr;auto utf8=path.u8string();bool ok=open&&exec&&close&&open(reinterpret_cast<const char*>(utf8.c_str()),&handle,6,nullptr)==0;if(ok)ok=exec(handle,text,nullptr,nullptr,nullptr)==0;if(handle)close(handle);FreeLibrary(mod);if(!ok)throw std::runtime_error("test sqlite injection");}
void Setup(db::ReceiptStore& s){Check(s.BeginSession(Key(1))==db::ResultCode::Committed,"session starts");for(unsigned char n=2;n<7;++n)Check(s.AddActor(Key(n),"{\"state\":\"uninitialized\"}")==db::ResultCode::Committed,"authenticated roster actor reserved");Check(s.ConfigureOnboarding(Key(1),{Key(90),{1980,1,1},750000})==db::ResultCode::Committed,"native preset onboarding configured");}
std::string Replace(std::string s,std::string_view from,std::string_view to){auto at=s.find(from);if(at==s.npos)throw std::runtime_error("fixture replacement");s.replace(at,from.size(),to);return s;}
void Codec(const cg::Fact& fact){const auto encoded=cg::Encode(fact);Check(encoded.has_value()&&encoded->size()<4096,"grant fixed wire is bounded");const auto decoded=cg::Decode(*encoded);Check(decoded&&*decoded==fact,"strict wire roundtrip");Check(cg::Matches(fact,Context()),"authenticated creation affinity matches");
 auto other=Context();other.player=Key(3);Check(!cg::Matches(fact,other),"cross-player fact rejected");other=Context();other.world=Key(91);Check(!cg::Matches(fact,other),"cross-world fact rejected");other=Context();++other.incarnation;Check(!cg::Matches(fact,other),"old incarnation fact rejected");other=Context();++other.creationEpoch;Check(!cg::Matches(fact,other),"wrong epoch rejected");other=Context();++other.configurationRevision;Check(!cg::Matches(fact,other),"wrong configuration rejected");
 const auto bad=[&](std::string text,const char* label){Check(!cg::Decode(text),label);};
 bad(Replace(*encoded,"\"startingCash\":1500000","\"startingCash\":9000000"),"cash changed without receipt fingerprint rejected");
 bad(Replace(*encoded,"\"financialReady\":0","\"financialReady\":1"),"financial Ready claim rejected");
 bad(Replace(*encoded,"\"scaled\":1","\"scaled\":true"),"bool coercion rejected");
 bad(Replace(*encoded,"\"scaled\":1","\"scaled\":2"),"invalid scaled flag rejected");
 bad(Replace(*encoded,"\"schema\":1","\"schema\":2"),"unknown schema rejected");
 bad(Replace(*encoded,"\"schema\":1","\"schema\":1,\"sch\\u0065ma\":1"),"escaped duplicate key rejected");
 bad(Replace(*encoded,"\"schema\":1","\"schema\":1,\"extra\":0"),"unknown key rejected");
 bad(Replace(*encoded,"\"startingCash\":1500000","\"startingCash\":9007199254740992"),"integer overflow rejected");
 bad(Replace(*encoded,"\"startingCash\":1500000","\"startingCash\":\"1500000\""),"cash string rejected");
 bad(Replace(*encoded,"\"startingCash\":1500000","\"startingCash\":[]"),"REF-like container rejected");
 bad(Replace(*encoded,"\"schema\":1","\"schema\":1.0"),"noncanonical numeric envelope rejected");
 bad(" "+*encoded,"noncanonical whitespace rejected");bad(std::string(4097,'x'),"oversize wire rejected");
 auto changed=fact;changed.grantFingerprint[0]^=1;Check(!cg::Encode(changed),"invalid digest cannot encode");changed=fact;changed.world={};Check(!cg::Encode(changed),"zero world cannot encode");
 Check(encoded->find("\"financialReady\":0")!=encoded->npos&&encoded->find("wholeActorReady")==encoded->npos,"receipt grants no financial or whole actor Ready");
}

void Retirement(const std::filesystem::path& root){namespace c=stonks::custody;
 const auto grantsFile=root/"retire-grants.sqlite3",custodyFile=root/"retire-custody.sqlite3";
 auto grants=std::make_unique<db::ReceiptStore>(grantsFile);Setup(*grants);
 Check(cg::ObserveDaily(*grants,Key(1),Key(90),Market({1980,1,1},10))==db::ResultCode::Committed,"retirement fixture records initial market");
 Check(cg::ObserveDaily(*grants,Key(1),Key(90),Market({1980,2,1},10))==db::ResultCode::Committed,"retirement fixture records actual reference date");
 Check(cg::ObserveDaily(*grants,Key(1),Key(90),Market({1980,2,2},20))==db::ResultCode::Committed,"retirement fixture current prices double");
 const auto first=cg::Acquire(*grants,Context(),false);Check(first.fact&&first.fact->startingCash==1500000,"original native character gets its one grant");
 auto shared=std::make_unique<c::Store>(custodyFile);Check(shared->Configure(Key(90),Key(99))==c::Code::Committed,"retirement shared world configured");
 Check(shared->RegisterPlayer(Key(90),Key(2),1)==c::Code::Committed,"native character registers managed custody");
 const c::Issuer issuer{Key(50),1,100,20,true};Check(shared->PublishMarket(Key(90),shared->ReadWorld()->revision,1,{&issuer,1})==c::Code::Committed,"retirement native-style supply published");
 const auto w=*shared->ReadWorld();const auto p=*shared->ReadPlayer(Key(90),Key(2));const auto i=*shared->ReadIssuer(Key(90),Key(50));
 c::Quote q;q.context={Key(90),Key(1),Key(2)};q.id=Key(77);q.issuer=Key(50);q.nativeInputFingerprint[0]=1;q.incarnation=1;q.generation=1;q.playerRevision=p.revision;q.worldRevision=w.revision;q.marketRevision=w.marketRevision;q.issuerRevision=i.revision;q.quantity=25;q.gross=250;q.issuedAtMs=10;q.expiresAtMs=100;
 Check(shared->PublishQuote(q,10)==c::Code::Committed,"retirement fixture publishes native-style quote");
 c::Intent order{q.id,q.issuer,1,1,25,q.playerRevision,q.worldRevision,q.marketRevision,q.issuerRevision,c::Side::Buy};Check(shared->Execute(q.context,order,11).receipt->custodyCommitted,"retiring character owns actual shared allocation");
 auto wrong=Context();wrong.creationEpoch++;Check(!cg::RetireOwnedCharacter(*grants,*shared,wrong).grantRetired&&!shared->ReadPlayer(Key(90),Key(2))->retired,"wrong creation affinity cannot retire custody");
 Sql(grantsFile,"CREATE TRIGGER retirement_failure BEFORE INSERT ON character_retirements BEGIN SELECT RAISE(ABORT,'fixture'); END;");
 const auto before=*shared->ReadWorld();const auto pending=cg::RetireOwnedCharacter(*grants,*shared,Context());
 Check(pending.code==cg::RetirementCode::Pending&&pending.sharesReleased&&!pending.grantRetired,"cross-store interrupted retirement stays explicitly pending");
 Check(shared->ReadPlayer(Key(90),Key(2))->retired&&shared->ReadPlayer(Key(90),Key(2))->positions.empty()&&shared->ReadIssuer(Key(90),Key(50))->available==80,"pending retirement already fences old stock and releases supply");
 auto next=Context();next.incarnation=2;Check(!cg::Acquire(*grants,next,false).fact&&!grants->ReadCharacter(Key(2))->retired,"replacement cannot get cash while grant retirement has not committed");
 Check(cg::RetireOwnedCharacter(*grants,*shared,Context()).code==cg::RetirementCode::Pending&&shared->ReadWorld()->revision==before.revision+1,"retry through ledger failure never releases twice");
 grants.reset();shared.reset();grants=std::make_unique<db::ReceiptStore>(grantsFile);shared=std::make_unique<c::Store>(custodyFile);
 Check(shared->ReadPlayer(Key(90),Key(2))->retired&&!grants->ReadCharacter(Key(2))->retired,"crash/reopen preserves the explicit incomplete state");
 Sql(grantsFile,"DROP TRIGGER retirement_failure;");const auto complete=cg::RetireOwnedCharacter(*grants,*shared,Context());
 Check(complete.code==cg::RetirementCode::Retired&&complete.grantRetired&&complete.sharesReleased&&shared->ReadWorld()->revision==before.revision+1,"recovery finishes grant retirement against original immutable disposition");
 Check(grants->ReadRetirement(Key(2),1)->bytes.starts_with("NCR1|")&&grants->ReadCharacter(Key(2))->retired,"owner retirement retains fixed grant/disposition evidence");
 Check(cg::ObserveDaily(*grants,Key(1),Key(90),Market({1980,2,3},30))==db::ResultCode::Committed,"world market continues before replacement opens");
 const auto replacement=cg::Acquire(*grants,next,false);Check(replacement.fact&&replacement.fact->startingCash==2250000&&replacement.fact->incarnation==2,"replacement gets current scaled cash after both retirement commits");
 Check(shared->RegisterPlayer(Key(90),Key(2),2)==c::Code::Committed,"replacement binds exact next managed incarnation");
 Check(cg::RetireOwnedCharacter(*grants,*shared,Context()).code==cg::RetirementCode::Duplicate&&!grants->ReadCharacter(Key(2))->retired&&!shared->ReadPlayer(Key(90),Key(2))->retired,"late original loss report cannot retire new character or regrant cash");
 Check(cg::Acquire(*grants,next,true).code==cg::Code::Returning&&!cg::Acquire(*grants,Context(),false).fact,"registered replacement cannot repeat opening grant and old identity remains rejected");
}

void Run(const std::filesystem::path& root){const auto path=root/"grant.sqlite3";cg::Fact original;
 {db::ReceiptStore s(path);Setup(s);Check(cg::ObserveDaily(s,Key(1),Key(90),Market({1980,1,1},10))==db::ResultCode::Committed,"initial actual native date observed");auto rev=s.WorldRevision();Check(cg::ObserveDaily(s,Key(1),Key(90),Market({1980,1,1},999))==db::ResultCode::Duplicate&&s.WorldRevision()==rev,"intraday changed prices cannot recapture date");
 Check(cg::ObserveDaily(s,Key(1),Key(90),Market({1980,1,31},10))==db::ResultCode::Committed&&!s.ReadOnboarding()->reference,"pre-month date keeps reference pending");
 auto early=cg::Acquire(s,Context(4),false);Check(early.fact&&early.fact->startingCash==750000&&!early.fact->scaled,"early native character receives unchanged preset");
 Check(cg::ObserveDaily(s,Key(1),Key(90),Market({1980,2,1},10))==db::ResultCode::Committed&&s.ReadOnboarding()->reference->date==cash::Date{1980,2,1},"exact one-month native frame becomes immutable reference");
 Check(cg::ObserveDaily(s,Key(1),Key(90),Market({1980,2,2},20))==db::ResultCode::Committed,"new day works after independent grant advanced DB revision");
 const auto grant=cg::Acquire(s,Context(),false);Check(grant.code==cg::Code::Granted&&grant.fact&&grant.fact->startingCash==1500000&&grant.fact->scaled,"late join receives durable actual average-scaled grant");original=*grant.fact;Codec(original);
 const auto actor=s.ReadActor(Key(2));Check(actor&&actor->bytes.find("NCG1")!=actor->bytes.npos&&actor->bytes.find("TFIN")==actor->bytes.npos,"actor stores only NCG1 grant evidence");Check(!s.ReadFinancialCapability(Key(2)),"grant creates no financial capability");
 rev=s.WorldRevision();const auto retry=cg::Acquire(s,Context(),false);Check(retry.code==cg::Code::Existing&&retry.fact==grant.fact&&s.WorldRevision()==rev,"different RPC delivery retries reuse same immutable grant and revisions");
 Check(cg::ObserveDaily(s,Key(1),Key(90),Market({1980,2,3},30))==db::ResultCode::Committed,"next daily reference tracks current prices");rev=s.WorldRevision();const auto old=cg::Acquire(s,Context(),false);Check(old.fact==grant.fact&&s.WorldRevision()==rev,"new prices never rescale surviving character");
 const auto returning=cg::Acquire(s,Context(),true);Check(returning.code==cg::Code::Returning&&!returning.fact&&s.ReadActor(Key(2))->bytes==actor->bytes&&s.WorldRevision()==rev,"registered returning character never receives an applicable cash fact");
 const auto late=cg::Acquire(s,Context(3),false);Check(late.fact&&late.fact->startingCash==2250000,"later different player gets current scaled grant");
 Check(cg::ObserveDaily(s,Key(1),Key(90),Market({1980,2,2},20))==db::ResultCode::Conflict,"date regression rejected without rewriting reference");
 auto wrong=Context();wrong.creationEpoch++;Check(!cg::Acquire(s,wrong,false).fact,"existing grant cannot change creation epoch");
 db::Request retirement{Key(1),Key(2),90,db::Fingerprint("trusted actual retirement fixture")};Check(s.RetireCharacter(retirement,1,s.ReadActor(Key(2))->revision,"retired-native-grant-evidence").code==db::ResultCode::Committed,"trusted retirement required before replacement");
 auto replacement=Context();replacement.incarnation=2;const auto fresh=cg::Acquire(s,replacement,false);Check(fresh.code==cg::Code::Granted&&fresh.fact&&fresh.fact->startingCash==2250000&&fresh.fact->grantRequestId!=original.grantRequestId,"replacement receives new durable identity and current grant");Check(!cg::Acquire(s,Context(),false).fact,"old incarnation cannot claim replacement grant");
 }
 {db::ReceiptStore reopened(path);auto replacement=Context();replacement.incarnation=2;const auto fact=cg::Acquire(reopened,replacement,false);Check(fact.code==cg::Code::Existing&&fact.fact&&fact.fact->startingCash==2250000,"close/reopen preserves replacement receipt");Check(reopened.ReadOnboarding()->reference->date==cash::Date{1980,2,1},"reference persists without recapture");}
 const auto fault=root/"rollback.sqlite3";{db::ReceiptStore s(fault);Setup(s);Sql(fault,"CREATE TRIGGER injected_failure BEFORE INSERT ON receipts BEGIN SELECT RAISE(ABORT,'fixture'); END;");const auto before=s.WorldRevision();Check(cg::Acquire(s,Context(),false).code==cg::Code::StorageFailure&&!s.ReadCharacter(Key(2))&&s.ReadActor(Key(2))->revision==0&&s.WorldRevision()==before,"receipt failure atomically rolls back grant/evidence/revisions");Sql(fault,"DROP TRIGGER injected_failure;");Check(cg::Acquire(s,Context(),false).fact.has_value(),"rolled-back grant can safely retry");}
 const auto missed=root/"missing-reference.sqlite3";{db::ReceiptStore s(missed);Setup(s);Check(cg::ObserveDaily(s,Key(1),Key(90),Market({1980,2,2},20))==db::ResultCode::InvalidInput&&!s.ReadOnboarding()->latest,"missed month boundary is not replaced by a later price");}
}
}
int wmain(int argc,wchar_t** argv){try{if(argc!=2)throw std::runtime_error("fresh ignored test directory required");const auto root=std::filesystem::absolute(argv[1]);if(std::filesystem::exists(root))throw std::runtime_error("directory already exists");std::filesystem::create_directories(root);Run(root);Retirement(root);std::cout<<passed<<" native cash grant checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
