#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <string>

namespace stonks::soak {
struct Date {int year=0,month=0,day=0;bool operator==(const Date&)const=default;};
bool ValidDate(Date)noexcept;
Date AddCalendarYear(Date)noexcept; // February29 clamps to February28.
// Trusted engine-thread outer-boundary DATA, not a network/GML interface.
// No names, object strings, credentials, handles or raw private state enter logs.
struct NativeSample {
    std::uint64_t monotonicMs=0,controller=0;
    Date date;
    double timer=0;
    // popup means native o_window_q question ONLY, not tooltips/News UI.
    bool ready=false,stopped=false,popup=false,menu=false;
};
struct Summary {
    // Calendar completion restores normal rate. Final pass additionally waits
    // for any boundary question to clear within the bounded closeout window.
    bool started=false,finished=false,passed=false,normalRateRestored=false,calendarComplete=false;
    Date start,target,last;
    std::uint64_t settlements=0,expectedSettlements=0,failures=0;
    std::uint64_t stallMs=0,popupStallMs=0,maxStallMs=0,records=0;
    std::uint64_t popupCount=0,popupMaxDurationMs=0;
    // Time between observer samples, independent of inferred clock stalls.
    std::uint64_t maxSampleGapMs=0,observationGaps=0;
};
class CalendarSoak {
public:
    using JsonlSink=std::function<void(const std::string&)>;
    using RestoreNormalRate=std::function<bool()>;
    // Sink is caller-owned local-only output. Each newline-terminated record is
    // bounded (<1024 bytes); total <=4096 records; no file/native calls here.
    CalendarSoak(JsonlSink,RestoreNormalRate,std::uint64_t stallThresholdMs=30000);
    void TickNativeSample(const NativeSample&)noexcept;
    // Call once AFTER the actual native settlement returns, with its actual
    // resulting calendar date. Count is the exact completed-call count; never
    // infer calls from elapsed dates. Before the first ready sample is ignored.
    // After a valid target boundary, subsequent-year calls are excluded while
    // question closeout continues; in-year duplicates remain failures.
    void ObserveSettlement(Date resultingDate,std::uint64_t count=1)noexcept;
    Summary ReadSummary()const noexcept;
private:
    void Emit(const char* event,const NativeSample* sample=nullptr)noexcept;
    void Fail(const char* fixedReason)noexcept;
    void Finish()noexcept;
    void CompleteCalendar(const NativeSample&,bool validBoundary)noexcept;
    void Closeout(const NativeSample&)noexcept;
    void RestoreRate()noexcept;
    void AccountStall(std::uint64_t now)noexcept;
    void TrackPopup(const NativeSample&)noexcept;
    JsonlSink sink_;RestoreNormalRate restore_;Summary summary_;
    std::array<std::uint16_t,367> perDay_{};
    std::uint64_t threshold_,lastMs_=0,lastObservationMs_=0,controller_=0;
    std::uint64_t openStallMs_=0,logFailures_=0,candidateStallMs_=0,candidatePopupMs_=0,accountedPopupMs_=0;
    double timer_=0;
    std::uint64_t popupOpenedMs_=0,popupDurationMs_=0;
    std::uint64_t calendarCompleteMs_=0;
    bool validCalendarBoundary_=false;
    bool previousPopup_=false,stallReported_=false,popupActive_=false,popupReported_=false;
};
}
