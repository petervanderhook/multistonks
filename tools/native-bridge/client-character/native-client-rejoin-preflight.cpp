#include "native-client-rejoin.hpp"
#include <algorithm>
#include <bcrypt.h>
#include <cwctype>
namespace stonks::clientrejoin {
namespace {
template<class T>bool Nonzero(const T& k){return std::any_of(k.begin(),k.end(),[](auto n){return n!=0;});}
struct File {HANDLE value=INVALID_HANDLE_VALUE;explicit File(HANDLE h):value(h){}~File(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}File(const File&)=delete;File& operator=(const File&)=delete;File(File&& f)noexcept:value(f.value){f.value=INVALID_HANDLE_VALUE;}};
bool SamePath(std::wstring_view a,std::wstring_view b){if(a.size()!=b.size()||a.size()>=32768)return false;std::wstring left(a),right(b);std::replace(left.begin(),left.end(),L'/',L'\\');std::replace(right.begin(),right.end(),L'/',L'\\');return CompareStringOrdinal(left.data(),static_cast<int>(left.size()),right.data(),static_cast<int>(right.size()),TRUE)==CSTR_EQUAL;}
bool ExactFinal(HANDLE file,const std::filesystem::path& expected){std::array<wchar_t,2048> bytes{};const auto n=GetFinalPathNameByHandleW(file,bytes.data(),static_cast<DWORD>(bytes.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);if(!n||n>=bytes.size())return false;std::wstring_view actual(bytes.data(),n);if(actual.starts_with(L"\\\\?\\"))actual.remove_prefix(4);return SamePath(actual,expected.native());}
}
namespace detail {
bool SingleMatchingSlot(std::uint16_t mask,unsigned slot)noexcept{return slot<16&&mask==static_cast<std::uint16_t>(1u<<slot);}
bool EligibleTicket(const creation::Record& r,unsigned slot,const clientcharacter::JoinWorld& j)noexcept{try{
 const auto& c=r.context;const auto& a=j.authority;const auto& n=j.nativeRules;
 return slot<16&&r.phase==creation::Phase::CharacterSelecting&&r.nativeAssigned&&Nonzero(r.worldId)&&c.mappingRevision==2&&Nonzero(c.session)&&Nonzero(a.player)&&Nonzero(a.remoteWorld)&&c.host==a.player&&c.requestId&&c.requestId<=custody::Max
  &&c.slotKey=="saveslot_"+std::to_string(slot)&&c.requestedDifficulty==n.difficulty&&c.cashPreset==n.cashPreset&&c.companyCount==n.companyCount
  &&c.dividendsOption==n.dividendsOption&&c.luckOption==n.luckOption&&c.playerLimit==n.playerLimit&&c.clockRate==0.6&&n.clockRate==0.6;
 }catch(...){return false;}}
bool CheckpointOwner(unsigned slot,const clientcharacter::JoinWorld& j,const clientcharacter::LocalCharacter& saved)noexcept{
 const auto& a=j.authority;const auto& old=saved.affinity;
 // Connection and session can change on rehost. World, owner, lifetime,
 // original assignment and all creation terms must still match exactly.
 return saved.nativeCharacterPresent&&saved.nativeSaveListed&&EligibleTicket(saved.localCreation,slot,j)
  &&old.remoteWorld==a.remoteWorld&&old.remoteHost==a.remoteHost&&old.player==a.player
  &&old.incarnation==a.incarnation&&old.configurationRevision==a.configurationRevision
  &&old.creationEpoch==a.creationEpoch&&old.playerLimit==a.playerLimit;
}
bool CheckpointTicket(const creation::Record& r,unsigned slot,const clientcharacter::JoinWorld& j,
                      const clientcharacter::LocalCharacter& saved)noexcept{
 return (r.phase==creation::Phase::Cancelled||r.phase==creation::Phase::Failed)&&r.nativeAssigned
  &&r.worldId==saved.localCreation.worldId&&r.context==saved.localCreation.context
  &&CheckpointOwner(slot,j,saved);
}
bool NoTradeHostProof(const clientcharacter::JoinWorld& j,const clientcustody::Registration& p,const WorldView& v)noexcept{const auto& a=j.authority;
 return Nonzero(a.remoteWorld)&&Nonzero(a.player)&&Nonzero(a.remoteHost)&&a.remoteHost!=a.player&&Nonzero(a.session)&&a.incarnation&&a.incarnation<=custody::Max&&a.configurationRevision&&a.configurationRevision<=custody::Max&&a.creationEpoch&&a.creationEpoch<=custody::Max&&a.connectionGeneration&&a.connectionGeneration<=custody::Max
  &&p.incarnation==a.incarnation&&p.playerRevision==0&&p.worldRevision<=custody::Max&&p.marketRevision>0&&p.marketRevision<=custody::Max
  &&v.source==clientworld::Context{a.remoteWorld,a.session,a.connectionGeneration}&&v.snapshot.world==a.remoteWorld&&v.snapshot.session==a.session&&clientworld::Validate(v.snapshot);
}
bool SafeNativePath(std::string_view text)noexcept{if(text.empty()||text.size()>240||text.front()=='/'||text.back()=='/')return false;std::size_t at=0;while(at<text.size()){auto end=text.find('/',at);auto part=text.substr(at,end==text.npos?text.size()-at:end-at);if(part.empty()||part=="."||part=="..")return false;for(const unsigned char c:part)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'))return false;if(end==text.npos)break;at=end+1;}return true;}
bool NoTradeJournals(const std::filesystem::path& root)noexcept{try{if(!root.is_absolute()||root!=root.lexically_normal()||!std::filesystem::is_directory(root))return false;
 auto current=root.root_path();for(const auto& part:root.relative_path()){current/=part;const auto a=GetFileAttributesW(current.c_str());if(a==INVALID_FILE_ATTRIBUTES||!(a&FILE_ATTRIBUTE_DIRECTORY)||(a&FILE_ATTRIBUTE_REPARSE_POINT))return false;}
 unsigned count=0;for(const auto& item:std::filesystem::directory_iterator(root)){if(++count>4096)return false;const auto a=GetFileAttributesW(item.path().c_str());if(a==INVALID_FILE_ATTRIBUTES||(a&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))return false;auto ext=item.path().extension().native();std::transform(ext.begin(),ext.end(),ext.begin(),[](wchar_t c){return static_cast<wchar_t>(towlower(c));});if(ext==L".nwe")return false;}return true;
 }catch(...){return false;}}
bool NativeFilePreflight(const std::filesystem::path& root,std::string_view base,const char** fixedStage)noexcept{const auto stage=[&](const char* s){if(fixedStage)*fixedStage=s;};try{
 stage("native_file_root_shape");
 if(!root.is_absolute()||root!=root.lexically_normal()||root.root_name().native().size()!=2||root.root_name().native()[1]!=L':'||!SafeNativePath(base))return false;
 std::wstring relative;relative.reserve(base.size()+5);for(const char c:base)relative+=c=='/'?L'\\':static_cast<wchar_t>(static_cast<unsigned char>(c));relative+=L".save";
 stage("native_file_path_shape");const auto file=root/std::filesystem::path(relative);if(file!=file.lexically_normal()||file.native().size()>=1024)return false;
 std::vector<File> directories;auto current=file.root_path();
 const auto pin=[&](const std::filesystem::path& p){stage("native_file_directory_open");File handle(CreateFileW(p.c_str(),FILE_LIST_DIRECTORY|FILE_TRAVERSE|FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));BY_HANDLE_FILE_INFORMATION info{};
  if(handle.value==INVALID_HANDLE_VALUE)return false;stage("native_file_directory_attributes");if(!GetFileInformationByHandle(handle.value,&info)||!(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))return false;stage("native_file_directory_final_path");if(!ExactFinal(handle.value,p))return false;directories.push_back(std::move(handle));return true;};
 if(!pin(current))return false;for(const auto& part:file.parent_path().relative_path()){current/=part;if(!pin(current))return false;}
 stage("native_file_open");File handle(CreateFileW(file.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));BY_HANDLE_FILE_INFORMATION info{};
 if(handle.value==INVALID_HANDLE_VALUE)return false;stage("native_file_attributes");if(!GetFileInformationByHandle(handle.value,&info)||(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||info.nNumberOfLinks!=1)return false;stage("native_file_final_path");if(!ExactFinal(handle.value,file))return false;
 stage("native_file_size");if(info.nFileSizeHigh||!info.nFileSizeLow||info.nFileSizeLow>64u*1024u*1024u)return false;stage("native_file_verified");return true;
 }catch(...){return false;}}
std::optional<NativeGeneration> ReadNativeFileGeneration(const std::filesystem::path& root,std::string_view base,const char** fixedStage)noexcept{
 const auto stage=[&](const char* s){if(fixedStage)*fixedStage=s;};try{
  stage("native_generation_shape");if(!NativeFilePreflight(root,base,fixedStage))return {};
  std::wstring relative;for(const unsigned char c:base)relative+=c=='/'?L'\\':static_cast<wchar_t>(c);relative+=L".save";const auto path=root/relative;
  // Deny writes/deletion for the duration of THIS hash observation only.
  stage("native_generation_open");File file(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr));
  BY_HANDLE_FILE_INFORMATION before{},after{};if(file.value==INVALID_HANDLE_VALUE||!GetFileInformationByHandle(file.value,&before)
   ||(before.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||before.nNumberOfLinks!=1||!ExactFinal(file.value,path)
   ||before.nFileSizeHigh||!before.nFileSizeLow||before.nFileSizeLow>64u*1024u*1024u)return {};
  const std::uint64_t length=before.nFileSizeLow;
  struct Hash {BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;~Hash(){if(hash)BCryptDestroyHash(hash);if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);}} hash;
  stage("native_generation_hash");if(BCryptOpenAlgorithmProvider(&hash.algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0
   ||BCryptCreateHash(hash.algorithm,&hash.hash,nullptr,0,nullptr,0,0)<0)return {};
  std::array<unsigned char,65536> bytes{};std::uint64_t readTotal=0;
  while(readTotal<length){DWORD count=0;const auto requested=static_cast<DWORD>(std::min<std::uint64_t>(bytes.size(),length-readTotal));
   if(!ReadFile(file.value,bytes.data(),requested,&count,nullptr)||!count||count>requested||BCryptHashData(hash.hash,bytes.data(),count,0)<0)return {};readTotal+=count;}
  DWORD extra=0;hostopening::Digest actual{};
  if(!ReadFile(file.value,bytes.data(),1,&extra,nullptr)||extra||BCryptFinishHash(hash.hash,actual.data(),static_cast<ULONG>(actual.size()),0)<0)return {};
  stage("native_generation_identity");if(!GetFileInformationByHandle(file.value,&after)||!ExactFinal(file.value,path)
   ||before.dwVolumeSerialNumber!=after.dwVolumeSerialNumber||before.nFileIndexHigh!=after.nFileIndexHigh||before.nFileIndexLow!=after.nFileIndexLow
   ||before.nFileSizeHigh!=after.nFileSizeHigh||before.nFileSizeLow!=after.nFileSizeLow||before.ftLastWriteTime.dwHighDateTime!=after.ftLastWriteTime.dwHighDateTime
   ||before.ftLastWriteTime.dwLowDateTime!=after.ftLastWriteTime.dwLowDateTime||before.dwFileAttributes!=after.dwFileAttributes||before.nNumberOfLinks!=after.nNumberOfLinks)return {};
  stage("native_generation_matched");return NativeGeneration{length,actual};
 }catch(...){return {};}}
bool NativeFileGenerationMatches(const std::filesystem::path& root,std::string_view base,std::uint64_t length,const hostopening::Digest& expected,const char** fixedStage)noexcept{
 if(!length||length>64u*1024u*1024u||!Nonzero(expected))return false;
 const auto actual=ReadNativeFileGeneration(root,base,fixedStage);return actual&&actual->byteCount==length&&actual->sha256==expected;
}
}

}
