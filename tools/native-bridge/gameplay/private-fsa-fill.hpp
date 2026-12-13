#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
namespace stonks::privatefsa {
constexpr double MaxExact=9007199254740991.0;
struct State {double kupleno=0,checkdays=0,riznycya=0,floor=0;bool operator==(const State&)const=default;};
struct Plan {State before,after;double signedDelta=0;bool touched=false;std::optional<double> violationIntensity;};
// Pure projection of pinned o_birza.Other10's finite numeric FSA branch.
// The wallet supplies actual typed native reads AFTER standard fill accounting
// and delta=actual new company_ac - actual ac_vchera. No peer balances/effects.
// NativeRound is the actual trusted builtin round; ties are not guessed here.
// An intensity is an INTENT only: the wallet must invoke original porushennya
// once on the real local owner AFTER an accepted host receipt, with its native
// RNG/UI effects accounted for in the wallet's recovery/journal contract.
inline std::optional<Plan> PlanFill(const State& before,double delta,double diffFsa,
    const std::function<double(double)>& nativeRound)noexcept {
 try {
    const auto finite=[](double n){return std::isfinite(n)&&std::abs(n)<=MaxExact;};
    if(!finite(before.kupleno)||!finite(before.checkdays)||!finite(before.riznycya)||!finite(before.floor)||!finite(delta)||!finite(diffFsa))return {};
    Plan p{before,before,delta,false,{}};
    // All three false branches jump BEYOND the entire final initializer. In
    // particular native K==0 stays untouched, even for abs(delta)>100. Do not
    // repair the original's apparently unreachable final K==0 initializer.
    if(diffFsa!=1||delta==0||before.kupleno==0)return p;
    p.touched=true;
    if(before.checkdays>0){
        const auto total=delta+before.riznycya;if(!finite(total))return {};
        const bool violation=before.kupleno>0
            ?total<std::max(-before.floor,-before.kupleno*0.25)
            :total>std::abs(std::min(before.floor,before.kupleno)*0.25);
        if(violation){
            const auto intensity=(std::abs(before.kupleno)*1000.0)/std::max(1.0,before.floor);
            if(!finite(intensity))return {};p.violationIntensity=intensity;
            p.after.kupleno=0;p.after.riznycya=0;
            // Original handled=1 skips final delta accumulation; C/F remain.
            return p;
        }
    }else{
        if(!nativeRound)return {};const auto rounded=nativeRound(delta/400.0);
        if(!finite(rounded)||std::floor(rounded)!=rounded)return {};
        p.after.kupleno=delta;p.after.checkdays=std::min(7.0,rounded);
        p.after.riznycya=0;p.after.floor=1000;
    }
    p.after.riznycya+=delta;if(!finite(p.after.riznycya))return {};
    return p;
 }catch(...){return {};}
}
}
