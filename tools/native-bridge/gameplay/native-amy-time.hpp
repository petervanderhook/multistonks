#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <type_traits>

namespace stonks::gameplay {
namespace detail {
// The original reference/exception passes through unchanged. Restore must be
// noexcept: failure is reported out of band, never followed by a second call.
template<class Original,class Restore> decltype(auto) AmyTimeForward(bool preserve,Original&& original,Restore&& restore){
    static_assert(std::is_nothrow_invocable_v<Restore&>);
    if(!preserve)return original();
    struct Exit {Restore& restore;~Exit() noexcept {restore();}} exit{restore};
    return original();
}
}
struct AmyTimeCounts {std::uint64_t forwarded=0,preserved=0,scopeFailures=0;};
// Only the full-hash-pinned s_ezda entry is hooked. Its other native effects run
// exactly once; the owned ready MP controller's actual typed timer is restored
// after that original returns or unwinds. No global get/set hook or OS input.
class NativeAmyTime {
public:
    using Scope=std::function<bool()>;
    NativeAmyTime(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,Scope);
    ~NativeAmyTime();
    NativeAmyTime(const NativeAmyTime&)=delete;
    NativeAmyTime& operator=(const NativeAmyTime&)=delete;
    // Trusted engine-thread call, outside all originals. Root must first pin
    // this module and YYTK for process lifetime, as with NativeStockTime.
    // ownedControllerId is from the actually saved host HOP, never a peer.
    // Rebinding requires the same thread, no active call, and that exact live
    // controller plus owned-world callback. Installation is otherwise once.
    bool Install(DWORD engineThread,std::int64_t ownedControllerId);
    bool CanShutdown() const noexcept;
    bool Shutdown();
    AmyTimeCounts Counts() const noexcept;
    const char* Stage() const noexcept;
    static YYTK::RValue& Dispatch(YYTK::CInstance*,YYTK::CInstance*,YYTK::RValue&,int,YYTK::RValue**);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
