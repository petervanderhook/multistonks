#pragma once
#include <array>
#include <cstddef>
#include <string_view>

namespace stonks::actorportfolio {
constexpr unsigned ObservationSchema = 1;
constexpr std::size_t MaxCapturedSlots = 256; // capture budget, NOT native capacity
enum class Kind { NumericArray, FiniteNumber, StructData };
enum class Unit { NativeShareCount, NativeMoney, NativeMoneyPerShare, UnprovedNumeric, MixedHistoryData };
enum class Persistence { CompanyRows, SavedGlobal, SavedArrayOrStruct, NoDirectSaveProof };
enum class Status { AlreadyCaptured, ProposedPartial };
struct Descriptor {std::string_view name;Kind kind;Unit unit;Persistence persistence;Status status;};
inline constexpr std::array PrivateFields {
    Descriptor{"company_ac",Kind::NumericArray,Unit::NativeShareCount,Persistence::CompanyRows,Status::AlreadyCaptured},
    Descriptor{"company_ac_average",Kind::NumericArray,Unit::NativeMoneyPerShare,Persistence::SavedArrayOrStruct,Status::AlreadyCaptured},
    Descriptor{"company_ac_bought_number",Kind::NumericArray,Unit::UnprovedNumeric,Persistence::SavedArrayOrStruct,Status::AlreadyCaptured},
    Descriptor{"company_rashod",Kind::NumericArray,Unit::NativeMoney,Persistence::CompanyRows,Status::AlreadyCaptured},
    Descriptor{"company_limit_kil_perk",Kind::NumericArray,Unit::UnprovedNumeric,Persistence::SavedArrayOrStruct,Status::AlreadyCaptured},
    Descriptor{"company_limit_kil",Kind::NumericArray,Unit::UnprovedNumeric,Persistence::SavedArrayOrStruct,Status::AlreadyCaptured},
    Descriptor{"company_short",Kind::NumericArray,Unit::NativeShareCount,Persistence::CompanyRows,Status::AlreadyCaptured},
    Descriptor{"company_short_borrowed",Kind::NumericArray,Unit::NativeShareCount,Persistence::CompanyRows,Status::AlreadyCaptured},
    Descriptor{"company_dohod",Kind::NumericArray,Unit::NativeMoney,Persistence::CompanyRows,Status::ProposedPartial},
    Descriptor{"company_short_costs",Kind::NumericArray,Unit::NativeMoney,Persistence::CompanyRows,Status::ProposedPartial},
    Descriptor{"company_pending_shares",Kind::NumericArray,Unit::UnprovedNumeric,Persistence::NoDirectSaveProof,Status::ProposedPartial},
    Descriptor{"company_pending_own",Kind::NumericArray,Unit::UnprovedNumeric,Persistence::NoDirectSaveProof,Status::ProposedPartial},
    Descriptor{"short_dolg",Kind::FiniteNumber,Unit::NativeMoney,Persistence::SavedGlobal,Status::ProposedPartial},
    Descriptor{"portfolio_history",Kind::StructData,Unit::MixedHistoryData,Persistence::SavedArrayOrStruct,Status::ProposedPartial}
};
inline constexpr std::array<std::string_view,11> KnownHistoryRecordKeys {
    "d","name","kind","pos","shares","avg","cost_known","paid","noncash","fees","fees_known"
};
// Native history state is a STRUCT with v and items; items is an ARRAY. Keep
// ALL bounded safe DATA, not only KnownHistoryRecordKeys; this is not a complete
// history codec. Long/short constructors differ (noncash is absent in the short
// constructor); union keys are not mandatory. A name/pos is not a durable issuer.

// Shared issuer/supply/market inputs, never duplicated as private holdings.
inline constexpr std::array<std::string_view,10> SharedDependencies {
    "company_number_a","company_stockprice","company_liq","company_name",
    "player_day_price_koef","company_lastprice","company_oldnumber_a",
    "company_oldstockprice","company_split_day","company_fsa_floor"
};
// Saved/used in relevant paths, but partition/units or lifetime remain unproved.
// Their names alone MUST NOT promote them into a private actor allowlist.
inline constexpr std::array<std::string_view,12> DeferredFields {
    "company_dohod2","company_kupleno","company_day_sold","company_day_sold_fca",
    "company_checkdays","company_riznycya","company_limit","company_ac2",
    "company_daily_dohod","company_daily_history","company_control","company_vsovete"
};

// Original ownership display: company_ac[i]/company_number_a[i]*100. Thus ac
// is native share count, not percent or assumed1000-share lots. price_stock is
// company_stockprice[i]/company_number_a[i], in native money per share.
// player_shares_add floors its incoming quantity, but this DOES NOT establish
// a whole-integer invariant across every trade/split/mod path. Preserve numeric
// kinds/fractions; do not round, coerce to cents, rescale money or repair fields.
// Daily short-cost branch: price_stock(i)*company_short[i]*0.13/360; it adds
// native money. Native allowance/fee rate scaling remains explicitly unproved.
// Native slot validation checks actual parallel ARRAY backing lengths, not a
// proved hardcoded30. Any future capture uses<=256 as an independent budget.
// Missing/undefined fields => explicit unavailable, invalid present DATA =>
// reject. No sanitizers, resets, defaults, setters, synthetic trades or grants.

// Source ordinals are observation provenance only. New/deleted/replaced/split
// issuers need immutable host-assigned IDs bound to proved native lifecycle
// events. Name, capitalization, issued count, array index and row fingerprint
// do not provide that identity. ac==issued witnesses100% only for the SAME
// proven issuer/snapshot; it does not authorize transfers or assign all supply.
constexpr bool StableIssuerIdentityProved = false;
constexpr bool NativeSlotIsDurableIssuerIdentity = false;
constexpr bool FullPrivatePortfolioCoverageProved = false;
constexpr bool AuthoritativeActorPortfolio = false;
} // namespace stonks::actorportfolio
