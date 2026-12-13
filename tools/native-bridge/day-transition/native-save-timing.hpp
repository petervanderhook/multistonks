#pragma once
#include <windows.h>
#include <chrono>
#include <cstdint>
#include <utility>

namespace stonks::timing {
// One slowest sample per reporting interval, on the engine thread only.
// No file names, payloads, handles or engine values survive a callback.
struct SaveSample {
    std::int64_t total=0, prepare=0, beforeRow=0, row=0, build=0, submit=0, tail=0, post=0;
    std::int64_t observers=0, threadCpu=0;
    bool ordered=false;
};

class SaveTiming {
    static std::int64_t Now() noexcept {
        using namespace std::chrono;
        return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
    }
    static std::int64_t Cpu() noexcept {
        FILETIME created,exited,kernel,user;
        if(!GetThreadTimes(GetCurrentThread(),&created,&exited,&kernel,&user))return -1;
        const auto ticks=[](FILETIME t){return (std::int64_t(t.dwHighDateTime)<<32)+t.dwLowDateTime;};
        return (ticks(kernel)+ticks(user))/10;
    }
    bool enabled_=false,active_=false,invalid_=false;
    std::int64_t start_=0,cpu_=0,body_=0,row_=0,rowEnd_=0,group_=0,groupEnd_=0,end_=0;
    std::int64_t nestedObservers_=0;
    SaveSample peak_{};
public:
    void Enable(bool enabled) noexcept {enabled_=enabled;}
    SaveSample Take() noexcept {return std::exchange(peak_,SaveSample{});}
    // Existing savegame (0), savedb_slot_add_save (8) and async_group_end
    // (4) callbacks. A missing or repeated boundary invalidates the split.
    class Scope {
        SaveTiming* timer_=nullptr;
        unsigned which_;
        std::int64_t entry_=0,before_=0,after_=0;
    public:
        Scope(SaveTiming& t,unsigned which) noexcept:which_(which){
            if(!t.enabled_)return;
            if(which==0){
                if(t.active_){t.invalid_=true;return;}
                t.active_=true;t.invalid_=false;
                t.body_=t.row_=t.rowEnd_=t.group_=t.groupEnd_=t.end_=t.nestedObservers_=0;
                t.cpu_=Cpu();t.start_=Now();
            }else if(!t.active_||(which!=4&&which!=8))return;
            timer_=&t;entry_=Now();
        }
        void Before() noexcept {if(timer_)before_=Now();}
        void After() noexcept {if(timer_)after_=Now();}
        ~Scope() noexcept {
            if(!timer_)return;
            auto& t=*timer_;
            const auto finish=Now();
            if(!before_||!after_)t.invalid_=true;
            if(which_!=0){
                auto& begin=which_==8?t.row_:t.group_;
                auto& end=which_==8?t.rowEnd_:t.groupEnd_;
                if(begin)t.invalid_=true;
                begin=entry_;end=finish;
                t.nestedObservers_+=(before_-entry_)+(finish-after_);
                return;
            }
            t.active_=false;
            if(!after_||finish-t.start_<=t.peak_.total)return;
            t.body_=before_;t.end_=after_;
            SaveSample s;
            s.total=finish-t.start_;s.prepare=before_-t.start_;s.post=finish-after_;
            const auto cpu=Cpu();s.threadCpu=t.cpu_>=0&&cpu>=t.cpu_?cpu-t.cpu_:-1;
            s.ordered=!t.invalid_&&t.body_<=t.row_&&t.rowEnd_<=t.group_&&t.groupEnd_<=t.end_;
            if(s.ordered){
                s.beforeRow=t.row_-t.body_;s.row=t.rowEnd_-t.row_;
                s.build=t.group_-t.rowEnd_;s.submit=t.groupEnd_-t.group_;s.tail=t.end_-t.groupEnd_;
                s.observers=s.prepare+s.post+t.nestedObservers_;
            }
            t.peak_=s;
        }
    };
};
inline thread_local SaveTiming nativeSaveTiming;
}
