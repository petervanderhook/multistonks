#pragma once
#include "shared-stock-custody.hpp"
#include <cmath>

namespace stonks::custody {
// The native save holds the total already applied to that incarnation.
// Repeating a poll, or reloading a save that includes it, gives zero.
inline std::optional<double> SwapDelta(double savedNet,std::int64_t serverNet) noexcept {
    constexpr auto bound=static_cast<std::int64_t>(Max);
    if(!(savedNet>=-double(Max)&&savedNet<=double(Max))||std::trunc(savedNet)!=savedNet
       ||serverNet<-bound||serverNet>bound)return {};
    const auto delta=serverNet-static_cast<std::int64_t>(savedNet);
    if(delta<-bound||delta>bound)return {};
    return static_cast<double>(delta);
}
}
