#include "private-corporate-action.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
namespace stonks::privatecorporate {
namespace {
using namespace YYTK;using namespace Aurie;
struct Failure{Code code;};void Need(bool b,Code c=Code::UnsupportedShape){if(!b)throw Failure{c};}
double Real(const RValue& v){Need(v.m_Kind==VALUE_REAL&&std::isfinite(v.m_Real)&&std::abs(v.m_Real)<=static_cast<double>(MaxExact));return v.m_Real;}
std::uint64_t Count(const RValue& v){Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);const auto n=v.ToDouble();Need(std::isfinite(n)&&n>=0&&n<=static_cast<double>(MaxExact)&&std::floor(n)==n);return static_cast<std::uint64_t>(n);}
bool Flag(const RValue& v){if(v.m_Kind==VALUE_BOOL){Need(v.m_Real==0||v.m_Real==1);return v.m_Real==1;}const auto n=Count(v);Need(n<=1);return n==1;}
RValue Global(YYTKInterface& e,const char* name){Need(Flag(e.CallBuiltin("variable_global_exists",{RValue(name)})));return e.CallBuiltin("variable_global_get",{RValue(name)});}
std::size_t Size(YYTKInterface& e,RValue& v){std::size_t n=0;Need(v.m_Kind==VALUE_ARRAY&&AurieSuccess(e.GetArraySize(v,n))&&n<=4096);return n;}
RValue* At(YYTKInterface& e,RValue& a,std::size_t i){RValue* v=nullptr;Need(AurieSuccess(e.GetArrayEntry(a,i,v))&&v);return v;}
bool Equal(YYTKInterface& e,RValue a,RValue b){const auto n=Size(e,a);if(Size(e,b)!=n)return false;for(std::size_t i=0;i<n;++i)if(std::bit_cast<std::uint64_t>(Real(*At(e,a,i)))!=std::bit_cast<std::uint64_t>(Real(*At(e,b,i))))return false;return true;}
RValue Clone(YYTKInterface& e,RValue& a){const auto n=Size(e,a);auto out=e.CallBuiltin("array_create",{RValue(static_cast<double>(n)),RValue(0.0)});Need(Size(e,out)==n);for(std::size_t i=0;i<n;++i)*At(e,out,i)=RValue(Real(*At(e,a,i)));return out;}
RValue Controller(YYTKInterface& e,std::int64_t expected){const auto asset=e.CallBuiltin("asset_get_index",{RValue("o_control")});Need(Count(e.CallBuiltin("instance_number",{asset}))==1,Code::WrongBinding);auto self=e.CallBuiltin("instance_find",{asset,RValue(0)});auto id=e.CallBuiltin("variable_instance_get",{self,RValue("id")});const auto actual=id.m_Kind==VALUE_REF?id.ToInt64():static_cast<std::int64_t>(Count(id));Need(actual>=0&&actual<=static_cast<std::int64_t>(MaxExact)&&actual==expected,Code::WrongBinding);auto loading=e.CallBuiltin("variable_instance_get",{self,RValue("onlyload")});Need(Real(loading)<0,Code::WrongBinding);return self;}
std::uint64_t Day(YYTKInterface& e){auto date=Global(e,"mydata");return Count(e.CallBuiltin("date_get_year",{date}))*10000+Count(e.CallBuiltin("date_get_month",{date}))*100+Count(e.CallBuiltin("date_get_day",{date}));}
bool Pin(bool steam){const auto base=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));if(!base)return false;const auto p=reinterpret_cast<const void*>(base+(steam?0x18ae510:0x187c780));MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(p,&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;const auto protection=m.Protect&0xff;if(protection!=PAGE_READONLY&&protection!=PAGE_READWRITE&&protection!=PAGE_WRITECOPY&&protection!=PAGE_EXECUTE_READ&&protection!=PAGE_EXECUTE_READWRITE&&protection!=PAGE_EXECUTE_WRITECOPY)return false;const auto region=reinterpret_cast<std::uintptr_t>(m.BaseAddress),address=reinterpret_cast<std::uintptr_t>(p);if(m.RegionSize<24||m.RegionSize>UINTPTR_MAX-region||address>region+m.RegionSize-24)return false;
constexpr unsigned char bytes[]{0x48,0x8b,0xc4,0x44,0x89,0x48,0x20,0x48,0x89,0x50,0x10,0x48,0x89,0x48,0x08,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x55,0x41};return std::memcmp(p,bytes,sizeof(bytes))==0;}
struct Write{RValue name,before,after;};
}
NativePrivateCorporateAction::NativePrivateCorporateAction(YYTK::YYTKInterface* e,bool steam)noexcept:engine_(e),steam_(steam){}
bool NativePrivateCorporateAction::Bind(std::uint32_t thread,const Key& world,const Key& session,std::int64_t controller)noexcept{if(!engine_||!thread||thread!=GetCurrentThreadId()||bound_||running_||controller<0||controller>static_cast<std::int64_t>(MaxExact)||!std::any_of(world.begin(),world.end(),[](auto b){return b!=0;})||!std::any_of(session.begin(),session.end(),[](auto b){return b!=0;}))return false;try{if(!Pin(steam_)||!sequence_.Reserve())return false;Controller(*engine_,controller);world_=world;session_=session;controller_=controller;thread_=thread;bound_=true;return true;}catch(...){return false;}}
Result NativePrivateCorporateAction::Apply(const TrustedFrame& frame,const Fact& fact)noexcept{Result out;struct Lease{bool& v;bool owns=false;~Lease(){if(owns)v=false;}}lease{running_};std::vector<Write> writes;std::size_t attempted=0;
 try{Need(thread_&&thread_==GetCurrentThreadId(),Code::WrongThread);Need(bound_&&!running_&&!faulted_,Code::WrongBinding);Need(frame.world==world_&&frame.session==session_&&frame.controller==controller_&&fact.world==world_&&fact.session==session_,Code::WrongBinding);
 const auto inspected=sequence_.Inspect(fact);if(inspected!=Code::Planned){out.code=inspected;return out;}Need(frame.slot==fact.slot&&frame.issuerGeneration==fact.issuerGeneration&&frame.day==fact.day&&frame.issued==fact.newIssued,Code::WrongBinding);running_=true;lease.owns=true;Controller(*engine_,controller_);Need(Day(*engine_)==fact.day,Code::WrongBinding);
 // Native split updates ac_vchera on object62 if present. This adapter cannot
 // leave that cache stale: the initial supported boundary requires it absent.
 Need(Count(engine_->CallBuiltin("instance_number",{RValue(62)}))==0);
 auto issued=Global(*engine_,"company_number_a");Need(Size(*engine_,issued)>fact.slot&&Count(*At(*engine_,issued,fact.slot))==fact.newIssued,Code::WrongBinding);
 const auto money=Real(Global(*engine_,"money")),debt=Real(Global(*engine_,"dolg"));Portfolio before;writes.reserve(FieldCount);
 for(std::size_t i=0;i<FieldCount;++i){auto a=Global(*engine_,Fields[i]);Need(Size(*engine_,a)>fact.slot);before.values[i]=Real(*At(*engine_,a,fact.slot));auto b=Clone(*engine_,a);writes.push_back({RValue(Fields[i]),std::move(a),std::move(b)});}
 const auto plan=MakePlan(fact,before,[&](double value){return Real(engine_->CallBuiltin("round",{RValue(value)}));});Need(plan.has_value(),Code::InvalidInput);for(std::size_t i=0;i<FieldCount;++i)*At(*engine_,writes[i].after,fact.slot)=RValue(plan->after.values[i]);
 Controller(*engine_,controller_);for(const auto& w:writes)Need(Equal(*engine_,Global(*engine_,w.name.ToCString()),w.before));
 for(const auto& w:writes){++attempted;engine_->CallBuiltin("variable_global_set",{w.name,w.after});++out.fieldsWritten;}
 for(const auto& w:writes)Need(Equal(*engine_,engine_->CallBuiltin("variable_global_get",{w.name}),w.after),Code::NativeFailure);
 Need(Real(Global(*engine_,"money"))==money&&Real(Global(*engine_,"dolg"))==debt&&Equal(*engine_,Global(*engine_,"company_number_a"),issued),Code::NativeFailure);Controller(*engine_,controller_);sequence_.Committed(fact);out.code=Code::Applied;return out;
 }catch(const Failure& f){out.code=f.code;}catch(...){out.code=Code::NativeFailure;}
 if(attempted){bool restored=true;for(std::size_t i=attempted;i>0;--i)try{engine_->CallBuiltin("variable_global_set",{writes[i-1].name,writes[i-1].before});}catch(...){restored=false;}for(std::size_t i=0;i<attempted;++i)try{if(!Equal(*engine_,engine_->CallBuiltin("variable_global_get",{writes[i].name}),writes[i].before))restored=false;}catch(...){restored=false;}out.rolledBack=restored;faulted_=true;if(!restored)out.code=Code::RollbackFailure;}return out;
}
}
