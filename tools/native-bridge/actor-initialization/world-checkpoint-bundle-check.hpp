#pragma once
#include "world-checkpoint-bundle.hpp"
#include "../src/host-session-store.hpp"
#include <bcrypt.h>

// Filesystem/WAL regression cases, called after the existing synthetic host
// observer fixture. These do not establish that native world restore works.
namespace bundlecheck {
namespace fs=std::filesystem;
struct Db;
struct Sqlite {
    HMODULE module=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    struct sqlite3;
    int(*open)(const char*,sqlite3**,int,const char*)=nullptr;
    int(*close)(sqlite3*)=nullptr;
    int(*exec)(sqlite3*,const char*,int(*)(void*,int,char**,char**),void*,char**)=nullptr;
    template<class T>void Load(T& out,const char* name) {
        out=reinterpret_cast<T>(GetProcAddress(module,name));Check(out!=nullptr,"system SQLite export");
    }
    Sqlite() {
        Check(module!=nullptr,"system SQLite available");
        Load(open,"sqlite3_open_v2");Load(close,"sqlite3_close_v2");Load(exec,"sqlite3_exec");
    }
    ~Sqlite(){if(module)FreeLibrary(module);}
};
struct Db {
    Sqlite& api;Sqlite::sqlite3* value=nullptr;
    Db(Sqlite& sqlite,const fs::path& path):api(sqlite) {
        const auto utf8=path.u8string();
        Check(api.open(reinterpret_cast<const char*>(utf8.c_str()),&value,6,nullptr)==0,"open test database");
    }
    ~Db(){if(value)api.close(value);}
    void Close(){if(value){Check(api.close(value)==0,"close fixture database before cold restore");value=nullptr;}}
    void Run(const char* sql){Check(api.exec(value,sql,nullptr,nullptr,nullptr)==0,"execute fixture SQL");}
    int Value() {
        int result=-1;
        const auto read=[](void* out,int n,char** values,char**)->int {
            if(n==1&&values&&values[0])*static_cast<int*>(out)=std::stoi(values[0]);return 0;
        };
        Check(api.exec(value,"SELECT value FROM checkpoint;",read,&result,nullptr)==0,"read fixture revision");return result;
    }
};
void Write(const fs::path& path,std::string_view bytes) {
    fs::create_directories(path.parent_path());std::ofstream out(path,std::ios::binary|std::ios::trunc);
    out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));out.close();Check(!out.fail(),"write fixture file");
}
stonks::worldwitness::FileGeneration File(std::string_view bytes) {
    stonks::worldwitness::FileGeneration fact;fact.byteCount=bytes.size();
    Check(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),
        static_cast<ULONG>(bytes.size()),fact.expectedSha256.data(),static_cast<ULONG>(fact.expectedSha256.size()))>=0,"hash fixture file");return fact;
}
std::string Hex(const auto& key) {
    const char* digits="0123456789abcdef";std::string out;
    for(const auto b:key){out+=digits[b>>4];out+=digits[b&15];}return out;
}
void Run(const fs::path& root) {
    namespace b=stonks::worldbundle;
    const auto profile=root/"bundle-profile",game=root/"bundle-game",native=profile/"l"/"STONKS_9800",anchors=root/"bundle-anchors";
    fs::create_directories(profile/"host-world-state");fs::create_directories(profile/"shared-stock-custody");fs::create_directories(game/"multiplayer-development"/"host-sessions");fs::create_directories(anchors);
    auto source=Source(stonks::hostopening::Edition::Steam);source.receiptRevision=1;
    const auto receipts=game/"multiplayer-development"/(Hex(source.session)+".sqlite");
    const auto baseLength=(profile/"deep"/"state.sqlite3").native().size();Check(baseLength<220,"room for bounded deep source path");
    const auto deep=profile/"deep"/std::string(235-baseLength-1,'d')/"state.sqlite3";fs::create_directories(deep.parent_path());
    Check(deep.native().size()<240&&(profile/"world-checkpoints"/std::string(32,'0')/"state"/deep.lexically_relative(profile)).native().size()>260,"realistic native path would exceed MAX_PATH in a nested archive");
    const auto custodyFile=profile/"shared-stock-custody"/(Hex(source.world)+".sqlite3");
    Sqlite sqlite;Db live(sqlite,custodyFile),network(sqlite,receipts),nested(sqlite,deep);
    for(auto* db:{&live,&network,&nested})db->Run("PRAGMA journal_mode=WAL;PRAGMA wal_autocheckpoint=0;CREATE TABLE checkpoint(value INTEGER);INSERT INTO checkpoint VALUES(1);");
    network.Run(("CREATE TABLE metadata(singleton INTEGER PRIMARY KEY,session BLOB,world_revision INTEGER);INSERT INTO metadata VALUES(1,X'"+Hex(source.session)+"',1);").c_str());
    live.Run(("CREATE TABLE world(singleton INTEGER PRIMARY KEY,id BLOB,host BLOB,revision INTEGER,market_revision INTEGER);INSERT INTO world VALUES(1,X'"+Hex(source.world)+"',X'"+Hex(source.host)+"',4,2);").c_str());
    live.Run("CREATE TABLE players(id BLOB PRIMARY KEY,incarnation INTEGER,revision INTEGER);"
             "CREATE TABLE positions(player BLOB,issuer BLOB,generation INTEGER,quantity INTEGER);"
             "CREATE TABLE property_allocations(id BLOB,player BLOB,incarnation INTEGER,fingerprint BLOB,state INTEGER,release INTEGER);"
             "INSERT INTO players VALUES(X'01',3,9);INSERT INTO positions VALUES(X'01',X'02',1,222179);PRAGMA user_version=5;");
    network.Run("CREATE TABLE character_grants(player BLOB,incarnation INTEGER,cash INTEGER,retired INTEGER,policy BLOB);"
                "INSERT INTO character_grants VALUES(X'01',3,750000,0,X'03');");
    Check(fs::file_size(fs::path(custodyFile.string()+"-wal"))>0,"test includes uncheckpointed WAL writes");
    Write(profile/"mp-profile.json","private-profile");Write(profile/"r"/"temporary.txt","excluded-runtime");
    stonks::hostsession::Record identity;identity.session=source.session;identity.host=source.host;
    stonks::transport::Credential credential;credential.identity[0]=9;credential.key[0]=10;identity.guests.push_back(credential);
    Check(stonks::hostsession::Store(game/"multiplayer-development"/"host-sessions",identity).code==stonks::hostsession::Code::Stored,"original encrypted identity fixture");
    Write(native/"saveslot_4"/"auto_0.save","native-world");Write(native/"settings.ini","native-settings");Write(native/"savedb.9800","native-index");
    const auto observation=[&](unsigned char generation) {
        auto o=Observation(source);o.ticket.generation[0]=generation;o.files.ticket=o.ticket;
        o.files.main=File("native-world");o.files.settings=File("native-settings");o.files.index=File("native-index");return o;
    };
    auto observed=observation(7);
    const auto anchor=anchors/(Hex(source.world)+"-0.hca");
    Check(h::Persist(anchors,observed).code==h::StoreCode::Stored,"bundle requires independently persisted native anchor");
    b::Store store(profile,game,[&](const fs::path& path){return stonks::hostsession::Store(path,identity).code==stonks::hostsession::Code::Stored;});
    const std::string publicDays(180000,'d');
    Check(b::ReadDayHistory(profile)==std::string{},"pre-history profile");
    Check(store.Stage(source,observed.ticket,publicDays).code==b::Code::Staged,"live WAL state staged");
    const auto cut=profile/"world-checkpoints"/Hex(observed.ticket.generation);
    Check(!fs::exists(cut/"COMMITTED.wcb"),"pending native save is never published");
    Check(std::distance(fs::directory_iterator(cut/"files"),fs::directory_iterator{})==5,"three databases, history and profile metadata staged; native/runtime/older cuts excluded");
    live.Run("UPDATE checkpoint SET value=2;");network.Run("UPDATE checkpoint SET value=2;");nested.Run("UPDATE checkpoint SET value=2;");
    unsigned databaseCopies=0;
    for(const auto& file:fs::directory_iterator(cut/"files")){
        std::ifstream in(file.path(),std::ios::binary);char magic[16]{};in.read(magic,sizeof(magic));
        if(std::string_view(magic,15)!="SQLite format 3")continue;
        Db copy(sqlite,file.path());Check(copy.Value()==1,"cut retains uncheckpointed WAL revision including deeply nested source");++databaseCopies;
    }
    Check(databaseCopies==3&&live.Value()==2&&network.Value()==2&&nested.Value()==2,"all three WAL sources advance independently of the cut");
    auto mismatch=observed;mismatch.source.receiptRevision=2;
    Check(store.Commit(mismatch,anchor).code==b::Code::Conflict&&!fs::exists(cut/"COMMITTED.wcb"),"mixed receipt cut not published");
    Check(store.Commit(observed,anchor).code==b::Code::Committed&&fs::file_size(cut/"COMMITTED.wcb")>128,"matching native generation commits bundle");
    const auto verified=b::Read(cut,source.world);Check(verified.code==b::ReadCode::Verified&&verified.bundle&&verified.bundle->anchor.source==source,"complete archive reader verifies SQLite frontiers and encrypted identity");
    auto otherWorld=source.world;otherWorld[1]=1;Check(b::Read(cut,otherWorld).code==b::ReadCode::Invalid,"another world's archive rejected");
    Check(store.Commit(observed,anchor).code==b::Code::Conflict&&store.Last().code==b::Code::Committed,"duplicate publication preserves completed result");

    // A trading session can now publish multiple generations per order.
    // Reuse one native save to also exercise equal-sequence eligibility.
    auto sample=observed;
    sample.ticket.generation[0]^=0x80;
    for(unsigned i=0;i<257;++i){
        sample.ticket.generation[1]=static_cast<unsigned char>(i);
        sample.ticket.generation[2]=static_cast<unsigned char>(i>>8);
        sample.files.ticket=sample.ticket;
        Check(store.Stage(source,sample.ticket).code==b::Code::Staged&&
              store.Commit(sample,anchor).code==b::Code::Committed,"publish long catalog fixture");
    }
    const auto latest=b::Latest(cut.parent_path(),source.world,[&](const b::Bundle& candidate){
        return candidate.generation==sample.ticket.generation;
    });
    Check(latest&&latest->generation==sample.ticket.generation,"long catalog selects only eligible generation");
    unsigned inspected=0;
    const auto excluded=b::Latest(cut.parent_path(),source.world,[&](const b::Bundle&){++inspected;return false;});
    Check(!excluded&&inspected==258,"scan every verified generation without falling back to another identity");

    auto changed=observation(8);
    Check(store.Stage(source,changed.ticket).code==b::Code::Staged,"second independent cut stages");
    Write(native/"settings.ini","broken-settings");
    const auto second=profile/"world-checkpoints"/Hex(changed.ticket.generation);
    Check(store.Commit(changed,anchor).code==b::Code::Failed&&!fs::exists(second/"COMMITTED.wcb"),"changed native settings never publish a cut");
    Check(fs::exists(cut/"COMMITTED.wcb"),"failed save preserves prior completed cut");
    Write(native/"settings.ini","native-settings");
    auto corrupted=observation(9);
    Check(store.Stage(source,corrupted.ticket).code==b::Code::Staged,"third independent cut stages");
    Write(anchor,"corrupted-anchor");
    Check(store.Commit(corrupted,anchor).code==b::Code::Failed&&!fs::exists(profile/"world-checkpoints"/Hex(corrupted.ticket.generation)/"COMMITTED.wcb"),"corrupt native anchor never publishes a cut");
    auto abandoned=observation(10);
    Check(store.Stage(source,abandoned.ticket).code==b::Code::Staged,"abandon case stages");store.Abandon();
    Check(store.Last().code==b::Code::Failed&&!fs::exists(profile/"world-checkpoints"/Hex(abandoned.ticket.generation)/"COMMITTED.wcb"),"failed native observation leaves no completed marker");
    b::Store noIdentity(profile,game,[](const fs::path&){return false;});auto missing=observation(11);
    Check(noIdentity.Stage(source,missing.ticket).code==b::Code::Failed&&!fs::exists(profile/"world-checkpoints"/Hex(missing.ticket.generation)/"COMMITTED.wcb"),"missing private host identity fails closed");

    live.Run("UPDATE world SET revision=5,market_revision=3;");network.Run("UPDATE metadata SET world_revision=2;");
    live.Close();network.Close();nested.Close();
    const auto rejectsRollback=[&](const char* message){
        const auto result=b::Restore(profile,game,source.world,observed.ticket.generation);
        Check(result.code==b::ReadCode::Failed&&std::string_view(result.stage)=="player_records_differ_from_cut"
            &&result.archive.empty()&&!fs::exists(profile/"world-restore.pending"),message);
    };
    {
        Db player(sqlite,custodyFile),grants(sqlite,receipts);
        player.Run("UPDATE players SET revision=10;DELETE FROM positions;");
        rejectsRollback("newer sale cannot be rolled back to earlier shares");
        player.Run("UPDATE players SET revision=9;INSERT INTO positions VALUES(X'01',X'02',1,222179);");
        grants.Run("UPDATE character_grants SET retired=1;");
        rejectsRollback("retirement cannot be rolled back to an active grant");
        grants.Run("UPDATE character_grants SET retired=0;");
        player.Run("INSERT INTO property_allocations VALUES(X'02',X'01',3,X'04',1,0);");
        rejectsRollback("shared property purchase survives stale world selection");
        player.Run("DELETE FROM property_allocations;");
    }
    HANDLE active=CreateFileW((profile/"mp-profile.lock").c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,0,nullptr);
    Check(active!=INVALID_HANDLE_VALUE,"active profile fixture lease");
    Check(b::Restore(profile,game,source.world,observed.ticket.generation).code==b::ReadCode::Busy&&!fs::exists(profile/"world-restore.pending"),"active profile cannot be restored");CloseHandle(active);
    HANDLE held=CreateFileW(receipts.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
    Check(held!=INVALID_HANDLE_VALUE,"block only final receipt replacement");
    const auto interrupted=b::Restore(profile,game,source.world,observed.ticket.generation);
    Check(interrupted.code==b::ReadCode::Failed&&fs::exists(profile/"world-restore.pending"),"interrupted multi-root restore retains its startup fence");CloseHandle(held);
    const auto restored=b::Restore(profile,game,source.world,observed.ticket.generation);
    Check(restored.code==b::ReadCode::Restored&&!fs::exists(profile/"world-restore.pending")&&fs::exists(restored.archive/"completed.plan"),"same transaction rolls forward after interruption");
    {Db copy(sqlite,custodyFile),receiptCopy(sqlite,receipts),deepCopy(sqlite,deep);Check(copy.Value()==1&&receiptCopy.Value()==1&&deepCopy.Value()==1,"all databases restored together to the original WAL cut");}
    Check(fs::exists(restored.archive/"o"/"r"/"temporary.txt"),"newer native/runtime data archived rather than mixed or deleted");
    Check(b::Read(cut,source.world).code==b::ReadCode::Verified,"original committed checkpoint preserved by restore");
    Check(b::ReadDayHistory(profile)==publicDays,"restored public history from this exact cut");
    Write(profile/"market-days.bin","MSDAY001broken");
    Check(!b::ReadDayHistory(profile),"invalid compressed history rejected");
}
}
