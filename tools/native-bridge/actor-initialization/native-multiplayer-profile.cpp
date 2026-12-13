#include "native-multiplayer-profile.hpp"
#include "../gameplay/action-json.hpp"
#include <Windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <mutex>
#include <limits>
#include <set>
#include <stdexcept>

namespace stonks::mpprofile {
namespace h=hostopening;namespace j=gameplay::actionjson;
namespace {
struct Failure{};void Need(bool b){if(!b)throw Failure{};}
struct Handle {HANDLE h=INVALID_HANDLE_VALUE;~Handle(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}Handle()=default;Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;};
bool Nonzero(const Key& k){return std::any_of(k.begin(),k.end(),[](auto b){return b!=0;});}
bool Valid(const Context& c){return Nonzero(c.world)&&Nonzero(c.player);}
std::wstring Lower(std::wstring s){std::transform(s.begin(),s.end(),s.begin(),[](wchar_t c){return static_cast<wchar_t>(towlower(c));});return s;}
std::wstring Wide(std::string_view s){Need(s.size()<=1024);const auto n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);Need(n>0);std::wstring w(static_cast<std::size_t>(n),0);Need(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),w.data(),n)==n);return w;}
std::filesystem::path Canonical(std::filesystem::path p){Need(p.is_absolute()&&p==p.lexically_normal());auto s=p.native();Need(s.size()<240&&p.root_name().native().size()==2&&p.root_name().native()[1]==L':');return p;}
bool Same(const std::filesystem::path& a,const std::filesystem::path& b){return Lower(a.native())==Lower(b.native());}
void PinAncestors(const std::filesystem::path& p){auto current=p.root_path();for(const auto& part:p.relative_path()){current/=part;const auto attrs=GetFileAttributesW(current.c_str());Need(attrs!=INVALID_FILE_ATTRIBUTES&&(attrs&FILE_ATTRIBUTE_DIRECTORY)&&!(attrs&FILE_ATTRIBUTE_REPARSE_POINT));}}
std::string Read(const std::filesystem::path& p,std::size_t limit){Handle f;f.h=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);Need(f.h!=INVALID_HANDLE_VALUE);BY_HANDLE_FILE_INFORMATION i{};Need(GetFileInformationByHandle(f.h,&i)&&!(i.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&i.nNumberOfLinks==1&&i.nFileSizeHigh==0&&i.nFileSizeLow<=limit);std::string b(i.nFileSizeLow,0);DWORD n=0;Need(ReadFile(f.h,b.data(),static_cast<DWORD>(b.size()),&n,nullptr)&&n==b.size());return b;}
h::Digest Hash(std::string_view bytes){h::Digest d{};Need(bytes.size()<=std::numeric_limits<ULONG>::max());Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),d.data(),static_cast<ULONG>(d.size()))>=0);return d;}
std::string ImageHash(const std::filesystem::path& path){Handle f;f.h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);Need(f.h!=INVALID_HANDLE_VALUE);BY_HANDLE_FILE_INFORMATION info{};Need(GetFileInformationByHandle(f.h,&info)&&!(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&info.nNumberOfLinks==1);BCRYPT_HASH_HANDLE hash=nullptr;Need(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&hash,nullptr,0,nullptr,0,0)>=0);struct Drop{BCRYPT_HASH_HANDLE h;~Drop(){BCryptDestroyHash(h);}}drop{hash};std::array<char,65536> block{};DWORD n=0;for(;;){Need(ReadFile(f.h,block.data(),static_cast<DWORD>(block.size()),&n,nullptr));if(!n)break;Need(BCryptHashData(hash,reinterpret_cast<PUCHAR>(block.data()),n,0)>=0);}h::Digest d{};Need(BCryptFinishHash(hash,d.data(),static_cast<ULONG>(d.size()),0)>=0);constexpr char hex[]="0123456789abcdef";std::string out;for(auto c:d){out+=hex[c>>4];out+=hex[c&15];}return out;}
std::wstring Environment(const wchar_t* name){std::array<wchar_t,1024> b{};const auto n=GetEnvironmentVariableW(name,b.data(),static_cast<DWORD>(b.size()));Need(n&&n<b.size());return {b.data(),n};}
std::filesystem::path Image(){std::array<wchar_t,1024> b{};const auto n=GetModuleFileNameW(nullptr,b.data(),static_cast<DWORD>(b.size()));Need(n&&n<b.size());return Canonical(std::filesystem::path(std::wstring(b.data(),n)));}
void Append(std::string& b,const Key& k){b.append(reinterpret_cast<const char*>(k.data()),k.size());}
void Number(std::string& b,std::uint64_t n){for(unsigned i=0;i<8;++i)b+=static_cast<char>((n>>(8*i))&255);}
bool Immutable(const std::filesystem::path& path,std::string_view bytes,bool& duplicate){Handle f;f.h=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_WRITE_THROUGH,nullptr);if(f.h==INVALID_HANDLE_VALUE){Need(GetLastError()==ERROR_FILE_EXISTS||GetLastError()==ERROR_ALREADY_EXISTS);duplicate=true;return Read(path,512)==bytes;}BY_HANDLE_FILE_INFORMATION i{};Need(GetFileInformationByHandle(f.h,&i)&&i.nNumberOfLinks==1&&!(i.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT));DWORD n=0;Need(WriteFile(f.h,bytes.data(),static_cast<DWORD>(bytes.size()),&n,nullptr)&&n==bytes.size()&&FlushFileBuffers(f.h));return true;}
std::string Seal(std::string b){const auto digest=Hash(b);b.append(reinterpret_cast<const char*>(digest.data()),digest.size());return b;}
bool Sealed(std::string_view b){if(b.size()<32)return false;const auto payload=b.substr(0,b.size()-32);const auto d=Hash(payload);return std::equal(d.begin(),d.end(),reinterpret_cast<const unsigned char*>(b.data()+payload.size()));}
std::string BindingBytes(const h::Digest& config,const Context& c){std::string b="MPPB1";b.append(reinterpret_cast<const char*>(config.data()),config.size());Append(b,c.world);Append(b,c.player);return Seal(std::move(b));}
std::string SlotBytes(const h::Digest& config,const Context& c,unsigned slot,std::uint64_t incarnation){std::string b="MPPS1";b.append(reinterpret_cast<const char*>(config.data()),config.size());Append(b,c.world);Append(b,c.player);b+=static_cast<char>(slot);Number(b,incarnation);return Seal(std::move(b));}
Context DecodeBinding(std::string_view b,const h::Digest& config){Need(b.size()==101&&b.substr(0,5)=="MPPB1"&&Sealed(b));Need(std::equal(config.begin(),config.end(),reinterpret_cast<const unsigned char*>(b.data()+5)));Context c;std::copy_n(reinterpret_cast<const unsigned char*>(b.data()+37),16,c.world.begin());std::copy_n(reinterpret_cast<const unsigned char*>(b.data()+53),16,c.player.begin());Need(Valid(c));return c;}
std::uint64_t DecodeSlot(std::string_view b,const h::Digest& config,const Context& c,unsigned slot){Need(b.size()==110&&b.substr(0,5)=="MPPS1"&&Sealed(b));std::uint64_t inc=0;for(unsigned i=0;i<8;++i)inc|=static_cast<std::uint64_t>(static_cast<unsigned char>(b[70+i]))<<(i*8);Need(inc&&inc<=h::MaxExactId&&b==SlotBytes(config,c,slot,inc));return inc;}
std::filesystem::path SlotPath(const std::filesystem::path& root,unsigned slot){return root/(L"mp-slot-"+std::to_wstring(slot)+L".tag");}
bool FreshNativeRoot(const std::filesystem::path& root){if(!std::filesystem::exists(root))return true;PinAncestors(root);unsigned count=0;for(const auto& e:std::filesystem::recursive_directory_iterator(root)){if(++count>512)return false;const auto a=GetFileAttributesW(e.path().c_str());if(a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT))return false;if(e.is_directory())continue;if(!e.is_regular_file()||!Same(e.path().parent_path(),root))return false;const auto name=Lower(e.path().filename().native());if(name==L"settings.ini"||name==L"stonks.9800"||name==L"skin_unlocks.9800"){if(e.file_size()>1048576)return false;continue;}if(name==L"savedb.9800"&&detail::EmptyNativeIndex(Read(e.path(),32768)))continue;return false;}return true;}
}
namespace detail {
bool EmptyNativeIndex(std::string_view raw)noexcept{try{
 if(raw.size()>32768)return false;std::string text(raw);if(!text.empty()&&text.back()==0)text.pop_back();if(text.find('\0')!=text.npos)return false;
 std::set<unsigned> sections;std::set<std::string> keys;bool section=false;auto complete=[&](){return !section||keys==std::set<std::string>{"version","manual_count","manual_next","auto_count","auto_next","quick_count","quick_next","seq_counter"};};
 std::size_t at=0;while(at<text.size()){auto end=text.find('\n',at);auto line=std::string_view(text).substr(at,end==text.npos?text.size()-at:end-at);at=end==text.npos?text.size():end+1;if(!line.empty()&&line.back()=='\r')line.remove_suffix(1);if(line.empty())continue;
  if(line.front()=='['){if(!complete()||!line.starts_with("[saveslot_")||line.back()!=']')return false;auto number=line.substr(10,line.size()-11);unsigned slot=99;auto p=std::from_chars(number.data(),number.data()+number.size(),slot);if(p.ec!=std::errc{}||p.ptr!=number.data()+number.size()||slot>15||number!=std::to_string(slot)||!sections.insert(slot).second)return false;keys.clear();section=true;continue;}
  if(!section)return false;auto eq=line.find('=');if(eq==line.npos)return false;std::string key(line.substr(0,eq));auto value=line.substr(eq+1);if(!keys.insert(key).second)return false;
  if(key=="version"){if(value!="3")return false;}else if(key=="seq_counter"){std::int64_t n=0;auto p=std::from_chars(value.data(),value.data()+value.size(),n);if(p.ec!=std::errc{}||p.ptr!=value.data()+value.size()||n<0||static_cast<std::uint64_t>(n)>h::MaxExactId)return false;}else if(key=="manual_count"||key=="manual_next"||key=="auto_count"||key=="auto_next"||key=="quick_count"||key=="quick_next"){if(value!="0")return false;}else return false;
 }return complete();
 }catch(...){return false;}}
}
struct NativeMultiplayerProfile::Impl {
 hostopening::Edition edition;mutable std::mutex mutex;Status status;std::filesystem::path root,local,roaming;h::Digest config{};std::optional<Context> binding;std::array<std::optional<std::uint64_t>,16> slots;Handle lock;
 explicit Impl(h::Edition e):edition(e){}
};
NativeMultiplayerProfile::NativeMultiplayerProfile(h::Edition e):impl_(std::make_unique<Impl>(e)){}
NativeMultiplayerProfile::~NativeMultiplayerProfile()=default;
Code NativeMultiplayerProfile::OpenCurrentProcess(bool requested,const std::function<bool(const std::filesystem::path&)>& equivalentImage){auto& s=*impl_;std::lock_guard guard(s.mutex);if(!requested){if(!s.status.requested)s.status={};return s.status.code;}s.status.requested=true;if(s.status.opened)return s.status.code;
 try{s.status.stage="profile_environment";s.local=Canonical(Environment(L"LOCALAPPDATA"));s.roaming=Canonical(Environment(L"APPDATA"));s.root=s.local.parent_path();Need(Same(s.local,s.root/L"l")&&Same(s.roaming,s.root/L"r"));PinAncestors(s.local);PinAncestors(s.roaming);s.status.stage="profile_recovery_pending";Need(!std::filesystem::exists(s.root/L"world-restore.pending"));
  s.status.stage="profile_manifest";const auto raw=Read(s.root/L"mp-profile.json",4096);const auto obj=j::Parse(raw);Need(obj&&j::ExactKeys(*obj,{"schema","edition","executable","executableSha256","localAppData","appData","nonce"}));Need(j::Integer(*obj,"schema")==1&&j::Integer(*obj,"edition")==static_cast<unsigned>(s.edition));const auto exe=j::String(*obj,"executable"),sha=j::String(*obj,"executableSha256"),local=j::String(*obj,"localAppData"),roaming=j::String(*obj,"appData"),nonce=j::String(*obj,"nonce");Need(exe&&sha&&local&&roaming&&nonce&&nonce->size()==32&&std::all_of(nonce->begin(),nonce->end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');})&&nonce->find_first_not_of('0')!=nonce->npos);const auto registeredImage=Canonical(Wide(*exe));Need(Same(Canonical(Wide(*local)),s.local)&&Same(Canonical(Wide(*roaming)),s.roaming));Need(*sha==ImageHash(registeredImage));if(!Same(registeredImage,Image())){s.status.stage="profile_equivalent_image";Need(equivalentImage&&equivalentImage(registeredImage));}s.config=Hash(raw);
  s.status.stage="profile_lock";s.lock.h=CreateFileW((s.root/L"mp-profile.lock").c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);Need(s.lock.h!=INVALID_HANDLE_VALUE);BY_HANDLE_FILE_INFORMATION li{};Need(GetFileInformationByHandle(s.lock.h,&li)&&!(li.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&li.nNumberOfLinks==1);
  s.status.stage="profile_binding";if(std::filesystem::exists(s.root/L"mp-world-player.tag")){s.binding=DecodeBinding(Read(s.root/L"mp-world-player.tag",512),s.config);for(unsigned i=0;i<16;++i)if(std::filesystem::exists(SlotPath(s.root,i)))s.slots[i]=DecodeSlot(Read(SlotPath(s.root,i),512),s.config,*s.binding,i);s.status.bound=true;}
  else for(unsigned i=0;i<16;++i)Need(!std::filesystem::exists(SlotPath(s.root,i)));
  s.status.opened=true;s.status.stage="opened";return s.status.code=s.binding?Code::OpenedBound:Code::OpenedUnbound;
 }catch(...){if(s.lock.h!=INVALID_HANDLE_VALUE){CloseHandle(s.lock.h);s.lock.h=INVALID_HANDLE_VALUE;}s.binding.reset();s.slots={};s.status.bound=false;s.status.opened=false;return s.status.code=Code::ProfileUnavailable;}
}
Code NativeMultiplayerProfile::Bind(const Context& context){auto& s=*impl_;std::lock_guard guard(s.mutex);if(!Valid(context))return Code::InvalidInput;if(!s.status.opened)return Code::ProfileUnavailable;if(s.binding)return *s.binding==context?Code::Duplicate:Code::RequiresRelaunch;
 try{s.status.stage="fresh_native_profile";if(!FreshNativeRoot(s.local/L"STONKS_9800")||!FreshNativeRoot(s.roaming/L"STONKS_9800"))return s.status.code=Code::NativeDataPresent;s.status.stage="binding_store";bool duplicate=false;if(!Immutable(s.root/L"mp-world-player.tag",BindingBytes(s.config,context),duplicate))return s.status.code=Code::Conflict;s.binding=context;s.status.bound=true;s.status.stage="bound";return s.status.code=duplicate?Code::Duplicate:Code::Bound;}catch(...){return s.status.code=Code::StorageFailure;}}
Code NativeMultiplayerProfile::ReserveSlot(const Context& context,unsigned slot,std::uint64_t incarnation){auto& s=*impl_;std::lock_guard guard(s.mutex);if(slot>=16||!incarnation||incarnation>h::MaxExactId||!Valid(context))return Code::InvalidInput;if(!s.status.opened||!s.binding)return Code::ProfileUnavailable;if(*s.binding!=context)return Code::RequiresRelaunch;if(s.slots[slot])return *s.slots[slot]==incarnation?Code::Duplicate:Code::Conflict;
 try{s.status.stage="slot_identity_store";bool duplicate=false;if(!Immutable(SlotPath(s.root,slot),SlotBytes(s.config,context,slot,incarnation),duplicate))return s.status.code=Code::Conflict;s.slots[slot]=incarnation;s.status.stage="slot_reserved";return s.status.code=duplicate?Code::Duplicate:Code::Reserved;}catch(...){return s.status.code=Code::StorageFailure;}}
bool NativeMultiplayerProfile::AllowsNativeSave(const Context& c,unsigned slot,std::uint64_t incarnation)const noexcept{try{auto& s=*impl_;std::lock_guard guard(s.mutex);return s.status.opened&&s.binding&&*s.binding==c&&slot<16&&incarnation&&s.slots[slot]&&*s.slots[slot]==incarnation;}catch(...){return false;}}
bool NativeMultiplayerProfile::AllowsNativeLoad(const Context& c,unsigned slot,std::uint64_t incarnation)const noexcept{return AllowsNativeSave(c,slot,incarnation);}
std::uint16_t NativeMultiplayerProfile::MatchingSlots(const Context& c,std::uint64_t incarnation)const noexcept{std::uint16_t mask=0;for(unsigned i=0;i<16;++i)if(AllowsNativeLoad(c,i,incarnation))mask|=static_cast<std::uint16_t>(1u<<i);return mask;}
std::optional<LocalSlotTag> NativeMultiplayerProfile::InspectLocalSlot(unsigned slot)const noexcept{try{auto& s=*impl_;std::lock_guard guard(s.mutex);if(!s.status.opened||!s.binding||slot>=16||!s.slots[slot])return {};return LocalSlotTag{*s.binding,slot,*s.slots[slot]};}catch(...){return {};}}
std::optional<Context> NativeMultiplayerProfile::InspectBinding()const noexcept{try{std::lock_guard guard(impl_->mutex);return impl_->status.opened?impl_->binding:std::nullopt;}catch(...){return {};}}
bool NativeMultiplayerProfile::AllowsSinglePlayerStart()const noexcept{try{std::lock_guard guard(impl_->mutex);return !impl_->status.requested;}catch(...){return false;}}
std::filesystem::path NativeMultiplayerProfile::NativeGameRoot()const{std::lock_guard guard(impl_->mutex);return impl_->status.opened?impl_->local/L"STONKS_9800":std::filesystem::path{};}
Status NativeMultiplayerProfile::Inspect()const noexcept{try{std::lock_guard guard(impl_->mutex);return impl_->status;}catch(...){return {Code::ProfileUnavailable,"status_failure",true};}}
const char* Name(Code code)noexcept{switch(code){
#define C(n) case Code::n:return #n
 C(Disabled);C(OpenedUnbound);C(OpenedBound);C(Bound);C(Reserved);C(Duplicate);C(InvalidInput);C(ProfileUnavailable);C(RequiresRelaunch);C(NativeDataPresent);C(Conflict);C(StorageFailure);
#undef C
 }return "ProfileUnavailable";}
}
