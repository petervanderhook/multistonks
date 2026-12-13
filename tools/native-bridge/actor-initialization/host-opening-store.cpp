#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include "host-opening-store.hpp"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace stonks::hostopening {
namespace {
constexpr std::uint64_t MaxRecords=1000;
template<std::size_t N>bool Nonzero(const std::array<unsigned char,N>& k){return std::any_of(k.begin(),k.end(),[](auto c){return c!=0;});}
Digest Hash(std::string_view bytes){
    BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;Digest result{};
    auto check=[](NTSTATUS s){if(s<0)throw std::runtime_error("Opening fingerprint unavailable");};
    try{
        check(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0));
        check(BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0));
        check(BCryptHashData(hash,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),0));
        check(BCryptFinishHash(hash,result.data(),static_cast<ULONG>(result.size()),0));
    }catch(...){if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);throw;}
    BCryptDestroyHash(hash);BCryptCloseAlgorithmProvider(alg,0);return result;
}
Key ReceiptId(){Key k{};if(BCryptGenRandom(nullptr,k.data(),static_cast<ULONG>(k.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0||!Nonzero(k))throw std::runtime_error("Opening receipt identity unavailable");return k;}
struct sqlite3;struct sqlite3_stmt;struct DbError {int code;};
StoreCode Failure(int c){return (c&255)==5||(c&255)==6?StoreCode::Busy:StoreCode::StorageFailure;}
struct Api {
    HMODULE module=nullptr;
    int (*open)(const char*,sqlite3**,int,const char*)=nullptr;int (*close)(sqlite3*)=nullptr;
    int (*exec)(sqlite3*,const char*,int (*)(void*,int,char**,char**),void*,char**)=nullptr;
    int (*prepare)(sqlite3*,const char*,int,sqlite3_stmt**,const char**)=nullptr;
    int (*step)(sqlite3_stmt*)=nullptr;int (*finalize)(sqlite3_stmt*)=nullptr;
    int (*bindBlob)(sqlite3_stmt*,int,const void*,int,void (*)(void*))=nullptr;
    int (*bindInt)(sqlite3_stmt*,int,std::int64_t)=nullptr;
    const void* (*columnBlob)(sqlite3_stmt*,int)=nullptr;
    int (*columnBytes)(sqlite3_stmt*,int)=nullptr;int (*columnType)(sqlite3_stmt*,int)=nullptr;
    std::int64_t (*columnInt)(sqlite3_stmt*,int)=nullptr;
    int (*busyTimeout)(sqlite3*,int)=nullptr;int (*limit)(sqlite3*,int,int)=nullptr;
    template<class T>void Load(T& out,const char* name){out=reinterpret_cast<T>(GetProcAddress(module,name));if(!out)throw std::runtime_error("System SQLite API unavailable");}
    Api(){
        module=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!module)throw std::runtime_error("System SQLite unavailable");
        try{
            Load(open,"sqlite3_open_v2");Load(close,"sqlite3_close_v2");Load(exec,"sqlite3_exec");Load(prepare,"sqlite3_prepare_v2");
            Load(step,"sqlite3_step");Load(finalize,"sqlite3_finalize");Load(bindBlob,"sqlite3_bind_blob");Load(bindInt,"sqlite3_bind_int64");
            Load(columnBlob,"sqlite3_column_blob");Load(columnBytes,"sqlite3_column_bytes");Load(columnType,"sqlite3_column_type");
            Load(columnInt,"sqlite3_column_int64");Load(busyTimeout,"sqlite3_busy_timeout");Load(limit,"sqlite3_limit");
        }catch(...){FreeLibrary(module);module=nullptr;throw;}
    }
    ~Api(){if(module)FreeLibrary(module);}
};
struct Statement {
    Api& api;sqlite3_stmt* value=nullptr;
    Statement(Api& a,sqlite3* db,const char* sql):api(a){int r=api.prepare(db,sql,-1,&value,nullptr);if(r!=0){if(value)api.finalize(value);throw DbError{r};}}
    ~Statement(){if(value)api.finalize(value);}
    void Blob(int i,std::string_view s){auto transient=reinterpret_cast<void (*)(void*)>(static_cast<std::intptr_t>(-1));int r=api.bindBlob(value,i,s.data(),static_cast<int>(s.size()),transient);if(r!=0)throw DbError{r};}
    template<std::size_t N>void Blob(int i,const std::array<unsigned char,N>& a){Blob(i,{reinterpret_cast<const char*>(a.data()),a.size()});}
    void Integer(int i,std::uint64_t n){if(n>MaxExactId)throw DbError{20};int r=api.bindInt(value,i,static_cast<std::int64_t>(n));if(r!=0)throw DbError{r};}
    bool Next(){int r=api.step(value);if(r==100)return true;if(r!=101)throw DbError{r};return false;}
    void Run(){if(Next())throw DbError{20};}
    std::uint64_t Number(int i){auto n=api.columnInt(value,i);if(api.columnType(value,i)!=1||n<0||static_cast<std::uint64_t>(n)>MaxExactId)throw DbError{20};return static_cast<std::uint64_t>(n);}
    std::string Bytes(int i,std::size_t max){int n=api.columnBytes(value,i);auto p=static_cast<const char*>(api.columnBlob(value,i));if(api.columnType(value,i)!=4||n<=0||static_cast<std::size_t>(n)>max||!p)throw DbError{20};return std::string(p,n);}
    template<std::size_t N>std::array<unsigned char,N> Id(int i){auto s=Bytes(i,N);if(s.size()!=N)throw DbError{20};std::array<unsigned char,N> id{};std::memcpy(id.data(),s.data(),N);return id;}
};
void Exec(Api& api,sqlite3* db,const char* sql){int r=api.exec(db,sql,nullptr,nullptr,nullptr);if(r!=0)throw DbError{r};}
std::uint64_t Scalar(Api& api,sqlite3* db,const char* sql){Statement q(api,db,sql);if(!q.Next())throw DbError{20};return q.Number(0);}
struct Transaction {
    Api& api;sqlite3* db;bool committed=false;
    Transaction(Api& a,sqlite3* d):api(a),db(d){Exec(api,db,"BEGIN IMMEDIATE");}
    ~Transaction(){if(!committed)try{Exec(api,db,"ROLLBACK");}catch(...){}}
    void Commit(){Exec(api,db,"COMMIT");committed=true;}
};
constexpr const char* Columns="SELECT receipt,fingerprint,payload,world,session,host,request_id,epoch FROM openings ";
}
struct Store::Impl {
    Api api;sqlite3* db=nullptr;
    explicit Impl(const std::filesystem::path& root){
        if(root.empty()||!root.is_absolute())throw std::runtime_error("Opening state root must be absolute");
        const auto resolved=std::filesystem::weakly_canonical(root);
        for(const auto& part:resolved){auto s=part.u8string();std::string name(reinterpret_cast<const char*>(s.data()),s.size());
            std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return static_cast<char>(c>='A'&&c<='Z'?c+32:c);});
            if(name.starts_with("saveslot_"))throw std::runtime_error("Opening state must be outside native save slots");}
        std::filesystem::create_directories(resolved);auto path=(resolved/"host-opening.sqlite3").u8string();
        int opened=api.open(reinterpret_cast<const char*>(path.c_str()),&db,0x2|0x4|0x10000,nullptr);
        if(opened!=0){if(db)api.close(db);db=nullptr;throw std::runtime_error("Cannot open host opening store");}
        try{
            api.busyTimeout(db,100);api.limit(db,0,131072);
            Exec(api,db,"PRAGMA synchronous=FULL; PRAGMA trusted_schema=OFF;");
            Transaction schema(api,db);const auto app=Scalar(api,db,"PRAGMA application_id"),version=Scalar(api,db,"PRAGMA user_version");
            if(app==0){
                if(version!=0||Scalar(api,db,"SELECT count(*) FROM sqlite_master WHERE name NOT LIKE 'sqlite_%'")!=0)throw std::runtime_error("Opening store is not empty");
                Exec(api,db,
                    "CREATE TABLE openings(world BLOB PRIMARY KEY NOT NULL CHECK(length(world)=16),receipt BLOB UNIQUE NOT NULL CHECK(length(receipt)=16),session BLOB NOT NULL CHECK(length(session)=16),host BLOB NOT NULL CHECK(length(host)=16),request_id INTEGER NOT NULL CHECK(request_id BETWEEN 1 AND 9007199254740991),epoch INTEGER NOT NULL CHECK(epoch BETWEEN 1 AND 9007199254740991),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32),payload BLOB NOT NULL CHECK(length(payload) BETWEEN 1 AND 65516),UNIQUE(session,host,request_id),UNIQUE(session,host,epoch)) WITHOUT ROWID;"
                    "CREATE TRIGGER opening_no_update BEFORE UPDATE ON openings BEGIN SELECT RAISE(ABORT,'Immutable prepared host opening'); END;"
                    "CREATE TRIGGER opening_no_delete BEFORE DELETE ON openings BEGIN SELECT RAISE(ABORT,'Immutable prepared host opening'); END;"
                    "PRAGMA application_id=0x484F5031; PRAGMA user_version=1;");
            }else if(app!=0x484F5031||version!=1)throw std::runtime_error("Unsupported host opening store");
            schema.Commit();Exec(api,db,"PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL; PRAGMA wal_autocheckpoint=64;");
            if(Scalar(api,db,"PRAGMA synchronous")!=2)throw std::runtime_error("Opening store durability unavailable");
        }catch(...){api.close(db);db=nullptr;throw;}
    }
    ~Impl(){if(db)api.close(db);}
    Record Read(Statement& q){
        Record r;r.receiptId=q.Id<16>(0);r.fingerprint=q.Id<32>(1);const auto bytes=q.Bytes(2,MaxEncodedBytes);auto decoded=Decode(bytes);
        if(!Nonzero(r.receiptId)||decoded.code!=CodecCode::Accepted||!decoded.opening||Hash(bytes)!=r.fingerprint)throw DbError{20};
        r.opening=std::move(*decoded.opening);const auto& p=r.opening.provenance;
        if(q.Id<16>(3)!=p.world||q.Id<16>(4)!=p.session||q.Id<16>(5)!=p.host||q.Number(6)!=p.requestId||q.Number(7)!=p.creationEpoch)throw DbError{20};return r;
    }
    std::optional<Record> World(const Key& world){auto sql=std::string(Columns)+"WHERE world=?1";Statement q(api,db,sql.c_str());q.Blob(1,world);if(!q.Next())return {};return Read(q);}
};
Store::Store(const std::filesystem::path& root):impl_(std::make_unique<Impl>(root)){}
Store::~Store()=default;
Result Store::Prepare(const Opening& opening){
    const auto encoded=Encode(opening);if(encoded.code!=CodecCode::Accepted)return {StoreCode::InvalidInput,{}};
    try{
        auto& i=*impl_;Transaction tx(i.api,i.db);const auto& p=opening.provenance;
        // Check logical request/epoch as well as world so identities cannot be
        // moved to another world by changing a key on a retried host request.
        const auto sql=std::string(Columns)+"WHERE world=?1 OR (session=?2 AND host=?3 AND (request_id=?4 OR epoch=?5))";
        Statement previous(i.api,i.db,sql.c_str());previous.Blob(1,p.world);previous.Blob(2,p.session);previous.Blob(3,p.host);previous.Integer(4,p.requestId);previous.Integer(5,p.creationEpoch);
        if(previous.Next()){
            auto record=i.Read(previous);const auto old=Encode(record.opening);
            const bool duplicate=old.code==CodecCode::Accepted&&old.bytes==encoded.bytes;
            if(previous.Next())return {StoreCode::Conflict,{}};
            return {duplicate?StoreCode::Duplicate:StoreCode::Conflict,std::move(record)};
        }
        if(Scalar(i.api,i.db,"SELECT count(*) FROM openings")>=MaxRecords)return {StoreCode::Capacity,{}};
        auto canonical=Decode(encoded.bytes);if(!canonical.opening)return {StoreCode::InvalidInput,{}};
        Record record{ReceiptId(),Hash(encoded.bytes),std::move(*canonical.opening),Phase::PreparedRawCapture};
        Statement write(i.api,i.db,"INSERT INTO openings(world,receipt,session,host,request_id,epoch,fingerprint,payload) VALUES(?1,?2,?3,?4,?5,?6,?7,?8)");
        write.Blob(1,p.world);write.Blob(2,record.receiptId);write.Blob(3,p.session);write.Blob(4,p.host);write.Integer(5,p.requestId);write.Integer(6,p.creationEpoch);write.Blob(7,record.fingerprint);write.Blob(8,encoded.bytes);write.Run();
        tx.Commit();return {StoreCode::Committed,std::move(record)};
    }catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {StoreCode::StorageFailure,{}};}
}
Result Store::LookupWorld(const Key& world){
    if(!Nonzero(world))return {StoreCode::InvalidInput,{}};
    try{auto r=impl_->World(world);return {r?StoreCode::Committed:StoreCode::Missing,std::move(r)};}catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {StoreCode::StorageFailure,{}};}
}
Result Store::LookupRequest(const Key& session,const Key& host,std::uint64_t request){
    if(!Nonzero(session)||!Nonzero(host)||!request||request>MaxExactId)return {StoreCode::InvalidInput,{}};
    try{auto& i=*impl_;auto sql=std::string(Columns)+"WHERE session=?1 AND host=?2 AND request_id=?3";Statement q(i.api,i.db,sql.c_str());q.Blob(1,session);q.Blob(2,host);q.Integer(3,request);
        if(!q.Next())return {StoreCode::Missing,{}};return {StoreCode::Committed,i.Read(q)};
    }catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {StoreCode::StorageFailure,{}};}
}
const char* StoreName(StoreCode c)noexcept{switch(c){case StoreCode::Committed:return "Committed";case StoreCode::Duplicate:return "Duplicate";case StoreCode::Missing:return "Missing";case StoreCode::Conflict:return "Conflict";case StoreCode::InvalidInput:return "InvalidInput";case StoreCode::Capacity:return "Capacity";case StoreCode::Busy:return "Busy";default:return "StorageFailure";}}
}
