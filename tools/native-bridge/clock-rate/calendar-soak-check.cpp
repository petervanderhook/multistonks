#include "calendar-soak.hpp"
#include "native-clock-rate.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace stonks::soak;
namespace {
unsigned checks=0;
void Check(bool condition){++checks;if(!condition)throw std::runtime_error("check "+std::to_string(checks));}
Date Next(Date d){++d.day;if(!ValidDate(d)){d.day=1;++d.month;if(d.month==13){d.month=1;++d.year;}}return d;}
NativeSample Sample(Date d,std::uint64_t ms=0,double timer=0){NativeSample s;s.monotonicMs=ms;s.controller=1;s.date=d;s.timer=timer;s.ready=true;return s;}
void Year(Date start,unsigned days){
    std::vector<std::string> lines;unsigned restored=0;
    CalendarSoak soak([&](const auto& line){lines.push_back(line);Check(line.size()<1024&&line.back()=='\n');},[&]{++restored;return true;});
    soak.TickNativeSample(Sample(start));Check(soak.ReadSummary().expectedSettlements==days);Date d=start;
    for(unsigned i=1;i<=days;++i){d=Next(d);soak.ObserveSettlement(d);soak.TickNativeSample(Sample(d,i*1000,static_cast<double>(i)));}
    const auto result=soak.ReadSummary();Check(result.finished&&result.passed&&result.failures==0&&result.normalRateRestored);
    Check(result.settlements==days&&result.last==AddCalendarYear(start)&&restored==1&&result.calendarComplete);Check(lines.size()==days+3);
    soak.TickNativeSample(Sample(Next(d),999999));Check(restored==1&&soak.ReadSummary().settlements==days);
}
NativeSample Boundary(CalendarSoak& soak,bool popup){Date d{2025,1,1};soak.TickNativeSample(Sample(d));NativeSample s;
    for(unsigned i=1;i<=365;++i){d=Next(d);soak.ObserveSettlement(d);s=Sample(d,i*1000,static_cast<double>(i));s.popup=popup&&i==365;soak.TickNativeSample(s);}return s;
}
}
int main(){try{
    Check(ValidDate({2000,2,29}));Check(!ValidDate({1900,2,29}));Check(!ValidDate({2025,0,1}));Check(!ValidDate({2025,13,1}));
    Check(AddCalendarYear({2024,2,29})==Date{2025,2,28});Check(AddCalendarYear({9999,1,1})==Date{});
    Year({2023,1,1},365);Year({2023,3,1},366);Year({2024,2,29},365);
    unsigned restore=0;CalendarSoak missing({},[&]{++restore;return true;});missing.TickNativeSample(Sample({2025,1,1}));Date d{2025,1,1};
    for(unsigned i=1;i<=365;++i){d=Next(d);if(i!=10)missing.ObserveSettlement(d);missing.TickNativeSample(Sample(d,i*1000,static_cast<double>(i)));}
    Check(missing.ReadSummary().finished&&!missing.ReadSummary().passed&&missing.ReadSummary().failures==2&&restore==1);
    CalendarSoak duplicate({},[]{return true;});duplicate.TickNativeSample(Sample({2025,1,1}));duplicate.ObserveSettlement({2025,1,2},2);
    duplicate.ObserveSettlement({2025,1,2});Check(duplicate.ReadSummary().settlements==3&&duplicate.ReadSummary().failures==2);
    duplicate.ObserveSettlement({2025,1,1});duplicate.ObserveSettlement({2025,2,30});duplicate.ObserveSettlement({2025,1,3},0);Check(duplicate.ReadSummary().failures==5);
    std::vector<std::string> events;CalendarSoak stalled([&](const auto& line){events.push_back(line);},[]{return true;},1000);
    auto s=Sample({2025,1,1});stalled.TickNativeSample(s);s.monotonicMs=400;s.popup=true;stalled.TickNativeSample(s);
    s.monotonicMs=1000;stalled.TickNativeSample(s);Check(stalled.ReadSummary().failures==1&&stalled.ReadSummary().stallMs==1000&&stalled.ReadSummary().popupStallMs==600);
    s.monotonicMs=1200;stalled.TickNativeSample(s);Check(stalled.ReadSummary().failures==1);
    s.monotonicMs=1500;s.timer=1;stalled.TickNativeSample(s);Check(stalled.ReadSummary().stallMs==1500&&stalled.ReadSummary().popupStallMs==1100&&stalled.ReadSummary().maxStallMs==1500);
    s.monotonicMs=2499;stalled.TickNativeSample(s);s.monotonicMs=2500;stalled.TickNativeSample(s);Check(stalled.ReadSummary().failures==2); // distinct stall, continuously observed
    Check(events.size()==5&&events[2].find("\"popup\":true")!=std::string::npos);
    std::vector<std::string> gapEvents;CalendarSoak gap([&](const auto& line){gapEvents.push_back(line);},[]{return true;});
    s=Sample({2025,1,1});gap.TickNativeSample(s);s.monotonicMs=100;s.timer=1;gap.TickNativeSample(s);
    s.monotonicMs=30100;s.timer=2;gap.TickNativeSample(s);
    Check(gap.ReadSummary().failures==1&&gap.ReadSummary().observationGaps==1&&gap.ReadSummary().maxSampleGapMs==30000);
    Check(gap.ReadSummary().stallMs==0&&gap.ReadSummary().maxStallMs==0); // progress plus absence is not observed stalled time
    Check(gapEvents.size()==2&&gapEvents.back().find("\"event\":\"native_observation_gap\"")!=std::string::npos);
    Check(gapEvents.back().find("\"maxSampleGapMs\":30000")!=std::string::npos&&gapEvents.back().find("\"observationGaps\":1")!=std::string::npos);
    s.monotonicMs=35000;s.timer=3;gap.TickNativeSample(s);Check(gap.ReadSummary().observationGaps==1&&gap.ReadSummary().maxSampleGapMs==30000);
    CalendarSoak hitch({},[]{return true;},1000);s=Sample({2025,1,1});hitch.TickNativeSample(s);
    s.monotonicMs=999;s.timer=1;hitch.TickNativeSample(s);Check(hitch.ReadSummary().maxSampleGapMs==999&&hitch.ReadSummary().observationGaps==0&&hitch.ReadSummary().failures==0);
    s.monotonicMs=1000;s.timer=std::nan("");hitch.TickNativeSample(s);Check(hitch.ReadSummary().failures==1);
    s.monotonicMs=1999;s.timer=2;hitch.TickNativeSample(s);Check(hitch.ReadSummary().maxSampleGapMs==999&&hitch.ReadSummary().observationGaps==0);
    CalendarSoak both({},[]{return true;},1000);s=Sample({2025,1,1});both.TickNativeSample(s);s.monotonicMs=1000;both.TickNativeSample(s);
    Check(both.ReadSummary().observationGaps==1&&both.ReadSummary().stallMs==1000&&both.ReadSummary().failures==2); // distinct failures, stall time counted once
    CalendarSoak gapYear({},[]{return true;});d={2025,1,1};gapYear.TickNativeSample(Sample(d));std::uint64_t gapYearMs=0;
    for(unsigned i=1;i<=365;++i){d=Next(d);gapYearMs+=i==50?30000:1000;gapYear.ObserveSettlement(d);gapYear.TickNativeSample(Sample(d,gapYearMs,static_cast<double>(i)));}
    const auto failedYear=gapYear.ReadSummary();Check(failedYear.finished&&!failedYear.passed&&failedYear.normalRateRestored&&failedYear.failures==1);
    Check(failedYear.observationGaps==1&&failedYear.maxSampleGapMs==30000&&failedYear.settlements==365&&failedYear.stallMs==0);
    CalendarSoak question({},[]{return true;});s=Sample({2025,1,1});s.popup=true;question.TickNativeSample(s);
    for(unsigned i=1;i<=35;++i){s.monotonicMs=i*1000;s.timer=static_cast<double>(i);s.stopped=true;s.menu=true;question.TickNativeSample(s);}
    Check(question.ReadSummary().failures==1&&question.ReadSummary().popupCount==1&&question.ReadSummary().popupMaxDurationMs==35000);
    s.monotonicMs=36000;s.timer=36;question.TickNativeSample(s);Check(question.ReadSummary().failures==1);
    s.monotonicMs=37000;s.timer=37;s.popup=false;question.TickNativeSample(s);Check(question.ReadSummary().failures==1&&question.ReadSummary().popupMaxDurationMs==37000&&question.ReadSummary().stallMs==0);
    s.monotonicMs=38000;s.timer=38;s.popup=true;question.TickNativeSample(s);s.monotonicMs=38100;s.timer=39;s.popup=false;question.TickNativeSample(s);
    Check(question.ReadSummary().popupCount==2&&question.ReadSummary().failures==1);
    unsigned closeoutRestores=0;std::vector<std::string> closeoutEvents;CalendarSoak clears([&](const auto& line){closeoutEvents.push_back(line);},[&]{++closeoutRestores;return true;});
    s=Boundary(clears,true);Check(clears.ReadSummary().calendarComplete&&!clears.ReadSummary().finished&&!clears.ReadSummary().passed&&clears.ReadSummary().normalRateRestored&&closeoutRestores==1);
    Check(closeoutEvents.back().find("\"event\":\"calendar_complete\"")!=std::string::npos);
    clears.ObserveSettlement(Next(s.date));Check(clears.ReadSummary().settlements==365&&clears.ReadSummary().failures==0);
    s.monotonicMs+=1000;s.timer+=1;clears.TickNativeSample(s);Check(!clears.ReadSummary().finished&&closeoutRestores==1);
    s.monotonicMs+=1000;s.timer+=1;s.popup=false;clears.TickNativeSample(s);Check(clears.ReadSummary().finished&&clears.ReadSummary().passed&&closeoutRestores==1);
    unsigned persistentRestores=0;CalendarSoak persists({},[&]{++persistentRestores;return true;});s=Boundary(persists,true);
    for(unsigned i=1;i<=34;++i){s.monotonicMs+=1000;s.timer+=1;persists.ObserveSettlement(Next(s.date));persists.TickNativeSample(s);}
    Check(!persists.ReadSummary().finished&&persists.ReadSummary().settlements==365&&persists.ReadSummary().failures==0&&persistentRestores==1);
    s.monotonicMs+=1000;s.timer+=1;persists.TickNativeSample(s);Check(persists.ReadSummary().finished&&!persists.ReadSummary().passed&&persists.ReadSummary().failures==1&&persists.ReadSummary().popupMaxDurationMs==35000&&persistentRestores==1);
    CalendarSoak duplicateCloseout({},[]{return true;});s=Boundary(duplicateCloseout,true);duplicateCloseout.ObserveSettlement(s.date);Check(duplicateCloseout.ReadSummary().failures==1&&duplicateCloseout.ReadSummary().settlements==366);
    s.popup=false;++s.monotonicMs;++s.timer;duplicateCloseout.TickNativeSample(s);Check(duplicateCloseout.ReadSummary().finished&&!duplicateCloseout.ReadSummary().passed);
    CalendarSoak closeoutGap({},[]{return true;});s=Boundary(closeoutGap,true);s.monotonicMs+=30000;++s.timer;closeoutGap.TickNativeSample(s);Check(closeoutGap.ReadSummary().observationGaps==1&&!closeoutGap.ReadSummary().finished);
    s.popup=false;++s.monotonicMs;++s.timer;closeoutGap.TickNativeSample(s);Check(closeoutGap.ReadSummary().finished&&!closeoutGap.ReadSummary().passed);
    CalendarSoak closeoutController({},[]{return true;});s=Boundary(closeoutController,true);++s.controller;++s.monotonicMs;++s.timer;closeoutController.TickNativeSample(s);Check(closeoutController.ReadSummary().failures==1&&!closeoutController.ReadSummary().finished);
    s.popup=false;++s.monotonicMs;++s.timer;closeoutController.TickNativeSample(s);Check(closeoutController.ReadSummary().finished&&!closeoutController.ReadSummary().passed);
    CalendarSoak closeoutStall({},[]{return true;});s=Boundary(closeoutStall,true);for(unsigned i=0;i<30;++i){s.monotonicMs+=1000;closeoutStall.TickNativeSample(s);}Check(closeoutStall.ReadSummary().failures==1&&closeoutStall.ReadSummary().stallMs==30000&&!closeoutStall.ReadSummary().finished);
    CalendarSoak earlyPopup({},[]{return true;});Date early{2025,1,1};earlyPopup.TickNativeSample(Sample(early));
    for(unsigned i=1;i<=365;++i){early=Next(early);earlyPopup.ObserveSettlement(early);s=Sample(early,i*1000,static_cast<double>(i));s.popup=i>=357;earlyPopup.TickNativeSample(s);}
    Check(earlyPopup.ReadSummary().calendarComplete&&!earlyPopup.ReadSummary().finished&&earlyPopup.ReadSummary().popupMaxDurationMs==8000);
    for(unsigned i=1;i<=27;++i){s.monotonicMs+=1000;++s.timer;earlyPopup.TickNativeSample(s);}Check(earlyPopup.ReadSummary().finished&&!earlyPopup.ReadSummary().passed&&earlyPopup.ReadSummary().popupMaxDurationMs==35000);
    CalendarSoak crossed({},[]{return true;},1000);s=Sample({2025,1,1});crossed.TickNativeSample(s);
    s.monotonicMs=900;crossed.TickNativeSample(s);s.monotonicMs=1100;s.timer=1;crossed.TickNativeSample(s);
    Check(crossed.ReadSummary().failures==1&&crossed.ReadSummary().maxStallMs==1100);
    CalendarSoak invalid({},[]{return true;});invalid.TickNativeSample(Sample({2025,1,1},100));s=Sample({2025,1,3},200,1);invalid.TickNativeSample(s);Check(invalid.ReadSummary().failures==1);
    s=Sample({2025,1,2},300,2);invalid.TickNativeSample(s);s.monotonicMs=250;invalid.TickNativeSample(s);Check(invalid.ReadSummary().failures==3);
    s.monotonicMs=400;s.controller=2;invalid.TickNativeSample(s);Check(invalid.ReadSummary().failures==4);
    CalendarSoak before({},[]{return true;});s=Sample({2025,1,1});s.ready=false;before.TickNativeSample(s);before.ObserveSettlement({2025,1,2});Check(!before.ReadSummary().started);
    unsigned attempts=0;CalendarSoak retry({},[&]{return ++attempts>1;});retry.TickNativeSample(Sample({2025,1,1}));d={2025,1,1};
    for(unsigned i=1;i<=365;++i){d=Next(d);retry.ObserveSettlement(d);retry.TickNativeSample(Sample(d,i*1000,static_cast<double>(i)));}
    Check(!retry.ReadSummary().normalRateRestored&&!retry.ReadSummary().passed);retry.TickNativeSample(Sample(d,366000));Check(retry.ReadSummary().normalRateRestored&&attempts==2&&!retry.ReadSummary().passed);
    std::size_t bytes=0;CalendarSoak bounded([&](const auto& line){Check(line.size()<1024);bytes+=line.size();},[]{return true;});bounded.TickNativeSample(Sample({2025,1,1}));
    for(unsigned i=0;i<5000;++i)bounded.ObserveSettlement({2025,1,1});Check(bounded.ReadSummary().records==4090&&bytes<4090*1024);
    const auto noop=[](const std::string&){};stonks::clockrate::NativeClockRate normal(nullptr,false,noop),fast(nullptr,false,noop,3),bad(nullptr,false,noop,4);
    Check(normal.TestMultiplier()==1&&std::abs(normal.ActualRate()-0.6)<1e-12);Check(fast.TestMultiplier()==3&&std::abs(fast.ActualRate()-1.8)<1e-12);
    stonks::clockrate::NativeClockRate benchmark(nullptr,false,noop,5);Check(benchmark.TestMultiplier()==5&&benchmark.ActualRate()==3.0&&!benchmark.RolloverAvailable());
    Check(normal.Operand(nullptr,0.5)==0.5&&fast.Operand(nullptr,0.5)==0.5);Check(!bad.Enter(GetCurrentThreadId()));
    Check(!normal.SetTestMultiplier(0,3)&&!normal.SetTestMultiplier(GetCurrentThreadId(),0)&&!normal.SetTestMultiplier(GetCurrentThreadId(),4)&&!normal.SetTestMultiplier(GetCurrentThreadId(),2));
    std::cout<<"PASS "<<checks<<" calendar-year/settlement/stall/popup/restore/bounds/default-rate checks; no native hooks installed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
