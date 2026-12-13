#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace stonks::actorlegal {
constexpr unsigned CandidateSchema=1;
constexpr unsigned ObservationSchema=1;
enum class Storage { Global };
enum class ProvenCreationKind : std::uint32_t { Real=0 };
struct Descriptor {
    std::string_view name;
    Storage storage=Storage::Global;
    ProvenCreationKind creationSeedKind=ProvenCreationKind::Real;
};
inline constexpr std::array Fields {
    Descriptor{"karma"},Descriptor{"repa"},Descriptor{"turma"},
    Descriptor{"pidozra"},Descriptor{"laywer_hired"},Descriptor{"trade_zab_days"},
    Descriptor{"fca_predupr"},Descriptor{"perhseporushennya"},Descriptor{"fca_points"},
    Descriptor{"days_with_bad_carma"},Descriptor{"illegal"}
};
// PARTIAL raw scalar observations in the native opening reader. All eleven
// exact names occur in saved-global registration and receive REAL(kind0)
// creation seeds in both pinned originals. The numeric constructor does not
// prove kinds after traits, callbacks, later progression or loading. In
// particular hired/warning/illegal names are not evidence of BOOL storage.
// Capture accepts only finite REAL/INT32/INT64 and preserves their exact kinds.
// Missing/UNDEFINED or callback-supplied BOOL/string fields are explicitly
// unavailable numeric observations, never defaulted/coerced/copied as numbers.
// Other unsupported kinds and nonfinite REAL values reject the raw capture.
// These are player reputation, custody/suspicion, hired-lawyer and regulator
// state used by native personal decisions/day processing. They are not NPC,
// company or issuer identifiers. karma/repa can be derived by daily native
// processing; raw observation does not establish an independent source of truth.
// Preserve negative native values (trade_zab_days is seeded -2), exact numeric
// kinds and unavailable fields; do not apply guessed ranges/units or defaults.
// Shared diff_fsa/diff_limits/sud_diff rules, company/NPC indices, narcompany,
// company_shutdown_comp and yakuza/company relationship fields are excluded.
// Existing insader_zaborona capture is separate and must not be duplicated.
constexpr bool AfterCallbacksRuntimeKindsProved=false;
// Controlled fresh GOG slot13 and Steam slot5 opening receipts observed all
// eleven as REAL (38 read-only checks each). This does not prove every trait,
// mod callback, progression or native load path, and grants no legal actions.
constexpr bool ControlledOpeningNumericKindsObserved=true;
constexpr bool BooleanKindsProved=false;
constexpr bool CompleteLegalState=false;
constexpr bool AuthoritativeActorLegalState=false;
}
