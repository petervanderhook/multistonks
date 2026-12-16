#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../session-limits.hpp"
#include <windows.h>
#include "../storage/sqlite.hpp"
#include <bcrypt.h>
#include "creation-store.hpp"
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string_view>

namespace stonks::creation {
namespace {
constexpr std::uint64_t MaxRequest=9007199254740000ULL;
constexpr unsigned MaxRecords=1000;
bool Nonzero(const Key& k){return std::any_of(k.begin(),k.end(),[](auto c){return c!=0;});}
bool Slot(std::string_view s){
    if(s.size()<10||s.size()>12||s.substr(0,9)!="saveslot_"||(s.size()>10&&s[9]=='0'))return false;
    return std::all_of(s.begin()+9,s.end(),[](unsigned char c){return c>='0'&&c<='9';});
}
bool Label(const std::string& s,std::size_t maximum){
    if(s.empty()||s.size()>maximum)return false;bool visible=false;
    for(unsigned char c:s){if(c<32||c==127||c=='|')return false;if(c!=' ')visible=true;}
    return visible&&MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0)>0;
}
bool Valid(const Context& c){
    if((c.mappingRevision!=1&&c.mappingRevision!=2)||!Nonzero(c.session)||!Nonzero(c.host)||!c.requestId||c.requestId>MaxRequest||!Slot(c.slotKey)
        ||!Label(c.playerName,64)||!Label(c.gameName,96)||c.requestedDifficulty>3||c.cashPreset>3
        ||c.companyCount<6||c.dividendsOption>1
        ||c.luckOption>2||c.playerLimit<2||c.playerLimit>stonks::PlayerCapacity||c.clockRate!=0.6||c.nativeRules[11]>1)return false;
    if(c.mappingRevision==1?(c.companyCount>30||c.companyCount%6):(c.companyCount>14))return false;
    constexpr double cash[]{250000,500000,750000,1000000};
    if(c.startingCash!=cash[c.cashPreset])return false;
    constexpr std::array<std::array<unsigned,10>,4> presets{{
        {{0,2,3,3,0,0,0,0,0,0}},{{0,1,2,2,1,1,1,0,1,1}},
        {{0,1,1,1,2,1,2,1,1,1}},{{1,0,0,0,3,1,3,2,2,2}}}};
    constexpr std::array<unsigned,10> indices{{1,2,3,4,6,7,8,10,12,13}};
    std::array<unsigned,14> expected{{c.requestedDifficulty,0,1,1,2,2,1,1,1,0,0,c.nativeRules[11],1,1}};
    for(std::size_t i=0;i<indices.size();++i)expected[indices[i]]=presets[c.requestedDifficulty][i];
    expected[5]=c.mappingRevision==1?c.companyCount/6:c.companyCount-6;expected[9]=0;
    if(expected[1]!=c.dividendsOption||expected[4]!=c.cashPreset||expected[10]!=c.luckOption)expected[0]=4;
    expected[1]=c.dividendsOption;expected[4]=c.cashPreset;expected[10]=c.luckOption;
    return c.nativeRules==expected;
}
// Canonical bounded binary framing; doubles are from the fixed accepted native
// table, stored as integer cash and tenths, avoiding ABI-dependent encodings.
std::string Encode(const Context& c){
    std::string out="SCJ2";
    auto num=[&](std::uint64_t n){for(int i=0;i<8;++i)out+=static_cast<char>((n>>(i*8))&255);};
    auto bytes=[&](std::string_view s){num(s.size());out.append(s);};
    num(c.mappingRevision);
    out.append(reinterpret_cast<const char*>(c.session.data()),16);
    out.append(reinterpret_cast<const char*>(c.host.data()),16);num(c.requestId);
    bytes(c.slotKey);bytes(c.playerName);bytes(c.gameName);
    for(auto n:{c.requestedDifficulty,c.cashPreset,c.companyCount,c.dividendsOption,c.luckOption,c.playerLimit})num(n);
    num(6);num(static_cast<std::uint64_t>(c.startingCash));for(auto n:c.nativeRules)num(n);
    return out;
}
Context Decode(std::string_view s){
    Context c;std::size_t p=4;if(s.size()<4||(s.substr(0,4)!="SCJ1"&&s.substr(0,4)!="SCJ2"))throw std::runtime_error("Invalid creation journal record");
    const bool legacy=s.substr(0,4)=="SCJ1";
    auto take=[&](std::size_t n){if(n>s.size()-p)throw std::runtime_error("Invalid creation journal record");auto v=s.substr(p,n);p+=n;return v;};
    auto num=[&](){auto b=take(8);std::uint64_t n=0;for(int i=0;i<8;++i)n|=static_cast<std::uint64_t>(static_cast<unsigned char>(b[i]))<<(8*i);return n;};
    auto small=[&](){auto n=num();if(n>1000000)throw std::runtime_error("Invalid creation journal record");return static_cast<unsigned>(n);};
    auto bytes=[&](){auto n=num();if(n>96)throw std::runtime_error("Invalid creation journal record");return std::string(take(static_cast<std::size_t>(n)));};
    c.mappingRevision=legacy?1:small();
    if(!legacy&&c.mappingRevision!=2)throw std::runtime_error("Invalid creation journal mapping revision");
    auto session=take(16),host=take(16);std::memcpy(c.session.data(),session.data(),16);std::memcpy(c.host.data(),host.data(),16);
    c.requestId=num();c.slotKey=bytes();c.playerName=bytes();c.gameName=bytes();
    c.requestedDifficulty=small();c.cashPreset=small();c.companyCount=small();c.dividendsOption=small();c.luckOption=small();c.playerLimit=small();
    if(num()!=6)throw std::runtime_error("Invalid creation journal record");c.clockRate=0.6;c.startingCash=static_cast<double>(num());
    for(auto& n:c.nativeRules)n=small();if(p!=s.size()||!Valid(c))throw std::runtime_error("Invalid creation journal record");return c;
}
using sqlite::Api;
using sqlite::DbError;
using sqlite::Exec;
using sqlite::sqlite3;
using sqlite::Transaction;
using Statement = sqlite::Statement<MaxRequest>;

Code Failure(int result) {
    return sqlite::Busy(result) ? Code::Busy : Code::StorageFailure;
}

Key RandomWorld(){Key k{};if(BCryptGenRandom(nullptr,k.data(),static_cast<ULONG>(k.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0||!Nonzero(k))throw std::runtime_error("World identity generation failed");return k;}
}
struct CreationStore::Impl {
    Api api;sqlite3* db=nullptr;
    explicit Impl(const std::filesystem::path& root){
        if(root.empty()||!root.is_absolute())throw std::runtime_error("Private creation state root must be absolute");
        const auto resolved=std::filesystem::weakly_canonical(root);
        for(const auto& part:resolved){auto s=part.u8string();std::string name(reinterpret_cast<const char*>(s.data()),s.size());
            std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return static_cast<char>(c>='A'&&c<='Z'?c+32:c);});
            if(name.starts_with("saveslot_"))throw std::runtime_error("Creation journal must be outside native save slots");}
        std::filesystem::create_directories(resolved);
        const auto path=(resolved/"host-creation.sqlite3").u8string();
        int r=api.open(reinterpret_cast<const char*>(path.c_str()),&db,0x2|0x4|0x10000,nullptr);
        if(r!=0){if(db)api.close(db);db=nullptr;throw std::runtime_error("Cannot open creation journal");}
        try{
            api.busyTimeout(db,100);api.limit(db,0,16384);
            Exec(api,db,"PRAGMA synchronous=FULL; PRAGMA trusted_schema=OFF;");
            Transaction schema(api,db);
            auto app=Statement::Scalar(api,db,"PRAGMA application_id"),version=Statement::Scalar(api,db,"PRAGMA user_version");
            if(app==0){
                if(version!=0||Statement::Scalar(api,db,"SELECT count(*) FROM sqlite_master WHERE name NOT LIKE 'sqlite_%'")!=0)
                    throw std::runtime_error("Creation journal is not empty");
                Exec(api,db,
                    "CREATE TABLE creations(world BLOB PRIMARY KEY NOT NULL CHECK(length(world)=16),session BLOB NOT NULL CHECK(length(session)=16),host BLOB NOT NULL CHECK(length(host)=16),request_id INTEGER NOT NULL CHECK(request_id BETWEEN 1 AND 9007199254740000),slot BLOB UNIQUE NOT NULL CHECK(length(slot) BETWEEN 10 AND 12),context BLOB NOT NULL CHECK(length(context) BETWEEN 1 AND 512),phase INTEGER NOT NULL CHECK(phase BETWEEN 0 AND 4),native_assigned INTEGER NOT NULL CHECK(native_assigned IN(0,1)),UNIQUE(session,host,request_id)) WITHOUT ROWID;"
                    "CREATE TRIGGER creations_no_delete BEFORE DELETE ON creations BEGIN SELECT RAISE(ABORT,'Creation reservation is permanent'); END;"
                    "CREATE TRIGGER creations_immutable BEFORE UPDATE ON creations WHEN NEW.world!=OLD.world OR NEW.session!=OLD.session OR NEW.host!=OLD.host OR NEW.request_id!=OLD.request_id OR NEW.slot!=OLD.slot OR NEW.context!=OLD.context OR NEW.native_assigned<OLD.native_assigned BEGIN SELECT RAISE(ABORT,'Immutable creation provenance'); END;"
                    "CREATE TRIGGER creations_phase BEFORE UPDATE ON creations WHEN NOT ((NEW.phase=OLD.phase AND NEW.native_assigned=OLD.native_assigned) OR (OLD.phase=0 AND NEW.phase=1 AND NEW.native_assigned=1) OR (OLD.phase=1 AND NEW.phase=2 AND NEW.native_assigned=1) OR (OLD.phase IN(0,1,2) AND NEW.phase IN(3,4) AND NEW.native_assigned=OLD.native_assigned)) BEGIN SELECT RAISE(ABORT,'Invalid creation transition'); END;"
                    "PRAGMA application_id=0x53434A31; PRAGMA user_version=1;");
            }else if(app!=0x53434A31||version!=1)throw std::runtime_error("Unsupported creation journal");
            schema.Commit();
            Exec(api,db,"PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL; PRAGMA wal_autocheckpoint=64;");
            if(Statement::Scalar(api,db,"PRAGMA synchronous")!=2)throw std::runtime_error("Creation journal durability unavailable");
        }catch(...){api.close(db);db=nullptr;throw;}
    }
    ~Impl(){if(db)api.close(db);}
    Record Read(Statement& q){
        Record r;auto w=q.Bytes(0,16);if(w.size()!=16)throw DbError{20};std::memcpy(r.worldId.data(),w.data(),16);
        r.context=Decode(q.Bytes(1,512));auto phase=q.Number(2),assigned=q.Number(3);
        if(!Nonzero(r.worldId)||phase>4||assigned>1||(phase==0&&assigned)||(phase==1&&!assigned)||(phase==2&&!assigned))throw DbError{20};
        r.phase=static_cast<Phase>(phase);r.nativeAssigned=assigned==1;
        auto session=q.Bytes(4,16),host=q.Bytes(5,16),slot=q.Bytes(7,12);
        if(session!=std::string(reinterpret_cast<const char*>(r.context.session.data()),16)
            ||host!=std::string(reinterpret_cast<const char*>(r.context.host.data()),16)
            ||q.Number(6)!=r.context.requestId||slot!=r.context.slotKey)throw DbError{20};
        return r;
    }
    std::optional<Record> World(const Key& world){Statement q(api,db,"SELECT world,context,phase,native_assigned,session,host,request_id,slot FROM creations WHERE world=?1");q.Blob(1,world);if(!q.Next())return {};return Read(q);}
};
CreationStore::CreationStore(const std::filesystem::path& root):impl_(std::make_unique<Impl>(root)){}
CreationStore::~CreationStore()=default;
std::optional<std::uint64_t> CreationStore::NextRequestId(const Key& session,const Key& host){
    if(!Nonzero(session)||!Nonzero(host))return {};
    try{
        auto& i=*impl_;Statement q(i.api,i.db,"SELECT COALESCE(MAX(request_id),0) FROM creations WHERE session=?1 AND host=?2");
        q.Blob(1,session);q.Blob(2,host);if(!q.Next())return {};
        const auto highest=q.Number(0);if(highest>=MaxRequest)return {};
        return highest+1;
    }catch(...){return {};}
}
Result CreationStore::Prepare(const Context& c){return Insert(c,nullptr);}
Result CreationStore::RestoreAssignment(const Record& r){
    if(r.phase!=Phase::CharacterSelecting||!r.nativeAssigned||!Nonzero(r.worldId))return {Code::InvalidInput,{}};
    return Insert(r.context,&r.worldId);
}
Result CreationStore::Insert(const Context& c,const Key* restored){
    if(c.mappingRevision!=2||!Valid(c))return {Code::InvalidInput,{}};
    try{
        auto& i=*impl_;Transaction tx(i.api,i.db);
        Statement old(i.api,i.db,"SELECT world,context,phase,native_assigned,session,host,request_id,slot FROM creations WHERE session=?1 AND host=?2 AND request_id=?3");
        old.Blob(1,c.session);old.Blob(2,c.host);old.Integer(3,c.requestId);
        if(old.Next()){
            auto record=i.Read(old);
            const bool same=record.context==c&&(!restored||(record.worldId==*restored
                &&record.nativeAssigned&&record.phase==Phase::CharacterSelecting));
            return {same?Code::Duplicate:Code::Conflict,record};
        }
        if(restored&&i.World(*restored))return {Code::Conflict,{}};
        Statement slot(i.api,i.db,"SELECT world,context,phase,native_assigned,session,host,request_id,slot FROM creations WHERE slot=?1");slot.Blob(1,c.slotKey);
        if(slot.Next())return {Code::Conflict,i.Read(slot)};
        if(Statement::Scalar(i.api,i.db,"SELECT count(*) FROM creations")>=MaxRecords)return {Code::Capacity,{}};
        Record record{c,restored?*restored:RandomWorld(),restored?Phase::CharacterSelecting:Phase::Prepared,restored!=nullptr};
        auto bytes=Encode(c);
        if(bytes.size()>512)return {Code::InvalidInput,{}};
        Statement write(i.api,i.db,"INSERT INTO creations VALUES(?1,?2,?3,?4,?5,?6,?7,?8)");
        write.Blob(1,record.worldId);write.Blob(2,c.session);write.Blob(3,c.host);write.Integer(4,c.requestId);write.Blob(5,c.slotKey);write.Blob(6,bytes);
        write.Integer(7,static_cast<unsigned>(record.phase));write.Integer(8,record.nativeAssigned?1:0);write.Run();
        tx.Commit();return {Code::Committed,record};
    }catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}
}
Result CreationStore::LookupWorld(const Key& world){
    if(!Nonzero(world))return {Code::InvalidInput,{}};
    try{auto r=impl_->World(world);return {r?Code::Committed:Code::Missing,r};}catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}
}
Result CreationStore::LookupSlot(const std::string& slot){
    if(!Slot(slot))return {Code::InvalidInput,{}};
    try{auto& i=*impl_;Statement q(i.api,i.db,"SELECT world,context,phase,native_assigned,session,host,request_id,slot FROM creations WHERE slot=?1");q.Blob(1,slot);if(!q.Next())return {Code::Missing,{}};return {Code::Committed,i.Read(q)};}catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}
}
Result CreationStore::Transition(const Key& world,const Key& session,const Key& host,Phase phase){
    if(!Nonzero(world)||!Nonzero(session)||!Nonzero(host))return {Code::InvalidInput,{}};
    try{
        auto& i=*impl_;Transaction tx(i.api,i.db);auto r=i.World(world);if(!r)return {Code::Missing,{}};
        if(r->context.session!=session||r->context.host!=host)return {Code::Conflict,{}};
        // Historical mappings are quarantined even if their old phase looks
        // resumable. Preserve exact bytes, identity and assignment observation.
        if(r->context.mappingRevision!=2)return {Code::Conflict,r};
        if(r->phase==phase||(phase==Phase::NativeAssigned&&r->phase==Phase::CharacterSelecting))return {Code::Duplicate,r};
        const bool terminal=phase==Phase::Cancelled||phase==Phase::Failed;
        if(!((phase==Phase::NativeAssigned&&r->phase==Phase::Prepared)
            ||(phase==Phase::CharacterSelecting&&r->phase==Phase::NativeAssigned)
            ||(terminal&&(r->phase==Phase::Prepared||r->phase==Phase::NativeAssigned||r->phase==Phase::CharacterSelecting))))return {Code::Conflict,r};
        r->phase=phase;if(phase==Phase::NativeAssigned)r->nativeAssigned=true;
        Statement write(i.api,i.db,"UPDATE creations SET phase=?1,native_assigned=?2 WHERE world=?3");
        write.Integer(1,static_cast<unsigned>(r->phase));write.Integer(2,r->nativeAssigned?1:0);write.Blob(3,world);write.Run();tx.Commit();return {Code::Committed,r};
    }catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}
}
Result CreationStore::MarkNativeAssigned(const Key& w,const Key& s,const Key& h){return Transition(w,s,h,Phase::NativeAssigned);}
Result CreationStore::MarkCharacterSelecting(const Key& w,const Key& s,const Key& h){return Transition(w,s,h,Phase::CharacterSelecting);}
Result CreationStore::CancelFailure(const Key& w,const Key& s,const Key& h,FailureKind k){
    if(k!=FailureKind::Cancelled&&k!=FailureKind::Failed)return {Code::InvalidInput,{}};
    return Transition(w,s,h,k==FailureKind::Cancelled?Phase::Cancelled:Phase::Failed);
}
const char* CodeName(Code c)noexcept{
    switch(c){case Code::Committed:return "Committed";case Code::Duplicate:return "Duplicate";case Code::Missing:return "Missing";case Code::Conflict:return "Conflict";case Code::Capacity:return "Capacity";case Code::InvalidInput:return "InvalidInput";case Code::Busy:return "Busy";default:return "StorageFailure";}
}
}
