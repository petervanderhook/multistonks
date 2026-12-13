#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <cmath>
#include <optional>
namespace stonks::gameplay {
namespace detail {
struct WorkDays {
    enum class Kind {Unsupported,NativeDouble,NativeInteger};
    Kind kind=Kind::Unsupported;double real=0;std::int64_t integer=0;
};
inline std::optional<bool> WorkUnavailable(WorkDays days,unsigned weekday)noexcept {
    bool positive=false;
    switch(days.kind){
    case WorkDays::Kind::NativeDouble:
        if(!std::isfinite(days.real))return {};
        positive=days.real>0.00001;break;
    case WorkDays::Kind::NativeInteger:positive=days.integer>0;break;
    default:return {};
    }
    return positive&&weekday>0&&weekday<=3;
}
// Native Compare(value,REAL threshold,epsilon1e-5,coerce=true)>0.
// Only fixed integer thresholds0/98 are used here; integer sign/range matches.
inline std::optional<bool> Greater(WorkDays value,int threshold)noexcept {
    switch(value.kind){
    case WorkDays::Kind::NativeDouble:
        if(!std::isfinite(value.real))return {};
        return value.real-static_cast<double>(threshold)>0.00001;
    case WorkDays::Kind::NativeInteger:return value.integer>threshold;
    default:return {};
    }
}
inline std::optional<bool> ExchangeCutoff(WorkDays timeout,WorkDays limits,WorkDays timer)noexcept {
    const auto latched=Greater(timeout,0),enabled=Greater(limits,0),late=Greater(timer,98);
    if(!latched||!enabled||!late)return {};
    return *latched||(*enabled&&*late);
}
inline std::optional<bool> ResetExchangeTimeout(bool witnessed,std::int64_t witnessedId,std::int64_t witnessedDay,
    std::int64_t actualId,std::int64_t actualDay,std::int64_t previousDay,std::int64_t nextDay,double timeout)noexcept {
    if(actualId<0||actualId>INT32_MAX||actualDay<=0||previousDay<=0||nextDay<previousDay
        ||!std::isfinite(timeout)||timeout<0||timeout>9007199254740991.0||std::floor(timeout)!=timeout)return {};
    // The latch belongs to the previously witnessed exchange day. A trusted
    // client's full native Step may already have advanced its controller to
    // the incoming host day before the shared snapshot is reconciled. Clear
    // that OLD latch in either order, once; intraday packets cannot clear a
    // current-day cutoff because nextDay must exceed previousDay.
    return witnessed&&witnessedId==actualId&&witnessedDay==previousDay
        &&(actualDay==previousDay||actualDay==nextDay)&&nextDay>previousDay&&timeout>0;
}
inline WorkDays AvailabilityNumber(const YYTK::RValue& value)noexcept {
    WorkDays out;
    switch(value.m_Kind){
    case YYTK::VALUE_REAL:case YYTK::VALUE_BOOL:out.kind=WorkDays::Kind::NativeDouble;out.real=value.m_Real;break;
    case YYTK::VALUE_INT32:out.kind=WorkDays::Kind::NativeInteger;out.integer=value.m_i32;break;
    case YYTK::VALUE_INT64:out.kind=WorkDays::Kind::NativeInteger;out.integer=value.m_i64;break;
    default:break;
    }
    return out;
}
}
// Native check_day_now's PERSONAL part-time overlay, separate from its shared
// holiday/storm result. Paired source: HOLYDAY_SPLIT_REVIEW; Compare(value,REAL0,
// epsilon1e-5,coerce=true)>0, followed by native weekday>0 && weekday<=3.
// No missing-state default, daily decrement, actor authority or private write.
inline std::optional<bool> NativeWorkUnavailable(const YYTK::RValue& days,unsigned weekday)noexcept {
    detail::WorkDays value;
    switch(days.m_Kind){
    case YYTK::VALUE_REAL:case YYTK::VALUE_BOOL:
        value.kind=detail::WorkDays::Kind::NativeDouble;value.real=days.m_Real;break;
    case YYTK::VALUE_INT32:value.kind=detail::WorkDays::Kind::NativeInteger;value.integer=days.m_i32;break;
    case YYTK::VALUE_INT64:value.kind=detail::WorkDays::Kind::NativeInteger;value.integer=days.m_i64;break;
    default:return {};
    }
    return detail::WorkUnavailable(value,weekday);
}
// The native end-of-day timeout is independent of holiday/work/ban. A positive
// latch closes native Draw even if diff_limits is now0. Missing inputs reject.
inline std::optional<bool> NativeExchangeCutoff(const YYTK::RValue& timeout,const YYTK::RValue& limits,const YYTK::RValue& timer)noexcept {
    return detail::ExchangeCutoff(detail::AvailabilityNumber(timeout),detail::AvailabilityNumber(limits),detail::AvailabilityNumber(timer));
}
}
