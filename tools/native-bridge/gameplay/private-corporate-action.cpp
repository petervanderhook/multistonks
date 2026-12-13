#include "private-corporate-action.hpp"
#include <algorithm>
#include <cmath>
namespace stonks::privatecorporate {
namespace {bool KeyValid(const Key& k){return std::any_of(k.begin(),k.end(),[](auto b){return b!=0;});}
bool Finite(double n){return std::isfinite(n)&&std::abs(n)<=static_cast<double>(MaxExact);}
bool DayValid(std::uint64_t date){const auto y=date/10000,m=date/100%100,d=date%100;if(y<1||y>9999||m<1||m>12||d<1)return false;constexpr unsigned days[]{31,28,31,30,31,30,31,31,30,31,30,31};return d<=days[m-1]+(m==2&&y%4==0&&(y%100!=0||y%400==0)?1u:0u);}}
bool Validate(const Fact& f)noexcept{return KeyValid(f.world)&&KeyValid(f.session)&&f.action&&f.action<=MaxExact&&DayValid(f.day)&&f.issuerGeneration&&f.issuerGeneration<=MaxExact&&f.slot<30&&f.nativeMode<=1&&Finite(f.nativeFactor)&&f.nativeFactor>1&&f.oldIssued&&f.oldIssued<=MaxExact&&f.newIssued&&f.newIssued<=MaxExact&&static_cast<double>(f.newIssued)==(f.nativeMode==0?static_cast<double>(f.oldIssued)*f.nativeFactor:std::ceil(static_cast<double>(f.oldIssued)/f.nativeFactor));}
std::optional<Plan> MakePlan(const Fact& f,const Portfolio& p,const std::function<double(double)>& round)noexcept{try{
 if(!Validate(f)||!round)return {};for(const auto n:p.values)if(!Finite(n))return {};
 for(const auto i:{0u,1u,2u})if(p.values[i]<0)return {};
 Plan plan{f,p,p};auto& v=plan.after.values;const auto factor=f.nativeFactor;const auto scale=f.nativeMode?1.0/factor:factor;
 v[0]=f.nativeMode?std::ceil(p.values[0]/factor):p.values[0]*factor;
 v[1]=f.nativeMode?std::ceil(p.values[1]/factor):round(p.values[1]*factor);
 const auto oldQuantity=p.values[0]>0?p.values[0]:p.values[1],newQuantity=v[0]>0?v[0]:v[1];
 if(oldQuantity>0&&newQuantity>0)v[2]=(p.values[2]*oldQuantity)/newQuantity;
 v[3]=f.nativeMode?std::ceil(p.values[3]/factor):p.values[3]*factor;
 for(const auto i:{4u,5u,6u,8u,9u}){const auto operand=p.values[i]*scale;if(!Finite(operand))return {};v[i]=round(operand);if(!Finite(v[i])||std::floor(v[i])!=v[i])return {};}
 v[7]=f.nativeMode?std::ceil(std::abs(p.values[7])/factor)*(p.values[7]>0?1.0:p.values[7]<0?-1.0:0.0):p.values[7]*factor;
 for(const auto n:v)if(!Finite(n))return {};if(v[0]>static_cast<double>(f.newIssued))return {};return plan;
 }catch(...){return {};}}
Code Sequence::Inspect(const Fact& f)const noexcept{if(!Validate(f))return Code::InvalidInput;if(actions_.size()>=MaxActions){for(const auto& a:actions_)if(a.action==f.action)return a==f?Code::Duplicate:Code::Conflict;return Code::Capacity;}
 for(const auto& a:actions_){if(a.world!=f.world||a.session!=f.session)return Code::WrongBinding;if(a.action==f.action)return a==f?Code::Duplicate:Code::Conflict;}
 for(auto i=actions_.rbegin();i!=actions_.rend();++i){if(f.day<i->day||f.action<i->action)return Code::Stale;if(i->slot==f.slot){if(i->issuerGeneration!=f.issuerGeneration||i->newIssued!=f.oldIssued)return Code::Conflict;break;}}
 return Code::Planned;}
bool Sequence::Reserve()noexcept{try{actions_.reserve(MaxActions);return true;}catch(...){return false;}}
void Sequence::Committed(const Fact& f)noexcept{if(actions_.size()<actions_.capacity()&&actions_.size()<MaxActions)actions_.push_back(f);}
const char* Name(Code c)noexcept{switch(c){
#define N(x) case Code::x:return #x
 N(Planned);N(Applied);N(Duplicate);N(InvalidInput);N(UnsupportedShape);N(WrongBinding);N(WrongThread);N(Conflict);N(Stale);N(Capacity);N(NativeFailure);N(RollbackFailure);N(Unavailable);
#undef N
 }return "Unavailable";}
}
