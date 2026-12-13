#include "native-actor-base.hpp"
#include <algorithm>
#include <cwctype>

namespace stonks::actorbase {
namespace {
struct Handle {HANDLE h=INVALID_HANDLE_VALUE;explicit Handle(HANDLE value=INVALID_HANDLE_VALUE):h(value){}~Handle(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;Handle(Handle&& o)noexcept:h(o.h){o.h=INVALID_HANDLE_VALUE;}};
struct Failure {DWORD error;};
void Need(bool yes){if(!yes)throw Failure{0};}
void Win(bool yes){if(!yes)throw Failure{GetLastError()};}
std::wstring Lower(std::wstring s){std::transform(s.begin(),s.end(),s.begin(),[](wchar_t c){return static_cast<wchar_t>(towlower(c));});return s;}
std::wstring Trim(std::wstring s){while(s.size()>7&&(s.back()==L'\\'||s.back()==L'/'))s.pop_back();return s;}
std::wstring Final(HANDLE h){std::wstring out(32768,L'\0');const auto n=GetFinalPathNameByHandleW(h,out.data(),static_cast<DWORD>(out.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);Win(n!=0);Need(n<out.size());out.resize(n);return Lower(Trim(std::move(out)));}
bool Directory(HANDLE h){BY_HANDLE_FILE_INFORMATION i{};return GetFileInformationByHandle(h,&i)&&(i.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&!(i.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT);}
bool File(HANDLE h,std::uint64_t size){BY_HANDLE_FILE_INFORMATION i{};return GetFileInformationByHandle(h,&i)&&!(i.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&i.nNumberOfLinks==1&&((static_cast<std::uint64_t>(i.nFileSizeHigh)<<32)|i.nFileSizeLow)==size;}
std::vector<Handle> Pins(const std::filesystem::path& root,StoreResult& result){
 result.stage="root_input";
 Need(root.is_absolute()&&root==root.lexically_normal()&&root.root_name().native().size()==2&&root.root_name().native()[1]==L':');
 std::vector<Handle> pins;auto part=root.root_path();std::vector<std::filesystem::path> paths{part};
 for(const auto& component:root.relative_path()){auto name=Lower(component.native());Need(!name.empty()&&name!=L"."&&name!=L".."&&!name.starts_with(L"saveslot_")&&name!=L"stonks_9800");part/=component;paths.push_back(part);}
 Need(paths.size()>1);for(const auto& p:paths){auto expected=Lower(Trim(L"\\\\?\\"+p.native()));result.stage="ancestor_open";Handle h(CreateFileW((L"\\\\?\\"+p.native()).c_str(),FILE_LIST_DIRECTORY|FILE_TRAVERSE|FILE_READ_ATTRIBUTES,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));Win(h.h!=INVALID_HANDLE_VALUE);result.stage="ancestor_guard";Need(Directory(h.h)&&Final(h.h)==expected);pins.push_back(std::move(h));}
 return pins;
}
std::wstring Filename(const hostopening::Key& key){constexpr wchar_t hex[]=L"0123456789abcdef";std::wstring out=L"world-";for(auto b:key){out+=hex[b>>4];out+=hex[b&15];}return out+L".nbas";}
bool Equal(HANDLE file,std::string_view expected){if(!File(file,expected.size()))return false;LARGE_INTEGER zero{};if(!SetFilePointerEx(file,zero,nullptr,FILE_BEGIN))return false;std::array<char,65536> chunk{};std::size_t at=0;
 while(at<expected.size()){DWORD n=0;const auto take=static_cast<DWORD>(std::min<std::size_t>(chunk.size(),expected.size()-at));if(!ReadFile(file,chunk.data(),take,&n,nullptr)||n!=take||!std::equal(chunk.begin(),chunk.begin()+n,expected.begin()+static_cast<std::ptrdiff_t>(at)))return false;at+=n;}return File(file,expected.size());}
}
StoreResult PersistDetached(const Record& record,const std::filesystem::path& root)noexcept{StoreResult out;const auto encoded=EncodeDetached(record);if(encoded.code!=Code::Captured){out.code=StoreCode::InvalidInput;return out;}
 try{auto pins=Pins(root,out);const auto name=Filename(record.provenance.world);const auto expected=Final(pins.back().h)+L"\\"+name;
  out.stage="create_new";
  const auto target=L"\\\\?\\"+(root/name).native();Handle file(CreateFileW(target.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_WRITE_THROUGH,nullptr));
  if(file.h==INVALID_HANDLE_VALUE){const auto error=GetLastError();if(error!=ERROR_FILE_EXISTS&&error!=ERROR_ALREADY_EXISTS)throw Failure{error};
   out.stage="existing_open";Handle existing(CreateFileW(target.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));Win(existing.h!=INVALID_HANDLE_VALUE);out.stage="existing_verify";
   if(Final(existing.h)!=expected||!Equal(existing.h,encoded.bytes)){out.code=StoreCode::Conflict;return out;}out.code=StoreCode::Duplicate;
  }else{out.stage="new_guard";Need(Final(file.h)==expected&&File(file.h,0));std::size_t at=0;out.stage="write";while(at<encoded.bytes.size()){DWORD written=0;const auto take=static_cast<DWORD>(std::min<std::size_t>(65536,encoded.bytes.size()-at));Win(WriteFile(file.h,encoded.bytes.data()+at,take,&written,nullptr)!=FALSE);Need(written==take);at+=written;}
   out.stage="flush";Win(FlushFileBuffers(file.h)!=FALSE);out.stage="readback";Need(Equal(file.h,encoded.bytes)&&Final(file.h)==expected);out.code=StoreCode::Stored;
  }
  out.fingerprint=record.fingerprint;out.bytes=encoded.bytes.size();out.stage="complete";return out;
 }catch(const Failure& failure){out.error=failure.error;return out;}catch(...){return out;}
}
const char* Name(StoreCode c)noexcept{switch(c){
#define C(n) case StoreCode::n:return #n
 C(Stored);C(Duplicate);C(Conflict);C(InvalidInput);C(Unavailable);
#undef C
}return "Unavailable";}
}
