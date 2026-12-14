#pragma once
#include "session-application.hpp"
#include <cstdint>
#include <array>
#include <functional>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace YYTK { struct YYTKInterface; }
namespace stonks::dayhistory { class Archive; }
namespace stonks::initialization { struct ActorRecord; }
namespace stonks::ledger { class ReceiptStore; }
namespace stonks::game {
bool BoundedWorldJson(std::string_view);
// Host-local approved identities only. No join keys or wire-controlled actor
// selection is exposed; the native creation adapter consumes this on its thread.
struct HostBootstrap {
    std::array<unsigned char,16> session{},hostIdentity{};
    std::vector<std::array<unsigned char,16>> approvedActors;
};
struct JoinBootstrap {
    SessionApplicationKey session{},player{};
    std::uint64_t connectionGeneration=0;
    NativeClientPermit permit;
    bool operator==(const JoinBootstrap&)const=default;
};
struct NativePublicWorld {
    std::uint64_t revision=0;
    std::string json;
    std::uint64_t gameSeconds=0;
    int civilDay=0; // host display calendar, separate from elapsed clock and wire snapshot
};
struct SavedPlayerContext {SessionApplicationKey world{},player{};};
enum class SavedPlayerJoin {Unavailable,Started,Rejected};
// Private local supervisor data only. Never serialized in world DATA or GML.
struct LocalHostInvitation {
    SessionApplicationKey session{},identity{};
    std::array<unsigned char,32> secret{};
    std::uint16_t port=0;unsigned count=0;
};
using NativeWorldProducer=std::function<std::optional<NativePublicWorld>()>;
using NativeWorldConsumer=std::function<bool(const JoinBootstrap&,std::string_view)>;
using NativeWorldOrder=std::function<std::optional<std::uint64_t>(std::string_view)>;
using NativeWireWorldDay=std::optional<std::uint64_t>(*)(std::string_view);
enum class NativeActionDelivery {Receipt,OutcomeUnknown};
struct NativeActionResult {
    JoinBootstrap source;
    std::uint64_t requestId=0;
    NativeActionDelivery delivery=NativeActionDelivery::OutcomeUnknown;
    std::string json;
};
// Engine-thread adapter. The transport worker never receives engine pointers.
class NativeSessionBridge {
public:
    NativeSessionBridge(YYTK::YYTKInterface*, std::uint8_t adapter, const std::filesystem::path& directory,
        std::function<void(const std::string&)> logger, std::function<bool()> actorProbe = {});
    ~NativeSessionBridge();
    void Pump();
    bool Hosting() const;
    // Trusted local engine-thread world supervisor only. Starts transport and
    // the durable roster; native world creation/publication remain separate.
    // Never accepts a peer path, script, credential or configuration blob.
    bool StartFreshHost(std::uint16_t port,unsigned playerLimit,bool allInterfaces=false);
    std::optional<LocalHostInvitation> ReadLocalHostInvitation(unsigned index)const;
    bool JoinOwnedLoopback(const LocalHostInvitation&);
    bool SetLocalOwnerInvitationHandler(std::function<bool(unsigned)>);
    // Trusted child supervisor only, before first Pump. The first approved
    // invite is its creator's player, not the first guest of an ordinary host.
    // Enables narrowly typed owner queries on the existing authenticated TLS
    // channel so reopening a frontend does not lose its local pipe authority.
    bool EnableOwnedWorldControl(bool openMarket=false);
    // Trusted checkpoint cut only. DPAPI-encrypted identity data is written
    // inside the private bundle; no keys or filenames arrive from a peer.
    bool SnapshotHostIdentity(const std::filesystem::path&)const;
    bool SetOwnedWorldSaveHandler(std::function<std::string(bool)>);
    // Pump thread only. A positive stock receipt must be covered by a
    // published world checkpoint before the buyer or seller can apply it.
    void RequireStockCheckpoint(std::uint64_t change) noexcept;
    bool IsWorldWorker() const noexcept;
    void WorldCheckpointCommitted(std::uint64_t through) noexcept;
    // Trusted local MP profile only, configured before first Pump. Remember
    // only after its immutable binding agrees with an authenticated permit.
    bool ConfigurePlayerReconnect(const std::filesystem::path&,
        std::function<std::optional<SavedPlayerContext>()>);
    // Display only. Never starts a session or grants host controls.
    bool IsSavedWorldOwner(const SavedPlayerContext&)const noexcept;
    // Explicit local Load Game selection only. Connects with DPAPI credentials;
    // pins session/world/host/player before any native world DATA is applied.
    // Does not authorize loading a native save or relaxing checkpoint checks.
    SavedPlayerJoin ResumeSavedPlayer(const SavedPlayerContext&)noexcept;
    // Engine-thread only. A live continuation also pins the incarnation,
    // rules and session of the controller already in memory.
    bool GuestLinkInterrupted()const;
    SavedPlayerJoin ResumeInterruptedPlayer(const JoinBootstrap&)noexcept;
    // Trusted local host-load coordinator only. Reopens the immutable private
    // session and existing receipt roster; does not load a native save, grant
    // actors, or permit world publication. No GML/packet/path endpoint exists.
    bool StartSavedHost(const SessionApplicationKey& session,std::uint16_t port,bool allInterfaces=false);
    void AllowWorldPublication(bool allowed);
    std::optional<HostBootstrap> GetHostBootstrap() const;
    // A permit is accepted solely from this live authenticated Join connection
    // and must name the identity from the local invite credential.
    std::optional<JoinBootstrap> GetJoinBootstrap() const;
    // Trusted same-engine-thread retirement coordinator only, after the host
    // acknowledged retirement and issued the next incarnation's permit.
    // Starts a NEW character's latest-world baseline; returning characters
    // must retain every ordered pending day. No packet/GML endpoint exists.
    bool BeginReplacementWorldBaseline(const JoinBootstrap&,std::uint64_t retiredIncarnation)noexcept;
    bool SetNativeWorldHandlers(NativeWorldProducer,NativeWorldConsumer,NativeWorldOrder = {},NativeWireWorldDay = nullptr);
    // Sole engine thread, for the host checkpoint provider only.
    dayhistory::Archive& HostDays();
    // Native engine-thread caller only. Shares the existing bounded action
    // channel/counter with bootstrap; a missing ID means nothing was queued.
    std::optional<std::uint64_t> SubmitNativeAction(std::string_view);
    // A response is retained until the native lifecycle explicitly consumes it.
    // Timeout/disconnect is OutcomeUnknown, never permission to refund/replay.
    std::optional<NativeActionResult> TakeNativeActionResult();
    // Independent native coordinators consume only their submitted request.
    // A different/zero ID leaves the retained receipt or unknown outcome intact.
    std::optional<NativeActionResult> TakeNativeActionResultFor(std::uint64_t expectedRequestId);
    // Trusted native creation adapter only; there is no packet/GML binding.
    // Persist before Pump can publish the queued first public world snapshot.
    bool InitializeFreshActors(std::span<const initialization::ActorRecord>);
    // Trusted engine-thread host application only. Providers bind the actual
    // durable world/player; transport readiness never initializes a character.
    bool SetApplicationHandlers(ActorBootstrapProvider,NativeActionHandler);
    // Trusted same-engine-thread host callbacks only; no GML/network binding.
    // Fetch anew for each synchronous callback. Never retain across Pump,
    // Stop, or session reconfiguration; this component owns the store.
    ledger::ReceiptStore* HostReceiptStore() const;
    void Stop();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
