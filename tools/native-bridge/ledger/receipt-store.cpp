#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include "receipt-store.hpp"
#include <algorithm>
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
                    "CREATE TABLE seed_cohorts(seed BLOB PRIMARY KEY NOT NULL CHECK(length(seed)=16),session BLOB UNIQUE NOT NULL REFERENCES sessions(id) CHECK(length(session)=16),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32),actor_count INTEGER NOT NULL CHECK(actor_count BETWEEN 1 AND 8)) WITHOUT ROWID;"
                    "CREATE TABLE seed_members(seed BLOB NOT NULL REFERENCES seed_cohorts(seed),player BLOB UNIQUE NOT NULL REFERENCES actors(player),opening_state BLOB NOT NULL CHECK(length(opening_state) BETWEEN 1 AND 65516),PRIMARY KEY(seed,player)) WITHOUT ROWID;"
                    "CREATE TRIGGER seed_cohorts_no_update BEFORE UPDATE ON seed_cohorts BEGIN SELECT RAISE(ABORT,'Immutable seed cohort'); END;"
                    "CREATE TRIGGER seed_cohorts_no_delete BEFORE DELETE ON seed_cohorts BEGIN SELECT RAISE(ABORT,'Immutable seed cohort'); END;"
                    "CREATE TRIGGER seed_members_no_update BEFORE UPDATE ON seed_members BEGIN SELECT RAISE(ABORT,'Immutable seed opening'); END;"
                    "CREATE TRIGGER seed_members_no_delete BEFORE DELETE ON seed_members BEGIN SELECT RAISE(ABORT,'Immutable seed opening'); END;"
                    "PRAGMA application_id=0x53544D50; PRAGMA user_version=2;");
                creation.Commit();
            } else if (app != ApplicationId || schema != 2) {
                throw std::runtime_error("Unsupported action-store schema");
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
        if (s.Actor(player)) return ResultCode::Conflict;
        Statement count(s.api,s.db,"SELECT count(*) FROM actors");
        if (!count.Next()) throw DbError{20};
        if (count.Number(0) >= 8) return ResultCode::Capacity;
        Statement insert(s.api,s.db,"INSERT INTO actors(player,revision,state) VALUES(?1,0,?2)");
        insert.Blob(1,player); insert.Blob(2,openingState); insert.Run();
        transaction.Commit(); return ResultCode::Committed;
    } catch (const DbError& error) { return ErrorCode(error.code); }
}
ResultCode ReceiptStore::InitializeSeed(const Key& session,const Key& seed,std::span<const OpeningActor> opening){
    if(!ValidKey(session)||!ValidKey(seed)||opening.empty())return ResultCode::InvalidInput;
    if(opening.size()>8)return ResultCode::Capacity;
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
        if(world!=0||Scalar(s.api,s.db,"SELECT count(*) FROM seed_cohorts")!=0)return ResultCode::Conflict;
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
        if (world != expectedRevision) return ResultCode::Conflict;
        Statement update(s.api,s.db,"UPDATE metadata SET world_revision=?1 WHERE singleton=1");
        update.Integer(1,newRevision); update.Run(); transaction.Commit(); return ResultCode::Committed;
    } catch (const DbError& error) { return ErrorCode(error.code); }
}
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
