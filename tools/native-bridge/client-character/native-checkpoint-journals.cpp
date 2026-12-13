#include "native-checkpoint-journals.hpp"
#include <Windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <cwctype>
#include <limits>

namespace stonks::clientreconcile {
#if defined(STONKS_CHECKPOINT_JOURNALS_CHECK)
namespace detail {void(*CopiedFileForCheck)(std::size_t,void*)noexcept=nullptr;void* CopiedFileContext=nullptr;}
#endif
namespace {
void Need(bool v,InventoryCode c){if(!v)throw c;}
struct File {
    HANDLE h=INVALID_HANDLE_VALUE;
    explicit File(HANDLE value):h(value){}
    ~File(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
    File(const File&)=delete;File& operator=(const File&)=delete;
    File(File&& v)noexcept:h(v.h){v.h=INVALID_HANDLE_VALUE;}
};
bool PathEqual(std::wstring_view a,std::wstring_view b){
    return a.size()==b.size()&&a.size()<32768&&CompareStringOrdinal(a.data(),static_cast<int>(a.size()),b.data(),static_cast<int>(b.size()),TRUE)==CSTR_EQUAL;
}
bool Final(HANDLE h,const std::filesystem::path& expected){
    std::array<wchar_t,2048> result{};
    const auto size=GetFinalPathNameByHandleW(h,result.data(),static_cast<DWORD>(result.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
    if(!size||size>=result.size())return false;
    std::wstring_view actual(result.data(),size);if(actual.starts_with(L"\\\\?\\"))actual.remove_prefix(4);
    return PathEqual(actual,expected.native());
}
bool Stable(const BY_HANDLE_FILE_INFORMATION& a,const BY_HANDLE_FILE_INFORMATION& b){
    return a.dwVolumeSerialNumber==b.dwVolumeSerialNumber&&a.nFileIndexHigh==b.nFileIndexHigh&&a.nFileIndexLow==b.nFileIndexLow
        &&a.nFileSizeHigh==b.nFileSizeHigh&&a.nFileSizeLow==b.nFileSizeLow&&a.ftLastWriteTime.dwHighDateTime==b.ftLastWriteTime.dwHighDateTime
        &&a.ftLastWriteTime.dwLowDateTime==b.ftLastWriteTime.dwLowDateTime&&a.nNumberOfLinks==b.nNumberOfLinks&&a.dwFileAttributes==b.dwFileAttributes;
}
std::vector<std::string> Names(const std::filesystem::path& root){
    std::vector<std::string> names;std::size_t entries=0;
    for(const auto& entry:std::filesystem::directory_iterator(root)){
        Need(++entries<=MaxJournalFiles+256,InventoryCode::Capacity);
        const auto attributes=GetFileAttributesW(entry.path().c_str());
        Need(attributes!=INVALID_FILE_ATTRIBUTES&&!(attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)),InventoryCode::UnsafeFile);
        auto extension=entry.path().extension().native();
        std::transform(extension.begin(),extension.end(),extension.begin(),[](wchar_t c){return static_cast<wchar_t>(towlower(c));});
        if(extension!=L".nwe")continue;
        const auto wide=entry.path().filename().native();
        Need(wide.size()>=38&&wide.size()<=64&&names.size()<MaxJournalFiles,InventoryCode::Capacity);
        std::string name;for(const auto c:wide){Need(c>0&&c<128,InventoryCode::UnsafeFile);name+=static_cast<char>(c);}
        for(std::size_t i=0;i<32;++i)Need((name[i]>='0'&&name[i]<='9')||(name[i]>='a'&&name[i]<='f'),InventoryCode::UnsafeFile);
        Need(name[32]=='-'&&name.ends_with(".nwe"),InventoryCode::UnsafeFile);
        const auto phase=std::string_view(name).substr(33,name.size()-37);
        Need(phase=="prepared"||phase=="reserved"||phase=="accepting"||phase=="rejecting"||phase=="fsa-prepared"||phase=="fsa-applied"||phase=="applied"||phase=="refunded",InventoryCode::UnsafeFile);
        names.push_back(std::move(name));
    }
    std::sort(names.begin(),names.end());Need(std::adjacent_find(names.begin(),names.end())==names.end(),InventoryCode::UnsafeFile);return names;
}
}
JournalInventory CopyJournalInventory(const std::filesystem::path& root)noexcept{
    JournalInventory out;try{
        Need(root.is_absolute()&&root==root.lexically_normal()&&root.native().size()<=1024&&root.root_name().native().size()==2
            &&root.root_name().native()[1]==L':'&&root.native().find(L'/')==std::wstring::npos,InventoryCode::InvalidRoot);
        std::vector<File> directories;auto current=root.root_path();
        const auto pin=[&](const std::filesystem::path& p){
            File directory(CreateFileW(p.c_str(),FILE_LIST_DIRECTORY|FILE_TRAVERSE|FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
            BY_HANDLE_FILE_INFORMATION info{};Need(directory.h!=INVALID_HANDLE_VALUE&&GetFileInformationByHandle(directory.h,&info)
                &&(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&!(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)&&Final(directory.h,p),InventoryCode::InvalidRoot);
            directories.push_back(std::move(directory));
        };
        pin(current);for(const auto& part:root.relative_path()){current/=part;pin(current);}
        const auto names=Names(root);out.files.reserve(names.size());out.fingerprints.reserve(names.size());
        // Retain every opened file until the COMPLETE inventory is checked.
        // Closing an earlier file while copying later files would allow its
        // bytes to change under the same basename, invisible to Names alone.
        std::vector<File> readPins;std::vector<BY_HANDLE_FILE_INFORMATION> snapshots;
        readPins.reserve(names.size());snapshots.reserve(names.size());
        for(const auto& name:names){
            const auto filePath=root/name;
            File file(CreateFileW(filePath.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr));
            BY_HANDLE_FILE_INFORMATION before{},after{};
            Need(file.h!=INVALID_HANDLE_VALUE&&GetFileInformationByHandle(file.h,&before)&&!(before.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))
                &&before.nNumberOfLinks==1&&Final(file.h,filePath),InventoryCode::UnsafeFile);
            const auto size=(static_cast<std::uint64_t>(before.nFileSizeHigh)<<32)|before.nFileSizeLow;
            Need(size&&size<=8192&&out.byteCount<=MaxJournalBytes-size,InventoryCode::Capacity);
            std::string bytes(static_cast<std::size_t>(size),'\0');DWORD count=0;
            Need(ReadFile(file.h,bytes.data(),static_cast<DWORD>(bytes.size()),&count,nullptr)&&count==bytes.size(),InventoryCode::Changed);
            char extra=0;Need(ReadFile(file.h,&extra,1,&count,nullptr)&&!count&&GetFileInformationByHandle(file.h,&after)&&Stable(before,after)&&Final(file.h,filePath),InventoryCode::Changed);
            custody::Digest hash{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(bytes.data()),static_cast<ULONG>(bytes.size()),hash.data(),static_cast<ULONG>(hash.size()))>=0,InventoryCode::Unavailable);
            out.fingerprints.push_back({name,size,hash});out.files.push_back({name,std::move(bytes)});out.byteCount+=size;
            snapshots.push_back(before);readPins.push_back(std::move(file));
#if defined(STONKS_CHECKPOINT_JOURNALS_CHECK)
            if(detail::CopiedFileForCheck)detail::CopiedFileForCheck(readPins.size(),detail::CopiedFileContext);
#endif
        }
        Need(Names(root)==names,InventoryCode::Changed);
        for(std::size_t i=0;i<readPins.size();++i){BY_HANDLE_FILE_INFORMATION after{};
            Need(GetFileInformationByHandle(readPins[i].h,&after)&&Stable(snapshots[i],after)&&Final(readPins[i].h,root/names[i]),InventoryCode::Changed);
        }
        out.code=InventoryCode::Copied;
    }catch(InventoryCode code){out.code=code;out.files.clear();out.fingerprints.clear();out.byteCount=0;}
    catch(...){out={};}
    return out;
}
const char* Name(InventoryCode c)noexcept{switch(c){
#define C(n) case InventoryCode::n:return #n
    C(Copied);C(InvalidRoot);C(UnsafeFile);C(Changed);C(Capacity);C(Unavailable);
#undef C
    }return "Unavailable";
}
}
