#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winternl.h>
#include <bcrypt.h>
#pragma comment(lib,"bcrypt.lib")
#include "native-snapshot-stager.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace stonks::nativesnapshot {
#if defined(STONKS_NATIVE_SNAPSHOT_CHECK)
namespace detail {void(*AfterSourceOpenForCheck)(void*)noexcept=nullptr;void* CheckContext=nullptr;
    void(*BeforePublicationForCheck)(void*,const wchar_t*)noexcept=nullptr;
    const char* StageForCheck="idle";DWORD ErrorForCheck=0,RenameErrorForCheck=0;}
#define SNAPSHOT_STAGE(s) (detail::StageForCheck=(s))
#else
#define SNAPSHOT_STAGE(s) ((void)0)
#endif
namespace {
using Digest=hostopening::Digest;
constexpr DWORD Shared=FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE;
constexpr std::size_t MaxPath=240,MaxMeta=512;
static_assert(sizeof(void*)==8&&sizeof(IO_STATUS_BLOCK)==16);
static_assert(offsetof(FILE_RENAME_INFO,RootDirectory)==8&&offsetof(FILE_RENAME_INFO,FileNameLength)==16&&offsetof(FILE_RENAME_INFO,FileName)==20);
using SetInformation=NTSTATUS(NTAPI*)(HANDLE,PIO_STATUS_BLOCK,PVOID,ULONG,FILE_INFORMATION_CLASS);
using StatusError=ULONG(NTAPI*)(NTSTATUS);
struct Rejected {Code code;};
void Require(bool condition,Code code){if(!condition){
#if defined(STONKS_NATIVE_SNAPSHOT_CHECK)
    detail::ErrorForCheck=GetLastError();
#endif
    throw Rejected{code};}}
struct File {
    HANDLE h=INVALID_HANDLE_VALUE;
    File()=default;File(const File&)=delete;File& operator=(const File&)=delete;
    ~File(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
};
bool Same(std::wstring_view a,std::wstring_view b){return a.size()==b.size()&&CompareStringOrdinal(a.data(),static_cast<int>(a.size()),b.data(),static_cast<int>(b.size()),TRUE)==CSTR_EQUAL;}
bool Under(std::wstring_view a,std::wstring_view b){return Same(a,b)||(a.size()>b.size()&&(b.back()=='\\'||a[b.size()]=='\\')&&Same(a.substr(0,b.size()),b));}
std::wstring Full(const std::filesystem::path& p){
    auto s=p.native();Require(s.size()>=3&&s.size()<=MaxPath&&s.find(L'\0')==s.npos
        &&((s[0]>='A'&&s[0]<='Z')||(s[0]>='a'&&s[0]<='z'))&&s[1]==':'&&(s[2]=='\\'||s[2]=='/'),Code::InvalidRoot);
    std::replace(s.begin(),s.end(),L'/',L'\\');while(s.size()>3&&s.back()=='\\')s.pop_back();
    std::array<wchar_t,MaxPath+1> out{};auto n=GetFullPathNameW(s.c_str(),static_cast<DWORD>(out.size()),out.data(),nullptr);
    Require(n&&n<out.size()&&Same(s,{out.data(),n}),Code::InvalidRoot);return s;
}
std::wstring Final(HANDLE h){
    std::array<wchar_t,MaxPath+5> out{};auto n=GetFinalPathNameByHandleW(h,out.data(),static_cast<DWORD>(out.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
    Require(n&&n<out.size(),Code::PathRejected);std::wstring s(out.data(),n);if(s.starts_with(L"\\\\?\\"))s.erase(0,4);return Full(s);
}
BY_HANDLE_FILE_INFORMATION Info(HANDLE h,bool directory){
    BY_HANDLE_FILE_INFORMATION i{};Require(GetFileInformationByHandle(h,&i)&&!(i.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)
        &&((i.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0)==directory&&(directory||i.nNumberOfLinks==1),Code::PathRejected);return i;
}
bool Identity(const BY_HANDLE_FILE_INFORMATION& a,const BY_HANDLE_FILE_INFORMATION& b){return a.dwVolumeSerialNumber==b.dwVolumeSerialNumber
    &&a.nFileIndexHigh==b.nFileIndexHigh&&a.nFileIndexLow==b.nFileIndexLow;}
bool Stable(const BY_HANDLE_FILE_INFORMATION& a,const BY_HANDLE_FILE_INFORMATION& b){return Identity(a,b)&&a.nFileSizeHigh==b.nFileSizeHigh&&a.nFileSizeLow==b.nFileSizeLow
    &&a.ftLastWriteTime.dwHighDateTime==b.ftLastWriteTime.dwHighDateTime&&a.ftLastWriteTime.dwLowDateTime==b.ftLastWriteTime.dwLowDateTime
    &&a.ftCreationTime.dwHighDateTime==b.ftCreationTime.dwHighDateTime&&a.ftCreationTime.dwLowDateTime==b.ftCreationTime.dwLowDateTime;}
std::uint64_t Size(const BY_HANDLE_FILE_INFORMATION& i){return (static_cast<std::uint64_t>(i.nFileSizeHigh)<<32)|i.nFileSizeLow;}
void NoReparseAncestry(const std::wstring& root){
    auto p=std::filesystem::path(root);
    for(;;){auto a=GetFileAttributesW(p.c_str());Require(a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_DIRECTORY)&&!(a&FILE_ATTRIBUTE_REPARSE_POINT),Code::PathRejected);
        auto next=p.parent_path();if(next==p||next.empty())break;p=std::move(next);}
}
void OpenDirectory(File& f,const std::wstring& path,DWORD access=FILE_READ_ATTRIBUTES,DWORD sharing=Shared){
    NoReparseAncestry(path);f.h=CreateFileW(path.c_str(),access,sharing,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    Require(f.h!=INVALID_HANDLE_VALUE,Code::PathRejected);(void)Info(f.h,true);Require(Same(Final(f.h),path),Code::PathRejected);
}
std::vector<std::unique_ptr<File>> PinPrivateAncestors(const std::wstring& root){
    std::vector<std::unique_ptr<File>> pins;auto current=std::filesystem::path(root).parent_path();
    for(;;){SNAPSHOT_STAGE("private_ancestor_guard");auto f=std::make_unique<File>();OpenDirectory(*f,current.native(),FILE_LIST_DIRECTORY|FILE_READ_ATTRIBUTES,FILE_SHARE_READ);pins.push_back(std::move(f));
        auto parent=current.parent_path();if(parent==current||parent.empty())break;current=std::move(parent);}
    return pins;
}
void DirectoryStill(File& f,const std::wstring& path,const BY_HANDLE_FILE_INFORMATION& initial){
    Require(Identity(initial,Info(f.h,true))&&Same(Final(f.h),path),Code::PathRejected);
    File current;OpenDirectory(current,path);Require(Identity(initial,Info(current.h,true)),Code::PathRejected);
}
struct Hash {
    BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE handle=nullptr;
    Hash(){Require(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0,Code::Unavailable);
        if(BCryptCreateHash(algorithm,&handle,nullptr,0,nullptr,0,0)<0){BCryptCloseAlgorithmProvider(algorithm,0);algorithm=nullptr;throw Rejected{Code::Unavailable};}}
    ~Hash(){if(handle)BCryptDestroyHash(handle);if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);}
    void Add(const void* p,std::size_t n){Require(n<=savewitness::MaxPayload&&BCryptHashData(handle,reinterpret_cast<PUCHAR>(const_cast<void*>(p)),static_cast<ULONG>(n),0)>=0,Code::Unavailable);}
    Digest Finish(){Digest d{};Require(BCryptFinishHash(handle,d.data(),static_cast<ULONG>(d.size()),0)>=0,Code::Unavailable);return d;}
};
Digest HashBytes(std::string_view s){Hash h;h.Add(s.data(),s.size());return h.Finish();}
std::wstring Hex(const hostopening::Key& key){constexpr wchar_t digits[]=L"0123456789abcdef";std::wstring s;for(auto n:key){s+=digits[n>>4];s+=digits[n&15];}return s;}
std::wstring RandomName(){hostopening::Key k{};Require(BCryptGenRandom(nullptr,k.data(),static_cast<ULONG>(k.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0,Code::Unavailable);return L".stage-"+Hex(k);}
void Number(std::string& s,std::uint64_t n,unsigned count){for(unsigned i=0;i<count;++i)s+=static_cast<char>((n>>(i*8))&255);}
template<class T>void Fixed(std::string& s,const T& v){s.append(reinterpret_cast<const char*>(v.data()),v.size());}
std::string Metadata(const generation::Record& record){
    std::string s="NFS1";s+='\1';s+='\0';Fixed(s,record.receiptId);Fixed(s,record.fingerprint);
    const auto& path=record.manifest.submission.pendingRow.relativeMainPath;Number(s,path.size(),4);s+=path;
    const auto& w=record.manifest.world;for(const auto* f:{&w.main,&w.settings,&w.index}){Number(s,f->byteCount,8);Fixed(s,f->expectedSha256);}
    Require(s.size()<=MaxMeta,Code::Capacity);return s;
}
void OpenRead(File& f,const std::wstring& path,Code unavailable){
    Require(path.size()<=MaxPath,Code::Capacity);f.h=CreateFileW(path.c_str(),GENERIC_READ,Shared,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    Require(f.h!=INVALID_HANDLE_VALUE,unavailable);(void)Info(f.h,false);Require(Same(Final(f.h),path),Code::PathRejected);
}
void WriteAll(HANDLE output,const void* p,std::size_t size){auto* bytes=static_cast<const std::byte*>(p);while(size){DWORD written=0;
    const auto amount=static_cast<DWORD>(std::min<std::size_t>(size,65536));Require(WriteFile(output,bytes,amount,&written,nullptr)&&written&&written<=amount,Code::PrivateWriteFailure);bytes+=written;size-=written;}}
Digest ReadHash(HANDLE h,std::uint64_t length,HANDLE output=INVALID_HANDLE_VALUE){
    LARGE_INTEGER zero{};Require(SetFilePointerEx(h,zero,nullptr,FILE_BEGIN),Code::SourceReadFailure);Hash hash;std::array<std::byte,65536> bytes{};std::uint64_t total=0;
    while(total<length){DWORD read=0;auto amount=static_cast<DWORD>(std::min<std::uint64_t>(bytes.size(),length-total));
        Require(ReadFile(h,bytes.data(),amount,&read,nullptr)&&read&&read<=amount,Code::SourceReadFailure);hash.Add(bytes.data(),read);if(output!=INVALID_HANDLE_VALUE)WriteAll(output,bytes.data(),read);total+=read;}
    DWORD extra=0;Require(ReadFile(h,bytes.data(),1,&extra,nullptr)&&!extra,Code::SourceChanged);return hash.Finish();
}
void CheckFile(File& file,const std::wstring& path,const BY_HANDLE_FILE_INFORMATION& initial,std::uint64_t length,const Digest& expected){
    Require(Stable(initial,Info(file.h,false))&&Size(initial)==length&&Same(Final(file.h),path),Code::SourceChanged);
    Require(ReadHash(file.h,length)==expected,Code::SourceChanged);
    Require(Stable(initial,Info(file.h,false))&&Same(Final(file.h),path),Code::SourceChanged);
    File current;OpenRead(current,path,Code::SourceReadFailure);Require(Stable(initial,Info(current.h,false)),Code::SourceChanged);
}
void NewOutput(File& f,const std::wstring& path){
    Require(path.size()<=MaxPath,Code::Capacity);f.h=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    Require(f.h!=INVALID_HANDLE_VALUE,Code::PrivateWriteFailure);(void)Info(f.h,false);Require(Same(Final(f.h),path),Code::PathRejected);
}
constexpr std::array<const wchar_t*,4> Roles{L"world.save",L"settings.ini",L"savedb.9800",L"generation.nfs1"};
void ExactDirectory(const std::wstring& directory){
    WIN32_FIND_DATAW data{};auto find=FindFirstFileW((directory+L"\\*").c_str(),&data);Require(find!=INVALID_HANDLE_VALUE,Code::Conflict);
    std::array<bool,4> found{};bool good=true;
    do{const std::wstring_view name=data.cFileName;if(name==L"."||name==L"..")continue;
        auto it=std::find(Roles.begin(),Roles.end(),name);if(it==Roles.end()||(data.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))){good=false;break;}
        const auto n=static_cast<std::size_t>(it-Roles.begin());if(found[n]){good=false;break;}found[n]=true;
    }while(FindNextFileW(find,&data));const auto error=GetLastError();FindClose(find);
    Require(good&&error==ERROR_NO_MORE_FILES&&std::all_of(found.begin(),found.end(),[](bool b){return b;}),Code::Conflict);
}
void VerifyComplete(const std::wstring& path,const generation::Record& record,const std::string& metadata){
    File directory;OpenDirectory(directory,path);const auto directoryId=Info(directory.h,true);ExactDirectory(path);
    const auto& w=record.manifest.world;const std::array<worldwitness::FileGeneration,4> expected{w.main,w.settings,w.index,{metadata.size(),HashBytes(metadata)}};
    for(unsigned i=0;i<Roles.size();++i){File f;const auto file=path+L"\\"+Roles[i];OpenRead(f,file,Code::Conflict);const auto info=Info(f.h,false);
        Require(Size(info)==expected[i].byteCount&&Size(info)<=savewitness::MaxPayload,Code::Conflict);CheckFile(f,file,info,expected[i].byteCount,expected[i].expectedSha256);}
    DirectoryStill(directory,path,directoryId);ExactDirectory(path);
}
}
Result Stage(generation::Store& store,const hostopening::Key& receipt,const std::filesystem::path& nativeRoot,const std::filesystem::path& snapshotRoot)noexcept{
    Result result;result.generationReceipt=receipt;
    try{
        SNAPSHOT_STAGE("receipt_lookup");
        auto lookup=store.LookupReceipt(receipt);if(lookup.code==generation::Code::Missing){result.code=Code::MissingReceipt;return result;}
        Require(lookup.code==generation::Code::Stored&&lookup.record&&lookup.record->receiptId==receipt,Code::ReceiptRejected);const auto& record=*lookup.record;
        const auto native=Full(nativeRoot),privateRoot=Full(snapshotRoot);Require(native.size()>3&&privateRoot.size()>3&&!Under(native,privateRoot)&&!Under(privateRoot,native),Code::InvalidRoot);
        Require(privateRoot.size()+64<=MaxPath,Code::Capacity);
        SNAPSHOT_STAGE("root_guards");auto privatePins=PinPrivateAncestors(privateRoot);
        SNAPSHOT_STAGE("native_root_guard");File nativeDirectory,privateDirectory;OpenDirectory(nativeDirectory,native);
        SNAPSHOT_STAGE("private_root_guard");OpenDirectory(privateDirectory,privateRoot,FILE_LIST_DIRECTORY|FILE_READ_ATTRIBUTES|FILE_ADD_FILE|FILE_ADD_SUBDIRECTORY|FILE_TRAVERSE,FILE_SHARE_READ);
        const auto nativeId=Info(nativeDirectory.h,true),privateId=Info(privateDirectory.h,true);
        const auto completeName=L"g-"+Hex(receipt),complete=privateRoot+L"\\"+completeName;const auto metadata=Metadata(record);
        const auto attributes=GetFileAttributesW(complete.c_str());
        if(attributes!=INVALID_FILE_ATTRIBUTES){try{VerifyComplete(complete,record,metadata);DirectoryStill(privateDirectory,privateRoot,privateId);result.code=Code::Duplicate;result.completePath=complete;result.preservedGeneration=true;return result;}catch(...){throw Rejected{Code::Conflict};}}
        Require(GetLastError()==ERROR_FILE_NOT_FOUND||GetLastError()==ERROR_PATH_NOT_FOUND,Code::PrivateWriteFailure);
        const auto& row=record.manifest.submission.pendingRow;std::wstring relative(row.relativeMainPath.begin(),row.relativeMainPath.end());std::replace(relative.begin(),relative.end(),L'/',L'\\');
        SNAPSHOT_STAGE("native_open");
        const std::array<std::wstring,3> inputs{native+L"\\"+relative,native+L"\\settings.ini",native+L"\\savedb.9800"};
        File slotDirectory;OpenDirectory(slotDirectory,native+L"\\"+std::wstring(row.slot.begin(),row.slot.end()));const auto slotId=Info(slotDirectory.h,true);
        std::array<File,3> sources;std::array<BY_HANDLE_FILE_INFORMATION,3> info{};const auto& w=record.manifest.world;
        const std::array<worldwitness::FileGeneration,3> expected{w.main,w.settings,w.index};
        for(unsigned i=0;i<sources.size();++i){OpenRead(sources[i],inputs[i],Code::SourceReadFailure);info[i]=Info(sources[i].h,false);Require(Size(info[i])==expected[i].byteCount&&Size(info[i])<=savewitness::MaxPayload,Code::SourceChanged);}
#if defined(STONKS_NATIVE_SNAPSHOT_CHECK)
        if(detail::AfterSourceOpenForCheck)detail::AfterSourceOpenForCheck(detail::CheckContext);
#endif
        SNAPSHOT_STAGE("private_stage_create");std::wstring staging;
        for(unsigned attempt=0;attempt<4;++attempt){staging=privateRoot+L"\\"+RandomName();if(CreateDirectoryW(staging.c_str(),nullptr))break;
            Require(GetLastError()==ERROR_ALREADY_EXISTS,Code::PrivateWriteFailure);staging.clear();}
        Require(!staging.empty(),Code::Capacity);result.retainedStagingPath=staging;
        File stagingDirectory;OpenDirectory(stagingDirectory,staging,FILE_READ_ATTRIBUTES|DELETE,FILE_SHARE_READ);const auto stagingId=Info(stagingDirectory.h,true);
        SNAPSHOT_STAGE("private_copy");
        for(unsigned i=0;i<sources.size();++i){DirectoryStill(privateDirectory,privateRoot,privateId);DirectoryStill(stagingDirectory,staging,stagingId);
            File output;const auto destination=staging+L"\\"+Roles[i];NewOutput(output,destination);
            Require(ReadHash(sources[i].h,expected[i].byteCount,output.h)==expected[i].expectedSha256,Code::SourceChanged);
            Require(FlushFileBuffers(output.h),Code::PrivateWriteFailure);CheckFile(sources[i],inputs[i],info[i],expected[i].byteCount,expected[i].expectedSha256);
            Require(Size(Info(output.h,false))==expected[i].byteCount&&ReadHash(output.h,expected[i].byteCount)==expected[i].expectedSha256,Code::PrivateWriteFailure);
        }
        {File output;NewOutput(output,staging+L"\\"+Roles[3]);WriteAll(output.h,metadata.data(),metadata.size());Require(FlushFileBuffers(output.h),Code::PrivateWriteFailure);}
        SNAPSHOT_STAGE("private_verify");VerifyComplete(staging,record,metadata);
        SNAPSHOT_STAGE("native_recheck");
        for(unsigned i=0;i<sources.size();++i)CheckFile(sources[i],inputs[i],info[i],expected[i].byteCount,expected[i].expectedSha256);
        DirectoryStill(nativeDirectory,native,nativeId);DirectoryStill(slotDirectory,native+L"\\"+std::wstring(row.slot.begin(),row.slot.end()),slotId);
        DirectoryStill(privateDirectory,privateRoot,privateId);DirectoryStill(stagingDirectory,staging,stagingId);
        // All private CREATE/write/flush operations are now finished. The
        // directory's creation guard must share DELETE for its own rename.
        // Retain the original identity across reopening; a swapped path rejects
        // before any rename, and the protected destination ancestry stays pinned.
        SNAPSHOT_STAGE("publication_stage_reopen");File stagingIdentityGuard;OpenDirectory(stagingIdentityGuard,staging);
        Require(Identity(stagingId,Info(stagingIdentityGuard.h,true)),Code::PathRejected);
        Require(CloseHandle(stagingDirectory.h),Code::PathRejected);stagingDirectory.h=INVALID_HANDLE_VALUE;
        OpenDirectory(stagingDirectory,staging,FILE_READ_ATTRIBUTES|DELETE,Shared);
        Require(Identity(stagingId,Info(stagingDirectory.h,true)),Code::PathRejected);
        DirectoryStill(privateDirectory,privateRoot,privateId);VerifyComplete(staging,record,metadata);
        // Keep a no-DELETE parent guard continuously across the creation ->
        // publication transition. Native IopOpenLinkOrRenameTarget must be able
        // to open the parent for WRITE_DATA: our own handle requests only the
        // documented TRAVERSE|READ_ATTRIBUTES. No private data write/create is
        // possible below this point. Ancestor LIST/shareREAD pins stay held.
        SNAPSHOT_STAGE("publication_parent_transition");File publicationParent;
        OpenDirectory(publicationParent,privateRoot,FILE_READ_ATTRIBUTES|FILE_TRAVERSE,FILE_SHARE_READ|FILE_SHARE_WRITE);
        Require(Identity(privateId,Info(publicationParent.h,true)),Code::PathRejected);
        Require(CloseHandle(privateDirectory.h),Code::PathRejected);privateDirectory.h=INVALID_HANDLE_VALUE;
        DirectoryStill(publicationParent,privateRoot,privateId);
        auto ntdll=GetModuleHandleW(L"ntdll.dll");Require(ntdll!=nullptr,Code::Unavailable);
        auto setInformation=reinterpret_cast<SetInformation>(GetProcAddress(ntdll,"NtSetInformationFile"));
        Require(setInformation!=nullptr,Code::Unavailable);
        alignas(FILE_RENAME_INFO) std::array<std::byte,512> renameBytes{};auto* rename=reinterpret_cast<FILE_RENAME_INFO*>(renameBytes.data());
        // Native class10 has this x64 layout. The single target component is
        // relative to the actual held parent object, never CWD/absolute parsing.
        rename->ReplaceIfExists=FALSE;rename->RootDirectory=publicationParent.h;rename->FileNameLength=static_cast<DWORD>(completeName.size()*sizeof(wchar_t));
        std::memcpy(rename->FileName,completeName.data(),rename->FileNameLength);
        const auto renameSize=static_cast<DWORD>(offsetof(FILE_RENAME_INFO,FileName)+rename->FileNameLength);
        SNAPSHOT_STAGE("directory_publish");
#if defined(STONKS_NATIVE_SNAPSHOT_CHECK)
        if(detail::BeforePublicationForCheck)detail::BeforePublicationForCheck(detail::CheckContext,staging.c_str());
#endif
        DirectoryStill(publicationParent,privateRoot,privateId);DirectoryStill(stagingDirectory,staging,stagingId);
        IO_STATUS_BLOCK io{};
        // All directory handles came from synchronous CreateFile (no OVERLAPPED).
        // Reject every non-final-success status, including STATUS_PENDING. No
        // success is inferred from an informational status or a changed name.
        const auto status=setInformation(stagingDirectory.h,&io,rename,renameSize,static_cast<FILE_INFORMATION_CLASS>(10));
        if(status!=0||io.Status!=0){
#if defined(STONKS_NATIVE_SNAPSHOT_CHECK)
            auto statusError=reinterpret_cast<StatusError>(GetProcAddress(ntdll,"RtlNtStatusToDosError"));
            detail::RenameErrorForCheck=statusError?statusError(status!=0?status:io.Status):static_cast<DWORD>(status);
#endif
            try{VerifyComplete(complete,record,metadata);DirectoryStill(publicationParent,privateRoot,privateId);result.code=Code::Duplicate;result.completePath=complete;result.preservedGeneration=true;return result;}catch(...){throw Rejected{Code::Conflict};}
        }
        // The actual source directory HANDLE was renamed atomically into its
        // pinned private parent, without replacing an existing target directory.
        SNAPSHOT_STAGE("published_verify");result.retainedStagingPath=complete;Require(Same(Final(stagingDirectory.h),complete),Code::PathRejected);
        DirectoryStill(publicationParent,privateRoot,privateId);VerifyComplete(complete,record,metadata);
        result.retainedStagingPath.clear();result.code=Code::Preserved;result.completePath=complete;result.preservedGeneration=true;return result;
    }catch(const Rejected& rejected){result.code=rejected.code;return result;}catch(...){result.code=Code::Unavailable;return result;}
}
const char* Name(Code code)noexcept{switch(code){case Code::Preserved:return "Preserved";case Code::Duplicate:return "Duplicate";case Code::MissingReceipt:return "MissingReceipt";case Code::ReceiptRejected:return "ReceiptRejected";case Code::InvalidRoot:return "InvalidRoot";case Code::PathRejected:return "PathRejected";case Code::SourceReadFailure:return "SourceReadFailure";case Code::SourceChanged:return "SourceChanged";case Code::PrivateWriteFailure:return "PrivateWriteFailure";case Code::Conflict:return "Conflict";case Code::Capacity:return "Capacity";default:return "Unavailable";}}
}
