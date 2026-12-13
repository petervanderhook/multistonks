#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace stonks::actorinventory {
constexpr unsigned CandidateSchema=1;
constexpr unsigned ObservationSchema=1;
enum class Storage { NativeGlobalDsMap };
struct Descriptor {std::string_view name;Storage storage=Storage::NativeGlobalDsMap;};
inline constexpr std::array Fields {Descriptor{"player_inventory"}};
constexpr unsigned NativeDsMapType=1;
constexpr std::size_t MaxObservedEntries=256; // observation budget, NOT native maximum
// Partial observation only. The map HANDLE is never actor DATA. Native add/remove
// copy original argument keys/counts; load uses ds_map_read on serialized DATA.
// Do not infer an all-path key/count type, normalize a key to its catalog index,
// round/clamp quantities, or use a native missing-key default as an observation.
// The Partial snapshot preserves finite REAL/INT32/INT64 or bounded
// STRING keys and finite numeric counts as typed DATA pairs. Unsupported kinds,
// duplicate/inconsistent enumeration, nonfinite values or limits fail closed.
// That policy is not proof of integral counts, catalog identity or item grants.
// Snapshot only on the owned engine thread after callbacks, outside all native
// inventory/load mutators; one aggregate Reader budget, no lazy init/sanitizers.
// The one-argument keys_to_array builtin is pinned in both originals: it scans
// buckets and copies node keys to the newly allocated RETURN array. Never pass
// its optional destination ARRAY (that overload mutates the supplied array).
// Enumeration validates map handle/type/size, a bounded key array,
// each membership/value, then unchanged handle/type/size before accepting DATA.
// Exclude global items/item_categories catalogs (contain callable use actions).
constexpr bool NativeMapStorageProved=true;
constexpr bool NativeClosedKeyKindsProved=false;
constexpr bool NativeClosedCountKindsProved=false;
struct ReadPins {std::uint64_t keysToArray,size,findValue;};
inline constexpr ReadPins GogReadPins{0x23dcb10,0x23ddc80,0x23dc7c0};
inline constexpr ReadPins SteamReadPins{0x23da4c0,0x23db630,0x23da170};
constexpr bool NativeIterationPurityPinned=true;
constexpr bool RuntimeMapRowsObserved=false;
constexpr bool CaptureIntegrated=true;
constexpr bool CompleteInventory=false;
constexpr bool AuthoritativeInventory=false;
}
