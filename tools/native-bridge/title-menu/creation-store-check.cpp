#include "creation-store.hpp"
#include <windows.h>
#include <atomic>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace stonks::creation;
namespace {
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);std::cout<<"PASS "<<message<<'\n';}
Key Id(unsigned char n){Key k{};k[0]=n;return k;}
Context Sample(unsigned slot=0,std::uint64_t request=1){
    Context c;c.session=Id(1);c.host=Id(2);c.requestId=request;c.slotKey="saveslot_"+std::to_string(slot);
    c.playerName="Synthetic Host";c.gameName="Synthetic World";
    c.nativeRules={{1,0,1,2,2,6,1,1,1,0,0,0,1,1}};return c;
}
// Build the original historical framing independently. Production Prepare must
// never write SCJ1 again. This helper touches only the fresh synthetic test DB.
std::string LegacyBytes(const Context& c){
    std::string bytes="SCJ1";
    auto num=[&](std::uint64_t n){for(int i=0;i<8;++i)bytes+=static_cast<char>((n>>(i*8))&255);};
    auto text=[&](const std::string& s){num(s.size());bytes+=s;};
    bytes.append(reinterpret_cast<const char*>(c.session.data()),16);
    bytes.append(reinterpret_cast<const char*>(c.host.data()),16);num(c.requestId);
    text(c.slotKey);text(c.playerName);text(c.gameName);
    for(auto n:{c.requestedDifficulty,c.cashPreset,c.companyCount,c.dividendsOption,c.luckOption,c.playerLimit})num(n);
    num(6);num(static_cast<std::uint64_t>(c.startingCash));for(auto n:c.nativeRules)num(n);return bytes;
}
struct LegacyFixtureDb {
    HMODULE library=nullptr;void* db=nullptr;
    int (*open)(const char*,void**,int,const char*)=nullptr;int (*close)(void*)=nullptr;
    int (*prepare)(void*,const char*,int,void**,const char**)=nullptr;
    int (*step)(void*)=nullptr;int (*finalize)(void*)=nullptr;
    int (*bindBlob)(void*,int,const void*,int,void (*)(void*))=nullptr;
    int (*bindInt)(void*,int,std::int64_t)=nullptr;
    const void* (*columnBlob)(void*,int)=nullptr;int (*columnBytes)(void*,int)=nullptr;
    template<class T>void Load(T& target,const char* name){target=reinterpret_cast<T>(GetProcAddress(library,name));if(!target)throw std::runtime_error("Synthetic fixture SQLite API missing");}
    explicit LegacyFixtureDb(const std::filesystem::path& root){
        library=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!library)throw std::runtime_error("Synthetic fixture SQLite missing");
        try{
            Load(open,"sqlite3_open_v2");Load(close,"sqlite3_close_v2");Load(prepare,"sqlite3_prepare_v2");Load(step,"sqlite3_step");Load(finalize,"sqlite3_finalize");
            Load(bindBlob,"sqlite3_bind_blob");Load(bindInt,"sqlite3_bind_int64");Load(columnBlob,"sqlite3_column_blob");Load(columnBytes,"sqlite3_column_bytes");
            auto path=(root/L"host-creation.sqlite3").u8string();if(open(reinterpret_cast<const char*>(path.c_str()),&db,2,nullptr)!=0)throw std::runtime_error("Synthetic fixture open failed");
        }catch(...){if(db&&close)close(db);FreeLibrary(library);throw;}
    }
    ~LegacyFixtureDb(){if(db)close(db);if(library)FreeLibrary(library);}
    void Insert(const Context& c,const Key& world,Phase phase,bool assigned){
        void* stmt=nullptr;
        if(prepare(db,"INSERT INTO creations VALUES(?1,?2,?3,?4,?5,?6,?7,?8)",-1,&stmt,nullptr)!=0)throw std::runtime_error("Synthetic fixture prepare failed");
        auto transient=reinterpret_cast<void (*)(void*)>(static_cast<std::intptr_t>(-1));
        auto bytes=LegacyBytes(c);
        const bool ok=bindBlob(stmt,1,world.data(),16,transient)==0&&bindBlob(stmt,2,c.session.data(),16,transient)==0
            &&bindBlob(stmt,3,c.host.data(),16,transient)==0&&bindInt(stmt,4,c.requestId)==0
            &&bindBlob(stmt,5,c.slotKey.data(),static_cast<int>(c.slotKey.size()),transient)==0
            &&bindBlob(stmt,6,bytes.data(),static_cast<int>(bytes.size()),transient)==0
            &&bindInt(stmt,7,static_cast<unsigned>(phase))==0&&bindInt(stmt,8,assigned?1:0)==0&&step(stmt)==101;
        finalize(stmt);if(!ok)throw std::runtime_error("Synthetic legacy fixture insert failed");
    }
    std::string ReadContext(const Key& world){
        void* stmt=nullptr;if(prepare(db,"SELECT context FROM creations WHERE world=?1",-1,&stmt,nullptr)!=0)throw std::runtime_error("Synthetic fixture lookup failed");
        auto transient=reinterpret_cast<void (*)(void*)>(static_cast<std::intptr_t>(-1));
        if(bindBlob(stmt,1,world.data(),16,transient)!=0||step(stmt)!=100){finalize(stmt);throw std::runtime_error("Synthetic fixture missing");}
        auto n=columnBytes(stmt,0);auto p=static_cast<const char*>(columnBlob(stmt,0));
        if(n<=0||n>512||!p){finalize(stmt);throw std::runtime_error("Synthetic fixture invalid");}
        std::string bytes(p,n);finalize(stmt);return bytes;
    }
};
void CrashPrepare(const std::filesystem::path& path){
    CreationStore store(path);if(store.Prepare(Sample()).code!=Code::Committed)std::_Exit(91);
    // No C++/SQLite destructors, simulating process death after durable commit.
    std::_Exit(0);
}
void LaunchCrashChild(const std::filesystem::path& root){
    wchar_t exe[32768]{};if(!GetModuleFileNameW(nullptr,exe,32768))throw std::runtime_error("Cannot find test executable");
    std::wstring command=L"\""+std::wstring(exe)+L"\" --crash \""+root.wstring()+L"\"";
    STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION process{};
    if(!CreateProcessW(exe,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process))throw std::runtime_error("Cannot start synthetic crash child");
    const auto wait=WaitForSingleObject(process.hProcess,10000);DWORD code=1;GetExitCodeProcess(process.hProcess,&code);
    if(wait!=WAIT_OBJECT_0)TerminateProcess(process.hProcess,92);CloseHandle(process.hThread);CloseHandle(process.hProcess);
    Check(wait==WAIT_OBJECT_0&&code==0,"synthetic process exits after committed preparation");
}
}
int wmain(int argc,wchar_t** argv){
    try{
        if(argc==3&&std::wstring_view(argv[1])==L"--crash"){CrashPrepare(argv[2]);return 91;}
        if(argc!=2)throw std::runtime_error("Pass a fresh absolute synthetic test directory");
        const auto root=std::filesystem::absolute(argv[1]);
        if(std::filesystem::exists(root))throw std::runtime_error("Synthetic test root must not exist");
        const auto journal=root/L"private";Key world{};
        const auto numberingRoot=root/L"request-numbering";
        {
            CreationStore store(numberingRoot);auto c=Sample();
            Check(store.NextRequestId(c.session,c.host)==1,"empty owner creation history starts at one");
            Check(!store.NextRequestId({},c.host)&&!store.NextRequestId(c.session,{}),"request numbering rejects empty owner identities");
            auto first=store.Prepare(c);Check(first.code==Code::Committed,"numbering fixture reserves first creation");
            Check(store.NextRequestId(c.session,c.host)==c.requestId+1,"reserved creation advances the next local request");
            Check(store.CancelFailure(first.record->worldId,c.session,c.host,FailureKind::Cancelled).code==Code::Committed,"numbering fixture cancellation is durable");
            Check(store.NextRequestId(c.session,c.host)==c.requestId+1,"cancelled creation request number is never recycled");
            Check(store.NextRequestId(Id(99),c.host)==1&&store.NextRequestId(c.session,Id(99))==1,"request numbering is scoped to session and owner");
        }
        {
            CreationStore store(numberingRoot);auto c=Sample();
            Check(store.NextRequestId(c.session,c.host)==c.requestId+1,"process reopen preserves local creation numbering");
            auto replacement=Sample(1,*store.NextRequestId(c.session,c.host));
            Check(store.Prepare(replacement).code==Code::Committed,"replacement can reserve a new slot after process reopen");
            Check(store.Prepare(c).code==Code::Duplicate,"numbering preserves the retired character reservation");
            auto stale=replacement;stale.slotKey="saveslot_2";
            Check(store.Prepare(stale).code==Code::Conflict,"numbering hint does not weaken duplicate request arbitration");
            auto last=Sample(2,9007199254740000ULL);
            Check(store.Prepare(last).code==Code::Committed&&!store.NextRequestId(c.session,c.host),"request number exhaustion fails closed without wrapping");
        }
        {
            CreationStore store(journal);const auto c=Sample();auto first=store.Prepare(c);
            Check(first.code==Code::Committed&&first.record&&first.record->context==c&&first.record->phase==Phase::Prepared&&!first.record->nativeAssigned,"complete provenance precedes native assignment");
            world=first.record->worldId;Check(world!=Key{},"CSPRNG world identity is nonzero");
            auto duplicate=store.Prepare(c);Check(duplicate.code==Code::Duplicate&&duplicate.record->worldId==world,"exact retry returns immutable world identity");
            auto changed=c;changed.gameName="Changed";Check(store.Prepare(changed).code==Code::Conflict,"changed logical request conflicts");
            changed=c;changed.slotKey="saveslot_1";Check(store.Prepare(changed).code==Code::Conflict,"logical request cannot move slots");
            changed=c;++changed.requestId;Check(store.Prepare(changed).code==Code::Conflict,"second request cannot overwrite reservation");
            Check(store.MarkCharacterSelecting(world,c.session,c.host).code==Code::Conflict,"character selection requires observed assignment");
            Check(store.MarkNativeAssigned(world,Id(9),c.host).code==Code::Conflict,"wrong session cannot advance provenance");
            Check(store.MarkNativeAssigned(world,c.session,Id(9)).code==Code::Conflict,"wrong host cannot advance provenance");
            auto assigned=store.MarkNativeAssigned(world,c.session,c.host);Check(assigned.code==Code::Committed&&assigned.record->nativeAssigned,"observed assignment advances durably");
            Check(store.MarkNativeAssigned(world,c.session,c.host).code==Code::Duplicate,"assignment observation is idempotent");
            Check(store.MarkCharacterSelecting(world,c.session,c.host).code==Code::Committed,"verified controller advances to character selection");
            Check(store.MarkNativeAssigned(world,c.session,c.host).record->phase==Phase::CharacterSelecting,"stale assignment cannot regress phase");
            auto again=store.Prepare(c);Check(again.code==Code::Duplicate&&again.record->phase==Phase::CharacterSelecting,"retry never resets assigned provenance");
            Check(store.CancelFailure(world,c.session,c.host,FailureKind::Failed).code==Code::Committed,"failure preserves assigned provenance");
            Check(store.LookupWorld(world).record->nativeAssigned,"failed record retains assignment observation");
            Check(store.MarkCharacterSelecting(world,c.session,c.host).code==Code::Conflict,"terminal failure cannot silently resume");
            std::vector<Context> bad;
            auto add=[&](auto change){auto value=Sample(2,2);change(value);bad.push_back(value);};
            add([](auto& v){v.session={};});add([](auto& v){v.host={};});add([](auto& v){v.requestId=0;});
            add([](auto& v){v.requestId=9007199254740001ULL;});add([](auto& v){v.slotKey="saveslot_01";});
            add([](auto& v){v.slotKey="../saveslot_2";});add([](auto& v){v.slotKey="saveslot_1000";});
            add([](auto& v){v.playerName=std::string(65,'a');});add([](auto& v){v.gameName="bad|name";});
            add([](auto& v){v.gameName="   ";});add([](auto& v){v.playerName=std::string("a\0b",3);});
            add([](auto& v){v.gameName="\xc0\x80";});add([](auto& v){v.clockRate=std::numeric_limits<double>::quiet_NaN();});
            add([](auto& v){v.startingCash=1;});add([](auto& v){v.companyCount=15;});
            add([](auto& v){v.mappingRevision=1;});add([](auto& v){v.mappingRevision=3;});
            add([](auto& v){v.requestedDifficulty=4;});add([](auto& v){v.playerLimit=9;});
            for(unsigned n=0;n<14;++n){auto v=Sample(2,2);v.nativeRules[n]=999;bad.push_back(v);}
            bool rejected=true;for(const auto& v:bad)rejected&=store.Prepare(v).code==Code::InvalidInput;
            Check(rejected,"bounded identities names slots cash clock and all fourteen native rules reject invalid data");
            Check(store.LookupSlot("saveslot_2").code==Code::Missing,"invalid requests reserve no slot");
            auto cancel=store.Prepare(Sample(1,2));Check(cancel.code==Code::Committed&&cancel.record->worldId!=world,"distinct request receives distinct world identity");
            const auto w=cancel.record->worldId;
            Check(store.CancelFailure(w,c.session,c.host,FailureKind::Cancelled).code==Code::Committed,"pre-observation cancellation recorded");
            Check(store.Prepare(Sample(1,3)).code==Code::Conflict,"cancelled reservation cannot be recycled after ambiguous assignment");
        }
        {
            CreationStore store(journal);auto r=store.LookupSlot("saveslot_0");
            Check(r.code==Code::Committed&&r.record->worldId==world&&r.record->phase==Phase::Failed&&r.record->nativeAssigned,"reopen recovers identity phase and assignment metadata");
            Check(store.Prepare(Sample()).code==Code::Duplicate,"reopen exact retry preserves original world");
            bool allCounts=true;
            for(unsigned count=6;count<=14;++count){auto c=Sample(100+count,100+count);c.companyCount=count;c.nativeRules[5]=count-6;
                auto result=store.Prepare(c);allCounts&=result.code==Code::Committed&&result.record->context.companyCount==6+result.record->context.nativeRules[5];}
            Check(allCounts,"revision 2 accepts every native company count from six through fourteen");
            auto oldMath=Sample(200,200);oldMath.nativeRules[5]=oldMath.companyCount/6;
            Check(store.Prepare(oldMath).code==Code::InvalidInput,"revision 2 rejects historical multiplied company index");
        }
        {
            const auto legacyRoot=root/L"legacy-private";
            {CreationStore initialize(legacyRoot);}
            std::vector<Context> legacy;
            for(unsigned slot:{9u,10u,11u,12u}){auto c=Sample(slot,300+slot);c.mappingRevision=1;c.nativeRules[5]=c.companyCount/6;legacy.push_back(c);}
            {
                LegacyFixtureDb fixtures(legacyRoot);
                fixtures.Insert(legacy[0],Id(49),Phase::Failed,true);
                fixtures.Insert(legacy[1],Id(50),Phase::Failed,true);
                fixtures.Insert(legacy[2],Id(51),Phase::Prepared,false);
                fixtures.Insert(legacy[3],Id(52),Phase::NativeAssigned,true);
            }
            {
                CreationStore store(legacyRoot);bool quarantined=true;
                for(unsigned index=0;index<legacy.size();++index){
                    const auto& old=legacy[index];const auto worldId=Id(static_cast<unsigned char>(49+index));
                    auto record=store.LookupWorld(worldId);quarantined&=record.code==Code::Committed&&record.record&&record.record->context==old;
                    auto current=old;current.mappingRevision=2;current.nativeRules[5]=current.companyCount-6;
                    auto conflict=store.Prepare(current);quarantined&=conflict.code==Code::Conflict&&conflict.record&&conflict.record->worldId==worldId;
                    current.requestId+=1000;quarantined&=store.Prepare(current).code==Code::Conflict;
                    quarantined&=store.Prepare(old).code==Code::InvalidInput;
                    quarantined&=store.MarkNativeAssigned(worldId,old.session,old.host).code==Code::Conflict;
                    quarantined&=store.MarkCharacterSelecting(worldId,old.session,old.host).code==Code::Conflict;
                    quarantined&=store.CancelFailure(worldId,old.session,old.host,FailureKind::Failed).code==Code::Conflict;
                    quarantined&=store.CancelFailure(worldId,old.session,old.host,FailureKind::Cancelled).code==Code::Conflict;
                }
                Check(quarantined,"SCJ1 failed prepared and assigned reservations stay readable immutable and nonresumable");
                auto fresh=Sample(13,400);Check(store.Prepare(fresh).code==Code::Committed,"current provenance can append beside quarantined legacy reservations");
            }
            {
                LegacyFixtureDb fixtures(legacyRoot);bool intact=true;
                for(unsigned index=0;index<legacy.size();++index)intact&=fixtures.ReadContext(Id(static_cast<unsigned char>(49+index)))==LegacyBytes(legacy[index]);
                Check(intact,"legacy context bytes remain unchanged after conflicts transitions and reopen");
            }
            CreationStore reopened(legacyRoot);Check(reopened.LookupSlot("saveslot_9").record->context.mappingRevision==1,"legacy mapping revision persists without migration");
        }
        {
            CreationStore a(journal),b(journal);std::atomic<unsigned> ready=0;Result one,two;
            auto run=[&](CreationStore& store,Result& result,Context c){++ready;while(ready.load()!=2)std::this_thread::yield();result=store.Prepare(c);};
            std::thread first(run,std::ref(a),std::ref(one),Sample(4,4)),second(run,std::ref(b),std::ref(two),Sample(4,5));first.join();second.join();
            Check((one.code==Code::Committed&&two.code==Code::Conflict)||(two.code==Code::Committed&&one.code==Code::Conflict),"concurrent slot reservation has exactly one winner");
        }
        {
            CreationStore a(journal),b(journal);std::atomic<unsigned> ready=0;Result one,two;
            auto run=[&](CreationStore& store,Result& result){++ready;while(ready.load()!=2)std::this_thread::yield();result=store.Prepare(Sample(5,6));};
            std::thread first(run,std::ref(a),std::ref(one)),second(run,std::ref(b),std::ref(two));first.join();second.join();
            Check(((one.code==Code::Committed&&two.code==Code::Duplicate)||(two.code==Code::Committed&&one.code==Code::Duplicate))&&one.record->worldId==two.record->worldId,"concurrent exact request receives one immutable identity");
        }
        const auto crashRoot=root/L"crash-private";LaunchCrashChild(crashRoot);
        {
            CreationStore recovered(crashRoot);auto r=recovered.Prepare(Sample());
            Check(r.code==Code::Duplicate&&r.record->phase==Phase::Prepared,"abrupt process death retains permanent prepared reservation");
            Check(recovered.Prepare(Sample(0,2)).code==Code::Conflict,"recovered ambiguous prepared slot cannot be recycled");
        }
        const auto native=root/L"saveslot_7";std::filesystem::create_directories(native);std::ofstream(native/L"sentinel")<<"native bytes";
        bool refused=false;try{CreationStore wrong(native);}catch(...){refused=true;}
        std::ifstream in(native/L"sentinel");std::string contents;std::getline(in,contents);
        Check(refused&&contents=="native bytes"&&!std::filesystem::exists(native/L"host-creation.sqlite3"),"native slot directories and files remain untouched");
        const auto foreign=root/L"foreign";std::filesystem::create_directories(foreign);std::ofstream(foreign/L"host-creation.sqlite3")<<"unrelated file";
        refused=false;try{CreationStore wrong(foreign);}catch(...){refused=true;}
        Check(refused&&std::filesystem::file_size(foreign/L"host-creation.sqlite3")==14,"unrecognized existing database is never overwritten");
        std::cout<<"Creation provenance checks passed; no native game files or actors used.\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}catch(...){std::cerr<<"FAIL creation journal exception\n";return 1;}
}
