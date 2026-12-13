#include "native-company-day-inputs.hpp"
#include <algorithm>
#include <bit>
#include <bcrypt.h>
#include <cmath>
#include <cstring>

namespace stonks::companyday {
namespace {
using namespace YYTK;using namespace Aurie;
constexpr std::array<const char*,FieldCount> Names{"company_oldstockprice","company_oldnumber_a","company_hype","company_hype_effect","company_profit","company_profit_effect"};
struct Failure{Code code;};void Need(bool b,Code c=Code::NativeShape){if(!b)throw Failure{c};}
bool Nonzero(const auto& a){return std::any_of(a.begin(),a.end(),[](auto n){return n!=0;});}
Digest Hash(std::string_view b){Digest d{};Need(b.size()<=clientworld::MaxEncodedBytes&&BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(b.data())),static_cast<ULONG>(b.size()),d.data(),static_cast<ULONG>(d.size()))>=0,Code::Unavailable);return d;}
bool Numeric(const Scalar& v){return v.kind==Kind::Real||v.kind==Kind::Int32||v.kind==Kind::Int64;}
bool Valid(const Frame& f){
 if(f.schema!=Schema||!Nonzero(f.world)||!Nonzero(f.session)||f.controller<0||f.controller>INT32_MAX||!f.sourceSequence||f.sourceSequence>clientworld::MaxExact||f.economicRevision>clientworld::MaxExact||!Nonzero(f.sharedFingerprint)||f.companies.empty()||f.companies.size()>clientworld::MaxCompanies)return false;
 bool all=true;for(std::size_t i=0;i<f.companies.size();++i){const auto& c=f.companies[i];if(c.slot!=i||c.generation>clientworld::MaxExact)return false;for(const auto& v:c.fields){if(!detail::ValidScalar(v))return false;all=all&&Numeric(v);}}
 return all==f.allFieldsNumeric;
}
void U(std::string& b,std::uint64_t n){for(unsigned i=0;i<8;++i)b+=static_cast<char>(n>>(i*8));}
void K(std::string& b,const auto& a){b.append(reinterpret_cast<const char*>(a.data()),a.size());}
struct Reader{std::string_view b;std::size_t at=0;std::string_view Take(std::size_t n){Need(at<=b.size()&&n<=b.size()-at);auto s=b.substr(at,n);at+=n;return s;}std::uint64_t U(){auto s=Take(8);std::uint64_t n=0;for(unsigned i=0;i<8;++i)n|=static_cast<std::uint64_t>(static_cast<unsigned char>(s[i]))<<(i*8);return n;}void Key(auto& a){auto s=Take(a.size());std::memcpy(a.data(),s.data(),a.size());}};
double Number(const RValue& v){const auto copied=detail::CopyScalar(v);Need(Numeric(copied));return v.ToDouble();}
std::uint64_t Integer(const RValue& v){const auto n=Number(v);Need(n>=0&&std::floor(n)==n);return static_cast<std::uint64_t>(n);}
bool Flag(const RValue& v){if(v.m_Kind==VALUE_BOOL){const auto n=v.ToDouble();Need(n==0||n==1);return n==1;}auto n=Integer(v);Need(n<=1);return n==1;}
bool Exists(YYTKInterface& e,const char* name){return Flag(e.CallBuiltin("variable_global_exists",{RValue(name)}));}
RValue Global(YYTKInterface& e,const char* name){Need(Exists(e,name));return e.CallBuiltin("variable_global_get",{RValue(name)});}
RValue Member(YYTKInterface& e,const RValue& self,const char* name){Need(Flag(e.CallBuiltin("variable_instance_exists",{self,RValue(name)})));return e.CallBuiltin("variable_instance_get",{self,RValue(name)});}
std::size_t Size(YYTKInterface& e,RValue& a){std::size_t n=0;Need(a.m_Kind==VALUE_ARRAY&&AurieSuccess(e.GetArraySize(a,n))&&n<=4096);return n;}
RValue Entry(YYTKInterface& e,RValue& a,unsigned i){RValue* v=nullptr;Need(AurieSuccess(e.GetArrayEntry(a,i,v))&&v);return *v;}
RValue Control(YYTKInterface& e,std::int64_t expected){auto object=e.CallBuiltin("asset_get_index",{RValue("o_control")});Need(Integer(e.CallBuiltin("instance_number",{object}))==1,Code::WrongBinding);auto self=e.CallBuiltin("instance_find",{object,RValue(0)});Need(Flag(e.CallBuiltin("instance_exists",{self})),Code::WrongBinding);auto id=Member(e,self,"id");Need((id.m_Kind==VALUE_REF?id.ToInt64():static_cast<std::int64_t>(Integer(id)))==expected&&Number(Member(e,self,"onlyload"))<0,Code::WrongBinding);return self;}
void CheckBracket(YYTKInterface& e,const clientworld::Snapshot& s,std::int64_t controller){auto self=Control(e,controller);Need(Number(Global(e,"mydata"))==s.clock.nativeDate&&Number(Member(e,self,"mydatetime"))==s.clock.nativeDateTime&&Integer(Global(e,"numberofcompany"))==s.companies.size(),Code::WrongBinding);auto generations=Global(e,"stonks_mp_native_company_generations");Need(Size(e,generations)>=s.companies.size());for(const auto& c:s.companies)Need(Integer(Entry(e,generations,c.slot))==c.generation,Code::WrongBinding);}
}
std::span<const char* const> NativeNames()noexcept{return Names;}
bool detail::ValidScalar(const Scalar& v)noexcept{
 switch(v.kind){
 case Kind::Missing:case Kind::Undefined:case Kind::Unsupported:return v.raw==0;
 case Kind::Real:{const auto n=std::bit_cast<double>(v.raw);return std::isfinite(n)&&std::abs(n)<=static_cast<double>(clientworld::MaxExact);}
 case Kind::Int32:return (v.raw>>32)==0;
 case Kind::Int64:{const auto n=std::bit_cast<std::int64_t>(v.raw);return n>=-static_cast<std::int64_t>(clientworld::MaxExact)&&n<=static_cast<std::int64_t>(clientworld::MaxExact);}
 }return false;
}
Scalar detail::CopyNumber(unsigned kind,std::uint64_t raw)noexcept{Scalar out{Kind::Unsupported,0};switch(kind){case YYTK::VALUE_UNDEFINED:return {Kind::Undefined,0};case YYTK::VALUE_REAL:out={Kind::Real,raw};break;case YYTK::VALUE_INT32:out={Kind::Int32,raw};break;case YYTK::VALUE_INT64:out={Kind::Int64,raw};break;default:break;}return ValidScalar(out)?out:Scalar{Kind::Unsupported,0};}
Scalar detail::CopyScalar(const YYTK::RValue& v)noexcept{std::uint64_t raw=0;if(v.m_Kind==YYTK::VALUE_REAL)raw=std::bit_cast<std::uint64_t>(v.m_Real);else if(v.m_Kind==YYTK::VALUE_INT32)raw=std::bit_cast<std::uint32_t>(v.m_i32);else if(v.m_Kind==YYTK::VALUE_INT64)raw=std::bit_cast<std::uint64_t>(v.m_i64);return CopyNumber(v.m_Kind,raw);}
std::optional<std::string> Encode(const Frame& f)noexcept{try{Need(Valid(f));std::string b="NCDI1";K(b,f.world);K(b,f.session);U(b,static_cast<std::uint64_t>(f.controller));U(b,f.sourceSequence);U(b,f.economicRevision);K(b,f.sharedFingerprint);U(b,f.companies.size());U(b,f.allFieldsNumeric?1:0);for(const auto& c:f.companies){U(b,c.slot);U(b,c.generation);for(const auto& v:c.fields){U(b,static_cast<unsigned>(v.kind));U(b,v.raw);}}Need(b.size()<=MaxEncodedBytes);return b;}catch(...){return {};}}
std::optional<Frame> Decode(std::string_view b)noexcept{try{Need(b.size()<=MaxEncodedBytes);Reader r{b};Need(r.Take(5)=="NCDI1");Frame f;r.Key(f.world);r.Key(f.session);const auto controller=r.U();Need(controller<=INT32_MAX);f.controller=static_cast<std::int64_t>(controller);f.sourceSequence=r.U();f.economicRevision=r.U();r.Key(f.sharedFingerprint);const auto n=r.U(),all=r.U();Need(n>=1&&n<=clientworld::MaxCompanies&&all<=1);f.allFieldsNumeric=all==1;for(std::size_t i=0;i<n;++i){Company c;const auto slot=r.U();Need(slot<clientworld::MaxCompanies);c.slot=static_cast<unsigned>(slot);c.generation=r.U();for(auto& v:c.fields){const auto kind=r.U();Need(kind<=static_cast<unsigned>(Kind::Unsupported));v.kind=static_cast<Kind>(kind);v.raw=r.U();}f.companies.push_back(c);}Need(r.at==b.size()&&Encode(f)==b);return f;}catch(...){return {};}}
bool Matches(const Frame& f,const clientworld::Snapshot& s,std::int64_t controller)noexcept{try{const auto bytes=clientworld::Encode(s);if(!bytes||!Valid(f)||f.world!=s.world||f.session!=s.session||f.controller!=controller||f.sourceSequence!=s.sequence||f.economicRevision!=s.economicRevision||f.sharedFingerprint!=Hash(*bytes)||f.companies.size()!=s.companies.size())return false;for(std::size_t i=0;i<s.companies.size();++i)if(f.companies[i].slot!=s.companies[i].slot||f.companies[i].generation!=s.companies[i].generation)return false;return true;}catch(...){return false;}}
NativeCompanyDayInputs::NativeCompanyDayInputs(YYTK::YYTKInterface* engine):engine_(engine){}
bool NativeCompanyDayInputs::BindEngineThread(DWORD thread)noexcept{if(!engine_||!thread||thread!=GetCurrentThreadId()||running_||(thread_&&thread_!=thread))return false;thread_=thread;return true;}
Result NativeCompanyDayInputs::ReadHost(const clientworld::Snapshot& s,std::int64_t controller)noexcept{Result out;try{
 out.stage="host_company_thread";Need(thread_&&thread_==GetCurrentThreadId(),Code::WrongThread);Need(engine_&&!running_&&controller>=0&&controller<=INT32_MAX&&clientworld::Validate(s),Code::WrongBinding);running_=true;struct Leave{bool& value;~Leave(){value=false;}}leave{running_};
 out.stage="host_company_before_bracket";CheckBracket(*engine_,s,controller);Frame f;f.world=s.world;f.session=s.session;f.controller=controller;f.sourceSequence=s.sequence;f.economicRevision=s.economicRevision;const auto bytes=clientworld::Encode(s);Need(bytes.has_value());f.sharedFingerprint=Hash(*bytes);f.allFieldsNumeric=true;for(const auto& c:s.companies)f.companies.push_back({c.slot,c.generation,{}});
 out.stage="host_company_fields";for(unsigned field=0;field<FieldCount;++field){if(!Exists(*engine_,Names[field])){f.allFieldsNumeric=false;continue;}auto array=Global(*engine_,Names[field]);Need(Size(*engine_,array)>=f.companies.size());for(auto& c:f.companies){c.fields[field]=detail::CopyScalar(Entry(*engine_,array,c.slot));f.allFieldsNumeric=f.allFieldsNumeric&&Numeric(c.fields[field]);}}
 out.stage="host_company_readback";for(unsigned field=0;field<FieldCount;++field){const auto missing=f.companies[0].fields[field].kind==Kind::Missing;Need(Exists(*engine_,Names[field])!=missing,Code::WrongBinding);if(missing)continue;auto array=Global(*engine_,Names[field]);Need(Size(*engine_,array)>=f.companies.size());for(const auto& c:f.companies)Need(detail::CopyScalar(Entry(*engine_,array,c.slot))==c.fields[field],Code::WrongBinding);}
 out.stage="host_company_after_bracket";CheckBracket(*engine_,s,controller);Need(Matches(f,s,controller),Code::WrongBinding);out.frame=std::move(f);out.code=Code::Captured;out.stage="host_company_partial_family";
 }catch(const Failure& f){out.code=f.code;}catch(...){out.code=Code::Unavailable;}return out;}
const char* Name(Code c)noexcept{switch(c){case Code::Captured:return "Captured";case Code::WrongThread:return "WrongThread";case Code::WrongBinding:return "WrongBinding";case Code::NativeShape:return "NativeShape";default:return "Unavailable";}}
}
