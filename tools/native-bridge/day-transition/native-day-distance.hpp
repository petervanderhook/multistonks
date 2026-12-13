#pragma once
#include <cmath>
#include <optional>

namespace stonks::clientworld::detail {
// Native dates include a time fraction. Day order must use the same integral
// calendar boundary as the transport queue, even when that fraction is rounded
// by the original date_inc_day routine after loading a native save.
inline std::optional<int> NativeDayDistance(double previous,double incoming)noexcept{
    if(!std::isfinite(previous)||!std::isfinite(incoming)
        ||previous<0||incoming<0||previous>4000000||incoming>4000000)return {};
    return static_cast<int>(std::floor(incoming)-std::floor(previous));
}
// After a restart, native load can reconstruct the adjacent double to
// date_inc_day's result. ApplyHost then installs the exact host clock.
inline bool ReplayDateMatches(double actual,double expected)noexcept{
    return NativeDayDistance(actual,expected)==0 && std::nextafter(actual,expected)==expected;
}
}
