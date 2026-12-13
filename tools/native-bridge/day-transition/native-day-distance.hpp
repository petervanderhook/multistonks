#pragma once
#include <cmath>
#include <chrono>
#include <optional>

namespace stonks::clientworld::detail {
// Native serial dates are UTC instants. GameMaker reads the calendar in
// local time. Map a private save's civil date onto the host's journal keys.
inline constexpr int CivilDay(unsigned year,unsigned month,unsigned day)noexcept{
    using namespace std::chrono;
    return static_cast<int>((sys_days{std::chrono::year{static_cast<int>(year)}/month/day}
        -sys_days{1899y/12/30}).count());
}
// Count civil days, never elapsed real time or week numbers that reset in
// January. The first weekend of 1980 is open, the second one is closed.
inline constexpr bool MarketWeekendClosed(unsigned year,unsigned month,unsigned day)noexcept{
    const int offset=CivilDay(year,month,day)-CivilDay(1980,1,12);
    return (offset%14+14)%14<2;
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
// At New Year the native runner can rebuild midnight with a different
// UTC offset. Both clocks must move by the same exact hour. The caller
// also checks the engine's civil date and one completed native settlement.
inline bool NewYearClockShift(unsigned month,unsigned day,double actualDate,double actualTime,
                              double expectedDate,double expectedTime)noexcept{
    if(month!=1||day!=1)return false;
    const double shift=actualDate>expectedDate?1.0/24:-1.0/24;
    return NativeDayDistance(actualDate,expectedDate)==0
        &&NativeDayDistance(actualTime,expectedTime)==0
        &&std::abs((actualDate-expectedDate)-shift)<1e-9
        &&std::abs((actualTime-expectedTime)-shift)<1e-9;
}
// After a restart, native load can reconstruct the adjacent double to
// date_inc_day's result. ApplyHost then installs the exact host clock.
inline bool ReplayDateMatches(double actual,double expected)noexcept{
    return NativeDayDistance(actual,expected)==0 && std::nextafter(actual,expected)==expected;
}
}
