#include "native-guest-day.hpp"
#include <bcrypt.h>
#include <intrin.h>
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <exception>
#include <limits>

namespace stonks::guestday {
using namespace YYTK;using namespace Aurie;
namespace {
constexpr auto Max=hostopening::MaxExactId;
struct Failure{};void Need(bool b){if(!b)throw Failure{};}
template<class T>bool Nonzero(const T& a){return std::any_of(a.begin(),a.end(),[](auto b){return b!=0;});}
bool ValidSource(const Source& s){return Nonzero(s.world)&&Nonzero(s.session)&&Nonzero(s.player)&&Nonzero(s.host)&&s.player!=s.host&&s.incarnation&&s.incarnation<=Max&&s.configurationRevision&&s.configurationRevision<=Max&&s.connectionGeneration&&s.connectionGeneration<=Max;}
bool ValidDay(CivilDay d){using namespace std::chrono;return d.year>=1900&&d.year<=9999&&year_month_day{year{static_cast<int>(d.year)},month{d.month},day{d.day}}.ok();}
bool NextDay(CivilDay a,CivilDay b){using namespace std::chrono;if(!ValidDay(a)||!ValidDay(b))return false;return sys_days{year{static_cast<int>(b.year)}/month{b.month}/day{b.day}}-sys_days{year{static_cast<int>(a.year)}/month{a.month}/day{a.day}}==days{1};}
CivilDay DayOf(const DayFrame& f){return {f.shared.clock.year,f.shared.clock.month,f.shared.clock.day};}
bool Utf8(std::string_view s){for(std::size_t i=0;i<s.size();){const auto c=static_cast<unsigned char>(s[i++]);if(c==0)return false;if(c<128)continue;unsigned rest=0;std::uint32_t n=0,minimum=0;if(c>=0xc2&&c<=0xdf){rest=1;n=c&31;minimum=0x80;}else if(c>=0xe0&&c<=0xef){rest=2;n=c&15;minimum=0x800;}else if(c>=0xf0&&c<=0xf4){rest=3;n=c&7;minimum=0x10000;}else return false;if(rest>s.size()-i)return false;while(rest--){const auto b=static_cast<unsigned char>(s[i++]);if((b&0xc0)!=0x80)return false;n=(n<<6)|(b&63);}if(n<minimum||n>0x10ffff||(n>=0xd800&&n<=0xdfff))return false;}return true;}
bool Less(std::string_view a,std::string_view b){return std::lexicographical_compare(a.begin(),a.end(),b.begin(),b.end(),[](char x,char y){return static_cast<unsigned char>(x)<static_cast<unsigned char>(y);});}
struct Writer {
 std::string bytes="NGDF1";std::size_t nodes=0;
 void Bound(){Need(bytes.size()<=MaxFrameBytes);}
 void N(std::uint64_t n){for(unsigned i=0;i<8;++i)bytes+=static_cast<char>(n>>(i*8));Bound();}
 void K(const auto& key){bytes.append(reinterpret_cast<const char*>(key.data()),key.size());Bound();}
 void S(std::string_view s,std::size_t limit){Need(s.size()<=limit&&Utf8(s));N(s.size());bytes.append(s);Bound();}
 void V(const Value& v,unsigned depth=0){Need(depth<=MaxFrameDepth&&++nodes<=MaxFrameNodes);bytes+=static_cast<char>(v.data.index());Bound();
  switch(v.data.index()){
  case 0:return;case 1:N(std::get<bool>(v.data)?1:0);return;
  case 2:N(static_cast<std::uint32_t>(std::get<std::int32_t>(v.data)));return;
  case 3:N(static_cast<std::uint64_t>(std::get<std::int64_t>(v.data)));return;
  case 4:{const auto n=std::get<double>(v.data);Need(std::isfinite(n));N(std::bit_cast<std::uint64_t>(n));return;}
  case 5:S(std::get<std::string>(v.data),4096);return;
  case 6:{const auto& a=std::get<Value::Array>(v.data);Need(a.size()<=MaxRows);N(a.size());for(const auto& x:a)V(x,depth+1);return;}
  case 7:{const auto& a=std::get<Value::Object>(v.data);Need(a.size()<=MaxRows);N(a.size());std::string_view previous;bool first=true;for(const auto& [key,x]:a){Need(!key.empty()&&(first||Less(previous,key)));S(key,96);previous=key;first=false;V(x,depth+1);}return;}
  default:throw Failure{};
  }
 }
};
Digest Sha(std::string_view bytes){Digest hash{};Need(bytes.size()<=ULONG_MAX&&BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),hash.data(),32)>=0);return hash;}
struct Pin {const char* name;unsigned gog,steam,size,gogCall,steamCall;const char* gogHash;const char* steamHash;};
constexpr std::array<Pin,FamilyCount> Pins{{
 {"building_generate",0x4473d0,0x449940,0x589c,0x1cb0aef,0x1ce3b52,"d7e883035cc1910bae03eabd2915cb98532b5001c1be8b86a050773ea29597f9","e75beee22d46f0a5a79419df2edf43f90895a0ac5a99806c31f78313a0775498"},
 {"cars_generate",0x48ad80,0x48d2f0,0x6b34,0x1cb0ceb,0x1ce3d4e,"e917e4fca43c92298a356ba23e23906a4686707ea25e666967d1a5b0095700e2","c94f4490250a0c767bdfa3be36e2166896c11fd87211a101827f04381c852516"},
 {"investments_generate",0x9125f0,0x91fbd0,0x4c5c,0x1cb0e56,0x1ce3eb9,"cc5296bfb3c086d8c24a7d4c4d30254b3e2e4201a2f14c035df47c26b88c3756","73739e9be6dee9805ad474f59b1c7ac895887b6f8fca2afdd83421cda28d42a4"},
 {"art_market_generate",0x3be6f0,0x3c0c60,0x1ff8,0x1cb0f54,0x1ce3fb7,"6d03ce23c59864af5c344750179a0d3b93e9b366f5af2de0fed8e147b96f8218","b2c6e8665d487462de7343debb41bdc00326a97231cd95b23f9e21f990b321dd"}
}};
constexpr std::array<const char*,FamilyCount> HookIds{{"StonksMP.GuestDay.Houses","StonksMP.GuestDay.Cars","StonksMP.GuestDay.Investments","StonksMP.GuestDay.Art"}};
std::atomic<void*> activeState{nullptr};
bool Memory(const void* p,std::size_t n,bool execute=false){auto at=reinterpret_cast<std::uintptr_t>(p);if(!at||!n||n>UINTPTR_MAX-at)return false;const auto end=at+n;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;const auto a=m.Protect&255;const bool exec=a==PAGE_EXECUTE_READ||a==PAGE_EXECUTE_READWRITE||a==PAGE_EXECUTE_WRITECOPY;if(execute?!exec:(!exec&&a!=PAGE_READONLY&&a!=PAGE_READWRITE&&a!=PAGE_WRITECOPY))return false;const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>at||m.RegionSize>UINTPTR_MAX-base||base+m.RegionSize<=at)return false;at=std::min(end,base+m.RegionSize);}return true;}
bool Image(const void* p,unsigned size){MEMORY_BASIC_INFORMATION m{};return VirtualQuery(p,&m,sizeof(m))&&m.Type==MEM_IMAGE&&m.AllocationBase==GetModuleHandleW(nullptr)&&Memory(p,size,true);}
bool Hash(void* p,unsigned size,const char* expected){if(!Image(p,size))return false;const auto digest=Sha({static_cast<const char*>(p),size});constexpr char hex[]="0123456789abcdef";for(std::size_t i=0;i<32;++i)if(expected[i*2]!=hex[digest[i]>>4]||expected[i*2+1]!=hex[digest[i]&15])return false;return true;}
bool ScriptName(const char* p,const std::string& name){const auto full="gml_Script_"+name;return (Memory(p,name.size()+1)&&!std::memcmp(p,name.c_str(),name.size()+1))||(Memory(p,full.size()+1)&&!std::memcmp(p,full.c_str(),full.size()+1));}
double Numeric(const RValue& v){Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);const auto n=v.ToDouble();Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(Max));return n;}
bool Truth(const RValue& v){if(v.m_Kind==VALUE_BOOL){Need(v.m_Real==0||v.m_Real==1);return v.m_Real==1;}const auto n=Numeric(v);Need(n==0||n==1);return n==1;}
std::int64_t Id(const RValue& v){if(v.m_Kind!=VALUE_REF){const auto n=Numeric(v);Need(n>=0&&n<=INT32_MAX&&std::floor(n)==n);}const auto n=v.ToInt64();Need(n>=0&&n<=INT32_MAX);return n;}
bool EmptyUndefined(const RValue& v){return v.m_Kind==VALUE_UNDEFINED&&v.m_Flags==0&&v.m_i64==0;}
__declspec(noinline) RValue& Houses(CInstance* s,CInstance* o,RValue& r,int n,RValue** a){return NativeGuestDay::Dispatch(0,_ReturnAddress(),s,o,r,n,a);}
__declspec(noinline) RValue& Cars(CInstance* s,CInstance* o,RValue& r,int n,RValue** a){return NativeGuestDay::Dispatch(1,_ReturnAddress(),s,o,r,n,a);}
__declspec(noinline) RValue& Investments(CInstance* s,CInstance* o,RValue& r,int n,RValue** a){return NativeGuestDay::Dispatch(2,_ReturnAddress(),s,o,r,n,a);}
__declspec(noinline) RValue& Art(CInstance* s,CInstance* o,RValue& r,int n,RValue** a){return NativeGuestDay::Dispatch(3,_ReturnAddress(),s,o,r,n,a);}
}
std::optional<Family> FieldFamily(ListingField field)noexcept{const auto id=static_cast<unsigned>(field);if(id<13)return Family::Houses;if(id<22)return Family::Cars;if(id<25)return Family::Investments;if(id<static_cast<unsigned>(ListingField::Count))return Family::Art;return {};}
Source SourceOf(const clientcharacter::LocalCharacter& c)noexcept{const auto& a=c.affinity;return {a.remoteWorld,a.session,a.player,a.remoteHost,a.incarnation,a.configurationRevision,a.connectionGeneration};}
std::optional<FrameDigest> Fingerprint(const DayFrame& f)noexcept{try{Need(f.schema==Schema&&ValidSource(f.source)&&f.sequence&&f.sequence<=Max&&f.previousSequence<Max&&f.sequence==f.previousSequence+1&&clientworld::Validate(f.shared)&&f.shared.world==f.source.world&&f.shared.session==f.source.session&&ValidDay(DayOf(f))&&f.listings.size()<=static_cast<unsigned>(ListingField::Count));Writer w;w.N(f.schema);for(const auto* k:{&f.source.world,&f.source.session,&f.source.player,&f.source.host})w.K(*k);for(auto n:{f.source.incarnation,f.source.configurationRevision,f.source.connectionGeneration,f.sequence,f.previousSequence})w.N(n);const auto shared=clientworld::Encode(f.shared);Need(shared.has_value());w.S(*shared,clientworld::MaxEncodedBytes);for(auto n:f.listingGenerations){Need(n<=Max);w.N(n);}w.N(f.listings.size());std::array<unsigned,FamilyCount> counts{};unsigned previous=0;bool first=true;for(const auto& field:f.listings){const auto id=static_cast<unsigned>(field.id);const auto family=FieldFamily(field.id);Need(family.has_value()&&(first||id>previous));first=false;previous=id;++counts[static_cast<unsigned>(*family)];w.N(id);w.V(field.data);}FrameDigest out;constexpr std::array<unsigned,FamilyCount> expected{13,9,3,7};for(unsigned i=0;i<FamilyCount;++i)if(counts[i]==expected[i])out.replacementMask|=1u<<i;out.fingerprint=Sha(w.bytes);out.bytes=w.bytes.size();return out;}catch(...){return {};}}
bool OrderedFrames::Bind(const Source& s,const Watermark& mark)noexcept{if(!ValidSource(s)||mark.sequence>=Max||!ValidDay(mark.day))return false;if(bound_)return s==source_&&mark==observed_&&!active_&&!pending_&&!faulted_;source_=s;observed_=mark;bound_=true;return true;}
Code OrderedFrames::Offer(const Source& auth,const DayFrame& f)noexcept{try{if(faulted_)return Code::Faulted;if(!bound_||auth!=source_||f.source!=source_)return Code::WrongSource;const auto encoded=Fingerprint(f);if(!encoded)return Code::InvalidInput;if(active_)return Code::Busy;if(pending_){if(f==*pending_)return Code::Duplicate;return f.sequence==pending_->sequence?Code::InvalidInput:Code::Busy;}if(f.sequence==observed_.sequence)return encoded->fingerprint==last_?Code::Duplicate:Code::OutOfOrder;if(f.previousSequence!=observed_.sequence||f.sequence!=observed_.sequence+1||!NextDay(observed_.day,DayOf(f)))return Code::OutOfOrder;pending_=f;digest_=encoded;return Code::Accepted;}catch(...){return Code::Unavailable;}}
Code OrderedFrames::Begin(const Digest& applied)noexcept{if(faulted_)return Code::Faulted;if(active_)return Code::LeaseActive;if(!pending_||!digest_||digest_->replacementMask!=AllFamilies||applied!=digest_->fingerprint)return Code::InputsNotApplied;active_=true;return Code::Accepted;}
Code OrderedFrames::End(bool returned)noexcept{if(!active_)return Code::Unavailable;active_=false;if(!returned||faulted_){faulted_=true;return Code::Faulted;}observed_={pending_->sequence,DayOf(*pending_)};last_=digest_->fingerprint;pending_.reset();digest_.reset();return Code::LeaseEnded;}
void OrderedFrames::Fault()noexcept{faulted_=true;}const DayFrame* OrderedFrames::Pending()const noexcept{return pending_?&*pending_:nullptr;}const FrameDigest* OrderedFrames::PendingDigest()const noexcept{return digest_?&*digest_:nullptr;}Watermark OrderedFrames::Observed()const noexcept{return observed_;}bool OrderedFrames::Active()const noexcept{return active_;}bool OrderedFrames::Faulted()const noexcept{return faulted_;}
detail::Decision detail::Decide(const Call& call)noexcept{if(!call.active||!call.onThread)return Decision::Forward;if(call.family>=FamilyCount)return Decision::FaultAndForward;const auto& p=Pins[call.family];if(call.callerRva!=(call.steam?p.steamCall:p.gogCall)+5)return Decision::FaultAndForward;if(call.depth!=1||!call.selfMatches||!call.otherMatches||!call.resultEmptyUndefined)return Decision::FaultAndForward;if(call.family==2)return call.argc==1&&!call.argvNull&&call.arg0EmptyUndefined?Decision::Suppress:Decision::FaultAndForward;return call.argc==0&&call.argvNull?Decision::Suppress:Decision::FaultAndForward;}
struct NativeGuestDay::Impl {
 YYTKInterface* engine=nullptr;AurieModule* module=nullptr;bool steam=false,optIn=false,attempted=false;std::atomic<bool> enabled{false};DWORD thread=0;Callbacks callbacks;
 struct Hook{void* entry=nullptr;PFUNC_YYGMLScript original=nullptr;bool installed=false;};std::array<Hook,FamilyCount> hooks;
 std::atomic<unsigned> calls{0};std::atomic<std::uint64_t> forwarded{0},suppressed{0},failures{0},leases{0};std::array<std::atomic<std::uint64_t>,FamilyCount> byFamily{};
 std::optional<clientcharacter::LocalCharacter> character;OrderedFrames frames;CInstance* self=nullptr;CInstance* other=nullptr;const char* stage="optin_disabled";
 bool Any()const{for(const auto& h:hooks)if(h.installed)return true;return false;}bool OnThread()const{return thread&&thread==GetCurrentThreadId();}
 RValue Global(const char* name){Need(Truth(engine->CallBuiltin("variable_global_exists",{RValue(name)})));return engine->CallBuiltin("variable_global_get",{RValue(name)});}
 RValue Member(const RValue& instance,const char* name){Need(Truth(engine->CallBuiltin("variable_instance_exists",{instance,RValue(name)})));return engine->CallBuiltin("variable_instance_get",{instance,RValue(name)});}
 RValue Controller(CInstance* actual=nullptr){Need(OnThread()&&character&&callbacks.currentCharacter);const auto current=callbacks.currentCharacter();Need(current&&current->nativeCharacterPresent&&current->nativeSaveListed&&current->controller==character->controller&&SourceOf(*current)==SourceOf(*character)&&current->localCreation.worldId==character->localCreation.worldId&&current->localCreation.context==character->localCreation.context);
  auto asset=engine->CallBuiltin("asset_get_index",{RValue("o_control")});Need(Numeric(engine->CallBuiltin("instance_number",{asset}))==1);auto instance=engine->CallBuiltin("instance_find",{asset,RValue(0)});Need(Truth(engine->CallBuiltin("instance_exists",{instance}))&&Id(Member(instance,"id"))==character->controller&&Id(Member(instance,"object_index"))==Id(asset)&&Numeric(Member(instance,"onlyload"))<0&&Numeric(Global("stonks_mp_native_world_ready"))==1);if(actual){Need(Memory(actual,sizeof(CInstance)));RValue value(actual);Need(Id(Member(value,"id"))==character->controller&&Id(Member(value,"object_index"))==Id(asset));}return instance;
 }
 bool Boundary(CCode* code){constexpr char name[]="gml_Object_o_control_Other_10";if(!Memory(code,sizeof(*code))||!Memory(code->m_Functions,sizeof(YYGMLFuncs)))return false;const auto* n=code->GetName();return Memory(n,sizeof(name))&&!std::memcmp(n,name,sizeof(name))&&reinterpret_cast<void*>(code->m_Functions->m_CodeFunction)==reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+(steam?0x1c50a80:0x1c1d8e0);}
 bool DateMatches(){const auto* f=frames.Pending();if(!f)return false;const auto date=Global("mydata");return Numeric(date)==f->shared.clock.nativeDate&&Numeric(engine->CallBuiltin("date_get_year",{date}))==f->shared.clock.year&&Numeric(engine->CallBuiltin("date_get_month",{date}))==f->shared.clock.month&&Numeric(engine->CallBuiltin("date_get_day",{date}))==f->shared.clock.day;}
};
NativeGuestDay::NativeGuestDay(YYTKInterface* e,AurieModule* m,bool steam,Callbacks cb,bool opt):impl_(std::make_unique<Impl>()){impl_->engine=e;impl_->module=m;impl_->steam=steam;impl_->callbacks=std::move(cb);impl_->optIn=opt;}
NativeGuestDay::~NativeGuestDay(){if(impl_&&impl_->Any()){impl_->enabled=false;impl_->callbacks={};impl_.release();}}
bool NativeGuestDay::Install(DWORD thread){auto& s=*impl_;if(!s.optIn)return false;if(s.enabled)return s.OnThread()&&thread==s.thread;if(s.attempted||!thread||thread!=GetCurrentThreadId()||!s.engine||!s.module||!s.callbacks.currentCharacter||!s.callbacks.verifyAppliedInputs||s.calls.load())return false;s.attempted=true;s.thread=thread;
 try{auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));Need(base);void* expected=nullptr;Need(activeState.compare_exchange_strong(expected,&s));
  const auto start=s.steam?0x1c50a80u:0x1c1d8e0u,size=s.steam?0x1a9344u:0x1a9b04u;Need(Hash(base+start,size,s.steam?"baadb50a38c2e633564473352c48782774badf40329866f72cacc6a6a6e20168":"85cbea458f4544e330fbe32a5ab6c2c6b80a16d2e0a883c2f75afb6cd6805fc5"));
  // Exact source bodies and direct E8 ownership are pinned before any hook.
  for(unsigned i=0;i<FamilyCount;++i){const auto& p=Pins[i];auto* entry=base+(s.steam?p.steam:p.gog);Need(Hash(entry,p.size,s.steam?p.steamHash:p.gogHash)&&MmHookExists(s.module,HookIds[i])==AURIE_OBJECT_NOT_FOUND);void* routine=nullptr;const auto full="gml_Script_"+std::string(p.name);Need(AurieSuccess(s.engine->GetNamedRoutinePointer(full.c_str(),&routine))&&Memory(routine,sizeof(CScript)));const auto* script=static_cast<CScript*>(routine);Need(ScriptName(script->m_Name,p.name)&&Memory(script->m_Functions,sizeof(YYGMLFuncs))&&ScriptName(script->m_Functions->m_Name,p.name)&&reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction)==entry);auto* call=base+(s.steam?p.steamCall:p.gogCall);Need(Image(call,5)&&call[0]==0xe8);std::int32_t displacement=0;std::memcpy(&displacement,call+1,4);Need(call+5+displacement==entry);s.hooks[i].entry=entry;}
  const std::array<PFUNC_YYGMLScript,FamilyCount> destinations{Houses,Cars,Investments,Art};for(unsigned i=0;i<FamilyCount;++i){auto& h=s.hooks[i];void* trampoline=nullptr;const auto result=MmCreateHook(s.module,HookIds[i],h.entry,reinterpret_cast<void*>(destinations[i]),&trampoline);const auto present=MmHookExists(s.module,HookIds[i]);h.installed=AurieSuccess(result)||AurieSuccess(present);if(!trampoline&&h.installed)trampoline=MmGetHookTrampoline(s.module,HookIds[i]);if(Memory(trampoline,1,true)&&trampoline!=h.entry&&trampoline!=reinterpret_cast<void*>(destinations[i])&&trampoline==MmGetHookTrampoline(s.module,HookIds[i]))h.original=reinterpret_cast<PFUNC_YYGMLScript>(trampoline);Need(AurieSuccess(result)&&AurieSuccess(present)&&h.original);}
  s.enabled=true;s.stage="family_hooks_installed_unbound";return true;
 }catch(...){s.enabled=false;s.stage=s.Any()?"partial_forward_only_restart_required":"install_rejected";if(!s.Any()){void* own=&s;activeState.compare_exchange_strong(own,nullptr);}return false;}}
bool NativeGuestDay::Bind(const clientcharacter::LocalCharacter& c,const Watermark& mark){auto& s=*impl_;if(!s.enabled||!s.OnThread()||s.calls.load()||s.frames.Active()||!c.nativeCharacterPresent||!c.nativeSaveListed||c.controller<0||c.controller>INT32_MAX)return false;try{if(s.character)return SourceOf(*s.character)==SourceOf(c)&&s.character->controller==c.controller&&s.character->localCreation.worldId==c.localCreation.worldId&&s.character->localCreation.context==c.localCreation.context&&s.frames.Observed()==mark;s.character=c;s.Controller();Need(s.frames.Bind(SourceOf(c),mark));s.stage="bound_family_only";return true;}catch(...){s.character.reset();return false;}}
Code NativeGuestDay::Queue(const Source& auth,const DayFrame& f){auto& s=*impl_;if(!s.enabled)return Code::NotInstalled;if(!s.OnThread())return Code::WrongThread;if(s.calls.load()||s.frames.Active())return Code::Busy;try{s.Controller();return s.frames.Offer(auth,f);}catch(...){return Code::WrongController;}}
Code NativeGuestDay::BeginNativeBody(CInstance* self,CInstance* other,CCode* code,const Digest& applied){auto& s=*impl_;if(!s.enabled)return Code::NotInstalled;if(!s.OnThread())return Code::WrongThread;if(s.calls.load()||s.frames.Active())return Code::LeaseActive;try{Need(s.Boundary(code));s.Controller(self);Need(s.DateMatches());const auto* f=s.frames.Pending();Need(f&&s.callbacks.verifyAppliedInputs);const auto verified=s.callbacks.verifyAppliedInputs(*f);const auto* fingerprint=s.frames.PendingDigest();if(!verified||!fingerprint||verified->replacementMask!=AllFamilies||verified->fingerprint!=applied||fingerprint->fingerprint!=applied)return Code::InputsNotApplied;const auto result=s.frames.Begin(applied);if(result!=Code::Accepted)return result;s.self=self;s.other=other;s.stage="family_native_body_active";++s.leases;return Code::Accepted;}catch(...){++s.failures;return Code::WrongController;}}
Code NativeGuestDay::EndNativeBody(bool returned)noexcept{auto& s=*impl_;if(!s.OnThread())return Code::WrongThread;if(!s.frames.Active())return Code::Unavailable;if(s.calls.load())return Code::Busy;try{s.Controller(s.self);Need(s.DateMatches());}catch(...){s.frames.Fault();++s.failures;}const auto result=s.frames.End(returned);s.self=nullptr;s.other=nullptr;s.stage=result==Code::LeaseEnded?"family_body_observed_not_complete_day":"family_body_faulted_recovery_required";return result;}
RValue& NativeGuestDay::Dispatch(unsigned which,void* caller,CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){auto* s=static_cast<Impl*>(activeState.load());if(!s||which>=FamilyCount||!s->hooks[which].original)std::terminate();struct Lease{Impl* s;unsigned depth;explicit Lease(Impl* p):s(p),depth(++p->calls){}~Lease(){--s->calls;}}lease{s};detail::Call call;call.family=which;call.steam=s->steam;call.onThread=s->OnThread();call.active=call.onThread&&s->enabled.load()&&s->frames.Active();call.depth=lease.depth;
 // Other threads/outside a lease touch no mutable frame, receiver, or argument
 // DATA. They forward the original exactly once, including its exceptions.
 if(call.active){call.selfMatches=self==s->self;call.otherMatches=other==s->other;call.callerRva=reinterpret_cast<std::uintptr_t>(caller)-reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));call.resultEmptyUndefined=EmptyUndefined(result);call.argc=argc;call.argvNull=args==nullptr;call.arg0EmptyUndefined=argc==1&&Memory(args,sizeof(*args))&&Memory(args[0],sizeof(RValue))&&EmptyUndefined(*args[0]);}const auto decision=detail::Decide(call);if(decision==detail::Decision::FaultAndForward){s->frames.Fault();++s->failures;}
 return detail::Forward(decision,[&]()->RValue&{++s->forwarded;return s->hooks[which].original(self,other,result,argc,args);},[&]()->RValue&{++s->suppressed;++s->byFamily[which];return result;});}
bool NativeGuestDay::CanShutdown()const noexcept{return !impl_->Any()&&!impl_->calls.load()&&!impl_->frames.Active();}bool NativeGuestDay::Shutdown(){if(!CanShutdown())return false;impl_->enabled=false;impl_->callbacks={};return true;}
Counts NativeGuestDay::Statistics()const noexcept{Counts out;out.forwarded=impl_->forwarded.load();out.suppressed=impl_->suppressed.load();out.scopeFailures=impl_->failures.load();out.leases=impl_->leases.load();for(unsigned i=0;i<FamilyCount;++i)out.suppressedByFamily[i]=impl_->byFamily[i].load();return out;}
const char* NativeGuestDay::Stage()const noexcept{return impl_->stage;}
const char* Name(Code c)noexcept{switch(c){
#define C(n) case Code::n:return #n
 C(Accepted);C(Duplicate);C(OutOfOrder);C(InvalidInput);C(WrongSource);C(Busy);C(Faulted);C(NotInstalled);C(WrongThread);C(WrongController);C(InputsNotApplied);C(LeaseActive);C(LeaseEnded);C(Unavailable);
#undef C
 }return "Unavailable";}
}
