#include "world-checkpoint-bundle.hpp"
#include "host-checkpoint-store.hpp"
#include "../src/host-session-store.hpp"
#include "../ledger/shared-stock-custody.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <compressapi.h>
#pragma comment(lib,"cabinet.lib")
#include <algorithm>
#include <array>
#include <cstring>
#include <charconv>
#include <set>
#include <string>
#include <vector>

namespace stonks::worldbundle {
namespace {
namespace fs=std::filesystem;
constexpr std::uint64_t MaxFile=256ULL*1024*1024,MaxTotal=2ULL*1024*1024*1024;
constexpr unsigned MaxFiles=65536;
void Need(bool b){if(!b)throw 1;}
constexpr char HistoryName[]="market-days.bin";
constexpr std::size_t MaxHistory=25*1024*1024,MaxPacked=16*1024*1024;
// Hex-encoded public market snapshots are repetitive. Compress only on a
// world save, inside the same hashed bundle as the native clock and ledger.
std::string PackDays(const std::string& days){
    Need(!days.empty()&&days.size()<=MaxHistory);
    COMPRESSOR_HANDLE compressor{};
    Need(CreateCompressor(COMPRESS_ALGORITHM_XPRESS_HUFF,nullptr,&compressor));
    struct Close{COMPRESSOR_HANDLE h;~Close(){CloseCompressor(h);}} close{compressor};
    std::string bytes="MSDAY001";
    const auto size=static_cast<std::uint32_t>(days.size());
    bytes.append(reinterpret_cast<const char*>(&size),sizeof(size));
    const auto header=bytes.size();
    SIZE_T required=0,written=0;
    const auto data=const_cast<char*>(days.data());
    Need(!Compress(compressor,data,days.size(),nullptr,0,&required)
        &&GetLastError()==ERROR_INSUFFICIENT_BUFFER&&required&&required<=MaxPacked-header);
    bytes.resize(header+required);
    Need(Compress(compressor,data,days.size(),bytes.data()+header,required,&written)&&written&&written<=required);
    bytes.resize(header+written);
    return bytes;
}
struct Handle {HANDLE h=INVALID_HANDLE_VALUE;~Handle(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}Handle()=default;Handle(const Handle&)=delete;};
std::string Hex(const auto& k){constexpr char d[]="0123456789abcdef";std::string s;for(auto b:k){s+=d[b>>4];s+=d[b&15];}return s;}
void Ordinary(HANDLE h,bool directory){BY_HANDLE_FILE_INFORMATION i{};Need(GetFileType(h)==FILE_TYPE_DISK&&GetFileInformationByHandle(h,&i)
    &&!(i.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)&&((i.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0)==directory&&(directory||i.nNumberOfLinks==1));}
void Root(const fs::path& p){Need(p.is_absolute()&&p.lexically_normal()==p&&p.root_name().native().size()==2);
    for(auto at=p;!at.empty();at=at.parent_path()){const auto a=GetFileAttributesW(at.c_str());Need(a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_DIRECTORY)&&!(a&FILE_ATTRIBUTE_REPARSE_POINT));if(at==at.parent_path())break;}}
void Directory(const fs::path& p){if(!CreateDirectoryW(p.c_str(),nullptr))Need(GetLastError()==ERROR_ALREADY_EXISTS);Root(p);}
std::string Utf8(const fs::path& p){const auto s=p.u8string();return {reinterpret_cast<const char*>(s.data()),s.size()};}
struct Fact {std::string path;std::uint64_t bytes=0;hostopening::Digest hash{};std::string stored;};
Fact ReadFile(const fs::path& source,std::string logical,const fs::path* destination=nullptr){
    Handle in;in.h=CreateFileW(source.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);Need(in.h!=INVALID_HANDLE_VALUE);Ordinary(in.h,false);
    LARGE_INTEGER size{};Need(GetFileSizeEx(in.h,&size)&&size.QuadPart>=0&&static_cast<std::uint64_t>(size.QuadPart)<=MaxFile);
    Handle out;if(destination){Root(destination->parent_path());out.h=CreateFileW(destination->c_str(),GENERIC_WRITE|FILE_READ_ATTRIBUTES,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_WRITE_THROUGH,nullptr);Need(out.h!=INVALID_HANDLE_VALUE);Ordinary(out.h,false);}
    BCRYPT_HASH_HANDLE hash=nullptr;Need(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&hash,nullptr,0,nullptr,0,0)>=0);
    struct Drop{BCRYPT_HASH_HANDLE h;~Drop(){BCryptDestroyHash(h);}}drop{hash};
    Fact f{std::move(logical),0,{}, {}};std::array<unsigned char,65536> buffer{};
    for(;;){DWORD count=0;Need(::ReadFile(in.h,buffer.data(),static_cast<DWORD>(buffer.size()),&count,nullptr));if(!count)break;
        Need(f.bytes<=MaxFile-count);f.bytes+=count;Need(BCryptHashData(hash,buffer.data(),count,0)>=0);
        if(destination){DWORD written=0;Need(WriteFile(out.h,buffer.data(),count,&written,nullptr)&&written==count);}}
    LARGE_INTEGER after{};Need(GetFileSizeEx(in.h,&after)&&after.QuadPart==size.QuadPart&&f.bytes==static_cast<std::uint64_t>(size.QuadPart));
    Need(BCryptFinishHash(hash,f.hash.data(),static_cast<ULONG>(f.hash.size()),0)>=0);if(destination)Need(FlushFileBuffers(out.h));return f;
}
void WriteNew(const fs::path& p,const std::string& bytes){Handle f;f.h=CreateFileW(p.c_str(),GENERIC_WRITE|FILE_READ_ATTRIBUTES,0,nullptr,CREATE_NEW,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_WRITE_THROUGH,nullptr);Need(f.h!=INVALID_HANDLE_VALUE);Ordinary(f.h,false);DWORD n=0;Need(bytes.size()<=16*1024*1024&&WriteFile(f.h,bytes.data(),static_cast<DWORD>(bytes.size()),&n,nullptr)&&n==bytes.size()&&FlushFileBuffers(f.h));}
struct sqlite3;struct sqlite3_backup;
struct Sqlite {
    HMODULE module=nullptr;int(*open)(const char*,sqlite3**,int,const char*)=nullptr;int(*close)(sqlite3*)=nullptr;
    int(*exec)(sqlite3*,const char*,int(*)(void*,int,char**,char**),void*,char**)=nullptr;
    sqlite3_backup*(*begin)(sqlite3*,const char*,sqlite3*,const char*)=nullptr;int(*step)(sqlite3_backup*,int)=nullptr;int(*finish)(sqlite3_backup*)=nullptr;
    template<class T>void Load(T& p,const char* n){p=reinterpret_cast<T>(GetProcAddress(module,n));Need(p!=nullptr);}
    Sqlite(){module=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);Need(module!=nullptr);try{Load(open,"sqlite3_open_v2");Load(close,"sqlite3_close_v2");Load(exec,"sqlite3_exec");Load(begin,"sqlite3_backup_init");Load(step,"sqlite3_backup_step");Load(finish,"sqlite3_backup_finish");}catch(...){FreeLibrary(module);module=nullptr;throw;}}
    ~Sqlite(){if(module)FreeLibrary(module);}
    std::vector<std::string> Query(const fs::path& file,const char* sql){
        struct Db{Sqlite& api;sqlite3* p=nullptr;~Db(){if(p)api.close(p);}}db{*this};
        const auto name=Utf8(file);Need(open(name.c_str(),&db.p,1,nullptr)==0);
        std::vector<std::string> row;
        const auto callback=[](void* value,int count,char** data,char**)->int{
            auto& out=*static_cast<std::vector<std::string>*>(value);
            if(!out.empty()||count<1||count>4||!data)return 1;
            for(int i=0;i<count;++i){if(!data[i]||strnlen(data[i],65)>64)return 1;out.emplace_back(data[i]);}return 0;
        };
        Need(exec(db.p,sql,callback,&row,nullptr)==0&&!row.empty());return row;
    }
    // Compare ordered, typed rows without loading a history into memory.
    // Every column in these fixed queries is integer text or hex.
    hostopening::Digest PlayerDigest(const fs::path& file,const char* sql){
        Root(file.parent_path());
        Handle input;
        input.h=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        Need(input.h!=INVALID_HANDLE_VALUE);
        Ordinary(input.h,false);
        struct Db{Sqlite& api;sqlite3* p=nullptr;~Db(){if(p)api.close(p);}}db{*this};
        Need(open(Utf8(file).c_str(),&db.p,1,nullptr)==0);
        BCRYPT_HASH_HANDLE hash=nullptr;
        Need(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&hash,nullptr,0,nullptr,0,0)>=0);
        struct Drop{BCRYPT_HASH_HANDLE h;~Drop(){BCryptDestroyHash(h);}}drop{hash};
        const auto row=[](void* context,int count,char** data,char**)->int{
            if(!data||count<1||count>8)return 1;
            for(int i=0;i<count;++i){
                if(!data[i])return 1;
                const auto length=strnlen(data[i],4097);
                if(length>4096||BCryptHashData(context,reinterpret_cast<PUCHAR>(data[i]),static_cast<ULONG>(length+1),0)<0)return 1;
            }
            return 0;
        };
        Need(exec(db.p,sql,row,hash,nullptr)==0);
        hostopening::Digest digest{};
        Need(BCryptFinishHash(hash,digest.data(),static_cast<ULONG>(digest.size()),0)>=0);
        return digest;
    }
    void Backup(const fs::path& source,const fs::path& destination,bool stock=false){
        // Reserve a new ordinary destination before SQLite can open it. No URI,
        // SQL identifier, path, pragma or query comes from a peer.
        Handle original;original.h=CreateFileW(source.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);Need(original.h!=INVALID_HANDLE_VALUE);Ordinary(original.h,false);
        WriteNew(destination,{});
        struct Db {Sqlite& api;sqlite3* p=nullptr;~Db(){if(p)api.close(p);}}in{*this},out{*this};
        const auto a=Utf8(source),b=Utf8(destination);Need(open(a.c_str(),&in.p,1,nullptr)==0&&open(b.c_str(),&out.p,2,nullptr)==0);
        Need(exec(out.p,"PRAGMA journal_mode=DELETE;PRAGMA synchronous=FULL;",nullptr,nullptr,nullptr)==0);
        auto* backup=begin(out.p,"main",in.p,"main");Need(backup!=nullptr);const auto code=step(backup,-1),ended=finish(backup);Need(code==101&&ended==0);
        // The immutable copy becomes usable only after publication. Never
        // resurrect a live, unconfirmed marker by loading a completed save.
        if(stock)Need(exec(out.p,"PRAGMA trusted_schema=OFF; DROP TABLE IF EXISTS pending_stock_save;",nullptr,nullptr,nullptr)==0);
        bool okay=false;const auto verify=[](void* value,int columns,char** data,char**)->int{if(columns==1&&data&&data[0]&&std::strcmp(data[0],"ok")==0)*static_cast<bool*>(value)=true;return 0;};
        Need(exec(out.p,"PRAGMA quick_check;",verify,&okay,nullptr)==0&&okay);
    }
};
void N(std::string& s,std::uint64_t n){for(unsigned i=0;i<8;++i)s+=static_cast<char>(n>>(i*8));}
void Text(std::string& s,std::string_view t){N(s,t.size());s+=t;}
}
struct Store::Impl {
    fs::path profile,game,root,cut;IdentityWriter identity;Result result;
    std::optional<hostcheckpoint::Source> source;std::optional<savewitness::Ticket> ticket;
    std::vector<Fact> files;std::set<std::string> names;std::uint64_t total=0;
    Impl(fs::path p,fs::path g,IdentityWriter writer):profile(std::move(p)),game(std::move(g)),root(profile/"world-checkpoints"),identity(std::move(writer)){}
    void Add(Fact f,std::string stored={}){Need(files.size()<MaxFiles&&f.bytes<=MaxTotal-total&&names.insert(f.path).second);f.stored=stored.empty()?"files/"+std::to_string(files.size()):std::move(stored);total+=f.bytes;files.push_back(std::move(f));}
    fs::path Target(const std::string& relative){const fs::path path(relative);Need(!path.empty()&&!path.is_absolute()&&path.lexically_normal()==path);
        for(const auto& part:path)Need(part!=".."&&part!=".");
        // Preserve the original relative name in the manifest, with a short
        // payload path. Nesting the entire profile under a generation folder
        // exceeds MAX_PATH for native asset-identity databases in this runner.
        const auto target=cut/"files"/std::to_string(files.size());Directory(target.parent_path());return target;}
    void Copy(const fs::path& from,const std::string& relative){const auto target=Target(relative);Add(ReadFile(from,relative,&target));}
};
Store::Store(fs::path profile,fs::path game,IdentityWriter writer):impl_(std::make_unique<Impl>(std::move(profile),std::move(game),std::move(writer))){}
Store::~Store()=default;
Result Store::Last()const noexcept{return impl_->result;}
void Store::Abandon()noexcept{if(impl_->result.code==Code::Staged){impl_->result.code=Code::Failed;impl_->result.stage="native_save_observation_failed";}}
Result Store::Stage(const hostcheckpoint::Source& source,const savewitness::Ticket& ticket,const std::string& publicDays)noexcept{auto& s=*impl_;try{
    if(s.result.code==Code::Staged)return {Code::Conflict,ticket.generation,"previous_cut_pending"};
    s.result={Code::Failed,ticket.generation,"validate_source"};Need(hostcheckpoint::Valid(source)&&source.receiptRevision.has_value()&&std::any_of(ticket.generation.begin(),ticket.generation.end(),[](auto b){return b!=0;}));Root(s.profile);Root(s.game);Need(s.identity!=nullptr);
    s.result.stage="new_checkpoint_cut";Directory(s.root);s.cut=s.root/Hex(ticket.generation);Need(CreateDirectoryW(s.cut.c_str(),nullptr));Root(s.cut);
    s.source=source;s.ticket=ticket;s.files.clear();s.names.clear();s.total=0;Sqlite sqlite;
    if(!publicDays.empty()){
        s.result.stage="snapshot_market_days";
        const auto logical=std::string("state/")+HistoryName;
        const auto target=s.Target(logical);
        WriteNew(target,PackDays(publicDays));
        s.Add(ReadFile(target,logical));
    }
    s.result.stage="snapshot_profile_state";
    for(fs::recursive_directory_iterator it(s.profile),end;it!=end;++it){
        const auto relative=it->path().lexically_relative(s.profile);const auto first=*relative.begin();
        if(relative==HistoryName)continue; // replaced by the current in-memory cut
        if(it->is_directory()){Root(it->path());if(first=="l"||first=="r"||first=="world-checkpoints")it.disable_recursion_pending();continue;}
        const auto name=it->path().filename().string();if(name=="world-resume.state"||name=="world-restore.pending"||name.ends_with(".lock")||name.ends_with("-wal")||name.ends_with("-shm")||name.ends_with("-journal"))continue;
        const auto logical="state/"+relative.generic_string();
        if(name.ends_with(".sqlite3")||name.ends_with(".sqlite")){const auto target=s.Target(logical);sqlite.Backup(it->path(),target,logical=="state/shared-stock-custody/"+Hex(source.world)+".sqlite3");s.Add(ReadFile(target,logical));}
        else s.Copy(it->path(),logical);
    }
    s.result.stage="snapshot_session_receipts";const auto receipt=s.game/"multiplayer-development"/(Hex(source.session)+".sqlite");
    const auto target=s.Target("network/receipts.sqlite");sqlite.Backup(receipt,target);s.Add(ReadFile(target,"network/receipts.sqlite"));
    s.result.stage="snapshot_private_identity";const auto identities=s.cut/"identity";Directory(identities);Need(s.identity(identities));
    for(const auto& file:fs::directory_iterator(identities)){Need(file.is_regular_file());const auto name="identity/"+file.path().filename().generic_string();s.Add(ReadFile(file.path(),name),name);}
    s.result={Code::Staged,ticket.generation,"awaiting_native_file_generation"};return s.result;
}catch(...){return s.result;}}
Result Store::Commit(const hostcheckpoint::Observation& observation,const fs::path& anchor)noexcept{auto& s=*impl_;try{
    if(!s.source||!s.ticket||observation.source!=*s.source||observation.ticket!=*s.ticket||s.result.code!=Code::Staged)return {Code::Conflict,observation.ticket.generation,"no_matching_staged_cut"};
    s.result.code=Code::Failed;s.result.stage="verified_native_anchor";
    const auto stored=hostcheckpoint::Lookup(anchor.parent_path(),observation.source.world,observation.row.sequence);
    Need(stored.code==hostcheckpoint::StoreCode::Stored&&stored.anchor&&stored.anchor->source==observation.source&&stored.anchor->row==observation.row
        &&stored.anchor->main.byteCount==observation.files.main.byteCount&&stored.anchor->main.expectedSha256==observation.files.main.expectedSha256
        &&stored.anchor->settings.expectedSha256==observation.files.settings.expectedSha256&&stored.anchor->index.expectedSha256==observation.files.index.expectedSha256);
    s.result.code=Code::Failed;s.result.stage="native_generation_files";
    const auto native=s.profile/"l"/"STONKS_9800";Root(native);
    const auto copy=[&](const std::string& name,const worldwitness::FileGeneration& expected){
        const auto logical="native/"+name;const auto target=s.Target(logical);const auto fact=ReadFile(native/fs::path(name),logical,&target);
        Need(fact.bytes==expected.byteCount&&fact.hash==expected.expectedSha256);s.Add(fact);
    };
    copy(observation.row.relativeMainPath,observation.files.main);copy("settings.ini",observation.files.settings);copy("savedb.9800",observation.files.index);
    s.Copy(anchor,"anchor.hca");
    for(const auto* extra:{"stonks.9800","skin_unlocks.9800"})if(fs::is_regular_file(native/extra))s.Copy(native/extra,std::string("native/")+extra);
    s.result.stage="publish_completed_cut";
    std::string manifest="MSWCP002";const auto put=[&](const auto& key){manifest.append(reinterpret_cast<const char*>(key.data()),key.size());};
    put(s.ticket->generation);put(s.source->world);put(s.source->session);const auto fingerprint=hostcheckpoint::Fingerprint(*s.source);Need(fingerprint.has_value());put(*fingerprint);N(manifest,s.files.size());
    for(const auto& f:s.files){Text(manifest,f.path);Text(manifest,f.stored);N(manifest,f.bytes);put(f.hash);}
    hostopening::Digest hash{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(manifest.data()),static_cast<ULONG>(manifest.size()),hash.data(),static_cast<ULONG>(hash.size()))>=0);put(hash);
    const auto temporary=s.cut/"COMMITTED.tmp",published=s.cut/"COMMITTED.wcb";WriteNew(temporary,manifest);Need(MoveFileExW(temporary.c_str(),published.c_str(),MOVEFILE_WRITE_THROUGH));
    s.result={Code::Committed,s.ticket->generation,"completed_native_and_database_cut"};return s.result;
}catch(...){return s.result;}}

namespace {
hostopening::Digest Hash(std::string_view bytes){hostopening::Digest out{};Need(bytes.size()<=16*1024*1024&&BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),out.data(),static_cast<ULONG>(out.size()))>=0);return out;}
std::string Blob(const fs::path& file,std::uint64_t maximum){
    Root(file.parent_path());Handle in;in.h=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);Need(in.h!=INVALID_HANDLE_VALUE);Ordinary(in.h,false);
    LARGE_INTEGER size{};Need(GetFileSizeEx(in.h,&size)&&size.QuadPart>=0&&static_cast<std::uint64_t>(size.QuadPart)<=maximum);
    std::string bytes(static_cast<std::size_t>(size.QuadPart),'\0');DWORD n=0;Need(::ReadFile(in.h,bytes.data(),static_cast<DWORD>(bytes.size()),&n,nullptr)&&n==bytes.size());return bytes;
}
struct Decoder {
    std::string_view body;std::size_t at=0;
    std::string_view Take(std::size_t n){Need(at<=body.size()&&n<=body.size()-at);const auto out=body.substr(at,n);at+=n;return out;}
    template<class T>void Key(T& key){const auto value=Take(key.size());std::memcpy(key.data(),value.data(),key.size());}
    std::uint64_t U(){const auto value=Take(8);std::uint64_t out=0;for(unsigned i=0;i<8;++i)out|=static_cast<std::uint64_t>(static_cast<unsigned char>(value[i]))<<(8*i);return out;}
    std::string String(std::size_t max){const auto size=U();Need(size&&size<=max);return std::string(Take(static_cast<std::size_t>(size)));}
};
std::string Fold(std::string value){for(auto& c:value)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return value;}
bool Relative(std::string_view value){
    if(value.empty()||value.size()>1024||value.front()=='/'||value.back()=='/')return false;
    std::size_t start=0;
    for(std::size_t i=0;i<=value.size();++i){
        if(i<value.size()){const auto c=value[i];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'||c=='/'))return false;if(c!='/')continue;}
        const auto part=value.substr(start,i-start);if(part.empty()||part=="."||part==".."||part.back()=='.'||part.size()>240)return false;
        const auto base=Fold(std::string(part.substr(0,part.find('.'))));
        if(base=="con"||base=="prn"||base=="aux"||base=="nul"||(base.size()==4&&(base.starts_with("com")||base.starts_with("lpt"))&&base[3]>='1'&&base[3]<='9'))return false;
        start=i+1;
    }return true;
}
bool Payload(std::string_view value){
    if(!Relative(value))return false;
    if(value.starts_with("files/")){const auto number=value.substr(6);unsigned n=MaxFiles;const auto r=std::from_chars(number.data(),number.data()+number.size(),n);return r.ec==std::errc{}&&r.ptr==number.data()+number.size()&&n<MaxFiles&&number==std::to_string(n);}
    return value.starts_with("identity/")&&value.find('/',9)==value.npos;
}
const File& Named(const Bundle& bundle,const std::string& name){const auto it=std::find_if(bundle.files.begin(),bundle.files.end(),[&](const auto& f){return f.logical==name;});Need(it!=bundle.files.end());return *it;}
fs::path PayloadPath(const Bundle& bundle,const File& file){const auto out=bundle.directory/fs::path(file.stored);Root(out.parent_path());return out;}
std::uint64_t Number(std::string_view value){std::uint64_t n=0;const auto r=std::from_chars(value.data(),value.data()+value.size(),n);Need(r.ec==std::errc{}&&r.ptr==value.data()+value.size()&&n<=hostopening::MaxExactId);return n;}
template<class Path>void Databases(const Bundle& bundle,Path path){
    Sqlite sqlite;for(const auto& file:bundle.files)if(file.logical.ends_with(".sqlite3")||file.logical.ends_with(".sqlite"))Need(sqlite.Query(path(file),"PRAGMA quick_check;")==std::vector<std::string>{"ok"});
    const auto& source=bundle.anchor.source;Need(source.receiptRevision.has_value());
    const auto receipt=sqlite.Query(path(Named(bundle,"network/receipts.sqlite")),"SELECT lower(hex(session)),world_revision FROM metadata WHERE singleton=1;");
    Need(receipt.size()==2&&receipt[0]==Hex(source.session)&&Number(receipt[1])==*source.receiptRevision);
    const auto custody=sqlite.Query(path(Named(bundle,"state/shared-stock-custody/"+Hex(source.world)+".sqlite3")),"SELECT lower(hex(id)),lower(hex(host)),revision,market_revision FROM world WHERE singleton=1;");
    Need(custody.size()==4&&custody[0]==Hex(source.world)&&custody[1]==Hex(source.host)&&Number(custody[2])==source.custodyRevision&&Number(custody[3])==source.marketRevision);
}
struct WipeRecord {hostsession::Result& value;~WipeRecord(){if(value.record)for(auto& credential:value.record->guests)SecureZeroMemory(credential.key.data(),credential.key.size());}};
bool SameIdentity(const hostsession::Record& a,const hostsession::Record& b){if(a.session!=b.session||a.host!=b.host||a.guests.size()!=b.guests.size())return false;for(std::size_t i=0;i<a.guests.size();++i)if(a.guests[i].identity!=b.guests[i].identity||a.guests[i].key!=b.guests[i].key)return false;return true;}
void CopyChecked(const Bundle& bundle,const File& file,const fs::path& target){Root(target.parent_path());const auto fact=ReadFile(PayloadPath(bundle,file),file.logical,&target);Need(fact.bytes==file.bytes&&fact.hash==file.hash);}
std::string AnchorName(const Bundle& bundle){return Hex(bundle.anchor.source.world)+"-"+std::to_string(bundle.anchor.row.sequence)+".hca";}
fs::path Installed(const fs::path& profile,const fs::path& network,const Bundle& bundle,const File& file){
    if(file.logical.starts_with("state/"))return profile/fs::path(file.logical.substr(6));
    if(file.logical.starts_with("native/"))return profile/"l"/"STONKS_9800"/fs::path(file.logical.substr(7));
    if(file.logical=="network/receipts.sqlite")return network/(Hex(bundle.anchor.source.session)+".sqlite");
    Need(file.logical=="anchor.hca");return profile/"host-checkpoints"/AnchorName(bundle);
}
// Market ticks alone can advance both databases between saves. A changed
// player revision, incarnation, grant or allocation requires a matching cut.
void CheckPlayerRecords(const Bundle& bundle,const fs::path& profile,const fs::path& network){
    Sqlite sqlite;
    const auto compare=[&](const File& file,const char* sql){
        const auto live=Installed(profile,network,bundle,file);
        if(!fs::exists(live))return; // Recovery from a missing database.
        Need(sqlite.PlayerDigest(live,sql)==sqlite.PlayerDigest(PayloadPath(bundle,file),sql));
    };
    const auto& custody=Named(bundle,"state/shared-stock-custody/"+Hex(bundle.anchor.source.world)+".sqlite3");
    const auto live=Installed(profile,network,bundle,custody);
    const auto saved=PayloadPath(bundle,custody);
    constexpr auto holdings=
        "SELECT 1,hex(id),incarnation,revision FROM players ORDER BY id;"
        "SELECT 2,hex(player),hex(issuer),generation,quantity FROM positions ORDER BY player,issuer;";
    if(fs::exists(live)&&sqlite.PlayerDigest(live,holdings)!=sqlite.PlayerDigest(saved,holdings)){
        const auto& source=bundle.anchor.source;
        Need(custody::Store::OnlyUnconfirmedStock(live,saved,source.world,source.session));
    }
    const auto& receipts=Named(bundle,"network/receipts.sqlite");
    compare(receipts,
        "SELECT 3,hex(player),incarnation,cash,retired,hex(policy) FROM character_grants ORDER BY player,incarnation;");
    if(!fs::exists(live))return;
    const auto propertyRecords=[&](const fs::path& file){
        const auto version=sqlite.Query(file,"PRAGMA user_version;");
        return sqlite.PlayerDigest(file,Number(version.at(0))>=5
            ?"SELECT 4,hex(id),hex(player),incarnation,hex(fingerprint),state,release FROM property_allocations ORDER BY id;"
            :"SELECT 0 WHERE 0;");
    };
    Need(propertyRecords(live)==propertyRecords(PayloadPath(bundle,custody)));
}
bool Reserved(std::string_view value){const auto name=Fold(std::string(value));return name=="mp-profile.json"||name=="mp-profile.lock"||name=="world-checkpoints"||name=="world-restore.pending";}
void Tree(const fs::path& path){const auto a=GetFileAttributesW(path.c_str());Need(a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_REPARSE_POINT));if(a&FILE_ATTRIBUTE_DIRECTORY){Root(path);for(const auto& item:fs::recursive_directory_iterator(path)){const auto flags=GetFileAttributesW(item.path().c_str());Need(flags!=INVALID_FILE_ATTRIBUTES&&!(flags&FILE_ATTRIBUTE_REPARSE_POINT));if(!(flags&FILE_ATTRIBUTE_DIRECTORY))ReadFile(item.path(),{});}}else ReadFile(path,{});}
void PrivateDirectory(const fs::path& path,const fs::path& model){
    Root(path.parent_path());DWORD size=0;GetFileSecurityW(model.c_str(),DACL_SECURITY_INFORMATION,nullptr,0,&size);Need(size&&size<65536);
    std::vector<unsigned char> descriptor(size);Need(GetFileSecurityW(model.c_str(),DACL_SECURITY_INFORMATION,reinterpret_cast<PSECURITY_DESCRIPTOR>(descriptor.data()),size,&size));
    SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES),descriptor.data(),FALSE};Need(CreateDirectoryW(path.c_str(),&attributes));Root(path);
}
struct Move {bool network=false,hadOld=false,hasNew=false;std::string name;};
struct Plan {hostopening::Key world{},generation{};hostopening::Digest fingerprint{};std::string archive;std::vector<Move> moves;};
std::string Encode(const Plan& plan){std::string bytes="MSWRST01";const auto key=[&](const auto& value){bytes.append(reinterpret_cast<const char*>(value.data()),value.size());};key(plan.world);key(plan.generation);key(plan.fingerprint);Text(bytes,plan.archive);N(bytes,plan.moves.size());for(const auto& move:plan.moves){N(bytes,move.network?1:0);N(bytes,move.hadOld?1:0);N(bytes,move.hasNew?1:0);Text(bytes,move.name);}key(Hash(bytes));return bytes;}
Plan DecodePlan(std::string_view bytes){Need(bytes.size()>104&&bytes.size()<=16384);const auto body=bytes.substr(0,bytes.size()-32);const auto digest=Hash(body);Need(std::memcmp(digest.data(),bytes.data()+body.size(),32)==0);Decoder d{body};Need(d.Take(8)=="MSWRST01");Plan out;d.Key(out.world);d.Key(out.generation);d.Key(out.fingerprint);out.archive=d.String(18);Need(out.archive.size()==18&&out.archive.starts_with("r-")&&std::all_of(out.archive.begin()+2,out.archive.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');}));const auto count=d.U();Need(count&&count<=128);std::set<std::string> names;
    for(std::uint64_t i=0;i<count;++i){const auto net=d.U(),old=d.U(),fresh=d.U();Need(net<=1&&old<=1&&fresh<=1);auto name=d.String(240);Need(Relative(name)&&name.find('/')==name.npos&&(!Reserved(name))&&names.insert(std::to_string(net)+Fold(name)).second);out.moves.push_back({net!=0,old!=0,fresh!=0,std::move(name)});}Need(d.at==body.size());return out;
}
void Apply(const fs::path& profile,const fs::path& network,const fs::path& archive,const Plan& plan){
    Root(profile);Root(network);Root(archive);
    for(const auto& move:plan.moves){
        const auto parent=move.network?network:profile,oldParent=archive/(move.network?"on":"o"),newParent=archive/(move.network?"nn":"n");
        Root(parent);Root(oldParent);Root(newParent);const auto live=parent/move.name,old=oldParent/move.name,fresh=newParent/move.name;
        // Every directory move is between these verified absolute parents.
        Need(live.parent_path()==parent&&old.parent_path()==oldParent&&fresh.parent_path()==newParent);
        if(move.hadOld&&!fs::exists(old)){Need(fs::exists(live));Tree(live);Need(MoveFileExW(live.c_str(),old.c_str(),MOVEFILE_WRITE_THROUGH));}
        if(move.hasNew){if(fs::exists(fresh)){Need(!fs::exists(live));Tree(fresh);Need(MoveFileExW(fresh.c_str(),live.c_str(),MOVEFILE_WRITE_THROUGH));}else Need(fs::exists(live));}
        else Need(!fs::exists(live));
    }
}
}

static ReadResult ReadCandidate(const fs::path& cut,const hostopening::Key& expectedWorld,
                                const Bundle* best)noexcept{ReadResult result;try{
    result.code=ReadCode::Invalid;result.stage="checkpoint_directory";Root(cut);
    const auto marker=cut/"COMMITTED.wcb";if(!fs::exists(marker))return {ReadCode::Missing,"completed_marker_missing",{}, {}};
    result.stage="manifest";const auto bytes=Blob(marker,16*1024*1024);Need(bytes.size()>=128);const auto body=std::string_view(bytes).substr(0,bytes.size()-32);const auto checksum=Hash(body);Need(std::memcmp(checksum.data(),bytes.data()+body.size(),32)==0);
    Bundle bundle;bundle.directory=cut;bundle.manifestHash=Hash(bytes);hostopening::Key world{},session{};hostopening::Digest sourceFingerprint{};Decoder d{body};Need(d.Take(8)=="MSWCP002");d.Key(bundle.generation);d.Key(world);d.Key(session);d.Key(sourceFingerprint);Need(world==expectedWorld&&cut.filename()==Hex(bundle.generation));const auto count=d.U();Need(count&&count<=MaxFiles);
    std::set<std::string> logical,stored;std::uint64_t total=0;
    for(std::uint64_t i=0;i<count;++i){File file;file.logical=d.String(1024);file.stored=d.String(256);file.bytes=d.U();d.Key(file.hash);Need(Relative(file.logical)&&Payload(file.stored)&&file.bytes<=MaxFile&&file.bytes<=MaxTotal-total&&logical.insert(Fold(file.logical)).second&&stored.insert(Fold(file.stored)).second);total+=file.bytes;bundle.files.push_back(std::move(file));}Need(d.at==body.size());
    result.stage="native_anchor";
    const auto& anchorFile=Named(bundle,"anchor.hca");
    const auto anchorBytes=Blob(PayloadPath(bundle,anchorFile),65536);
    Need(anchorBytes.size()==anchorFile.bytes&&Hash(anchorBytes)==anchorFile.hash);
    const auto anchor=hostcheckpoint::DecodeArchive(anchorBytes);
    Need(anchor.code==hostcheckpoint::StoreCode::Stored&&anchor.anchor);
    bundle.anchor=*anchor.anchor;
    const auto& source=bundle.anchor.source;
    Need(source.world==world&&source.session==session&&hostcheckpoint::Fingerprint(source)==sourceFingerprint&&source.receiptRevision);
    // Sequence may rule out an older candidate, never authorize one. Keep
    // full file, SQLite and identity checks for every potential selection.
    if(best&&bundle.anchor.row.sequence<=best->anchor.row.sequence)
        return {ReadCode::Missing,"not_newer",{},{}};
    result.stage="payload_hashes";for(const auto& file:bundle.files){
        if(&file==&anchorFile)continue;
        const auto actual=ReadFile(PayloadPath(bundle,file),file.logical);
        Need(actual.bytes==file.bytes&&actual.hash==file.hash);
    }
    const auto identity="identity/"+Hex(session)+".host";
    for(const auto& file:bundle.files){const auto& name=file.logical;if(name.starts_with("state/")){const auto relative=name.substr(6),first=relative.substr(0,relative.find('/'));Need(!Reserved(first)||relative=="mp-profile.json");Need(Fold(first)!="l"&&Fold(first)!="r"&&!name.ends_with(".lock")&&!name.ends_with("-wal")&&!name.ends_with("-shm")&&!name.ends_with("-journal"));}
        else Need(name=="anchor.hca"||name=="network/receipts.sqlite"||name==identity||name=="native/"+bundle.anchor.row.relativeMainPath||name=="native/settings.ini"||name=="native/savedb.9800"||name=="native/stonks.9800"||name=="native/skin_unlocks.9800");
        Need(name.starts_with("identity/")?file.stored==name:file.stored.starts_with("files/"));}
    Named(bundle,"state/mp-profile.json");Named(bundle,identity);
    const auto native=[&](const std::string& name,const worldwitness::FileGeneration& expected){const auto& f=Named(bundle,"native/"+name);Need(f.bytes==expected.byteCount&&f.hash==expected.expectedSha256);};
    native(bundle.anchor.row.relativeMainPath,bundle.anchor.main);native("settings.ini",bundle.anchor.settings);native("savedb.9800",bundle.anchor.index);
    result.stage="snapshot_databases";Databases(bundle,[&](const File& file){return PayloadPath(bundle,file);});
    result.stage="encrypted_host_identity";auto host=hostsession::Load(cut/"identity",session);WipeRecord wipe{host};Need(host.code==hostsession::Code::Loaded&&host.record&&host.record->host==source.host);
    result.code=ReadCode::Verified;result.stage="verified_complete_cut";result.bundle=std::move(bundle);return result;
}catch(...){return result;}}

std::optional<std::string> ReadDayHistory(const fs::path& profile)noexcept{try{
    const auto path=profile/HistoryName;
    if(!fs::exists(path))return std::string{}; // pre-history checkpoint
    auto packed=Blob(path,MaxPacked);
    Need(packed.size()>12&&packed.starts_with("MSDAY001"));
    std::uint32_t size=0;
    std::memcpy(&size,packed.data()+8,4);
    Need(size&&size<=MaxHistory);
    std::string days(size,'\0');
    DECOMPRESSOR_HANDLE decompressor{};
    Need(CreateDecompressor(COMPRESS_ALGORITHM_XPRESS_HUFF,nullptr,&decompressor));
    SIZE_T actual=0;
    const auto ok=Decompress(decompressor,packed.data()+12,packed.size()-12,days.data(),days.size(),&actual);
    CloseDecompressor(decompressor);
    Need(ok&&actual==size);
    return days;
}catch(...){return {};}}
ReadResult Read(const fs::path& cut,const hostopening::Key& world)noexcept{
    return ReadCandidate(cut,world,nullptr);
}
std::optional<Bundle> Latest(const fs::path& directory,const hostopening::Key& world,
                             const std::function<bool(const Bundle&)>& eligible){
    Root(directory);
    std::optional<Bundle> best;
    for(const auto& entry:fs::directory_iterator(directory)){
        if(!entry.is_directory()||entry.path().filename().native().size()!=32)continue;
        auto result=ReadCandidate(entry.path(),world,best?&*best:nullptr);
        if(result.code==ReadCode::Verified&&result.bundle&&eligible(*result.bundle))
            best=std::move(result.bundle);
    }
    return best;
}
ReadResult Restore(const fs::path& profile,const fs::path& game,const hostopening::Key& world,const hostopening::Key& generation)noexcept{
    ReadResult result;try{
        result.stage="trusted_roots";Root(profile);Root(game);const auto cut=profile/"world-checkpoints"/Hex(generation);
        const auto verified=Read(cut,world);if(verified.code!=ReadCode::Verified||!verified.bundle)return verified;const auto& bundle=*verified.bundle;
        result.stage="exclusive_profile";Handle lock;lock.h=CreateFileW((profile/"mp-profile.lock").c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);if(lock.h==INVALID_HANDLE_VALUE)return {ReadCode::Busy,"profile_is_active",{}, {}};Ordinary(lock.h,false);
        result.stage="same_profile_manifest";const auto& manifest=Named(bundle,"state/mp-profile.json");const auto current=ReadFile(profile/"mp-profile.json",{});Need(current.bytes==manifest.bytes&&current.hash==manifest.hash);
        const auto network=game/"multiplayer-development",identities=network/"host-sessions";Directory(network);Directory(identities);
        result.stage="existing_host_identity";auto identity=hostsession::Load(cut/"identity",bundle.anchor.source.session);WipeRecord identityWipe{identity};Need(identity.code==hostsession::Code::Loaded&&identity.record);
        auto existing=hostsession::Load(identities,identity.record->session);WipeRecord existingWipe{existing};
        if(existing.code==hostsession::Code::StorageFailure)return {ReadCode::Busy,"host_identity_unavailable",{}, {}};
        if(existing.code==hostsession::Code::Missing)Need(hostsession::Store(identities,*identity.record).code==hostsession::Code::Stored);
        else Need(existing.code==hostsession::Code::Loaded&&existing.record&&SameIdentity(*existing.record,*identity.record));
        auto lease=hostsession::Lease::Acquire(identities,identity.record->session);if(!lease)return {ReadCode::Busy,"host_session_is_active",{}, {}};
        const auto pending=profile/"world-restore.pending";Plan plan;fs::path archive;
        if(fs::exists(pending)){
            result.stage="resume_interrupted_transaction";plan=DecodePlan(Blob(pending,16384));Need(plan.world==world&&plan.generation==generation&&plan.fingerprint==bundle.manifestHash);archive=profile.parent_path()/plan.archive;Root(archive);
        }else{
            result.stage="player_records_differ_from_cut";
            CheckPlayerRecords(bundle,profile,network);
            result.stage="stage_complete_cut";hostopening::Key nonce{};Need(BCryptGenRandom(nullptr,nonce.data(),static_cast<ULONG>(nonce.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0);plan.world=world;plan.generation=generation;plan.fingerprint=bundle.manifestHash;plan.archive="r-"+Hex(nonce).substr(0,16);archive=profile.parent_path()/plan.archive;PrivateDirectory(archive,profile);
            for(const auto* part:{"n","o","nn","on"})Directory(archive/part);
            const auto fresh=archive/"n",freshNetwork=archive/"nn";Directory(fresh/"l");Directory(fresh/"r");Directory(fresh/"l"/"STONKS_9800");Directory(fresh/"host-checkpoints");Directory(fresh/"host-day-history");
            for(const auto& file:bundle.files){if(file.logical.starts_with("identity/")||file.logical=="state/mp-profile.json"||file.logical=="state/world-timeline.tag")continue;const auto to=Installed(fresh,freshNetwork,bundle,file);fs::create_directories(to.parent_path());Root(to.parent_path());CopyChecked(bundle,file,to);}
            std::string resume="MSWRES01";for(const auto* key:{&world,&generation})resume.append(reinterpret_cast<const char*>(key->data()),key->size());resume.append(reinterpret_cast<const char*>(bundle.manifestHash.data()),bundle.manifestHash.size());const auto resumeHash=Hash(resume);resume.append(reinterpret_cast<const char*>(resumeHash.data()),resumeHash.size());WriteNew(fresh/"world-resume.state",resume);
            WriteNew(fresh/"world-timeline.tag",std::string("MSWTIM01")+Hex(world)+plan.archive);
            std::set<std::string> components;for(const auto& item:fs::directory_iterator(profile)){const auto name=item.path().filename().string();Need(Relative(name)&&name.find('/')==name.npos);if(!Reserved(name))components.insert(name);}
            for(const auto& item:fs::directory_iterator(fresh))components.insert(item.path().filename().string());
            for(const auto& name:components){const bool old=fs::exists(profile/name),next=fs::exists(fresh/name);if(old)Tree(profile/name);plan.moves.push_back({false,old,next,name});}
            const auto session=Hex(bundle.anchor.source.session)+".sqlite";for(const auto& name:{session,session+"-wal",session+"-shm",session+"-journal"})plan.moves.push_back({true,fs::exists(network/name),name==session,name});
            Need(plan.moves.size()<=128);const auto temporary=archive/"pending.tmp";WriteNew(temporary,Encode(plan));Need(MoveFileExW(temporary.c_str(),pending.c_str(),MOVEFILE_WRITE_THROUGH));
        }
        result.archive=archive;result.stage="apply_complete_transaction";Apply(profile,network,archive,plan);
        result.stage="verify_installed_cut";for(const auto& file:bundle.files)if(!file.logical.starts_with("identity/")&&file.logical!="state/world-timeline.tag"){const auto actual=ReadFile(Installed(profile,network,bundle,file),{});Need(actual.bytes==file.bytes&&actual.hash==file.hash);}
        Databases(bundle,[&](const File& file){return Installed(profile,network,bundle,file);});
        result.stage="commit_complete_transaction";Need(MoveFileExW(pending.c_str(),(archive/"completed.plan").c_str(),MOVEFILE_WRITE_THROUGH));
        result.code=ReadCode::Restored;result.stage="cold_cut_restored_listener_not_started";result.bundle=bundle;return result;
    }catch(...){return result;}
}
std::optional<Bundle> ResumeCut(const fs::path& profile)noexcept{try{
    Root(profile);if(fs::exists(profile/"world-restore.pending"))return {};
    const auto bytes=Blob(profile/"world-resume.state",104);Need(bytes.size()==104);const auto body=std::string_view(bytes).substr(0,72),saved=std::string_view(bytes).substr(72);const auto digest=Hash(body);Need(std::memcmp(digest.data(),saved.data(),32)==0);
    Decoder d{body};Need(d.Take(8)=="MSWRES01");hostopening::Key world{},generation{};hostopening::Digest fingerprint{};d.Key(world);d.Key(generation);d.Key(fingerprint);
    const auto cut=Read(profile/"world-checkpoints"/Hex(generation),world);Need(cut.code==ReadCode::Verified&&cut.bundle&&cut.bundle->manifestHash==fingerprint);return cut.bundle;
}catch(...){return {};}}
}
