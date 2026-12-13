#pragma once
#include "../session-limits.hpp"
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <vector>
namespace stonks::initialization {
using Key=std::array<unsigned char,16>;
constexpr std::size_t Slots=30,CharacterStats=7,MaxActors=stonks::PlayerCapacity;
constexpr std::uint64_t MaxExact=9007199254740991ULL;
constexpr double Unknown=std::numeric_limits<double>::quiet_NaN();
enum class Edition { Steam, Gog };
enum class Code { Armed, Captured, Minted, Duplicate, InvalidSession,
    InvalidSelection, InvalidIdentity, Capacity, NotArmed, WrongBoundary,
    WrongCreation, Progressed, UnsupportedProfile, InvalidSnapshot,
    NotCaptured, NotApproved };
struct Selection {
    bool hostApproved=false,ordinary=false,noTraits=false,noStartingShares=false,noCompanyStart=false;
    double nativeCashBeforeGostart=Unknown; // actual native fresh value, never a packet/default
    std::uint64_t configurationRevision=0;
};
struct NativeSnapshot {
    double cash=Unknown,debt=Unknown,income=Unknown,spending=Unknown;
    double commission=Unknown,shortMultiplier=Unknown,quoteBonus=Unknown;
    double nativeTimer=Unknown,newgameFirstTurn=Unknown,newday=Unknown;
    std::array<double,Slots> holdings{},average{},purchased{},companySpending{},perkLimit{},regulatoryLimit{},shortOwned{},borrowed{};
    std::array<double,CharacterStats> character{};
    std::uint64_t backingCapacity=0,selectedTraits=UINT64_MAX,ownedHouses=UINT64_MAX,ownedCars=UINT64_MAX,logEntries=UINT64_MAX;
    bool derivedQuoteInputsVerified=false,eligibilityVerified=false,ordinaryAccess=false;
    NativeSnapshot();
    bool operator==(const NativeSnapshot&)const=default;
};
struct Completion {
    Edition edition=Edition::Steam;
    std::uint64_t scriptEntryRva=0,eventCallRva=0,creationNonce=0,configurationRevision=0,hostTick=0;
    std::int64_t controllerId=-1;
};
struct ActorRecord {
    Key session{},identity{},seedId{};
    NativeSnapshot opening;
    std::uint64_t revision=0,creationNonce=0,capturedHostTick=0;
    bool approved=true,initialized=true,spendable=false; // DTO only; integration remains disabled
};
struct MintResult {Code code=Code::NotCaptured;std::optional<ActorRecord> actor;};
// Trusted host engine-thread lifecycle adapter only. There is deliberately no
// JSON/network initializer and no API accepting guest balances. Caller persists
// frozen seed + mint receipts before any later spendable initialization.
class FreshInitializer {
public:
    Code BeginFresh(const Key& session,const Key& seedId,std::uint64_t creationNonce,
        const Selection&,std::span<const Key> approvedActors);
    Code Capture(const Completion&,const NativeSnapshot&);
    // Call on save load/reconstruction, first economic world advance/settlement,
    // changed creation selection or a canceled/new controller before Capture.
    void Invalidate()noexcept;
    MintResult Mint(const Key& actor);
    bool HasSeed()const noexcept{return snapshot_.has_value();}
private:
    Key session_{},seedId_{};
    std::uint64_t nonce_=0,tick_=0;
    Selection selection_{};
    bool armed_=false,invalidated_=false;
    std::vector<Key> approved_;
    std::vector<ActorRecord> minted_;
    std::optional<NativeSnapshot> snapshot_;
};
const char* CodeName(Code)noexcept;
}
