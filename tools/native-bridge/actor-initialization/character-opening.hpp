#pragma once
#include "native-actor-base.hpp"
#include "native-perk-draft.hpp"
#include "private-asset-opening.hpp"
#include "private-contacts-opening.hpp"

namespace stonks::characteropening {
namespace h=hostopening;
constexpr unsigned Schema=1;
constexpr std::size_t MaxEncodedBytes=actorbase::MaxBytes*2;
struct Request {
    // Trusted authenticated actor/request and host-allocated opening epoch.
    // These identify the new actor, independently of the source host capture.
    perkdraft::Context context;
    std::uint64_t incarnation=0,configurationRevision=0;
    std::string canonicalSelection;
};
// Host-owned observation of the current canonical calendar, NOT a wire DTO.
// nativeDay/nativeMonthKey must be actual REAL results of the pinned pure
// bonds_today/loan_month_key helpers. Civil fields cross-check their epoch.
struct LoanCalendar {
    perkdraft::Context context;
    std::uint64_t incarnation=0,configurationRevision=0;
    int year=0;unsigned month=0,day=0;
    double nativeDay=0,nativeMonthKey=0;
};
struct Dependencies {
    std::optional<assetopening::PriceDependency> richParentsHouseValue;
    std::optional<contactopening::Dependencies> contacts;
    std::optional<LoanCalendar> loanCalendar;
};
enum class Pending : unsigned {
    FullPrivateActorSchema,ConstructorDefaultsProof,BirthdaySelection,
    NativeDerivedCaches,OpeningHistoryAndMods,IncompleteBase,AssetRecipe,
    DurableAssetIdentities,ContactRecipe,StableNpcBindings,LoanSchedule,
    InitialIssuerAllocation,SharedCompanyStart,NegativeOpeningCash
};
struct LoanIntent {double principal=0,nativeRate=0.03;};
struct LoanWitness {
    LoanCalendar calendar;
    double previousAccrualDay=0,previousCloseKey=0;
};
struct ContactWitness {
    h::Digest registryFingerprint{},randomFingerprint{};h::Key randomReceipt{};
    std::uint64_t registryGeneration=0,registryRevision=0;
    std::vector<contactopening::Person> affectedPeople;
};
struct Projection {
    unsigned schema=Schema;
    Request request;
    h::Provenance sourceProvenance;
    h::Digest sourceBaseFingerprint{},nativeDraftFingerprint{},catalogFingerprint{},fingerprint{};
    std::string sourcePartitionSha256;
    double hostStartingCash=0;
    h::Value::Object fields;
    std::vector<assetopening::Origin> houseOrigins,carOrigins;
    std::optional<LoanIntent> loanIntent;
    std::optional<ContactWitness> contacts;
    std::optional<assetopening::Code> assetRecipeCode;
    std::optional<contactopening::Code> contactRecipeCode;
    std::vector<Pending> pending;
    bool wholeActorReady=false,spendable=false,financialEnabled=false;
    // Present only when the exact fresh native loan/tracker recipe completed.
    // Existing loans never take this opening-only path. No grant/authority.
    std::optional<LoanWitness> loanWitness;
};
enum class Code {PartialProjected,InvalidRequest,InvalidSelection,InvalidBase,InvalidRules,
    InvalidDraft,UnsupportedNumericType,Limit,Unavailable};
enum class Stage {Request,Selection,Base,Rules,Draft,Scalars,Assets,Contacts,Canonical,Complete};
struct Result {Code code=Code::InvalidRequest;std::optional<Projection> projection;Stage stage=Stage::Request;};
// Pure, bounded DATA projection. All inputs are trusted host-owned evidence,
// never wire economic state. The caller must obtain the base/fingerprint from
// its immutable private receipt and use the actual successful native draft.
// Native base selection inputs (name, traits, birthday) are not guest defaults.
// Validated guest name/traits replace them; unprovided birthdays stay pending.
// No GML, fake CInstance/global swap, RNG, native writes, actor/grant or Ready.
Result Project(const Request&,const characterselection::Catalog&,
    const creation::Record& sourceCreation,const actorbase::Record& sourceBase,
    const h::Digest& trustedBaseFingerprint,const perkdraft::Draft&,
    const Dependencies& = {})noexcept;
struct Encoded {Code code=Code::InvalidRequest;std::string bytes;};
Encoded Encode(const Projection&)noexcept;
bool Validate(const Projection&)noexcept;
const char* Name(Code)noexcept;
const char* Name(Stage)noexcept;
const char* Name(Pending)noexcept;
}
