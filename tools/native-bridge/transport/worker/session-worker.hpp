#pragma once
#include "../../session-limits.hpp"
#include <array>
#include "voice-channel.hpp"
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <optional>
#include <vector>

namespace stonks::transport {
// A dedicated world worker has no player. Its creator connects like any friend.
constexpr unsigned MaxPlayerConnections = stonks::PlayerCapacity;
constexpr std::uint16_t ProtocolVersion = 4;
// Wire compatibility only. Stored world snapshots retain their v5 format.
constexpr std::uint16_t WorldSchemaVersion = 16; // shared settlement for fixed-price News offers
constexpr std::size_t MaxFrameBytes = 64 * 1024;
constexpr std::size_t MaxWorldBytes = MaxFrameBytes - 20;
using Identity = std::array<unsigned char, 16>;
using SessionId = std::array<unsigned char, 16>;
constexpr std::size_t MaxActionBytes = 4096;
constexpr std::size_t MaxPendingActions = 16;
constexpr std::size_t MaxPendingReceipts = MaxPlayerConnections*2;
constexpr std::uint64_t MaxExactRequestId = (std::uint64_t{1} << 53) - 1;
enum class Adapter : std::uint8_t { Steam = 1, Gog = 2 };
enum class Role : std::uint8_t { Host = 1, Guest = 2 };
enum class MessageType : std::uint8_t { Hello = 1, Welcome = 2, World = 3,
    ActionRequest = 4, ActionReceipt = 5, VoiceGrant = 6, Voice = 7 };
enum class EventType { Listening, Connected, PeerJoined, WorldSnapshot, Disconnected,
    Rejected, QueueOverflow, Error, Stopped, ActionRequest, ActionReceipt, ActionFailed };
enum class Reason { None, InvalidConfiguration, ProcessWorkerBusy, SocketFailure,
    CryptoFailure, AuthenticationFailed, Timeout, ProtocolMismatch, MalformedFrame,
    OversizedFrame, RoleViolation, DuplicateIdentity, Capacity, SlowPeer, PeerClosed,
    LocalStop, QueuePressure, InvalidSession, InvalidRequestId, StaleRequestId, RateLimited };
enum class PublishResult { Queued, NotHost, Stopped, InvalidPayload, StaleRevision, QueueFull };
enum class ActionResult { Queued, NotGuest, NotHost, Stopped, NotConnected,
    InvalidSession, InvalidRequestId, InvalidPayload, StaleRequestId,
    UnknownRequest, QueueFull, RateLimited, StaleConnection };

struct Credential {
    Identity identity{};
    std::array<unsigned char, 32> key{};
    ~Credential();
};
// OS CSPRNG; independent of PSA. Never prints or persists credentials.
bool GenerateCredential(Credential& credential) noexcept;
// Local Host setting only. Never taken from a peer frame or arbitrary address.
enum class ListenScope : std::uint8_t { Loopback=0, AllInterfaces=1 };
constexpr const char* ListenAddress(ListenScope scope) noexcept {
    switch(scope){case ListenScope::Loopback:return "127.0.0.1";case ListenScope::AllInterfaces:return "0.0.0.0";}
    return nullptr;
}
inline std::optional<ListenScope> ParseListenScope(std::string_view value) noexcept {
    if(value=="loopback")return ListenScope::Loopback;
    if(value=="all")return ListenScope::AllInterfaces;
    return {};
}
struct HostOptions {
    ListenScope listenScope=ListenScope::Loopback;
    std::uint16_t port = 0;
    Adapter adapter = Adapter::Steam;
    std::vector<Credential> guests; // 1..8 distinct identities AND distinct keys
    // Trusted local persisted-world identity only; never accepted from a peer.
    // Empty keeps the transport-only caller's fresh CSPRNG session behavior.
    std::optional<SessionId> savedSession;
    std::chrono::milliseconds handshakeTimeout{5000};
    std::chrono::milliseconds sendTimeout{15000};
    // Only the game can mark unassigned player slots. Saved players stay reserved.
    std::array<bool,MaxPlayerConnections> openSlots{};
};
struct JoinOptions {
    std::string hostAddress = "127.0.0.1"; // numeric IPv4; no DNS on engine thread
    std::uint16_t port = 0;
    Adapter adapter = Adapter::Gog;
    Credential credential;
    // Trusted native adapter only: pure bounded DATA decoder, no captured
    // state/engine access. Null preserves transport-only ordered delivery.
    std::optional<std::uint64_t> (*worldDay)(std::string_view)=nullptr;
    std::chrono::milliseconds handshakeTimeout{5000};
    std::chrono::milliseconds sendTimeout{15000};
    // Local Load Game only. A saved host can still be starting its worker.
    bool waitForSavedHost=false;
    bool newPlayer=false;
};
struct Event {
    EventType type = EventType::Error;
    Reason reason = Reason::None;
    Identity peer{};
    Adapter adapter = Adapter::Steam;
    std::uint16_t port = 0;
    std::uint64_t revision = 0;
    std::string worldJson;
    SessionId sessionId{};
    std::uint64_t requestId = 0;
    MessageType messageType = MessageType::World;
    std::string actionJson;
    std::uint64_t connectionGeneration = 0; // opaque local TCP lifetime, never a ledger key
    std::optional<std::uint64_t> worldDay; // locally decoded; never a wire field
};
struct PeerStatus { Identity identity{}; Adapter adapter = Adapter::Steam;
    std::uint64_t connectionGeneration = 0; };
struct Status {
    bool running = false;
    Role role = Role::Guest;
    std::uint16_t port = 0;
    std::vector<PeerStatus> peers;
    bool ready = false;
    SessionId sessionId{};
};

class SessionWorker {
public:
    SessionWorker();
    ~SessionWorker();
    SessionWorker(const SessionWorker&) = delete;
    SessionWorker& operator=(const SessionWorker&) = delete;
    // Validate/copy configuration and start one worker. Network failures arrive via Poll.
    // One active worker per process: the pinned PSA libraries are not concurrent-call builds.
    // Drain reliable action/failure events before restarting; otherwise QueuePressure.
    bool StartHost(HostOptions options, Reason* failure = nullptr);
    bool Join(JoinOptions options, Reason* failure = nullptr);
    std::optional<Credential> TakePairedCredential();
    // Host only. Coalesce ticks within a day. Undated publishers keep latest-only behavior.
    // Opaque UTF-8 JSON bytes: caller validates its world schema; never interpreted as code.
    PublishResult PublishWorld(std::uint64_t revision, std::string worldJson,
        std::optional<std::uint64_t> day = {});
    // Queued means accepted locally, never financial commitment/delivery confirmation.
    // Guest IDs strictly increase per connection; application owns idempotent
    // ledgers keyed by session/identity/request ID across reconnects/retries.
    ActionResult SubmitGuestAction(const SessionId& session, std::uint64_t requestId,
        std::string actionJson);
    // The target identity comes from ActionRequest.peer (authenticated TLS identity).
    // Echo ActionRequest.connectionGeneration unchanged. Only that authenticated
    // TCP lifetime's pending request can receive a receipt; reconnects need a new event.
    ActionResult SendActionReceipt(const SessionId& session, const Identity& target,
        std::uint64_t connectionGeneration, std::uint64_t requestId, std::string receiptJson);
    std::vector<Event> Poll(std::size_t maximum = 32);
    Status GetStatus() const;
    void SetVoiceRoutes(const SessionId&,const voice::Routes&);
    std::shared_ptr<voice::Channel> GuestVoice()const;
    // Nonblocking request. No socket shutdown/crypto operation on the caller's thread.
    void Stop() noexcept;
    bool IsStopped() const noexcept;
    // Optional bounded wait for CLI/tests or module-unload coordination (not a frame hook).
    bool WaitStopped(std::chrono::milliseconds timeout) const;
private:
#if defined(STONKS_TRANSPORT_TESTING)
    friend struct WorkerLifecycleInspector;
    friend struct WorkerActionInspector;
#endif
    struct Impl;
    std::shared_ptr<Impl> impl_;
};
const char* EventName(EventType type) noexcept;
const char* ReasonName(Reason reason) noexcept;
const char* ActionResultName(ActionResult result) noexcept;
}
