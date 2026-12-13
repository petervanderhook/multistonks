#pragma once
#include "host-opening.hpp"
#include <span>

namespace stonks::assetopening {
namespace h=hostopening;
constexpr unsigned Schema=1;
constexpr std::size_t MaxRows=256,MaxRowBytes=h::MaxStringBytes;
// Actual trusted WORLD dependency, observed before applying this recipe:
// REAL(15) * scalar price_building and its actual native string(value) result. The pure
// recipe validates finite numeric/token agreement but does not claim to
// reproduce native string formatting for arbitrary prices. No peer importer.
struct PriceDependency {h::Value numeric;std::string nativeText;};
struct Input {
    // Owned native underscore-framed STRING rows, not DS operands. Preserve
    // interior empties; a leading framing slot is still in the index space.
    h::Value::Array houses,cars;
    std::optional<PriceDependency> richParentsHouseValue;
};
struct Origin {
    // Provenance only. Neither a native list position nor a model/composite
    // string is a durable asset ID. The eventual host transaction owns IDs.
    std::optional<std::size_t> baseOrdinal;
    bool driverAdded=false;
    bool operator==(const Origin&)const=default;
};
struct Draft {
    unsigned schema=Schema;
    h::Value::Array houses,cars;
    std::vector<Origin> houseOrigins,carOrigins;
    bool richParentsApplied=false,homelessApplied=false,driverApplied=false;
    // Detached inventory recipe only. Native caches/queues and durable asset
    // identities still need their own application/transaction boundary.
    bool nativeDerivedCachesPending=true,wholeActorReady=false,spendable=false;
};
enum class Code {Applied,InvalidSelection,UnsupportedSharedCompany,
    MissingPriceDependency,InvalidPriceDependency,InvalidRows,Limit};
struct Result {Code code=Code::InvalidRows;std::optional<Draft> draft;};
// Pure ordered native Gostart asset subset. Caller supplies the actual fresh
// pre-Gostart owned rows, NOT another actor's post-perk inventory. Applies
// RichParents -> Homeless -> Driver, exactly as the pinned originals do.
// Other known perk IDs are left to their dedicated recipes. CEO explicitly
// fails: its deferred company intent is not an ordinary private asset grant.
// No native calls, mutation, RNG, persistence, grant or Ready authority.
Result Apply(const Input&,std::span<const std::string> selectedPerks)noexcept;
const char* Name(Code)noexcept;
}
