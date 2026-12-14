#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "../actor-initialization/starting-cash.hpp"
#include "trade-domain.hpp"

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
// Only the current run (or final winner) belongs in the host checkpoint.
struct InfluenceRun {
    Key player{};
    std::uint64_t incarnation=0,first=0,last=0;
    std::string name;
    bool won=false;
    bool operator==(const InfluenceRun&)const=default;
};
struct OpeningActor { Key player{}; std::string privateState; };
struct Receipt {
    std::uint64_t actorRevision = 0, worldRevision = 0;
    std::string bytes;
};
struct Mutation {
    std::uint64_t expectedActorRevision = 0, expectedWorldRevision = 0;
    std::string privateState;
    std::uint64_t expectedIncarnation = 0; // mandatory for configured MP worlds
};
struct CharacterState {
    std::uint64_t incarnation=0,openingCash=0;
    bool retired=false;
};
struct CharacterRequest {
    Key session{},player{},world{};
    std::uint64_t id=0,previousIncarnation=0,expectedActorRevision=0;
    Digest selectionFingerprint{}; // host hash of validated choices, never balances
    std::string canonicalSelection; // trusted bounded canonical selection, not financial DATA
};
enum class ResultCode { Committed, Duplicate, Missing, Conflict, WrongSession,
    UnknownPlayer, Capacity, InvalidInput, Busy, StorageFailure };
struct Result { ResultCode code = ResultCode::StorageFailure; std::optional<Receipt> receipt; };

// Trusted host execution output, never a network DTO. This is the existing
// limited financial domain, not a native actor/day evaluator. A complete native
// executor must supply these results; storage does not invent daily deltas.
struct FinancialDayActor {
    Key player{};
    std::uint64_t expectedRevision=0;
    Digest beforeFingerprint{};
    trade::FinancialState after;
};
struct FinancialDay {
    Key session{},world{};
    std::uint64_t expectedWorldRevision=0;
    Digest nativeExecutionFingerprint{};
    onboarding::Market market;
    std::vector<trade::Issuer> issuers;
    std::vector<FinancialDayActor> actors;
};
struct FinancialDayReceipt {
    std::uint64_t worldRevision=0,marketRevision=0;
    onboarding::Date date;
    Digest fingerprint{},nativeExecutionFingerprint{};
    struct Actor {Key player{};std::uint64_t incarnation=0,revision=0;bool operator==(const Actor&)const=default;};
    std::vector<Actor> actors;
    bool operator==(const FinancialDayReceipt&)const=default;
};
struct FinancialDayResult {ResultCode code=ResultCode::StorageFailure;std::optional<FinancialDayReceipt> receipt;};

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
    InfluenceRun ReadInfluence(const Key& session);
    void SaveInfluence(const Key& session,const InfluenceRun& run);
    // The pair is scoped to a world and survives character replacement.
    std::vector<std::pair<Key,Key>> FriendPairs(const Key& session);
    bool Friends(const Key& session, Key a, Key b);
    void SetFriends(const Key& session, Key a, Key b, bool accepted);
    std::uint64_t WorldRevision();
    ResultCode AddActor(const Key& player, std::string_view openingState);
    // Trusted fresh-native host seed only, never a packet-supplied balance.
    // Complete approved roster, exact reserved state, actor/world revision0.
    // Stores immutable internally fingerprinted provenance atomically; exact
    // retry is Duplicate before maturity checks and never resets actor state.
    ResultCode InitializeSeed(const Key& session,const Key& seedId,
        std::span<const OpeningActor> openingActors);
    // Session lease holder only, once per slot before accepting connections.
    // Never reuse a previously disclosed key for an abandoned creation.
    struct GuestSlot { bool available=false; std::optional<Key> salt; };
    GuestSlot RestoreGuestSlot(const Key& player);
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
    // Production onboarding contract, distinct from the diagnostic seed cohort.
    // No wire/GML endpoint invokes these APIs. The trusted native creation and
    // settled-market adapters must supply world identity and actual unit prices.
    ResultCode ConfigureOnboarding(const Key& session,const onboarding::Config&);
    std::optional<onboarding::Policy> ReadOnboarding();
    std::optional<CharacterState> ReadCharacter(const Key& player);
    std::optional<std::string> ReadCharacterSelection(const Key& player,std::uint64_t incarnation);
    std::optional<ActorState> ReadRetirement(const Key& player,std::uint64_t incarnation);
    ResultCode RecordSettledMarket(const Key& session,std::uint64_t expectedWorldRevision,
        const onboarding::Market&);
    // Computes the grant inside the same DB transaction as private state,
    // incarnation and receipt. Factory is a trusted PURE host codec, not an
    // engine callback. It encodes the explicitly approved private capability
    // subset; a TFIN1 financial-only record never asserts whole actor Ready.
    Result InitializeCharacter(const CharacterRequest&,
        const std::function<std::string(std::uint64_t cash)>& openingState);
    // Caller first computes the complete estate/disposition state through the
    // host transaction adapter. This financial owner's regular-long holdings
    // return to issued supply and its capability is revoked in the SAME commit.
    // Other asset disposition still belongs to that complete estate adapter.
    // No native Game Over callback is bound yet.
    Result RetireCharacter(const Request&,std::uint64_t incarnation,
        std::uint64_t expectedActorRevision,std::string_view disposedPrivateState);
    // One financial owner, SAME actors/receipts/world-revision transaction.
    // All configuration/authorization/quote inputs are trusted host-only seams.
    // Partial HOP or transport readiness alone never enables this capability.
    ResultCode ConfigureTrading(const Key& session,const Key& world);
    // Native market revision is independent of economic WorldRevision. This
    // also records the onboarding settled-price marker in the SAME commit;
    // one market update advances economic WorldRevision by exactly one. After
    // the first CommitFinancialDay, a new date MUST use that joint path.
    ResultCode PublishTradingMarket(const Key& session,const Key& world,
        std::uint64_t expectedWorldRevision,const onboarding::Market&,
        std::span<const trade::Issuer>);
    // Trusted native intraday view only: same date as the last settled marker,
    // strictly newer live market revision. Updates supply/economic revision in
    // one commit, without changing any onboarding/reference/settled prices.
    ResultCode RefreshTradingMarket(const Key& session,const Key& world,
        std::uint64_t expectedWorldRevision,const onboarding::Market& liveFrame,
        std::span<const trade::Issuer>);
    std::uint64_t TradingMarketRevision();
    ResultCode EnableFinancialTrading(const trade::Authorization&);
    ResultCode DisableFinancialTrading(const Key& player);
    std::optional<trade::Capability> ReadFinancialCapability(const Key& player);
    std::optional<trade::IssuerState> ReadIssuer(const Key& issuer);
    ResultCode PublishTradeQuote(const trade::Quote&,std::uint64_t hostNowMs);
    // Context comes only from authenticated connection binding. Intent has no
    // balance/price fields. Host clock is not accepted from request JSON.
    // Both accepted AND economic rejected decisions are durably deduplicated.
    Result ExecuteTrade(const trade::Context&,const trade::Intent&,std::uint64_t hostNowMs);
    // One next calendar day, ALL active financial characters, cash/positions,
    // issuer supply, onboarding market/reference and immutable day receipt in
    // the SAME transaction as trades. No engine work inside SQL. Exact retry
    // returns the historical receipt before revision/lifecycle checks; changed
    // output for an already committed day conflicts. No native checkpoint,
    // complete actor, loss disposition or world-execution proof is implied.
    FinancialDayResult CommitFinancialDay(const FinancialDay&);
    std::optional<FinancialDayReceipt> ReadFinancialDay(const Key& world,onboarding::Date);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
Digest Fingerprint(std::string_view requestBytes);
const char* ResultName(ResultCode result) noexcept;
}
