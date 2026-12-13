#pragma once
#include <cstdint>

namespace stonks::actorcontext::detail {
struct ReadScope {
    std::uintptr_t owner=0,caller=0;
    std::uint32_t thread=0;
    int fields[2]{-1,-1};
    unsigned depth=0;
    bool active=false;
};
// -1 means forward the original exactly once. No fallback to a nearby field,
// caller, thread, owner, or nested lease is permitted.
constexpr int Select(const ReadScope& s,std::uintptr_t owner,std::uintptr_t caller,
    std::uint32_t thread,int field)noexcept {
    if(!s.active||s.depth!=1||!s.owner||!s.caller||!s.thread||s.fields[0]<0
        ||s.fields[1]<0||s.fields[0]==s.fields[1]||owner!=s.owner||caller!=s.caller
        ||thread!=s.thread)return -1;
    return field==s.fields[0]?0:field==s.fields[1]?1:-1;
}
struct Lifetime {
    bool patchAttempted=false,originalPublished=false,installed=false;
    constexpr bool CanRelease(unsigned calls)const noexcept{return !patchAttempted&&!calls;}
    constexpr bool CanProbe()const noexcept{return patchAttempted&&originalPublished&&installed;}
};
}
