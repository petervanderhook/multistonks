#include "../session-limits.hpp"
#include "world-owner-process.hpp"
#include "../actor-initialization/world-checkpoint-bundle.hpp"
#include "host-session-store.hpp"
#include "../gameplay/action-json.hpp"
#include <windows.h>
#include <sddl.h>
#include <dwmapi.h>
#include <thread>
#pragma comment(lib,"dwmapi.lib")
#include <bcrypt.h>
#include <algorithm>
#include <charconv>
#include <cstring>
#include <cwctype>
#include <span>
#include <vector>
#include <fstream>
#pragma comment(lib,"advapi32.lib")
#pragma comment(lib,"bcrypt.lib")

namespace stonks::worldprocess {
namespace {
constexpr wchar_t EnvironmentName[]=L"STONKS_WORLD_PARENT";
constexpr std::size_t MaxFrame=1024;
struct Failure{};
void Need(bool b){if(!b)throw Failure{};}
struct Handle {
    HANDLE h=INVALID_HANDLE_VALUE;
    Handle()=default;explicit Handle(HANDLE v):h(v){}
    ~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
    Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;
    HANDLE Release(){const auto v=h;h=INVALID_HANDLE_VALUE;return v;}
};
struct Bytes {std::vector<unsigned char> v;~Bytes(){if(!v.empty())SecureZeroMemory(v.data(),v.size());}};
struct Security {
    PSECURITY_DESCRIPTOR descriptor=nullptr;
    SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES),nullptr,FALSE};
    Security(){
        Handle token;Need(OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token.h)!=0);
        DWORD size=0;GetTokenInformation(token.h,TokenUser,nullptr,0,&size);Need(size&&size<65536);
        std::vector<unsigned char> bytes(size);Need(GetTokenInformation(token.h,TokenUser,bytes.data(),size,&size)!=0);
        LPWSTR sid=nullptr;Need(ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(bytes.data())->User.Sid,&sid)!=0);
        const auto rule=std::wstring(L"D:P(A;OICI;GA;;;")+sid+L")(A;OICI;GA;;;SY)";LocalFree(sid);
        Need(ConvertStringSecurityDescriptorToSecurityDescriptorW(rule.c_str(),SDDL_REVISION_1,&descriptor,nullptr)!=0);
        attributes.lpSecurityDescriptor=descriptor;
    }
    ~Security(){if(descriptor)LocalFree(descriptor);}
};
std::wstring Lower(std::wstring s){for(auto& c:s)c=static_cast<wchar_t>(towlower(c));return s;}
std::filesystem::path Image(HANDLE process=nullptr){
    std::array<wchar_t,32768> text{};DWORD n=static_cast<DWORD>(text.size());
    if(process)Need(QueryFullProcessImageNameW(process,0,text.data(),&n)!=0);
    else {n=GetModuleFileNameW(nullptr,text.data(),n);Need(n&&n<text.size());}
    return std::filesystem::path(std::wstring(text.data(),n));
}
std::string Utf8(const std::wstring& text){
    const auto n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),nullptr,0,nullptr,nullptr);Need(n>0);
    std::string out(static_cast<std::size_t>(n),0);Need(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),out.data(),n,nullptr,nullptr)==n);return out;
}
std::string Quote(std::string_view text){std::string out="\"";for(unsigned char c:text){Need(c>=32);if(c=='"'||c=='\\')out+='\\';out+=static_cast<char>(c);}return out+'"';}
std::string Hex(std::span<const unsigned char> bytes){constexpr char h[]="0123456789abcdef";std::string s;for(auto b:bytes){s+=h[b>>4];s+=h[b&15];}return s;}
std::array<unsigned char,32> HashFile(const std::filesystem::path& path){
    Handle file(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));Need(file.h!=INVALID_HANDLE_VALUE);
    BY_HANDLE_FILE_INFORMATION info{};Need(GetFileInformationByHandle(file.h,&info)&&!(info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))&&info.nNumberOfLinks==1);
    BCRYPT_HASH_HANDLE hash=nullptr;Need(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&hash,nullptr,0,nullptr,0,0)>=0);
    struct Drop{BCRYPT_HASH_HANDLE h;~Drop(){BCryptDestroyHash(h);}}drop{hash};
    std::array<unsigned char,65536> buffer{};DWORD n=0;
    for(;;){Need(ReadFile(file.h,buffer.data(),static_cast<DWORD>(buffer.size()),&n,nullptr)!=0);if(!n)break;Need(BCryptHashData(hash,buffer.data(),n,0)>=0);}
    std::array<unsigned char,32> out{};Need(BCryptFinishHash(hash,out.data(),static_cast<ULONG>(out.size()),0)>=0);return out;
}
void OrdinaryAncestors(const std::filesystem::path& path){
    Need(path.is_absolute()&&path.lexically_normal()==path&&path.root_name().native().size()==2);
    for(auto p=path;!p.empty();p=p.parent_path()){
        const auto a=GetFileAttributesW(p.c_str());Need(a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_DIRECTORY)&&!(a&FILE_ATTRIBUTE_REPARSE_POINT));
        if(p==p.parent_path())break;
    }
}
void WriteNew(const std::filesystem::path& path,std::string_view bytes){
    Handle f(CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_WRITE_THROUGH,nullptr));Need(f.h!=INVALID_HANDLE_VALUE);
    DWORD n=0;Need(WriteFile(f.h,bytes.data(),static_cast<DWORD>(bytes.size()),&n,nullptr)&&n==bytes.size()&&FlushFileBuffers(f.h));
}
std::string ReadSmall(const std::filesystem::path& path,std::size_t maximum){
    OrdinaryAncestors(path.parent_path());Handle file(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));Need(file.h!=INVALID_HANDLE_VALUE);
    BY_HANDLE_FILE_INFORMATION info{};LARGE_INTEGER size{};Need(GetFileInformationByHandle(file.h,&info)&&!(info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))&&info.nNumberOfLinks==1&&GetFileSizeEx(file.h,&size)&&size.QuadPart>0&&static_cast<std::uint64_t>(size.QuadPart)<=maximum);
    std::string out(static_cast<std::size_t>(size.QuadPart),'\0');DWORD n=0;Need(ReadFile(file.h,out.data(),static_cast<DWORD>(out.size()),&n,nullptr)&&n==out.size());return out;
}
template<std::size_t N>bool Nonzero(const std::array<unsigned char,N>& k){return std::any_of(k.begin(),k.end(),[](auto b){return b!=0;});}
bool Label(std::string_view s,std::size_t max){return !s.empty()&&s.size()<=max&&s.find_first_not_of(' ')!=s.npos
    &&std::all_of(s.begin(),s.end(),[](unsigned char c){return c>=32&&c!=127&&c!='|';})
    &&MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0)>0;}
void Number(std::vector<unsigned char>& b,std::uint64_t n,unsigned bytes){for(unsigned i=0;i<bytes;++i)b.push_back(static_cast<unsigned char>(n>>(8*i)));}
struct Reader {
    std::span<const unsigned char> b;std::size_t at=0;
    std::uint64_t Number(unsigned n){Need(n<=8&&at+n<=b.size());std::uint64_t v=0;for(unsigned i=0;i<n;++i)v|=static_cast<std::uint64_t>(b[at++])<<(8*i);return v;}
    std::string Text(){const auto n=Number(1);Need(at+n<=b.size());std::string s(reinterpret_cast<const char*>(b.data()+at),static_cast<std::size_t>(n));at+=n;return s;}
    template<std::size_t N>void Key(std::array<unsigned char,N>& out){Need(at+N<=b.size());std::copy_n(b.data()+at,N,out.data());at+=N;}
    void End(){Need(at==b.size());}
};
enum Kind:unsigned char {Start=1,Ready=2,InviteRequest=3,InviteReply=4};
Bytes Frame(Kind kind,std::uint64_t sequence,std::span<const unsigned char> body){
    Need(sequence&&body.size()+15<=MaxFrame);Bytes out;out.v={'M','S','W',1,static_cast<unsigned char>(kind)};
    Number(out.v,sequence,8);Number(out.v,body.size(),2);out.v.insert(out.v.end(),body.begin(),body.end());return out;
}
bool Send(HANDLE pipe,Kind kind,std::uint64_t sequence,std::span<const unsigned char> body){
    auto frame=Frame(kind,sequence,body);DWORD n=0;return WriteFile(pipe,frame.v.data(),static_cast<DWORD>(frame.v.size()),&n,nullptr)&&n==frame.v.size();
}
struct Message {Kind kind;std::uint64_t sequence;Bytes body;};
std::optional<Message> Receive(HANDLE pipe){
    DWORD available=0,left=0;Need(PeekNamedPipe(pipe,nullptr,0,nullptr,&available,&left)!=0);
    if(!available)return {};Need(left>=15&&left<=MaxFrame);
    Bytes bytes;bytes.v.resize(left);DWORD n=0;Need(ReadFile(pipe,bytes.v.data(),left,&n,nullptr)&&n==left);
    Reader r{bytes.v};Need(r.Number(1)=='M'&&r.Number(1)=='S'&&r.Number(1)=='W'&&r.Number(1)==1);
    const auto kind=r.Number(1),sequence=r.Number(8),size=r.Number(2);Need(kind>=Start&&kind<=InviteReply&&sequence&&size==left-15);
    Message m{static_cast<Kind>(kind),sequence,{}};m.body.v.assign(bytes.v.begin()+15,bytes.v.end());return m;
}
Bytes Encode(const Configuration& c){Need(Valid(c));Bytes b;Number(b.v,c.request,8);Number(b.v,c.port,2);
    // world-owner.rules historically includes the worker. Keep that byte compatible.
    for(auto n:{c.difficulty,c.cashPreset,c.companies,c.dividends,c.luck,c.players+1,static_cast<unsigned>(c.allInterfaces)})Number(b.v,n,1);
    for(const auto* s:{&c.playerName,&c.gameName}){Number(b.v,s->size(),1);b.v.insert(b.v.end(),s->begin(),s->end());}
    // Existing saves omit the mode byte and use King of Tokyo.
    if(c.startingCash||c.speedPercent!=60||c.openMarket){Number(b.v,c.startingCash,4);Number(b.v,c.speedPercent,1);}
    if(c.openMarket)Number(b.v,1,1);
    return b;
}
Configuration DecodeConfiguration(std::span<const unsigned char> b){Reader r{b};Configuration c;c.request=r.Number(8);c.port=static_cast<std::uint16_t>(r.Number(2));
    c.difficulty=static_cast<unsigned>(r.Number(1));c.cashPreset=static_cast<unsigned>(r.Number(1));c.companies=static_cast<unsigned>(r.Number(1));
    c.dividends=static_cast<unsigned>(r.Number(1));c.luck=static_cast<unsigned>(r.Number(1));
    const auto seats=r.Number(1);Need(seats>=3&&seats<=stonks::PlayerCapacity+1);c.players=static_cast<unsigned>(seats-1);const auto scope=r.Number(1);Need(scope<=1);c.allInterfaces=scope!=0;
    c.playerName=r.Text();c.gameName=r.Text();
    if(r.at!=b.size()){
        c.startingCash=static_cast<unsigned>(r.Number(4));
        c.speedPercent=static_cast<unsigned>(r.Number(1));
        if(r.at!=b.size()){Need(r.Number(1)==1);c.openMarket=true;}
    }
    r.End();Need(Valid(c));return c;
}
Bytes Encode(const Invitation& i){Need(Nonzero(i.session)&&Nonzero(i.world)&&Nonzero(i.identity)&&Nonzero(i.secret)&&i.port&&i.count>=1&&i.count<=stonks::PlayerCapacity&&i.index<i.count);
    Bytes b;for(const auto* k:{&i.session,&i.world,&i.identity})b.v.insert(b.v.end(),k->begin(),k->end());b.v.insert(b.v.end(),i.secret.begin(),i.secret.end());
    Number(b.v,i.port,2);Number(b.v,i.index,1);Number(b.v,i.count,1);return b;
}
Invitation DecodeInvitation(std::span<const unsigned char> b){Reader r{b};Invitation i;r.Key(i.session);r.Key(i.world);r.Key(i.identity);r.Key(i.secret);
    i.port=static_cast<std::uint16_t>(r.Number(2));i.index=static_cast<unsigned>(r.Number(1));i.count=static_cast<unsigned>(r.Number(1));r.End();Encode(i);return i;
}
std::wstring Environment(){std::array<wchar_t,256> b{};const auto n=GetEnvironmentVariableW(EnvironmentName,b.data(),static_cast<DWORD>(b.size()));Need(n&&n<b.size());return {b.data(),n};}
std::uint64_t Decimal(std::wstring_view s){Need(!s.empty()&&s.size()<21);std::uint64_t n=0;for(auto c:s){Need(c>=L'0'&&c<=L'9'&&n<=(UINT64_MAX-static_cast<unsigned>(c-L'0'))/10);n=n*10+static_cast<unsigned>(c-L'0');}Need(n);return n;}
std::vector<wchar_t> ChildEnvironment(const std::filesystem::path& profile,HANDLE pipe,HANDLE parent){
    const auto raw=GetEnvironmentStringsW();Need(raw);std::vector<std::wstring> values;
    for(auto p=raw;*p;p+=wcslen(p)+1){std::wstring v(p);const auto low=Lower(v);
        if(!low.starts_with(L"localappdata=")&&!low.starts_with(L"appdata=")&&!low.starts_with(L"stonks_world_parent=")
           &&!low.starts_with(L"multistonks_host_channel=")&&!low.starts_with(L"multistonks_profile_name="))values.push_back(std::move(v));}
    FreeEnvironmentStringsW(raw);values.push_back(L"LOCALAPPDATA="+(profile/L"l").native());values.push_back(L"APPDATA="+(profile/L"r").native());
    values.push_back(std::wstring(EnvironmentName)+L"=1,"+std::to_wstring(reinterpret_cast<std::uintptr_t>(pipe))+L","+std::to_wstring(reinterpret_cast<std::uintptr_t>(parent)));
    std::sort(values.begin(),values.end(),[](const auto& a,const auto& b){return Lower(a)<Lower(b);});
    std::vector<wchar_t> out;for(const auto& v:values){out.insert(out.end(),v.begin(),v.end());out.push_back(0);}out.push_back(0);return out;
}
}
bool Valid(const Configuration& c)noexcept{return c.request&&c.request<=9007199254740000ULL&&Label(c.playerName,64)&&Label(c.gameName,96)
    &&(!c.startingCash||(c.startingCash>=250000&&c.startingCash<=1000000000))
    &&(c.speedPercent==60||c.speedPercent==80||c.speedPercent==100)
    &&c.port&&c.difficulty<=3&&c.cashPreset<=3&&c.companies>=6&&c.companies<=14&&c.dividends<=1&&c.luck<=2&&c.players>=2&&c.players<=stonks::PlayerCapacity;}
struct Owner::Impl {Handle pipe,process;std::filesystem::path profile;Configuration config;State state=State::Starting;std::optional<Invitation> invitation;Key session{},world{};unsigned count=0,pendingIndex=0;std::uint64_t sequence=1,pending=1;DWORD pid=0;};
Owner::Owner():impl_(std::make_unique<Impl>()){}
Owner::~Owner()=default;
std::unique_ptr<Owner> Owner::Launch(const Configuration& config,unsigned edition,const std::filesystem::path& container)noexcept{return LaunchAt(config,edition,container,{});}
std::unique_ptr<Owner> Owner::LaunchAt(const Configuration& config,unsigned edition,const std::filesystem::path& container,const std::optional<std::filesystem::path>& existing)noexcept{try{
    Need(Valid(config)&&edition>=1&&edition<=2);OrdinaryAncestors(container);const auto image=Image();const auto hash=HashFile(image);Security security;
    std::array<unsigned char,16> nonce{};Need(BCryptGenRandom(nullptr,nonce.data(),static_cast<ULONG>(nonce.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0&&Nonzero(nonce));
    auto owner=std::unique_ptr<Owner>(new Owner);auto& s=*owner->impl_;s.config=config;
    const auto shortName=Hex(std::span(nonce).first(8));s.profile=existing?*existing:container/(L"w-"+std::wstring(shortName.begin(),shortName.end()));
    Need(s.profile.parent_path()==container);OrdinaryAncestors(container);
    // Bounded native runner path, independent from user-visible game labels.
    Need((s.profile/L"l").native().size()<=150);
    if(!existing){Need(CreateDirectoryW(s.profile.c_str(),&security.attributes)!=0);
    for(const auto* part:{L"l",L"r",L"host-day-history"})Need(CreateDirectoryW((s.profile/part).c_str(),nullptr)!=0);
    Need(CreateDirectoryW((s.profile/L"l"/L"STONKS_9800").c_str(),nullptr)!=0);
    const auto manifest=std::string("{\"schema\":1,\"edition\":")+std::to_string(edition)+",\"executable\":"+Quote(Utf8(image.native()))
        +",\"executableSha256\":"+Quote(Hex(hash))+",\"localAppData\":"+Quote(Utf8((s.profile/L"l").native()))+",\"appData\":"+Quote(Utf8((s.profile/L"r").native()))+",\"nonce\":"+Quote(Hex(nonce))+"}";
    Need(manifest.size()<=4096);WriteNew(s.profile/L"mp-profile.json",manifest);
    WriteNew(s.profile/L"l"/L"STONKS_9800"/L"settings.ini","[global]\r\nfullscreen=\"0.000000\"\r\nsizescreen=\"2.000000\"\r\nwindow_custom_w=\"1280.000000\"\r\nwindow_custom_h=\"720.000000\"\r\nnotfirstintro=\"1.000000\"\r\n");
    const auto rules=Encode(config);WriteNew(s.profile/L"world-owner.rules",std::string_view(reinterpret_cast<const char*>(rules.v.data()),rules.v.size()));
    }else OrdinaryAncestors(s.profile);
    const auto suffix=Hex(nonce);const auto pipeName=std::wstring(L"\\\\.\\pipe\\MultiStonks.owner.")+std::wstring(suffix.begin(),suffix.end());
    s.pipe.h=CreateNamedPipeW(pipeName.c_str(),PIPE_ACCESS_DUPLEX|FILE_FLAG_FIRST_PIPE_INSTANCE,PIPE_TYPE_MESSAGE|PIPE_READMODE_MESSAGE|PIPE_WAIT|PIPE_REJECT_REMOTE_CLIENTS,1,4096,4096,0,&security.attributes);Need(s.pipe.h!=INVALID_HANDLE_VALUE);
    SECURITY_ATTRIBUTES inherited{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
    Handle client(CreateFileW(pipeName.c_str(),GENERIC_READ|GENERIC_WRITE,0,&inherited,OPEN_EXISTING,0,nullptr));Need(client.h!=INVALID_HANDLE_VALUE);
    Need(ConnectNamedPipe(s.pipe.h,nullptr)||GetLastError()==ERROR_PIPE_CONNECTED);DWORD mode=PIPE_READMODE_MESSAGE;Need(SetNamedPipeHandleState(client.h,&mode,nullptr,nullptr)!=0);
    Handle parent;Need(DuplicateHandle(GetCurrentProcess(),GetCurrentProcess(),GetCurrentProcess(),&parent.h,PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,TRUE,0)!=0);
    Handle input(CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&inherited,OPEN_EXISTING,0,nullptr));
    Handle output(CreateFileW(L"NUL",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&inherited,OPEN_EXISTING,0,nullptr));Need(input.h!=INVALID_HANDLE_VALUE&&output.h!=INVALID_HANDLE_VALUE);
    SIZE_T size=0;InitializeProcThreadAttributeList(nullptr,1,0,&size);Need(size>0);std::vector<unsigned char> attributes(size);
    auto* list=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());Need(InitializeProcThreadAttributeList(list,1,0,&size)!=0);
    struct DropAttributes{LPPROC_THREAD_ATTRIBUTE_LIST p;~DropAttributes(){DeleteProcThreadAttributeList(p);}}drop{list};
    std::array<HANDLE,4> handles{client.h,parent.h,input.h,output.h};Need(UpdateProcThreadAttribute(list,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,handles.data(),sizeof(handles),nullptr,nullptr)!=0);
    STARTUPINFOEXW startup{};startup.StartupInfo.cb=sizeof(startup);startup.lpAttributeList=list;startup.StartupInfo.dwFlags=STARTF_USESTDHANDLES|STARTF_USESHOWWINDOW;
    startup.StartupInfo.wShowWindow=SW_HIDE;startup.StartupInfo.hStdInput=input.h;startup.StartupInfo.hStdOutput=output.h;startup.StartupInfo.hStdError=output.h;
    auto environment=ChildEnvironment(s.profile,client.h,parent.h);auto command=L"\""+image.native()+L"\" -inawindow";PROCESS_INFORMATION process{};
    // The loader allocates its own console. Never start attached to the
    // player's console, even when the parent already has one.
    Need(CreateProcessW(image.c_str(),command.data(),nullptr,nullptr,TRUE,DETACHED_PROCESS|CREATE_SUSPENDED|CREATE_UNICODE_ENVIRONMENT|EXTENDED_STARTUPINFO_PRESENT,environment.data(),image.parent_path().c_str(),&startup.StartupInfo,&process)!=0);
    struct Suspended {HANDLE h;bool resumed=false;~Suspended(){if(!resumed)TerminateProcess(h,1);}}suspended{process.hProcess};
    s.process.h=process.hProcess;s.pid=process.dwProcessId;Handle thread(process.hThread);
    const auto initial=Encode(config);
    if(!Send(s.pipe.h,Start,1,initial.v)||ResumeThread(thread.h)==static_cast<DWORD>(-1)){
        // No native entrypoint ran: this exact owned suspended child has no
        // world/players to preserve. Never terminate a started world here.
        throw Failure{};
    }
    suspended.resumed=true;
    return owner;
}catch(...){return {};}}
std::unique_ptr<Owner> Owner::Resume(const Configuration& config,unsigned edition,const std::filesystem::path& container,const std::filesystem::path& profile,const Key& world,const Key& generation,const Key& creator,const char*& stage)noexcept{try{
    stage="worker_profile";
    Need(Valid(config)&&profile.parent_path()==container&&profile.filename().native().size()==18&&profile.filename().native().starts_with(L"w-"));
    OrdinaryAncestors(profile);const auto name=Hex(generation);const auto checked=worldbundle::Read(profile/L"world-checkpoints"/std::filesystem::path(name),world);
    stage=checked.stage;
    Need(checked.code==worldbundle::ReadCode::Verified&&checked.bundle&&static_cast<unsigned>(checked.bundle->anchor.source.edition)==edition);
    stage="worker_executable";
    const auto manifest=gameplay::actionjson::Parse(ReadSmall(profile/L"mp-profile.json",4096));Need(manifest.has_value());
    const auto registered=gameplay::actionjson::String(*manifest,"executable"),registeredHash=gameplay::actionjson::String(*manifest,"executableSha256");
    Need(registered&&registeredHash&&*registered==Utf8(Image().native())&&*registeredHash==Hex(HashFile(Image())));
    stage="worker_creator";
    auto identity=hostsession::Load(checked.bundle->directory/L"identity",checked.bundle->anchor.source.session);
    Need(identity.code==hostsession::Code::Loaded&&identity.record&&!identity.record->guests.empty()&&identity.record->guests.front().identity==creator&&identity.record->guests.size()==config.players);
    for(auto& guest:identity.record->guests)SecureZeroMemory(guest.key.data(),guest.key.size());
    const auto restored=worldbundle::Restore(profile,Image().parent_path(),world,generation);
    stage=restored.stage;
    Need(restored.code==worldbundle::ReadCode::Restored);
    stage="worker_rules";
    auto resumed=config;
    if(std::filesystem::exists(profile/L"world-owner.rules")){
        const auto bytes=ReadSmall(profile/L"world-owner.rules",1024);resumed=DecodeConfiguration(std::span(reinterpret_cast<const unsigned char*>(bytes.data()),bytes.size()));
        Need(resumed.players==config.players);resumed.request=config.request;resumed.port=config.port;
    }
    stage="worker_launch";
    return LaunchAt(resumed,edition,container,profile);
}catch(...){return {};}}
State Owner::Poll()noexcept{auto& s=*impl_;try{
    if(s.state==State::Exited)return s.state;
    // The pipe can close before the process handle signals. Never reuse a
    // failed channel, but still observe the process finishing its shutdown.
    const auto live=WaitForSingleObject(s.process.h,0);if(live==WAIT_OBJECT_0)return s.state=State::Exited;Need(live==WAIT_TIMEOUT);
    if(s.state==State::Failed)return s.state;
    if(auto m=Receive(s.pipe.h)){
        Need(s.pending&&m->sequence==s.pending&&((s.state==State::Starting&&m->kind==Ready)||(s.state==State::Ready&&m->kind==InviteReply)));
        auto invitation=DecodeInvitation(m->body.v);Need(invitation.port==s.config.port&&invitation.count==s.config.players&&invitation.index==s.pendingIndex);
        if(s.state==State::Starting){s.session=invitation.session;s.world=invitation.world;s.count=invitation.count;s.state=State::Ready;}
        else Need(invitation.session==s.session&&invitation.world==s.world);
        s.invitation=invitation;s.pending=0;
    }
    return s.state;
}catch(...){return s.state=State::Failed;}}
Invitation::~Invitation(){SecureZeroMemory(secret.data(),secret.size());}
std::optional<Invitation> Owner::TakeInvitation()noexcept{auto result=impl_->invitation;impl_->invitation.reset();return result;}
bool Owner::RequestInvitation(unsigned index)noexcept{try{auto& s=*impl_;if(Poll()!=State::Ready||s.pending||s.invitation||index>=s.count||s.sequence>=9007199254740000ULL)return false;
    const unsigned char value=static_cast<unsigned char>(index);const auto seq=++s.sequence;Need(Send(s.pipe.h,InviteRequest,seq,{&value,1}));s.pending=seq;s.pendingIndex=index;return true;
}catch(...){impl_->state=State::Failed;return false;}}
std::uint32_t Owner::ProcessId()const noexcept{return impl_->pid;}
const std::filesystem::path& Owner::ProfileRoot()const noexcept{return impl_->profile;}
namespace {
// The runner can show a loading window seconds before the first engine
// callback. Cover only this authenticated worker during that gap. Never
// block its UI thread, or wait for it to process a synchronous window call.
void HideLoadingWindow(std::stop_token stop){
    const auto deadline=GetTickCount64()+15000;
    HWND runner=nullptr;
    while(!stop.stop_requested()&&GetTickCount64()<deadline){
        if(!runner)EnumWindows([](HWND window,LPARAM out)->BOOL{
            DWORD pid=0;GetWindowThreadProcessId(window,&pid);
            wchar_t name[64]{};
            if(pid!=GetCurrentProcessId()||!GetClassNameW(window,name,64)||wcscmp(name,L"YYGameMakerYY"))return TRUE;
            *reinterpret_cast<HWND*>(out)=window;
            return FALSE;
        },reinterpret_cast<LPARAM>(&runner));
        if(runner){
            DWORD pid=0;GetWindowThreadProcessId(runner,&pid);
            if(pid!=GetCurrentProcessId()){runner=nullptr;continue;}
            if(IsWindowVisible(runner)){
                // The first native ShowWindow can clear the initial cloak.
                // Keep covering re-shows until the engine takes over.
                DWORD state=0;
                if(FAILED(DwmGetWindowAttribute(runner,DWMWA_CLOAKED,&state,sizeof(state)))||!(state&DWM_CLOAKED_APP)){
                    const BOOL cloak=TRUE;
                    DwmSetWindowAttribute(runner,DWMWA_CLOAK,&cloak,sizeof(cloak));
                    ShowWindowAsync(runner,SW_HIDE);
                }
            }
        }
        Sleep(16);
    }
}
}
struct Worker::Impl {std::jthread startup;Handle pipe,parent;Configuration config;std::uint64_t sequence=1,pending=0;bool ready=false,failed=false;Key session{},world{};unsigned count=0,pendingIndex=0;};
Worker::Worker():impl_(std::make_unique<Impl>()){}
namespace {
volatile LONG stopServer=0;
BOOL WINAPI ServerConsoleEvent(DWORD event){
    if(event!=CTRL_CLOSE_EVENT&&event!=CTRL_C_EVENT&&event!=CTRL_BREAK_EVENT)return FALSE;
    InterlockedExchange(&stopServer,1);
    // Returning from CTRL_CLOSE ends the process. Give the engine thread
    // time to process game_end; never invoke GameMaker on the control thread.
    if(event==CTRL_CLOSE_EVENT)Sleep(3500);
    return TRUE;
}
void ShowServerConsole(unsigned port){
    const auto console=GetConsoleWindow();
    DWORD member=0;
    if(!console||GetConsoleProcessList(&member,1)!=1||member!=GetCurrentProcessId())return;
    SetConsoleTitleW((L"MultiStonks Server | Port "+std::to_wstring(port)+L" | PID "+std::to_wstring(member)).c_str());
    // Aurie removes the close button and normally handles Ctrl+C itself.
    if(SetConsoleCtrlHandler(ServerConsoleEvent,TRUE)){
        GetSystemMenu(console,TRUE);
        DrawMenuBar(console);
    }
    DWORD mode=0;
    const auto input=GetStdHandle(STD_INPUT_HANDLE);
    if(GetConsoleMode(input,&mode))SetConsoleMode(input,(mode|ENABLE_EXTENDED_FLAGS)&~ENABLE_QUICK_EDIT_MODE);
    ShowWindow(console,SW_SHOWNOACTIVATE);
}
}
Worker::~Worker(){SetConsoleCtrlHandler(ServerConsoleEvent,FALSE);}
bool Worker::StopRequested()const noexcept{
    return InterlockedCompareExchange(&stopServer,0,0)!=0||WaitForSingleObject(impl_->parent.h,0)==WAIT_OBJECT_0;
}
bool Worker::Requested()noexcept{return GetEnvironmentVariableW(EnvironmentName,nullptr,0)!=0;}
std::unique_ptr<Worker> Worker::Adopt()noexcept{try{
    const auto text=Environment();const auto at=text.find(L',',2);Need(text.starts_with(L"1,")&&at!=text.npos&&text.find(L',',at+1)==text.npos);
    const auto pipe=reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(Decimal(std::wstring_view(text).substr(2,at-2))));
    const auto parent=reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(Decimal(std::wstring_view(text).substr(at+1))));
    DWORD pipeFlags=0,parentFlags=0,server=0,kind=0;
    Need(pipe!=parent&&GetHandleInformation(pipe,&pipeFlags)&&GetHandleInformation(parent,&parentFlags)
        &&(pipeFlags&HANDLE_FLAG_INHERIT)&&(parentFlags&HANDLE_FLAG_INHERIT)&&GetFileType(pipe)==FILE_TYPE_PIPE
        &&GetNamedPipeServerProcessId(pipe,&server)&&server==GetProcessId(parent)&&server!=GetCurrentProcessId()
        &&WaitForSingleObject(parent,0)==WAIT_TIMEOUT&&Lower(Image(parent).native())==Lower(Image().native())
        &&GetNamedPipeInfo(pipe,&kind,nullptr,nullptr,nullptr)&&(kind&PIPE_TYPE_MESSAGE));
    auto worker=std::unique_ptr<Worker>(new Worker);auto& s=*worker->impl_;s.pipe.h=pipe;s.parent.h=parent;
    Need(SetHandleInformation(pipe,HANDLE_FLAG_INHERIT,0)&&SetHandleInformation(parent,HANDLE_FLAG_INHERIT,0));SetEnvironmentVariableW(EnvironmentName,nullptr);
    const auto message=Receive(s.pipe.h);Need(message&&message->kind==Start&&message->sequence==1);s.config=DecodeConfiguration(message->body.v);
    ShowServerConsole(s.config.port);
    try{s.startup=std::jthread(HideLoadingWindow);}catch(...){/* The engine also hides its window. */}
    return worker;
}catch(...){return {};}}
const Configuration& Worker::Initial()const noexcept{return impl_->config;}
bool Worker::SendReady(const Invitation& invitation)noexcept{try{auto& s=*impl_;if(s.failed||s.ready||invitation.index!=0||invitation.count!=s.config.players||invitation.port!=s.config.port)return false;
    s.startup.request_stop();
    const auto bytes=Encode(invitation);Need(Send(s.pipe.h,Ready,1,bytes.v));s.ready=true;s.session=invitation.session;s.world=invitation.world;s.count=invitation.count;return true;
}catch(...){impl_->failed=true;return false;}}
std::optional<unsigned> Worker::TakeInvitationRequest()noexcept{try{auto& s=*impl_;if(!s.ready||s.failed||s.pending)return {};
    if(auto m=Receive(s.pipe.h)){Need(m->kind==InviteRequest&&m->sequence==s.sequence+1&&m->body.v.size()==1&&m->body.v[0]<s.count);s.pending=m->sequence;s.sequence=m->sequence;s.pendingIndex=m->body.v[0];return s.pendingIndex;}return {};
}catch(...){impl_->failed=true;return {};}}
bool Worker::ReplyInvitation(const Invitation& invitation)noexcept{try{auto& s=*impl_;if(!s.ready||s.failed||!s.pending||invitation.index!=s.pendingIndex||invitation.session!=s.session||invitation.world!=s.world||invitation.count!=s.count||invitation.port!=s.config.port)return false;
    const auto bytes=Encode(invitation);Need(Send(s.pipe.h,InviteReply,s.pending,bytes.v));s.pending=0;return true;
}catch(...){impl_->failed=true;return false;}}
}
