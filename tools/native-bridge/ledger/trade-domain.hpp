#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace stonks::trade {
using Key=std::array<unsigned char,16>;
using Digest=std::array<unsigned char,32>;
constexpr std::uint64_t Max=9007199254740991ULL;
constexpr std::size_t MaxPositions=30,MaxIssuers=30;
constexpr unsigned FinancialSchema=1,TradePolicy=1;
struct Position {
    Key issuer{};
    std::uint64_t quantity=0,costBasis=0;
    bool operator==(const Position&)const=default;
};
// Narrow private financial state only. No whole actor Ready, shorts, credit,
// loans, margin, tax/daily simulation or native-world checkpoint follows.
struct FinancialState {
    std::uint64_t incarnation=0,cash=0,debt=0;
    std::vector<Position> positions; // strict issuer order, positive quantities
    bool operator==(const FinancialState&)const=default;
};
// Strict bounded canonical TFIN1 codec. No network importer invokes Decode.
std::optional<std::string> Encode(const FinancialState&);
std::optional<FinancialState> Decode(std::string_view);
bool Valid(const FinancialState&)noexcept;
enum class Side : unsigned { Buy=1,Sell=2 };
struct Context {Key session{},world{},player{};bool operator==(const Context&)const=default;}; // authenticated host adapter ONLY
struct Intent {
    std::uint64_t requestId=0,incarnation=0,actorRevision=0,worldRevision=0,marketRevision=0,issuerRevision=0;
    Key issuer{},quote{};
    std::uint64_t quantity=0;
    Side side=Side::Buy;
}; // no guest balances, prices, fees, source receipt or callback names
// Trusted native quote observation: fixed actor/quantity/side, not unit price
// guessed by this domain. Root supplies native quote parity/purity proof.
struct Quote {
    Context context;
    Key id{},issuer{};
    std::uint64_t incarnation=0,actorRevision=0,worldRevision=0,marketRevision=0,issuerRevision=0;
    std::uint64_t quantity=0,gross=0,fee=0,issuedAtMs=0,expiresAtMs=0;
    Digest nativeInputFingerprint{};
    Side side=Side::Buy;
    bool operator==(const Quote&)const=default;
};
struct Issuer {
    Key id{};
    std::uint64_t revision=0,issued=0,outsideOwned=0;
    bool active=true;
    // Trusted current native ordinary zero-perk custody allowance, in SHARES.
    // Legacy fixtures/migrations default to the exact-integer ceiling; native
    // adapters must explicitly provide the observed bounded allowance.
    std::uint64_t ordinaryLongLimit=Max;
    bool operator==(const Issuer&)const=default;
};
struct IssuerState : Issuer {std::uint64_t available=0;};
// Host-only gate after actual creation/grant and financial-subset validation.
// These booleans describe separately proven adapter obligations, never flags
// accepted from peers or inferred from a Partial HOP receipt alone.
struct Authorization {
    Context context;
    std::uint64_t incarnation=0,actorRevision=0,worldRevision=0;
    Key sourceReceipt{};
    Digest sourceFingerprint{};
    bool ordinaryLongOnly=false,sourceFinancialsVerified=false;
    bool soleFinancialAuthority=false,nativeActionsIntercepted=false;
};
struct Capability {
    std::uint64_t incarnation=0;
    Key sourceReceipt{};
    Digest sourceFingerprint{};
    bool regularLongTrading=false;
};
enum class Outcome { Accepted,FinancialDisabled,RetiredCharacter,StaleActor,StaleWorld,
    StaleIssuer,QuoteMissing,QuoteMismatch,QuoteExpired,QuoteConsumed,IssuerUnavailable,
    InsufficientCash,InsufficientShares,SupplyExceeded,CustodyExceeded,Overflow,InvalidState };
struct Mutation {
    Outcome outcome=Outcome::InvalidState;
    FinancialState state;
    std::uint64_t available=0;
};
bool ValidContext(const Context&)noexcept;
bool ValidIntent(const Intent&)noexcept;
bool ValidQuote(const Quote&)noexcept;
std::string RequestFrame(const Context&,const Intent&);
std::optional<std::string> EncodeQuote(const Quote&);
std::optional<Quote> DecodeQuote(std::string_view);
Mutation Apply(const FinancialState&,const IssuerState&,const Quote&);
const char* Name(Outcome)noexcept;
}
