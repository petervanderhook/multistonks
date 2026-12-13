#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace stonks::characterselection {
using Key=std::array<unsigned char,16>;
using Digest=std::array<unsigned char,32>;
constexpr unsigned Schema=1;
constexpr std::size_t MinSelected=1,MaxSelected=3,MaxNameBytes=64;
constexpr std::size_t MaxIdBytes=64,MaxLabelBytes=128,MaxDescriptionBytes=1024,MaxUnlockHintBytes=512,MaxCanonicalBytes=512;
constexpr std::uint64_t MaxRevision=9007199254740991ULL;
// Actual new_trait argument0 registrations, proved independently in both pinned
// originals. These IDs are not translated display labels or native array slots.
inline constexpr std::array<std::string_view,19> NativePerkIds{
    "corporate_insider","social_butterfly","gambler","rich_parents","true_businessman","bookworm",
    "local_celebrity","heavy_drinker","former_monk","debtor","frugal","homeless","cat_lover",
    "loyal_bro","fortune_teller","yakuza_ties","driver","ceo","golden_boy"};
struct Perk {
    std::string id,label,description,unlockHint;
    bool visible=true,unlocked=false,factorySupported=false;
    std::vector<std::string> incompatibleWith;
};
// Filled ONLY by a trusted engine-thread adapter from the actual native registry,
// localized text and unlock evidence. No wire catalog/effect importer exists.
// The fingerprint binds actual catalog/rule/effect evidence, never just UI text.
// An ID-only proposal can be validated/persisted without claiming its effects
// were applied. Factory flags remain false until the actual actor factory exists.
struct Catalog {
    Key world{};
    std::uint64_t configurationRevision=0;
    Digest fingerprint{};
    unsigned minSelected=1,maxSelected=3;
    bool factoryAvailable=false;
    std::vector<Perk> perks;
};
// Native recurring month/day only: the actual birthday UI permits February29
// independently of world year. No birthyear, age, stats or economic inputs.
struct Birthday {unsigned month=0,day=0;bool operator==(const Birthday&)const=default;};
struct Selection {std::string name;std::vector<std::string> selectedPerks;std::optional<Birthday> birthday;};
struct StoredSelection {
    Key world{};
    std::uint64_t configurationRevision=0;
    Digest catalogFingerprint{};
    Selection selection; // canonical sorted IDs, never effect/cash/callback DATA
};
enum class Code { Validated,InvalidCatalog,InvalidName,InvalidCount,DuplicatePerk,UnknownPerk,
    HiddenPerk,LockedPerk,IncompatiblePerks,FactoryUnavailable,UnsupportedPerk,InvalidCanonical,
    InvalidBirthday,MissingBirthday };
bool ValidBirthday(Birthday)noexcept;
bool KnownNativePerk(std::string_view)noexcept;
bool ValidCatalog(const Catalog&)noexcept;
Code Validate(const Catalog&,const Selection&)noexcept;
// Separate factory gate: a validated ID proposal alone never authorizes creating
// an actor, issuing cash/assets, enabling financial actions or wholeActorReady.
Code CreationAllowed(const Catalog&,const Selection&)noexcept;
// Strict canonical bytes include world/config/catalog fingerprint, UTF8 name and
// 1..3 unique byte-sorted native IDs. Explicit birthday selects canonical v2;
// absent birthday preserves the EXACT legacy v1 bytes and remains unavailable
// to CreationAllowed. Decode never invents a birthday for legacy selections.
// Caller supplies authenticated player/session
// separately to CharacterRequest and stores these as canonicalSelection. This
// module has no DB/native mutation/network API and does not replace a factory.
std::optional<std::string> CanonicalSelection(const Catalog&,const Selection&,Code* failure=nullptr)noexcept;
// DATA-only decode of an existing immutable selection, not authentication,
// catalog adoption, current unlock validation, actor creation or a grant.
std::optional<StoredSelection> DecodeCanonical(std::string_view)noexcept;
const char* CodeName(Code)noexcept;
}
