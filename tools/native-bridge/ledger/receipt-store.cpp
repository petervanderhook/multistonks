#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../session-limits.hpp"
#include <windows.h>
#include <bcrypt.h>
#include "receipt-store.hpp"
#include <algorithm>
#include <cmath>
#include <bit>
#include <chrono>
#include <cstring>
#include <stdexcept>
#include <utility>
#include <vector>

namespace stonks::ledger {
namespace {
struct sqlite3;
struct sqlite3_stmt;
constexpr int Ok = 0, Row = 100, Done = 101, BlobType = 4;
constexpr std::int64_t ApplicationId = 0x53544d50;
bool ValidKey(const Key& key) { return std::any_of(key.begin(), key.end(), [](auto b) { return b != 0; }); }
bool ValidRequest(const Request& request) {
    return ValidKey(request.session) && ValidKey(request.player)
        && request.id >= 1 && request.id <= MaxExactId;
}
Digest HashBytes(std::string_view bytes) {
    BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;Digest digest{};
    auto check=[](NTSTATUS status){if(status<0)throw std::runtime_error("Host fingerprint failed");};
    try {
        check(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0));
        check(BCryptCreateHash(algorithm,&hash,nullptr,0,nullptr,0,0));
        check(BCryptHashData(hash,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),0));
        check(BCryptFinishHash(hash,digest.data(),static_cast<ULONG>(digest.size()),0));
    }catch(...){if(hash)BCryptDestroyHash(hash);if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);throw;}
    BCryptDestroyHash(hash);BCryptCloseAlgorithmProvider(algorithm,0);return digest;
}
Digest SeedFingerprint(const Key& session,const Key& seed,const std::vector<OpeningActor>& actors){
    std::string framed="STONKS-FRESH-SEED-v1";
    auto raw=[&](const auto& key){framed.append(reinterpret_cast<const char*>(key.data()),key.size());};
    auto length=[&](std::size_t value){for(int shift=24;shift>=0;shift-=8)framed+=static_cast<char>((value>>shift)&255);};
    raw(session);raw(seed);length(actors.size());
    for(const auto& actor:actors){raw(actor.player);length(actor.privateState.size());framed+=actor.privateState;}
    return HashBytes(framed);
}
struct DbError : std::exception {
    int code;
    explicit DbError(int code) : code(code) {}
    const char* what() const noexcept override { return "Action-store database failure"; }
};
ResultCode ErrorCode(int code) { return (code & 255) == 5 || (code & 255) == 6
    ? ResultCode::Busy : ResultCode::StorageFailure; }
struct Api {
    HMODULE module = nullptr;
    int (*open)(const char*, sqlite3**, int, const char*) = nullptr;
    int (*close)(sqlite3*) = nullptr;
    int (*exec)(sqlite3*, const char*, int (*)(void*,int,char**,char**), void*, char**) = nullptr;
    int (*prepare)(sqlite3*, const char*, int, sqlite3_stmt**, const char**) = nullptr;
    int (*step)(sqlite3_stmt*) = nullptr;
    int (*finalize)(sqlite3_stmt*) = nullptr;
    int (*bindBlob)(sqlite3_stmt*,int,const void*,int,void (*)(void*)) = nullptr;
    int (*bindInt)(sqlite3_stmt*,int,std::int64_t) = nullptr;
    const void* (*columnBlob)(sqlite3_stmt*,int) = nullptr;
    int (*columnBytes)(sqlite3_stmt*,int) = nullptr;
    int (*columnType)(sqlite3_stmt*,int) = nullptr;
    std::int64_t (*columnInt)(sqlite3_stmt*,int) = nullptr;
    int (*busyTimeout)(sqlite3*,int) = nullptr;
    int (*limit)(sqlite3*,int,int) = nullptr;
    template<class T> void Load(T& target, const char* name) {
        target = reinterpret_cast<T>(GetProcAddress(module, name));
        if (!target) throw std::runtime_error("System SQLite API unavailable");
    }
    Api() {
        // Never load an application-directory or current-directory DLL.
        module = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module) throw std::runtime_error("System SQLite unavailable");
        try {
            Load(open,"sqlite3_open_v2"); Load(close,"sqlite3_close_v2");
            Load(exec,"sqlite3_exec"); Load(prepare,"sqlite3_prepare_v2");
            Load(step,"sqlite3_step"); Load(finalize,"sqlite3_finalize");
            Load(bindBlob,"sqlite3_bind_blob"); Load(bindInt,"sqlite3_bind_int64");
            Load(columnBlob,"sqlite3_column_blob"); Load(columnBytes,"sqlite3_column_bytes");
            Load(columnType,"sqlite3_column_type"); Load(columnInt,"sqlite3_column_int64");
            Load(busyTimeout,"sqlite3_busy_timeout"); Load(limit,"sqlite3_limit");
        } catch (...) { FreeLibrary(module); module = nullptr; throw; }
    }
    ~Api() { if (module) FreeLibrary(module); }
};
struct Statement {
    Api& api;
    sqlite3_stmt* value = nullptr;
    Statement(Api& api, sqlite3* db, const char* sql) : api(api) {
        const int result = api.prepare(db, sql, -1, &value, nullptr);
        if (result != Ok) { if (value) api.finalize(value); throw DbError{result}; }
    }
    ~Statement() { if (value) api.finalize(value); }
    void Blob(int index, const void* bytes, std::size_t size) {
        auto transient = reinterpret_cast<void (*)(void*)>(static_cast<std::intptr_t>(-1));
        const int result = api.bindBlob(value,index,bytes,static_cast<int>(size),transient);
        if (result != Ok) throw DbError{result};
    }
    template<std::size_t N> void Blob(int index, const std::array<unsigned char,N>& bytes) {
        Blob(index,bytes.data(),bytes.size());
    }
    void Blob(int index, std::string_view bytes) { Blob(index,bytes.data(),bytes.size()); }
    void Integer(int index, std::uint64_t number) {
        if (number > MaxExactId) throw DbError{20};
        const int result = api.bindInt(value,index,static_cast<std::int64_t>(number));
        if (result != Ok) throw DbError{result};
    }
    bool Next() {
        const int result = api.step(value);
        if (result == Row) return true;
        if (result != Done) throw DbError{result};
        return false;
    }
    void Run() { if (Next()) throw DbError{20}; }
    std::uint64_t Number(int index) {
        const auto result = api.columnInt(value,index);
        if (result < 0 || static_cast<std::uint64_t>(result) > MaxExactId) throw DbError{20};
        return static_cast<std::uint64_t>(result);
    }
    std::string Bytes(int index, std::size_t maximum, bool emptyAllowed = false) {
        if (api.columnType(value,index) != BlobType) throw DbError{20};
        const int size = api.columnBytes(value,index);
        const auto* bytes = static_cast<const char*>(api.columnBlob(value,index));
        if (size < 0 || static_cast<std::size_t>(size) > maximum
            || (!emptyAllowed && size == 0) || (size > 0 && !bytes)) throw DbError{20};
        return size ? std::string(bytes,static_cast<std::size_t>(size)) : std::string{};
    }
};
void Exec(Api& api, sqlite3* db, const char* sql) {
    const int result = api.exec(db,sql,nullptr,nullptr,nullptr);
    if (result != Ok) throw DbError{result};
}
std::uint64_t Scalar(Api& api, sqlite3* db, const char* sql) {
    Statement query(api,db,sql);
    if (!query.Next()) throw DbError{20};
    return query.Number(0);
}
struct Transaction {
    Api& api; sqlite3* db; bool committed = false;
    Transaction(Api& api, sqlite3* db) : api(api), db(db) { Exec(api,db,"BEGIN IMMEDIATE"); }
    ~Transaction() { if (!committed) { try { Exec(api,db,"ROLLBACK"); } catch (...) {} } }
    void Commit() { Exec(api,db,"COMMIT"); committed = true; }
};
}

struct ReceiptStore::Impl {
    Api api;
    sqlite3* db = nullptr;
    explicit Impl(const std::filesystem::path& path) {
        if (path.empty() || !path.is_absolute()) throw std::runtime_error("Storage path must be absolute");
        const auto utf8 = path.u8string();
        const int opened = api.open(reinterpret_cast<const char*>(utf8.c_str()),&db,
            0x00000002 | 0x00000004 | 0x00010000,nullptr); // RW, CREATE, FULLMUTEX
        if (opened != Ok) { if (db) api.close(db); db = nullptr; throw std::runtime_error("Could not open action store"); }
        try {
            api.busyTimeout(db,25);
            api.limit(db,0,262144); // SQLITE_LIMIT_LENGTH, includes bounded record overhead
            const auto app = Scalar(api,db,"PRAGMA application_id");
            const auto schema = Scalar(api,db,"PRAGMA user_version");
            if (app == 0) {
                if (Scalar(api,db,"SELECT count(*) FROM sqlite_master WHERE name NOT LIKE 'sqlite_%'") != 0 || schema != 0)
                    throw std::runtime_error("Not an empty action store");
                Transaction creation(api,db);
                Exec(api,db,
                    "CREATE TABLE metadata(singleton INTEGER PRIMARY KEY CHECK(singleton=1),session BLOB NOT NULL CHECK(length(session)=16),world_revision INTEGER NOT NULL CHECK(world_revision BETWEEN 0 AND 9007199254740991));"
                    "INSERT INTO metadata VALUES(1,zeroblob(16),0);"
                    "CREATE TABLE sessions(id BLOB PRIMARY KEY NOT NULL CHECK(length(id)=16)) WITHOUT ROWID;"
                    "CREATE TABLE actors(player BLOB PRIMARY KEY NOT NULL CHECK(length(player)=16),revision INTEGER NOT NULL CHECK(revision BETWEEN 0 AND 9007199254740991),state BLOB NOT NULL CHECK(length(state) BETWEEN 1 AND 65516)) WITHOUT ROWID;"
                    "CREATE TABLE receipts(session BLOB NOT NULL CHECK(length(session)=16),player BLOB NOT NULL REFERENCES actors(player),request_id INTEGER NOT NULL CHECK(request_id BETWEEN 1 AND 9007199254740991),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32),actor_revision INTEGER NOT NULL,world_revision INTEGER NOT NULL,receipt BLOB NOT NULL CHECK(length(receipt) BETWEEN 1 AND 4096),PRIMARY KEY(session,player,request_id)) WITHOUT ROWID;"
                    "CREATE TABLE seed_cohorts(seed BLOB PRIMARY KEY NOT NULL CHECK(length(seed)=16),session BLOB UNIQUE NOT NULL REFERENCES sessions(id) CHECK(length(session)=16),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32),actor_count INTEGER NOT NULL CHECK(actor_count BETWEEN 1 AND 200)) WITHOUT ROWID;"
                    "CREATE TABLE seed_members(seed BLOB NOT NULL REFERENCES seed_cohorts(seed),player BLOB UNIQUE NOT NULL REFERENCES actors(player),opening_state BLOB NOT NULL CHECK(length(opening_state) BETWEEN 1 AND 65516),PRIMARY KEY(seed,player)) WITHOUT ROWID;"
                    "CREATE TRIGGER seed_cohorts_no_update BEFORE UPDATE ON seed_cohorts BEGIN SELECT RAISE(ABORT,'Immutable seed cohort'); END;"
                    "CREATE TRIGGER seed_cohorts_no_delete BEFORE DELETE ON seed_cohorts BEGIN SELECT RAISE(ABORT,'Immutable seed cohort'); END;"
                    "CREATE TRIGGER seed_members_no_update BEFORE UPDATE ON seed_members BEGIN SELECT RAISE(ABORT,'Immutable seed opening'); END;"
                    "CREATE TRIGGER seed_members_no_delete BEFORE DELETE ON seed_members BEGIN SELECT RAISE(ABORT,'Immutable seed opening'); END;"
                    "PRAGMA application_id=0x53544D50; PRAGMA user_version=2;");
                creation.Commit();
            } else if (app != ApplicationId || (schema < 2 || schema > 9)) {
                throw std::runtime_error("Unsupported action-store schema");
            }
            // Additive migration preserves existing diagnostic data. Neither
            // the old seed nor any actor is adopted as a multiplayer world.
            if (Scalar(api,db,"PRAGMA user_version")==2) {
                Transaction migration(api,db);
                Exec(api,db,
                    "CREATE TABLE onboarding_world(singleton INTEGER PRIMARY KEY CHECK(singleton=1),policy BLOB NOT NULL CHECK(length(policy) BETWEEN 38 AND 1504));"
                    "CREATE TABLE character_grants(player BLOB NOT NULL REFERENCES actors(player),incarnation INTEGER NOT NULL CHECK(incarnation BETWEEN 1 AND 9007199254740991),cash INTEGER NOT NULL CHECK(cash BETWEEN 0 AND 9007199254740991),retired INTEGER NOT NULL DEFAULT 0 CHECK(retired IN(0,1)),policy BLOB NOT NULL CHECK(length(policy) BETWEEN 38 AND 1504),PRIMARY KEY(player,incarnation)) WITHOUT ROWID;"
                    "CREATE UNIQUE INDEX character_one_active ON character_grants(player) WHERE retired=0;"
                    "CREATE TRIGGER character_grants_no_delete BEFORE DELETE ON character_grants BEGIN SELECT RAISE(ABORT,'Immutable character grant'); END;"
                    "CREATE TRIGGER character_grants_retire_only BEFORE UPDATE ON character_grants WHEN OLD.retired!=0 OR NEW.retired!=1 OR NEW.player!=OLD.player OR NEW.incarnation!=OLD.incarnation OR NEW.cash!=OLD.cash OR NEW.policy!=OLD.policy BEGIN SELECT RAISE(ABORT,'Immutable character grant'); END;"
                    "PRAGMA user_version=3;");
                migration.Commit();
            }
            if (Scalar(api,db,"PRAGMA user_version")==3) {
                Transaction migration(api,db);
                Exec(api,db,
                    "CREATE TABLE character_retirements(player BLOB NOT NULL,incarnation INTEGER NOT NULL,actor_revision INTEGER NOT NULL CHECK(actor_revision BETWEEN 1 AND 9007199254740991),world_revision INTEGER NOT NULL CHECK(world_revision BETWEEN 1 AND 9007199254740991),state BLOB NOT NULL CHECK(length(state) BETWEEN 1 AND 65516),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32),PRIMARY KEY(player,incarnation),FOREIGN KEY(player,incarnation) REFERENCES character_grants(player,incarnation)) WITHOUT ROWID;"
                    "CREATE TRIGGER character_retirements_no_update BEFORE UPDATE ON character_retirements BEGIN SELECT RAISE(ABORT,'Immutable retirement'); END;"
                    "CREATE TRIGGER character_retirements_no_delete BEFORE DELETE ON character_retirements BEGIN SELECT RAISE(ABORT,'Immutable retirement'); END;"
                    "PRAGMA user_version=4;");
                migration.Commit();
            }
            if(Scalar(api,db,"PRAGMA user_version")==4){
                Transaction migration(api,db);
                Exec(api,db,
                    "CREATE TABLE trade_world(singleton INTEGER PRIMARY KEY CHECK(singleton=1),session BLOB NOT NULL CHECK(length(session)=16),world BLOB NOT NULL CHECK(length(world)=16),market_revision INTEGER NOT NULL CHECK(typeof(market_revision)='integer' AND market_revision BETWEEN 0 AND 9007199254740991));"
                    "CREATE TABLE trade_issuers(issuer BLOB PRIMARY KEY NOT NULL CHECK(length(issuer)=16),revision INTEGER NOT NULL CHECK(typeof(revision)='integer' AND revision BETWEEN 1 AND 9007199254740991),issued INTEGER NOT NULL CHECK(typeof(issued)='integer' AND issued BETWEEN 0 AND 9007199254740991),outside_owned INTEGER NOT NULL CHECK(typeof(outside_owned)='integer' AND outside_owned BETWEEN 0 AND issued),available INTEGER NOT NULL CHECK(typeof(available)='integer' AND available BETWEEN 0 AND issued-outside_owned),active INTEGER NOT NULL CHECK(active IN(0,1))) WITHOUT ROWID;"
                    "CREATE TABLE trade_capabilities(player BLOB NOT NULL REFERENCES actors(player),incarnation INTEGER NOT NULL CHECK(typeof(incarnation)='integer' AND incarnation BETWEEN 1 AND 9007199254740991),source_receipt BLOB NOT NULL CHECK(length(source_receipt)=16),source_fingerprint BLOB NOT NULL CHECK(length(source_fingerprint)=32),opening_revision INTEGER NOT NULL CHECK(typeof(opening_revision)='integer' AND opening_revision BETWEEN 0 AND 9007199254740991),enabled INTEGER NOT NULL CHECK(enabled IN(0,1)),PRIMARY KEY(player,incarnation)) WITHOUT ROWID;"
                    "CREATE TABLE trade_positions(player BLOB NOT NULL REFERENCES actors(player),issuer BLOB NOT NULL REFERENCES trade_issuers(issuer),quantity INTEGER NOT NULL CHECK(typeof(quantity)='integer' AND quantity BETWEEN 1 AND 9007199254740991),cost_basis INTEGER NOT NULL CHECK(typeof(cost_basis)='integer' AND cost_basis BETWEEN 0 AND 9007199254740991),PRIMARY KEY(player,issuer)) WITHOUT ROWID;"
                    "CREATE TABLE trade_quotes(id BLOB PRIMARY KEY NOT NULL CHECK(length(id)=16),payload BLOB NOT NULL CHECK(length(payload)=197),expires INTEGER NOT NULL CHECK(typeof(expires)='integer' AND expires BETWEEN 0 AND 9007199254740991),consumed INTEGER NOT NULL DEFAULT 0 CHECK(consumed IN(0,1))) WITHOUT ROWID;"
                    "PRAGMA user_version=5;");
                migration.Commit();
            }
            if(Scalar(api,db,"PRAGMA user_version")==5){
                Transaction migration(api,db);Exec(api,db,
                    "CREATE TABLE character_selections(player BLOB NOT NULL,incarnation INTEGER NOT NULL,payload BLOB NOT NULL CHECK(length(payload) BETWEEN 1 AND 2048),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32),PRIMARY KEY(player,incarnation),FOREIGN KEY(player,incarnation) REFERENCES character_grants(player,incarnation)) WITHOUT ROWID;"
                    "CREATE TRIGGER character_selections_no_update BEFORE UPDATE ON character_selections BEGIN SELECT RAISE(ABORT,'Immutable character selection'); END;"
                    "CREATE TRIGGER character_selections_no_delete BEFORE DELETE ON character_selections BEGIN SELECT RAISE(ABORT,'Immutable character selection'); END;"
                    "PRAGMA user_version=6;");migration.Commit();
            }
            if(Scalar(api,db,"PRAGMA user_version")==6){
                Transaction migration(api,db);Exec(api,db,
                    "CREATE TRIGGER trade_capability_revoke_only BEFORE UPDATE ON trade_capabilities WHEN NEW.player!=OLD.player OR NEW.incarnation!=OLD.incarnation OR NEW.source_receipt!=OLD.source_receipt OR NEW.source_fingerprint!=OLD.source_fingerprint OR NEW.opening_revision!=OLD.opening_revision OR OLD.enabled!=1 OR NEW.enabled!=0 BEGIN SELECT RAISE(ABORT,'Financial capability may only be revoked'); END;"
                    "CREATE TRIGGER trade_capability_no_delete BEFORE DELETE ON trade_capabilities BEGIN SELECT RAISE(ABORT,'Immutable financial capability origin'); END;"
                    "CREATE TRIGGER trade_quote_consume_only BEFORE UPDATE ON trade_quotes WHEN NEW.id!=OLD.id OR NEW.payload!=OLD.payload OR NEW.expires!=OLD.expires OR OLD.consumed!=0 OR NEW.consumed!=1 BEGIN SELECT RAISE(ABORT,'Immutable host quote terms'); END;"
                    "PRAGMA user_version=7;");migration.Commit();
            }
            if(Scalar(api,db,"PRAGMA user_version")==7){
                Transaction migration(api,db);Exec(api,db,
                    "ALTER TABLE trade_issuers ADD COLUMN ordinary_long_limit INTEGER NOT NULL DEFAULT 9007199254740991 CHECK(typeof(ordinary_long_limit)='integer' AND ordinary_long_limit BETWEEN 0 AND 9007199254740991);"
                    "PRAGMA user_version=8;");migration.Commit();
            }
            if(Scalar(api,db,"PRAGMA user_version")==8){
                Transaction migration(api,db);
                // Another connection may have migrated while BEGIN waited.
                // Inspect the version again under this writer lock.
                const auto lockedVersion=Scalar(api,db,"PRAGMA user_version");
                if(lockedVersion==8)Exec(api,db,
                    "CREATE TABLE financial_days(world BLOB NOT NULL CHECK(length(world)=16),day INTEGER NOT NULL CHECK(day BETWEEN 10101 AND 99991231),session BLOB NOT NULL CHECK(length(session)=16),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32),native_fingerprint BLOB NOT NULL CHECK(length(native_fingerprint)=32),world_revision INTEGER NOT NULL CHECK(world_revision BETWEEN 1 AND 9007199254740991),market_revision INTEGER NOT NULL CHECK(market_revision BETWEEN 1 AND 9007199254740991),actor_count INTEGER NOT NULL CHECK(actor_count BETWEEN 0 AND 200),PRIMARY KEY(world,day)) WITHOUT ROWID;"
                    "CREATE TABLE financial_day_actors(world BLOB NOT NULL,day INTEGER NOT NULL,player BLOB NOT NULL REFERENCES actors(player),incarnation INTEGER NOT NULL CHECK(incarnation BETWEEN 1 AND 9007199254740991),actor_revision INTEGER NOT NULL CHECK(actor_revision BETWEEN 1 AND 9007199254740991),PRIMARY KEY(world,day,player),FOREIGN KEY(world,day) REFERENCES financial_days(world,day)) WITHOUT ROWID;"
                    "CREATE TRIGGER financial_days_no_update BEFORE UPDATE ON financial_days BEGIN SELECT RAISE(ABORT,'Immutable financial day'); END;"
                    "CREATE TRIGGER financial_days_no_delete BEFORE DELETE ON financial_days BEGIN SELECT RAISE(ABORT,'Immutable financial day'); END;"
                    "CREATE TRIGGER financial_day_actors_no_update BEFORE UPDATE ON financial_day_actors BEGIN SELECT RAISE(ABORT,'Immutable financial day actor'); END;"
                    "CREATE TRIGGER financial_day_actors_no_delete BEFORE DELETE ON financial_day_actors BEGIN SELECT RAISE(ABORT,'Immutable financial day actor'); END;"
                    "PRAGMA user_version=9;");
                else if(lockedVersion!=9)throw DbError{20};
                migration.Commit();
            }
            // Keep initialization queries finalized before changing journal mode.
        } catch (...) { api.close(db); db = nullptr; throw; }
        try {
            Exec(api,db,"PRAGMA foreign_keys=ON; PRAGMA trusted_schema=OFF; PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL; PRAGMA wal_autocheckpoint=256;");
        } catch (...) { api.close(db); db = nullptr; throw; }
    }
    ~Impl() { if (db) api.close(db); }
    std::pair<Key,std::uint64_t> Meta() {
        Statement query(api,db,"SELECT session,world_revision FROM metadata WHERE singleton=1");
        if (!query.Next()) throw DbError{20};
        const auto bytes = query.Bytes(0,16);
        if (bytes.size() != 16) throw DbError{20};
        Key session{}; std::memcpy(session.data(),bytes.data(),16);
        return {session,query.Number(1)};
    }
    std::optional<ActorState> Actor(const Key& player) {
        Statement query(api,db,"SELECT revision,state FROM actors WHERE player=?1");
        query.Blob(1,player);
        if (!query.Next()) return std::nullopt;
        return ActorState{query.Number(0),query.Bytes(1,MaxPrivateStateBytes)};
    }
    std::optional<onboarding::Policy> Onboarding() {
        Statement query(api,db,"SELECT policy FROM onboarding_world WHERE singleton=1");
        if(!query.Next())return {};
        auto policy=onboarding::Decode(query.Bytes(0,1504));
        if(!policy)throw DbError{20};
        return policy;
    }
    void WritePolicy(const onboarding::Policy& policy) {
        auto bytes=onboarding::Encode(policy);if(!bytes)throw DbError{20};
        Statement write(api,db,"INSERT INTO onboarding_world(singleton,policy) VALUES(1,?1) ON CONFLICT(singleton) DO UPDATE SET policy=excluded.policy");
        write.Blob(1,*bytes);write.Run();
    }
    Receipt CommitCharacter(const Request& request,std::uint64_t actorRevision,
        std::uint64_t worldRevision,std::string_view state,std::string receipt) {
        Statement actor(api,db,"UPDATE actors SET revision=?1,state=?2 WHERE player=?3");
        actor.Integer(1,actorRevision);actor.Blob(2,state);actor.Blob(3,request.player);actor.Run();
        Statement world(api,db,"UPDATE metadata SET world_revision=?1 WHERE singleton=1");
        world.Integer(1,worldRevision);world.Run();
        Statement save(api,db,"INSERT INTO receipts(session,player,request_id,fingerprint,actor_revision,world_revision,receipt) VALUES(?1,?2,?3,?4,?5,?6,?7)");
        save.Blob(1,request.session);save.Blob(2,request.player);save.Integer(3,request.id);save.Blob(4,request.fingerprint);
        save.Integer(5,actorRevision);save.Integer(6,worldRevision);save.Blob(7,receipt);save.Run();
        return {actorRevision,worldRevision,std::move(receipt)};
    }
    Result Find(const Request& request) {
        Statement query(api,db,"SELECT fingerprint,actor_revision,world_revision,receipt FROM receipts WHERE session=?1 AND player=?2 AND request_id=?3");
        query.Blob(1,request.session); query.Blob(2,request.player); query.Integer(3,request.id);
        if (!query.Next()) return {ResultCode::Missing,{}};
        const auto digest = query.Bytes(0,32);
        if (digest.size() != 32 || std::memcmp(digest.data(),request.fingerprint.data(),32) != 0)
            return {ResultCode::Conflict,{}};
        return {ResultCode::Duplicate,Receipt{query.Number(1),query.Number(2),query.Bytes(3,MaxReceiptBytes)}};
    }
};

ReceiptStore::ReceiptStore(const std::filesystem::path& path) : impl_(std::make_unique<Impl>(path)) {}
ReceiptStore::~ReceiptStore() = default;
Key ReceiptStore::CurrentSession() { return impl_->Meta().first; }
InfluenceRun ReceiptStore::ReadInfluence(const Key& session) {
    if(!ValidKey(session)||CurrentSession()!=session)throw DbError{20};
    auto& s=*impl_;
    if(!Scalar(s.api,s.db,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name='influence_run'"))return {};
    Statement read(s.api,s.db,"SELECT player,incarnation,first_day,last_day,name,won FROM influence_run WHERE session=?");
    read.Blob(1,session);
    if(!read.Next())return {};
    InfluenceRun run;
    const auto key=read.Bytes(0,16);
    if(key.size()!=16)throw DbError{20};
    std::copy(key.begin(),key.end(),run.player.begin());
    run.incarnation=read.Number(1);run.first=read.Number(2);run.last=read.Number(3);
    run.name=read.Bytes(4,96);run.won=read.Number(5)==1;
    if(!ValidKey(run.player)||!run.incarnation||!run.first||run.last<run.first||run.last-run.first>366)throw DbError{20};
    return run;
}
void ReceiptStore::SaveInfluence(const Key& session,const InfluenceRun& run) {
    auto& s=*impl_;
    Transaction tx(s.api,s.db);
    if(!ValidKey(session)||CurrentSession()!=session)throw DbError{20};
    Exec(s.api,s.db,"CREATE TABLE IF NOT EXISTS influence_run("
        "session BLOB PRIMARY KEY REFERENCES sessions(id),player BLOB NOT NULL REFERENCES actors(player),"
        "incarnation INTEGER NOT NULL,first_day INTEGER NOT NULL,last_day INTEGER NOT NULL,"
        "name BLOB NOT NULL,won INTEGER NOT NULL CHECK(won IN (0,1))) WITHOUT ROWID;");
    if(run==InfluenceRun{}){
        Statement clear(s.api,s.db,"DELETE FROM influence_run WHERE session=? AND won=0");
        clear.Blob(1,session);clear.Run();
    }else{
        if(!ValidKey(run.player)||!run.incarnation||!run.first||run.last<run.first||run.last-run.first>366
            ||run.name.empty()||run.name.size()>96)throw DbError{20};
        Statement save(s.api,s.db,"INSERT INTO influence_run VALUES(?,?,?,?,?,?,?) ON CONFLICT(session) DO UPDATE SET "
            "player=excluded.player,incarnation=excluded.incarnation,first_day=excluded.first_day,"
            "last_day=excluded.last_day,name=excluded.name,won=excluded.won WHERE influence_run.won=0");
        save.Blob(1,session);save.Blob(2,run.player);save.Integer(3,run.incarnation);
        save.Integer(4,run.first);save.Integer(5,run.last);save.Blob(6,run.name);save.Integer(7,run.won);
        save.Run();
    }
    tx.Commit();
}
std::vector<std::pair<Key,Key>> ReceiptStore::FriendPairs(const Key& session) {
    if(!ValidKey(session)||CurrentSession()!=session)throw DbError{20};
    auto& s=*impl_;std::vector<std::pair<Key,Key>> rows;
    if(!Scalar(s.api,s.db,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name='friendships'"))return rows;
    Statement query(s.api,s.db,"SELECT a,b FROM friendships WHERE session=?");
    query.Blob(1,session);
    while(query.Next()){
        if(rows.size()>=PlayerCapacity*(PlayerCapacity-1)/2)throw DbError{20};
        Key a{},b{};
        const auto left=query.Bytes(0,16),right=query.Bytes(1,16);
        if(left.size()!=16||right.size()!=16)throw DbError{20};
        std::copy(left.begin(),left.end(),a.begin());std::copy(right.begin(),right.end(),b.begin());
        rows.emplace_back(a,b);
    }
    return rows;
}
bool ReceiptStore::Friends(const Key& session, Key a, Key b) {
    if(!ValidKey(a)||!ValidKey(b)||a==b||!ValidKey(session)||CurrentSession()!=session)throw DbError{20};
    if(b<a)std::swap(a,b);
    auto& s=*impl_;
    // Optional table alongside the v9 ledger. A restored older checkpoint has
    // no friendships. Keep its schema and world/financial revisions intact.
    if(!Scalar(s.api,s.db,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name='friendships'"))return false;
    Statement query(s.api,s.db,"SELECT 1 FROM friendships WHERE session=? AND a=? AND b=?");
    query.Blob(1,session);query.Blob(2,a);query.Blob(3,b);
    return query.Next();
}
void ReceiptStore::SetFriends(const Key& session, Key a, Key b, bool accepted) {
    if(!ValidKey(a)||!ValidKey(b)||a==b||!ValidKey(session))throw DbError{20};
    if(b<a)std::swap(a,b);
    auto& s=*impl_;
    Transaction transaction(s.api,s.db);
    if(CurrentSession()!=session)throw DbError{20};
    Exec(s.api,s.db,"CREATE TABLE IF NOT EXISTS friendships("
        "session BLOB NOT NULL REFERENCES sessions(id),a BLOB NOT NULL REFERENCES actors(player),"
        "b BLOB NOT NULL REFERENCES actors(player),CHECK(a<b),PRIMARY KEY(session,a,b)) WITHOUT ROWID;");
    Statement change(s.api,s.db,accepted?
        "INSERT INTO friendships(session,a,b) VALUES(?,?,?) ON CONFLICT DO NOTHING":
        "DELETE FROM friendships WHERE session=? AND a=? AND b=?");
    change.Blob(1,session);change.Blob(2,a);change.Blob(3,b);change.Run();
    transaction.Commit();
}
std::uint64_t ReceiptStore::WorldRevision() { return impl_->Meta().second; }
ResultCode ReceiptStore::BeginSession(const Key& session) {
    if (!ValidKey(session)) return ResultCode::InvalidInput;
    auto& s = *impl_;
    try {
        Transaction transaction(s.api,s.db);
        Statement old(s.api,s.db,"SELECT 1 FROM sessions WHERE id=?1"); old.Blob(1,session);
        if (old.Next()) return ResultCode::Conflict;
        Statement insert(s.api,s.db,"INSERT INTO sessions(id) VALUES(?1)"); insert.Blob(1,session); insert.Run();
        Statement update(s.api,s.db,"UPDATE metadata SET session=?1 WHERE singleton=1"); update.Blob(1,session); update.Run();
        transaction.Commit(); return ResultCode::Committed;
    } catch (const DbError& error) { return ErrorCode(error.code); }
}
ResultCode ReceiptStore::AddActor(const Key& player, std::string_view openingState) {
    if (!ValidKey(player) || openingState.empty() || openingState.size() > MaxPrivateStateBytes)
        return ResultCode::InvalidInput;
    auto& s = *impl_;
    try {
        Transaction transaction(s.api,s.db);
        if (!ValidKey(s.Meta().first)) return ResultCode::WrongSession;
        if (Scalar(s.api,s.db,"SELECT count(*) FROM seed_cohorts") != 0) return ResultCode::Conflict;
        if (s.Onboarding() && openingState!="{\"state\":\"uninitialized\"}") return ResultCode::Conflict;
        if (s.Actor(player)) return ResultCode::Conflict;
        Statement count(s.api,s.db,"SELECT count(*) FROM actors");
        if (!count.Next()) throw DbError{20};
        if (count.Number(0) >= stonks::PlayerCapacity) return ResultCode::Capacity;
        Statement insert(s.api,s.db,"INSERT INTO actors(player,revision,state) VALUES(?1,0,?2)");
        insert.Blob(1,player); insert.Blob(2,openingState); insert.Run();
        transaction.Commit(); return ResultCode::Committed;
    } catch (const DbError& error) { return ErrorCode(error.code); }
}
ResultCode ReceiptStore::InitializeSeed(const Key& session,const Key& seed,std::span<const OpeningActor> opening){
    if(!ValidKey(session)||!ValidKey(seed)||opening.empty())return ResultCode::InvalidInput;
    if(opening.size()>stonks::PlayerCapacity)return ResultCode::Capacity;
    for(const auto& actor:opening)if(!ValidKey(actor.player)||actor.privateState.empty()||actor.privateState.size()>MaxPrivateStateBytes)return ResultCode::InvalidInput;
    std::vector<OpeningActor> actors(opening.begin(),opening.end());
    std::sort(actors.begin(),actors.end(),[](const auto& a,const auto& b){return a.player<b.player;});
    for(std::size_t i=1;i<actors.size();++i)if(actors[i-1].player==actors[i].player)return ResultCode::InvalidInput;
    auto& s=*impl_;
    try {
        const auto fingerprint=SeedFingerprint(session,seed,actors);
        Transaction transaction(s.api,s.db);
        const auto [current,world]=s.Meta();if(current!=session)return ResultCode::WrongSession;
        {
            Statement previous(s.api,s.db,"SELECT session,fingerprint,actor_count FROM seed_cohorts WHERE seed=?1");previous.Blob(1,seed);
            if(previous.Next()){
                const auto oldSession=previous.Bytes(0,16),oldFingerprint=previous.Bytes(1,32);
                return oldSession.size()==16&&std::memcmp(oldSession.data(),session.data(),16)==0
                    &&oldFingerprint.size()==32&&std::memcmp(oldFingerprint.data(),fingerprint.data(),32)==0
                    &&previous.Number(2)==actors.size()?ResultCode::Duplicate:ResultCode::Conflict;
            }
        }
        // A DB's existing actors can only ever receive one seed cohort, even
        // if BeginSession later selects a fresh transport session identity.
        if(world!=0||s.Onboarding()||Scalar(s.api,s.db,"SELECT count(*) FROM seed_cohorts")!=0)return ResultCode::Conflict;
        {
            Statement roster(s.api,s.db,"SELECT player,revision,state FROM actors ORDER BY player");std::size_t i=0;
            while(roster.Next()){
                if(i==actors.size())return ResultCode::Conflict;auto identity=roster.Bytes(0,16);
                if(identity.size()!=16||std::memcmp(identity.data(),actors[i].player.data(),16)!=0
                    ||roster.Number(1)!=0||roster.Bytes(2,MaxPrivateStateBytes)!="{\"state\":\"uninitialized\"}")return ResultCode::Conflict;
                ++i;
            }
            if(i!=actors.size())return ResultCode::Conflict;
        }
        Statement cohort(s.api,s.db,"INSERT INTO seed_cohorts(seed,session,fingerprint,actor_count) VALUES(?1,?2,?3,?4)");
        cohort.Blob(1,seed);cohort.Blob(2,session);cohort.Blob(3,fingerprint);cohort.Integer(4,actors.size());cohort.Run();
        for(const auto& actor:actors){
            Statement update(s.api,s.db,"UPDATE actors SET state=?1 WHERE player=?2");update.Blob(1,actor.privateState);update.Blob(2,actor.player);update.Run();
            Statement member(s.api,s.db,"INSERT INTO seed_members(seed,player,opening_state) VALUES(?1,?2,?3)");member.Blob(1,seed);member.Blob(2,actor.player);member.Blob(3,actor.privateState);member.Run();
        }
        transaction.Commit();return ResultCode::Committed;
    }catch(const DbError& error){return ErrorCode(error.code);}
    catch(...){return ResultCode::StorageFailure;}
}
ReceiptStore::GuestSlot ReceiptStore::RestoreGuestSlot(const Key& player) {
    auto& s=*impl_;
    Transaction transaction(s.api,s.db);
    const auto actor=ReadActor(player);
    if(!actor)throw DbError{20};
    GuestSlot slot;
    slot.available=actor->revision==0 && actor->bytes==R"({"state":"uninitialized"})" && !ReadCharacter(player);
    Exec(s.api,s.db,"CREATE TABLE IF NOT EXISTS guest_slot_salts(player BLOB PRIMARY KEY REFERENCES actors(player),salt BLOB NOT NULL CHECK(length(salt)=16)) WITHOUT ROWID");
    if(slot.available){
        slot.salt.emplace();
        if(BCryptGenRandom(nullptr,slot.salt->data(),16,BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)throw DbError{20};
        Statement write(s.api,s.db,"INSERT OR REPLACE INTO guest_slot_salts(player,salt) VALUES(?1,?2)");
        write.Blob(1,player);write.Blob(2,*slot.salt);write.Run();
    }else{
        // An existing character without a salt retains its original reconnect key.
        Statement query(s.api,s.db,"SELECT salt FROM guest_slot_salts WHERE player=?1");
        query.Blob(1,player);
        if(query.Next()){
            const auto bytes=query.Bytes(0,16);
            if(bytes.size()!=16)throw DbError{20};
            slot.salt.emplace();std::memcpy(slot.salt->data(),bytes.data(),16);
        }
    }
    transaction.Commit();
    return slot;
}
std::optional<ActorState> ReceiptStore::ReadActor(const Key& player) {
    if (!ValidKey(player)) return std::nullopt;
    return impl_->Actor(player);
}
Result ReceiptStore::Lookup(const Request& request) {
    if (!ValidRequest(request)) return {ResultCode::InvalidInput,{}};
    try {
        if (impl_->Meta().first != request.session) return {ResultCode::WrongSession,{}};
        return impl_->Find(request);
    } catch (const DbError& error) { return {ErrorCode(error.code),{}}; }
}
Result ReceiptStore::Record(const Request& request, std::string_view receipt, const std::optional<Mutation>& mutation) {
    if (!ValidRequest(request) || receipt.empty() || receipt.size() > MaxReceiptBytes
        || (mutation && (mutation->privateState.empty() || mutation->privateState.size() > MaxPrivateStateBytes
            || mutation->expectedActorRevision >= MaxExactId || mutation->expectedWorldRevision >= MaxExactId)))
        return {ResultCode::InvalidInput,{}};
    auto& s = *impl_;
    try {
        Transaction transaction(s.api,s.db);
        const auto [session,world] = s.Meta();
        if (session != request.session) return {ResultCode::WrongSession,{}};
        auto previous = s.Find(request);
        if (previous.code != ResultCode::Missing) return previous;
        auto actor = s.Actor(request.player);
        if (!actor) return {ResultCode::UnknownPlayer,{}};
        std::uint64_t actorRevision = actor->revision, worldRevision = world;
        if (mutation) {
            // A configured trading world has one financial owner. Generic
            // actor replacement cannot bypass share supply/quote validation.
            if(Scalar(s.api,s.db,"SELECT count(*) FROM trade_world"))return {ResultCode::Conflict,{}};
            if(s.Onboarding()) {
                Statement live(s.api,s.db,"SELECT incarnation,retired FROM character_grants WHERE player=?1 ORDER BY incarnation DESC LIMIT 1");
                live.Blob(1,request.player);
                if(!live.Next()||live.Number(0)!=mutation->expectedIncarnation||live.Number(1)!=0)return {ResultCode::Conflict,{}};
            }
            if (actorRevision != mutation->expectedActorRevision || worldRevision != mutation->expectedWorldRevision)
                return {ResultCode::Conflict,{}};
            ++actorRevision; ++worldRevision;
            Statement update(s.api,s.db,"UPDATE actors SET revision=?1,state=?2 WHERE player=?3");
            update.Integer(1,actorRevision); update.Blob(2,mutation->privateState); update.Blob(3,request.player); update.Run();
            Statement advance(s.api,s.db,"UPDATE metadata SET world_revision=?1 WHERE singleton=1");
            advance.Integer(1,worldRevision); advance.Run();
        }
        Statement save(s.api,s.db,"INSERT INTO receipts(session,player,request_id,fingerprint,actor_revision,world_revision,receipt) VALUES(?1,?2,?3,?4,?5,?6,?7)");
        save.Blob(1,request.session); save.Blob(2,request.player); save.Integer(3,request.id);
        save.Blob(4,request.fingerprint); save.Integer(5,actorRevision); save.Integer(6,worldRevision); save.Blob(7,receipt); save.Run();
        transaction.Commit();
        return {ResultCode::Committed,Receipt{actorRevision,worldRevision,std::string(receipt)}};
    } catch (const DbError& error) { return {ErrorCode(error.code),{}}; }
}
ResultCode ReceiptStore::AdvanceWorld(std::uint64_t expectedRevision, std::uint64_t newRevision) {
    if (expectedRevision >= MaxExactId) return ResultCode::InvalidInput;
    if (newRevision == 0) newRevision = expectedRevision+1;
    if (newRevision <= expectedRevision || newRevision > MaxExactId) return ResultCode::InvalidInput;
    auto& s = *impl_;
    try {
        Transaction transaction(s.api,s.db);
        const auto [session,world] = s.Meta();
        if (!ValidKey(session)) return ResultCode::WrongSession;
        // A configured world must settle its price marker and boundary
        // reference atomically through RecordSettledMarket, never bypass it
        // through the transport prototype's old generic calendar marker.
        if(s.Onboarding())return ResultCode::Conflict;
        if (world != expectedRevision) return ResultCode::Conflict;
        Statement update(s.api,s.db,"UPDATE metadata SET world_revision=?1 WHERE singleton=1");
        update.Integer(1,newRevision); update.Run(); transaction.Commit(); return ResultCode::Committed;
    } catch (const DbError& error) { return ErrorCode(error.code); }
}
ResultCode ReceiptStore::ConfigureOnboarding(const Key& session,const onboarding::Config& config) {
    auto policy=onboarding::Configure(config);
    if(!ValidKey(session)||!policy)return ResultCode::InvalidInput;
    auto& s=*impl_;
    try {
        Transaction transaction(s.api,s.db);
        const auto [current,world]=s.Meta();if(current!=session)return ResultCode::WrongSession;
        if(auto previous=s.Onboarding())return previous->config==config?ResultCode::Duplicate:ResultCode::Conflict;
        if(world!=0||Scalar(s.api,s.db,"SELECT count(*) FROM seed_cohorts")!=0)return ResultCode::Conflict;
        Statement actors(s.api,s.db,"SELECT revision,state FROM actors");
        while(actors.Next())if(actors.Number(0)!=0||actors.Bytes(1,MaxPrivateStateBytes)!="{\"state\":\"uninitialized\"}")return ResultCode::Conflict;
        s.WritePolicy(*policy);transaction.Commit();return ResultCode::Committed;
    }catch(const DbError& error){return ErrorCode(error.code);}
}
std::optional<onboarding::Policy> ReceiptStore::ReadOnboarding(){return impl_->Onboarding();}
std::optional<CharacterState> ReceiptStore::ReadCharacter(const Key& player) {
    if(!ValidKey(player))return {};
    auto& s=*impl_;Statement query(s.api,s.db,"SELECT incarnation,cash,retired FROM character_grants WHERE player=?1 ORDER BY incarnation DESC LIMIT 1");
    query.Blob(1,player);if(!query.Next())return {};
    return CharacterState{query.Number(0),query.Number(1),query.Number(2)!=0};
}
std::optional<std::string> ReceiptStore::ReadCharacterSelection(const Key& player,std::uint64_t incarnation){
    if(!ValidKey(player)||!incarnation||incarnation>MaxExactId)return {};auto& s=*impl_;
    try{Statement q(s.api,s.db,"SELECT payload,fingerprint FROM character_selections WHERE player=?1 AND incarnation=?2");q.Blob(1,player);q.Integer(2,incarnation);if(!q.Next())return {};
        auto payload=q.Bytes(0,2048);auto fingerprint=q.Bytes(1,32);auto expected=HashBytes(payload);
        if(fingerprint.size()!=expected.size()||std::memcmp(fingerprint.data(),expected.data(),expected.size()))return {};return payload;
    }catch(...){return {};}
}
std::optional<ActorState> ReceiptStore::ReadRetirement(const Key& player,std::uint64_t incarnation) {
    if(!ValidKey(player)||incarnation==0||incarnation>MaxExactId)return {};
    auto& s=*impl_;Statement query(s.api,s.db,"SELECT actor_revision,state FROM character_retirements WHERE player=?1 AND incarnation=?2");
    query.Blob(1,player);query.Integer(2,incarnation);if(!query.Next())return {};
    return ActorState{query.Number(0),query.Bytes(1,MaxPrivateStateBytes)};
}
ResultCode ReceiptStore::RecordSettledMarket(const Key& session,std::uint64_t expected,const onboarding::Market& market) {
    if(!ValidKey(session)||expected>MaxExactId||market.revision>MaxExactId)return ResultCode::InvalidInput;
    auto& s=*impl_;
    try {
        Transaction transaction(s.api,s.db);const auto [current,world]=s.Meta();
        if(current!=session)return ResultCode::WrongSession;
        if(Scalar(s.api,s.db,"SELECT count(*) FROM trade_world"))return ResultCode::Conflict;
        if(world!=expected)return ResultCode::Conflict;
        auto policy=s.Onboarding();if(!policy)return ResultCode::Missing;
        const auto observed=onboarding::Observe(*policy,market);
        if(observed==onboarding::Code::Duplicate)return ResultCode::Duplicate;
        if(observed!=onboarding::Code::Accepted)return ResultCode::InvalidInput;
        const bool initial=world==0&&market.revision==0&&market.date==policy->config.start;
        if(!initial&&market.revision<=world)return ResultCode::Conflict;
        s.WritePolicy(*policy);
        Statement advance(s.api,s.db,"UPDATE metadata SET world_revision=?1 WHERE singleton=1");
        advance.Integer(1,market.revision);advance.Run();transaction.Commit();return ResultCode::Committed;
    }catch(const DbError& error){return ErrorCode(error.code);}
}
Result ReceiptStore::InitializeCharacter(const CharacterRequest& character,
    const std::function<std::string(std::uint64_t)>& factory) {
    if(!ValidKey(character.session)||!ValidKey(character.player)||!ValidKey(character.world)
        ||character.id==0||character.id>MaxExactId||character.previousIncarnation>=MaxExactId
        ||character.expectedActorRevision>=MaxExactId||character.canonicalSelection.size()>2048||!factory)return {ResultCode::InvalidInput,{}};
    // Hash the semantic request internally. Retry cannot change the world,
    // replacement ordinal or selection while reusing a request identifier.
    std::string framed="STONKS-CHARACTER-GRANT-v1";
    framed.append(reinterpret_cast<const char*>(character.world.data()),16);
    for(auto n:{character.previousIncarnation,character.expectedActorRevision})
        for(unsigned shift=0;shift<64;shift+=8)framed+=static_cast<char>((n>>shift)&255);
    framed.append(reinterpret_cast<const char*>(character.selectionFingerprint.data()),32);
    Request request{character.session,character.player,character.id,HashBytes(framed)};
    auto& s=*impl_;
    try {
        Transaction transaction(s.api,s.db);const auto [session,world]=s.Meta();
        if(session!=request.session)return {ResultCode::WrongSession,{}};
        if(!character.canonicalSelection.empty()&&HashBytes(character.canonicalSelection)!=character.selectionFingerprint)return {ResultCode::InvalidInput,{}};
        const auto old=s.Find(request);if(old.code!=ResultCode::Missing){
            if(old.code==ResultCode::Duplicate&&!character.canonicalSelection.empty()){
                auto selection=ReadCharacterSelection(character.player,character.previousIncarnation+1);
                if(!selection||*selection!=character.canonicalSelection)return {ResultCode::Conflict,{}};
            }return old;
        }
        auto policy=s.Onboarding();if(!policy)return {ResultCode::Missing,{}};
        if(policy->config.world!=character.world)return {ResultCode::Conflict,{}};
        auto actor=s.Actor(request.player);if(!actor)return {ResultCode::UnknownPlayer,{}};
        if(actor->revision!=character.expectedActorRevision||world>=MaxExactId)return {ResultCode::Conflict,{}};
        Statement previous(s.api,s.db,"SELECT incarnation,retired FROM character_grants WHERE player=?1 ORDER BY incarnation DESC LIMIT 1");
        previous.Blob(1,request.player);
        if(previous.Next()) {
            if(character.previousIncarnation==0||previous.Number(0)!=character.previousIncarnation||previous.Number(1)!=1)return {ResultCode::Conflict,{}};
        } else if(character.previousIncarnation!=0||actor->revision!=0||actor->bytes!="{\"state\":\"uninitialized\"}")return {ResultCode::Conflict,{}};
        const auto grant=onboarding::StartingCash(*policy);
        if(grant.code!=onboarding::Code::Accepted)return {ResultCode::InvalidInput,{}};
        auto state=factory(grant.cash);
        if(state.empty()||state.size()>MaxPrivateStateBytes)return {ResultCode::InvalidInput,{}};
        const auto incarnation=character.previousIncarnation+1;
        const auto encoded=onboarding::Encode(*policy);if(!encoded)throw DbError{20};
        Statement save(s.api,s.db,"INSERT INTO character_grants(player,incarnation,cash,retired,policy) VALUES(?1,?2,?3,0,?4)");
        save.Blob(1,request.player);save.Integer(2,incarnation);save.Integer(3,grant.cash);save.Blob(4,*encoded);save.Run();
        if(!character.canonicalSelection.empty()){
            Statement selection(s.api,s.db,"INSERT INTO character_selections VALUES(?1,?2,?3,?4)");selection.Blob(1,request.player);selection.Integer(2,incarnation);
            selection.Blob(3,character.canonicalSelection);selection.Blob(4,character.selectionFingerprint);selection.Run();
        }
        auto receipt=s.CommitCharacter(request,actor->revision+1,world+1,state,
            "{\"kind\":\"character_created\",\"incarnation\":"+std::to_string(incarnation)
            +",\"cash\":"+std::to_string(grant.cash)+",\"scaled\":"+(grant.scaled?"true":"false")
            +",\"ruleRevision\":1,\"marketRevision\":"+std::to_string(policy->latest?policy->latest->revision:0)+"}");
        transaction.Commit();return {ResultCode::Committed,std::move(receipt)};
    }catch(const DbError& error){return {ErrorCode(error.code),{}};}
    catch(...){return {ResultCode::StorageFailure,{}};}
}
namespace {template<class S>bool DisposeRetiredLongBook(S&,const Key&,std::uint64_t);}
Result ReceiptStore::RetireCharacter(const Request& request,std::uint64_t incarnation,
    std::uint64_t expectedActorRevision,std::string_view disposedState) {
    if(!ValidRequest(request)||incarnation==0||incarnation>MaxExactId||expectedActorRevision>=MaxExactId
        ||disposedState.empty()||disposedState.size()>MaxPrivateStateBytes)return {ResultCode::InvalidInput,{}};
    auto& s=*impl_;
    try {
        Transaction transaction(s.api,s.db);const auto [session,world]=s.Meta();
        if(session!=request.session)return {ResultCode::WrongSession,{}};
        auto old=s.Find(request);if(old.code!=ResultCode::Missing)return old;
        auto actor=s.Actor(request.player);if(!actor)return {ResultCode::UnknownPlayer,{}};
        if(actor->revision!=expectedActorRevision||world>=MaxExactId)return {ResultCode::Conflict,{}};
        Statement prior(s.api,s.db,"SELECT incarnation,retired FROM character_grants WHERE player=?1 ORDER BY incarnation DESC LIMIT 1");
        prior.Blob(1,request.player);
        if(!prior.Next()||prior.Number(0)!=incarnation||prior.Number(1)!=0)return {ResultCode::Conflict,{}};
        if(!DisposeRetiredLongBook(s,request.player,incarnation))return {ResultCode::Conflict,{}};
        Statement estate(s.api,s.db,"INSERT INTO character_retirements(player,incarnation,actor_revision,world_revision,state,fingerprint) VALUES(?1,?2,?3,?4,?5,?6)");
        estate.Blob(1,request.player);estate.Integer(2,incarnation);estate.Integer(3,actor->revision+1);estate.Integer(4,world+1);estate.Blob(5,disposedState);estate.Blob(6,request.fingerprint);estate.Run();
        Statement retire(s.api,s.db,"UPDATE character_grants SET retired=1 WHERE player=?1 AND incarnation=?2");
        retire.Blob(1,request.player);retire.Integer(2,incarnation);retire.Run();
        auto receipt=s.CommitCharacter(request,actor->revision+1,world+1,disposedState,
            "{\"kind\":\"character_retired\",\"incarnation\":"+std::to_string(incarnation)+"}");
        transaction.Commit();return {ResultCode::Committed,std::move(receipt)};
    }catch(const DbError& error){return {ErrorCode(error.code),{}};}
}
namespace {
std::uint64_t TradeNumber(Statement& query,int column){if(query.api.columnType(query.value,column)!=1)throw DbError{20};return query.Number(column);}
template<std::size_t N>std::array<unsigned char,N> TradeId(Statement& query,int column){const auto bytes=query.Bytes(column,N);if(bytes.size()!=N)throw DbError{20};
    std::array<unsigned char,N> value{};std::memcpy(value.data(),bytes.data(),N);return value;}
struct TradingWorld {Key session,world;std::uint64_t market=0;};
template<class S>std::optional<TradingWorld> Trading(S& s){Statement q(s.api,s.db,"SELECT session,world,market_revision FROM trade_world WHERE singleton=1");
    if(!q.Next())return {};return TradingWorld{TradeId<16>(q,0),TradeId<16>(q,1),TradeNumber(q,2)};}
template<class S>bool TradingContext(S& s,const trade::Context& c){const auto world=Trading(s);return world&&world->session==c.session&&world->world==c.world&&s.Meta().first==c.session;}
template<class S>std::optional<CharacterState> TradeCharacter(S& s,const Key& player){Statement q(s.api,s.db,"SELECT incarnation,cash,retired FROM character_grants WHERE player=?1 ORDER BY incarnation DESC LIMIT 1");
    q.Blob(1,player);if(!q.Next())return {};return CharacterState{TradeNumber(q,0),TradeNumber(q,1),TradeNumber(q,2)!=0};}
template<class S>std::optional<trade::Capability> TradeCapability(S& s,const Key& player,std::uint64_t incarnation){
    Statement q(s.api,s.db,"SELECT source_receipt,source_fingerprint,enabled FROM trade_capabilities WHERE player=?1 AND incarnation=?2");q.Blob(1,player);q.Integer(2,incarnation);
    if(!q.Next())return {};return trade::Capability{incarnation,TradeId<16>(q,0),TradeId<32>(q,1),TradeNumber(q,2)==1};}
template<class S>std::vector<trade::Position> TradeBook(S& s,const Key& player){Statement q(s.api,s.db,"SELECT issuer,quantity,cost_basis FROM trade_positions WHERE player=?1 ORDER BY issuer");q.Blob(1,player);
    std::vector<trade::Position> positions;while(q.Next()){if(positions.size()>=trade::MaxPositions)throw DbError{20};positions.push_back({TradeId<16>(q,0),TradeNumber(q,1),TradeNumber(q,2)});}return positions;}
template<class S>std::optional<trade::IssuerState> TradeIssuer(S& s,const Key& id){Statement q(s.api,s.db,"SELECT revision,issued,outside_owned,available,active,ordinary_long_limit FROM trade_issuers WHERE issuer=?1");q.Blob(1,id);
    if(!q.Next())return {};trade::IssuerState issuer;issuer.id=id;issuer.revision=TradeNumber(q,0);issuer.issued=TradeNumber(q,1);issuer.outsideOwned=TradeNumber(q,2);issuer.available=TradeNumber(q,3);issuer.active=TradeNumber(q,4)==1;
    issuer.ordinaryLongLimit=TradeNumber(q,5);
    if(!issuer.revision||issuer.ordinaryLongLimit>trade::Max||issuer.outsideOwned>issuer.issued||issuer.available>issuer.issued-issuer.outsideOwned)throw DbError{20};return issuer;}
template<class S>std::uint64_t SharesHeld(S& s,const Key& issuer){Statement q(s.api,s.db,"SELECT coalesce(sum(quantity),0) FROM trade_positions WHERE issuer=?1");q.Blob(1,issuer);if(!q.Next())throw DbError{20};return TradeNumber(q,0);}
template<class S>bool Conserved(S& s,const trade::IssuerState& issuer){const auto held=SharesHeld(s,issuer.id);return held<=issuer.issued-issuer.outsideOwned&&issuer.available==issuer.issued-issuer.outsideOwned-held;}

template<class S>bool DisposeRetiredLongBook(S& s,const Key& player,std::uint64_t incarnation){
    const auto book=TradeBook(s,player);const auto capability=TradeCapability(s,player,incarnation);
    if(!capability)return book.empty();
    const auto actor=s.Actor(player);const auto state=actor?trade::Decode(actor->bytes):std::nullopt;
    const auto world=Trading(s);
    if(!world||world->session!=s.Meta().first||!state||state->incarnation!=incarnation||state->positions!=book)return false;
    for(const auto& p:book){const auto issuer=TradeIssuer(s,p.issuer);if(!issuer||!Conserved(s,*issuer)||p.quantity>issuer->issued-issuer->outsideOwned-issuer->available)return false;}
    Statement remove(s.api,s.db,"DELETE FROM trade_positions WHERE player=?1");remove.Blob(1,player);remove.Run();
    for(const auto& p:book){Statement release(s.api,s.db,"UPDATE trade_issuers SET available=available+?1 WHERE issuer=?2");release.Integer(1,p.quantity);release.Blob(2,p.issuer);release.Run();const auto issuer=TradeIssuer(s,p.issuer);if(!issuer||!Conserved(s,*issuer))throw DbError{20};}
    if(capability->regularLongTrading){Statement revoke(s.api,s.db,"UPDATE trade_capabilities SET enabled=0 WHERE player=?1 AND incarnation=?2");revoke.Blob(1,player);revoke.Integer(2,incarnation);revoke.Run();}
    return true;
}
template<class S>void AdvanceEconomicWorld(S& s,std::uint64_t world){if(world>=MaxExactId)throw DbError{20};Statement q(s.api,s.db,"UPDATE metadata SET world_revision=?1 WHERE singleton=1");q.Integer(1,world+1);q.Run();}
template<class S>Receipt TradeReceipt(S& s,const Request& request,std::uint64_t actor,std::uint64_t world,std::string bytes){
    Statement q(s.api,s.db,"INSERT INTO receipts(session,player,request_id,fingerprint,actor_revision,world_revision,receipt) VALUES(?1,?2,?3,?4,?5,?6,?7)");
    q.Blob(1,request.session);q.Blob(2,request.player);q.Integer(3,request.id);q.Blob(4,request.fingerprint);q.Integer(5,actor);q.Integer(6,world);q.Blob(7,bytes);q.Run();return {actor,world,std::move(bytes)};}
std::string RejectedTrade(std::uint64_t id,trade::Outcome outcome){return "{\"kind\":\"trade\",\"ok\":false,\"request\":"+std::to_string(id)+",\"code\":\""+trade::Name(outcome)+"\"}";}
}
ResultCode ReceiptStore::ConfigureTrading(const Key& session,const Key& world){
    if(!ValidKey(session)||!ValidKey(world))return ResultCode::InvalidInput;auto& s=*impl_;
    try{Transaction tx(s.api,s.db);if(s.Meta().first!=session)return ResultCode::WrongSession;auto policy=s.Onboarding();
        if(!policy||policy->config.world!=world||Scalar(s.api,s.db,"SELECT count(*) FROM seed_cohorts"))return ResultCode::Conflict;
        if(auto old=Trading(s))return old->session==session&&old->world==world?ResultCode::Duplicate:ResultCode::Conflict;
        Statement q(s.api,s.db,"INSERT INTO trade_world VALUES(1,?1,?2,0)");q.Blob(1,session);q.Blob(2,world);q.Run();tx.Commit();return ResultCode::Committed;
    }catch(const DbError& e){return ErrorCode(e.code);}catch(...){return ResultCode::StorageFailure;}
}
std::uint64_t ReceiptStore::TradingMarketRevision(){auto& s=*impl_;auto world=Trading(s);return world&&world->session==s.Meta().first?world->market:0;}
ResultCode ReceiptStore::PublishTradingMarket(const Key& session,const Key& world,std::uint64_t expected,const onboarding::Market& market,std::span<const trade::Issuer> input){
    if(!ValidKey(session)||!ValidKey(world)||expected>=MaxExactId||!market.revision||market.revision>MaxExactId||input.size()>trade::MaxIssuers)return ResultCode::InvalidInput;
    std::vector<trade::Issuer> issuers(input.begin(),input.end());std::sort(issuers.begin(),issuers.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    std::vector<Key> active;for(std::size_t i=0;i<issuers.size();++i){const auto& x=issuers[i];if(!ValidKey(x.id)||!x.revision||x.revision>=MaxExactId||x.issued>MaxExactId||x.ordinaryLongLimit>trade::Max||x.outsideOwned>x.issued||(x.active&&!x.issued)||(i&&issuers[i-1].id==x.id))return ResultCode::InvalidInput;if(x.active)active.push_back(x.id);}
    auto marketIds=market.companies;std::sort(marketIds.begin(),marketIds.end(),[](const auto& a,const auto& b){return a.company<b.company;});
    if(marketIds.size()!=active.size())return ResultCode::InvalidInput;for(std::size_t i=0;i<active.size();++i)if(marketIds[i].company!=active[i])return ResultCode::InvalidInput;
    auto& s=*impl_;try{Transaction tx(s.api,s.db);const auto [current,economic]=s.Meta();if(current!=session)return ResultCode::WrongSession;
        auto trading=Trading(s);auto policy=s.Onboarding();if(!trading||trading->session!=session||trading->world!=world||!policy||policy->config.world!=world)return ResultCode::Conflict;
        // Once this world has committed a financial day, a market-only path
        // cannot publish another day while skipping the actor settlements.
        if(Scalar(s.api,s.db,"SELECT count(*) FROM financial_days")&&(!policy->latest||market.date!=policy->latest->date))return ResultCode::Conflict;
        bool same=Scalar(s.api,s.db,"SELECT count(*) FROM trade_issuers WHERE active=1")==active.size();
        for(const auto& x:issuers){auto old=TradeIssuer(s,x.id);if(old&&!Conserved(s,*old))return ResultCode::StorageFailure;
            if(!old||static_cast<const trade::Issuer&>(*old)!=x)same=false;if(old&&(x.revision<old->revision||(x.ordinaryLongLimit!=old->ordinaryLongLimit&&x.revision==old->revision)))return ResultCode::Conflict;
            const auto held=SharesHeld(s,x.id);if(held>x.issued-x.outsideOwned)return ResultCode::Conflict;}
        const auto observation=onboarding::Observe(*policy,market);
        if(observation==onboarding::Code::Duplicate)return same&&trading->market==market.revision?ResultCode::Duplicate:ResultCode::Conflict;
        if(observation!=onboarding::Code::Accepted)return ResultCode::InvalidInput;
        if(economic!=expected||market.revision<=trading->market)return ResultCode::Conflict;
        if(Scalar(s.api,s.db,"SELECT count(*) FROM trade_issuers")+issuers.size()>1024)return ResultCode::Capacity;
        Exec(s.api,s.db,"UPDATE trade_issuers SET active=0");
        for(const auto& x:issuers){Statement q(s.api,s.db,"INSERT INTO trade_issuers VALUES(?1,?2,?3,?4,?5,?6,?7) ON CONFLICT(issuer) DO UPDATE SET revision=excluded.revision,issued=excluded.issued,outside_owned=excluded.outside_owned,available=excluded.available,active=excluded.active,ordinary_long_limit=excluded.ordinary_long_limit");
            q.Blob(1,x.id);q.Integer(2,x.revision);q.Integer(3,x.issued);q.Integer(4,x.outsideOwned);q.Integer(5,x.issued-x.outsideOwned-SharesHeld(s,x.id));q.Integer(6,x.active?1:0);q.Integer(7,x.ordinaryLongLimit);q.Run();}
        s.WritePolicy(*policy);Statement q(s.api,s.db,"UPDATE trade_world SET market_revision=?1 WHERE singleton=1");q.Integer(1,market.revision);q.Run();AdvanceEconomicWorld(s,economic);tx.Commit();return ResultCode::Committed;
    }catch(const DbError& e){return ErrorCode(e.code);}catch(...){return ResultCode::StorageFailure;}
}
ResultCode ReceiptStore::RefreshTradingMarket(const Key& session,const Key& world,std::uint64_t expected,const onboarding::Market& market,std::span<const trade::Issuer> input){
    if(!ValidKey(session)||!ValidKey(world)||expected>=MaxExactId||!market.revision||market.revision>MaxExactId
        ||!onboarding::ValidDate(market.date)||input.empty()||input.size()>trade::MaxIssuers
        ||market.companies.empty()||market.companies.size()>trade::MaxIssuers)return ResultCode::InvalidInput;
    std::vector<trade::Issuer> issuers(input.begin(),input.end());std::sort(issuers.begin(),issuers.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    std::vector<Key> active;for(std::size_t i=0;i<issuers.size();++i){const auto& x=issuers[i];
        if(!ValidKey(x.id)||!x.revision||x.revision>=MaxExactId||x.issued>MaxExactId||x.ordinaryLongLimit>trade::Max||x.outsideOwned>x.issued
            ||(x.active&&!x.issued)||(i&&issuers[i-1].id==x.id))return ResultCode::InvalidInput;if(x.active)active.push_back(x.id);}
    auto prices=market.companies;std::sort(prices.begin(),prices.end(),[](const auto& a,const auto& b){return a.company<b.company;});
    if(prices.size()!=active.size())return ResultCode::InvalidInput;
    for(std::size_t i=0;i<prices.size();++i)if(prices[i].company!=active[i]||!std::isfinite(prices[i].unitPrice)
        ||prices[i].unitPrice<=0||prices[i].unitPrice>static_cast<double>(MaxExactId))return ResultCode::InvalidInput;
    auto& s=*impl_;try{Transaction tx(s.api,s.db);const auto [current,economic]=s.Meta();if(current!=session)return ResultCode::WrongSession;
        const auto trading=Trading(s);const auto policy=s.Onboarding();
        if(!trading||trading->session!=session||trading->world!=world||!policy||policy->config.world!=world
            ||!policy->latest||market.date!=policy->latest->date||economic!=expected||market.revision<=trading->market)return ResultCode::Conflict;
        for(const auto& x:issuers){const auto old=TradeIssuer(s,x.id);if(old&&!Conserved(s,*old))return ResultCode::StorageFailure;
            if(old&&(x.revision<old->revision||(x.ordinaryLongLimit!=old->ordinaryLongLimit&&x.revision==old->revision)))return ResultCode::Conflict;
            if(SharesHeld(s,x.id)>x.issued-x.outsideOwned)return ResultCode::Conflict;}
        if(Scalar(s.api,s.db,"SELECT count(*) FROM trade_issuers")+issuers.size()>1024)return ResultCode::Capacity;
        Exec(s.api,s.db,"UPDATE trade_issuers SET active=0");
        for(const auto& x:issuers){Statement q(s.api,s.db,"INSERT INTO trade_issuers VALUES(?1,?2,?3,?4,?5,?6,?7) ON CONFLICT(issuer) DO UPDATE SET revision=excluded.revision,issued=excluded.issued,outside_owned=excluded.outside_owned,available=excluded.available,active=excluded.active,ordinary_long_limit=excluded.ordinary_long_limit");
            q.Blob(1,x.id);q.Integer(2,x.revision);q.Integer(3,x.issued);q.Integer(4,x.outsideOwned);q.Integer(5,x.issued-x.outsideOwned-SharesHeld(s,x.id));q.Integer(6,x.active?1:0);q.Integer(7,x.ordinaryLongLimit);q.Run();}
        // Intentionally no WritePolicy/Observe: live quotes never replace the
        // actual daily/month-boundary snapshots used to grant new characters.
        Statement q(s.api,s.db,"UPDATE trade_world SET market_revision=?1 WHERE singleton=1");q.Integer(1,market.revision);q.Run();
        AdvanceEconomicWorld(s,economic);tx.Commit();return ResultCode::Committed;
    }catch(const DbError& e){return ErrorCode(e.code);}catch(...){return ResultCode::StorageFailure;}
}
ResultCode ReceiptStore::EnableFinancialTrading(const trade::Authorization& a){
    if(!trade::ValidContext(a.context)||!a.incarnation||a.incarnation>MaxExactId||a.actorRevision>=MaxExactId||a.worldRevision>=MaxExactId||!ValidKey(a.sourceReceipt)
        ||!std::any_of(a.sourceFingerprint.begin(),a.sourceFingerprint.end(),[](auto b){return b!=0;})||!a.ordinaryLongOnly||!a.sourceFinancialsVerified||!a.soleFinancialAuthority||!a.nativeActionsIntercepted)return ResultCode::InvalidInput;
    auto& s=*impl_;try{Transaction tx(s.api,s.db);if(s.Meta().first!=a.context.session)return ResultCode::WrongSession;if(!TradingContext(s,a.context))return ResultCode::Conflict;
        auto grant=TradeCharacter(s,a.context.player);if(!grant||grant->retired||grant->incarnation!=a.incarnation)return ResultCode::Conflict;
        if(auto old=TradeCapability(s,a.context.player,a.incarnation))return old->regularLongTrading&&old->sourceReceipt==a.sourceReceipt&&old->sourceFingerprint==a.sourceFingerprint?ResultCode::Duplicate:ResultCode::Conflict;
        auto actor=s.Actor(a.context.player);if(!actor)return ResultCode::UnknownPlayer;const auto economic=s.Meta().second;
        auto state=trade::Decode(actor->bytes);if(!state||state->incarnation!=a.incarnation||state->cash!=grant->openingCash||state->debt!=0)return ResultCode::InvalidInput;
        if(actor->revision!=a.actorRevision||economic!=a.worldRevision||!TradeBook(s,a.context.player).empty())return ResultCode::Conflict;
        for(const auto& p:state->positions){auto issuer=TradeIssuer(s,p.issuer);if(!issuer||!issuer->active||!Conserved(s,*issuer)||p.quantity>issuer->available)return ResultCode::Conflict;}
        for(const auto& p:state->positions){Statement q(s.api,s.db,"INSERT INTO trade_positions VALUES(?1,?2,?3,?4)");q.Blob(1,a.context.player);q.Blob(2,p.issuer);q.Integer(3,p.quantity);q.Integer(4,p.costBasis);q.Run();
            Statement reserve(s.api,s.db,"UPDATE trade_issuers SET available=available-?1 WHERE issuer=?2");reserve.Integer(1,p.quantity);reserve.Blob(2,p.issuer);reserve.Run();}
        Statement q(s.api,s.db,"INSERT INTO trade_capabilities VALUES(?1,?2,?3,?4,?5,1)");q.Blob(1,a.context.player);q.Integer(2,a.incarnation);q.Blob(3,a.sourceReceipt);q.Blob(4,a.sourceFingerprint);q.Integer(5,a.actorRevision);q.Run();
        AdvanceEconomicWorld(s,economic);tx.Commit();return ResultCode::Committed;
    }catch(const DbError& e){return ErrorCode(e.code);}catch(...){return ResultCode::StorageFailure;}
}
ResultCode ReceiptStore::DisableFinancialTrading(const Key& player){
    if(!ValidKey(player))return ResultCode::InvalidInput;auto& s=*impl_;try{Transaction tx(s.api,s.db);auto world=Trading(s);if(!world||world->session!=s.Meta().first)return ResultCode::WrongSession;
        auto grant=TradeCharacter(s,player);if(!grant)return ResultCode::UnknownPlayer;auto cap=TradeCapability(s,player,grant->incarnation);if(!cap)return ResultCode::Missing;if(!cap->regularLongTrading)return ResultCode::Duplicate;
        Statement q(s.api,s.db,"UPDATE trade_capabilities SET enabled=0 WHERE player=?1 AND incarnation=?2");q.Blob(1,player);q.Integer(2,grant->incarnation);q.Run();AdvanceEconomicWorld(s,s.Meta().second);tx.Commit();return ResultCode::Committed;
    }catch(const DbError& e){return ErrorCode(e.code);}catch(...){return ResultCode::StorageFailure;}
}
std::optional<trade::Capability> ReceiptStore::ReadFinancialCapability(const Key& player){
    if(!ValidKey(player))return {};auto& s=*impl_;try{auto world=Trading(s);if(!world||world->session!=s.Meta().first)return {};auto grant=TradeCharacter(s,player);if(!grant||grant->retired)return {};
        auto cap=TradeCapability(s,player,grant->incarnation);auto actor=s.Actor(player);if(!cap||!actor)return {};auto state=trade::Decode(actor->bytes);
        if(!state||state->incarnation!=grant->incarnation||state->positions!=TradeBook(s,player))return {};return cap;
    }catch(...){return {};}
}
std::optional<trade::IssuerState> ReceiptStore::ReadIssuer(const Key& issuer){
    if(!ValidKey(issuer))return {};auto& s=*impl_;try{auto world=Trading(s);if(!world||world->session!=s.Meta().first)return {};auto result=TradeIssuer(s,issuer);if(!result||!Conserved(s,*result))return {};return result;}catch(...){return {};}
}
ResultCode ReceiptStore::PublishTradeQuote(const trade::Quote& quote,std::uint64_t now){
    const auto bytes=trade::EncodeQuote(quote);if(!bytes||now>MaxExactId||now<quote.issuedAtMs||now>quote.expiresAtMs)return ResultCode::InvalidInput;auto& s=*impl_;
    try{Transaction tx(s.api,s.db);if(s.Meta().first!=quote.context.session)return ResultCode::WrongSession;if(!TradingContext(s,quote.context))return ResultCode::Conflict;
        Statement previous(s.api,s.db,"SELECT payload FROM trade_quotes WHERE id=?1");previous.Blob(1,quote.id);if(previous.Next())return previous.Bytes(0,197)==*bytes?ResultCode::Duplicate:ResultCode::Conflict;
        auto grant=TradeCharacter(s,quote.context.player);auto cap=TradeCapability(s,quote.context.player,quote.incarnation);auto actor=s.Actor(quote.context.player);auto issuer=TradeIssuer(s,quote.issuer);const auto world=Trading(s);
        if(!grant||grant->retired||grant->incarnation!=quote.incarnation||!cap||!cap->regularLongTrading||!actor||!issuer||!issuer->active||!Conserved(s,*issuer))return ResultCode::Conflict;
        auto state=trade::Decode(actor->bytes);if(!state||state->incarnation!=quote.incarnation||state->positions!=TradeBook(s,quote.context.player))return ResultCode::Conflict;
        if(actor->revision!=quote.actorRevision||s.Meta().second!=quote.worldRevision||!world||world->market!=quote.marketRevision||issuer->revision!=quote.issuerRevision)return ResultCode::Conflict;
        Statement prune(s.api,s.db,"DELETE FROM trade_quotes WHERE expires<?1");prune.Integer(1,now);prune.Run();if(Scalar(s.api,s.db,"SELECT count(*) FROM trade_quotes")>=4096)return ResultCode::Capacity;
        Statement q(s.api,s.db,"INSERT INTO trade_quotes VALUES(?1,?2,?3,0)");q.Blob(1,quote.id);q.Blob(2,*bytes);q.Integer(3,quote.expiresAtMs);q.Run();tx.Commit();return ResultCode::Committed;
    }catch(const DbError& e){return ErrorCode(e.code);}catch(...){return ResultCode::StorageFailure;}
}
Result ReceiptStore::ExecuteTrade(const trade::Context& context,const trade::Intent& intent,std::uint64_t now){
    if(!trade::ValidContext(context)||!trade::ValidIntent(intent)||now>MaxExactId)return {ResultCode::InvalidInput,{}};auto& s=*impl_;
    try{Request request{context.session,context.player,intent.requestId,HashBytes(trade::RequestFrame(context,intent))};Transaction tx(s.api,s.db);
        const auto [session,economic]=s.Meta();if(session!=context.session)return {ResultCode::WrongSession,{}};auto duplicate=s.Find(request);if(duplicate.code!=ResultCode::Missing)return duplicate;
        auto actor=s.Actor(context.player);if(!actor)return {ResultCode::UnknownPlayer,{}};
        auto reject=[&](trade::Outcome outcome){auto receipt=TradeReceipt(s,request,actor->revision,economic,RejectedTrade(intent.requestId,outcome));tx.Commit();return Result{ResultCode::Committed,std::move(receipt)};};
        if(!TradingContext(s,context))return reject(trade::Outcome::FinancialDisabled);auto grant=TradeCharacter(s,context.player);
        if(!grant||grant->retired||grant->incarnation!=intent.incarnation)return reject(trade::Outcome::RetiredCharacter);
        auto cap=TradeCapability(s,context.player,intent.incarnation);if(!cap||!cap->regularLongTrading)return reject(trade::Outcome::FinancialDisabled);
        if(actor->revision!=intent.actorRevision)return reject(trade::Outcome::StaleActor);if(economic!=intent.worldRevision)return reject(trade::Outcome::StaleWorld);
        auto market=Trading(s);if(!market||market->market!=intent.marketRevision)return reject(trade::Outcome::StaleWorld);
        auto state=trade::Decode(actor->bytes);if(!state||state->incarnation!=intent.incarnation||state->positions!=TradeBook(s,context.player))return reject(trade::Outcome::InvalidState);
        auto issuer=TradeIssuer(s,intent.issuer);if(!issuer||!issuer->active)return reject(trade::Outcome::IssuerUnavailable);if(!Conserved(s,*issuer))return reject(trade::Outcome::InvalidState);
        if(issuer->revision!=intent.issuerRevision)return reject(trade::Outcome::StaleIssuer);
        Statement quoteRow(s.api,s.db,"SELECT payload,consumed FROM trade_quotes WHERE id=?1");quoteRow.Blob(1,intent.quote);if(!quoteRow.Next())return reject(trade::Outcome::QuoteMissing);
        auto quote=trade::DecodeQuote(quoteRow.Bytes(0,197));if(!quote)return reject(trade::Outcome::InvalidState);const bool consumed=TradeNumber(quoteRow,1)!=0;
        if(quote->context!=context||quote->issuer!=intent.issuer||quote->id!=intent.quote||quote->incarnation!=intent.incarnation||quote->actorRevision!=intent.actorRevision
            ||quote->worldRevision!=intent.worldRevision||quote->marketRevision!=intent.marketRevision||quote->issuerRevision!=intent.issuerRevision||quote->quantity!=intent.quantity||quote->side!=intent.side)return reject(trade::Outcome::QuoteMismatch);
        if(consumed)return reject(trade::Outcome::QuoteConsumed);if(now<quote->issuedAtMs||now>quote->expiresAtMs)return reject(trade::Outcome::QuoteExpired);
        auto mutation=trade::Apply(*state,*issuer,*quote);if(mutation.outcome!=trade::Outcome::Accepted)return reject(mutation.outcome);auto encoded=trade::Encode(mutation.state);if(!encoded)return reject(trade::Outcome::InvalidState);
        const auto nextActor=actor->revision+1,nextWorld=economic+1;
        Statement update(s.api,s.db,"UPDATE actors SET revision=?1,state=?2 WHERE player=?3");update.Integer(1,nextActor);update.Blob(2,*encoded);update.Blob(3,context.player);update.Run();
        auto held=std::find_if(mutation.state.positions.begin(),mutation.state.positions.end(),[&](const auto& p){return p.issuer==intent.issuer;});
        if(held==mutation.state.positions.end()){Statement remove(s.api,s.db,"DELETE FROM trade_positions WHERE player=?1 AND issuer=?2");remove.Blob(1,context.player);remove.Blob(2,intent.issuer);remove.Run();}
        else{Statement position(s.api,s.db,"INSERT INTO trade_positions VALUES(?1,?2,?3,?4) ON CONFLICT(player,issuer) DO UPDATE SET quantity=excluded.quantity,cost_basis=excluded.cost_basis");position.Blob(1,context.player);position.Blob(2,held->issuer);position.Integer(3,held->quantity);position.Integer(4,held->costBasis);position.Run();}
        Statement supply(s.api,s.db,"UPDATE trade_issuers SET available=?1 WHERE issuer=?2");supply.Integer(1,mutation.available);supply.Blob(2,intent.issuer);supply.Run();
        Statement consume(s.api,s.db,"UPDATE trade_quotes SET consumed=1 WHERE id=?1");consume.Blob(1,intent.quote);consume.Run();AdvanceEconomicWorld(s,economic);
        auto after=TradeIssuer(s,intent.issuer);if(!after||!Conserved(s,*after))throw DbError{20};
        const auto quantity=held==mutation.state.positions.end()?0:held->quantity,basis=held==mutation.state.positions.end()?0:held->costBasis;
        const auto response="{\"kind\":\"trade\",\"ok\":true,\"code\":\"Accepted\",\"request\":"+std::to_string(intent.requestId)
            +",\"actorRevision\":"+std::to_string(nextActor)+",\"worldRevision\":"+std::to_string(nextWorld)+",\"marketRevision\":"+std::to_string(intent.marketRevision)
            +",\"cash\":"+std::to_string(mutation.state.cash)+",\"quantity\":"+std::to_string(quantity)+",\"costBasis\":"+std::to_string(basis)+",\"gross\":"+std::to_string(quote->gross)+",\"fee\":"+std::to_string(quote->fee)+"}";
        auto receipt=TradeReceipt(s,request,nextActor,nextWorld,response);tx.Commit();return {ResultCode::Committed,std::move(receipt)};
    }catch(const DbError& e){return {ErrorCode(e.code),{}};}catch(...){return {ResultCode::StorageFailure,{}};}
}
#include "financial-day-store.inc"
Digest Fingerprint(std::string_view requestBytes) {
    if(requestBytes.size()>4096)throw std::runtime_error("Request fingerprint input too large");
    return HashBytes(requestBytes);
}
const char* ResultName(ResultCode result) noexcept {
    switch (result) {
    case ResultCode::Committed: return "Committed"; case ResultCode::Duplicate: return "Duplicate";
    case ResultCode::Missing: return "Missing"; case ResultCode::Conflict: return "Conflict";
    case ResultCode::WrongSession: return "WrongSession"; case ResultCode::UnknownPlayer: return "UnknownPlayer";
    case ResultCode::Capacity: return "Capacity"; case ResultCode::InvalidInput: return "InvalidInput";
    case ResultCode::Busy: return "Busy"; default: return "StorageFailure";
    }
}
}
