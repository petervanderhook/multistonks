#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "starting-cash.hpp"
#include "../ledger/receipt-store.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
namespace cash=stonks::onboarding;
namespace db=stonks::ledger;
namespace {
unsigned passes=0;
void Check(bool yes,const char* name){if(!yes)throw std::runtime_error(name);++passes;std::cout<<"PASS "<<name<<'\n';}
cash::Key Id(unsigned char x){cash::Key k{};k[0]=x;return k;}
cash::Config Config(){return {Id(90),{1980,1,31},750000};}
cash::Market Mark(std::uint64_t revision,cash::Date date,std::initializer_list<double> prices){cash::Market m{revision,date,{}};unsigned char n=1;for(auto p:prices)m.companies.push_back({Id(n++),p});return m;}
db::CharacterRequest Create(unsigned char player,std::uint64_t request=1,std::uint64_t previous=0,std::uint64_t actorRevision=0,unsigned char session=1){return {Id(session),Id(player),Id(90),request,previous,actorRevision,db::Fingerprint("validated native choices")};}
std::string State(std::uint64_t cash){return "{\"cash\":"+std::to_string(cash)+",\"fixture\":true}";}
constexpr auto Reserved="{\"state\":\"uninitialized\"}";
void Reserve(db::ReceiptStore& s){if(s.BeginSession(Id(1))!=db::ResultCode::Committed)throw std::runtime_error("session setup");for(unsigned char i=10;i<14;++i)if(s.AddActor(Id(i),Reserved)!=db::ResultCode::Committed)throw std::runtime_error("actor setup");if(s.ConfigureOnboarding(Id(1),Config())!=db::ResultCode::Committed)throw std::runtime_error("world setup");}
void RawSql(const std::filesystem::path& path,const char* sql){
    auto module=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!module)throw std::runtime_error("test SQLite");
    auto open=reinterpret_cast<int(*)(const char*,void**,int,const char*)>(GetProcAddress(module,"sqlite3_open_v2"));
    auto exec=reinterpret_cast<int(*)(void*,const char*,void*,void*,void*)>(GetProcAddress(module,"sqlite3_exec"));
    auto close=reinterpret_cast<int(*)(void*)>(GetProcAddress(module,"sqlite3_close_v2"));
    void* handle=nullptr;auto utf8=path.u8string();bool ok=open&&exec&&close&&open(reinterpret_cast<const char*>(utf8.c_str()),&handle,6,nullptr)==0;
    if(ok)ok=exec(handle,sql,nullptr,nullptr,nullptr)==0;if(handle)close(handle);FreeLibrary(module);if(!ok)throw std::runtime_error("injected SQL failed");
}
void CrashGrant(const std::filesystem::path& path){
    wchar_t exe[32768]{};GetModuleFileNameW(nullptr,exe,32768);
    std::wstring command=L"\""+std::wstring(exe)+L"\" --grant-crash \""+path.wstring()+L"\"";
    STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION process{};
    if(!CreateProcessW(exe,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&process))throw std::runtime_error("crash child");
    auto waited=WaitForSingleObject(process.hProcess,10000);DWORD code=0;GetExitCodeProcess(process.hProcess,&code);
    if(waited==WAIT_TIMEOUT)TerminateProcess(process.hProcess,43);CloseHandle(process.hThread);CloseHandle(process.hProcess);
    if(waited!=WAIT_OBJECT_0||code!=42)throw std::runtime_error("grant crash outcome");
}
void Model(){
    Check(cash::MonthBoundary({1980,1,31})==cash::Date{1980,2,29}&&cash::MonthBoundary({1981,1,31})==cash::Date{1981,2,28},"one calendar month clamps leap/non-leap month end");
    Check(cash::MonthBoundary({1999,12,31})==cash::Date{2000,1,31}&&!cash::ValidDate({1900,2,29})&&cash::ValidDate({2000,2,29}),"year rollover and century calendar rules");
    Check(!cash::Configure({{},Config().start,750000})&&!cash::Configure({Id(90),{1980,2,30},750000})&&!cash::Configure({Id(90),Config().start,0}),"invalid world/date/base cash rejected");
    auto p=*cash::Configure(Config());Check(cash::StartingCash(p).cash==750000&&!cash::StartingCash(p).scaled,"birth character gets base cash before first settled market");
    Check(cash::Observe(p,Mark(1,{1980,2,28},{10,30}))==cash::Code::Accepted&&cash::StartingCash(p).cash==750000&&!p.reference,"before month boundary remains base cash");
    Check(cash::Observe(p,Mark(2,{1980,2,29},{5000,15000}))==cash::Code::Accepted&&p.reference&&cash::StartingCash(p).cash==750000,"reference captured at exact settled boundary");
    auto reference=p.reference;
    Check(cash::Observe(p,Mark(3,{1980,3,1},{10000,30000}))==cash::Code::Accepted&&cash::StartingCash(p).cash==1500000&&p.reference==reference,"750k reference10k current20k yields1.5m without recapture");
    Check(cash::Observe(p,Mark(4,{1980,3,2},{2500,7500}))==cash::Code::Accepted&&cash::StartingCash(p).cash==375000,"falling average lowers new-character grant");
    Check(cash::Observe(p,Mark(5,{1980,3,3},{30000}))==cash::Code::Accepted&&cash::StartingCash(p).cash==2250000,"changed company population uses mean rather than sum");
    auto reversed=*p.latest;std::reverse(reversed.companies.begin(),reversed.companies.end());Check(cash::Observe(p,reversed)==cash::Code::Duplicate&&p.reference==reference,"same canonical snapshot retry preserves immutable reference");
    auto before=p;auto invalid=*p.latest;invalid.companies[0].unitPrice=0;Check(cash::Observe(p,invalid)==cash::Code::InvalidMarket&&p==before,"zero price rejects without changing policy");
    invalid=*p.latest;invalid.revision++;invalid.date={1980,3,4};invalid.companies.push_back(invalid.companies[0]);Check(cash::Observe(p,invalid)==cash::Code::InvalidMarket&&p==before,"duplicate company identity rejects instead of biasing average");
    invalid=*p.latest;invalid.revision++;invalid.companies[0].unitPrice=std::numeric_limits<double>::infinity();Check(cash::Observe(p,invalid)==cash::Code::InvalidMarket&&p==before,"nonfinite price rejected");
    Check(cash::Observe(p,Mark(4,{1980,3,4},{4}))==cash::Code::StaleMarket&&p==before,"stale revision cannot rewrite settled price level");
    Check(cash::Observe(p,Mark(6,{1980,3,3},{4}))==cash::Code::StaleMarket&&p==before,"same calendar day is not a second settlement");
    auto missing=*cash::Configure(Config());Check(cash::Observe(missing,Mark(8,{1980,3,1},{20000}))==cash::Code::ReferenceMissing&&!missing.latest&&!missing.reference,"missed boundary cannot silently anchor to a later day");
    auto bytes=cash::Encode(p);Check(bytes&&cash::Decode(*bytes)==p,"reference/date/company set/rule survive private codec roundtrip");
    auto malformed=*bytes;malformed+='x';Check(!cash::Decode(malformed)&&!cash::Decode(bytes->substr(0,bytes->size()-1)),"trailing and truncated policy bytes rejected");
    auto badRule=p;badRule.config.ruleRevision=2;Check(!cash::Encode(badRule)&&cash::StartingCash(badRule).code==cash::Code::InvalidPolicy,"unknown starting-cash rule cannot mint");
    auto half=*cash::Configure({Id(90),{1980,1,1},1});cash::Observe(half,Mark(1,{1980,2,1},{2}));cash::Observe(half,Mark(2,{1980,2,2},{1}));Check(cash::StartingCash(half).cash==1,"exact half native currency rounds upward");
    auto tiny=half;tiny.reference->companies[0].unitPrice=std::numeric_limits<double>::denorm_min();tiny.latest->companies[0].unitPrice=std::numeric_limits<double>::denorm_min();Check(cash::StartingCash(tiny).cash==1,"smallest positive binary64 price ratio remains exact");
    tiny.latest->companies[0].unitPrice=static_cast<double>(cash::MaxMoney);Check(cash::StartingCash(tiny).code==cash::Code::Overflow,"huge ratio rejects rather than overflowing or clamping cash");
    auto maximum=*cash::Configure({Id(90),{1980,1,1},cash::MaxMoney});auto mark=Mark(1,{1980,2,1},{});for(unsigned char i=1;i<=30;++i)mark.companies.push_back({Id(i),static_cast<double>(cash::MaxMoney)});cash::Observe(maximum,mark);Check(cash::StartingCash(maximum).cash==cash::MaxMoney,"thirty maximum prices and maximum base do not overflow intermediates");
    auto fraction=*cash::Configure({Id(90),{1980,1,1},3});cash::Observe(fraction,Mark(1,{1980,2,1},{0.125,0.375}));cash::Observe(fraction,Mark(2,{1980,2,2},{0.5}));Check(cash::StartingCash(fraction).cash==6,"fractional native prices retain full precision without invented cents");
    auto edge=*cash::Configure({Id(90),{1980,1,1},5});cash::Observe(edge,Mark(1,{1980,2,1},{4}));cash::Observe(edge,Mark(2,{1980,2,2},{7205759403792793.0}));Check(cash::StartingCash(edge).cash==cash::MaxMoney&&cash::StartingCash(edge).code==cash::Code::Accepted,"fraction above maximum that rounds to maximum remains representable");
    edge=*cash::Configure({Id(90),{1980,1,1},3});cash::Observe(edge,Mark(1,{1980,2,1},{2}));cash::Observe(edge,Mark(2,{1980,2,2},{6004799503160661.0}));Check(cash::StartingCash(edge).code==cash::Code::Overflow,"half above maximum rejects rounded overflow");
    bool exact=true;for(std::uint64_t i=1;i<=300;++i){auto test=*cash::Configure({Id(90),{1980,1,1},i*7919});cash::Observe(test,Mark(1,{1980,2,1},{static_cast<double>(i+7),static_cast<double>(i+11)}));cash::Observe(test,Mark(2,{1980,2,2},{static_cast<double>(i*3+1)}));const auto n=i*7919*(i*3+1),d=i+9;exact&=cash::StartingCash(test).cash==(n/d+(2*(n%d)>=d));}Check(exact,"three hundred independent integer-rational grant cases match");
}
void Store(const std::filesystem::path& root){
    const auto path=root/L"onboarding.db";
    {
        db::ReceiptStore first(path);Reserve(first);db::ReceiptStore second(path);
        Check(first.ConfigureOnboarding(Id(1),Config())==db::ResultCode::Duplicate,"same world config retry is durable duplicate");
        auto changed=Config();changed.baseCash=500000;Check(first.ConfigureOnboarding(Id(1),changed)==db::ResultCode::Conflict,"different base cannot replace an accepted world config");
        Check(first.AdvanceWorld(0)==db::ResultCode::Conflict&&first.WorldRevision()==0,"generic calendar marker cannot bypass configured-world reference capture");
        db::Request bypass{Id(1),Id(10),9,db::Fingerprint("uninitialized mutation bypass")};
        Check(first.Record(bypass,"blocked",db::Mutation{0,0,State(9000000)}).code==db::ResultCode::Conflict&&first.ReadActor(Id(10))->bytes==Reserved,"generic mutation cannot initialize an uncreated character");
        unsigned calls=0;auto factory=[&](std::uint64_t n){++calls;return State(n);};
        auto born=first.InitializeCharacter(Create(10),factory);
        Check(born.code==db::ResultCode::Committed&&born.receipt->bytes.find("\"cash\":750000")!=std::string::npos&&second.ReadActor(Id(10))->bytes==State(750000)&&second.WorldRevision()==1,"grant/private state/receipt commit atomically at birth");
        Check(second.InitializeCharacter(Create(10),factory).code==db::ResultCode::Duplicate&&calls==1&&second.WorldRevision()==1,"duplicate request never calls factory or grants twice");
        Check(second.InitializeCharacter(Create(10,2),factory).code==db::ResultCode::Conflict&&calls==1,"new request ID cannot create a second live character");
        auto altered=Create(10);altered.selectionFingerprint=db::Fingerprint("changed choices");Check(first.InitializeCharacter(altered,factory).code==db::ResultCode::Conflict,"same ID with changed validated selection conflicts");
        Check(first.RecordSettledMarket(Id(1),1,Mark(2,{1980,2,28},{5000,15000}))==db::ResultCode::Committed&&second.InitializeCharacter(Create(11),State).code==db::ResultCode::Committed&&second.ReadActor(Id(11))->bytes==State(750000),"late first character before one month gets base cash");
        auto before=second.ReadOnboarding();RawSql(path,"CREATE TRIGGER injected_boundary_failure BEFORE UPDATE ON onboarding_world BEGIN SELECT RAISE(ABORT,'boundary fault'); END;");
        Check(first.RecordSettledMarket(Id(1),3,Mark(4,{1980,2,29},{5000,15000}))==db::ResultCode::StorageFailure&&second.ReadOnboarding()==before&&second.WorldRevision()==3,"boundary storage fault preserves policy and world revision together");
        RawSql(path,"DROP TRIGGER injected_boundary_failure;");
        Check(first.RecordSettledMarket(Id(1),3,Mark(4,{1980,2,29},{5000,15000}))==db::ResultCode::Committed&&first.RecordSettledMarket(Id(1),4,Mark(5,{1980,3,1},{10000,30000}))==db::ResultCode::Committed,"exact boundary retry then later market commit");
        Check(second.InitializeCharacter(Create(12),State).code==db::ResultCode::Committed&&first.ReadActor(Id(12))->bytes==State(1500000)&&first.ReadActor(Id(10))->bytes==State(750000),"late join scales only new character; survivor wealth unchanged");
        db::Request retire{Id(1),Id(10),3,db::Fingerprint("retire incarnation1 estate disposed")};
        Check(first.RetireCharacter(retire,1,1,"{\"estate\":\"disposed-fixture\"}").code==db::ResultCode::Committed&&second.RetireCharacter(retire,1,1,"ignored retry").code==db::ResultCode::Duplicate&&second.WorldRevision()==7,"retirement and estate disposition persist once");
        db::Request deadMutation{Id(1),Id(10),8,db::Fingerprint("old incarnation mutation")};
        Check(first.Record(deadMutation,"blocked",db::Mutation{2,7,State(9000000),1}).code==db::ResultCode::Conflict&&first.ReadCharacter(Id(10))->retired,"retired character cannot receive an ordinary financial mutation");
        Check(second.InitializeCharacter(Create(10,4,1,2),State).code==db::ResultCode::Committed&&first.ReadActor(Id(10))->bytes==State(1500000)&&first.ReadActor(Id(10))->revision==3,"replacement receives current scaled grant in new incarnation");
        Check(first.ReadRetirement(Id(10),1)->bytes=="{\"estate\":\"disposed-fixture\"}"&&first.ReadRetirement(Id(10),1)->revision==2,"replacement retains immutable prior-incarnation estate state");
        Check(first.Record(deadMutation,"blocked",db::Mutation{3,8,State(9000000),1}).code==db::ResultCode::Conflict&&first.ReadCharacter(Id(10))->incarnation==2,"old-character command cannot mutate replacement even with current revisions");
        Check(first.Record(deadMutation,"blocked",db::Mutation{3,8,State(9000000)}).code==db::ResultCode::Conflict,"configured-world mutation must bind an explicit incarnation");
        Check(first.InitializeCharacter(Create(10,5,1,3),State).code==db::ResultCode::Conflict&&first.WorldRevision()==8,"old retirement cannot mint another replacement");
        Check(first.BeginSession(Id(2))==db::ResultCode::Committed&&first.InitializeCharacter(Create(12),State).code==db::ResultCode::WrongSession&&first.InitializeCharacter(Create(12,2,0,1,2),State).code==db::ResultCode::Conflict,"new transport session cannot regrant a returning character");
        Check(first.AddActor(Id(20),State(999999))==db::ResultCode::Conflict,"configured world rejects importing arbitrary actor wealth");
        db::Request liveMutation{Id(2),Id(12),8,db::Fingerprint("current incarnation ordinary mutation")};
        Check(first.Record(liveMutation,"accepted",db::Mutation{1,8,State(1499000),1}).code==db::ResultCode::Committed&&first.ReadCharacter(Id(12))->openingCash==1500000,"active incarnation may progress without changing immutable opening grant");
    }
    {db::ReceiptStore reopened(path);Check(reopened.ReadOnboarding()->reference->date==cash::Date{1980,2,29}&&cash::StartingCash(*reopened.ReadOnboarding()).cash==1500000&&reopened.ReadActor(Id(10))->bytes==State(1500000),"world reference/grants/private state survive close and reopen");}
    const auto fault=root/L"grant-fault.db";
    {
        db::ReceiptStore s(fault);Reserve(s);
        RawSql(fault,"CREATE TRIGGER injected_grant_failure BEFORE INSERT ON receipts WHEN NEW.request_id=1 BEGIN SELECT RAISE(ABORT,'grant fault'); END;");
        Check(s.InitializeCharacter(Create(10),State).code==db::ResultCode::StorageFailure&&s.ReadActor(Id(10))->bytes==Reserved&&s.ReadActor(Id(10))->revision==0&&s.WorldRevision()==0,"receipt failure rolls back earlier grant and actor writes");
        RawSql(fault,"DROP TRIGGER injected_grant_failure;");
        Check(s.InitializeCharacter(Create(10),State).code==db::ResultCode::Committed,"rolled-back grant remains available for exact retry");
        Check(s.InitializeCharacter(Create(11),[](auto)->std::string{throw std::runtime_error("codec failure");}).code==db::ResultCode::StorageFailure&&s.ReadActor(Id(11))->bytes==Reserved&&s.WorldRevision()==1,"opening codec failure leaves no grant/character/revision");
        Check(s.InitializeCharacter(Create(11),State).code==db::ResultCode::Committed,"codec failure can safely retry without duplicate funds");
    }
    const auto crash=root/L"grant-crash.db";{db::ReceiptStore s(crash);Reserve(s);}CrashGrant(crash);
    {db::ReceiptStore s(crash);auto retry=s.InitializeCharacter(Create(10),[](auto)->std::string{throw std::runtime_error("must not run");});Check(retry.code==db::ResultCode::Duplicate&&s.ReadActor(Id(10))->bytes==State(750000)&&s.WorldRevision()==1,"process death after grant commit returns original receipt on reconnect retry");}
    const auto migration=root/L"schema-two.db";
    {db::ReceiptStore s(migration);s.BeginSession(Id(1));s.AddActor(Id(10),"preserved-development-state");}
    RawSql(migration,"DROP TABLE financial_day_actors; DROP TABLE financial_days; DROP TABLE trade_positions; DROP TABLE trade_quotes; DROP TABLE trade_capabilities; DROP TABLE trade_issuers; DROP TABLE trade_world; DROP TABLE character_selections; DROP TABLE character_retirements; DROP TABLE character_grants; DROP TABLE onboarding_world; PRAGMA user_version=2;");
    {db::ReceiptStore s(migration);Check(s.ReadActor(Id(10))->bytes=="preserved-development-state"&&!s.ReadOnboarding()&&!s.ReadCharacter(Id(10)),"schema2 additive migration preserves old actors without adopting them as characters");Check(s.ConfigureOnboarding(Id(1),Config())==db::ResultCode::Conflict,"existing diagnostic wealth cannot become a production opening grant");}
}
}
int wmain(int argc,wchar_t** argv){try{if(argc==3&&std::wstring_view(argv[1])==L"--grant-crash"){db::ReceiptStore s(argv[2]);if(s.InitializeCharacter(Create(10),State).code!=db::ResultCode::Committed)return 41;TerminateProcess(GetCurrentProcess(),42);return 44;}if(argc!=2)throw std::runtime_error("new test directory required");auto root=std::filesystem::absolute(argv[1]);if(std::filesystem::exists(root))throw std::runtime_error("test directory exists");std::filesystem::create_directories(root);Model();Store(root);std::cout<<passes<<" onboarding checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
