#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "host-opening-store.hpp"
#include <algorithm>
#include <atomic>
#include <bit>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

using namespace stonks::hostopening;
namespace {
unsigned checks=0;
void Check(bool condition,const char* text){if(!condition)throw std::runtime_error(text);++checks;std::cout<<"PASS "<<text<<'\n';}
Key Id(unsigned char n){Key k{};k[0]=n;return k;}
Opening Sample(unsigned char world=1,std::uint64_t request=1){
    Opening o;auto& p=o.provenance;p.world=Id(world);p.session=Id(2);p.host=Id(3);p.selectionFingerprint[0]=4;
    p.requestId=request;p.creationEpoch=request;p.controllerId=123;p.edition=Edition::Gog;
    p.gostartEntryRva=0x869330;p.afterCreationReturnRva=0x86d5e8;p.nativeSaveCallRva=0x86d687;
    // Deliberately synthetic data tree, NOT a claim about native asset layouts.
    o.fields={
        {"traits",Value{Value::Object{{"synthetic_perk",Value{true}}}}},
        {"mycar",Value{Value::Array{Value{Value::Object{{"synthetic_id",Value{std::int64_t{9007199254740992LL}}},{"synthetic_condition",Value{0.875}}}}}}},
        {"char",Value{Value::Array{Value{std::int32_t{5}},Value{std::int32_t{7}}}}},
        {"money",Value{750000.0}},
        {"name",Value{std::string("Synthetic UTF8 \xc3\xa9")}},
        {"optional",Value{}},
        {"negativeZero",Value{-0.0}},
        {"extreme",Value{std::numeric_limits<std::int64_t>::min()}}};return o;
}
struct FixtureDb {
    HMODULE library=nullptr;void* db=nullptr;
    int (*open)(const char*,void**,int,const char*)=nullptr;int (*close)(void*)=nullptr;
    int (*exec)(void*,const char*,int (*)(void*,int,char**,char**),void*,char**)=nullptr;
    template<class T>void Load(T& t,const char* n){t=reinterpret_cast<T>(GetProcAddress(library,n));if(!t)throw std::runtime_error("Fixture SQLite API unavailable");}
    explicit FixtureDb(const std::filesystem::path& root){
        library=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!library)throw std::runtime_error("Fixture SQLite unavailable");
        try{Load(open,"sqlite3_open_v2");Load(close,"sqlite3_close_v2");Load(exec,"sqlite3_exec");auto path=(root/L"host-opening.sqlite3").u8string();
            if(open(reinterpret_cast<const char*>(path.c_str()),&db,2,nullptr)!=0)throw std::runtime_error("Fixture open failed");
        }catch(...){if(db&&close)close(db);FreeLibrary(library);throw;}
    }
    ~FixtureDb(){if(db)close(db);if(library)FreeLibrary(library);}
    bool Sql(const char* sql){return exec(db,sql,nullptr,nullptr,nullptr)==0;}
};
void CodecChecks(){
    const auto original=Sample();const auto a=Encode(original);auto reordered=original;std::reverse(reordered.fields.begin(),reordered.fields.end());
    Check(a.code==CodecCode::Accepted&&Encode(reordered).bytes==a.bytes,"canonical field order does not depend on capture enumeration");
    auto decoded=Decode(a.bytes);Check(decoded.code==CodecCode::Accepted&&decoded.opening&&Encode(*decoded.opening).bytes==a.bytes,"nested asset and perk tree roundtrips exactly");
    bool typed=false,zero=false,extreme=false;
    for(const auto& [name,v]:decoded.opening->fields){
        if(name=="mycar"){auto& object=std::get<Value::Object>(std::get<Value::Array>(v.data)[0].data);for(const auto& [key,item]:object)if(key=="synthetic_id")typed=std::get<std::int64_t>(item.data)==9007199254740992LL;}
        if(name=="negativeZero")zero=std::bit_cast<std::uint64_t>(std::get<double>(v.data))==0x8000000000000000ULL;
        if(name=="extreme")extreme=std::get<std::int64_t>(v.data)==std::numeric_limits<std::int64_t>::min();
    }
    Check(typed&&zero&&extreme,"int64 beyond double precision signed minimum and negative zero are preserved");
    auto type=original;type.fields={{"x",Value{std::int32_t{1}}}};auto i32=Encode(type).bytes;type.fields={{"x",Value{std::int64_t{1}}}};auto i64=Encode(type).bytes;
    type.fields={{"x",Value{1.0}}};auto real=Encode(type).bytes;type.fields={{"x",Value{true}}};auto boolean=Encode(type).bytes;
    Check(i32!=i64&&i32!=real&&i64!=real&&boolean!=i32&&boolean!=real,"native scalar type distinctions are canonical");
    auto unicode=original;unicode.fields={{"string",Value{std::string("a\0b",3)}}};auto binary=Encode(unicode);
    Check(binary.code==CodecCode::Accepted&&std::get<std::string>(Decode(binary.bytes).opening->fields[0].second.data)==std::string("a\0b",3),"embedded string NUL is framed and preserved");
    auto duplicate=original;duplicate.fields.emplace_back(duplicate.fields[0]);Check(Encode(duplicate).code==CodecCode::DuplicateField,"duplicate root field is rejected");
    duplicate=original;duplicate.fields={{"tree",Value{Value::Object{{"same",Value{}},{"same",Value{true}}}}}};Check(Encode(duplicate).code==CodecCode::DuplicateField,"duplicate nested field is rejected");
    bool utf8=true;for(auto invalid:{std::string("\xc0\x80"),std::string("\xed\xa0\x80"),std::string("\xf4\x90\x80\x80"),std::string("\x80"),std::string("\xe2\x82")}){auto o=original;o.fields={{"s",Value{invalid}}};utf8&=Encode(o).code==CodecCode::InvalidUtf8;}
    Check(utf8,"overlong surrogate out-of-range stray and truncated UTF8 reject");
    auto malformed=original;malformed.fields={{std::string("x\0y",3),Value{}}};Check(Encode(malformed).code==CodecCode::InvalidType,"control bytes in field names reject");
    malformed.fields={{"",Value{}}};Check(Encode(malformed).code==CodecCode::InvalidType,"empty field name rejects");
    bool finite=true;for(auto n:{std::numeric_limits<double>::infinity(),-std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}){auto o=original;o.fields={{"n",Value{n}}};finite&=Encode(o).code==CodecCode::Nonfinite;}
    Check(finite,"all nonfinite real values reject");
    auto limits=original;limits.fields={{"v",Value{std::string(MaxStringBytes+1,'x')}}};Check(Encode(limits).code==CodecCode::Limit,"individual string bound enforced");
    limits.fields={{std::string(MaxFieldNameBytes+1,'x'),Value{}}};Check(Encode(limits).code==CodecCode::Limit,"field name bound enforced");
    limits.fields={{"v",Value{Value::Array(MaxContainerItems+1)}}};Check(Encode(limits).code==CodecCode::Limit,"container bound enforced");
    Value deep;for(unsigned i=0;i<MaxDepth;++i)deep=Value{Value::Array{std::move(deep)}};limits.fields={{"v",std::move(deep)}};Check(Encode(limits).code==CodecCode::Limit,"depth bound enforced");
    Value::Array many;for(unsigned i=0;i<256;++i)many.push_back(Value{Value::Array(8)});limits.fields={{"v",Value{std::move(many)}}};Check(Encode(limits).code==CodecCode::Limit,"total node bound enforced independently of bytes");
    limits.fields.clear();for(unsigned i=0;i<17;++i)limits.fields.emplace_back("s"+std::to_string(i),Value{std::string(MaxStringBytes,'x')});Check(Encode(limits).code==CodecCode::Limit,"aggregate byte bound enforced");
    bool provenance=true;auto bad=[&](auto change){auto o=original;change(o.provenance);provenance&=Encode(o).code==CodecCode::InvalidProvenance;};
    bad([](auto& p){p.world={};});bad([](auto& p){p.session={};});bad([](auto& p){p.host={};});bad([](auto& p){p.selectionFingerprint={};});
    bad([](auto& p){p.requestId=0;});bad([](auto& p){p.creationEpoch=MaxExactId+1;});bad([](auto& p){p.controllerId=-1;});
    bad([](auto& p){p.mappingRevision=1;});bad([](auto& p){p.fieldSchemaRevision=2;});bad([](auto& p){p.nativeSaveCallRva++;});
    bad([](auto& p){p.gostartEntryRva++;});bad([](auto& p){p.afterCreationReturnRva++;});bad([](auto& p){p.edition=static_cast<Edition>(3);});
    Check(provenance,"world session host selection request epoch schema and exact boundaries are mandatory");
    auto steam=original;steam.provenance.edition=Edition::Steam;steam.provenance.gostartEntryRva=0x876910;steam.provenance.afterCreationReturnRva=0x87abc8;steam.provenance.nativeSaveCallRva=0x87ac67;
    Check(Encode(steam).code==CodecCode::Accepted,"both independently pinned edition boundaries accepted");
    bool truncated=true;for(std::size_t n=0;n<a.bytes.size();++n)truncated&=Decode(std::string_view(a.bytes).substr(0,n)).code!=CodecCode::Accepted;
    Check(truncated,"every truncated prefix rejects without partial output");
    Check(Decode(a.bytes+"x").code==CodecCode::InvalidEncoding,"trailing bytes reject");
    auto corrupt=a.bytes;corrupt[0]='X';Check(Decode(corrupt).code==CodecCode::InvalidEncoding,"unknown framing version rejects");
    corrupt=boolean;corrupt[151]=static_cast<char>(99);Check(Decode(corrupt).code==CodecCode::InvalidType,"unknown native value tag rejects");
    corrupt=boolean;corrupt.back()=2;Check(Decode(corrupt).code==CodecCode::InvalidEncoding,"malformed boolean representation rejects");
    corrupt=real;const auto nan=std::bit_cast<std::uint64_t>(std::numeric_limits<double>::quiet_NaN());for(unsigned i=0;i<8;++i)corrupt[corrupt.size()-8+i]=static_cast<char>((nan>>(8*i))&255);
    Check(Decode(corrupt).code==CodecCode::Nonfinite,"wire nonfinite real rejects");
    Check(Decode(std::string(MaxEncodedBytes+1,'x')).code==CodecCode::Limit,"oversize encoded input rejects before parse");
}
void CrashChild(const std::filesystem::path& root,bool afterCommit){
    Store store(root);
    if(afterCommit){if(store.Prepare(Sample()).code!=StoreCode::Committed)std::_Exit(91);}
    else{FixtureDb fixture(root);if(!fixture.Sql("BEGIN IMMEDIATE; INSERT INTO openings(world,receipt,session,host,request_id,epoch,fingerprint,payload) VALUES(zeroblob(16),randomblob(16),randomblob(16),randomblob(16),1,1,randomblob(32),x'01');"))std::_Exit(92);}
    std::_Exit(0);
}
void LaunchCrash(const std::filesystem::path& root,bool afterCommit){
    wchar_t exe[32768]{};if(!GetModuleFileNameW(nullptr,exe,32768))throw std::runtime_error("Test executable unavailable");
    std::wstring command=L"\""+std::wstring(exe)+L"\" "+(afterCommit?L"--crash-after":L"--crash-before")+L" \""+root.wstring()+L"\"";
    STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION p{};
    if(!CreateProcessW(exe,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&p))throw std::runtime_error("Synthetic crash launch failed");
    auto wait=WaitForSingleObject(p.hProcess,10000);DWORD code=1;GetExitCodeProcess(p.hProcess,&code);if(wait!=WAIT_OBJECT_0)TerminateProcess(p.hProcess,93);CloseHandle(p.hThread);CloseHandle(p.hProcess);
    Check(wait==WAIT_OBJECT_0&&code==0,afterCommit?"synthetic process dies after prepared commit":"synthetic process dies with uncommitted row");
}
void StoreChecks(const std::filesystem::path& root){
    const auto folder=root/L"private";Key receipt{};Digest fingerprint{};
    {
        Store store(folder);auto first=store.Prepare(Sample());
        Check(first.code==StoreCode::Committed&&first.record&&first.record->phase==Phase::PreparedRawCapture&&first.record->receiptId!=Key{},"one trusted host opening receives immutable prepared-only receipt");
        receipt=first.record->receiptId;fingerprint=first.record->fingerprint;
        auto reordered=Sample();std::reverse(reordered.fields.begin(),reordered.fields.end());auto retry=store.Prepare(reordered);
        Check(retry.code==StoreCode::Duplicate&&retry.record->receiptId==receipt&&retry.record->fingerprint==fingerprint,"canonical exact retry returns original receipt and host state");
        auto changed=Sample();changed.fields.emplace_back("extra",Value{true});Check(store.Prepare(changed).code==StoreCode::Conflict,"changed raw state cannot overwrite prepared opening");
        changed=Sample();changed.provenance.selectionFingerprint[1]=1;Check(store.Prepare(changed).code==StoreCode::Conflict,"changed selection cannot reuse world");
        changed=Sample();changed.provenance.requestId++;changed.provenance.creationEpoch++;Check(store.Prepare(changed).code==StoreCode::Conflict,"new request cannot mint a second opening for world");
        changed=Sample(5);Check(store.Prepare(changed).code==StoreCode::Conflict,"same logical request cannot move to a new world");
        changed=Sample(5,5);changed.provenance.creationEpoch=1;Check(store.Prepare(changed).code==StoreCode::Conflict,"same native creation epoch cannot move to a new world");
        changed=Sample(5,5);changed.provenance.world={};Check(store.Prepare(changed).code==StoreCode::InvalidInput,"invalid provenance creates no prepared receipt");
        Check(store.LookupWorld(Id(5)).code==StoreCode::Missing,"rejected captures leave no world record");
        auto request=store.LookupRequest(Id(2),Id(3),1);Check(request.code==StoreCode::Committed&&request.record->receiptId==receipt,"logical request reopens immutable receipt");
    }
    {
        Store store(folder);auto r=store.LookupWorld(Id(1));Check(r.code==StoreCode::Committed&&r.record->receiptId==receipt&&r.record->fingerprint==fingerprint,"reopen retains canonical host capture and identity");
        FixtureDb fixture(folder);Check(!fixture.Sql("UPDATE openings SET epoch=2")&&!fixture.Sql("DELETE FROM openings"),"database triggers forbid update and deletion");
        Check(fixture.Sql("CREATE TRIGGER synthetic_abort AFTER INSERT ON openings BEGIN SELECT RAISE(ABORT,'synthetic failure'); END;"),"synthetic rollback fault armed");
        Check(store.Prepare(Sample(6,6)).code==StoreCode::StorageFailure&&store.LookupWorld(Id(6)).code==StoreCode::Missing,"failed insert transaction leaves no partial opening or receipt");
        Check(fixture.Sql("DROP TRIGGER synthetic_abort"),"synthetic rollback fault removed");
        Check(store.Prepare(Sample(6,6)).code==StoreCode::Committed,"failed transaction can retry without duplicate identity or grant");
    }
    {
        Store a(folder),b(folder);std::atomic<unsigned> ready=0;Result one,two;
        auto run=[&](Store& s,Result& result){++ready;while(ready.load()!=2)std::this_thread::yield();result=s.Prepare(Sample(7,7));};
        std::thread t1(run,std::ref(a),std::ref(one)),t2(run,std::ref(b),std::ref(two));t1.join();t2.join();
        Check(((one.code==StoreCode::Committed&&two.code==StoreCode::Duplicate)||(two.code==StoreCode::Committed&&one.code==StoreCode::Duplicate))&&one.record->receiptId==two.record->receiptId,"concurrent identical captures commit one receipt");
    }
    {
        Store a(folder),b(folder);std::atomic<unsigned> ready=0;Result one,two;
        auto run=[&](Store& s,Result& result,bool changed){auto value=Sample(8,8);if(changed)value.fields.emplace_back("changed",Value{true});++ready;while(ready.load()!=2)std::this_thread::yield();result=s.Prepare(value);};
        std::thread t1(run,std::ref(a),std::ref(one),false),t2(run,std::ref(b),std::ref(two),true);t1.join();t2.join();
        Check((one.code==StoreCode::Committed&&two.code==StoreCode::Conflict)||(two.code==StoreCode::Committed&&one.code==StoreCode::Conflict),"concurrent conflicting captures have exactly one winner");
    }
    const auto after=root/L"crash-after";LaunchCrash(after,true);{Store store(after);auto r=store.Prepare(Sample());Check(r.code==StoreCode::Duplicate&&r.record&&r.record->phase==Phase::PreparedRawCapture,"commit survives process death before response without actor mint");}
    const auto before=root/L"crash-before";LaunchCrash(before,false);{Store store(before);Check(store.LookupWorld(Key{}).code==StoreCode::InvalidInput&&store.LookupWorld(Id(1)).code==StoreCode::Missing&&store.Prepare(Sample()).code==StoreCode::Committed,"uncommitted crash leaves no adopted host state");}
    const auto native=root/L"saveslot_7";std::filesystem::create_directories(native);std::ofstream(native/L"sentinel")<<"native bytes";bool rejected=false;try{Store wrong(native);}catch(...){rejected=true;}
    Check(rejected&&!std::filesystem::exists(native/L"host-opening.sqlite3")&&std::filesystem::file_size(native/L"sentinel")==12,"native slot path rejected without touching native files");
    const auto foreign=root/L"foreign";std::filesystem::create_directories(foreign);std::ofstream(foreign/L"host-opening.sqlite3")<<"unrelated file";rejected=false;try{Store wrong(foreign);}catch(...){rejected=true;}
    Check(rejected&&std::filesystem::file_size(foreign/L"host-opening.sqlite3")==14,"unrecognized existing opening file is never overwritten");
}
}
int wmain(int argc,wchar_t** argv){try{
    if(argc==3&&std::wstring_view(argv[1])==L"--crash-after"){CrashChild(argv[2],true);return 91;}
    if(argc==3&&std::wstring_view(argv[1])==L"--crash-before"){CrashChild(argv[2],false);return 92;}
    if(argc!=2)throw std::runtime_error("Pass a fresh absolute synthetic test root");auto root=std::filesystem::absolute(argv[1]);if(std::filesystem::exists(root))throw std::runtime_error("Test root must not exist");
    CodecChecks();StoreChecks(root);std::cout<<checks<<" host opening checks passed; RAW PREPARED only, no native game or guest actor writes.\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}catch(...){std::cerr<<"FAIL host opening exception\n";return 1;}}
