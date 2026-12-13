#include "native-opening-world.hpp"
#include <algorithm>
#include <bit>
#include <bcrypt.h>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>

namespace stonks::characteropening {
namespace {
using namespace YYTK;using namespace Aurie;
struct Failure {WorldCode code;};void Need(bool yes,WorldCode code=WorldCode::NativeShape){if(!yes)throw Failure{code};}
template<class T>bool Nonzero(const T& x){return std::any_of(x.begin(),x.end(),[](auto c){return c!=0;});}
bool Exact(double n){return std::isfinite(n)&&std::abs(n)<=static_cast<double>(h::MaxExactId);}
std::optional<double> DataNumber(const h::Value& v){if(const auto* n=std::get_if<double>(&v.data)){if(Exact(*n))return *n;}
 else if(const auto* n32=std::get_if<std::int32_t>(&v.data))return *n32;
 else if(const auto* n64=std::get_if<std::int64_t>(&v.data)){if(*n64>=-static_cast<std::int64_t>(h::MaxExactId)&&*n64<=static_cast<std::int64_t>(h::MaxExactId))return static_cast<double>(*n64);}return {};}
bool SameNumber(const h::Value& a,const h::Value& b){if(a.data.index()!=b.data.index())return false;if(const auto* n=std::get_if<double>(&a.data))return std::bit_cast<std::uint64_t>(*n)==std::bit_cast<std::uint64_t>(std::get<double>(b.data));return a==b;}
h::Digest Hash(std::string_view bytes){h::Digest result{};Need(bytes.size()<=h::MaxEncodedBytes,WorldCode::InvalidInput);Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),result.data(),static_cast<ULONG>(result.size()))>=0,WorldCode::Unavailable);return result;}
bool Memory(const void* ptr,std::size_t length){auto p=reinterpret_cast<std::uintptr_t>(ptr);if(!p||length>std::numeric_limits<std::uintptr_t>::max()-p)return false;const auto end=p+length;
 while(p<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(p),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;
  const auto protect=m.Protect&255;if(protect!=PAGE_READONLY&&protect!=PAGE_READWRITE&&protect!=PAGE_WRITECOPY&&protect!=PAGE_EXECUTE_READ&&protect!=PAGE_EXECUTE_READWRITE&&protect!=PAGE_EXECUTE_WRITECOPY)return false;
  const auto start=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(m.RegionSize>std::numeric_limits<std::uintptr_t>::max()-start)return false;const auto next=start+m.RegionSize;if(next<=p)return false;p=next;}return true;}
double Number(const RValue& v){Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);if(v.m_Kind==VALUE_INT64)Need(v.m_i64>=-static_cast<std::int64_t>(h::MaxExactId)&&v.m_i64<=static_cast<std::int64_t>(h::MaxExactId));const auto n=v.ToDouble();Need(Exact(n));return n;}
double Integer(const RValue& v){const auto n=Number(v);Need(n>=0&&std::floor(n)==n);return n;}
bool Flag(const RValue& v){const auto n=v.m_Kind==VALUE_BOOL?v.ToDouble():Number(v);Need(n==0||n==1);return n==1;}
h::Value Detached(const RValue& v){h::Value out;Number(v);switch(v.m_Kind){case VALUE_REAL:out.data=v.m_Real;break;case VALUE_INT32:out.data=v.m_i32;break;case VALUE_INT64:out.data=v.m_i64;break;default:throw Failure{WorldCode::NativeShape};}return out;}
RValue Global(YYTKInterface& e,const char* field){Need(Flag(e.CallBuiltin("variable_global_exists",{RValue(field)})));return e.CallBuiltin("variable_global_get",{RValue(field)});}
RValue Member(YYTKInterface& e,const RValue& owner,const char* field){Need(Flag(e.CallBuiltin("variable_instance_exists",{owner,RValue(field)})));return e.CallBuiltin("variable_instance_get",{owner,RValue(field)});}
struct Civil {int year;unsigned month,day;bool operator==(const Civil&)const=default;};
Civil Date(YYTKInterface& e,const RValue& date){Need(date.m_Kind==VALUE_REAL&&Exact(date.m_Real));const auto year=Integer(e.CallBuiltin("date_get_year",{date})),month=Integer(e.CallBuiltin("date_get_month",{date})),day=Integer(e.CallBuiltin("date_get_day",{date}));
 Need(year>=1&&year<=9999&&month>=1&&month<=12&&day>=1&&day<=31);Civil out{static_cast<int>(year),static_cast<unsigned>(month),static_cast<unsigned>(day)};
 Need(std::chrono::year_month_day{std::chrono::year{out.year},std::chrono::month{out.month},std::chrono::day{out.day}}.ok());return out;}
struct NativeObservation {std::int64_t controller=-1;double controllerDate=0,globalDate=0;Civil civil{};RValue basePrice,price;};
NativeObservation Read(YYTKInterface& e,std::int64_t expected){
 Need(Number(Global(e,"stonks_mp_native_world_ready"))==1);
 auto type=e.CallBuiltin("asset_get_index",{RValue("o_control")});Need(Integer(e.CallBuiltin("instance_number",{type}))==1);
 auto control=e.CallBuiltin("instance_find",{type,RValue(0.0)});Need(Flag(e.CallBuiltin("instance_exists",{control})));
 const auto id=Member(e,control,"id");const auto number=id.m_Kind==VALUE_REF?static_cast<double>(id.ToInt64()):Integer(id);Need(Exact(number)&&number>=0&&std::floor(number)==number&&number==static_cast<double>(expected));
 Need(Number(Member(e,control,"onlyload"))<0);auto date=Member(e,control,"mydatetime"),globalDate=Global(e,"mydata");NativeObservation out;
 out.controller=expected;out.civil=Date(e,date);Need(Date(e,globalDate)==out.civil);out.controllerDate=date.m_Real;out.globalDate=globalDate.m_Real;
 out.basePrice=Global(e,"price_building");
 const auto amount=worlddetail::RichParentsValue(Detached(out.basePrice));Need(amount.has_value());
 out.price=RValue(std::get<double>(amount->data));return out;
}
bool Same(const NativeObservation& a,const NativeObservation& b){return a.controller==b.controller&&a.civil==b.civil&&std::bit_cast<std::uint64_t>(a.controllerDate)==std::bit_cast<std::uint64_t>(b.controllerDate)
 &&std::bit_cast<std::uint64_t>(a.globalDate)==std::bit_cast<std::uint64_t>(b.globalDate)&&SameNumber(Detached(a.basePrice),Detached(b.basePrice))&&SameNumber(Detached(a.price),Detached(b.price));}
std::string Text(YYTKInterface& e,const RValue& value){Need(value.m_Kind==VALUE_STRING);const auto length=Integer(e.CallBuiltin("string_byte_length",{value}));Need(length>=1&&length<=64);const auto n=static_cast<std::size_t>(length);const char* p=value.ToCString();Need(Memory(p,n+1)&&p[n]==0&&!std::memchr(p,0,n));return {p,n};}
void Pins(YYTKInterface& e,bool steam){
 // The recipe's real formatter is string(value), not string_format/host
 // decimal formatting. Require the unmodified pinned edithouse body. No
 // edithouse/Gostart/body is executed here, and no hooks are installed.
 void* routine=nullptr;Need(AurieSuccess(e.GetNamedRoutinePointer("edithouse",&routine))&&Memory(routine,sizeof(CScript)),WorldCode::NativePinRejected);
 const auto* script=static_cast<const CScript*>(routine);Need(Memory(script->m_Functions,sizeof(YYGMLFuncs)),WorldCode::NativePinRejected);
 const auto rva=steam?0x692150u:0x68ebc0u;constexpr unsigned length=0x265f;const auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));const auto* code=reinterpret_cast<unsigned char*>(script->m_Functions->m_ScriptFunction);
 Need(base&&code==base+rva&&Memory(code,length),WorldCode::NativePinRejected);MEMORY_BASIC_INFORMATION image{};Need(VirtualQuery(code,&image,sizeof(image))&&image.Type==MEM_IMAGE&&image.AllocationBase==base,WorldCode::NativePinRejected);
 // Full-body expected digests are paired in check-native-opening-world.cjs.
 const char* expected=steam?"42312ff43584e99e4cfbcce83ac129a5eb586049731b0bafef0da7b95247464d":"60bee1fae6b1488eb0a51902e5d80c5ac9c7fd2425edad026438cb3d96018950";const auto digest=Hash({reinterpret_cast<const char*>(code),length});constexpr char hex[]="0123456789abcdef";
 for(std::size_t i=0;i<digest.size();++i)Need(expected[2*i]==hex[digest[i]>>4]&&expected[2*i+1]==hex[digest[i]&15],WorldCode::NativePinRejected);
}
}
namespace worlddetail {
std::optional<h::Value> RichParentsValue(const h::Value& basePrice)noexcept{try{
 const auto base=DataNumber(basePrice);if(!base)return {};
 // GOG28FEA0/Steam292A30 creates REAL15, then invokes the native typed
 // multiply (2488E0/24B470). For these admitted numeric RHS kinds its
 // REAL-left result is the RHS converted to double, multiplied by REAL15.
 const double amount=*base*15.0;if(!Exact(amount))return {};
 h::Value value;value.data=amount;return value;
}catch(...){return {};}}
bool SourceMatches(const Request& request,const creation::Record& creation,const actorbase::Record& base,const h::Digest& expected,const h::Record& record,bool steam)noexcept{try{
 const auto& p=record.opening.provenance;const auto encoded=h::Encode(record.opening);
 if(!perkdraft::ValidContext(request.context)||!Nonzero(record.receiptId)||record.phase!=h::Phase::PreparedRawCapture||encoded.code!=h::CodecCode::Accepted||Hash(encoded.bytes)!=record.fingerprint)return false;
 if(p.edition!=(steam?h::Edition::Steam:h::Edition::Gog)||p!=base.provenance||request.context.world!=p.world||request.context.session!=p.session||base.fingerprint!=expected||!actorbase::Validate(base))return false;
 const auto sealed=actorbase::SealDetached(creation,p,base.fields);return sealed.code==actorbase::Code::Captured&&sealed.record&&sealed.record->fingerprint==expected;
}catch(...){return false;}}
std::optional<assetopening::PriceDependency> PriceObservation(const h::Value& before,const h::Value& after,std::string_view text)noexcept{try{
 const auto actual=DataNumber(before);if(!actual||!DataNumber(after)||!SameNumber(before,after)||text.empty()||text.size()>64)return {};
 double decoded=0;const auto parsed=std::from_chars(text.data(),text.data()+text.size(),decoded,std::chars_format::general);if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||!std::isfinite(decoded)||decoded!=*actual)return {};
 return assetopening::PriceDependency{before,std::string(text)};
}catch(...){return {};}}
}
NativeOpeningWorld::NativeOpeningWorld(YYTKInterface* engine,bool steam,OwnsHost owns):engine_(engine),steam_(steam),owns_(std::move(owns)){}
bool NativeOpeningWorld::BindEngineThread(DWORD thread)noexcept{if(!engine_||!owns_||!thread||thread!=GetCurrentThreadId()||running_||(thread_&&thread_!=thread))return false;thread_=thread;return true;}
WorldResult NativeOpeningWorld::Project(h::Store& store,const Request& request,const characterselection::Catalog& catalog,const creation::Record& creation,const actorbase::Record& base,const h::Digest& baseFingerprint,const perkdraft::Draft& draft,Dependencies dependencies)noexcept{
 WorldResult out;if(!engine_||!owns_)return out;if(!thread_||thread_!=GetCurrentThreadId()){out.code=WorldCode::WrongThread;return out;}if(running_){out.code=WorldCode::Reentrant;return out;}running_=true;struct Done{bool& value;~Done(){value=false;}}done{running_};
 try{out.stage="pure_projection";dependencies.richParentsHouseValue.reset();out.projection=characteropening::Project(request,catalog,creation,base,baseFingerprint,draft,dependencies);Need(out.projection.code==Code::PartialProjected,WorldCode::InvalidInput);
  out.stage="host_ownership";Need(owns_(base.provenance),WorldCode::WrongOwner);
  out.stage="immutable_source";const auto source=store.LookupWorld(request.context.world);Need(source.code==h::StoreCode::Committed&&source.record&&worlddetail::SourceMatches(request,creation,base,baseFingerprint,*source.record,steam_),WorldCode::SourceUnavailable);
  if(std::find(draft.selectedPerks.begin(),draft.selectedPerks.end(),"rich_parents")==draft.selectedPerks.end()){out.code=WorldCode::Projected;out.stage="complete";return out;}
  out.stage="native_recipe_pin";Pins(*engine_,steam_);
  out.stage="property_before";const auto before=Read(*engine_,source.record->opening.provenance.controllerId);
  out.stage="property_native_string";const auto text=Text(*engine_,engine_->CallBuiltin("string",{before.price}));
  out.stage="property_after";const auto after=Read(*engine_,source.record->opening.provenance.controllerId);Need(Same(before,after)&&owns_(source.record->opening.provenance),WorldCode::NativeChanged);
  out.stage="property_dependency";dependencies.richParentsHouseValue=worlddetail::PriceObservation(Detached(before.price),Detached(after.price),text);Need(dependencies.richParentsHouseValue.has_value(),WorldCode::NativeShape);
  out.stage="project_observed_property";out.projection=characteropening::Project(request,catalog,creation,base,baseFingerprint,draft,dependencies);Need(out.projection.code==Code::PartialProjected,WorldCode::InvalidInput);
  out.propertyPriceObserved=true;out.code=WorldCode::Projected;out.stage="complete";
 }catch(const Failure& failure){out.code=failure.code;out.projection={};}catch(...){out.code=WorldCode::Unavailable;out.projection={};}return out;
}
const char* Name(WorldCode code)noexcept{switch(code){
#define C(n) case WorldCode::n:return #n
 C(Projected);C(InvalidInput);C(WrongThread);C(Reentrant);C(WrongOwner);C(SourceUnavailable);C(NativePinRejected);C(NativeShape);C(NativeChanged);C(Unavailable);
#undef C
 }return "Unavailable";}
}
