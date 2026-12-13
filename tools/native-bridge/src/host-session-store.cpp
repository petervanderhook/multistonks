#include "host-session-store.hpp"
#include <windows.h>
#include <wincrypt.h>
#include <algorithm>
#include <cstring>
#include <span>
#pragma comment(lib,"crypt32.lib")

namespace stonks::hostsession {
namespace {
template<class T>bool Nonzero(const T& v){return std::any_of(v.begin(),v.end(),[](auto b){return b!=0;});}
struct Handle {HANDLE value=INVALID_HANDLE_VALUE;~Handle(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}Handle()=default;Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;};
struct Bytes {std::vector<unsigned char> value;~Bytes(){if(!value.empty())SecureZeroMemory(value.data(),value.size());}};
struct Blob {DATA_BLOB value{};~Blob(){if(value.pbData){SecureZeroMemory(value.pbData,value.cbData);LocalFree(value.pbData);}}};
constexpr unsigned char Magic[]{'N','C','H','S','1',0,0,0};
constexpr unsigned char Entropy[]{'M','u','l','t','i','S','t','o','n','k','s','H','o','s','t','1'};
constexpr DWORD MaxCipherBytes=4096+48*transport::MaxPlayerConnections;
bool Ordinary(HANDLE file,bool directory){BY_HANDLE_FILE_INFORMATION i{};return GetFileInformationByHandle(file,&i)&&!(i.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)&&((i.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0)==directory;}
bool Root(const std::filesystem::path& root,Handle& held){
    if(!root.is_absolute()||root.lexically_normal()!=root)return false;
    for(auto p=root;!p.empty();p=p.parent_path()){
        const auto a=GetFileAttributesW(p.c_str());if(a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT)||!(a&FILE_ATTRIBUTE_DIRECTORY))return false;
        if(p==p.parent_path())break;
    }
    held.value=CreateFileW(root.c_str(),FILE_LIST_DIRECTORY,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    return held.value!=INVALID_HANDLE_VALUE&&Ordinary(held.value,true);
}
std::filesystem::path File(const std::filesystem::path& root,const transport::SessionId& key){
    constexpr char h[]="0123456789abcdef";std::string name;for(auto b:key){name+=h[b>>4];name+=h[b&15];}return root/(name+".host");
}
DATA_BLOB View(std::span<const unsigned char> b){return {static_cast<DWORD>(b.size()),const_cast<unsigned char*>(b.data())};}
}
bool Valid(const Record& r)noexcept{
    if(!Nonzero(r.session)||!Nonzero(r.host)||r.guests.empty()||r.guests.size()>transport::MaxPlayerConnections)return false;
    for(std::size_t i=0;i<r.guests.size();++i){const auto& c=r.guests[i];if(!Nonzero(c.identity)||!Nonzero(c.key)||c.identity==r.host)return false;
        for(std::size_t j=0;j<i;++j)if(c.identity==r.guests[j].identity||c.key==r.guests[j].key)return false;}
    return true;
}
std::optional<Record> Generate(unsigned players,bool worldWorker)noexcept{try{
    if(players<2||players>transport::MaxPlayerConnections)return {};transport::Credential session,host;if(!transport::GenerateCredential(session)||!transport::GenerateCredential(host))return {};
    Record r;r.session=session.identity;r.host=host.identity;for(unsigned i=worldWorker?0:1;i<players;++i){transport::Credential c;if(!transport::GenerateCredential(c))return {};r.guests.push_back(c);}if(!Valid(r))return {};return r;
}catch(...){return {};}}
Result Store(const std::filesystem::path& root,const Record& r)noexcept{try{
    if(!Valid(r))return {Code::InvalidRecord,{}};Handle directory;if(!Root(root,directory))return {Code::StorageFailure,{},"root",GetLastError()};
    Bytes plain;plain.value.insert(plain.value.end(),std::begin(Magic),std::end(Magic));
    const auto append=[&](const auto& v){plain.value.insert(plain.value.end(),v.begin(),v.end());};append(r.session);append(r.host);plain.value.push_back(static_cast<unsigned char>(r.guests.size()));
    for(const auto& c:r.guests){append(c.identity);append(c.key);}
    Blob cipher;auto input=View(plain.value),entropy=View(Entropy);
    if(!CryptProtectData(&input,L"MultiStonks private host session",&entropy,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&cipher.value)||!cipher.value.cbData||cipher.value.cbData>MaxCipherBytes)return {Code::StorageFailure,{},"protect",GetLastError()};
    Handle file;file.value=CreateFileW(File(root,r.session).c_str(),GENERIC_WRITE|FILE_READ_ATTRIBUTES,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_WRITE_THROUGH|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file.value==INVALID_HANDLE_VALUE)return {GetLastError()==ERROR_FILE_EXISTS?Code::Conflict:Code::StorageFailure,{}};
    DWORD wrote=0;if(!Ordinary(file.value,false)||!WriteFile(file.value,cipher.value.pbData,cipher.value.cbData,&wrote,nullptr)||wrote!=cipher.value.cbData||!FlushFileBuffers(file.value))return {Code::StorageFailure,{},"write",GetLastError()};
    return {Code::Stored,r};
}catch(...){return {};}}
Result Load(const std::filesystem::path& root,const transport::SessionId& key)noexcept{try{
    if(!Nonzero(key))return {Code::InvalidRecord,{}};Handle directory;if(!Root(root,directory))return {};
    Handle file;file.value=CreateFileW(File(root,key).c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file.value==INVALID_HANDLE_VALUE)return {GetLastError()==ERROR_FILE_NOT_FOUND?Code::Missing:Code::StorageFailure,{}};
    LARGE_INTEGER size{};if(!Ordinary(file.value,false)||!GetFileSizeEx(file.value,&size)||size.QuadPart<=0||size.QuadPart>MaxCipherBytes)return {Code::Corrupt,{}};
    Bytes cipher;cipher.value.resize(static_cast<std::size_t>(size.QuadPart));DWORD got=0;
    if(!ReadFile(file.value,cipher.value.data(),static_cast<DWORD>(cipher.value.size()),&got,nullptr)||got!=cipher.value.size())return {};
    Blob plain;auto input=View(cipher.value),entropy=View(Entropy);if(!CryptUnprotectData(&input,nullptr,&entropy,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&plain.value))return {Code::Corrupt,{}};
    if(plain.value.cbData<41||std::memcmp(plain.value.pbData,Magic,sizeof Magic))return {Code::Corrupt,{}};
    const auto count=plain.value.pbData[40];if(count<1||count>transport::MaxPlayerConnections||plain.value.cbData!=41+48*static_cast<unsigned>(count))return {Code::Corrupt,{}};
    Record r;std::memcpy(r.session.data(),plain.value.pbData+8,16);std::memcpy(r.host.data(),plain.value.pbData+24,16);
    for(unsigned i=0;i<count;++i){transport::Credential c;std::memcpy(c.identity.data(),plain.value.pbData+41+48*i,16);std::memcpy(c.key.data(),plain.value.pbData+57+48*i,32);r.guests.push_back(c);}
    if(r.session!=key||!Valid(r))return {Code::Corrupt,{}};return {Code::Loaded,std::move(r)};
}catch(...){return {};}}
struct Lease::Impl {Handle directory,file;};
Lease::~Lease()=default;
std::unique_ptr<Lease> Lease::Acquire(const std::filesystem::path& root,const transport::SessionId& key)noexcept{try{
    if(!Nonzero(key))return {};auto lease=std::unique_ptr<Lease>(new Lease);lease->impl_=std::make_unique<Impl>();
    if(!Root(root,lease->impl_->directory))return {};
    auto& file=lease->impl_->file;file.value=CreateFileW(File(root,key).c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file.value==INVALID_HANDLE_VALUE||!Ordinary(file.value,false))return {};return lease;
}catch(...){return {};}}
}
