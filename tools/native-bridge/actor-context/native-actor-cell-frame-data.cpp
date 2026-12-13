#include "native-actor-cell-frame-data.hpp"
#include "native-field-context-policy.hpp"
#include <bcrypt.h>
#include <cmath>
#include <cstring>
namespace stonks::actorcontext::actorcells::detail {
namespace {
constexpr std::string_view Names[]{"company_rashod","company_ac_bought_number","company_short_costs","company_short","dolg","loans","dooolg","dlg","all_dolg"};
template<class T>bool Nonzero(const T& bytes){for(auto b:bytes)if(b)return true;return false;}
bool Numeric(const hostopening::Value& v,bool realOnly=false){if(const auto* x=std::get_if<double>(&v.data))return std::isfinite(*x);if(realOnly)return false;if(std::holds_alternative<std::int32_t>(v.data))return true;if(const auto* x=std::get_if<std::int64_t>(&v.data))return *x>=-9007199254740991LL&&*x<=9007199254740991LL;return false;}
std::string Hex(auto const& bytes){constexpr char h[]="0123456789abcdef";std::string out;for(auto b:bytes){out.push_back(h[b>>4]);out.push_back(h[b&15]);}return out;}
hostopening::Value Number(retirement::Number n){hostopening::Value value;if(n.kind==YYTK::VALUE_REAL){double x=0;std::memcpy(&x,&n.bits,8);value.data=x;}else if(n.kind==YYTK::VALUE_INT32){std::int32_t x=0;std::memcpy(&x,&n.bits,4);value.data=x;}else if(n.kind==YYTK::VALUE_INT64){std::int64_t x=0;std::memcpy(&x,&n.bits,8);value.data=x;}return value;}
}
std::string_view FieldName(Field f)noexcept{const auto i=static_cast<unsigned>(f);return i<9?Names[i]:std::string_view{};}
bool Scratch(Family family,Field field)noexcept{return family==Family::DebtDisplay&&static_cast<unsigned>(field)>=6&&static_cast<unsigned>(field)<9;}
bool ValidSource(const Source& s)noexcept{const auto& b=s.binding;const auto& a=b.actor;const auto& p=s.openingProvenance;return hostopening::ValidProvenance(p)&&Nonzero(a.localCreation)&&Nonzero(a.localCreationFingerprint)&&a.incarnation>0&&a.configurationRevision>0&&a.slot<=15&&a.host==a.player&&a.world==p.world&&b.session==p.session&&a.host==p.host&&b.controller==p.controllerId&&b.creationEpoch==p.creationEpoch&&b.edition==p.edition&&b.connectionGeneration==0;}
bool Supported(Family family,const FieldData& f)noexcept {
 const auto i=static_cast<unsigned>(f.field);if(!fieldcontext::detail::Required(family,i))return false;
 if(f.sourceAvailability==Availability::Missing)return Scratch(family,f.field)&&f.availability==Availability::Undefined&&f.value&&std::holds_alternative<std::monostate>(f.value->data);
 if(f.availability==Availability::Undefined)return Scratch(family,f.field)&&f.sourceAvailability==Availability::Undefined&&f.value&&std::holds_alternative<std::monostate>(f.value->data);
 if(f.sourceAvailability!=Availability::Observed||f.availability!=Availability::Observed||!f.value)return false;
 if(i<4){const auto* a=std::get_if<hostopening::Value::Array>(&f.value->data);if(!a||a->size()!=30)return false;for(const auto& v:*a)if(!Numeric(v,family==Family::ShortCostsReset))return false;return true;}
 if(i==5){const auto* a=std::get_if<hostopening::Value::Array>(&f.value->data);return a&&a->empty();}
 if(i==4){const auto* x=std::get_if<double>(&f.value->data);return x&&std::isfinite(*x)&&*x>=0;}
 return Numeric(*f.value,true);
}
bool SameValue(const hostopening::Value& a,const hostopening::Value& b)noexcept{try{if(a.data.index()!=b.data.index())return false;if(const auto* x=std::get_if<double>(&a.data)){std::uint64_t p=0,q=0;std::memcpy(&p,x,8);std::memcpy(&q,&std::get<double>(b.data),8);return p==q;}if(const auto* x=std::get_if<hostopening::Value::Array>(&a.data)){const auto& y=std::get<hostopening::Value::Array>(b.data);if(x->size()!=y.size())return false;for(std::size_t i=0;i<x->size();++i)if(!SameValue((*x)[i],y[i]))return false;return true;}return a==b;}catch(...){return false;}}
bool Seal(Data& data)noexcept{try{
 if(!ValidSource(data.source)||data.fields.size()!=fieldcontext::detail::RequiredCount(data.family)||data.wholeActorReady||data.worldContinuation||!data.nativeActorDataPartial)return false;
 const auto date=Number(data.currentDate);if(!Numeric(date))return false;hostopening::Value::Object fields;unsigned previous=0;bool first=true;
 for(const auto& f:data.fields){const auto i=static_cast<unsigned>(f.field);if(!fieldcontext::detail::Required(data.family,i)||(!first&&i<=previous)||!f.value)return false;first=false;previous=i;
  if(f.availability!=Availability::Observed&&f.availability!=Availability::Undefined)return false;
  if(f.availability==Availability::Undefined&&!Scratch(data.family,f.field))return false;
  // After a native calculation, sourceMissing/sourceUndefined remains intact.
  if(f.sourceAvailability!=Availability::Observed&&!Scratch(data.family,f.field))return false;
  if(f.sourceAvailability!=Availability::Observed&&f.sourceAvailability!=Availability::Missing&&f.sourceAvailability!=Availability::Undefined)return false;
  auto current=f;current.sourceAvailability=current.availability;if(!Supported(data.family,current))return false;
  fields.emplace_back(std::string(FieldName(f.field)),hostopening::Value{hostopening::Value::Array{hostopening::Value{static_cast<std::int32_t>(f.sourceAvailability)},hostopening::Value{static_cast<std::int32_t>(f.availability)},*f.value}});
 }
 const auto& b=data.source.binding;const auto& a=b.actor;fields.emplace_back("$context",hostopening::Value{hostopening::Value::Array{hostopening::Value{static_cast<std::int32_t>(data.family)},date,hostopening::Value{static_cast<std::int64_t>(a.incarnation)},hostopening::Value{static_cast<std::int64_t>(a.configurationRevision)},hostopening::Value{static_cast<std::int32_t>(a.slot)},hostopening::Value{Hex(a.localCreation)},hostopening::Value{Hex(a.localCreationFingerprint)}}});
 const auto encoded=hostopening::Encode({data.source.openingProvenance,std::move(fields)});if(encoded.code!=hostopening::CodecCode::Accepted)return false;return BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(encoded.bytes.data())),static_cast<ULONG>(encoded.bytes.size()),data.fingerprint.data(),32)>=0;
 }catch(...){return false;}}
}
