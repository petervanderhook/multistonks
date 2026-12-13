#pragma once
#include "../actor-initialization/host-opening-store.hpp"
#include <array>
#include <cstdint>
#include <optional>

namespace stonks::gameplay {
constexpr std::uint64_t CustodyMax=9007199254740991ULL;
// Native get_stock_allowed_limit(slot), in SHARES. Fractional native limits
// are floored only at the final integer quantity boundary. No price/cash/time
// conversion is performed. Reputation is check_level_rep(4), not raw char[4].
std::optional<std::uint64_t> NativeCustodyLimit(std::uint64_t issued,
    double baseLimit,double perkLimit,unsigned reputationLevel) noexcept;
enum class CustodyCode { Allowed,InvalidInput,CustodyExceeded,InsufficientShares };
// Current trusted issuer baseLimit, not a guest-provided value. Ordinary actors
// have zero perk limit, so reputation cannot raise this cap. Recheck against
// actual private holdings inside the trade transaction; a quote is no grant.
CustodyCode OrdinaryLongBuy(std::uint64_t issued,double baseLimit,
    std::uint64_t held,std::uint64_t quantity) noexcept;
// Selling remains possible when a later native issuer change lowers the cap.
CustodyCode OrdinaryLongSell(std::uint64_t held,std::uint64_t quantity) noexcept;

struct OrdinaryCustodySeed {
    hostopening::Key receipt{},world{},session{},host{};
    hostopening::Digest fingerprint{};
    std::uint64_t creationEpoch=0,requestId=0;
    std::array<double,30> openingBaseLimits{};
};
// Caller supplies the actual immutable Store lookup record after its ordinary
// financial allowlist check. This validates typed limit arrays and zero perks;
// it neither authenticates arbitrary records nor declares whole actor Ready.
// Opening limits are provenance only: each trade needs current issuer limits.
std::optional<OrdinaryCustodySeed> ReadOrdinaryCustodySeed(const hostopening::Record&) noexcept;
const char* CustodyName(CustodyCode) noexcept;
}
