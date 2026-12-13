#pragma once
#include <cmath>
#include <chrono>
#include <optional>

namespace stonks::clientworld::detail {
// Native serial dates are UTC instants. GameMaker reads the calendar in
// local time. Map a private save's civil date onto the host's journal keys.
inline int CivilDay(unsigned year,unsigned month,unsigned day)noexcept{
    using namespace std::chrono;
    return static_cast<int>((sys_days{std::chrono::year{static_cast<int>(year)}/month/day}
        -sys_days{1899y/12/30}).count());
}
inline double HostSaveDay(double hostDate,int hostCivil,int savedCivil)noexcept{
    return std::floor(hostDate)+(savedCivil-hostCivil);
}
// Preserve the native fractional seconds. The game stores midnight halfway
// through the first second, including after a native load. Only project from
// a plausible zone offset, and subsequently verify with engine getters.
inline std::optional<double> LocalMidnight(double raw,int civil,double local)noexcept{
    const auto offset=std::round((raw-civil)*96.0);
    const auto target=std::round((local-civil)*96.0);
    if(!std::isfinite(raw)||!std::isfinite(local)||offset< -56||offset>48||target< -56||target>48
        ||std::abs((raw-civil-offset/96.0)*86400.0)>1.0
        ||std::abs((local-civil-target/96.0)*86400.0)>1.0)return {};
    return raw+(target-offset)/96.0;
}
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
