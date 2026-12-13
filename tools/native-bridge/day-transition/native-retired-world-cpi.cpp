#include "native-retired-world-cpi.hpp"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#ifndef STONKS_RETIRED_CPI_DATA_ONLY
#include <bcrypt.h>
#endif

namespace stonks::retiredworld {
namespace {
constexpr auto Max=hostopening::MaxExactId;
template<class T>bool Nonzero(const T& value){return std::any_of(value.begin(),value.end(),[](auto b){return b!=0;});}
bool Civil(CivilDay value){using namespace std::chrono;return value.year>=1&&value.year<=9999&&year_month_day{year{static_cast<int>(value.year)},month{value.month},day{value.day}}.ok();}
bool Next(CivilDay a,CivilDay b){using namespace std::chrono;if(!Civil(a)||!Civil(b))return false;return sys_days{year{static_cast<int>(b.year)}/month{b.month}/day{b.day}}-sys_days{year{static_cast<int>(a.year)}/month{a.month}/day{a.day}}==days{1};}
}

#ifndef STONKS_RETIRED_CPI_DATA_ONLY
namespace {
using namespace YYTK;using namespace Aurie;
void Need(bool value){if(!value)throw 1;}
struct Pin {const char* name;unsigned gog,steam,size;const char* gh;const char* sh;};
constexpr std::array<Pin,5> Pins{{
 {"inflation_month_tick",0x1975110,0x19a6ea0,0x1767,"ba4667c014a1fd814ad9a2100327a1d5097a6fdc780c3a53014ad089fae46b8c","2b1693ae2237828a625f9ecf96344d77725f0c418c48d4e2a15c3f4f0b4f84b4"},
 {"inflation_ensure",0x19732c0,0x19a5050,0xfc4,"9023a3c4dddda704edb3076dbc65cd714901990bc25496d47e28f04457e77868","450e4e8b9b471305d147ed26e2c20ceb3b62979d48469267b38f710125a77986"},
 {"inflation_target_rate",0x19743a0,0x19a6130,0x7a8,"02feeca569986c6bb7ed11fe85486e67ea7d6bb690c76bcbdc437ae8f49c6fbe","98876707906018efdb8adfb04adc18ffa2b5bbc0c3a74c7eb77e817e30f742af"},
 {"inflation_month_index",0x1974b50,0x19a68e0,0x2b8,"4d4c5ae159a46503de9f1a9373dbe50b9d57946d95cc45d92aa159d89b28c1ba","7a6aac6721c9dc3874bb15cbb1f0e2ce6850bd3642a65579d94ab3226b55881f"},
 {"inflation_history_rate",0x1972d10,0x19a4aa0,0x5a8,"6fb0c78920852c43e2157dc2845ffe9560365777cb6aa1474a75cd2b80aaec96","97b19b6f949e98065e7d76f098560dd915547613b39c6da39b049757ab8991bc"}
}};
constexpr std::array<const char*,6> CpiNames{{"cpi_month","cpi_rate","cpi","cpi_year_start","cpi_year_month","cpi_last_year_growth"}};
constexpr std::array<const char*,6> PrivateNames{{"money","dolg","dohod","rashod","totalbankrupt","cpi_idle_month"}};
bool Memory(const void* pointer,std::size_t size,bool imageCode=false){auto at=reinterpret_cast<std::uintptr_t>(pointer);if(!at||size>UINTPTR_MAX-at)return false;const auto end=at+size;
 while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;const auto access=m.Protect&255;
  const bool code=access==PAGE_EXECUTE_READ||access==PAGE_EXECUTE_READWRITE||access==PAGE_EXECUTE_WRITECOPY;
  if(imageCode?(!code||m.Type!=MEM_IMAGE||m.AllocationBase!=GetModuleHandleW(nullptr)):(!code&&access!=PAGE_READONLY&&access!=PAGE_READWRITE&&access!=PAGE_WRITECOPY))return false;
  const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>at||m.RegionSize>UINTPTR_MAX-base||base+m.RegionSize<=at)return false;at=std::min(end,base+m.RegionSize);
 }return true;
}
bool ScriptName(const char* actual,const char* name){const auto full=std::string("gml_Script_")+name;const auto n=std::strlen(name)+1;return (Memory(actual,n)&&!std::memcmp(actual,name,n))||(Memory(actual,full.size()+1)&&!std::memcmp(actual,full.c_str(),full.size()+1));}
double Numeric(const RValue& value){Need(value.m_Kind==VALUE_REAL||value.m_Kind==VALUE_INT32||value.m_Kind==VALUE_INT64);
 if(value.m_Kind==VALUE_INT64)Need(value.m_i64>=-static_cast<std::int64_t>(Max)&&value.m_i64<=static_cast<std::int64_t>(Max));const auto n=value.ToDouble();Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(Max));return n;
}
Number Copy(const RValue& value){Numeric(value);Number out{static_cast<unsigned>(value.m_Kind),0};if(value.m_Kind==VALUE_REAL)out.bits=std::bit_cast<std::uint64_t>(value.m_Real);else if(value.m_Kind==VALUE_INT64)out.bits=static_cast<std::uint64_t>(value.m_i64);else out.bits=static_cast<std::uint32_t>(value.m_i32);return out;}
bool Flag(const RValue& value){const auto n=value.m_Kind==VALUE_BOOL?value.ToDouble():Numeric(value);Need(n==0||n==1);return n==1;}
std::int64_t Identity(const RValue& value){const auto n=value.m_Kind==VALUE_REF?value.ToInt64():Numeric(value);Need(n>=0&&n<=INT32_MAX&&std::floor(static_cast<double>(n))==static_cast<double>(n));return static_cast<std::int64_t>(n);}
}
struct NativeRetiredWorldCpi::Impl {
 YYTKInterface* engine=nullptr;bool steam=false,optIn=false,running=false;DWORD thread=0;Callbacks callbacks;
 std::optional<Retirement> retirement;detail::OrderedDays days;const char* stage="disabled";
 std::array<PFUNC_YYGMLScript,Pins.size()> functions{};
 bool Thread()const{return engine&&thread&&thread==GetCurrentThreadId();}
 RValue Global(const char* name){Need(Flag(engine->CallBuiltin("variable_global_exists",{RValue(name)})));return engine->CallBuiltin("variable_global_get",{RValue(name)});}
 RValue Member(const RValue& self,const char* name){Need(Flag(engine->CallBuiltin("variable_instance_exists",{self,RValue(name)})));return engine->CallBuiltin("variable_instance_get",{self,RValue(name)});}
 void Current(){Need(retirement&&callbacks.currentRetirement);const auto actual=callbacks.currentRetirement();Need(actual&&*actual==*retirement);}
 void PinFunctions(){stage="pin_complete_cpi_family";auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));Need(base);
  for(std::size_t i=0;i<Pins.size();++i){const auto& pin=Pins[i];auto* entry=base+(steam?pin.steam:pin.gog);Need(Memory(entry,pin.size,true));std::array<unsigned char,32> hash{};
   Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,entry,pin.size,hash.data(),32)>=0);const auto* expected=steam?pin.sh:pin.gh;constexpr char hex[]="0123456789abcdef";
   for(std::size_t n=0;n<hash.size();++n)Need(expected[n*2]==hex[hash[n]>>4]&&expected[n*2+1]==hex[hash[n]&15]);
   void* raw=nullptr;const auto full=std::string("gml_Script_")+pin.name;Need(AurieSuccess(engine->GetNamedRoutinePointer(full.c_str(),&raw))&&Memory(raw,sizeof(CScript)));const auto* script=static_cast<CScript*>(raw);
   Need(ScriptName(script->m_Name,pin.name)&&Memory(script->m_Functions,sizeof(YYGMLFuncs))&&ScriptName(script->m_Functions->m_Name,pin.name)&&reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction)==entry);
   functions[i]=script->m_Functions->m_ScriptFunction;
  }
 }
 RValue Controller(CInstance* actual){stage="retired_real_controller";Need(retirement&&actual);const auto id=retirement->world.controller;RValue key(id);
  // Check native lifetime before dereferencing actual Self, including post-call.
  Need(Flag(engine->CallBuiltin("instance_exists",{key}))&&Identity(Member(key,"id"))==id);
  const auto object=engine->CallBuiltin("asset_get_index",{RValue("o_control")});Need(Numeric(engine->CallBuiltin("instance_number",{object}))==1);
  const auto sole=engine->CallBuiltin("instance_find",{object,RValue(0)});Need(Identity(Member(sole,"id"))==id&&Identity(Member(key,"object_index"))==Identity(object));
  Need(Memory(actual,sizeof(CInstance)));RValue actualId;Need(AurieSuccess(engine->GetBuiltin("id",actual,NULL_INDEX,actualId))&&Identity(actualId)==id);
  Need(Numeric(Global("totalbankrupt"))==1&&Numeric(Global("stonks_mp_native_world_ready"))==1&&Numeric(Member(key,"onlyload"))<0);return key;
 }
 void Date(const RValue& control,const CanonicalDay& day){stage="canonical_calendar_already_applied";const auto date=Global("mydata"),local=Member(control,"mydatetime");Need(Numeric(date)==day.nativeDate&&Numeric(local)==day.nativeDate);
  const std::array<unsigned,3> parts{{day.day.year,day.day.month,day.day.day}};unsigned i=0;for(const auto* getter:{"date_get_year","date_get_month","date_get_day"})Need(Numeric(engine->CallBuiltin(getter,{date}))==parts[i++]);
 }
 CpiState Cpi(){stage="read_fixed_cpi_state";CpiState result{};for(std::size_t i=0;i<CpiNames.size();++i)result[i]=Copy(Global(CpiNames[i]));return result;}
 std::array<Number,8> Private(const RValue& control){stage="private_read_only_sentinels";std::array<Number,8> result{};
  for(std::size_t i=0;i<PrivateNames.size();++i){const auto value=Global(PrivateNames[i]);if(i==5)Need(value.m_Kind==VALUE_REAL&&std::isfinite(value.m_Real));result[i]=Copy(value);}
  result[6]=Copy(Member(control,"timer"));result[7]=Copy(Member(control,"onlyload"));return result;
 }
};
NativeRetiredWorldCpi::NativeRetiredWorldCpi(YYTKInterface* e,bool steam,Callbacks callbacks,bool enabled):impl_(std::make_unique<Impl>()){impl_->engine=e;impl_->steam=steam;impl_->callbacks=std::move(callbacks);impl_->optIn=enabled;}
NativeRetiredWorldCpi::~NativeRetiredWorldCpi(){if(impl_&&impl_->running)impl_.release();}
bool NativeRetiredWorldCpi::Bind(DWORD thread,const Retirement& retired,Watermark mark){auto& s=*impl_;if(!s.optIn||!thread||GetCurrentThreadId()!=thread||(s.thread&&s.thread!=thread)||s.running||!s.engine||!s.callbacks.currentRetirement)return false;
 try{const auto current=s.callbacks.currentRetirement();Need(current&&*current==retired&&detail::ValidRetirement(retired));s.PinFunctions();Need(s.days.Bind(retired,mark));s.thread=thread;s.retirement=retired;s.stage="bound_nonannual_cpi_only";return true;}catch(...){return false;}
}
Result NativeRetiredWorldCpi::RunDay(CInstance* actual,const CanonicalDay& day)noexcept{auto& s=*impl_;Result result;
 if(!s.optIn){result.code=Code::Disabled;return result;}if(!s.Thread()){result.code=Code::WrongThread;return result;}if(s.running){result.code=Code::Busy;return result;}
 if(!detail::ValidDay(day)){result.code=Code::InvalidInput;return result;}if(!detail::NonAnnualMonth(day)){result.code=Code::UnsupportedAnnualBoundary;result.stage="annual_family_not_authorized";return result;}
 if(!s.retirement){result.code=Code::NotBound;return result;}if(s.days.Faulted()){result.code=Code::Faulted;return result;}
 s.running=true;struct Leave{bool& running;~Leave(){running=false;}}leave{s.running};
 try{s.Current();s.PinFunctions();const auto control=s.Controller(actual);s.Date(control,day);const auto before=s.Cpi();const auto privateBefore=s.Private(control);
  const auto admitted=s.days.Begin(*s.retirement,day);if(admitted!=Code::Applied){result.code=admitted;result.stage="ordered_retired_cpi_day";return result;}
  Observation observation;observation.retirement=*s.retirement;observation.day=day;observation.before=before;
  RValue input(day.nativeDate),output;RValue* args[]{&input};s.stage="original_native_cpi_once";
  result.code=detail::InvokeOnce(s.days,[&]{auto& returned=s.functions[0](actual,actual,output,1,args);Need(&returned==&output&&detail::ValidNonAnnualResult(static_cast<unsigned>(output.m_Kind),std::bit_cast<std::uint64_t>(output.m_Real)));},[&]{
   s.Current();const auto afterControl=s.Controller(actual);s.Date(afterControl,day);Need(s.Private(afterControl)==privateBefore);observation.after=s.Cpi();return true;
  });
  if(result.code==Code::Applied){observation.nativeCpiApplied=true;result.observation=std::move(observation);s.stage="nonannual_cpi_applied_only";}
  else s.stage="native_cpi_unknown_partial_no_retry";
  result.stage=s.stage;return result;
 }catch(...){s.days.Fault();result.code=Code::Faulted;result.stage=s.stage;return result;}
}
bool NativeRetiredWorldCpi::CanShutdown()const noexcept{return !impl_->running&&(!impl_->thread||GetCurrentThreadId()==impl_->thread);}
#endif
bool detail::ValidRetirement(const Retirement& r)noexcept{return Nonzero(r.world.world)&&Nonzero(r.world.session)&&Nonzero(r.world.host)&&r.world.configurationRevision&&r.world.configurationRevision<=Max&&r.world.controller>=0&&r.world.controller<=INT32_MAX&&r.actorIncarnation&&r.actorIncarnation<=Max&&Nonzero(r.receipt)&&Nonzero(r.fingerprint);}
bool detail::ValidDay(const CanonicalDay& day)noexcept{return day.sequence&&day.sequence<=Max&&day.previousSequence<Max&&day.sequence==day.previousSequence+1&&Next(day.previous,day.day)&&std::isfinite(day.nativeDate)&&day.nativeDate>0&&day.nativeDate<=static_cast<double>(Max);}
bool detail::NonAnnualMonth(const CanonicalDay& day)noexcept{return ValidDay(day)&&day.day.month!=1;}
bool detail::ValidNonAnnualResult(unsigned nativeKind,std::uint64_t payloadBits)noexcept{return nativeKind==static_cast<unsigned>(YYTK::VALUE_BOOL)&&payloadBits==0;}
bool detail::OrderedDays::Bind(const Retirement& r,Watermark mark)noexcept{
 if(!ValidRetirement(r)||!Civil(mark.day)||mark.sequence>=Max)return false;
 if(retirement_)return *retirement_==r&&observed_==mark&&!active_&&!faulted_;
 retirement_=r;observed_=mark;return true;
}
Code detail::OrderedDays::Begin(const Retirement& current,const CanonicalDay& day)noexcept{
 if(faulted_)return Code::Faulted;if(!retirement_)return Code::NotBound;if(current!=*retirement_)return Code::WrongRetirement;
 if(active_)return Code::Busy;if(!ValidDay(day))return Code::InvalidInput;
 if(last_&&day==*last_)return Code::Duplicate;
 if(day.previousSequence!=observed_.sequence||day.previous!=observed_.day)return Code::WrongOrder;
 if(!NonAnnualMonth(day))return Code::UnsupportedAnnualBoundary;
 pending_=day;active_=true;return Code::Applied; // admitted, not yet applied
}
Code detail::OrderedDays::Finish(bool verified)noexcept{
 if(!active_||!pending_)return Code::WrongOrder;active_=false;
 if(!verified||faulted_){faulted_=true;return Code::Faulted;}
 observed_={pending_->sequence,pending_->day};last_=pending_;pending_.reset();return Code::Applied;
}
void detail::OrderedDays::Fault()noexcept{faulted_=true;}
bool detail::OrderedDays::Active()const noexcept{return active_;}
bool detail::OrderedDays::Faulted()const noexcept{return faulted_;}
Watermark detail::OrderedDays::Observed()const noexcept{return observed_;}
const char* Name(Code code)noexcept{switch(code){case Code::Applied:return "applied";case Code::Duplicate:return "duplicate";case Code::Disabled:return "disabled";case Code::WrongThread:return "wrong_thread";case Code::WrongRetirement:return "wrong_retirement";case Code::WrongOrder:return "wrong_order";case Code::InvalidInput:return "invalid_input";case Code::Busy:return "busy";case Code::NotBound:return "not_bound";case Code::Faulted:return "faulted";case Code::UnsupportedAnnualBoundary:return "unsupported_annual_boundary";case Code::Unavailable:return "unavailable";}return "unknown";}
}
