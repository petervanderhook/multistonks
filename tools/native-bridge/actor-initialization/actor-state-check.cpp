#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "actor-state.hpp"
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <thread>

namespace ho=stonks::hostopening;namespace actor=stonks::actorstate;
namespace {
unsigned checks=0;
void Check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);++checks;std::cout<<"PASS "<<message<<'\n';}
ho::Key Id(unsigned char c){ho::Key k{};k[0]=c;return k;}
std::string Hex(const ho::Key& k){constexpr char d[]="0123456789abcdef";std::string s;for(auto c:k){s+=d[c>>4];s+=d[c&15];}return s;}
const std::string Car="0_1_2_3_4_5_6_7_8_9_10_1_12";
const std::string House="0_01_2.0_3e0_4_5_6_7_8_9_10_1_12_13_14_15_16";
ho::Opening Opening(unsigned char owner=3,std::uint64_t epoch=1){
    ho::Opening o;auto& p=o.provenance;p.world=Id(1);p.session=Id(2);p.host=Id(owner);p.selectionFingerprint[0]=4;p.requestId=epoch;p.creationEpoch=epoch;p.controllerId=123;
    p.edition=ho::Edition::Gog;p.gostartEntryRva=0x869330;p.afterCreationReturnRva=0x86d5e8;p.nativeSaveCallRva=0x86d687;
    o.fields={{"globals",ho::Value{ho::Value::Object{{"cars",ho::Value{ho::Value::Array{ho::Value{Car},ho::Value{Car}}}},
        {"houses",ho::Value{ho::Value::Array{ho::Value{House}}}},{"money",ho::Value{750000.0}}}}}};return o;
}
ho::Record Source(const std::filesystem::path& root,const ho::Opening& opening){ho::Store store(root);auto result=store.Prepare(opening);
    if((result.code!=ho::StoreCode::Committed&&result.code!=ho::StoreCode::Duplicate)||!result.record)throw std::runtime_error("Synthetic raw opening setup failed");return *result.record;}
ho::Value::Array& Rows(ho::Opening& o,const std::string& name){auto& globals=std::get<ho::Value::Object>(o.fields[0].second.data);for(auto& [key,value]:globals)if(key==name)return std::get<ho::Value::Array>(value.data);throw std::runtime_error("Synthetic row missing");}
std::filesystem::path BindingPath(const std::filesystem::path& root,unsigned char owner=3,std::uint64_t epoch=1){return root/L"actor-asset-identities-v1"/(Hex(Id(1))+"-"+Hex(Id(owner))+"-"+std::to_string(epoch));}
struct FixtureDb {
    HMODULE library=nullptr;void* db=nullptr;
    int (*open)(const char*,void**,int,const char*)=nullptr;int (*close)(void*)=nullptr;
    int (*exec)(void*,const char*,int (*)(void*,int,char**,char**),void*,char**)=nullptr;
    template<class T>void Load(T& t,const char* n){t=reinterpret_cast<T>(GetProcAddress(library,n));if(!t)throw std::runtime_error("Fixture SQLite API missing");}
    explicit FixtureDb(const std::filesystem::path& root){library=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!library)throw std::runtime_error("Fixture SQLite missing");
        try{Load(open,"sqlite3_open_v2");Load(close,"sqlite3_close_v2");Load(exec,"sqlite3_exec");auto path=(root/L"host-opening.sqlite3").u8string();
            if(open(reinterpret_cast<const char*>(path.c_str()),&db,2,nullptr)!=0)throw std::runtime_error("Fixture SQLite open failed");
        }catch(...){if(db&&close)close(db);FreeLibrary(library);throw;}}
    ~FixtureDb(){if(db)close(db);if(library)FreeLibrary(library);}
    bool Sql(const char* sql){return exec(db,sql,nullptr,nullptr,nullptr)==0;}
};
void CrashChild(const std::filesystem::path& root,bool committed){
    auto source=Source(root/L"raw",Opening());actor::AssetIdentityStore store(root/L"private");
    if(committed){if(store.Prepare(source,Id(3)).code!=actor::Code::Committed)std::_Exit(91);}
    else{if(store.Lookup(Id(1),Id(3),1).code!=actor::Code::Missing)std::_Exit(92);FixtureDb fixture(BindingPath(root/L"private"));
        if(!fixture.Sql("BEGIN IMMEDIATE; INSERT INTO openings(world,receipt,session,host,request_id,epoch,fingerprint,payload) VALUES(zeroblob(16),randomblob(16),randomblob(16),randomblob(16),1,1,randomblob(32),x'01');"))std::_Exit(93);}
    std::_Exit(0);
}
void LaunchCrash(const std::filesystem::path& root,bool after){
    wchar_t exe[32768]{};if(!GetModuleFileNameW(nullptr,exe,32768))throw std::runtime_error("Test executable missing");
    std::wstring command=L"\""+std::wstring(exe)+L"\" "+(after?L"--crash-after":L"--crash-before")+L" \""+root.wstring()+L"\"";
    STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION process{};
    if(!CreateProcessW(exe,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process))throw std::runtime_error("Synthetic crash child failed");
    auto wait=WaitForSingleObject(process.hProcess,10000);DWORD code=1;GetExitCodeProcess(process.hProcess,&code);if(wait!=WAIT_OBJECT_0)TerminateProcess(process.hProcess,94);CloseHandle(process.hThread);CloseHandle(process.hProcess);
    Check(wait==WAIT_OBJECT_0&&code==0,after?"synthetic process dies after complete identity commit":"synthetic process dies with uncommitted identity row");
}
void Run(const std::filesystem::path& root){
    const auto source=Source(root/L"raw",Opening());const auto privateRoot=root/L"private";ho::Key car0{},car1{},house{},receipt{};
    {
        actor::AssetIdentityStore store(privateRoot);auto result=store.Prepare(source,Id(3));
        Check(result.code==actor::Code::Committed&&result.assets&&result.assets->coverage==actor::Coverage::PreparedAssetIdentities,"real prepared raw receipt produces only prepared asset identities");
        auto& assets=*result.assets;car0=assets.cars[0].assetId;car1=assets.cars[1].assetId;house=assets.houses[0].assetId;receipt=assets.bindingReceipt;
        Check(car0!=ho::Key{}&&car1!=ho::Key{}&&house!=ho::Key{}&&car0!=car1&&car0!=house&&car1!=house,"identical owned-car occurrences receive distinct opaque persistent IDs");
        Check(assets.owner==Id(3)&&assets.provenance==source.opening.provenance&&assets.sourceOpeningReceipt==source.receiptId&&assets.sourceOpeningFingerprint==source.fingerprint,"asset identities bind exact trusted owner world epoch and opening proof");
        const auto witness=*assets.houses[0].houseCompositeWitness;
        Check(witness[0]=="01"&&witness[1]=="2.0"&&witness[2]=="3e0","house composite raw witness is preserved without guessed normalization");
        Check(assets.cars[0].rawRow==Car&&assets.houses[0].rawRow==House&&assets.cars[0].openingOrdinal==0&&assets.cars[1].openingOrdinal==1,"native raw rows and source ordinals retained exactly");
        auto retry=store.Prepare(source,Id(3));Check(retry.code==actor::Code::Duplicate&&retry.assets->bindingReceipt==receipt&&retry.assets->cars[0].assetId==car0&&retry.assets->cars[1].assetId==car1,"exact retry returns original IDs and receipt");
        auto reordered=source;auto& globals=std::get<ho::Value::Object>(reordered.opening.fields[0].second.data);std::reverse(globals.begin(),globals.end());
        Check(store.Prepare(reordered,Id(3)).code==actor::Code::Duplicate,"canonical object enumeration order does not remint identities");
        auto altered=source;altered.fingerprint[0]^=1;Check(store.Prepare(altered,Id(3)).code==actor::Code::InvalidCapture,"tampered source fingerprint rejected before binding");
        altered=source;altered.receiptId={};Check(store.Prepare(altered,Id(3)).code==actor::Code::InvalidCapture,"missing actual opening receipt rejected");
        altered=source;altered.phase=static_cast<ho::Phase>(99);Check(store.Prepare(altered,Id(3)).code==actor::Code::InvalidCapture,"unknown source lifecycle phase rejected");
        Check(store.Prepare(source,Id(9)).code==actor::Code::InvalidCapture&&store.Prepare(source,{}).code==actor::Code::InvalidCapture,"HOP1 cannot adopt another or zero owner");
        auto changed=Opening();Rows(changed,"cars").pop_back();auto removed=Source(root/L"removed-source",changed);
        Check(store.Prepare(removed,Id(3)).code==actor::Code::Conflict,"deleted native row cannot silently remap existing IDs");
        changed=Opening();Rows(changed,"cars")[0]=ho::Value{std::string("1_1_2_3_4_5_6_7_8_9_10_1_12")};auto modified=Source(root/L"modified-source",changed);
        Check(store.Prepare(modified,Id(3)).code==actor::Code::Conflict,"mutable car row change requires explicit future lifecycle adapter");
        std::reverse(Rows(changed,"cars").begin(),Rows(changed,"cars").end());auto moved=Source(root/L"moved-source",changed);
        Check(store.Prepare(moved,Id(3)).code==actor::Code::Conflict,"native index reorder cannot heuristically reassign asset identity");
        Check(store.Lookup(Id(1),Id(3),1).assets->cars[0].assetId==car0,"conflicts preserve original identity mapping");
    }
    {
        actor::AssetIdentityStore store(privateRoot);auto result=store.Lookup(Id(1),Id(3),1);
        Check(result.code==actor::Code::Committed&&result.assets->cars[0].assetId==car0&&result.assets->houses[0].assetId==house&&result.assets->bindingReceipt==receipt,"reopen preserves opaque identities and source proof");
        Check(store.Prepare(source,Id(3)).code==actor::Code::Duplicate,"reopen retry never invents new asset IDs");
        auto next=Source(root/L"next-epoch-source",Opening(3,2));auto nextAssets=store.Prepare(next,Id(3));
        Check(nextAssets.code==actor::Code::Committed&&nextAssets.assets->cars[0].assetId!=car0&&store.Lookup(Id(1),Id(3),1).assets->cars[0].assetId==car0,"distinct character epoch has isolated manifest without retiring or regranting old actor");
        bool owners=true;std::set<ho::Key> ids{car0,car1,house};
        for(unsigned char owner=4;owner<=10;++owner){auto record=Source(root/("owner-source-"+std::to_string(owner)),Opening(owner));auto ownerResult=store.Prepare(record,Id(owner));
            owners&=ownerResult.code==actor::Code::Committed&&ownerResult.assets&&ownerResult.assets->owner==Id(owner);if(ownerResult.assets)for(const auto& car:ownerResult.assets->cars)owners&=ids.insert(car.assetId).second;}
        Check(owners&&store.Lookup(Id(1),Id(3),1).assets->cars[0].assetId==car0,"eight synthetic owner namespaces coexist in one world without actor or guest minting");
    }
    auto unsupported=[&](const char* label,auto change){auto opening=Opening();change(opening);auto record=Source(root/label,opening);actor::AssetIdentityStore store(root/(std::string(label)+"-private"));return store.Prepare(record,Id(3)).code;};
    Check(unsupported("missing-globals",[](auto& o){o.fields={{"other",ho::Value{true}}};})==actor::Code::InvalidCapture,"missing canonical asset containers reject instead of defaulting empty");
    Check(unsupported("not-data-row",[](auto& o){Rows(o,"cars")[0]=ho::Value{std::int32_t{17}};})==actor::Code::InvalidCapture,"DS handles or unexpected row types cannot become owned assets");
    Check(unsupported("bad-car-row",[](auto& o){Rows(o,"cars")[0]=ho::Value{std::string("a_b_c")};})==actor::Code::UnsupportedNativeRows,"unmapped native car row shape rejects");
    Check(unsupported("bad-house-row",[](auto& o){Rows(o,"houses")[0]=ho::Value{std::string("a__2_3")};})==actor::Code::UnsupportedNativeRows,"unknown empty house witness does not become zero identity");
    Check(unsupported("duplicate-house",[](auto& o){Rows(o,"houses").push_back(Rows(o,"houses")[0]);})==actor::Code::UnsupportedNativeRows,"duplicate exact house composite witness quarantines capture");
    {
        auto empty=Opening();Rows(empty,"cars").clear();Rows(empty,"houses").clear();auto record=Source(root/L"empty-source",empty);actor::AssetIdentityStore store(root/L"empty-private");auto r=store.Prepare(record,Id(3));
        Check(r.code==actor::Code::Committed&&r.assets->cars.empty()&&r.assets->houses.empty(),"proven actual empty inventories receive empty manifest without fabricated defaults");
    }
    {
        actor::AssetIdentityStore store(root/L"fault-private");Check(store.Lookup(Id(1),Id(3),1).code==actor::Code::Missing,"fault-test namespace starts empty");FixtureDb fixture(BindingPath(root/L"fault-private"));
        Check(fixture.Sql("CREATE TRIGGER synthetic_abort AFTER INSERT ON openings BEGIN SELECT RAISE(ABORT,'synthetic'); END;"),"synthetic identity-commit rollback fault armed");
        Check(store.Prepare(source,Id(3)).code==actor::Code::StorageFailure&&store.Lookup(Id(1),Id(3),1).code==actor::Code::Missing,"failed manifest commit leaves no partial asset identity adoption");
        Check(fixture.Sql("DROP TRIGGER synthetic_abort"),"synthetic rollback fault removed");
        Check(store.Prepare(source,Id(3)).code==actor::Code::Committed,"rollback permits one later complete identity commit");
        Check(!fixture.Sql("UPDATE openings SET epoch=2")&&!fixture.Sql("DELETE FROM openings"),"prepared asset manifests cannot be updated or deleted");
    }
    {
        const auto concurrent=root/L"race-private";actor::AssetIdentityStore a(concurrent),b(concurrent);a.Lookup(Id(1),Id(3),1);b.Lookup(Id(1),Id(3),1);
        std::atomic<unsigned> ready=0;actor::Result one,two;auto run=[&](auto& store,auto& output){++ready;while(ready.load()!=2)std::this_thread::yield();output=store.Prepare(source,Id(3));};
        std::thread t1([&]{run(a,one);}),t2([&]{run(b,two);});t1.join();t2.join();
        Check(((one.code==actor::Code::Committed&&two.code==actor::Code::Duplicate)||(two.code==actor::Code::Committed&&one.code==actor::Code::Duplicate))&&one.assets->bindingReceipt==two.assets->bindingReceipt&&one.assets->cars==two.assets->cars,"racing identical captures converge on one persisted opaque mapping");
    }
    const auto after=root/L"crash-after";LaunchCrash(after,true);{auto record=Source(after/L"raw",Opening());actor::AssetIdentityStore store(after/L"private");auto lookup=store.Lookup(Id(1),Id(3),1),retry=store.Prepare(record,Id(3));
        Check(lookup.code==actor::Code::Committed&&retry.code==actor::Code::Duplicate&&lookup.assets->cars==retry.assets->cars,"complete asset identities survive process death before response");}
    const auto before=root/L"crash-before";LaunchCrash(before,false);{auto record=Source(before/L"raw",Opening());actor::AssetIdentityStore store(before/L"private");
        Check(store.Lookup(Id(1),Id(3),1).code==actor::Code::Missing&&store.Prepare(record,Id(3)).code==actor::Code::Committed,"uncommitted crash leaves no identities to replay or adopt");}
    const auto native=root/L"saveslot_7";std::filesystem::create_directories(native);std::ofstream(native/L"sentinel")<<"native bytes";actor::AssetIdentityStore nativeStore(native);
    Check(nativeStore.Prepare(source,Id(3)).code==actor::Code::StorageFailure&&std::filesystem::file_size(native/L"sentinel")==12&&!std::filesystem::exists(native/L"actor-asset-identities-v1"),"native save directory refused without writes");
}
}
int wmain(int argc,wchar_t** argv){try{
    if(argc==3&&std::wstring_view(argv[1])==L"--crash-after"){CrashChild(argv[2],true);return 91;}
    if(argc==3&&std::wstring_view(argv[1])==L"--crash-before"){CrashChild(argv[2],false);return 92;}
    if(argc!=2)throw std::runtime_error("Pass a fresh synthetic test directory");auto root=std::filesystem::absolute(argv[1]);if(std::filesystem::exists(root))throw std::runtime_error("Test root must not exist");Run(root);
    std::cout<<checks<<" asset identity checks passed; prepared foundation only, no grants or Ready.\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}catch(...){std::cerr<<"FAIL asset identity exception\n";return 1;}}
