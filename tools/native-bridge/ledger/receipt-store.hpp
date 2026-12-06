#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace stonks::ledger {
using Key = std::array<unsigned char, 16>;
using Digest = std::array<unsigned char, 32>;
constexpr std::uint64_t MaxExactId = 9007199254740991ULL;
constexpr std::size_t MaxPrivateStateBytes = 65516;
constexpr std::size_t MaxReceiptBytes = 4096;

struct Request {
    Key session{}, player{};
    std::uint64_t id = 0;
    Digest fingerprint{}; // SHA-256 computed by the host from the request bytes
};
struct ActorState { std::uint64_t revision = 0; std::string bytes; };
struct OpeningActor { Key player{}; std::string privateState; };
struct Receipt {
    std::uint64_t actorRevision = 0, worldRevision = 0;
    std::string bytes;
};
struct Mutation {
    std::uint64_t expectedActorRevision = 0, expectedWorldRevision = 0;
    std::string privateState;
};
enum class ResultCode { Committed, Duplicate, Missing, Conflict, WrongSession,
    UnknownPlayer, Capacity, InvalidInput, Busy, StorageFailure };
struct Result { ResultCode code = ResultCode::StorageFailure; std::optional<Receipt> receipt; };

// Engine-independent durable storage. State/receipt bytes come ONLY from a
// trusted host adapter after schema, ownership and game-rule validation.
// This class does not execute actions, validate prices, or checkpoint the
// GameMaker world. A DB commit alone cannot prove whole-game crash recovery.
// One caller thread per instance; concurrent instances use SQLite transactions.
class ReceiptStore {
public:
    explicit ReceiptStore(const std::filesystem::path& path);
    ~ReceiptStore();
    ReceiptStore(const ReceiptStore&) = delete;
    ReceiptStore& operator=(const ReceiptStore&) = delete;
    // Never reuse a session ID, including an older completed session.
    ResultCode BeginSession(const Key& session);
    Key CurrentSession();
    std::uint64_t WorldRevision();
    ResultCode AddActor(const Key& player, std::string_view openingState);
    // Trusted fresh-native host seed only, never a packet-supplied balance.
    // Complete approved roster, exact reserved state, actor/world revision0.
    // Stores immutable internally fingerprinted provenance atomically; exact
    // retry is Duplicate before maturity checks and never resets actor state.
    ResultCode InitializeSeed(const Key& session,const Key& seedId,
        std::span<const OpeningActor> openingActors);
    std::optional<ActorState> ReadActor(const Key& player);
    Result Lookup(const Request& request);
    // A mutation atomically replaces one actor state, advances both actor and
    // world revisions once, and stores its receipt. A rejection (null mutation)
    // records the receipt without changing either revision. An exact duplicate
    // returns the original receipt before evaluating any stale revision values.
    Result Record(const Request& request, std::string_view receipt,
        const std::optional<Mutation>& mutation = std::nullopt);
    // A complete newer snapshot can legitimately skip coalesced revisions.
    // Zero selects expectedRevision+1; otherwise newRevision must be greater.
    ResultCode AdvanceWorld(std::uint64_t expectedRevision, std::uint64_t newRevision = 0);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
Digest Fingerprint(std::string_view requestBytes);
const char* ResultName(ResultCode result) noexcept;
}
