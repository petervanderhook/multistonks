#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace stonks::actorwellbeing {
constexpr unsigned CandidateSchema = 1;
constexpr unsigned ObservationSchema = 1;
enum class Storage { Global };
enum class ProvenCreationKind : std::uint32_t { Real = 0 };
struct Descriptor {
    std::string_view name;
    Storage storage = Storage::Global;
    ProvenCreationKind creationSeedKind = ProvenCreationKind::Real;
};
inline constexpr std::array Fields {
    Descriptor{"stress"},Descriptor{"happy"},Descriptor{"cozy"},
    Descriptor{"hospital"},Descriptor{"hospital_days"},Descriptor{"alcoholic"}
};
// PARTIAL fixed scalar observations in the native opening reader. Both original
// controller Create bodies assign REAL(kind0) seeds through proved RValue
// setters. All six names occur in native saved-global registration. This does
// not prove their kinds after traits, callbacks, progression or load. In
// particular hospital/alcoholic names do NOT establish BOOL storage. Keep native
// BOOL distinct from REAL/INT32/INT64; do not coerce it based on semantic labels.
// A controlled Steam starter-character probe observed number/is_real=true and
// is_bool=false. Subsequent actual Steam and GOG opening receipts retained all
// six as REAL at the whole after-callbacks/before-save boundary. Capture accepts
// finite REAL/INT32/INT64 and preserves their exact kinds; BOOL is rejected.
// This witness does not prove every mod callback, trait, progress or load path.
// No guessed0..100 clamp, addiction threshold, hospital duration unit, default,
// reset, synthetic native action or private daily settlement is authorized.
// cozy is recomputed with asset-derived state by Alarm3; it is not an asset grant.
// The original shared calendar, weather, difficulty and NPC graph are excluded.
// Native simulation/control/scene timers remain separate proof obligations.
constexpr bool AfterCallbacksRuntimeKindsProved = false;
constexpr bool ControlledOpeningNumericKindsObserved = true;
constexpr bool BooleanKindsProved = false;
constexpr bool CompleteWellbeing = false;
constexpr bool AuthoritativeActorWellbeing = false;
} // namespace stonks::actorwellbeing
