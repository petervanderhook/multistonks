#include "native-client-world.hpp"
#include "native-held-issuer-binding.hpp"
#include "native-market-availability.hpp"
#include "native-exact-exchange.hpp"
#include "../actor-context/native-calendar-observer.hpp"
#include "../day-transition/native-day-distance.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <set>

namespace stonks::clientworld {
namespace {
using namespace YYTK;using namespace Aurie;
struct Failure {Code code;};void Need(bool yes,Code code=Code::NativeShape){if(!yes)throw Failure{code};}
template<class T>bool Nonzero(const T& key){return std::any_of(key.begin(),key.end(),[](auto x){return x!=0;});}
bool ContextValid(const Context& c,bool guest){return Nonzero(c.world)&&Nonzero(c.session)&&c.connectionGeneration<=MaxExact&&(!guest||c.connectionGeneration);}
double Number(const RValue& v){Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);if(v.m_Kind==VALUE_INT64)Need(v.m_i64>=-static_cast<std::int64_t>(MaxExact)&&v.m_i64<=static_cast<std::int64_t>(MaxExact));const auto n=v.ToDouble();Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(MaxExact));return n;}
std::uint64_t Integer(const RValue& v){const auto n=Number(v);Need(n>=0&&std::floor(n)==n);return static_cast<std::uint64_t>(n);}
bool Flag(const RValue& v){if(v.m_Kind==VALUE_BOOL){const auto n=v.ToDouble();Need(n==0||n==1);return n==1;}const auto n=Integer(v);Need(n<=1);return n==1;}
bool Exists(YYTKInterface& e,const char* name){return Flag(e.CallBuiltin("variable_global_exists",{RValue(name)}));}
RValue Global(YYTKInterface& e,const char* name){Need(Exists(e,name));return e.CallBuiltin("variable_global_get",{RValue(name)});}
RValue Member(YYTKInterface& e,const RValue& self,const char* name){Need(Flag(e.CallBuiltin("variable_instance_exists",{self,RValue(name)})));return e.CallBuiltin("variable_instance_get",{self,RValue(name)});}
std::size_t Size(YYTKInterface& e,RValue& array){Need(array.m_Kind==VALUE_ARRAY);std::size_t n=0;Need(AurieSuccess(e.GetArraySize(array,n))&&n<=4096);return n;}
// Read only while the caller owns the array, never across a write. Copy an
// entry explicitly when it needs to outlive this read or become a new row.
const RValue& Entry(YYTKInterface& e,RValue& array,std::size_t i){RValue* v=nullptr;Need(AurieSuccess(e.GetArrayEntry(array,i,v))&&v);return *v;}
std::string Text(YYTKInterface& e,const RValue& v){Need(v.m_Kind==VALUE_STRING);const auto n=Integer(e.CallBuiltin("string_byte_length",{v}));Need(n<=MaxNameBytes);auto text=v.ToString();Need(text.size()==n&&text.find('\0')==text.npos);return text;}
RValue Control(YYTKInterface& e,std::int64_t expected,bool constructed=false,double constructedTimer=-2.0){const auto object=e.CallBuiltin("asset_get_index",{RValue("o_control")});Need(Integer(e.CallBuiltin("instance_number",{object}))==1,Code::ControllerUnavailable);auto self=e.CallBuiltin("instance_find",{object,RValue(0)});Need(Flag(e.CallBuiltin("instance_exists",{self})),Code::ControllerUnavailable);
 const auto id=Member(e,self,"id");const auto actual=id.m_Kind==VALUE_REF?id.ToInt64():static_cast<std::int64_t>(Integer(id));Need(actual==expected,Code::ControllerUnavailable);
 if(constructed){const auto type=Member(e,self,"object_index");Need(type.m_Kind==VALUE_REF||Integer(type)<=INT32_MAX,Code::ControllerUnavailable);Need(type.ToInt64()==object.ToInt64(),Code::ControllerUnavailable);
  Need(Number(Member(e,self,"__stonksmp_full_create_started"))==1&&Number(Member(e,self,"__stonksmp_full_create_returned"))==1,Code::ControllerUnavailable);
  Need(Number(Member(e,self,"onlyload"))==33&&Number(Member(e,self,"timer"))==constructedTimer&&Number(Global(e,"startmode"))==1&&Number(Member(e,self,"startgame2"))==1&&Number(Member(e,self,"newday"))==0,Code::ControllerUnavailable);
 }else Need(Number(Member(e,self,"onlyload"))<0,Code::ControllerUnavailable);return self;}
std::optional<RValue> Exchange(YYTKInterface& e){const auto found=gameplay::FindExactNativeExchange(e);Need(found.valid,Code::ControllerUnavailable);return found.instance;}
std::int64_t ExchangeId(YYTKInterface& e,const RValue& self){const auto value=Member(e,self,"id");const auto id=value.m_Kind==VALUE_REF?value.ToInt64():static_cast<std::int64_t>(Integer(value));Need(id>=0&&id<=INT32_MAX,Code::ControllerUnavailable);return id;}
Clock ReadClock(YYTKInterface& e,const RValue& self){Clock c;c.nativeDate=Number(Global(e,"mydata"));const auto date=Member(e,self,"mydatetime");c.nativeDateTime=Number(date);c.timer=Number(Member(e,self,"timer"));
 c.year=static_cast<unsigned>(Integer(e.CallBuiltin("date_get_year",{date})));c.month=static_cast<unsigned>(Integer(e.CallBuiltin("date_get_month",{date})));c.day=static_cast<unsigned>(Integer(e.CallBuiltin("date_get_day",{date})));c.weekday=static_cast<unsigned>(Integer(e.CallBuiltin("date_get_weekday",{date})));c.hour=static_cast<unsigned>(Integer(e.CallBuiltin("date_get_hour",{date})));c.marketClosed=Flag(Member(e,self,"holyday"))?1u:0u;return c;}
void CheckClock(YYTKInterface& e,const Clock& c){for(const auto date:{c.nativeDate,c.nativeDateTime}){const auto value=RValue(date);Need(Integer(e.CallBuiltin("date_get_year",{value}))==c.year&&Integer(e.CallBuiltin("date_get_month",{value}))==c.month&&Integer(e.CallBuiltin("date_get_day",{value}))==c.day,Code::InvalidInput);}
 const auto value=RValue(c.nativeDateTime);Need(Integer(e.CallBuiltin("date_get_weekday",{value}))==c.weekday&&Integer(e.CallBuiltin("date_get_hour",{value}))==c.hour,Code::InvalidInput);}
std::int64_t Day(const Clock& c){const auto y=static_cast<std::int64_t>(c.year)-1;std::int64_t day=365*y+y/4-y/100+y/400;constexpr unsigned months[]{31,28,31,30,31,30,31,31,30,31,30,31};for(unsigned m=1;m<c.month;++m)day+=months[m-1]+(m==2&&c.year%4==0&&(c.year%100!=0||c.year%400==0)?1:0);return day+c.day;}
// weekd is a localized UI cache. Native Create initializes weekd_epoch=-1;
// early Step refreshes weekd from the actual mydatetime when lang_epoch differs.
// A mirrored day does not enter the native day-advance branch that normally
// refreshes that cache. Invalidate its UI epoch separately from the numeric
// mymonth/myweekday/myday caches: original Step derives those from mydatetime
// before Other10. They are current-date caches, not private settlement counters.
// No private annual/monthly/loan bookkeeping is mirrored here.
bool RefreshWeekdayCache(const Clock& actual,const Clock& incoming,bool firstFrame)noexcept{
 return firstFrame||actual.year!=incoming.year||actual.month!=incoming.month||actual.day!=incoming.day;
}
// These are the COMPLETE write targets of this adapter. Company holdings,
// cash/debt, traits, contacts, inventories and native save fields are excluded.
constexpr std::array<const char*,9> CompanyArrays{"company_name","company_number_a","company_stockprice","company_price","company_liq","company_limit_kil","company_rezerv","company_points","company_char"};
// Native saved arrays read by the company-day body. Some are private: inspect
// capacity only, never import their contents from another character. These
// names are compiled locally and cannot be selected by a network packet.
constexpr std::array CompanyDayLocalArrays{
 "company_day_sold","company_day_sold_fca","company_daily_dohod","company_daily_history",
 "company_limit_kil_perk","company_days_after_yakuza","company_days_without_buy",
 "company_predupr_bankrupt","company_days_without","company_oldnumber_a","company_oldstockprice",
 "company_checkdays","company_tyzhden","company_limit","company_control","company_dohod2",
 "company_field","company_ac","company_short","company_profit",
 "company_hype","company_hype_effect","company_sovet","company_vsovete",
 "company_pending_shares","company_pending_own","company_profit_effect"};
constexpr const char* CompanyGenerations="stonks_mp_native_company_generations";
bool ScalarEqual(YYTKInterface& e,const RValue& a,const RValue& b){if(a.m_Kind!=b.m_Kind)return false;switch(a.m_Kind){case VALUE_REAL:return std::bit_cast<std::uint64_t>(a.m_Real)==std::bit_cast<std::uint64_t>(b.m_Real);case VALUE_INT32:return a.m_i32==b.m_i32;case VALUE_INT64:return a.m_i64==b.m_i64;case VALUE_STRING:return Text(e,a)==Text(e,b);case VALUE_UNDEFINED:return true;case VALUE_BOOL:return Flag(a)==Flag(b);default:return false;}}
bool Equal(YYTKInterface& e,RValue a,RValue b,unsigned depth=0){
 if(a.m_Kind!=VALUE_ARRAY)return ScalarEqual(e,a,b);
 if(b.m_Kind!=VALUE_ARRAY||depth>=2)return false;
 const auto n=Size(e,a);if(Size(e,b)!=n)return false;
 for(std::size_t i=0;i<n;++i){
  const auto& left=Entry(e,a,i);
  const auto& right=Entry(e,b,i);
  // Keep owning handles for nested arrays. Scalar cells need no pair of
  // engine copy/free calls for every preflight and readback.
  if(left.m_Kind==VALUE_ARRAY){
   if(!Equal(e,left,right,depth+1))return false;
  }else if(!ScalarEqual(e,left,right))return false;
 }
 return true;
}
// Validate(snapshot) guarantees dense, ordered slots. The live prefix is
// replaced in full, so copying it (especially the nested company_char rows)
// only allocates arrays we immediately throw away. Keep the native tail and
// the original rollback array. Preflight still checks the complete old shape.
RValue PrepareColumn(YYTKInterface& e,RValue before,std::size_t live,bool rows=false){
 const auto n=Size(e,before),size=std::max(n,live);Need(live<=MaxCompanies);
 auto after=e.CallBuiltin("array_create",{RValue(static_cast<double>(size)),RValue(0.0)});
 Need(Size(e,after)==size);
 for(std::size_t i=0;i<n;++i){
  if(i<live){
   // The other columns must never contain arrays. Equal() checks all
   // supported scalar kinds, strings and nested row contents before commit.
   Need(rows||Entry(e,before,i).m_Kind!=VALUE_ARRAY);
   continue;
  }
  auto value=Entry(e,before,i);
  if(rows&&value.m_Kind==VALUE_ARRAY)value=PrepareColumn(e,value,0);
  else Need(ScalarEqual(e,value,value));
  RValue* to=nullptr;Need(AurieSuccess(e.GetArrayEntry(after,i,to))&&to);*to=value;
 }
 return after;
}
struct Write {bool instance=false;RValue name,before,after;std::optional<RValue> target={};};
void Set(YYTKInterface& e,const RValue& self,const Write& write,bool restore){const auto& value=restore?write.before:write.after;const auto& target=write.target?*write.target:self;if(write.instance)e.CallBuiltin("variable_instance_set",{target,write.name,value});else e.CallBuiltin("variable_global_set",{write.name,value});}
RValue Get(YYTKInterface& e,const RValue& self,const Write& write){return write.instance?e.CallBuiltin("variable_instance_get",{write.target?*write.target:self,write.name}):e.CallBuiltin("variable_global_get",{write.name});}
}
NativeClientWorld::NativeClientWorld(YYTKInterface* engine,bool steam,actorcontext::calendar::NativeCalendarObserver* calendar):engine_(engine),steam_(steam),calendar_(calendar){}
std::optional<Clock> GuestClock(YYTK::YYTKInterface& engine,const Clock& host)noexcept{
 try{
  try{CheckClock(engine,host);return host;}catch(const Failure& f){if(f.code!=Code::InvalidInput)return {};}
  // Convert only the native clock. Never rewrite the authenticated frame,
  // journal, property catalog, or transaction date on the wire.
  const auto midnight=Number(engine.CallBuiltin("date_create_datetime",{
   YYTK::RValue(static_cast<int>(host.year)),YYTK::RValue(static_cast<int>(host.month)),
   YYTK::RValue(static_cast<int>(host.day)),YYTK::RValue(0),YYTK::RValue(0),YYTK::RValue(0)}));
  const auto date=detail::LocalMidnight(host.nativeDate,detail::CivilDay(host.year,host.month,host.day),midnight);
  if(!date)return {};
  Clock local=host;
  local.nativeDate=*date;
  local.nativeDateTime=*date+(host.nativeDateTime-host.nativeDate);
  CheckClock(engine,local);
  return local;
 }catch(...){return {};}
}
Result NativeClientWorld::CheckLocalDayCapacity()noexcept{Result out;out.stage="company_day_capacity";
 try{Need(thread_&&thread_==GetCurrentThreadId(),Code::WrongThread);Need(bound_&&guest_&&!running_&&!faulted_,Code::WrongBinding);Control(*engine_,controller_);
  const auto count=Integer(Global(*engine_,"numberofcompany"));Need(count>=1&&count<=MaxCompanies);
  for(const auto* name:CompanyArrays){out.stage=name;auto value=Global(*engine_,name);Need(Size(*engine_,value)>=count);}
  for(const auto* name:CompanyDayLocalArrays){out.stage=name;auto value=Global(*engine_,name);Need(Size(*engine_,value)>=count);}
  out.code=Code::Captured;out.stage="company_day_capacity_ready";
 }catch(const Failure& f){out.code=f.code;}catch(...){out.code=Code::Unavailable;}return out;}
bool NativeClientWorld::BindEngineThread(DWORD thread)noexcept{if(!engine_||!thread||thread!=GetCurrentThreadId()||running_||(thread_&&thread_!=thread))return false;thread_=thread;return true;}
bool NativeClientWorld::BindHost(const Context& c,std::int64_t controller)noexcept{if(!thread_||thread_!=GetCurrentThreadId()||running_||bound_||!ContextValid(c,false)||controller<0||controller>static_cast<std::int64_t>(MaxExact))return false;try{Control(*engine_,controller);context_=c;controller_=controller;bound_=true;guest_=false;return true;}catch(...){return false;}}
bool NativeClientWorld::BindGuest(const Context& c,std::int64_t controller,bool verified,bool returning)noexcept{if(!thread_||thread_!=GetCurrentThreadId()||running_||bound_||!ContextValid(c,true)||controller<0||controller>static_cast<std::int64_t>(MaxExact))return false;try{Control(*engine_,controller);context_=c;controller_=controller;bound_=guest_=true;existingIssuerBindingsVerified_=verified;returningCharacter_=returning;return true;}catch(...){return false;}}
bool NativeClientWorld::BindConstructedGuest(const Context& c,std::int64_t controller)noexcept{if(!thread_||thread_!=GetCurrentThreadId()||running_||bound_||constructedPermissionClosed_||hasAttemptedGuestWrite_||hasAppliedGuestFrame_||!ContextValid(c,true)||controller<0||controller>static_cast<std::int64_t>(MaxExact))return false;try{Control(*engine_,controller,true);context_=c;controller_=controller;bound_=guest_=constructedGuest_=true;existingIssuerBindingsVerified_=returningCharacter_=false;return true;}catch(...){return false;}}
std::optional<Snapshot> NativeClientWorld::ReadHost(std::uint64_t sequence,std::uint64_t revision,Result* status)noexcept{Result out;out.stage="host_thread";try{Need(thread_&&thread_==GetCurrentThreadId(),Code::WrongThread);Need(bound_&&!guest_&&!running_&&!faulted_,Code::WrongBinding);running_=true;struct Leave{bool& value;~Leave(){value=false;}}leave{running_};out.stage="host_controller";auto self=Control(*engine_,controller_);Snapshot s;s.world=context_.world;s.session=context_.session;s.sequence=sequence;s.economicRevision=revision;out.stage="host_clock";s.clock=ReadClock(*engine_,self);CheckClock(*engine_,s.clock);
 if(calendar_){out.stage="host_canonical_calendar_pending";const auto observed=calendar_->Read(controller_);Need(observed.has_value(),Code::Unavailable);s.clock.marketClosed=detail::MarketWeekendClosed(s.clock.year,s.clock.month,s.clock.day)?1u:0u;}
 out.stage="host_indicators";s.market=Number(Global(*engine_,"rynochek"));s.trend=Number(Global(*engine_,"trend"));s.cpiRate=Number(Global(*engine_,"cpi_rate"));s.incomeTax=Number(Global(*engine_,"nalog"));const auto count=Integer(Global(*engine_,"numberofcompany"));Need(count>=1&&count<=MaxCompanies);std::vector<RValue> arrays;for(const auto* name:CompanyArrays){arrays.push_back(Global(*engine_,name));Need(Size(*engine_,arrays.back())>=count);}auto generations=Global(*engine_,CompanyGenerations);Need(Size(*engine_,generations)>=count);out.stage="host_companies";
 for(unsigned i=0;i<count;++i){Company c;c.slot=i;out.stage="host_company_name";c.name=Text(*engine_,Entry(*engine_,arrays[0],i));out.stage="host_company_issued";c.issued=Integer(Entry(*engine_,arrays[1],i));out.stage="host_company_capitalization";c.capitalization=Number(Entry(*engine_,arrays[2],i));out.stage="host_company_reported_price";c.reportedPrice=Number(Entry(*engine_,arrays[3],i));out.stage="host_company_liquidation";c.liquidation=Number(Entry(*engine_,arrays[4],i));out.stage="host_company_custody_base";c.custodyBase=Number(Entry(*engine_,arrays[5],i));out.stage="host_company_reserves";c.reserves=Number(Entry(*engine_,arrays[6],i));out.stage="host_company_points";c.points=Number(Entry(*engine_,arrays[7],i));out.stage="host_company_character_row";auto attributes=Entry(*engine_,arrays[8],i);const auto cells=Size(*engine_,attributes);Need(cells>=1&&cells<=MaxCharacterCells);for(std::size_t k=0;k<cells;++k){out.stage="host_company_character_cell";const auto value=Entry(*engine_,attributes,k);CharacterCell cell;if(value.m_Kind==VALUE_STRING){cell.text=true;cell.value=Text(*engine_,value);Need(cell.value.size()<=MaxCharacterTextBytes);}else cell.number=value.m_Kind==VALUE_BOOL?(Flag(value)?1.0:0.0):Number(value);c.character.push_back(std::move(cell));}out.stage="host_company_generation";c.generation=Integer(Entry(*engine_,generations,i));s.companies.push_back(std::move(c));}out.stage="host_validation";Need(Validate(s));Control(*engine_,controller_);out.code=Code::Captured;out.stage="host_complete";if(status)*status=out;return s;
 }catch(const Failure& f){out.code=f.code;}catch(...){out.code=Code::Unavailable;}if(status)*status=out;return {};}
Result NativeClientWorld::ApplyHost(const Context& source,const Snapshot& s)noexcept{struct Lease{bool& running;bool owns=false;~Lease(){if(owns)running=false;}}lease{running_};Result out;out.stage="guest_thread";std::vector<Write> plan;std::optional<RValue> control;std::size_t attempted=0;
 try{Need(thread_&&thread_==GetCurrentThreadId(),Code::WrongThread);Need(bound_&&guest_&&source==context_&&s.world==context_.world&&s.session==context_.session&&!running_,Code::WrongBinding);Need(!faulted_,Code::Faulted);Need(Validate(s),Code::InvalidInput);
  if(last_&&s.sequence<=last_->sequence){const auto incoming=Encode(s),old=Encode(*last_);out.code=s.sequence==last_->sequence&&incoming&&old&&*incoming==*old?Code::Duplicate:Code::Stale;return out;}
  running_=true;lease.owns=true;Snapshot next=s;out.stage="guest_controller";control=Control(*engine_,controller_,constructedGuest_);out.stage="guest_clock";CheckClock(*engine_,s.clock);const auto actualClock=ReadClock(*engine_,*control);const auto previous=last_?last_->clock:actualClock;Need(!last_||Day(s.clock)>=Day(previous),Code::Stale);
  // Native portfolio is local/private. Inspect only for issuer-generation
  // binding; NEVER export it or repair/regrant it through this shared mirror.
  out.stage="guest_generation_binding";auto generations=Global(*engine_,CompanyGenerations);Need(Size(*engine_,generations)>=s.companies.size());
  out.stage="guest_portfolio_binding";auto held=Global(*engine_,"company_ac");const auto holdings=Size(*engine_,held);Need(holdings>=s.companies.size());for(std::size_t i=0;i<holdings;++i){const auto quantity=Integer(Entry(*engine_,held,i));if(!quantity)continue;Need(i<s.companies.size(),Code::PrivatePortfolioBindingRequired);
   Need(detail::HeldIssuerGeneration(last_.has_value(),existingIssuerBindingsVerified_,
    last_?Integer(Entry(*engine_,generations,i)):0,
    last_&&i<last_->companies.size()?last_->companies[i].generation:0,s.companies[i].generation),Code::PrivatePortfolioBindingRequired);}
  // A private short can be the only exposure to this slot. Never attach
  // a saved debt to a new listing that has reused the company's index.
  out.stage="guest_short_binding";
  auto shorts=Global(*engine_,"company_short");
  Need(Size(*engine_,shorts)==MaxCompanies);
  std::optional<RValue> savedGenerations;
  for(std::size_t i=0;i<MaxCompanies;++i){
   if(!Integer(Entry(*engine_,shorts,i)))continue;
   Need(i<s.companies.size()&&!s.companies[i].name.empty()&&s.companies[i].generation,Code::PrivatePortfolioBindingRequired);
   if(!last_&&!savedGenerations){
    savedGenerations=Global(*engine_,"stonks_mp_saved_short_generations");
    Need(Size(*engine_,*savedGenerations)==MaxCompanies,Code::PrivatePortfolioBindingRequired);
   }
   const auto generation=Integer(Entry(*engine_,last_?generations:*savedGenerations,i));
   Need(generation==s.companies[i].generation&&(!last_||(i<last_->companies.size()&&last_->companies[i].generation==generation)),Code::PrivatePortfolioBindingRequired);
  }
  auto money=Global(*engine_,"money"),debt=Global(*engine_,"dolg");Number(money);Number(debt);
  out.stage="guest_preflight";plan.reserve(23);for(std::size_t column=0;column<CompanyArrays.size();++column){auto before=Global(*engine_,CompanyArrays[column]);
   // Reserve/points storage is natively sized to the initial company count. Keep
   // room for the actual host slots before a local native day can visit a new
   // issuer; only the host's actual existing companies receive live values.
   // The original array remains untouched until the guarded transaction.
   if(column<6)Need(Size(*engine_,before)>=s.companies.size());else Need(Size(*engine_,before)<=MaxCompanies);
   auto after=PrepareColumn(*engine_,before,s.companies.size(),column==8);for(const auto& c:s.companies){RValue* to=nullptr;Need(AurieSuccess(engine_->GetArrayEntry(after,c.slot,to))&&to);switch(column){case 0:*to=RValue(c.name);break;case 1:*to=RValue(static_cast<double>(c.issued));break;case 2:*to=RValue(c.capitalization);break;case 3:*to=RValue(c.reportedPrice);break;case 4:*to=RValue(c.liquidation);break;case 5:*to=RValue(c.custodyBase);break;case 6:*to=RValue(c.reserves);break;case 7:*to=RValue(c.points);break;default:{auto row=engine_->CallBuiltin("array_create",{RValue(static_cast<double>(c.character.size())),RValue(0.0)});Need(Size(*engine_,row)==c.character.size());for(std::size_t k=0;k<c.character.size();++k){RValue* cell=nullptr;Need(AurieSuccess(engine_->GetArrayEntry(row,k,cell))&&cell);*cell=c.character[k].text?RValue(c.character[k].value):RValue(c.character[k].number);}*to=row;break;}}}plan.push_back({false,RValue(CompanyArrays[column]),before,after});}
  // Refuse the count change BEFORE any write if another native company array
  // is too short. Do not pad an unknown/private field with fabricated values.
  for(const auto* name:CompanyDayLocalArrays){out.stage=name;auto value=Global(*engine_,name);Need(Size(*engine_,value)>=s.companies.size());}
  // Current issuer identities commit and roll back with the company columns.
  // The caller authenticates the snapshot; these values grant no host role.
  out.stage="guest_generation_plan";auto nextGenerations=PrepareColumn(*engine_,generations,s.companies.size());
  for(const auto& c:s.companies){RValue* to=nullptr;Need(AurieSuccess(engine_->GetArrayEntry(nextGenerations,c.slot,to))&&to);*to=RValue(static_cast<double>(c.generation));}
  plan.push_back({false,RValue(CompanyGenerations),generations,nextGenerations});
  const auto global=[&](const char* name,double value){plan.push_back({false,RValue(name),Global(*engine_,name),RValue(value)});};
  global("mydata",s.clock.nativeDate);global("numberofcompany",static_cast<double>(s.companies.size()));global("rynochek",s.market);global("trend",s.trend);global("cpi_rate",s.cpiRate);
  // A legacy checkpoint has no tax field. Preserve its native rate until the first live snapshot.
  if(s.schema==Schema)global("nalog",s.incomeTax);
  for(const auto& [name,value]:std::array<std::pair<const char*,double>,5>{{{"mydatetime",s.clock.nativeDateTime},{"timer",s.clock.timer},{"mymonth",static_cast<double>(s.clock.month)},{"myweekday",static_cast<double>(s.clock.weekday)},{"myday",static_cast<double>(s.clock.day)}}})plan.push_back({true,RValue(name),Member(*engine_,*control,name),RValue(value)});
  if(RefreshWeekdayCache(actualClock,s.clock,!last_)){
   out.stage="guest_weekday_epoch_read";auto before=Member(*engine_,*control,"weekd_epoch");Number(before);
   plan.push_back({true,RValue("weekd_epoch"),before,RValue(-1.0)});
  }
  out.stage="guest_private_work_availability";const auto work=gameplay::NativeWorkUnavailable(Global(*engine_,"parttimework_days"),s.clock.weekday);Need(work.has_value());
  const bool personalClosed=s.clock.marketClosed||*work;
  out.stage="guest_control_holyday";const auto closed=RValue(personalClosed?1.0:0.0);auto beforeClosed=Member(*engine_,*control,"holyday");Flag(beforeClosed);plan.push_back({true,RValue("holyday"),beforeClosed,closed});
  out.stage="guest_exchange_lookup";const auto exchange=Exchange(*engine_);out.stage="guest_exchange_lookup_complete";std::int64_t observedExchangeId=-1;
  if(exchange){out.stage="guest_exchange_holyday_read";auto before=Member(*engine_,*exchange,"holyday");out.stage="guest_exchange_holyday_flag";Flag(before);out.stage="guest_exchange_ban_read";const auto ban=Global(*engine_,"insader_zaborona");out.stage=ban.m_Kind==VALUE_BOOL?"guest_exchange_ban_bool":"guest_exchange_ban_number";const auto privateBan=Number(ban);out.stage="guest_exchange_plan";const auto uiClosed=RValue(personalClosed||privateBan==1?1.0:0.0);plan.push_back({true,RValue("holyday"),before,uiClosed,*exchange});
   observedExchangeId=ExchangeId(*engine_,*exchange);out.stage="guest_exchange_day_timeout";
   auto timeout=Member(*engine_,*exchange,"timeout");Need(timeout.m_Kind==VALUE_REAL);
   const auto reset=gameplay::detail::ResetExchangeTimeout(last_.has_value()&&exchangeDayId_>=0,exchangeDayId_,exchangeDay_,observedExchangeId,Day(actualClock),Day(previous),Day(s.clock),timeout.m_Real);Need(reset.has_value());
   if(*reset)plan.push_back({true,RValue("timeout"),timeout,RValue(0.0),*exchange});
   // Native Create copies the local controller's calendar reason once. Both
   // exchange readers only render it; canonical status comes from our drawer.
   // Clear this stale presentation cache, preserving the schedule and personal restrictions.
   out.stage="guest_exchange_reason_read";auto beforeReason=Member(*engine_,*exchange,"prichina");Need(beforeReason.m_Kind==VALUE_STRING);
   plan.push_back({true,RValue("prichina"),beforeReason,RValue(""),*exchange});
  }
  out.stage="guest_target_preflight";for(const auto& write:plan){if(write.target)out.stage="guest_exchange_preflight";Need(Equal(*engine_,Get(*engine_,*control,write),write.before),Code::ApplyFailure);}
  if(exchange){const auto current=Exchange(*engine_);Need(current&&ExchangeId(*engine_,*current)==observedExchangeId,Code::ControllerUnavailable);}
  out.stage="guest_commit";for(const auto& write:plan){++attempted;hasAttemptedGuestWrite_=true;Set(*engine_,*control,write,false);++out.fieldsWritten;}
  out.stage="guest_readback";for(auto& write:plan){if(write.target)out.stage="guest_exchange_readback";Need(Equal(*engine_,Get(*engine_,*control,write),write.after),Code::ApplyFailure);}Control(*engine_,controller_,constructedGuest_,s.clock.timer);
  if(exchange){const auto current=Exchange(*engine_);Need(current&&ExchangeId(*engine_,*current)==observedExchangeId,Code::ControllerUnavailable);}
  out.stage="guest_private_unchanged";Need(Equal(*engine_,money,Global(*engine_,"money"))&&Equal(*engine_,debt,Global(*engine_,"dolg"))&&Equal(*engine_,held,Global(*engine_,"company_ac"))&&Equal(*engine_,shorts,Global(*engine_,"company_short")),Code::Faulted);
  const auto elapsed=Day(s.clock)-Day(previous);if((last_||returningCharacter_)&&elapsed>0)pendingPersonalDays_+=static_cast<std::uint64_t>(elapsed);last_=std::move(next);exchangeDayId_=observedExchangeId;exchangeDay_=observedExchangeId>=0?Day(s.clock):0;hasAppliedGuestFrame_=true;if(constructedGuest_){constructedPermissionClosed_=true;constructedGuest_=false;}out.code=Code::Applied;out.stage="guest_complete";return out;
 }catch(const Failure& f){out.code=f.code;}catch(...){out.code=Code::Unavailable;}
 if(attempted&&control){bool restored=true;for(std::size_t i=attempted;i>0;--i)try{Set(*engine_,*control,plan[i-1],true);}catch(...){restored=false;}for(std::size_t i=0;i<attempted;++i)try{if(!Equal(*engine_,Get(*engine_,*control,plan[i]),plan[i].before))restored=false;}catch(...){restored=false;}out.rolledBack=restored;if(!restored){out.code=Code::Faulted;out.stage="guest_rollback_failed";}faulted_=true;}
 if(constructedGuest_&&(attempted||faulted_||out.code==Code::Faulted)){constructedPermissionClosed_=true;constructedGuest_=false;}
 return out;
}
void NativeClientWorld::Reset()noexcept{if(!thread_||thread_!=GetCurrentThreadId()||running_)return;bound_=guest_=faulted_=existingIssuerBindingsVerified_=returningCharacter_=constructedGuest_=false;controller_=-1;context_={};last_.reset();pendingPersonalDays_=0;exchangeDayId_=-1;exchangeDay_=0;}
bool NativeClientWorld::GuestBound()const noexcept{return bound_&&guest_;}
bool NativeClientWorld::HasAppliedGuestFrame()const noexcept{return hasAppliedGuestFrame_;}
bool NativeClientWorld::HasAttemptedGuestWrite()const noexcept{return hasAttemptedGuestWrite_;}
bool NativeClientWorld::SuppressIndependentClock(std::int64_t controller)const noexcept{return bound_&&guest_&&controller==controller_;}
bool NativeClientWorld::SuppressIndependentSettlement(std::int64_t controller)const noexcept{return SuppressIndependentClock(controller);}
std::uint64_t NativeClientWorld::PendingPersonalDays()const noexcept{return pendingPersonalDays_;}
std::uint64_t NativeClientWorld::LastSequence()const noexcept{return last_?last_->sequence:0;}
bool NativeClientWorld::Faulted()const noexcept{return faulted_;}
}
