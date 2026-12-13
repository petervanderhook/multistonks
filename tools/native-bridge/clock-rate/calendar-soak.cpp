#include "calendar-soak.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace stonks::soak {
namespace {
bool Leap(int year)noexcept{return year%4==0&&(year%100!=0||year%400==0);}
int Days(int year,int month)noexcept{constexpr int days[]{31,28,31,30,31,30,31,31,30,31,30,31};return days[month-1]+(month==2&&Leap(year)?1:0);}
std::int64_t Ordinal(Date d)noexcept{
    const auto y=static_cast<std::int64_t>(d.year)-1;
    std::int64_t n=365*y+y/4-y/100+y/400;
    for(int m=1;m<d.month;++m)n+=Days(d.year,m);return n+d.day;
}
std::string JsonDate(Date d){return "{\"year\":"+std::to_string(d.year)+",\"month\":"+std::to_string(d.month)+",\"day\":"+std::to_string(d.day)+"}";}
}
bool ValidDate(Date d)noexcept{return d.year>=1&&d.year<=9999&&d.month>=1&&d.month<=12&&d.day>=1&&d.day<=Days(d.year,d.month);}
Date AddCalendarYear(Date d)noexcept{if(!ValidDate(d)||d.year==9999)return {};const int y=d.year+1;return {y,d.month,std::min(d.day,Days(y,d.month))};}
CalendarSoak::CalendarSoak(JsonlSink sink,RestoreNormalRate restore,std::uint64_t threshold)
    :sink_(std::move(sink)),restore_(std::move(restore)),threshold_(threshold?threshold:30000){}
void CalendarSoak::Emit(const char* event,const NativeSample* sample)noexcept{try{
    if(summary_.records>=4096||(!summary_.finished&&summary_.records>=4090))return;
    std::string line="{\"schema\":1,\"event\":\""+std::string(event)+"\",\"date\":"+JsonDate(summary_.last)
        +",\"settlements\":"+std::to_string(summary_.settlements)+",\"failures\":"+std::to_string(summary_.failures)
        +",\"maxSampleGapMs\":"+std::to_string(summary_.maxSampleGapMs)+",\"observationGaps\":"+std::to_string(summary_.observationGaps)
        +",\"calendarComplete\":"+(summary_.calendarComplete?"true":"false");
    if(sample)line+=",\"monotonicMs\":"+std::to_string(sample->monotonicMs)+",\"ready\":"+(sample->ready?"true":"false")
        +",\"stopped\":"+(sample->stopped?"true":"false")+",\"popup\":"+(sample->popup?"true":"false")+",\"menu\":"+(sample->menu?"true":"false")
        +",\"popupDurationMs\":"+std::to_string(popupDurationMs_);
    if(summary_.finished)line+=",\"target\":"+JsonDate(summary_.target)+",\"expectedSettlements\":"+std::to_string(summary_.expectedSettlements)
        +",\"passed\":"+(summary_.passed?"true":"false")+",\"normalRateRestored\":"+(summary_.normalRateRestored?"true":"false")
        +",\"stallMs\":"+std::to_string(summary_.stallMs)+",\"popupStallMs\":"+std::to_string(summary_.popupStallMs)+",\"maxStallMs\":"+std::to_string(summary_.maxStallMs)
        +",\"popupCount\":"+std::to_string(summary_.popupCount)+",\"popupMaxDurationMs\":"+std::to_string(summary_.popupMaxDurationMs);
    line+="}\n";++summary_.records;if(sink_)sink_(line);
}catch(...){++logFailures_;++summary_.failures;}}
void CalendarSoak::Fail(const char* reason)noexcept{++summary_.failures;Emit(reason);}
void CalendarSoak::AccountStall(std::uint64_t now)noexcept{
    if(now<lastMs_)return;
    const auto delta=now-lastMs_;
    candidateStallMs_+=delta;if(previousPopup_)candidatePopupMs_+=delta;
    if(candidateStallMs_>=threshold_){
        summary_.stallMs+=candidateStallMs_-openStallMs_;
        summary_.popupStallMs+=candidatePopupMs_-accountedPopupMs_;
        openStallMs_=candidateStallMs_;accountedPopupMs_=candidatePopupMs_;
        summary_.maxStallMs=std::max(summary_.maxStallMs,openStallMs_);
    }
}
void CalendarSoak::TrackPopup(const NativeSample& sample)noexcept{
    if(sample.popup&&!popupActive_){popupActive_=true;popupReported_=false;popupOpenedMs_=sample.monotonicMs;popupDurationMs_=0;
        ++summary_.popupCount;Emit("question_opened",&sample);return;}
    if(!popupActive_)return;
    popupDurationMs_=sample.monotonicMs-popupOpenedMs_;summary_.popupMaxDurationMs=std::max(summary_.popupMaxDurationMs,popupDurationMs_);
    if(popupDurationMs_>=35000&&!popupReported_){popupReported_=true;++summary_.failures;Emit("question_persisted",&sample);}
    if(!sample.popup){popupActive_=false;Emit("question_cleared",&sample);}
}
void CalendarSoak::RestoreRate()noexcept{
    if(summary_.normalRateRestored)return;
    try{summary_.normalRateRestored=restore_&&restore_();}catch(...){summary_.normalRateRestored=false;}
}
void CalendarSoak::CompleteCalendar(const NativeSample& sample,bool validBoundary)noexcept{
    if(summary_.calendarComplete)return;
    summary_.calendarComplete=true;calendarCompleteMs_=sample.monotonicMs;validCalendarBoundary_=validBoundary;
    if(!validBoundary)Fail("invalid_calendar_boundary");
    for(std::size_t i=1;i<=summary_.expectedSettlements;++i)if(perDay_[i]!=1)Fail("settlement_day_count");
    if(summary_.settlements!=summary_.expectedSettlements)Fail("settlement_total_count");
    // Acceleration ends at the actual year boundary, never after Q closeout.
    RestoreRate();
    if(!summary_.normalRateRestored)++summary_.failures;
    Emit("calendar_complete",&sample);
}
void CalendarSoak::Closeout(const NativeSample& sample)noexcept{
    if(!summary_.calendarComplete||summary_.finished)return;
    if(!sample.popup||popupReported_){Finish();return;}
    if(sample.monotonicMs-calendarCompleteMs_>=35000){Fail("question_closeout_timeout");Finish();}
}
void CalendarSoak::Finish()noexcept{
    if(summary_.finished)return;
    summary_.finished=true;
    summary_.passed=summary_.failures==0&&logFailures_==0&&summary_.normalRateRestored;Emit("complete");
}
void CalendarSoak::TickNativeSample(const NativeSample& sample)noexcept{
    if(summary_.finished){if(!summary_.normalRateRestored){RestoreRate();
        if(summary_.normalRateRestored)Emit("normal_rate_restored");}return;}
    if(!summary_.started){
        if(!sample.ready||!sample.controller||!ValidDate(sample.date)||sample.date.year==9999||!std::isfinite(sample.timer))return;
        summary_.started=true;summary_.start=summary_.last=sample.date;summary_.target=AddCalendarYear(sample.date);
        summary_.expectedSettlements=static_cast<std::uint64_t>(Ordinal(summary_.target)-Ordinal(summary_.start));
        controller_=sample.controller;timer_=sample.timer;lastMs_=lastObservationMs_=sample.monotonicMs;previousPopup_=sample.popup;Emit("start",&sample);TrackPopup(sample);return;
    }
    if(sample.monotonicMs<lastMs_||sample.monotonicMs<lastObservationMs_){Fail("monotonic_regression");return;}
    // A progressed timer cannot account for an interval with no observations.
    // Record the gap separately; never add it to stallMs merely for being absent.
    const auto sampleGap=sample.monotonicMs-lastObservationMs_;lastObservationMs_=sample.monotonicMs;
    summary_.maxSampleGapMs=std::max(summary_.maxSampleGapMs,sampleGap);
    if(sampleGap>=threshold_){++summary_.observationGaps;Fail("native_observation_gap");}
    TrackPopup(sample);
    if(sample.controller!=controller_)Fail("controller_changed");
    if(!ValidDate(sample.date)||!std::isfinite(sample.timer)){Fail("invalid_native_sample");Closeout(sample);return;}
    if(summary_.calendarComplete&&!summary_.normalRateRestored){RestoreRate();if(summary_.normalRateRestored)Emit("normal_rate_restored");}
    const auto previousDay=Ordinal(summary_.last),day=Ordinal(sample.date),target=Ordinal(summary_.target);
    if(day<previousDay)Fail("date_regression");else if(day>previousDay+1)Fail("date_jump");
    const bool progress=sample.ready&&(day>previousDay||sample.timer!=timer_);
    if(!progress){AccountStall(sample.monotonicMs);if(openStallMs_&&!stallReported_){stallReported_=true;++summary_.failures;Emit("clock_stalled",&sample);}}
    else{if(candidateStallMs_){AccountStall(sample.monotonicMs);if(openStallMs_){
            if(!stallReported_){++summary_.failures;Emit("clock_stalled",&sample);}Emit("clock_resumed",&sample);}}
        openStallMs_=candidateStallMs_=candidatePopupMs_=accountedPopupMs_=0;stallReported_=false;}
    lastMs_=sample.monotonicMs;previousPopup_=sample.popup;timer_=sample.timer;summary_.last=sample.date;
    if(day!=previousDay)Emit("day",&sample);
    if(day>=target&&!summary_.calendarComplete)CompleteCalendar(sample,day==target&&day>=previousDay&&day<=previousDay+1&&sample.ready&&sample.controller==controller_);
    Closeout(sample);
}
void CalendarSoak::ObserveSettlement(Date date,std::uint64_t count)noexcept{
    if(!summary_.started||summary_.finished)return;
    if(!ValidDate(date)||!count){Fail("invalid_settlement_sample");return;}
    const auto day=Ordinal(date)-Ordinal(summary_.start);
    if(summary_.calendarComplete&&validCalendarBoundary_&&day>static_cast<std::int64_t>(summary_.expectedSettlements))return;
    if(day<1||day>static_cast<std::int64_t>(summary_.expectedSettlements)){Fail("settlement_outside_year");return;}
    auto& observed=perDay_[static_cast<std::size_t>(day)];
    if(count>1||observed){Fail("duplicate_settlement");}
    if(count>65535||summary_.settlements>UINT64_MAX-count){Fail("settlement_count_overflow");return;}
    observed=static_cast<std::uint16_t>(std::min<std::uint64_t>(65535,static_cast<std::uint64_t>(observed)+count));summary_.settlements+=count;
}
Summary CalendarSoak::ReadSummary()const noexcept{return summary_;}
}
