#pragma once
#include "character-opening.hpp"
#include <functional>

namespace stonks::characteropening {
enum class WorldCode {Projected,InvalidInput,WrongThread,Reentrant,WrongOwner,
    SourceUnavailable,NativePinRejected,NativeShape,NativeChanged,Unavailable};
struct WorldResult {
    WorldCode code=WorldCode::InvalidInput;
    Result projection;
    const char* stage="input"; // fixed labels only; no price/name/identity logs
    bool propertyPriceObserved=false;
};
namespace worlddetail {
// Pure preflight shared by the actual adapter and DATA-only checks. The
// adapter obtains source exclusively from Store.LookupWorld, never the wire.
bool SourceMatches(const Request&,const creation::Record&,const actorbase::Record&,
    const h::Digest& trustedBaseFingerprint,const h::Record&,bool steam)noexcept;
std::optional<assetopening::PriceDependency> PriceObservation(
    const h::Value& before,const h::Value& after,std::string_view nativeText)noexcept;
// Gostart's actual REAL(15) * scalar Global.price_building expression.
// It is not an array lookup. Only exact supported native numeric DATA enters.
std::optional<h::Value> RichParentsValue(const h::Value& basePrice)noexcept;
}
// A factory dependency provider, not a character/world observer or grant.
// Project performs the existing pure projection using actual current host
// REAL(15) * scalar price_building and native string(value) for Rich Parents. It never reads
// source-host post-perk houses and never accepts a peer-supplied price token.
// Construction installs no hooks and makes no engine calls. Call solely on
// the bound engine thread, outside native originals/load/save/settlement.
class NativeOpeningWorld {
public:
    // Must check actual HOST role, current session/world/creation lifecycle
    // and local controller ownership. A matching instance ID alone does not
    // prove a world, especially across process restarts. No default permit.
    using OwnsHost=std::function<bool(const h::Provenance&)>;
    NativeOpeningWorld(YYTK::YYTKInterface*,bool steam,OwnsHost);
    bool BindEngineThread(DWORD)noexcept;
    WorldResult Project(h::Store& immutableHostOpenings,const Request&,
        const characterselection::Catalog&,const creation::Record& sourceCreation,
        const actorbase::Record& sourceBase,const h::Digest& trustedBaseFingerprint,
        const perkdraft::Draft&,Dependencies = {})noexcept;
private:
    YYTK::YYTKInterface* engine_;bool steam_,running_=false;DWORD thread_=0;OwnsHost owns_;
};
const char* Name(WorldCode)noexcept;
}
