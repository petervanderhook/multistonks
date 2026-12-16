#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace stonks::clientcharacter {
namespace detail {
inline std::optional<unsigned> NativeSaveSlot(std::string_view slot)noexcept{
    constexpr std::string_view prefix="saveslot_";if(!slot.starts_with(prefix))return {};
    const auto digits=slot.substr(prefix.size());if(digits.empty()||digits.size()>2||(digits.size()>1&&digits[0]=='0'))return {};
    unsigned n=0;for(const char c:digits){if(c<'0'||c>'9')return {};n=n*10+static_cast<unsigned>(c-'0');}if(n>=16)return {};return n;
}
// Actual original return/exception is preserved; rejected calls never execute
// original. This helper is also exercised without a runner or an RValue ctor.
template<class Original,class Rejected>decltype(auto) ForwardNativeLoad(bool allowed,Original&& original,Rejected&& rejected){
    if(allowed)return original();return rejected();
}
inline bool ObservePermittedLoad(bool mpOnly,bool allowed,bool onThread,unsigned depth,bool copiedPath,bool callback)noexcept{
    return mpOnly&&allowed&&onThread&&depth==1&&copiedPath&&callback;
}
template<class Original,class Rejected,class Outcome>decltype(auto) ForwardNativeLoadObserved(
    bool allowed,bool observe,Original&& original,Rejected&& rejected,Outcome&& outcome){
    if(!allowed)return rejected();
    struct Post {Outcome& callback;bool enabled,returned=false;
        ~Post()noexcept{if(enabled)try{callback(returned);}catch(...) {}}
    } post{outcome,observe};
    decltype(auto) output=original();post.returned=true;return output;
}
}
struct LoadGuardCounts {std::uint64_t forwarded=0,blocked=0,policyFailures=0,pathRejected=0,scopeRejected=0;};
struct NativeLoadSelection {unsigned slot=0;std::string prefix,path;std::uint64_t index=0,sequence=0;bool operator==(const NativeLoadSelection&)const=default;};
struct TitleLoadRoute {std::optional<NativeLoadSelection> selection;const char* status="This multiplayer save requires Join.";};
enum class HostLoadRoute {Waiting,Started,Rejected};
// Exact full-hash-pinned loadgame/loadstart are intercepted. Default SP runs
// original once. In an explicit MP-only process an empty allowPath callback
// denies ALL native loads. This is an affinity gate, not save/checkpoint proof.
class NativeMultiplayerLoadGuard {
public:
    using ProfileOnly=std::function<bool()>;
    using AllowPath=std::function<bool(std::string_view actualNativePath)>;
    // Trusted local outcome ONLY for an exact permitted MP path. The bounded
    // copied UTF8 view lives only for this callback. true is original normal
    // return, false is original exception unwind. Neither proves async load or
    // after_save_load completion, and neither grants load/actor/recovery Ready.
    // Observer exceptions are isolated; no outcome for SP, denied or nested loads.
    using ObserveOutcome=std::function<void(std::string_view actualNativePath,bool originalReturned)>;
    // One profile is bound to one world and player. Zero means untagged.
    using SlotIncarnation=std::function<std::uint64_t(unsigned)>;
    using TaggedSlot=std::function<bool(unsigned)>;
    using AllowStart=std::function<bool(YYTK::CInstance*,std::string_view,std::string_view)>;
    using StartHost=std::function<HostLoadRoute(YYTK::CInstance*,const NativeLoadSelection&)>;
    NativeMultiplayerLoadGuard(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,ProfileOnly,AllowPath={},ObserveOutcome={});
    ~NativeMultiplayerLoadGuard(); // Shutdown checked before module destruction
    bool Install(DWORD engineThread);
    // Refreshes trusted policy outside native originals on the same thread.
    // A failed callback becomes deny-all; no policy or path DATA is logged.
    void Tick(DWORD engineThread)noexcept;
    // Set once, before cold Install. UI hints never authorize a launch.
    bool ConfigureTitleRouting(SlotIncarnation,AllowStart,TaggedSlot hostSlot={},StartHost={},TaggedSlot ownerHint={});
    // Only this checked original/trampoline route may launch a leased MP load.
    // Its callback independently verifies the current authenticated rejoin.
    bool RunTrustedLoadStart(YYTK::CInstance*,std::string_view path,std::string_view slot);
    std::optional<TitleLoadRoute> TakeTitleLoadRoute();
    std::uint16_t NativeSaveMarkerMask()const noexcept;
    std::uint16_t RetiredMarkerMask()const noexcept;
    std::uint16_t NativeHostMarkerMask()const noexcept;
    bool CanShutdown()const noexcept;
    bool Shutdown();
    LoadGuardCounts Counts()const noexcept;
    const char* Stage()const noexcept;
    static YYTK::RValue& Dispatch(YYTK::CInstance*,YYTK::CInstance*,YYTK::RValue&,int,YYTK::RValue**);
    static YYTK::RValue& DispatchStart(YYTK::CInstance*,YYTK::CInstance*,YYTK::RValue&,int,YYTK::RValue**);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
