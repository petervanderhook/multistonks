#pragma once
#include "../ledger/receipt-store.hpp"
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace stonks::guestcreation {
using Key=ledger::Key;
using Digest=ledger::Digest;
constexpr unsigned SelectionSchema=1;
constexpr std::size_t MaxCharacterNameBytes=64,MaxCatalogChoices=32,MaxFinancialOpeningBytes=2048;
enum class Profile { Unvalidated,OrdinaryFinancialV1 };
struct CatalogChoice {
    std::uint32_t id=0; // zero is valid, not an absent-choice sentinel
    Profile profile=Profile::Unvalidated;
    Digest nativeProfileFingerprint{};
};
// Host-only, from pinned constructor rules / actual owned ordinary fresh seed.
// No wire decoder accepts a catalog, fingerprint, profile or configuration.
// OrdinaryFinancialV1 excludes perks, starting assets/company/shorts/margin/loans.
// Native appearance/stats remain host-owned catalog choices, never guest arrays.
struct Catalog {
    Key world{};
    std::uint64_t configurationRevision=0;
    std::vector<CatalogChoice> choices;
};
struct Selection {
    std::string characterName;
    std::uint32_t catalogChoice=0;
};
struct SelectionMetadata {
    Key world{};
    std::uint64_t configurationRevision=0;
    CatalogChoice choice;
    std::string characterName;
};
// Derived only from authenticated worker peer/session/request + trusted current
// world binding. Actor key IS player in the current ReceiptStore. Connection
// generation controls response delivery, not durable creation identity.
struct Context {
    Key session{},player{},world{};
    std::uint64_t requestId=0,previousIncarnation=0,expectedActorRevision=0,configurationRevision=0;
};
struct FinancialOpening { std::string privateState; }; // opaque canonical bytes; embedded NUL is valid DATA
struct FactoryContext {
    const Context& authenticated;
    const CatalogChoice& choice;
    const Selection& selection;
    std::uint64_t openingCash=0,incarnation=0;
};
// Trusted PURE financial codec, invoked INSIDE InitializeCharacter's SQLite
// transaction. No engine/native script, network, disk write, random draw or
// mutation of shared world/other actors. Root's codec must encode and validate
// the complete explicitly LIMITED OrdinaryFinancialV1 financial capability.
// It must use openingCash supplied by ReceiptStore, not client/host-actor wealth.
// nullopt rejects/rolls back. This is NOT a complete native actor factory.
using FinancialOpeningFactory=std::function<std::optional<FinancialOpening>(const FactoryContext&)>;
enum class Code { Prepared,Duplicate,InvalidContext,InvalidCatalog,InvalidSelection,
    FactoryUnavailable,InvalidFinancialOpening,MissingWorld,Conflict,WrongSession,
    UnknownPlayer,Busy,Capacity,StorageFailure };
struct Result {
    Code code=Code::StorageFailure;
    std::optional<ledger::Receipt> receipt;
    // Prepared/Duplicate mean only an atomic financial opening/grant receipt.
    // Duplicate can be historical; ReadStatus + trading gate determine CURRENT
    // lifecycle. Neither result enables trades, replay/loads, publication or Ready.
    static constexpr bool tradingAuthorized=false,wholeActorReady=false;
};
// Canonical bounded host request bytes, including world/configuration/choice
// fingerprint and exact UTF8 name. No normalization, balances or native handles.
// Exposed for policy checks; only Submit computes the trusted ledger fingerprint.
std::optional<std::string> CanonicalSelection(const Context&,const Catalog&,const Selection&,Code* failure=nullptr);
// Strict canonical DATA parser only. Never accepts balances/native arrays or
// authenticates bytes from a peer. Bootstrap uses ONLY the immutable ledger
// row for its authenticated player + exact incarnation, then checks world/config.
std::optional<SelectionMetadata> DecodeCanonical(std::string_view);
Result Submit(ledger::ReceiptStore&,const Context&,const Catalog&,const Selection&,const FinancialOpeningFactory&);
enum class Phase { SelectionPending,FinancialPrepared,Retired,Unavailable };
struct Status {
    Phase phase=Phase::Unavailable;
    std::uint64_t incarnation=0,actorRevision=0;
    static constexpr bool tradingAuthorized=false,wholeActorReady=false;
};
// Returning actors never enter factory or receive a new grant here. A separate
// root-owned gate validates this CURRENT grant/origin/financial state before
// enabling the limited trading adapter; it must not copy cash a second time.
Status ReadStatus(ledger::ReceiptStore&,const Key& session,const Key& world,const Key& player);
// Current lifecycle only; historical incarnation rows are not bootstrap adoption.
// Every argument is host/authenticated binding data, never selection packet IDs.
std::optional<SelectionMetadata> ReadSelection(ledger::ReceiptStore&,const Key& session,const Key& world,const Key& player,
    std::uint64_t incarnation,std::uint64_t expectedConfigurationRevision);
const char* CodeName(Code)noexcept;
}
