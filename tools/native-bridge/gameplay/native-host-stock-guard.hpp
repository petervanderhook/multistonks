#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <span>
namespace YYTK {struct YYTKInterface;struct CInstance;struct CCode;}

namespace stonks::gameplay {
constexpr std::size_t HostStockSlots=30;
constexpr std::size_t CommoditySlots=6;
constexpr int CommodityTab=4;
using CommodityPrices=std::array<double,CommoditySlots>;
using CommodityQuantities=std::array<std::int64_t,CommoditySlots>;
constexpr std::int64_t MaxHostStockQuantity=9007199254740991LL;
constexpr std::uint64_t SteamHostStockEntry=0x1b16680,GogHostStockEntry=0x1ae3560;
inline constexpr char HostStockEventName[]="gml_Object_o_birza_Other_10";
using NativeStockPredicate=std::function<bool(unsigned slot,std::int64_t signedDelta)>;
enum class HostStockCode { PassThrough,Approved,WrongThread,AlreadyHandled,WrongBoundary,
    InvalidInstance,UnsupportedTab,InvalidBasket,SupplyRejected,PredicateUnavailable,
    PredicateFailure,BasketChanged,ReadFailure };
struct HostStockDecision {
    HostStockCode code=HostStockCode::ReadFailure;
    bool AllowOriginal()const noexcept{return code==HostStockCode::PassThrough||code==HostStockCode::Approved;}
    bool RequiresNativeSync()const noexcept{return code==HostStockCode::Approved;}
};
enum class HostStockPost { Unchanged,NativeSyncRequired,RevokeGuestTrading };
// Pure bounded gate. The native basket contains signed DELTAS, not requested
// target holdings. Long stock, short sales and commodities each have a
// separate policy. Only the regular tab can submit a shared stock order.
// Validate ALL30 rows before evaluating any predicate; no partial basket apply.
HostStockDecision CheckNativeStockBasket(std::int64_t tab,std::span<const std::int64_t>,const NativeStockPredicate&)noexcept;
bool NativeShortDeltaFits(std::uint64_t issued,std::uint64_t held,double borrowed,std::int64_t delta)noexcept;
bool CommodityBasketFits(const CommodityPrices& host,const CommodityPrices& displayed,
    const CommodityQuantities& owned,const CommodityQuantities& changes)noexcept;
// Exact integer supply rule for the root-owned predicate. No position/cash write.
bool NativeStockDeltaFits(std::uint64_t issued,std::uint64_t hostHeld,std::uint64_t otherMpHeld,std::int64_t delta)noexcept;

// Compose ONLY before the matching whole EngineCodeEvent original. This helper
// installs no hook, calls no original, modifies no native value, and retains no
// engine pointer. Root MUST check CalledOriginal before invoking it and use the
// decision before any Call/Override. AlreadyHandled cannot undo prior mutation:
// revoke the capability instead of claiming this hook protected that event.
// MPscope=false is unchanged passthrough with NO pointer/engine/predicate access.
// Root provides trusted engine thread + detected pinned edition. CCode native
// entry, fixed event name, executable32byte prologue and live o_birza self match.
// Reads fixed instance getters and GetArraySize/GetArrayEntry only; all native
// kinds are checked without coercing BOOL/REF/fractional/nonfinite quantities.
// ONLY object_index and asset_get_index's trusted object IDs accept native REF,
// decoded by the attached SDK then bounded to nonnegative int32 and compared.
// Predicate is host-only, same-thread, nonreentrant and nonmutating. It must bind
// a FRESH native issued/hostHeld frame + current ledger other-player holdings,
// canonical issuer generation, world/session and all supply revisions. It may
// use NativeStockDeltaFits; no packet prices/amounts or cached availability.
// Hold queued guest trade processing through WHOLE original and synchronous
// native refresh/reconciliation. No guest quote execution during that interval.
HostStockDecision BeforeNativeHostStock(YYTK::YYTKInterface&,bool steam,std::uint32_t engineThread,
    YYTK::CInstance*,YYTK::CCode*,bool multiplayerScope,bool originalAlreadyHandled,const NativeStockPredicate&)noexcept;
// Separate entry for an authenticated local player. Never allow the shared
// world worker's long-stock predicate to approve borrowing or returning.
HostStockDecision BeforeNativeClientShort(YYTK::YYTKInterface&,bool steam,std::uint32_t engineThread,
    YYTK::CInstance*,YYTK::CCode*,const NativeStockPredicate&)noexcept;
HostStockDecision BeforeNativeCommodities(YYTK::YYTKInterface&,bool steam,std::uint32_t engineThread,
    YYTK::CInstance*,YYTK::CCode*,const NativeStockPredicate&)noexcept;
// Normal original return requires immediate native refresh/reconciliation before
// guest actions resume. Exception/abort revokes; no success post on unwind.
HostStockPost AfterNativeHostStock(const HostStockDecision&,bool originalReturnedNormally)noexcept;
const char* HostStockCodeName(HostStockCode)noexcept;
}
