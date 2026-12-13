#include "native-retired-company-price.hpp"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#ifndef STONKS_RETIRED_PRICE_DATA_ONLY
#include "../gameplay/native-market.hpp"
#include <bcrypt.h>
#endif

namespace stonks::retiredprice {
namespace {
constexpr auto Max=hostopening::MaxExactId;
template<class T>bool Nonzero(const T& v){return std::any_of(v.begin(),v.end(),[](auto b){return b!=0;});}
constexpr unsigned F(retiredcalendar::Field f){return static_cast<unsigned>(f);}
}
std::optional<double> detail::Numeric(Number n)noexcept{
 double value=0;switch(n.kind){case YYTK::VALUE_REAL:value=std::bit_cast<double>(n.bits);break;
 case YYTK::VALUE_INT32:if(n.bits>UINT32_MAX)return {};value=static_cast<std::int32_t>(n.bits);break;
 case YYTK::VALUE_INT64:value=static_cast<double>(static_cast<std::int64_t>(n.bits));break;default:return {};}
 if(!std::isfinite(value))return {};return value;
}
bool detail::ValidDay(const retiredcalendar::Day& d)noexcept{
 using namespace std::chrono;const auto civil=[](unsigned y,unsigned m,unsigned day){return y>=1&&y<=9999&&year_month_day{year{static_cast<int>(y)},month{m},std::chrono::day{day}}.ok();};
 if(!d.sequence||d.sequence>Max||!civil(d.previousYear,d.previousMonth,d.previousDay)||!civil(d.year,d.month,d.day))return false;
 if(sys_days{year{static_cast<int>(d.year)}/month{d.month}/std::chrono::day{d.day}}-sys_days{year{static_cast<int>(d.previousYear)}/month{d.previousMonth}/std::chrono::day{d.previousDay}}!=days{1})return false;
 for(const auto* clock:{&d.before,&d.prefix,&d.afterAssets,&d.finished})for(auto n:*clock)if(!Numeric(n))return false;
 const auto get=[&](const retiredcalendar::Clock& c,retiredcalendar::Field f){return *Numeric(c[F(f)]);};
 if(get(d.before,retiredcalendar::Field::GlobalDate)<=0||d.before[0]!=d.before[1]||get(d.before,retiredcalendar::Field::Timer)<0||get(d.before,retiredcalendar::Field::Timer)>100)return false;
 if(d.prefix[0]!=d.before[0]||get(d.prefix,retiredcalendar::Field::ControllerDate)!=get(d.before,retiredcalendar::Field::ControllerDate)+1||get(d.prefix,retiredcalendar::Field::Timer)!=0)return false;
 if(get(d.prefix,retiredcalendar::Field::Month)!=d.month||get(d.prefix,retiredcalendar::Field::Day)!=d.day)return false;
 const auto weekday=get(d.prefix,retiredcalendar::Field::Weekday);if(weekday<0||weekday>6||std::floor(weekday)!=weekday)return false;
 auto asset=d.prefix;asset[F(retiredcalendar::Field::Timer)]={YYTK::VALUE_REAL,std::bit_cast<std::uint64_t>(1.0)};
 auto finished=asset;finished[0]=finished[1];return d.afterAssets==asset&&d.finished==finished;
}
bool detail::ValidRegistry(const Registry& r)noexcept{
 if(!Nonzero(r.world)||!Nonzero(r.session)||r.issuers.empty()||r.issuers.size()>MaxCompanies)return false;
 unsigned previous=0;bool first=true;for(const auto& i:r.issuers){if(i.slot>=MaxCompanies||(!first&&i.slot<=previous)||!i.generation||i.generation>Max||!Nonzero(i.id))return false;
  for(const auto& other:r.issuers)if(&i!=&other&&i.id==other.id)return false;previous=i.slot;first=false;}
 return true;
}
bool detail::PriceOnlyChange(const std::vector<Number>& before,const std::vector<Number>& after,unsigned slot)noexcept{
 if(before.empty()||before.size()>MaxBacking||before.size()!=after.size()||slot>=before.size())return false;
 for(std::size_t i=0;i<before.size();++i)if(!Numeric(before[i])||!Numeric(after[i])||(i!=slot&&before[i]!=after[i]))return false;
 // Preserve the original native math/result; do not impose a guessed price
 // floor, normalize its kind, or recalculate it in a second economy.
 return Numeric(after[slot]).has_value();
}
bool detail::Order::Bind(const Key& world,const Key& session,std::uint64_t previous)noexcept{
 if(bound_||!Nonzero(world)||!Nonzero(session)||previous>=Max)return false;world_=world;session_=session;sequence_=previous;bound_=true;return true;
}
Code detail::Order::Begin(const retiredcalendar::Day& day,const Registry& registry,const Key& issuer)noexcept{
 if(faulted_)return Code::Faulted;if(!bound_)return Code::NotBound;if(active_)return Code::Busy;
 if(!ValidDay(day)||!ValidRegistry(registry))return Code::InvalidInput;if(registry.world!=world_||registry.session!=session_)return Code::WrongAuthority;
 const auto found=std::find_if(registry.issuers.begin(),registry.issuers.end(),[&](const auto& i){return i.id==issuer;});if(found==registry.issuers.end())return Code::UnknownIssuer;
 if(day_&&day.sequence==day_->sequence){if(day!=*day_||registry!=*registry_)return Code::WrongBoundary;}
 else {if(day.sequence!=sequence_+1)return Code::WrongBoundary;day_=day;registry_=registry;sequence_=day.sequence;applied_=0;}
 const auto bit=std::uint32_t{1}<<found->slot;if(applied_&bit)return Code::Duplicate;pendingSlot_=found->slot;active_=true;return Code::Applied;
}
Code detail::Order::Finish(bool verified)noexcept{if(!active_)return Code::WrongBoundary;active_=false;if(!verified||faulted_){faulted_=true;return Code::Faulted;}applied_|=std::uint32_t{1}<<pendingSlot_;return Code::Applied;}
void detail::Order::Fault()noexcept{faulted_=true;}bool detail::Order::Active()const noexcept{return active_;}bool detail::Order::Faulted()const noexcept{return faulted_;}

#ifndef STONKS_RETIRED_PRICE_DATA_ONLY
namespace {
using namespace YYTK;using namespace Aurie;
void Need(bool v){if(!v)throw 1;}
struct Pin {const char* name;unsigned gog,steam,size;const char* gh;const char* sh;};
constexpr std::array<Pin,5> Pins{{
 {"stockprice_daily_tick",0x1928430,0x195a1c0,0x2b3,"f991ec0f6c0e5898fc6fc013510f8798b02fb8d8161e7e371a7c9aef18f0f291","18c654cc4fec78fe533aa35685271b1edac62a5e49cd11117ad6cebc37b80de9"},
 {"stockprice_from_state",0x1926c00,0x1958990,0x2b8,"26ed35ab9186fbfa245420da665c8c570200474390fb95143b28f50231587971","aaa1b756b4d7f84d1c031c330ed943c07621e962390a725f130c507316b840b1"},
 {"stockprice_raw_with_hype",0x1926ec0,0x1958c50,0xb07,"5e83671754d2ad7290241d13bea9a5d458ee20c71c46d5babb64155ba001e435","a36b52bceec55a176a457781a11b395e3398daa92343d633f2594707fbb2db01"},
 {"stockprice_hype_sync",0x19279d0,0x1959760,0x5fe,"82adbe1a1bf4003963823eb86196d750fdf4a7ad43510e8a47e9e6fb40b613bf","baaef23301a1a1c67350d9065fd61d64dd63fb45a413baaa889eb7202319723e"},
 {"smooth_to_one",0x186c860,0x189e5f0,0x232,"bce47a99b3ca81f98f8cf6123e972ec5f1606c8c751fbe94e30ea21227cc34a0","ba743be83636b86d2c4c0f64d2040a1d42ea69b3b41e921ff1440b8cb3468329"}
}};
bool Memory(const void* pointer,std::size_t length,bool code=false){auto at=reinterpret_cast<std::uintptr_t>(pointer);if(!at||length>UINTPTR_MAX-at)return false;const auto end=at+length;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;const auto access=m.Protect&255;const bool executable=access==PAGE_EXECUTE_READ||access==PAGE_EXECUTE_READWRITE||access==PAGE_EXECUTE_WRITECOPY;
 if(code?(!executable||m.Type!=MEM_IMAGE||m.AllocationBase!=GetModuleHandleW(nullptr)):(!executable&&access!=PAGE_READONLY&&access!=PAGE_READWRITE&&access!=PAGE_WRITECOPY))return false;
 const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>at||m.RegionSize>UINTPTR_MAX-base||base+m.RegionSize<=at)return false;at=std::min(end,base+m.RegionSize);}return true;}
Number Copy(const RValue& v){Number n{static_cast<unsigned>(v.m_Kind),v.m_Kind==VALUE_INT32?static_cast<std::uint32_t>(v.m_i32):v.m_Kind==VALUE_INT64?static_cast<std::uint64_t>(v.m_i64):std::bit_cast<std::uint64_t>(v.m_Real)};Need(detail::Numeric(n).has_value());return n;}
double Numeric(const RValue& v){return *detail::Numeric(Copy(v));}
std::uint64_t UInt(const RValue& v){const auto n=Numeric(v);Need(n>=0&&n<=static_cast<double>(Max)&&std::floor(n)==n);return static_cast<std::uint64_t>(n);}
std::int64_t Id(const RValue& v){const auto n=v.m_Kind==VALUE_REF?static_cast<double>(v.ToInt64()):Numeric(v);Need(n>=0&&n<=INT32_MAX&&std::floor(n)==n);return static_cast<std::int64_t>(n);}
bool Flag(const RValue& v){const auto n=v.m_Kind==VALUE_BOOL?v.ToDouble():Numeric(v);Need(n==0||n==1);return n==1;}
bool ScriptName(const char* actual,const char* name){const auto full=std::string("gml_Script_")+name;const auto n=std::strlen(name)+1;return (Memory(actual,n)&&!std::memcmp(actual,name,n))||(Memory(actual,full.size()+1)&&!std::memcmp(actual,full.c_str(),full.size()+1));}
constexpr std::array<const char*,6> ClockNames{{"mydata","mydatetime","mymonth","timer","myweekday","myday"}};
constexpr std::array<const char*,6> ArrayNames{{"company_hype","company_price","company_field","sector_commodity_koef","company_stockprice","stonks_mp_native_company_generations"}};
struct State {std::array<std::vector<Number>,6> arrays;std::array<Number,3> scalars;Number seenComp,seenValue;bool operator==(const State&)const=default;};
}
struct NativeRetiredCompanyPrice::Impl {
 YYTKInterface* engine=nullptr;bool steam=false,optIn=false,running=false,provider=false;DWORD thread=0;Callbacks callbacks;std::optional<retiredcalendar::Authority> authority;detail::Order order;PFUNC_YYGMLScript original=nullptr;const char* stage="disabled";
 bool Thread()const{return thread&&GetCurrentThreadId()==thread;}
 RValue Global(const char* name){Need(Flag(engine->CallBuiltin("variable_global_exists",{RValue(name)})));return engine->CallBuiltin("variable_global_get",{RValue(name)});}
 RValue Member(const RValue& key,const char* name){Need(Flag(engine->CallBuiltin("variable_instance_exists",{key,RValue(name)})));return engine->CallBuiltin("variable_instance_get",{key,RValue(name)});}
 struct Lease {retiredcalendar::Day day;Registry registry;};
 Lease Current(){stage="trusted_calendar_and_issuer_registry";Need(!provider&&authority&&callbacks.currentAuthority&&callbacks.currentDay&&callbacks.currentRegistry);provider=true;struct Leave{bool& b;~Leave(){b=false;}}leave{provider};const auto a=callbacks.currentAuthority();const auto d=callbacks.currentDay();const auto r=callbacks.currentRegistry();Need(a&&*a==*authority&&retiredcalendar::detail::ValidAuthority(*a)&&d&&detail::ValidDay(*d)&&r&&detail::ValidRegistry(*r)&&r->world==a->current.actor.world&&r->session==a->current.session);
  for(const auto& i:r->issuers)Need(gameplay::FreshWorldIssuer(r->world,i.slot,i.generation)==i.id);return {*d,*r};}
 void PinsNow(){stage="pin_complete_native_price_closure";auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));Need(base);for(std::size_t i=0;i<Pins.size();++i){const auto& p=Pins[i];auto* entry=base+(steam?p.steam:p.gog);Need(Memory(entry,p.size,true));std::array<unsigned char,32> hash{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,entry,p.size,hash.data(),32)>=0);const auto* expected=steam?p.sh:p.gh;constexpr char hex[]="0123456789abcdef";for(unsigned n=0;n<hash.size();++n)Need(expected[n*2]==hex[hash[n]>>4]&&expected[n*2+1]==hex[hash[n]&15]);
   void* raw=nullptr;const auto full=std::string("gml_Script_")+p.name;Need(AurieSuccess(engine->GetNamedRoutinePointer(full.c_str(),&raw))&&Memory(raw,sizeof(CScript)));const auto* script=static_cast<CScript*>(raw);Need(ScriptName(script->m_Name,p.name)&&Memory(script->m_Functions,sizeof(YYGMLFuncs))&&ScriptName(script->m_Functions->m_Name,p.name)&&reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction)==entry);if(i==0)original=script->m_Functions->m_ScriptFunction;}}
 RValue Control(CInstance* actual){stage="actual_retired_host_controller";Need(authority&&actual);const auto id=authority->current.controller;const RValue key(id);Need(Flag(engine->CallBuiltin("instance_exists",{key}))&&Id(Member(key,"id"))==id);const auto object=engine->CallBuiltin("asset_get_index",{RValue("o_control")});Need(Id(object)==62&&Numeric(engine->CallBuiltin("instance_number",{object}))==1&&Id(Member(engine->CallBuiltin("instance_find",{object,RValue(0)}),"id"))==id&&Id(Member(key,"object_index"))==62);Need(Memory(actual,sizeof(CInstance)));RValue actualId;Need(AurieSuccess(engine->GetBuiltin("id",actual,NULL_INDEX,actualId))&&Id(actualId)==id);
  Need(Numeric(Global("totalbankrupt"))==1&&Numeric(Global("stonks_mp_native_world_ready"))==1&&Numeric(Member(key,"onlyload"))<0);const auto slot=Global("current_save_slot");Need(slot.m_Kind==VALUE_STRING&&slot.ToString()=="saveslot_"+std::to_string(authority->current.actor.slot));return key;}
 retiredcalendar::Clock Clock(const RValue& key){retiredcalendar::Clock out;out[0]=Copy(Global(ClockNames[0]));for(unsigned i=1;i<out.size();++i)out[i]=Copy(Member(key,ClockNames[i]));return out;}
 std::array<Number,8> Private(const RValue& key){std::array<Number,8> out;unsigned i=0;for(const auto* name:{"money","dolg","dohod","rashod","totalbankrupt"})out[i++]=Copy(Global(name));for(const auto* name:{"onlyload","newday","newday_charity"})out[i++]=Copy(Member(key,name));return out;}
 State Read(const RValue& key,const Registry& registry){stage="actual_upstream_public_inputs";State out;const auto count=UInt(Global("numberofcompany"));Need(count&&count<=MaxCompanies);for(unsigned j=0;j<ArrayNames.size();++j){auto array=Global(ArrayNames[j]);std::size_t n=0;Need(array.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(array,n))&&n<=MaxBacking&&n>=(j==3?8:count));out.arrays[j].reserve(n);for(std::size_t k=0;k<n;++k){RValue* item=nullptr;Need(AurieSuccess(engine->GetArrayEntry(array,k,item))&&item);out.arrays[j].push_back(Copy(*item));}}
  for(const auto& i:registry.issuers){Need(i.slot<count);const auto generation=detail::Numeric(out.arrays[5][i.slot]);Need(generation&&*generation==static_cast<double>(i.generation));}
  out.scalars={Copy(Global("rynochek")),Copy(Global("trend")),Copy(Global("player_compnumber"))};out.seenComp=Copy(Member(key,"hype_seen_comp"));out.seenValue=Copy(Member(key,"hype_seen_val"));return out;}
};
NativeRetiredCompanyPrice::NativeRetiredCompanyPrice(YYTKInterface* engine,bool steam,Callbacks callbacks,bool enabled):impl_(std::make_unique<Impl>()){impl_->engine=engine;impl_->steam=steam;impl_->callbacks=std::move(callbacks);impl_->optIn=enabled;}
NativeRetiredCompanyPrice::~NativeRetiredCompanyPrice(){if(!CanShutdown())impl_.release();}
bool NativeRetiredCompanyPrice::Bind(DWORD thread,std::uint64_t previous){auto& s=*impl_;if(!s.optIn||!s.engine||!thread||thread!=GetCurrentThreadId()||s.thread||s.running||!s.callbacks.currentAuthority)return false;try{const auto a=s.callbacks.currentAuthority();Need(a&&retiredcalendar::detail::ValidAuthority(*a)&&a->current.edition==(s.steam?hostopening::Edition::Steam:hostopening::Edition::Gog));s.PinsNow();Need(s.order.Bind(a->current.actor.world,a->current.session,previous));s.authority=*a;s.thread=thread;s.stage="bound_partial_company_price_only";return true;}catch(...){return false;}}
Result NativeRetiredCompanyPrice::RunIssuer(CInstance* actual,const Key& issuer)noexcept{auto& s=*impl_;Result result;if(!s.optIn){result.code=Code::Disabled;return result;}if(!s.thread){result.code=Code::NotBound;return result;}if(!s.Thread()){result.code=Code::WrongThread;return result;}if(s.running||s.provider){result.code=Code::Busy;return result;}if(s.order.Faulted()){result.code=Code::Faulted;return result;}s.running=true;struct Leave{bool& b;~Leave(){b=false;}}leave{s.running};
 try{const auto lease=s.Current();s.PinsNow();const auto key=s.Control(actual);s.stage="calendar_after_assets_global_date_old";Need(s.Clock(key)==lease.day.afterAssets);const auto found=std::find_if(lease.registry.issuers.begin(),lease.registry.issuers.end(),[&](const auto& i){return i.id==issuer;});if(found==lease.registry.issuers.end()){result.code=Code::UnknownIssuer;result.stage="unknown_registered_issuer";return result;}
  const auto before=s.Read(key,lease.registry);const auto privateBefore=s.Private(key);const auto admission=s.order.Begin(lease.day,lease.registry,issuer);if(admission!=Code::Applied){result.code=admission;result.stage="ordered_issuer_day";return result;}
  Observation observation;observation.issuer=issuer;observation.slot=found->slot;observation.generation=found->generation;observation.daySequence=lease.day.sequence;observation.before=before.arrays[4][found->slot];
  RValue argument(static_cast<double>(found->slot)),output;RValue* args[]{&argument};s.stage="original_stockprice_daily_tick_once";
  result.code=detail::InvokeOnce(s.order,[&]{auto& returned=s.original(actual,actual,output,1,args);Need(&returned==&output&&output.m_Kind==VALUE_UNDEFINED);},[&]{const auto afterLease=s.Current();Need(afterLease.day==lease.day&&afterLease.registry==lease.registry);const auto control=s.Control(actual);Need(s.Clock(control)==lease.day.afterAssets&&s.Private(control)==privateBefore);const auto after=s.Read(control,lease.registry);
   Need(before.scalars==after.scalars);for(unsigned i=0;i<before.arrays.size();++i)if(i!=4)Need(before.arrays[i]==after.arrays[i]);Need(detail::PriceOnlyChange(before.arrays[4],after.arrays[4],found->slot));
   const auto selected=detail::Numeric(before.scalars[2]);if(!selected||*selected!=found->slot)Need(before.seenComp==after.seenComp&&before.seenValue==after.seenValue);else Need(detail::Numeric(after.seenComp)==std::optional<double>{static_cast<double>(found->slot)}&&after.seenValue==after.arrays[0][found->slot]);observation.after=after.arrays[4][found->slot];return true;});
  if(result.code==Code::Applied){observation.nativePriceFamilyApplied=true;result.observation=observation;s.stage="partial_native_price_family_applied";}else s.stage="native_price_unknown_effects_no_retry";result.stage=s.stage;return result;
 }catch(...){s.order.Fault();result.code=Code::Faulted;result.stage=s.stage;return result;}}
bool NativeRetiredCompanyPrice::CanShutdown()const noexcept{return !impl_->running&&!impl_->provider&&(!impl_->thread||impl_->Thread());}
#endif
const char* Name(Code c)noexcept{switch(c){
#define C(x) case Code::x:return #x
 C(Applied);C(Duplicate);C(Disabled);C(NotBound);C(WrongThread);C(WrongAuthority);C(WrongBoundary);C(UnknownIssuer);C(InvalidInput);C(Busy);C(Faulted);
#undef C
 }return "Faulted";}
}
