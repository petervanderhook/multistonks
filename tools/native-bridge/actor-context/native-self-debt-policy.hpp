#pragma once
#include <array>
#include <cstdint>
namespace stonks::actorcontext::selfdebt::detail {
enum class Hook:unsigned {Get,GetL};
struct Route {Hook hook=Hook::Get;unsigned field=0;std::uintptr_t caller=0;};
struct Scope {std::uintptr_t global=0,self=0;std::array<int,5> fields{{-1,-1,-1,-1,-1}};std::array<Route,8> routes{};std::uint32_t thread=0;unsigned depth=0;bool active=false;};
constexpr bool Valid(const Scope& s)noexcept{if(!s.active||s.depth!=1||!s.global||!s.self||s.global==s.self||!s.thread)return false;for(unsigned i=0;i<5;++i){if(s.fields[i]<0)return false;for(unsigned j=0;j<i;++j)if(s.fields[i]==s.fields[j])return false;}for(const auto& r:s.routes)if(!r.caller||r.field>=5||(r.hook==Hook::GetL&&r.field<2))return false;return true;}
constexpr int Select(const Scope& s,Hook hook,std::uintptr_t actual,std::uintptr_t caller,std::uint32_t thread,int field)noexcept{if(!Valid(s)||thread!=s.thread)return -1;for(const auto& r:s.routes)if(r.hook==hook&&r.caller==caller&&s.fields[r.field]==field&&actual==(r.field<2?s.global:s.self))return static_cast<int>(r.field);return -1;}
constexpr bool ExpectedCaller(const Scope& s,Hook hook,std::uintptr_t caller)noexcept{for(const auto& r:s.routes)if(r.hook==hook&&r.caller==caller)return true;return false;}
struct Lifetime {bool patchAttempted=false;unsigned published=0,installed=0;constexpr bool CanProbe()const noexcept{return patchAttempted&&published==3&&installed==3;}constexpr bool CanRelease(unsigned calls)const noexcept{return !patchAttempted&&!calls;}};
template<class Original,class Owned>decltype(auto) RouteValue(int selected,Original&& original,Owned&& owned){if(selected<0)return original();return owned(static_cast<unsigned>(selected));}
}
