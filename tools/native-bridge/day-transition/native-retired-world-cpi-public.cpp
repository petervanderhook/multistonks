#include "native-retired-world-cpi-public.hpp"
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#ifndef STONKS_RETIRED_PUBLIC_CPI_DATA_ONLY
#include <bcrypt.h>
#include <intrin.h>
#endif

namespace stonks::retiredcpi {
namespace {
constexpr auto Max=hostopening::MaxExactId;
bool Civil(unsigned y,unsigned m,unsigned d){using namespace std::chrono;return y>=1&&y<=9999&&year_month_day{year{static_cast<int>(y)},month{m},day{d}}.ok();}
bool Adjacent(unsigned y,unsigned m,unsigned d,const Day& b){using namespace std::chrono;return Civil(y,m,d)&&Civil(b.year,b.month,b.day)&&sys_days{year{static_cast<int>(b.year)}/month{b.month}/std::chrono::day{b.day}}-sys_days{year{static_cast<int>(y)}/month{m}/std::chrono::day{d}}==days{1};}
bool Shape(const Day& d){using CF=retiredcalendar::Field;constexpr auto G=static_cast<unsigned>(CF::GlobalDate),D=static_cast<unsigned>(CF::ControllerDate),T=static_cast<unsigned>(CF::Timer),M=static_cast<unsigned>(CF::Month),W=static_cast<unsigned>(CF::Weekday),N=static_cast<unsigned>(CF::Day);
 for(const auto* c:{&d.before,&d.prefix,&d.afterAssets,&d.finished})for(auto n:*c)if(!retiredcalendar::detail::Numeric(n))return false;
 const auto number=[](Number n){return *retiredcalendar::detail::Numeric(n);};
 const auto tick=retiredcalendar::detail::PlanTick(d.before[T]);if(!tick||!tick->rollover||d.before[G]!=d.before[D]||number(d.before[G])<=0||d.prefix[G]!=d.before[G]||number(d.prefix[D])!=number(d.before[D])+1||d.prefix[T]!=retiredcalendar::detail::Real(0)||number(d.prefix[M])!=d.month||number(d.prefix[N])!=d.day||number(d.prefix[W])<0||number(d.prefix[W])>6||std::floor(number(d.prefix[W]))!=number(d.prefix[W]))return false;
 auto assets=d.prefix;assets[T]=retiredcalendar::detail::Real(1);auto finished=assets;finished[G]=finished[D];return assets==d.afterAssets&&finished==d.finished;}
}
bool detail::ValidPublicText(std::string_view text,std::size_t maximum)noexcept{if(text.empty()||text.size()>maximum||text.find('\0')!=text.npos)return false;return MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),nullptr,0)>0;}
bool detail::NotificationScope(bool lease,bool thread,std::uint64_t caller,bool steam)noexcept{return lease&&thread&&caller==(steam?0x19a83ffu:0x197666fu);}
bool detail::ValidNativeResult(unsigned kind,std::uint64_t bits,bool captured)noexcept{return kind==static_cast<unsigned>(YYTK::VALUE_BOOL)&&bits==std::bit_cast<std::uint64_t>(captured?1.0:0.0);}
bool detail::SupportedDebugFlag(Number n)noexcept{if(n.kind==YYTK::VALUE_BOOL)return std::bit_cast<double>(n.bits)==0;const auto value=retiredcalendar::detail::Numeric(n);return value&&*value==0;}
bool detail::Order::Bind(const Authority& a,unsigned y,unsigned m,unsigned d)noexcept{if(authority_||!retiredcalendar::detail::ValidAuthority(a)||!Civil(y,m,d))return false;authority_=a;year_=y;month_=m;day_=d;return true;}
Code detail::Order::Begin(const Authority& a,const Day& day)noexcept{if(faulted_)return Code::Faulted;if(!authority_)return Code::WrongOrder;if(a!=*authority_)return Code::WrongBinding;if(active_)return Code::Busy;if(last_&&day==*last_)return Code::Duplicate;
 if(day.sequence!=sequence_+1||day.sequence>Max||day.previousYear!=year_||day.previousMonth!=month_||day.previousDay!=day_||!Adjacent(year_,month_,day_,day)||!Shape(day))return Code::WrongOrder;pending_=day;active_=true;return Code::Applied;}
Code detail::Order::Finish(bool verified)noexcept{if(!active_||!pending_)return Code::WrongOrder;active_=false;if(!verified||faulted_){faulted_=true;return Code::Faulted;}last_=pending_;year_=pending_->year;month_=pending_->month;day_=pending_->day;sequence_=pending_->sequence;pending_.reset();return Code::Applied;}
void detail::Order::Fault()noexcept{faulted_=true;}bool detail::Order::Active()const noexcept{return active_;}bool detail::Order::Faulted()const noexcept{return faulted_;}

#ifndef STONKS_RETIRED_PUBLIC_CPI_DATA_ONLY
namespace {
using namespace YYTK;using namespace Aurie;
void Need(bool yes){if(!yes)throw 1;}
struct Pin{const char* name;unsigned gog,steam,size;const char* gh;const char* sh;};
constexpr Pin Pins[]{
#include "native-retired-world-cpi-public-pins.inc"
};
constexpr char HookId[]="StonksMP.RetiredCpi.PublicNews";
constexpr const char* CpiNames[]{"cpi_month","cpi_rate","cpi","cpi_year_start","cpi_year_month","cpi_last_year_growth"};
constexpr const char* PrivateNames[]{"money","dolg","dohod","rashod","totalbankrupt","otpuskdays","suppress_notifications","message_now"};
constexpr const char* ClockNames[]{"mydata","mydatetime","mymonth","timer","myweekday","myday"};
std::atomic<void*> Active{nullptr};
bool Memory(const void* pointer,std::size_t size,bool code=false){auto at=reinterpret_cast<std::uintptr_t>(pointer);if(!at||size>UINTPTR_MAX-at)return false;const auto end=at+size;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;const auto access=m.Protect&255;const bool executable=access==PAGE_EXECUTE_READ||access==PAGE_EXECUTE_READWRITE||access==PAGE_EXECUTE_WRITECOPY;if(code?(!executable||m.Type!=MEM_IMAGE||m.AllocationBase!=GetModuleHandleW(nullptr)):(!executable&&access!=PAGE_READONLY&&access!=PAGE_READWRITE&&access!=PAGE_WRITECOPY))return false;const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>at||m.RegionSize>UINTPTR_MAX-base||base+m.RegionSize<=at)return false;at=std::min(end,base+m.RegionSize);}return true;}
bool Hash(unsigned char* bytes,unsigned size,const char* expected){if(!Memory(bytes,size,true))return false;std::array<unsigned char,32> digest{};if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,bytes,size,digest.data(),32)<0)return false;constexpr char h[]="0123456789abcdef";for(unsigned i=0;i<32;++i)if(expected[2*i]!=h[digest[i]>>4]||expected[2*i+1]!=h[digest[i]&15])return false;return true;}
bool Name(const char* actual,const char* expected){const auto n=std::strlen(expected)+1;return Memory(actual,n)&&!std::memcmp(actual,expected,n);}
Number Copy(const RValue& v){if(v.m_Kind==VALUE_BOOL){Need(v.m_Real==0||v.m_Real==1);return {VALUE_BOOL,std::bit_cast<std::uint64_t>(v.m_Real)};}Number n{static_cast<unsigned>(v.m_Kind),v.m_Kind==VALUE_INT32?static_cast<std::uint32_t>(v.m_i32):v.m_Kind==VALUE_INT64?static_cast<std::uint64_t>(v.m_i64):std::bit_cast<std::uint64_t>(v.m_Real)};Need(retiredcalendar::detail::Numeric(n).has_value());return n;}
double Numeric(const RValue& v){const auto number=Copy(v);return v.m_Kind==VALUE_BOOL?v.m_Real:*retiredcalendar::detail::Numeric(number);}
bool Flag(const RValue& v){const auto n=Numeric(v);Need(n==0||n==1);return n==1;}
std::int64_t Identity(const RValue& v){const auto n=v.m_Kind==VALUE_REF?static_cast<double>(v.ToInt64()):Numeric(v);Need(n>=0&&n<=INT32_MAX&&std::floor(n)==n);return static_cast<std::int64_t>(n);}
__declspec(noinline) RValue& NotificationHook(CInstance* s,CInstance* o,RValue& r,int n,RValue** a){return NativeRetiredWorldPublicCpi::Notification(s,o,r,n,a,_ReturnAddress());}
}
struct NativeRetiredWorldPublicCpi::Impl{
 YYTKInterface* engine;AurieModule* module;bool steam,optIn,attempted=false,installed=false,enabled=false,running=false,captureFailed=false;DWORD thread=0;Callbacks callbacks;
 std::atomic<unsigned> calls{0};PFUNC_YYGMLScript original=nullptr,monthCore=nullptr;void* notificationEntry=nullptr;
 std::optional<Authority> authority;detail::Order order;CInstance* self=nullptr;std::optional<Day> day;std::optional<PublicNews> news;const char* stage="disabled";
 Impl(YYTKInterface* e,AurieModule* m,bool s,Callbacks c,bool on):engine(e),module(m),steam(s),optIn(on),callbacks(std::move(c)){}
 bool Thread()const{return thread&&thread==GetCurrentThreadId();}
 RValue Global(const char* name){Need(Flag(engine->CallBuiltin("variable_global_exists",{RValue(name)})));return engine->CallBuiltin("variable_global_get",{RValue(name)});}
 RValue Member(const RValue& id,const char* name){Need(Flag(engine->CallBuiltin("variable_instance_exists",{id,RValue(name)})));return engine->CallBuiltin("variable_instance_get",{id,RValue(name)});}
 Authority Current(){Need(static_cast<bool>(callbacks.currentAuthority));const auto a=callbacks.currentAuthority();Need(a&&retiredcalendar::detail::ValidAuthority(*a));if(authority)Need(*a==*authority);return *a;}
 RValue Controller(CInstance* actual){Need(authority&&actual&&Memory(actual,sizeof(*actual)));const auto id=authority->current.controller;RValue key(id);Need(Flag(engine->CallBuiltin("instance_exists",{key})));const auto type=engine->CallBuiltin("asset_get_index",{RValue("o_control")});Need(Numeric(engine->CallBuiltin("instance_number",{type}))==1&&Identity(Member(key,"object_index"))==Identity(type));const auto sole=engine->CallBuiltin("instance_find",{type,RValue(0)});Need(Identity(Member(sole,"id"))==id);RValue realId;Need(AurieSuccess(engine->GetBuiltin("id",actual,NULL_INDEX,realId))&&Identity(realId)==id);Need(Numeric(Global("totalbankrupt"))==1&&Numeric(Global("stonks_mp_native_world_ready"))==1&&Numeric(Member(key,"onlyload"))<0);return key;}
 retiredcalendar::Clock Clock(const RValue& id){retiredcalendar::Clock c{};for(unsigned i=0;i<c.size();++i)c[i]=Copy(i?Member(id,ClockNames[i]):Global(ClockNames[i]));return c;}
 State Read(){State s{};for(unsigned i=0;i<s.size();++i)s[i]=Copy(Global(CpiNames[i]));return s;}
 std::array<Number,std::size(PrivateNames)> Private(){std::array<Number,std::size(PrivateNames)> s{};for(unsigned i=0;i<s.size();++i)s[i]=Copy(Global(PrivateNames[i]));return s;}
 bool DebugSupported()noexcept{try{return detail::SupportedDebugFlag(Copy(Global("autotest_txt_identity")));}catch(...){return false;}}
 void TextNumericPins(){auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));Need(base);
  // Native annual ramen output is round(...)*INT10. These original bodies
  // prove REAL output, hence string_thousands bypasses realfix/trace. No
  // live trace hash is waived: trace is absent from the supported call path.
  struct Builtin{const char* name;unsigned gog,steam,size;const char* hash;};
  constexpr Builtin builtins[]{{"round",0x230ee50,0x233f560,104,"556a628fb75124807959a9946bb7b14b0140a36bda43d36b641f6a579804e597"},{"is_real",0x230d740,0x233de50,33,"aa8217704555566b1ed6df5a7b56c422ff256741819035f674f1fbb7ce1ecfbe"}};
  for(const auto& p:builtins){auto* expected=base+(steam?p.steam:p.gog);Need(Hash(expected,p.size,p.hash));void* actual=nullptr;Need(AurieSuccess(engine->GetNamedRoutinePointer(p.name,&actual))&&actual==expected);}
  Need(Hash(base+(steam?0x24b470:0x2488e0),388,steam?"139a0926392cbb34544a8c2c7d7f519b295f7ba7912e5d8dbc930addea39130f":"c3762d0193af93168977578f5f21fa91285d299cdc386b9078e06b293b884be6"));
 }
 void Resolve(bool beforeInstall){auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));Need(base);TextNumericPins();for(const auto& p:Pins){auto* entry=base+(steam?p.steam:p.gog);const bool notify=std::strcmp(p.name,"gml_Script_create_notification")==0;if(!notify||beforeInstall)Need(Hash(entry,p.size,steam?p.sh:p.gh));void* raw=nullptr;Need(AurieSuccess(engine->GetNamedRoutinePointer(p.name,&raw))&&Memory(raw,sizeof(CScript)));const auto* script=static_cast<const CScript*>(raw);Need(Name(script->m_Name,p.name)&&Memory(script->m_Functions,sizeof(YYGMLFuncs))&&Name(script->m_Functions->m_Name,p.name)&&reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction)==entry);if(notify)notificationEntry=entry;if(std::strcmp(p.name,"gml_Script_inflation_month_tick")==0)monthCore=script->m_Functions->m_ScriptFunction;}}
 std::string Text(const RValue& v,std::size_t maximum){Need(v.m_Kind==VALUE_STRING);const auto length=Numeric(engine->CallBuiltin("string_byte_length",{v}));Need(length>=1&&length<=static_cast<double>(maximum)&&std::floor(length)==length);const auto n=static_cast<std::size_t>(length);const auto* p=v.ToCString();Need(Memory(p,n+1)&&p[n]==0&&!std::memchr(p,0,n));std::string out(p,n);Need(detail::ValidPublicText(out,maximum));return out;}
 void Capture(CInstance* actual,CInstance* other,int count,RValue** args){Need(running&&self==actual&&other==self&&day&&authority&&!news&&count==10&&Memory(args,10*sizeof(*args)));for(unsigned i=0;i<10;++i)Need(Memory(args[i],sizeof(RValue)));for(unsigned i=2;i<10;++i)Need(args[i]->m_Kind==VALUE_UNDEFINED);Current();Controller(actual);Need(Clock(RValue(authority->current.controller))==day->afterAssets&&day->month==1);PublicNews n;n.world=authority->current.actor.world;n.session=authority->current.session;n.retirementReceipt=authority->retirement.receipt;n.daySequence=day->sequence;Need(day->year>1);n.year=day->year-1;n.growth=Copy(Global("cpi_last_year_growth"));n.title=Text(*args[0],MaxTitleBytes);n.body=Text(*args[1],MaxBodyBytes);news=std::move(n);}
};
NativeRetiredWorldPublicCpi::NativeRetiredWorldPublicCpi(YYTKInterface* e,AurieModule* m,bool s,Callbacks c,bool on):impl_(std::make_unique<Impl>(e,m,s,std::move(c),on)){}
NativeRetiredWorldPublicCpi::~NativeRetiredWorldPublicCpi(){if(impl_&&impl_->installed){impl_->enabled=false;impl_->callbacks={};impl_.release();}}
bool NativeRetiredWorldPublicCpi::Install(DWORD thread)noexcept{auto& s=*impl_;if(s.enabled)return s.Thread()&&thread==s.thread;if(!s.optIn||s.attempted||!thread||thread!=GetCurrentThreadId()||!s.engine||!s.module||!s.callbacks.currentAuthority||s.calls.load())return false;s.attempted=true;s.thread=thread;
 try{s.stage="unsupported_debug_identity";Need(s.DebugSupported());s.stage="pin_public_cpi_family";s.Resolve(true);Need(MmHookExists(s.module,HookId)==AURIE_OBJECT_NOT_FOUND);void* empty=nullptr;Need(Active.compare_exchange_strong(empty,&s));void* trampoline=nullptr;const auto status=MmCreateHook(s.module,HookId,s.notificationEntry,reinterpret_cast<void*>(NotificationHook),&trampoline);s.installed=AurieSuccess(status)||AurieSuccess(MmHookExists(s.module,HookId));if(!trampoline&&s.installed)trampoline=MmGetHookTrampoline(s.module,HookId);if(Memory(trampoline,1))s.original=reinterpret_cast<PFUNC_YYGMLScript>(trampoline);Need(AurieSuccess(status)&&s.installed&&s.original&&trampoline==MmGetHookTrampoline(s.module,HookId)&&trampoline!=s.notificationEntry&&trampoline!=reinterpret_cast<void*>(NotificationHook));s.enabled=true;s.stage="public_cpi_installed";return true;
 }catch(...){s.enabled=false;s.stage=s.installed?"partial_forward_only_restart_required":"install_rejected";if(!s.installed){void* own=&s;Active.compare_exchange_strong(own,nullptr);}return false;}}
bool NativeRetiredWorldPublicCpi::Bind(CInstance* actual)noexcept{auto& s=*impl_;if(!s.enabled||!s.Thread()||s.running||s.authority)return false;try{s.authority=s.Current();const auto id=s.Controller(actual),date=s.Global("mydata");Need(Numeric(date)==Numeric(s.Member(id,"mydatetime")));unsigned parts[3]{};unsigned i=0;for(const auto* getter:{"date_get_year","date_get_month","date_get_day"}){const auto n=Numeric(s.engine->CallBuiltin(getter,{date}));Need(n>=1&&n<=9999&&std::floor(n)==n);parts[i++]=static_cast<unsigned>(n);}Need(s.order.Bind(*s.authority,parts[0],parts[1],parts[2]));s.stage="public_cpi_bound";return true;}catch(...){s.authority.reset();return false;}}
Result NativeRetiredWorldPublicCpi::RunDay(CInstance* actual,const Day& day)noexcept{Result out;auto& s=*impl_;if(!s.optIn){out.code=Code::Disabled;return out;}if(!s.Thread()){out.code=Code::WrongThread;return out;}if(!s.enabled||!s.authority){out.code=Code::WrongOrder;return out;}if(s.running){out.code=Code::Busy;return out;}if(s.order.Faulted()){out.code=Code::Faulted;return out;}
 try{s.stage="actual_retired_cpi_day";const auto a=s.Current();if(!s.DebugSupported()){out.code=Code::UnsupportedDebug;out.stage="unsupported_debug_identity_before_native";return out;}const auto admitted=s.order.Begin(a,day);if(admitted!=Code::Applied){out.code=admitted;return out;}s.running=true;struct Leave{Impl& s;~Leave(){s.running=false;s.self=nullptr;s.day.reset();}}leave{s};s.self=actual;s.day=day;s.news.reset();s.captureFailed=false;s.Resolve(false);const auto id=s.Controller(actual);const auto clock=s.Clock(id);Need(clock==day.afterAssets);const auto date=s.Member(id,"mydatetime");const unsigned civil[]{day.year,day.month,day.day};unsigned index=0;for(const auto* getter:{"date_get_year","date_get_month","date_get_day"})Need(Numeric(s.engine->CallBuiltin(getter,{date}))==civil[index++]);const auto idle=s.Global("cpi_idle_month");Need(idle.m_Kind==VALUE_REAL&&std::isfinite(idle.m_Real));Need(s.DebugSupported());const auto privateBefore=s.Private();Observation observation;observation.authority=a;observation.day=day;observation.before=s.Read();RValue input=date,output;RValue* args[]{&input};s.stage="original_complete_month_core_once";auto& returned=s.monthCore(actual,actual,output,1,args);Need(&returned==&output&&!s.captureFailed&&detail::ValidNativeResult(static_cast<unsigned>(output.m_Kind),std::bit_cast<std::uint64_t>(output.m_Real),s.news.has_value()));Need(s.DebugSupported());s.Current();s.Controller(actual);Need(s.Clock(id)==clock&&s.Private()==privateBefore&&Copy(s.Global("cpi_idle_month"))==Copy(idle));observation.after=s.Read();observation.news=s.news;observation.nativeMonthCoreApplied=true;observation.publicNewsCaptured=s.news.has_value();Need(s.order.Finish(true)==Code::Applied);out.code=Code::Applied;out.observation=std::move(observation);s.stage="complete_month_core_public_news_pending";
 }catch(...){s.order.Fault();if(s.order.Active())s.order.Finish(false);out.code=Code::Faulted;}out.stage=s.stage;return out;}
RValue& NativeRetiredWorldPublicCpi::Notification(CInstance* self,CInstance* other,RValue& result,int count,RValue** args,void* caller){auto* s=static_cast<Impl*>(Active.load());if(!s||!s->original)std::terminate();struct Lease{Impl& s;Lease(Impl& v):s(v){++s.calls;}~Lease(){--s.calls;}}lease{*s};const auto address=reinterpret_cast<std::uintptr_t>(caller),base=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));const bool scoped=s->Thread()&&detail::NotificationScope(s->enabled&&s->running,true,address>=base?address-base:0,s->steam);
 return detail::ForwardNotification(scoped,[&]()->RValue&{return s->original(self,other,result,count,args);},[&]()->RValue&{try{s->Capture(self,other,count,args);}catch(...){s->captureFailed=true;}result=RValue();return result;});}
bool NativeRetiredWorldPublicCpi::CanShutdown()const noexcept{return !impl_->installed&&!impl_->running&&!impl_->calls.load();}
#endif
const char* Name(Code c)noexcept{switch(c){case Code::Disabled:return "disabled";case Code::Installed:return "installed";case Code::Bound:return "bound";case Code::Applied:return "applied";case Code::Duplicate:return "duplicate";case Code::WrongThread:return "wrong_thread";case Code::WrongOrder:return "wrong_order";case Code::WrongBinding:return "wrong_binding";case Code::WrongBoundary:return "wrong_boundary";case Code::InvalidInput:return "invalid_input";case Code::Busy:return "busy";case Code::PinRejected:return "pin_rejected";case Code::Faulted:return "faulted";case Code::Unavailable:return "unavailable";case Code::UnsupportedDebug:return "unsupported_debug";}return "unknown";}
}
