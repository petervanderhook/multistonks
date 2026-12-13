#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib,"bcrypt.lib")
#include "native-save-witness.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace stonks::savewitness {
#if defined(STONKS_NATIVE_SAVE_WITNESS_CHECK)
namespace detail { void(*ReadbackSnapshotForCheck)(void*)noexcept=nullptr;void* ReadbackCheckContext=nullptr; }
#endif
namespace {
bool KeyValid(const hostopening::Key& k){return std::any_of(k.begin(),k.end(),[](auto n){return n!=0;});}
bool Id(std::uint64_t n){return n<=hostopening::MaxExactId;}
bool Slot(std::string_view s){return s.size()>=10&&s.size()<=12&&s.substr(0,9)=="saveslot_"
    &&(s.size()==10||s[9]!='0')&&std::all_of(s.begin()+9,s.end(),[](auto c){return c>='0'&&c<='9';});}
bool SamePath(std::wstring_view a,std::wstring_view b){return a.size()==b.size()
    &&CompareStringOrdinal(a.data(),static_cast<int>(a.size()),b.data(),static_cast<int>(b.size()),TRUE)==CSTR_EQUAL;}
bool DriveAbsolute(std::wstring_view p){return p.size()>3&&((p[0]>='A'&&p[0]<='Z')||(p[0]>='a'&&p[0]<='z'))&&p[1]==':'&&(p[2]=='\\'||p[2]=='/');}
std::optional<std::wstring> Full(std::wstring_view input){
    if(input.empty()||input.size()>MaxPathBytes||input.find(L'\0')!=input.npos||!DriveAbsolute(input))return {};
    std::wstring copied(input);std::array<wchar_t,MaxPathBytes+1> out{};
    auto n=GetFullPathNameW(copied.c_str(),static_cast<DWORD>(out.size()),out.data(),nullptr);
    if(!n||n>=out.size())return {};std::wstring result(out.data(),n);
    while(result.size()>3&&result.back()=='\\')result.pop_back();return result;
}
std::optional<std::wstring> FromUtf8(std::string_view s){
    if(s.empty()||s.size()>MaxPathBytes||s.find('\0')!=s.npos)return {};
    auto n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);
    if(n<=0||n>static_cast<int>(MaxPathBytes))return {};
    std::wstring out(n,L'\0');if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),out.data(),n)!=n)return {};
    std::replace(out.begin(),out.end(),L'/',L'\\');auto full=Full(out);
    // Do not recreate native parser equivalence for dot/relative/device aliases.
    // Only ordinary Windows separator/case equivalence is admitted here.
    if(!full||!SamePath(out,*full))return {};return full;
}
std::optional<std::wstring> Final(HANDLE h){
    std::array<wchar_t,MaxPathBytes+5> out{};auto n=GetFinalPathNameByHandleW(h,out.data(),static_cast<DWORD>(out.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
    if(!n||n>=out.size())return {};std::wstring result(out.data(),n);
    if(result.substr(0,4)==L"\\\\?\\")result.erase(0,4);return Full(result);
}
struct File { HANDLE h=INVALID_HANDLE_VALUE;~File(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);} };
struct Hash {
    BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
    Hash(){if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return;
        if(BCryptCreateHash(algorithm,&hash,nullptr,0,nullptr,0,0)<0)hash=nullptr;}
    ~Hash(){if(hash)BCryptDestroyHash(hash);if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);}
    bool Add(const void* data,std::size_t n){return hash&&n<=MaxPayload&&BCryptHashData(hash,reinterpret_cast<PUCHAR>(const_cast<void*>(data)),static_cast<ULONG>(n),0)>=0;}
    bool Finish(Digest& d){return hash&&BCryptFinishHash(hash,d.data(),static_cast<ULONG>(d.size()),0)>=0;}
};
bool Attributes(HANDLE h,bool directory,BY_HANDLE_FILE_INFORMATION& info){
    return GetFileInformationByHandle(h,&info)&&!(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)
        &&((info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0)==directory&&(directory||info.nNumberOfLinks==1);
}
bool Stable(const BY_HANDLE_FILE_INFORMATION& a,const BY_HANDLE_FILE_INFORMATION& b){return a.dwVolumeSerialNumber==b.dwVolumeSerialNumber
    &&a.nFileIndexHigh==b.nFileIndexHigh&&a.nFileIndexLow==b.nFileIndexLow&&a.nFileSizeHigh==b.nFileSizeHigh&&a.nFileSizeLow==b.nFileSizeLow
    &&a.ftLastWriteTime.dwHighDateTime==b.ftLastWriteTime.dwHighDateTime&&a.ftLastWriteTime.dwLowDateTime==b.ftLastWriteTime.dwLowDateTime;}
Code Readback(const std::wstring& path,const std::wstring& expected,std::uint64_t length,const Digest& digest){
    // Observation must never deny a native writer/rename/delete. Concurrent
    // mutation is rejected by content/identity/size/time/path and queue checks.
    File f;f.h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(f.h==INVALID_HANDLE_VALUE)return Code::ReadbackFailure;
    BY_HANDLE_FILE_INFORMATION before{},after{};
    if(!Attributes(f.h,false,before))return Code::PathRejected;
    auto final=Final(f.h);if(!final||!SamePath(*final,expected))return Code::PathRejected;
    auto size=(static_cast<std::uint64_t>(before.nFileSizeHigh)<<32)|before.nFileSizeLow;
    if(size!=length||size>MaxPayload)return Code::ContentMismatch;
#if defined(STONKS_NATIVE_SAVE_WITNESS_CHECK)
    if(detail::ReadbackSnapshotForCheck)detail::ReadbackSnapshotForCheck(detail::ReadbackCheckContext);
#endif
    Hash hash;std::array<std::byte,65536> bytes{};std::uint64_t total=0;
    while(total<length){DWORD read=0;auto amount=static_cast<DWORD>(std::min<std::uint64_t>(bytes.size(),length-total));
        if(!ReadFile(f.h,bytes.data(),amount,&read,nullptr)||!read||read>amount)return Code::ReadbackFailure;
        if(!hash.Add(bytes.data(),read))return Code::HashFailure;total+=read;}
    DWORD extra=0;if(!ReadFile(f.h,bytes.data(),1,&extra,nullptr)||extra)return Code::ContentMismatch;
    Digest actual{};if(!hash.Finish(actual))return Code::HashFailure;
    final=Final(f.h);if(!Attributes(f.h,false,after)||!Stable(before,after)||!final||!SamePath(*final,expected))return Code::PathRejected;
    return actual==digest?Code::FileGenerationMatched:Code::ContentMismatch;
}
}
std::optional<Pins> NativePins(hostopening::Edition e)noexcept{
    if(e==hostopening::Edition::Gog)return Pins{0x2458cf0,0x22fa312,0x24593e0,0x2458d2f,0xc9f752};
    if(e==hostopening::Edition::Steam)return Pins{0x2489400,0x232aa22,0x2489af0,0x248943f,0xcb0822};return {};
}
NativeSaveWitness::NativeSaveWitness(std::uint32_t thread)noexcept:thread_(thread){}
NativeSaveWitness::~NativeSaveWitness(){if(rootHandle_)CloseHandle(static_cast<HANDLE>(rootHandle_));}
Code NativeSaveWitness::ReadCapturedFile(std::string_view actual,const std::wstring& expected,std::uint64_t length,const Digest& digest)noexcept{
    try{auto path=FromUtf8(actual);if(!path||!SamePath(*path,expected))return Code::PathRejected;
        return Readback(*path,expected,length,digest);
    }catch(...){return Code::ReadbackFailure;}
}
Code NativeSaveWitness::Fail(Code c)noexcept{if(failure_==Code::Accepted)failure_=c;matched_=false;return c;}
Code NativeSaveWitness::CheckEngine(const Ticket& t)const noexcept{
    if(!thread_||GetCurrentThreadId()!=thread_)return Code::WrongThread;
    if(!context_)return Code::WrongOrder;if(t!=ticket_)return Code::IgnoredForeign;return failure_;
}
ArmResult NativeSaveWitness::Arm(const Context& c,const std::filesystem::path& root)noexcept{
    std::lock_guard lock(mutex_);
    if(!thread_||GetCurrentThreadId()!=thread_)return {Code::WrongThread,{}};
    if(context_)return {Code::WrongOrder,{}};
    try{
        auto pins=NativePins(c.edition);
        if(!pins||!KeyValid(c.world)||!KeyValid(c.session)||!KeyValid(c.host)||!c.creationEpoch||!Id(c.creationEpoch)
            ||c.controllerId<0||!Id(static_cast<std::uint64_t>(c.controllerId))||!Slot(c.slot))return {Code::InvalidInput,{}};
        auto full=Full(root.native());if(!full||full->size()+14>MaxPathBytes)return {Code::PathRejected,{}};
        File directory;directory.h=CreateFileW(full->c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(directory.h==INVALID_HANDLE_VALUE)return {Code::PathRejected,{}};
        BY_HANDLE_FILE_INFORMATION info{};auto final=Final(directory.h);
        if(!Attributes(directory.h,true,info)||!final||!SamePath(*full,*final))return {Code::PathRejected,{}};
        Ticket ticket;if(BCryptGenRandom(nullptr,ticket.generation.data(),static_cast<ULONG>(ticket.generation.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0||!KeyValid(ticket.generation))return {Code::HashFailure,{}};
        auto expected=*final+L"\\savedb.9800";context_=c;root_=std::move(*final);expectedPath_=std::move(expected);pins_=*pins;ticket_=ticket;
        rootHandle_=directory.h;directory.h=INVALID_HANDLE_VALUE;return {Code::Accepted,ticket_};
    }catch(...){return {Code::Capacity,{}};}
}
BeginResult NativeSaveWitness::BeginWrite(const WriterEntry& e)noexcept{
    Token token;
    {
        std::lock_guard lock(mutex_);
        if(!context_)return {Code::WrongOrder,{}};if(e.ticket!=ticket_)return {Code::IgnoredForeign,{}};
        if(failure_!=Code::Accepted)return {failure_,{}};
        if(e.entryRva!=pins_.writerEntry||e.callerReturnRva!=pins_.writerCallerReturn)return {Fail(Code::WrongBoundary),{}};
        if(!e.saveJob||!Id(e.jobId)||e.bytes.empty()||e.bytes.size()>MaxPayload||!e.bytes.data())return {Fail(Code::InvalidInput),{}};
        if(used_==pending_.size())return {Fail(Code::Capacity),{}};
        auto& p=pending_[used_++];p.used=true;p.job=e.jobId;p.length=e.bytes.size();token={ticket_,static_cast<std::uint32_t>(used_)};
    }
    Digest digest{};Hash hash;const bool good=hash.Add(e.bytes.data(),e.bytes.size())&&hash.Finish(digest);
    std::lock_guard lock(mutex_);auto* p=Find(token);if(!p)return {Fail(Code::ConflictingEvidence),{}};
    if(!good)return {Fail(Code::HashFailure),{}};p->sha=digest;p->hashReady=true;matched_=false;return {Code::Accepted,token};
}
NativeSaveWitness::Pending* NativeSaveWitness::Find(const Token& token)noexcept{
    if(!context_||token.ticket!=ticket_||!token.sequence||token.sequence>used_)return nullptr;return &pending_[token.sequence-1];
}
Code NativeSaveWitness::ResolvedPath(const Token& token,std::uint64_t entry,std::uint64_t caller,std::string_view path)noexcept{
    std::lock_guard lock(mutex_);auto* p=Find(token);if(!p)return Code::IgnoredForeign;
    if(failure_!=Code::Accepted)return failure_;
    if(entry!=pins_.normalizerEntry||caller!=pins_.normalizerCallerReturn)return Fail(Code::WrongBoundary);
    if(path.empty()||path.size()>MaxPathBytes||path.find('\0')!=path.npos)return Fail(Code::InvalidInput);
    if(p->ended)return Fail(Code::WrongOrder);
    if(p->pathReady)return p->pathLength==path.size()&&std::memcmp(p->path.data(),path.data(),path.size())==0?Code::Duplicate:Fail(Code::ConflictingEvidence);
    std::memcpy(p->path.data(),path.data(),path.size());p->pathLength=path.size();p->pathReady=true;return Code::Accepted;
}
Code NativeSaveWitness::EndWrite(const Token& token,bool success)noexcept{
    std::lock_guard lock(mutex_);auto* p=Find(token);if(!p)return Code::IgnoredForeign;
    if(failure_!=Code::Accepted)return failure_;
    if(p->ended)return p->nativeSuccess==success?Code::Duplicate:Fail(Code::ConflictingEvidence);
    p->ended=true;p->nativeSuccess=success;return Code::Accepted;
}
Code NativeSaveWitness::BindIndexSubmission(const Ticket& ticket,std::uint64_t caller,std::uint64_t group,std::int64_t after)noexcept{
    std::lock_guard lock(mutex_);auto code=CheckEngine(ticket);if(code!=Code::Accepted)return code;
    if(caller!=pins_.indexGroupReturn)return Fail(Code::WrongBoundary);
    if(!Id(group)||after<0||static_cast<std::uint64_t>(after)!=group)return Fail(Code::InvalidInput);
    for(std::size_t i=0;i<jobCount_;++i)if(jobs_[i]==group)return group==latest_?Code::Duplicate:Fail(Code::ConflictingEvidence);
    if(jobCount_==jobs_.size())return Fail(Code::Capacity);jobs_[jobCount_++]=group;latest_=group;matched_=false;return Code::Accepted;
}
Code NativeSaveWitness::Drain(const Ticket& ticket)noexcept{
    std::lock_guard lock(mutex_);auto code=CheckEngine(ticket);if(code!=Code::Accepted)return code;
    if(!jobCount_)return Code::Pending;
    try{
        std::size_t found=0;Pending* current=nullptr;
        for(auto& p:pending_)if(p.used&&p.job==latest_){++found;current=&p;}
        if(found>1)return Fail(Code::ConflictingEvidence);
        for(const auto& p:pending_)if(p.used&&std::find(jobs_.begin(),jobs_.begin()+jobCount_,p.job)==jobs_.begin()+jobCount_){
            if(!p.ended||!p.pathReady)return Code::Pending;
            auto path=FromUtf8({p.path.data(),p.pathLength});
            if(path&&SamePath(*path,expectedPath_))return Code::Pending; // racing next index group not yet bound
        }
        if(!current||!current->hashReady||!current->ended)return Code::Pending;
        if(!current->nativeSuccess)return Fail(Code::NativeWriteFailure);
        if(!current->pathReady)return Code::Pending;
        auto full=FromUtf8({current->path.data(),current->pathLength});
        if(!full||!SamePath(*full,expectedPath_))return Fail(Code::PathRejected);
        return Code::Accepted;
    }catch(...){return Fail(Code::Capacity);}
}
Result NativeSaveWitness::ResultFor(Code code)const noexcept{
    Result result;result.code=code;result.ticket=ticket_;result.jobId=latest_;
    for(const auto& p:pending_)if(p.used&&p.job==latest_&&p.hashReady){result.byteCount=p.length;result.expectedSha256=p.sha;break;}
    result.fileGenerationMatched=code==Code::FileGenerationMatched&&matched_&&failure_==Code::Accepted;return result;
}
Result NativeSaveWitness::Evidence(const Ticket& ticket)const noexcept{
    std::lock_guard lock(mutex_);auto code=CheckEngine(ticket);if(code!=Code::Accepted)return Result{code};
    return ResultFor(matched_?Code::FileGenerationMatched:Code::Pending);
}
Result NativeSaveWitness::VerifyLatest(const Ticket& ticket,const Completion& completion)noexcept{
    auto code=Drain(ticket);if(code!=Code::Accepted){std::lock_guard lock(mutex_);return ResultFor(code);}
    std::unique_lock lock(mutex_);code=CheckEngine(ticket);if(code!=Code::Accepted)return Result{code};
    if(completion.fields.id!=latest_)return ResultFor(Code::IgnoredForeign);
    if(!completion.fields.status||!std::isfinite(*completion.fields.status)||*completion.fields.status!=1.0
        ||!completion.fields.errorCode||!std::isfinite(*completion.fields.errorCode)||*completion.fields.errorCode!=0.0
        ||!completion.wholeHandlerReturned||completion.savedbIdAfter!=-1||completion.savePending||completion.switchCommitPending)return ResultFor(Fail(Code::MissingCompletion));
    Pending p;for(const auto& candidate:pending_)if(candidate.used&&candidate.job==latest_)p=candidate;
    const auto job=latest_;const auto writes=used_;std::wstring expected;
    try{expected=expectedPath_;}catch(...){return ResultFor(Fail(Code::Capacity));}
    lock.unlock();
    try{code=Readback(expected,expected,p.length,p.sha);}catch(...){code=Code::ReadbackFailure;}
    lock.lock();if(failure_!=Code::Accepted)return ResultFor(failure_);
    if(job!=latest_||writes!=used_)return ResultFor(Fail(Code::ConflictingEvidence));
    std::size_t count=0;for(const auto& candidate:pending_)if(candidate.used&&candidate.job==job)++count;
    if(count!=1)return ResultFor(Fail(Code::ConflictingEvidence));
    if(code!=Code::FileGenerationMatched)return ResultFor(Fail(code));matched_=true;return ResultFor(code);
}
const char* CodeName(Code c)noexcept{switch(c){case Code::Accepted:return "Accepted";case Code::Duplicate:return "Duplicate";case Code::Pending:return "Pending";case Code::IgnoredForeign:return "IgnoredForeign";case Code::WrongThread:return "WrongThread";case Code::InvalidInput:return "InvalidInput";case Code::WrongBoundary:return "WrongBoundary";case Code::WrongOrder:return "WrongOrder";case Code::Capacity:return "Capacity";case Code::HashFailure:return "HashFailure";case Code::PathRejected:return "PathRejected";case Code::NativeWriteFailure:return "NativeWriteFailure";case Code::ConflictingEvidence:return "ConflictingEvidence";case Code::ReadbackFailure:return "ReadbackFailure";case Code::ContentMismatch:return "ContentMismatch";case Code::MissingCompletion:return "MissingCompletion";case Code::FileGenerationMatched:return "FileGenerationMatched";default:return "Unknown";}}
}
