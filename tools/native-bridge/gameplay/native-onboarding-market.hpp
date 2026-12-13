#pragma once
#include "native-market.hpp"
namespace stonks::gameplay {
// Trusted outer engine boundary only, once per settled date. Resolves and
// hashes the exact original pure price_stock helper, then calls each ACTIVE
// slot once with stable global Self/Other. Preserves native integer/REAL DIV
// semantics. Readiness/input/result/pin/witness failures return no reference.
std::optional<onboarding::Market> ReadNativeOnboardingMarket(YYTK::YYTKInterface&,
    bool steam,DWORD engineThread,const trade::Key& world,const NativeMarketFrame&,
    const char** fixedFailureStage=nullptr,
    actorcontext::calendar::NativeCalendarObserver* calendar=nullptr) noexcept;
}
