#include "player-connection-store.hpp"
#include <windows.h>
#include <wincrypt.h>
#include <algorithm>
#include <cstring>
#include <span>
#pragma comment(lib,"crypt32.lib")

namespace stonks::playerconnection {
namespace {
template<class T>bool Nonzero(const T& v){return std::any_of(v.begin(),v.end(),[](auto b){return b!=0;});}
struct Handle{HANDLE value=INVALID_HANDLE_VALUE;~Handle(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}};
struct Bytes{std::vector<unsigned char> value;~Bytes(){if(!value.empty())SecureZeroMemory(value.data(),value.size());}};
struct Blob{DATA_BLOB value{};~Blob(){if(value.pbData){SecureZeroMemory(value.pbData,value.cbData);LocalFree(value.pbData);}}};
constexpr unsigned char Magic[]{'M','P','J','O','I','N','1',0};
constexpr unsigned char Entropy[]{'M','u','l','t','i','S','t','o','n','k','s','P','l','a','y','e','r','1'};
constexpr DWORD MaxCipher=4096;
bool Ordinary(HANDLE h,bool directory){BY_HANDLE_FILE_INFORMATION i{};return GetFileInformationByHandle(h,&i)&&!(i.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)
    &&((i.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0)==directory&&(directory||i.nNumberOfLinks==1);}
bool Root(const std::filesystem::path& root,Handle& held){
    if(!root.is_absolute()||root.lexically_normal()!=root)return false;
    for(auto p=root;!p.empty();p=p.parent_path()){
        const auto a=GetFileAttributesW(p.c_str());if(a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT)||!(a&FILE_ATTRIBUTE_DIRECTORY))return false;
        if(p==p.parent_path())break;
    }
    // Allow child creation/atomic rename while preventing this directory from
    // being renamed/deleted during the operation (no FILE_SHARE_DELETE).
    held.value=CreateFileW(root.c_str(),FILE_LIST_DIRECTORY,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    return held.value!=INVALID_HANDLE_VALUE&&Ordinary(held.value,true);
}
std::string Hex(const Key& key){constexpr char h[]="0123456789abcdef";std::string s;for(auto b:key){s+=h[b>>4];s+=h[b&15];}return s;}
std::filesystem::path File(const std::filesystem::path& root,const Key& world,const Key& player){return root/(Hex(world)+"-"+Hex(player)+".join");}
bool Address(std::string_view s){
    if(s.empty()||s.size()>15)return false;unsigned parts=0,value=0,digits=0;
    for(std::size_t i=0;i<=s.size();++i){const char c=i==s.size()?'.':s[i];if(c=='.'){
        if(!digits||value>255||++parts>4)return false;value=digits=0;
    }else{if(c<'0'||c>'9'||++digits>3)return false;value=value*10+static_cast<unsigned>(c-'0');}}
    return parts==4;
}
DATA_BLOB View(std::span<const unsigned char> b){return {static_cast<DWORD>(b.size()),const_cast<unsigned char*>(b.data())};}
Result Read(const std::filesystem::path& file,const Key& world,const Key& player){
    Handle h;h.value=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(h.value==INVALID_HANDLE_VALUE)return {GetLastError()==ERROR_FILE_NOT_FOUND?Code::Missing:Code::StorageFailure,{}};
    LARGE_INTEGER size{};if(!Ordinary(h.value,false)||!GetFileSizeEx(h.value,&size)||size.QuadPart<=0||size.QuadPart>MaxCipher)return {Code::Corrupt,{}};
    Bytes bytes;bytes.value.resize(static_cast<std::size_t>(size.QuadPart));DWORD got=0;
    if(!ReadFile(h.value,bytes.value.data(),static_cast<DWORD>(bytes.value.size()),&got,nullptr)||got!=bytes.value.size())return {};
    Blob plain;auto cipher=View(bytes.value),entropy=View(Entropy);
    if(!CryptUnprotectData(&cipher,nullptr,&entropy,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&plain.value))return {Code::Corrupt,{}};
    // magic8 + four identity16 fields + key32 + port2 + address length1.
    if(plain.value.cbData<107||std::memcmp(plain.value.pbData,Magic,8))return {Code::Corrupt,{}};
    const auto* p=plain.value.pbData;const unsigned count=p[106];if(count<7||count>15||plain.value.cbData!=107+count)return {Code::Corrupt,{}};
    Record r;std::memcpy(r.world.data(),p+8,16);std::memcpy(r.session.data(),p+24,16);std::memcpy(r.host.data(),p+40,16);
    std::memcpy(r.player.identity.data(),p+56,16);std::memcpy(r.player.key.data(),p+72,32);r.port=static_cast<std::uint16_t>(p[104]|(p[105]<<8));
    r.address.assign(reinterpret_cast<const char*>(p+107),count);
    if(r.world!=world||r.player.identity!=player||!Valid(r))return {Code::Corrupt,{}};return {Code::Loaded,std::move(r)};
}
}
bool Valid(const Record& r)noexcept{return Nonzero(r.world)&&Nonzero(r.session)&&Nonzero(r.host)&&Nonzero(r.player.identity)&&Nonzero(r.player.key)
    &&r.host!=r.player.identity&&r.port&&Address(r.address);}
bool MatchesJoin(const Record& r,const Key& world,const Key& player,std::string_view address,std::uint16_t port)noexcept{
    return Valid(r)&&r.world==world&&r.player.identity==player&&r.address==address&&r.port==port;
}
bool SameAuthority(const Record& r,const Key& world,const Key& session,const Key& host,const Key& player)noexcept{
    return Valid(r)&&r.world==world&&r.session==session&&r.host==host&&r.player.identity==player;
}
Result Load(const std::filesystem::path& root,const Key& world,const Key& player)noexcept{try{
    if(!Nonzero(world)||!Nonzero(player))return {Code::Invalid,{}};Handle directory;if(!Root(root,directory))return {};
    return Read(File(root,world,player),world,player);
}catch(...){return {};}}
Result Store(const std::filesystem::path& root,const Record& r)noexcept{try{
    if(!Valid(r))return {Code::Invalid,{}};Handle directory;if(!Root(root,directory))return {Code::StorageFailure,{},"root",GetLastError()};
    const auto file=File(root,r.world,r.player.identity);const auto previous=Read(file,r.world,r.player.identity);
    if(previous.code==Code::Loaded){const auto& old=*previous.record;
        if(!SameAuthority(old,r.world,r.session,r.host,r.player.identity)||old.player.key!=r.player.key)return {Code::Conflict,{}};
        if(old.address==r.address&&old.port==r.port)return {Code::Duplicate,{}};
    }else if(previous.code!=Code::Missing)return {previous.code,{},"existing",GetLastError()};
    Bytes plain;plain.value.insert(plain.value.end(),std::begin(Magic),std::end(Magic));
    const auto append=[&](const auto& v){plain.value.insert(plain.value.end(),v.begin(),v.end());};
    append(r.world);append(r.session);append(r.host);append(r.player.identity);append(r.player.key);
    plain.value.push_back(static_cast<unsigned char>(r.port&255));plain.value.push_back(static_cast<unsigned char>(r.port>>8));
    plain.value.push_back(static_cast<unsigned char>(r.address.size()));plain.value.insert(plain.value.end(),r.address.begin(),r.address.end());
    Blob cipher;auto input=View(plain.value),entropy=View(Entropy);
    if(!CryptProtectData(&input,L"MultiStonks private player connection",&entropy,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&cipher.value)||!cipher.value.cbData||cipher.value.cbData>MaxCipher)return {Code::StorageFailure,{},"protect",GetLastError()};
    // Exclusive fixed temporary name: a concurrent or interrupted save is
    // unavailable, never permission to truncate another file or follow a link.
    const auto temp=std::filesystem::path(file.native()+L".pending");
    {Handle out;out.value=CreateFileW(temp.c_str(),GENERIC_WRITE|FILE_READ_ATTRIBUTES,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_WRITE_THROUGH|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(out.value==INVALID_HANDLE_VALUE||!Ordinary(out.value,false))return {Code::StorageFailure,{},"create_pending",GetLastError()};
        DWORD wrote=0;if(!WriteFile(out.value,cipher.value.pbData,cipher.value.cbData,&wrote,nullptr)||wrote!=cipher.value.cbData||!FlushFileBuffers(out.value))return {Code::StorageFailure,{},"write_pending",GetLastError()};
    }
    const bool moved=previous.code==Code::Missing?MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_WRITE_THROUGH)!=0:
        ReplaceFileW(file.c_str(),temp.c_str(),nullptr,0,nullptr,nullptr)!=0;
    if(!moved)return {Code::StorageFailure,{},"commit",GetLastError()};return {Code::Stored,{}};
}catch(...){return {};}}
}
