#pragma once
#include "../ledger/receipt-store.hpp"
namespace stonks::custody {class Store;}

namespace stonks::cashgrant {
// Trusted authenticated creation affinity; never populated from peer balances.
struct Context {
    ledger::Key session{},world{},player{};
    std::uint64_t configurationRevision=0,creationEpoch=0,incarnation=0,presetCash=0;
    // Host-only policy. The native character creator still initializes a preset
    // before the authenticated grant replaces it. Never trust a client amount.
    std::uint64_t hostStartingCash=0;
    std::uint64_t BaseCash() const { return hostStartingCash?hostStartingCash:presetCash; }
};
struct Fact {
    ledger::Key world{},player{};
    std::uint64_t configurationRevision=0,creationEpoch=0,incarnation=0,presetCash=0,startingCash=0;
    std::uint64_t grantRequestId=0,actorRevision=0,worldRevision=0,marketRevision=0;
    bool scaled=false;
    ledger::Digest grantFingerprint{};
    bool operator==(const Fact&)const=default;
};
enum class Code {Granted,Existing,Returning,Unavailable,Conflict,StorageFailure};
struct Result {Code code=Code::Unavailable;std::optional<Fact> fact;};
// Uses the existing atomic schema4 character-grant transaction. NCG1 actor
// bytes are ONLY grant evidence, never a wallet/actor codec or financial Ready.
// registered=true always returns Returning without initialization/cash writes.
Result Acquire(ledger::ReceiptStore&,const Context&,bool registered) noexcept;
enum class RetirementCode {Retired,Duplicate,Pending,Unavailable,Conflict};
struct RetirementResult {RetirementCode code=RetirementCode::Unavailable;bool sharesReleased=false,grantRetired=false;std::uint64_t custodyWorldRevision=0;};
// Cooperative owner loss report, not remote native-loss/estate attestation.
// Shared custody is fenced/released first, then its grant is retired. A crash
// between stores stays pending/fenced and the same immutable disposition is
// retried; replacement receives no grant until BOTH commits are confirmed.
RetirementResult RetireOwnedCharacter(ledger::ReceiptStore&,custody::Store&,const Context&) noexcept;
// One complete, trusted, settled native frame per calendar date. Intraday
// retries do not move the reference. DB revision is distinct from market rev.
ledger::ResultCode ObserveDaily(ledger::ReceiptStore&,const ledger::Key& session,
    const ledger::Key& world,onboarding::Market) noexcept;
// Strict <=4096-byte flat canonical wire envelope, <=16 fields. Fingerprint
// detects identity/content mismatch, not authentication: transport must supply
// the authenticated host. financialReady is explicitly0; whole actor is not Ready.
std::optional<std::string> Encode(const Fact&) noexcept;
std::optional<Fact> Decode(std::string_view) noexcept;
bool Matches(const Fact&,const Context&) noexcept;
const char* Name(Code) noexcept;
}
