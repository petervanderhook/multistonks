#pragma once
#include <cstdint>
namespace stonks::actorcontext::shortcosts::detail {
enum class Hook:unsigned {Get,Find};
struct Scope {
 std::uintptr_t owner=0,getCallers[2]{0,0},setCaller=0;
 std::uint32_t thread=0;int fields[2]{-1,-1};unsigned depth=0;bool active=false;
};
// No wildcard or adjacent callsite is accepted. The setter only redirects the
// costs field; the validation function separately reads costs and short arrays.
constexpr int Select(const Scope& s,Hook hook,std::uintptr_t owner,std::uintptr_t caller,std::uint32_t thread,int field)noexcept{
 if(!s.active||s.depth!=1||!s.owner||!s.thread||!s.getCallers[0]||!s.getCallers[1]||!s.setCaller||s.fields[0]<0||s.fields[1]<0||s.fields[0]==s.fields[1]||owner!=s.owner||thread!=s.thread)return -1;
 if(hook==Hook::Get){for(unsigned i=0;i<2;++i)if(caller==s.getCallers[i]&&field==s.fields[i])return static_cast<int>(i);}
 else if(hook==Hook::Find&&caller==s.setCaller&&field==s.fields[0])return 0;
 return -1;
}
constexpr bool ExpectedCaller(const Scope& s,Hook hook,std::uintptr_t caller)noexcept{
 return hook==Hook::Get?(caller==s.getCallers[0]||caller==s.getCallers[1]):caller==s.setCaller;
}
struct Lifetime {
 bool patchAttempted=false;unsigned published=0,installed=0;
 constexpr bool CanProbe()const noexcept{return patchAttempted&&published==3&&installed==3;}
 constexpr bool CanRelease(unsigned calls)const noexcept{return !patchAttempted&&!calls;}
};
template<class Original,class Owned>decltype(auto) Route(int selected,Original&& original,Owned&& owned){
 if(selected<0)return original();return owned(static_cast<unsigned>(selected));
}
}
