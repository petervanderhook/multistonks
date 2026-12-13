#pragma once
#include "native-actor-base.hpp"
#include "character-selection.hpp"
#include <span>

namespace stonks::contactopening {
using Key=hostopening::Key;using Digest=hostopening::Digest;using Value=hostopening::Value;
constexpr std::size_t MaxPeople=actorbase::MaxItems-1;
struct Context {
    Key world{},session{},actor{};
    std::uint64_t requestId=0,incarnation=0,creationEpoch=0,configurationRevision=0;
    Digest canonicalSelectionFingerprint{};
    bool operator==(const Context&)const=default;
};
// Native ordinals are selectors inside this exact registry generation, never
// durable identities by themselves. No names, phone numbers or DS handles.
struct Person {
    Key id{};std::uint64_t ordinal=0,incarnation=0;
    bool operator==(const Person&)const=default;
};
struct FirstWork {bool valid=false;std::int64_t action=0,company=0;};
struct Npc {
    Person person;
    bool employmentListExists=false; // actual native ds_exists(list,2)
    std::optional<FirstWork> firstWork; // actual first-row parser observation
};
struct Registry {
    Key world{};std::uint64_t generation=0,revision=0,humanKol=0,humanKol2=0;
    // Complete actual rows1..humanKol+humanKol2, in native ordinal order.
    std::vector<Npc> people;
};
struct CorporateChoice {
    unsigned company=0;
    // No match is explicit, not a synthetic index. Delta is absent in that case.
    std::optional<Person> firstMatch;
    std::optional<unsigned> increase;
};
struct SocialChoice {Person person;unsigned friendship=0;};
struct PreparedRandom {
    Context context;Key receipt{};
    Digest baseFingerprint{},registryFingerprint{};
    std::vector<std::string> selectedPerks;
    std::optional<std::array<CorporateChoice,2>> corporate;
    std::optional<std::array<SocialChoice,3>> social;
    // Original computes a random existing-contact selection before +22 to ALL
    // contacts. It does not use that selection for writes; retain the actual
    // prepared outcome to bind the one-time draw instead of silently dropping it.
    std::optional<Person> socialUnusedContact;
};
struct Dependencies {
    Context context;
    Registry registry;
    // These come from immutable trusted receipts, independently of supplied
    // DATA. A matching self-computed hash alone does not authenticate a catalog
    // or random result. This module has no wire importer or RNG sampler.
    Digest expectedBaseFingerprint{},expectedRegistryFingerprint{};
    std::optional<PreparedRandom> random;
    Digest expectedRandomFingerprint{};
};
enum class Code { Prepared,InvalidInput,BaseUnavailable,BaseMismatch,UnsupportedBase,
    RegistryUnavailable,RegistryMismatch,MissingRandom,RandomMismatch,UnsupportedPerk,Limit };
struct Opening {
    Context context;Digest baseFingerprint{},registryFingerprint{},randomFingerprint{};
    Key randomReceipt{};std::uint64_t registryGeneration=0,registryRevision=0;
    // Replacement OWNED private values only, never writes to a native array.
    // Calling composition must use this result, not accept arbitrary patches.
    Value::Object fields;
    std::vector<Person> affectedPeople;
    bool sharedNpcWrites=false,wholeActorReady=false,spendable=false;
};
struct Result {Code code=Code::InvalidInput;std::optional<Opening> opening;};
std::optional<Digest> Fingerprint(const Registry&)noexcept;
std::optional<Digest> Fingerprint(const PreparedRandom&)noexcept;
// Actual immutable pre-Gostart base + validated canonical guest perk IDs only.
// Composition must bind Dependencies.context to its approved actor/request and
// replace these selectedIDs from that request; never copy host post-perk state.
// yakuza_rep belongs to scalar composition, not this contact recipe. CEO's
// company/contact creation branch is explicitly unsupported here.
Result Apply(const actorbase::Record&,std::span<const std::string> selectedIds,const Dependencies&)noexcept;
const char* Name(Code)noexcept;
}
