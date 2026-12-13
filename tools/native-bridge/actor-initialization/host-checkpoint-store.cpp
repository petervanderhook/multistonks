#include "host-checkpoint-store.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace stonks::hostcheckpoint {
namespace {
constexpr std::size_t MaxBytes=65536;
struct Handle {HANDLE h=INVALID_HANDLE_VALUE;~Handle(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}Handle()=default;Handle(const Handle&)=delete;};
void Need(bool yes){if(!yes)throw 1;}
template<class T>bool Nonzero(const T& a){return std::any_of(a.begin(),a.end(),[](auto b){return b!=0;});}
hostopening::Digest Hash(std::string_view b){Need(b.size()<=MaxBytes);hostopening::Digest hash{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(b.data())),static_cast<ULONG>(b.size()),hash.data(),static_cast<ULONG>(hash.size()))>=0);return hash;}
bool Ordinary(HANDLE file,bool directory){BY_HANDLE_FILE_INFORMATION i{};return GetFileInformationByHandle(file,&i)&&!(i.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)&&((i.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0)==directory&&(directory||i.nNumberOfLinks==1);}
bool Root(const std::filesystem::path& root,Handle& held){
    if(!root.is_absolute()||root.lexically_normal()!=root)return false;
    for(auto p=root;!p.empty();p=p.parent_path()){const auto a=GetFileAttributesW(p.c_str());if(a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT)||!(a&FILE_ATTRIBUTE_DIRECTORY))return false;if(p==p.parent_path())break;}
    held.h=CreateFileW(root.c_str(),FILE_LIST_DIRECTORY,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);return held.h!=INVALID_HANDLE_VALUE&&Ordinary(held.h,true);
}
std::filesystem::path File(const std::filesystem::path& root,const hostopening::Key& world,std::uint64_t sequence){constexpr char h[]="0123456789abcdef";std::string n;for(auto b:world){n+=h[b>>4];n+=h[b&15];}return root/(n+"-"+std::to_string(sequence)+".hca");}
bool Shape(const Anchor& a){const auto file=[](const auto& f){return f.byteCount&&f.byteCount<=64*1024*1024&&Nonzero(f.expectedSha256);};
    return Valid(a.source)&&a.row.slot==a.source.slot&&(a.row.prefix=="auto"||a.row.prefix=="manual"||a.row.prefix=="quick")
        &&a.row.index<=hostopening::MaxExactId&&a.row.sequence<=hostopening::MaxExactId
        &&a.row.relativeMainPath==a.source.slot+"/"+a.row.prefix+"_"+std::to_string(a.row.index)+".save"
        &&file(a.main)&&file(a.settings)&&file(a.index);
}
void U(std::string& b,std::uint64_t n){for(unsigned i=0;i<8;++i)b+=static_cast<char>(n>>(8*i));}
void Text(std::string& b,std::string_view s){U(b,s.size());b+=s;}
std::string Encode(const Anchor& a){Need(Shape(a));std::string b=a.source.receiptRevision?"NCHANCH2":"NCHANCH1";const auto key=[&](const auto& v){b.append(reinterpret_cast<const char*>(v.data()),v.size());};const auto& s=a.source;
    key(s.world);key(s.session);key(s.host);key(s.openingReceipt);key(s.openingFingerprint);
    for(const auto n:{s.creationEpoch,s.configurationRevision,s.custodyRevision,s.marketRevision,static_cast<std::uint64_t>(s.controller),static_cast<std::uint64_t>(s.edition)})U(b,n);
    if(s.receiptRevision)U(b,*s.receiptRevision);
    Text(b,s.slot);Text(b,s.worldState);Text(b,a.row.slot);Text(b,a.row.prefix);Text(b,a.row.relativeMainPath);U(b,a.row.index);U(b,a.row.sequence);
    for(const auto* f:{&a.main,&a.settings,&a.index}){U(b,f->byteCount);key(f->expectedSha256);}const auto digest=Hash(b);key(digest);Need(b.size()<=MaxBytes);return b;
}
Anchor Decode(std::string_view bytes){Need(bytes.size()>=40&&bytes.size()<=MaxBytes&&(bytes.substr(0,8)=="NCHANCH1"||bytes.substr(0,8)=="NCHANCH2"));const bool v2=bytes.substr(0,8)=="NCHANCH2";const auto body=bytes.substr(0,bytes.size()-32);Anchor a;const auto digest=Hash(body);Need(std::memcmp(digest.data(),bytes.data()+body.size(),32)==0);a.fingerprint=digest;std::size_t p=8;
    const auto take=[&](std::size_t n){Need(n<=body.size()-p);const auto r=body.substr(p,n);p+=n;return r;};
    const auto key=[&](auto& out){const auto v=take(out.size());std::memcpy(out.data(),v.data(),v.size());};
    const auto u=[&](){const auto v=take(8);std::uint64_t n=0;for(unsigned i=0;i<8;++i)n|=static_cast<std::uint64_t>(static_cast<unsigned char>(v[i]))<<(8*i);Need(n<=hostopening::MaxExactId);return n;};
    const auto text=[&](std::size_t max){const auto n=u();Need(n<=max);return std::string(take(static_cast<std::size_t>(n)));};auto& s=a.source;
    key(s.world);key(s.session);key(s.host);key(s.openingReceipt);key(s.openingFingerprint);
    s.creationEpoch=u();s.configurationRevision=u();s.custodyRevision=u();s.marketRevision=u();const auto controller=u();Need(controller<=INT32_MAX);s.controller=static_cast<std::int64_t>(controller);const auto edition=u();Need(edition==1||edition==2);s.edition=static_cast<hostopening::Edition>(edition);
    if(v2)s.receiptRevision=u();s.slot=text(12);s.worldState=text(57344);a.row.slot=text(12);a.row.prefix=text(6);a.row.relativeMainPath=text(64);a.row.index=u();a.row.sequence=u();for(auto* f:{&a.main,&a.settings,&a.index}){f->byteCount=u();key(f->expectedSha256);}Need(p==body.size()&&Shape(a));return a;
}
Stored Read(const std::filesystem::path& path,const hostopening::Key& world,std::uint64_t sequence){Handle file;file.h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file.h==INVALID_HANDLE_VALUE)return {GetLastError()==ERROR_FILE_NOT_FOUND?StoreCode::Missing:StoreCode::StorageFailure,{}};
    LARGE_INTEGER n{};if(!Ordinary(file.h,false)||!GetFileSizeEx(file.h,&n)||n.QuadPart<=0||n.QuadPart>MaxBytes)return {StoreCode::Corrupt,{}};
    std::string b(static_cast<std::size_t>(n.QuadPart),'\0');DWORD read=0;if(!ReadFile(file.h,b.data(),static_cast<DWORD>(b.size()),&read,nullptr)||read!=b.size())return {};
    try{auto a=Decode(b);if(a.source.world!=world||a.row.sequence!=sequence)return {StoreCode::Corrupt,{}};return {StoreCode::Stored,std::move(a)};}catch(...){return {StoreCode::Corrupt,{}};}
}
}
Stored Lookup(const std::filesystem::path& root,const hostopening::Key& world,std::uint64_t sequence)noexcept{try{
    if(!Nonzero(world)||sequence>hostopening::MaxExactId)return {StoreCode::InvalidInput,{}};Handle directory;if(!Root(root,directory))return {};return Read(File(root,world,sequence),world,sequence);
}catch(...){return {};}}
Stored DecodeArchive(std::string_view bytes)noexcept{try{return {StoreCode::Stored,Decode(bytes)};}catch(...){return {StoreCode::Corrupt,{}};}}
Stored Persist(const std::filesystem::path& root,const Observation& o)noexcept{try{
    const auto& f=o.boundaries;
    if(!o.captureSerial||o.captureSerial>hostopening::MaxExactId||o.nativeResumeProven||o.crashRecoveryComplete
        ||!f.armed||f.failed||!f.saveEntered||!f.saveReturned||!f.rowBound||!f.serializationBound||!f.worldJobBound||!f.worldHandlerReturned||!f.commitReturned||!f.indexJobBound||!f.indexHandlerReturned||!f.indexQueueIdle
        ||o.files.code!=savewitness::Code::FileGenerationMatched||!o.files.nativeRowWitnessBound||!o.files.fileSetGenerationsMatched
        ||o.files.ticket!=o.ticket||o.files.worldJobId!=o.commit.worldJobId||o.files.indexJobId!=o.commit.indexJobId||o.row!=o.commit.pendingBeforeCommit)return {StoreCode::InvalidInput,{}};
    Anchor a{o.source,o.row,o.files.main,o.files.settings,o.files.index,{}};if(!Shape(a))return {StoreCode::InvalidInput,{}};
    const auto bytes=Encode(a);a.fingerprint=Hash(std::string_view(bytes).substr(0,bytes.size()-32));Handle directory;if(!Root(root,directory))return {};
    const auto path=File(root,a.source.world,a.row.sequence);Handle file;file.h=CreateFileW(path.c_str(),GENERIC_WRITE|FILE_READ_ATTRIBUTES,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_WRITE_THROUGH|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file.h==INVALID_HANDLE_VALUE){if(GetLastError()!=ERROR_FILE_EXISTS)return {};auto old=Read(path,a.source.world,a.row.sequence);if(old.code!=StoreCode::Stored||!old.anchor)return old;return {old.anchor->fingerprint==a.fingerprint?StoreCode::Duplicate:StoreCode::Conflict,std::move(old.anchor)};}
    DWORD wrote=0;if(!Ordinary(file.h,false)||!WriteFile(file.h,bytes.data(),static_cast<DWORD>(bytes.size()),&wrote,nullptr)||wrote!=bytes.size()||!FlushFileBuffers(file.h))return {};
    return {StoreCode::Stored,std::move(a)};
}catch(...){return {};}}
}
