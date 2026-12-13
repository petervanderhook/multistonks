#pragma once
#include "host-opening.hpp"
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>

namespace stonks::mpprofile {
using Key=hostopening::Key;
struct Context {Key world{},player{};bool operator==(const Context&)const=default;};
struct LocalSlotTag {Context context;unsigned slot=0;std::uint64_t incarnation=0;};
enum class Code {Disabled,OpenedUnbound,OpenedBound,Bound,Reserved,Duplicate,
    InvalidInput,ProfileUnavailable,RequiresRelaunch,NativeDataPresent,Conflict,StorageFailure};
struct Status {
    Code code=Code::Disabled;
    const char* stage="disabled"; // fixed labels only; never native DATA/paths
    bool requested=false,opened=false,bound=false;
    bool affinityOnly=true,checkpointProven=false,wholeActorReady=false;
};
// Explicit local opt-in ONLY. Default-off leaves normal SP launch untouched.
// An MP process never changes the runner's cached APPDATA roots. The separate
// preparation helper creates mp-profile.json in an existing isolated profile;
// this verifies exact l/r process roots, current executable and image hash.
// Root must gate native SP Start/Load in this process; launch SP separately.
// Root supplies authenticated Context; no GML/network metadata import exists.
class NativeMultiplayerProfile {
public:
    explicit NativeMultiplayerProfile(hostopening::Edition);
    ~NativeMultiplayerProfile();
    NativeMultiplayerProfile(const NativeMultiplayerProfile&)=delete;
    NativeMultiplayerProfile& operator=(const NativeMultiplayerProfile&)=delete;
    // Optional trusted local development policy for an equivalent prepared
    // game copy. Manifest hash, private roots, exclusive lock and all immutable
    // actor/slot tags remain checked. No callback/path is accepted from DATA.
    Code OpenCurrentProcess(bool explicitMultiplayerOptIn,
        const std::function<bool(const std::filesystem::path&)>& equivalentImage={});
    // First bind requires no actual native character/world files or index
    // rows. Boot settings/unlock DATA and a strictly empty native index are
    // permitted. Immutable binding: another world/player requires relaunch.
    Code Bind(const Context&);
    // NCC calls from its trusted empty-slot preparer BEFORE destructive native
    // assignment/creation. Never retags an existing slot or fabricates a save.
    // A same-context/incarnation retry is Duplicate. Native original slot
    // existence/decoder checks remain necessary and must never be bypassed.
    Code ReserveSlot(const Context&,unsigned slot,std::uint64_t incarnation);
    bool AllowsNativeSave(const Context&,unsigned slot,std::uint64_t incarnation)const noexcept;
    bool AllowsNativeLoad(const Context&,unsigned slot,std::uint64_t incarnation)const noexcept;
    std::uint16_t MatchingSlots(const Context&,std::uint64_t incarnation)const noexcept;
    // Local UI affinity hint from already validated immutable sidecars ONLY.
    // Not authentication, native-row existence or permission to load.
    std::optional<LocalSlotTag> InspectLocalSlot(unsigned slot)const noexcept;
    std::optional<Context> InspectBinding()const noexcept;
    bool AllowsSinglePlayerStart()const noexcept;
    std::filesystem::path NativeGameRoot()const;
    Status Inspect()const noexcept;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
namespace detail {
// Pure strict savedb.9800 EMPTY-index check; not a native save decoder.
// Only version3 empty manual/auto/quick count/next entries are supported.
bool EmptyNativeIndex(std::string_view)noexcept;
}
}
