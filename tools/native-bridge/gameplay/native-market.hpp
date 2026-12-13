#pragma once
#include "fresh-issuer-input.hpp"
#include "../actor-initialization/starting-cash.hpp"
#include "../ledger/trade-domain.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
#include <optional>
#include <string>
#include <vector>
namespace stonks::actorcontext::calendar {class NativeCalendarObserver;}

namespace stonks::gameplay {
struct NativeIssuer {
    unsigned slot=0;
    std::uint64_t generation=0,issued=0,hostHeld=0;
    double capitalization=0,reportedPrice=0,custodyBase=0;
    bool active=false;
    std::string name;
    bool operator==(const NativeIssuer&)const=default;
};
struct NativeMarketFrame {
    onboarding::Date date;
    unsigned weekday=0,hour=0;
    std::int64_t controller=-1;
    std::vector<NativeIssuer> issuers;
    // Exact finite native scalars: rynochek, trend and cpi_rate respectively.
    // inflation is the native CPI rate, not the CPI index or an invented
    // global.inflation alias; no percentage/unit conversion is applied.
    double market=0,trend=0,inflation=0;
    // Canonical holiday/storm closure observed from the original native day
    // calculation. The host's personal work schedule is kept separately.
    bool marketClosed=false;
    bool hostPersonalClosed=false;
    bool operator==(const NativeMarketFrame&)const=default;
};
// Trusted engine-thread observation only; never reads packet-supplied fields.
// Caller must bind a fresh host world before assigning issuer identities. Load
// adoption is deliberately separate: generations must be restored durably first.
// Optional diagnostics contain fixed source labels only, never native DATA.
// Failure leaves the last guard-group label; success clears it to nullptr.
std::optional<NativeMarketFrame> ReadNativeMarket(YYTK::YYTKInterface&,DWORD engineThread,
    const char** fixedFailureStage=nullptr,
    actorcontext::calendar::NativeCalendarObserver* calendar=nullptr) noexcept;
// Display-only hour/weekday ticks do not invalidate financial quotes or move
// economic revisions. Every other observed field, including date, current
// custody base, holdings and issuer identity, remains significant.
bool SameEconomicMarket(const NativeMarketFrame&,const NativeMarketFrame&) noexcept;
trade::Key FreshWorldIssuer(const trade::Key& world,unsigned slot,std::uint64_t generation);
onboarding::Market SettledMarket(const trade::Key& world,const NativeMarketFrame&,std::uint64_t marketRevision);
std::vector<trade::Issuer> TradingIssuers(const trade::Key& world,const NativeMarketFrame&,
    std::uint64_t marketRevision,bool hostUsesNativeHoldings);
// Export only opaque issuer IDs. It conveys neither a player financial state
// nor permission to trade; all capability checks remain in the host ledger.
bool ExportIssuerIds(YYTK::YYTKInterface&,const trade::Key& world,const NativeMarketFrame&) noexcept;
}
