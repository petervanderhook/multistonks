#pragma once
#include <array>
#include <cstddef>
#include <string_view>

namespace stonks::actoridentity {
constexpr unsigned ObservationSchema = 2;
constexpr std::size_t MaxNameBytes = 4096; // capture budget; native UI maximum unproved
constexpr std::size_t MaxPortraitStringBytes = 4096;
constexpr std::size_t MaxPortraitPartItems = 256; // independent capture budget
constexpr std::size_t PortraitSourceIndex = 0;
enum class Kind { String, FiniteNumber, ArrayData };
struct Descriptor {std::string_view name;Kind kind;};
inline constexpr std::array GlobalFields {
    Descriptor{"myname",Kind::String},
    Descriptor{"birthday_month",Kind::FiniteNumber},
    Descriptor{"birthday_day",Kind::FiniteNumber}
};
inline constexpr std::array PortraitFields {
    Descriptor{"human_sex",Kind::FiniteNumber},
    Descriptor{"human_face",Kind::ArrayData},
    Descriptor{"human_eye",Kind::ArrayData},
    Descriptor{"human_hair",Kind::ArrayData},
    Descriptor{"human_body",Kind::ArrayData},
    Descriptor{"human_rot",Kind::ArrayData},
    Descriptor{"human_nose",Kind::ArrayData},
    Descriptor{"human_sprite_unique",Kind::String}
};
// PARTIAL observations after native creation mod callbacks, before Save. This
// captures the actual native name, never Host-form playerName/gameName. Birthdays
// remain raw saved scalar observations: no guessed range/default/reconciliation.
// Native savedb_build_portrait_json reads these eight GLOBAL arrays at index0;
// native character Draw reads/writes that same player row. They are not local
// controller sex/face fields. Other rows are shared NPC state and are excluded.
// GetArraySize>0 then GetArrayEntry0 only: no whole-array copy/iteration or256
// backing bound on potentially large shared NPC arrays. A controlled GOG live
// type-only witness established numeric sex, six ARRAY parts and STRING unique;
// the two native save builders copy row0 whole, not presumed numeric components.
// Schema2 retains every bounded safe nested DATA item in each part array with the
// same aggregate Reader budgets. No guessed part length/component type or ID.
// Unique string can be empty; preserve it without asset-name interpretation.
// REF/method/accessor/nonfinite/unsupported nested values reject; no coercion or
// portrait/parsing/setter scripts. This is not a canonical asset/portrait codec.
// human_sprite_unique is read into native portrait JSON but is not in the native
// saved array-name list. Its presence/type must be observed, not fabricated.
// Missing/undefined globals, empty backing or undefined row0 => explicit absence.
// Invalid present type/nonfinite data/budget overflow => reject, not omission.
// No derived label, company/CEO/NPC identity, grant, readiness or completeness.
constexpr bool Partial = true;
constexpr bool InitializedAfterCallbacksProved = false;
constexpr bool CompleteIdentity = false;
} // namespace stonks::actoridentity
