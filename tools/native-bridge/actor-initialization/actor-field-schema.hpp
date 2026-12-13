#pragma once
#include <array>
#include <cstddef>
#include <string_view>

namespace stonks::actorfields {
// Financial DATA observations for the pinned native builds, not a full actor
// codec. Never interpret a numeric value here as a DS handle. loans and bonds
// are native arrays whose entries are structs, not DS lists.
constexpr unsigned FinancialObservationSchema = 1;
enum class Coverage { Partial };
enum class Storage { Global };
enum class Kind { FiniteNumber, ArrayOfStructData };
enum class Scope { PrivateFinancialState, SharedRateDependency };
enum class Availability { ObserveIfPresent };
struct Descriptor {
    std::string_view name;
    Kind kind;
    Scope scope;
    Storage storage = Storage::Global;
    Availability availability = Availability::ObserveIfPresent;
    Coverage coverage = Coverage::Partial;
};

// A missing/undefined field is unavailable, NEVER a fabricated zero/empty array.
// Wrong types, nonfinite numbers, unsupported nested data or exceeded limits
// must reject the field/capture explicitly, without truncation or coercion.
// Array rows retain ALL bounded safe DATA members; Known*Keys below are evidence
// of native reads, not a complete row allowlist and not mandatory row members.
// Preserve scalar kinds through the existing hostopening::Reader/Value codec.
inline constexpr std::array PrivateFinancialFields {
    Descriptor{"loans", Kind::ArrayOfStructData, Scope::PrivateFinancialState},
    Descriptor{"bonds", Kind::ArrayOfStructData, Scope::PrivateFinancialState},
    Descriptor{"deposit", Kind::FiniteNumber, Scope::PrivateFinancialState},
    Descriptor{"depositdays", Kind::FiniteNumber, Scope::PrivateFinancialState},
    Descriptor{"depositprocent", Kind::FiniteNumber, Scope::PrivateFinancialState},
    Descriptor{"deposit_rate", Kind::FiniteNumber, Scope::PrivateFinancialState},
    Descriptor{"bankprocentvzyal", Kind::FiniteNumber, Scope::PrivateFinancialState},
    Descriptor{"loan_accr_day", Kind::FiniteNumber, Scope::PrivateFinancialState},
    Descriptor{"loan_close_key", Kind::FiniteNumber, Scope::PrivateFinancialState},
    Descriptor{"loan_mpaid", Kind::FiniteNumber, Scope::PrivateFinancialState},
    Descriptor{"loan_mint", Kind::FiniteNumber, Scope::PrivateFinancialState}
};
// These feed valuation/quotes and are not holdings to duplicate for each actor.
// Snapshot/version them with the shared world before using financial observations.
inline constexpr std::array SharedRateDependencies {
    Descriptor{"bankprocent", Kind::FiniteNumber, Scope::SharedRateDependency},
    Descriptor{"bank_rate_base", Kind::FiniteNumber, Scope::SharedRateDependency},
    Descriptor{"bonds_mkt_ema", Kind::FiniteNumber, Scope::SharedRateDependency}
};
inline constexpr std::array<std::string_view, 11> KnownLoanKeys {
    "p", "n", "left", "p0", "r", "ppaid", "acc", "iss", "bills", "od", "inst"
};
inline constexpr std::array<std::string_view, 7> KnownBondKeys {
    "n", "c", "d", "r", "cost", "pt", "m"
};

// Limits are capture safety budgets, not inferred native capacities. The entire
// opening must ALSO obey hostopening's aggregate node/byte/depth budgets.
constexpr std::size_t MaxFinancialRows = 256;

// Both original controller Create bodies have typed financial seed assignment
// sites (including native empty-array constructors for loans and bonds). This
// disproves initialization ONLY in Alarm1. It does not guarantee the values
// survive every path and arbitrary after_creating_character mod callbacks.
constexpr bool NativeControlCreateSeedSitesProved = true;

// Current hook: after after_creating_character callbacks inside original gostart,
// BEFORE native Save submission. This boundary does not prove initialized,
// healed, reconciled, saved or authoritative financial state. In particular,
// gostart has already queued control.Alarm[1], whose original body later refreshes
// deposit quotes and values savings. Conditional loan_add_debt is not initialization
// proof for all traits/branches. Do not run loan/bond/deposit sanitizers on capture.
// Record absence explicitly; retain the original raw provenance receipt. A future
// authoritative codec needs the SAME creation epoch/controller after the WHOLE
// original Alarm1 plus matching native async-save/index completion, and a new
// complete field/dependency proof. None of those facts is implied by this schema.
constexpr bool InitializedAtAfterCreationCallbacksProved = false;
constexpr bool PostAlarmCompletenessProved = false;
constexpr bool AuthoritativeActorState = false;
} // namespace stonks::actorfields
