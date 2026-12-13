#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include "native-generation-store.hpp"
#include <algorithm>
#include <charconv>
#include <cstring>
#include <stdexcept>

namespace stonks::generation {
namespace {
using hostopening::Key;using hostopening::Digest;
constexpr std::size_t MaxPayload=8192,MaxRecords=4096;
constexpr auto MaxId=hostopening::MaxExactId;
struct Invalid {};
template<class T>bool Nonzero(const T& a){return std::any_of(a.begin(),a.end(),[](auto n){return n!=0;});}
void Require(bool b){if(!b)throw Invalid{};}
Digest Hash(std::string_view bytes){Digest out{};if(bytes.size()>131072||BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,
    reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),out.data(),static_cast<ULONG>(out.size()))<0)
    throw std::runtime_error("Generation fingerprint unavailable");return out;}
Key Receipt(){Key k{};if(BCryptGenRandom(nullptr,k.data(),static_cast<ULONG>(k.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0||!Nonzero(k))
    throw std::runtime_error("Generation receipt unavailable");return k;}
bool Word(std::string_view s,std::size_t max){return !s.empty()&&s.size()<=max&&std::all_of(s.begin(),s.end(),[](unsigned char c){
    return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-';});}
bool Slot(std::string_view s){return s.size()>=10&&s.size()<=12&&s.starts_with("saveslot_")
    &&(s.size()==10||s[9]!='0')&&std::all_of(s.begin()+9,s.end(),[](auto c){return c>='0'&&c<='9';});}
std::string ProvenanceBytes(const hostopening::Provenance& p){auto e=hostopening::Encode({p,{{"generationProvenance",hostopening::Value{true}}}});
    Require(e.code==hostopening::CodecCode::Accepted&&e.bytes.size()<=1024);return e.bytes;}
bool Sequence(std::string_view s,std::uint64_t expected){
    if(s.empty()||s.size()>40||s[0]<'0'||s[0]>'9')return false;auto dot=s.find('.');auto part=s.substr(0,dot);std::uint64_t n=0;
    if(part.size()>1&&part[0]=='0')return false;
    const auto parsed=std::from_chars(part.data(),part.data()+part.size(),n);
    if(parsed.ec!=std::errc{}||parsed.ptr!=part.data()+part.size()||n!=expected)return false;
    if(dot==s.npos)return true;auto fraction=s.substr(dot+1);return !fraction.empty()&&std::all_of(fraction.begin(),fraction.end(),[](auto c){return c=='0';});
}
void Validate(const Manifest& m){
    Require(m.schema==1&&m.coverage==Coverage::GenerationEvidenceOnly&&!m.checkpoint&&!m.ready);
    Require(Nonzero(m.openingReceipt)&&Nonzero(m.openingFingerprint));
    const auto& s=m.submission;const auto& p=s.openingProvenance;const auto& c=s.context;const auto& r=s.pendingRow;const auto& k=m.commit;const auto& w=m.world;
    (void)ProvenanceBytes(p);const auto pins=checkpoint::NativePins(p.edition);Require(pins.has_value());
    Require(c.world==p.world&&c.session==p.session&&c.host==p.host&&c.creationEpoch==p.creationEpoch&&c.controllerId==p.controllerId&&c.edition==p.edition);
    Require(Slot(c.slot)&&r.slot==c.slot&&Word(r.prefix,32)&&r.index<=MaxId&&r.sequence<=MaxId);
    Require(r.relativeMainPath.size()<=savewitness::MaxPathBytes&&r.relativeMainPath.starts_with(r.slot+"/")&&r.relativeMainPath.ends_with(".save"));
    const auto tail=std::string_view(r.relativeMainPath).substr(r.slot.size()+1,r.relativeMainPath.size()-r.slot.size()-6);
    Require(Word(tail,96)&&tail==r.prefix+"_"+std::to_string(r.index));
    Require(Nonzero(s.ticket.generation)&&w.ticket==s.ticket&&s.worldJobId<=MaxId&&s.saveIdAfter==s.worldJobId&&s.worldGroupReturnRva==pins->worldGroupEndReturn);
    Require(k.worldJobId==s.worldJobId&&k.indexJobId<=MaxId&&k.indexJobId!=k.worldJobId&&k.pendingBeforeCommit==r);
    Require(k.commitEntryRva==pins->worldCommitEntry&&k.commitCallerReturnRva==pins->worldCommitReturn&&k.indexCallerReturnRva==pins->indexFromCommitReturn);
    const auto& cache=k.committedBeforeIndex;
    Require(cache.sectionKey==r.slot&&cache.sequenceKey==std::string(tail)+"_seq"&&Sequence(cache.rawSequenceValue,r.sequence));
    Require(w.code==savewitness::Code::FileGenerationMatched&&w.worldJobId==s.worldJobId&&w.indexJobId==k.indexJobId&&w.nativeRowWitnessBound&&w.fileSetGenerationsMatched);
    Require(!w.diskIndexRowDecoded&&!w.reloadProven&&!w.checkpointProven&&!w.ready);
    for(const auto* f:{&w.main,&w.settings,&w.index})Require(f->byteCount>0&&f->byteCount<=savewitness::MaxPayload&&Nonzero(f->expectedSha256));
}
struct Writer {
    std::string bytes="NFG1";
    void Number(std::uint64_t n,unsigned count=8){for(unsigned i=0;i<count;++i)bytes.push_back(static_cast<char>((n>>(i*8))&255));}
    template<class T>void Fixed(const T& a){bytes.append(reinterpret_cast<const char*>(a.data()),a.size());}
    void Text(std::string_view s){Require(s.size()<=savewitness::MaxPathBytes);Number(s.size(),4);bytes.append(s);}
    void Row(const worldwitness::IndexRow& r){Text(r.slot);Text(r.prefix);Text(r.relativeMainPath);Number(r.index);Number(r.sequence);}
};
std::string Encode(const Manifest& m){
    Validate(m);Writer a;a.Number(m.schema,1);a.Number(static_cast<unsigned>(m.coverage),1);a.Number(0,1); // all checkpoint/Ready claims false
    a.Fixed(m.openingReceipt);a.Fixed(m.openingFingerprint);a.Text(ProvenanceBytes(m.submission.openingProvenance));
    const auto& s=m.submission;const auto& c=s.context;
    a.Fixed(c.world);a.Fixed(c.session);a.Fixed(c.host);a.Number(c.creationEpoch);a.Number(static_cast<std::uint64_t>(c.controllerId));a.Text(c.slot);a.Number(static_cast<unsigned>(c.edition),1);
    a.Fixed(s.ticket.generation);a.Number(s.worldJobId);a.Number(s.saveIdAfter);a.Number(s.worldGroupReturnRva);a.Row(s.pendingRow);
    const auto& k=m.commit;a.Number(k.worldJobId);a.Number(k.indexJobId);a.Number(k.commitEntryRva);a.Number(k.commitCallerReturnRva);a.Number(k.indexCallerReturnRva);a.Row(k.pendingBeforeCommit);
    a.Text(k.committedBeforeIndex.sectionKey);a.Text(k.committedBeforeIndex.sequenceKey);a.Text(k.committedBeforeIndex.rawSequenceValue);
    const auto& w=m.world;a.Number(static_cast<unsigned>(w.code),4);a.Fixed(w.ticket.generation);a.Number(w.worldJobId);a.Number(w.indexJobId);
    for(const auto* f:{&w.main,&w.settings,&w.index}){a.Number(f->byteCount);a.Fixed(f->expectedSha256);}a.Number(3,1); // bound + matched, remaining claims zero
    Require(a.bytes.size()<=MaxPayload);return a.bytes;
}
struct Reader {
    std::string_view bytes;std::size_t pos=4;
    std::uint64_t Number(unsigned count=8){Require(pos<=bytes.size()&&count<=bytes.size()-pos);std::uint64_t n=0;
        for(unsigned i=0;i<count;++i)n|=static_cast<std::uint64_t>(static_cast<unsigned char>(bytes[pos++]))<<(i*8);return n;}
    template<std::size_t N>std::array<unsigned char,N> Fixed(){Require(pos<=bytes.size()&&N<=bytes.size()-pos);std::array<unsigned char,N> a{};std::memcpy(a.data(),bytes.data()+pos,N);pos+=N;return a;}
    std::string Text(){auto n=Number(4);Require(n<=savewitness::MaxPathBytes&&n<=bytes.size()-pos);std::string s(bytes.substr(pos,static_cast<std::size_t>(n)));pos+=static_cast<std::size_t>(n);return s;}
    worldwitness::IndexRow Row(){worldwitness::IndexRow r;r.slot=Text();r.prefix=Text();r.relativeMainPath=Text();r.index=Number();r.sequence=Number();return r;}
};
Manifest Decode(std::string_view bytes){
    Require(bytes.size()>=7&&bytes.size()<=MaxPayload&&bytes.starts_with("NFG1"));Reader a{bytes};Manifest m;
    m.schema=static_cast<unsigned>(a.Number(1));m.coverage=static_cast<Coverage>(a.Number(1));Require(a.Number(1)==0);
    m.openingReceipt=a.Fixed<16>();m.openingFingerprint=a.Fixed<32>();const auto provenance=a.Text();auto decoded=hostopening::Decode(provenance);
    Require(decoded.code==hostopening::CodecCode::Accepted&&decoded.opening.has_value());m.submission.openingProvenance=decoded.opening->provenance;
    Require(ProvenanceBytes(m.submission.openingProvenance)==provenance);
    auto& s=m.submission;auto& c=s.context;c.world=a.Fixed<16>();c.session=a.Fixed<16>();c.host=a.Fixed<16>();c.creationEpoch=a.Number();
    auto controller=a.Number();Require(controller<=MaxId);c.controllerId=static_cast<std::int64_t>(controller);c.slot=a.Text();c.edition=static_cast<hostopening::Edition>(a.Number(1));
    s.ticket.generation=a.Fixed<16>();s.worldJobId=a.Number();s.saveIdAfter=a.Number();s.worldGroupReturnRva=a.Number();s.pendingRow=a.Row();
    auto& k=m.commit;k.worldJobId=a.Number();k.indexJobId=a.Number();k.commitEntryRva=a.Number();k.commitCallerReturnRva=a.Number();k.indexCallerReturnRva=a.Number();k.pendingBeforeCommit=a.Row();
    k.committedBeforeIndex={a.Text(),a.Text(),a.Text()};auto& w=m.world;w.code=static_cast<savewitness::Code>(a.Number(4));w.ticket.generation=a.Fixed<16>();w.worldJobId=a.Number();w.indexJobId=a.Number();
    for(auto* f:{&w.main,&w.settings,&w.index}){f->byteCount=a.Number();f->expectedSha256=a.Fixed<32>();}Require(a.Number(1)==3&&a.pos==bytes.size());w.nativeRowWitnessBound=true;w.fileSetGenerationsMatched=true;
    Validate(m);Require(Encode(m)==bytes);return m;
}
struct sqlite3;struct sqlite3_stmt;struct DbError {int code;};
Code Failure(int c){return (c&255)==5||(c&255)==6?Code::Busy:Code::StorageFailure;}
struct Api {
    HMODULE module=nullptr;
    int (*open)(const char*,sqlite3**,int,const char*)=nullptr;int (*close)(sqlite3*)=nullptr;
    int (*exec)(sqlite3*,const char*,int (*)(void*,int,char**,char**),void*,char**)=nullptr;
    int (*prepare)(sqlite3*,const char*,int,sqlite3_stmt**,const char**)=nullptr;int (*step)(sqlite3_stmt*)=nullptr;int (*finalize)(sqlite3_stmt*)=nullptr;
    int (*bindBlob)(sqlite3_stmt*,int,const void*,int,void (*)(void*))=nullptr;int (*bindInt)(sqlite3_stmt*,int,std::int64_t)=nullptr;
    const void* (*columnBlob)(sqlite3_stmt*,int)=nullptr;int (*columnBytes)(sqlite3_stmt*,int)=nullptr;int (*columnType)(sqlite3_stmt*,int)=nullptr;
    std::int64_t (*columnInt)(sqlite3_stmt*,int)=nullptr;int (*busyTimeout)(sqlite3*,int)=nullptr;int (*limit)(sqlite3*,int,int)=nullptr;
    template<class T>void Load(T& p,const char* n){p=reinterpret_cast<T>(GetProcAddress(module,n));if(!p)throw std::runtime_error("System SQLite API unavailable");}
    Api(){module=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!module)throw std::runtime_error("System SQLite unavailable");
        try{Load(open,"sqlite3_open_v2");Load(close,"sqlite3_close_v2");Load(exec,"sqlite3_exec");Load(prepare,"sqlite3_prepare_v2");Load(step,"sqlite3_step");Load(finalize,"sqlite3_finalize");
            Load(bindBlob,"sqlite3_bind_blob");Load(bindInt,"sqlite3_bind_int64");Load(columnBlob,"sqlite3_column_blob");Load(columnBytes,"sqlite3_column_bytes");Load(columnType,"sqlite3_column_type");
            Load(columnInt,"sqlite3_column_int64");Load(busyTimeout,"sqlite3_busy_timeout");Load(limit,"sqlite3_limit");}catch(...){FreeLibrary(module);module=nullptr;throw;}}
    ~Api(){if(module)FreeLibrary(module);}
};
struct Statement {
    Api& api;sqlite3_stmt* value=nullptr;
    Statement(Api& a,sqlite3* d,const char* sql):api(a){int r=api.prepare(d,sql,-1,&value,nullptr);if(r){if(value)api.finalize(value);throw DbError{r};}}
    ~Statement(){if(value)api.finalize(value);}
    void Blob(int n,std::string_view b){int r=api.bindBlob(value,n,b.data(),static_cast<int>(b.size()),reinterpret_cast<void (*)(void*)>(static_cast<std::intptr_t>(-1)));if(r)throw DbError{r};}
    template<class T>void Fixed(int n,const T& a){Blob(n,{reinterpret_cast<const char*>(a.data()),a.size()});}
    void Integer(int n,std::uint64_t v){Require(v<=MaxId);int r=api.bindInt(value,n,static_cast<std::int64_t>(v));if(r)throw DbError{r};}
    bool Next(){int r=api.step(value);if(r==100)return true;if(r!=101)throw DbError{r};return false;}
    void Run(){if(Next())throw DbError{20};}
    std::uint64_t Number(int n){auto v=api.columnInt(value,n);Require(api.columnType(value,n)==1&&v>=0&&static_cast<std::uint64_t>(v)<=MaxId);return static_cast<std::uint64_t>(v);}
    std::string Bytes(int n,std::size_t max){int len=api.columnBytes(value,n);auto p=static_cast<const char*>(api.columnBlob(value,n));Require(api.columnType(value,n)==4&&len>0&&static_cast<std::size_t>(len)<=max&&p);return {p,static_cast<std::size_t>(len)};}
    template<std::size_t N>std::array<unsigned char,N> Id(int n){auto s=Bytes(n,N);Require(s.size()==N);std::array<unsigned char,N> a{};std::memcpy(a.data(),s.data(),N);return a;}
};
void Exec(Api& api,sqlite3* db,const char* sql){int r=api.exec(db,sql,nullptr,nullptr,nullptr);if(r)throw DbError{r};}
std::uint64_t Scalar(Api& api,sqlite3* db,const char* sql){Statement q(api,db,sql);Require(q.Next());return q.Number(0);}
struct Transaction {
    Api& api;sqlite3* db;bool committed=false;
    Transaction(Api& a,sqlite3* d):api(a),db(d){Exec(api,db,"BEGIN IMMEDIATE");}
    ~Transaction(){if(!committed)try{Exec(api,db,"ROLLBACK");}catch(...){}}
    void Commit(){Exec(api,db,"COMMIT");committed=true;}
};
bool Under(const std::filesystem::path& a,const std::filesystem::path& b){auto x=a.begin(),y=b.begin();for(;y!=b.end();++x,++y){if(x==a.end())return false;
    auto xs=x->wstring(),ys=y->wstring();if(CompareStringOrdinal(xs.data(),static_cast<int>(xs.size()),ys.data(),static_cast<int>(ys.size()),TRUE)!=CSTR_EQUAL)return false;}return true;}
void NoReparse(const std::filesystem::path& p){std::filesystem::path walked;for(const auto& part:p){walked/=part;auto a=GetFileAttributesW(walked.c_str());
    if(a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_REPARSE_POINT))throw std::runtime_error("Generation store reparse path rejected");}}
constexpr const char* Columns="SELECT receipt,fingerprint,payload,opening_receipt,world,sequence FROM generations ";
}
struct Store::Impl {
    Api api;sqlite3* db=nullptr;
    Impl(const std::filesystem::path& root,const std::filesystem::path& native){
        if(root.empty()||native.empty()||!root.is_absolute()||!native.is_absolute())throw std::runtime_error("Generation roots must be absolute");
        NoReparse(root);NoReparse(native);const auto resolved=std::filesystem::weakly_canonical(root),profile=std::filesystem::weakly_canonical(native);
        if(Under(resolved,profile)||Under(profile,resolved))throw std::runtime_error("Generation state must be separate from native profile");
        for(const auto& part:resolved){auto n=part.wstring();std::transform(n.begin(),n.end(),n.begin(),[](wchar_t c){return c>=L'A'&&c<=L'Z'?static_cast<wchar_t>(c+32):c;});
            if(n.starts_with(L"saveslot_"))throw std::runtime_error("Generation state must be outside native slots");}
        std::filesystem::create_directories(resolved);NoReparse(resolved);const auto file=resolved/L"native-generation.sqlite3";NoReparse(file);const auto path=file.u8string();
        if(api.open(reinterpret_cast<const char*>(path.c_str()),&db,0x2|0x4|0x10000,nullptr)!=0){if(db)api.close(db);db=nullptr;throw std::runtime_error("Cannot open generation store");}
        try{api.busyTimeout(db,100);api.limit(db,0,131072);Exec(api,db,"PRAGMA synchronous=FULL; PRAGMA trusted_schema=OFF;");Transaction schema(api,db);
            auto app=Scalar(api,db,"PRAGMA application_id"),version=Scalar(api,db,"PRAGMA user_version");
            if(!app){Require(!version&&Scalar(api,db,"SELECT count(*) FROM sqlite_master WHERE name NOT LIKE 'sqlite_%'")==0);
                Exec(api,db,"CREATE TABLE generations(receipt BLOB PRIMARY KEY NOT NULL CHECK(length(receipt)=16),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32),payload BLOB NOT NULL CHECK(length(payload) BETWEEN 1 AND 8192),opening_receipt BLOB NOT NULL CHECK(length(opening_receipt)=16),world BLOB NOT NULL CHECK(length(world)=16),sequence INTEGER NOT NULL CHECK(sequence BETWEEN 0 AND 9007199254740991),UNIQUE(opening_receipt,sequence)) WITHOUT ROWID;"
                    "CREATE TABLE origins(world BLOB PRIMARY KEY NOT NULL CHECK(length(world)=16),opening_receipt BLOB UNIQUE NOT NULL CHECK(length(opening_receipt)=16),opening_fingerprint BLOB NOT NULL CHECK(length(opening_fingerprint)=32),provenance BLOB NOT NULL CHECK(length(provenance) BETWEEN 1 AND 1024),slot BLOB NOT NULL CHECK(length(slot) BETWEEN 10 AND 12)) WITHOUT ROWID;"
                    "CREATE TRIGGER generation_no_update BEFORE UPDATE ON generations BEGIN SELECT RAISE(ABORT,'Immutable generation evidence'); END;"
                    "CREATE TRIGGER generation_no_delete BEFORE DELETE ON generations BEGIN SELECT RAISE(ABORT,'Immutable generation evidence'); END;"
                    "CREATE TRIGGER origin_no_update BEFORE UPDATE ON origins BEGIN SELECT RAISE(ABORT,'Immutable generation origin'); END;"
                    "CREATE TRIGGER origin_no_delete BEFORE DELETE ON origins BEGIN SELECT RAISE(ABORT,'Immutable generation origin'); END;"
                    "PRAGMA application_id=0x4e464731; PRAGMA user_version=1;");
            }else Require(app==0x4e464731&&version==1);
            schema.Commit();Exec(api,db,"PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL; PRAGMA wal_autocheckpoint=64;");Require(Scalar(api,db,"PRAGMA synchronous")==2);
        }catch(...){api.close(db);db=nullptr;throw;}
    }
    ~Impl(){if(db)api.close(db);}
    bool OriginMatches(Statement& q,const Manifest& m){return q.Id<16>(0)==m.submission.context.world&&q.Id<16>(1)==m.openingReceipt
        &&q.Id<32>(2)==m.openingFingerprint&&q.Bytes(3,1024)==ProvenanceBytes(m.submission.openingProvenance)&&q.Bytes(4,12)==m.submission.context.slot;}
    Record Read(Statement& q){Record r;r.receiptId=q.Id<16>(0);r.fingerprint=q.Id<32>(1);auto bytes=q.Bytes(2,MaxPayload);Require(Nonzero(r.receiptId)&&Hash(bytes)==r.fingerprint);
        r.manifest=Decode(bytes);Require(q.Id<16>(3)==r.manifest.openingReceipt&&q.Id<16>(4)==r.manifest.submission.context.world&&q.Number(5)==r.manifest.submission.pendingRow.sequence);
        Statement origin(api,db,"SELECT world,opening_receipt,opening_fingerprint,provenance,slot FROM origins WHERE world=?1");origin.Fixed(1,r.manifest.submission.context.world);
        Require(origin.Next()&&OriginMatches(origin,r.manifest)&&!origin.Next());return r;}
};
Store::Store(const std::filesystem::path& r,const std::filesystem::path& n):impl_(std::make_unique<Impl>(r,n)){}
Store::~Store()=default;
Result Store::Prepare(const hostopening::Record& hop,const worldwitness::Submission& s,const worldwitness::CommitIndex& k,const worldwitness::Result& w){
    Manifest m;std::string bytes;
    try{auto canonical=hostopening::Encode(hop.opening);Require(hop.phase==hostopening::Phase::PreparedRawCapture&&Nonzero(hop.receiptId)
            &&canonical.code==hostopening::CodecCode::Accepted&&Hash(canonical.bytes)==hop.fingerprint&&hop.opening.provenance==s.openingProvenance);
        m.openingReceipt=hop.receiptId;m.openingFingerprint=hop.fingerprint;m.submission=s;m.commit=k;m.world=w;bytes=Encode(m);
    }catch(const Invalid&){return {Code::InvalidInput,{}};}catch(...){return {Code::StorageFailure,{}};}
    try{auto& i=*impl_;Transaction tx(i.api,i.db);
        Statement origin(i.api,i.db,"SELECT world,opening_receipt,opening_fingerprint,provenance,slot FROM origins WHERE world=?1 OR opening_receipt=?2");
        origin.Fixed(1,s.context.world);origin.Fixed(2,m.openingReceipt);bool hasOrigin=origin.Next();
        if(hasOrigin&&(!i.OriginMatches(origin,m)||origin.Next()))return {Code::Conflict,{}};
        auto sql=std::string(Columns)+"WHERE opening_receipt=?1 AND sequence=?2";Statement previous(i.api,i.db,sql.c_str());
        previous.Fixed(1,m.openingReceipt);previous.Integer(2,s.pendingRow.sequence);
        if(previous.Next()){auto r=i.Read(previous);auto duplicate=Encode(r.manifest)==bytes;return {duplicate?Code::Duplicate:Code::Conflict,std::move(r)};}
        if(Scalar(i.api,i.db,"SELECT count(*) FROM generations")>=MaxRecords)return {Code::Capacity,{}};
        if(!hasOrigin){Statement insert(i.api,i.db,"INSERT INTO origins(world,opening_receipt,opening_fingerprint,provenance,slot) VALUES(?1,?2,?3,?4,?5)");
            insert.Fixed(1,s.context.world);insert.Fixed(2,m.openingReceipt);insert.Fixed(3,m.openingFingerprint);insert.Blob(4,ProvenanceBytes(s.openingProvenance));insert.Blob(5,s.context.slot);insert.Run();}
        Record r{Receipt(),Hash(bytes),std::move(m)};Statement write(i.api,i.db,"INSERT INTO generations(receipt,fingerprint,payload,opening_receipt,world,sequence) VALUES(?1,?2,?3,?4,?5,?6)");
        write.Fixed(1,r.receiptId);write.Fixed(2,r.fingerprint);write.Blob(3,bytes);write.Fixed(4,r.manifest.openingReceipt);write.Fixed(5,s.context.world);write.Integer(6,s.pendingRow.sequence);write.Run();tx.Commit();return {Code::Stored,std::move(r)};
    }catch(const Invalid&){return {Code::Corrupt,{}};}catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}
}
Result Store::LookupReceipt(const Key& key){
    if(!Nonzero(key))return {Code::InvalidInput,{}};
    try{auto& i=*impl_;auto sql=std::string(Columns)+"WHERE receipt=?1";Statement q(i.api,i.db,sql.c_str());q.Fixed(1,key);if(!q.Next())return {Code::Missing,{}};return {Code::Stored,i.Read(q)};
    }catch(const Invalid&){return {Code::Corrupt,{}};}catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}
}
Result Store::LookupGeneration(const Key& key,std::uint64_t sequence){
    if(!Nonzero(key)||sequence>MaxId)return {Code::InvalidInput,{}};
    try{auto& i=*impl_;auto sql=std::string(Columns)+"WHERE opening_receipt=?1 AND sequence=?2";Statement q(i.api,i.db,sql.c_str());q.Fixed(1,key);q.Integer(2,sequence);if(!q.Next())return {Code::Missing,{}};return {Code::Stored,i.Read(q)};
    }catch(const Invalid&){return {Code::Corrupt,{}};}catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}
}
const char* Name(Code c)noexcept{switch(c){case Code::Stored:return "Stored";case Code::Duplicate:return "Duplicate";case Code::Missing:return "Missing";case Code::Conflict:return "Conflict";case Code::InvalidInput:return "InvalidInput";case Code::Capacity:return "Capacity";case Code::Busy:return "Busy";case Code::Corrupt:return "Corrupt";default:return "StorageFailure";}}
}
