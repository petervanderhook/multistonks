#include "native-guest-day-host.hpp"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <set>

namespace stonks::guestday {
namespace {
using namespace YYTK;using namespace Aurie;
constexpr auto Max=hostopening::MaxExactId;
constexpr std::array<const char*,32> Names{{
 "building_price","building_sprite","building_rare","building_class","building_mnozh",
 "building_buyed","building_type","building_com","building_bukva","building_rooms",
 "building_size","building_image","building_komfort",
 "cars_buyed","cars_type","cars_name_brand","cars_name_model","cars_sprite","cars_komfort",
 "cars_image","cars_condition","cars_price","investment_info","investment_buyed","investment_size",
 "art_market_rarity","art_market_price","art_market_base_price","art_market_sprite","art_market_frame",
 "art_market_available","art_market_special"
}};
static_assert(Names.size()==static_cast<unsigned>(ListingField::Count));
struct Failure {HostReadCode code;UnavailableReason reason=UnavailableReason::InvalidData;};
void Need(bool b,HostReadCode code=HostReadCode::Unsupported,UnavailableReason why=UnavailableReason::InvalidData){if(!b)throw Failure{code,why};}
template<class T>bool Nonzero(const T& key){return std::any_of(key.begin(),key.end(),[](auto b){return b!=0;});}
bool Binding(const HostBinding& b){return Nonzero(b.world)&&Nonzero(b.session)&&Nonzero(b.host)&&b.configurationRevision&&b.configurationRevision<=Max&&b.controller>=0&&b.controller<=INT32_MAX;}
bool Civil(CivilDay d){using namespace std::chrono;return d.year>=1900&&d.year<=9999&&year_month_day{year{static_cast<int>(d.year)},month{d.month},day{d.day}}.ok();}
bool Next(CivilDay a,CivilDay b){using namespace std::chrono;return Civil(a)&&Civil(b)&&sys_days{year{static_cast<int>(b.year)}/month{b.month}/day{b.day}}-sys_days{year{static_cast<int>(a.year)}/month{a.month}/day{a.day}}==days{1};}
CivilDay Day(const HostListingDay& d){return {d.shared.clock.year,d.shared.clock.month,d.shared.clock.day};}
bool Less(std::string_view a,std::string_view b){return std::lexicographical_compare(a.begin(),a.end(),b.begin(),b.end(),[](char x,char y){return static_cast<unsigned char>(x)<static_cast<unsigned char>(y);});}
bool Utf8(std::string_view s){for(std::size_t i=0;i<s.size();){const auto c=static_cast<unsigned char>(s[i++]);if(!c)return false;if(c<128)continue;unsigned rest=0;std::uint32_t n=0,minimum=0;if(c>=0xc2&&c<=0xdf){rest=1;n=c&31;minimum=0x80;}else if(c>=0xe0&&c<=0xef){rest=2;n=c&15;minimum=0x800;}else if(c>=0xf0&&c<=0xf4){rest=3;n=c&7;minimum=0x10000;}else return false;if(rest>s.size()-i)return false;while(rest--){const auto b=static_cast<unsigned char>(s[i++]);if((b&0xc0)!=0x80)return false;n=(n<<6)|(b&63);}if(n<minimum||n>0x10ffff||(n>=0xd800&&n<=0xdfff))return false;}return true;}
struct Budget {
 std::size_t nodes=0,bytes=0;
 void Count(std::size_t amount){Need(amount<=MaxFrameBytes-bytes,HostReadCode::Limit,UnavailableReason::Limit);bytes+=amount;}
 void Data(const Value& v,unsigned depth=0){Need(depth<=MaxFrameDepth&&++nodes<=MaxFrameNodes,HostReadCode::Limit,UnavailableReason::Limit);Count(9);switch(v.data.index()){
 case 0:case 1:case 2:case 3:return;
 case 4:Need(std::isfinite(std::get<double>(v.data)));return;
 case 5:{const auto& s=std::get<std::string>(v.data);Need(s.size()<=4096&&Utf8(s));Count(s.size());return;}
 case 6:{const auto& a=std::get<Value::Array>(v.data);Need(a.size()<=MaxRows,HostReadCode::Limit,UnavailableReason::Limit);for(const auto& x:a)Data(x,depth+1);return;}
 case 7:{const auto& a=std::get<Value::Object>(v.data);Need(a.size()<=MaxRows,HostReadCode::Limit,UnavailableReason::Limit);std::string_view last;bool first=true;for(const auto& [k,x]:a){Need(!k.empty()&&k.size()<=96&&Utf8(k)&&(first||Less(last,k)));Count(k.size()+8);last=k;first=false;Data(x,depth+1);}return;}
 default:throw Failure{HostReadCode::Unsupported};}}
};
bool Exact(const Value& a,const Value& b){if(a.data.index()!=b.data.index())return false;switch(a.data.index()){
 case 4:return std::bit_cast<std::uint64_t>(std::get<double>(a.data))==std::bit_cast<std::uint64_t>(std::get<double>(b.data));
 case 6:{const auto& x=std::get<Value::Array>(a.data);const auto& y=std::get<Value::Array>(b.data);if(x.size()!=y.size())return false;for(std::size_t i=0;i<x.size();++i)if(!Exact(x[i],y[i]))return false;return true;}
 case 7:{const auto& x=std::get<Value::Object>(a.data);const auto& y=std::get<Value::Object>(b.data);if(x.size()!=y.size())return false;for(std::size_t i=0;i<x.size();++i)if(x[i].first!=y[i].first||!Exact(x[i].second,y[i].second))return false;return true;}
 default:return a==b;}}
bool Readable(const void* p,std::size_t n){auto at=reinterpret_cast<std::uintptr_t>(p);if(!at||!n||n>UINTPTR_MAX-at)return false;const auto end=at+n;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;const auto access=m.Protect&255;if(access!=PAGE_READONLY&&access!=PAGE_READWRITE&&access!=PAGE_WRITECOPY&&access!=PAGE_EXECUTE_READ&&access!=PAGE_EXECUTE_READWRITE&&access!=PAGE_EXECUTE_WRITECOPY)return false;const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>at||m.RegionSize>UINTPTR_MAX-base||base+m.RegionSize<=at)return false;at=std::min(end,base+m.RegionSize);}return true;}
double Numeric(const RValue& v){Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);if(v.m_Kind==VALUE_INT64)Need(v.m_i64>=-static_cast<std::int64_t>(Max)&&v.m_i64<=static_cast<std::int64_t>(Max));const auto n=v.ToDouble();Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(Max));return n;}
bool Flag(const RValue& v){const auto n=v.m_Kind==VALUE_BOOL?v.ToDouble():Numeric(v);Need(n==0||n==1);return n==1;}
std::int64_t Id(const RValue& v){if(v.m_Kind!=VALUE_REF){const auto n=Numeric(v);Need(n>=0&&n<=INT32_MAX&&std::floor(n)==n);}const auto n=v.ToInt64();Need(n>=0&&n<=INT32_MAX);return n;}
struct Reader {
 YYTKInterface& engine;Budget budget;std::set<const void*> active;
 std::size_t Size(RValue& v){std::size_t n=0;Need(v.m_Kind==VALUE_ARRAY&&AurieSuccess(engine.GetArraySize(v,n)));Need(n<=MaxRows,HostReadCode::Limit,UnavailableReason::Limit);return n;}
 RValue Entry(RValue& v,std::size_t i){RValue* p=nullptr;Need(AurieSuccess(engine.GetArrayEntry(v,i,p))&&Readable(p,sizeof(*p)));return *p;}
 std::string String(const RValue& v,std::size_t max){Need(v.m_Kind==VALUE_STRING);const auto count=Numeric(engine.CallBuiltin("string_byte_length",{v}));Need(count>=0&&count<=static_cast<double>(max)&&std::floor(count)==count,HostReadCode::Limit,UnavailableReason::Limit);const auto n=static_cast<std::size_t>(count);const auto* p=v.ToCString();Need(Readable(p,n+1)&&p[n]==0&&!std::memchr(p,0,n));std::string out(p,n);Need(Utf8(out));budget.Count(n);return out;}
 Value Copy(RValue v,unsigned depth=0){Need(depth<=MaxFrameDepth&&++budget.nodes<=MaxFrameNodes,HostReadCode::Limit,UnavailableReason::Limit);budget.Count(9);Value out;switch(v.m_Kind){
 case VALUE_NULL:out.data=std::monostate{};return out;
 case VALUE_BOOL:{const auto n=v.ToDouble();Need(n==0||n==1);out.data=n==1;return out;}
 case VALUE_INT32:out.data=v.m_i32;return out;case VALUE_INT64:out.data=v.m_i64;return out;
 case VALUE_REAL:Need(std::isfinite(v.m_Real));out.data=v.m_Real;return out;
 case VALUE_STRING:out.data=String(v,4096);return out;
 case VALUE_ARRAY:case VALUE_OBJECT:break;
 default:throw Failure{HostReadCode::Unsupported,UnavailableReason::UnsupportedKind};}
 const void* identity=v.m_Pointer;Need(identity&&active.insert(identity).second);struct Pop{std::set<const void*>& set;const void* p;~Pop(){set.erase(p);}}pop{active,identity};
 if(v.m_Kind==VALUE_ARRAY){Value::Array a;const auto n=Size(v);a.reserve(n);for(std::size_t i=0;i<n;++i)a.push_back(Copy(Entry(v,i),depth+1));out.data=std::move(a);return out;}
 Need(Flag(engine.CallBuiltin("is_struct",{v})));auto names=engine.CallBuiltin("variable_struct_get_names",{v});const auto n=Size(names);Value::Object fields;std::set<std::string> unique;for(std::size_t i=0;i<n;++i){auto name=Entry(names,i);auto key=String(name,96);Need(!key.empty()&&unique.insert(key).second);auto child=engine.CallBuiltin("variable_struct_get",{v,name});fields.emplace_back(std::move(key),Copy(child,depth+1));}
 std::sort(fields.begin(),fields.end(),[](const auto& a,const auto& b){return Less(a.first,b.first);});out.data=std::move(fields);return out;
 }
};
}
const char* detail::ListingGlobal(ListingField field)noexcept{const auto n=static_cast<unsigned>(field);return n<Names.size()?Names[n]:nullptr;}
bool detail::ValidateHostDay(const HostListingDay& d)noexcept{try{Need(Binding(d.binding)&&d.sequence&&d.sequence<=Max&&d.previousSequence<Max&&d.sequence==d.previousSequence+1&&clientworld::Validate(d.shared)&&d.shared.world==d.binding.world&&d.shared.session==d.binding.session&&Civil(Day(d)));Need(!d.completePersonalDay&&!d.localPerkListingSemanticsComplete&&!d.nativeSaveCouplingComplete);for(auto n:d.listingGenerations)Need(n<=Max);std::array<bool,32> seen{};Budget budget;const auto shared=clientworld::Encode(d.shared);Need(shared.has_value());budget.Count(shared->size()+181+d.listings.size()*8);unsigned previous=0;bool first=true;for(const auto& f:d.listings){const auto n=static_cast<unsigned>(f.id);Need(n<seen.size()&&!seen[n]&&(first||n>previous));first=false;previous=n;seen[n]=true;budget.Data(f.data);}first=true;for(const auto& u:d.unavailable){const auto n=static_cast<unsigned>(u.field);Need(n<seen.size()&&!seen[n]&&(first||n>previous)&&static_cast<unsigned>(u.reason)<=static_cast<unsigned>(UnavailableReason::InvalidData)&&u.nativeKind>=-1&&u.nativeKind<=255);first=false;previous=n;seen[n]=true;}Need(std::all_of(seen.begin(),seen.end(),[](bool x){return x;}));return true;}catch(...){return false;}}
bool detail::SameHostDayData(const HostListingDay& a,const HostListingDay& b)noexcept{try{if(!ValidateHostDay(a)||!ValidateHostDay(b)||a.binding!=b.binding||a.sequence!=b.sequence||a.previousSequence!=b.previousSequence||a.listingGenerations!=b.listingGenerations||a.unavailable!=b.unavailable||clientworld::Encode(a.shared)!=clientworld::Encode(b.shared)||a.listings.size()!=b.listings.size())return false;for(std::size_t i=0;i<a.listings.size();++i)if(a.listings[i].id!=b.listings[i].id||!Exact(a.listings[i].data,b.listings[i].data))return false;return true;}catch(...){return false;}}
std::optional<DayFrame> AddressHostDay(const HostListingDay& d,const Source& guest)noexcept{try{if(!detail::ValidateHostDay(d)||guest.world!=d.binding.world||guest.session!=d.binding.session||guest.host!=d.binding.host||guest.configurationRevision!=d.binding.configurationRevision)return {};DayFrame f;f.source=guest;f.sequence=d.sequence;f.previousSequence=d.previousSequence;f.shared=d.shared;f.listingGenerations=d.listingGenerations;f.listings=d.listings;if(!Fingerprint(f))return {};return f;}catch(...){return {};}}
struct NativeHostDayReader::Impl {
 YYTKInterface* engine=nullptr;bool steam=false,optIn=false,running=false;DWORD thread=0;HostReadCallbacks callbacks;std::optional<HostBinding> binding;Watermark observed;std::optional<HostListingDay> last;
 bool OnThread()const{return thread&&thread==GetCurrentThreadId();}
 RValue Global(const char* name){Need(Flag(engine->CallBuiltin("variable_global_exists",{RValue(name)})),HostReadCode::Unsupported,UnavailableReason::Missing);return engine->CallBuiltin("variable_global_get",{RValue(name)});}
 RValue Member(const RValue& self,const char* name){Need(Flag(engine->CallBuiltin("variable_instance_exists",{self,RValue(name)})),HostReadCode::WrongBinding);return engine->CallBuiltin("variable_instance_get",{self,RValue(name)});}
 RValue Controller(CInstance* actual=nullptr){Need(OnThread()&&binding&&callbacks.currentHost,HostReadCode::WrongBinding);const auto current=callbacks.currentHost();Need(current&&*current==*binding,HostReadCode::WrongBinding);auto object=engine->CallBuiltin("asset_get_index",{RValue("o_control")});Need(Numeric(engine->CallBuiltin("instance_number",{object}))==1,HostReadCode::WrongBinding);auto self=engine->CallBuiltin("instance_find",{object,RValue(0)});Need(Flag(engine->CallBuiltin("instance_exists",{self}))&&Id(Member(self,"id"))==binding->controller&&Id(Member(self,"object_index"))==Id(object)&&Numeric(Member(self,"onlyload"))<0&&Numeric(Global("stonks_mp_native_world_ready"))==1,HostReadCode::WrongBinding);if(actual){Need(Readable(actual,sizeof(CInstance)),HostReadCode::WrongBoundary);RValue value(actual);Need(Id(Member(value,"id"))==binding->controller&&Id(Member(value,"object_index"))==Id(object),HostReadCode::WrongBoundary);}return self;}
 bool Boundary(CCode* code){constexpr char name[]="gml_Object_o_control_Other_10";if(!Readable(code,sizeof(*code))||!Readable(code->m_Functions,sizeof(YYGMLFuncs)))return false;const auto* n=code->GetName();auto* expected=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+(steam?0x1cc1350:0x1cc16d0);MEMORY_BASIC_INFORMATION memory{};return Readable(n,sizeof(name))&&!std::memcmp(n,name,sizeof(name))&&reinterpret_cast<void*>(code->m_Functions->m_CodeFunction)==expected&&VirtualQuery(expected,&memory,sizeof(memory))&&memory.Type==MEM_IMAGE&&memory.AllocationBase==GetModuleHandleW(nullptr);}
 HostListingDay Read(std::uint64_t sequence,std::uint64_t previous,const std::array<std::uint64_t,4>& generations){HostListingDay out;out.binding=*binding;out.sequence=sequence;out.previousSequence=previous;out.listingGenerations=generations;Need(callbacks.readShared!=nullptr,HostReadCode::WrongBinding);const auto shared=callbacks.readShared();Need(shared&&clientworld::Validate(*shared)&&shared->world==binding->world&&shared->session==binding->session,HostReadCode::WrongBinding);out.shared=*shared;Reader reader{*engine,{},{}};for(unsigned i=0;i<Names.size();++i){const auto field=static_cast<ListingField>(i);int kind=-1;try{auto value=Global(Names[i]);kind=value.m_Kind;Need(kind!=VALUE_UNDEFINED,HostReadCode::Unsupported,UnavailableReason::Undefined);auto data=reader.Copy(value);out.listings.push_back({field,std::move(data)});}catch(const Failure& f){if(f.code==HostReadCode::Limit)throw;out.unavailable.push_back({field,f.reason,kind});}}
  const auto after=callbacks.readShared();Need(after&&clientworld::Encode(*after)==clientworld::Encode(out.shared),HostReadCode::Unstable);Need(detail::ValidateHostDay(out));return out;}
};
NativeHostDayReader::NativeHostDayReader(YYTKInterface* engine,bool steam,HostReadCallbacks callbacks,bool optIn):impl_(std::make_unique<Impl>()){impl_->engine=engine;impl_->steam=steam;impl_->callbacks=std::move(callbacks);impl_->optIn=optIn;}
NativeHostDayReader::~NativeHostDayReader()=default;
bool NativeHostDayReader::Bind(DWORD thread,const HostBinding& binding,Watermark previous)noexcept{auto& s=*impl_;if(!s.optIn||!s.engine||!thread||thread!=GetCurrentThreadId()||s.running||!Binding(binding)||!Civil(previous.day)||previous.sequence>=Max||!s.callbacks.currentHost||!s.callbacks.readShared)return false;if(s.binding)return s.OnThread()&&*s.binding==binding&&s.observed==previous;try{s.thread=thread;s.binding=binding;s.Controller();s.observed=previous;return true;}catch(...){s.binding.reset();s.thread=0;return false;}}
HostReadResult NativeHostDayReader::AfterHostDay(CInstance* actual,CCode* code,bool returned,std::uint64_t sequence,std::uint64_t previous,const std::array<std::uint64_t,4>& generations)noexcept{HostReadResult result;auto& s=*impl_;if(!s.optIn){result.code=HostReadCode::Disabled;return result;}if(!s.OnThread()){result.code=HostReadCode::WrongThread;return result;}if(s.running){result.code=HostReadCode::WrongBoundary;return result;}s.running=true;struct Leave{bool& v;~Leave(){v=false;}}leave{s.running};try{result.stage="host_day_boundary";Need(returned&&actual&&s.Boundary(code),HostReadCode::WrongBoundary);result.stage="host_day_controller_before";s.Controller(actual);result.stage="host_day_fixed_globals_first";auto first=s.Read(sequence,previous,generations);result.stage="host_day_fixed_globals_second";auto second=s.Read(sequence,previous,generations);Need(detail::SameHostDayData(first,second),HostReadCode::Unstable);result.stage="host_day_controller_after";s.Controller(actual);const auto date=s.Global("mydata");Need(Numeric(date)==first.shared.clock.nativeDate&&Numeric(s.engine->CallBuiltin("date_get_year",{date}))==first.shared.clock.year&&Numeric(s.engine->CallBuiltin("date_get_month",{date}))==first.shared.clock.month&&Numeric(s.engine->CallBuiltin("date_get_day",{date}))==first.shared.clock.day,HostReadCode::Unstable);
 result.stage="host_day_order";if(s.last&&sequence==s.last->sequence){Need(detail::SameHostDayData(*s.last,first),HostReadCode::Conflict);result.code=HostReadCode::Duplicate;result.observation=*s.last;return result;}Need(previous==s.observed.sequence&&sequence==previous+1&&Next(s.observed.day,Day(first)),HostReadCode::OutOfOrder);std::optional<HostListingDay> saved{first};static_assert(noexcept(s.last.swap(saved)));s.last.swap(saved);s.observed={sequence,Day(first)};result.code=first.unavailable.empty()?HostReadCode::Captured:HostReadCode::CapturedPartial;result.stage="host_day_owned_data_only";result.observation=std::move(first);return result;
 }catch(const Failure& f){result.code=f.code;}catch(...){result.code=HostReadCode::Unavailable;}return result;}
bool NativeHostDayReader::Reset()noexcept{auto& s=*impl_;if(s.running||(s.thread&&!s.OnThread()))return false;s.binding.reset();s.last.reset();s.thread=0;s.observed={};return true;}
const char* Name(HostReadCode c)noexcept{switch(c){case HostReadCode::Captured:return "Captured";case HostReadCode::CapturedPartial:return "CapturedPartial";case HostReadCode::Duplicate:return "Duplicate";case HostReadCode::Disabled:return "Disabled";case HostReadCode::WrongThread:return "WrongThread";case HostReadCode::WrongBinding:return "WrongBinding";case HostReadCode::WrongBoundary:return "WrongBoundary";case HostReadCode::OutOfOrder:return "OutOfOrder";case HostReadCode::Unsupported:return "Unsupported";case HostReadCode::Unstable:return "Unstable";case HostReadCode::Limit:return "Limit";case HostReadCode::Conflict:return "Conflict";default:return "Unavailable";}}
}
