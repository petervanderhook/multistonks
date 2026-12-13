#pragma once
#include "native-field-context.hpp"
#include <array>
#include <cstdint>
#include <cmath>
namespace stonks::actorcontext::fieldcontext::detail {
inline constexpr unsigned FieldCount=9,MaxRoutes=8,HookCount=3;
enum class Lookup:unsigned {Get,GetL,Find};
struct Route {Lookup hook=Lookup::Get;unsigned field=0;std::uintptr_t caller=0;};
struct Scope {
 std::uintptr_t global=0,self=0;std::uint32_t thread=0;unsigned depth=0;
 bool active=false;std::array<int,FieldCount> fields{{-1,-1,-1,-1,-1,-1,-1,-1,-1}};
 std::array<Route,MaxRoutes> routes{};unsigned routeCount=0;
};
constexpr bool Self(unsigned field)noexcept{return field>=6&&field<FieldCount;}
constexpr bool Required(Family family,unsigned field)noexcept {
 return family==Family::AverageRead?field<2:family==Family::ShortCostsReset?
   field>=2&&field<4:family==Family::DebtDisplay?field>=4&&field<FieldCount:false;
}
constexpr unsigned RequiredCount(Family family)noexcept {
 return family==Family::DebtDisplay?5:(family==Family::AverageRead||family==Family::ShortCostsReset)?2:0;
}
constexpr bool Valid(const Scope& s)noexcept {
 if(!s.active||s.depth!=1||!s.global||!s.self||s.global==s.self||!s.thread||!s.routeCount||s.routeCount>MaxRoutes)return false;
 for(unsigned i=0;i<s.routeCount;++i){const auto& r=s.routes[i];if(static_cast<unsigned>(r.hook)>=HookCount||r.field>=FieldCount||!r.caller||s.fields[r.field]<0)return false;
  for(unsigned j=0;j<r.field;++j)if(s.fields[j]>=0&&s.fields[j]==s.fields[r.field])return false;
  for(unsigned j=0;j<i;++j)if(s.routes[j].hook==r.hook&&s.routes[j].caller==r.caller&&s.routes[j].field==r.field)return false;
 }return true;
}
constexpr int Select(const Scope& s,Lookup hook,std::uintptr_t actual,std::uintptr_t caller,std::uint32_t thread,int field)noexcept {
 if(!Valid(s)||thread!=s.thread)return -1;
 for(unsigned i=0;i<s.routeCount;++i){const auto& r=s.routes[i];if(r.hook==hook&&r.caller==caller&&s.fields[r.field]==field&&actual==(Self(r.field)?s.self:s.global))return static_cast<int>(r.field);}return -1;
}
constexpr bool ExpectedCaller(const Scope& s,Lookup hook,std::uintptr_t caller)noexcept {
 if(s.routeCount>MaxRoutes)return false;for(unsigned i=0;i<s.routeCount;++i)if(s.routes[i].hook==hook&&s.routes[i].caller==caller)return true;return false;
}
struct Lifetime {
 bool patchAttempted=false;unsigned published=0,installed=0;
 constexpr bool CanInvoke()const noexcept{return patchAttempted&&published==7&&installed==7;}
 constexpr bool CanRelease(unsigned calls)const noexcept{return !patchAttempted&&!calls;}
};
template<class Original,class Owned>decltype(auto) RouteValue(int selected,Original&& original,Owned&& owned){if(selected<0)return original();return owned(static_cast<unsigned>(selected));}
// Paired native REAL/REAL comparator: inclusive absolute epsilon, then sign.
// Caller admits finite nonnegative REAL debt and exact empty loans only.
inline int RealCompare(double lhs,double rhs)noexcept {const double difference=lhs-rhs;if(std::fabs(difference)<=0.00001)return 0;return difference<0?-1:1;}
struct DebtPath {unsigned getCount=0;bool flag=false;};
inline DebtPath EmptyLoansDebt(double debt)noexcept {if(RealCompare(debt,0.0)<=0)return {3,false};const double temporary=debt-0.5;return {5,RealCompare(0.0,temporary)>=0};}
}
