#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>

namespace stonks::game::detail {
// Engine-thread application backlog. Before the first accepted world, use the
// newest baseline (character creation may take time). Afterwards coalesce only
// within a day; an unaccepted day must never be replaced by a later day.
template<class Frame,std::size_t MaxItems=512,std::size_t MaxBytes=8*1024*1024>
class NativeWorldQueue {
    struct Entry {Frame frame;std::uint64_t day;};
    std::deque<Entry> entries_;std::size_t bytes_=0;
    std::uint64_t acceptedDay_=0,acceptedRevision_=0;bool started_=false,faulted_=false;
public:
    bool Push(Frame frame,std::uint64_t day){
        if(faulted_||!frame.revision||frame.worldJson.size()>MaxBytes)return Reject();
        if(frame.revision<=acceptedRevision_||(acceptedRevision_&&day<acceptedDay_))return Reject();
        if(!entries_.empty()&&frame.revision<=entries_.back().frame.revision)return Reject();
        const auto previous=entries_.empty()?acceptedDay_:entries_.back().day;
        if(day<previous||(started_&&day-previous>1))return Reject();
        if(!started_){entries_.clear();bytes_=0;}
        const bool replace=!entries_.empty()&&entries_.back().day==day;
        const auto old=replace?entries_.back().frame.worldJson.size():0;
        const auto nextBytes=bytes_-old+frame.worldJson.size();
        if(nextBytes>MaxBytes||(!replace&&entries_.size()>=MaxItems))return Reject();
        if(replace)entries_.pop_back();
        entries_.push_back({std::move(frame),day});bytes_=nextBytes;return true;
    }
    const Frame* Front()const noexcept{return entries_.empty()?nullptr:&entries_.front().frame;}
    void AcceptFront(){if(entries_.empty()||faulted_)return;const auto& front=entries_.front();
        acceptedDay_=front.day;acceptedRevision_=front.frame.revision;started_=true;
        bytes_-=front.frame.worldJson.size();entries_.pop_front();}
    // Trusted local lifecycle ONLY: the preceding character has been retired
    // by the authenticated host and will never receive more personal days.
    // A fresh character has no backlog to settle. Keep the newest shared frame
    // and coalesce arrivals until its first accepted baseline. Preserve replay
    // and calendar high-water marks; never recover a fault through this call.
    bool BeginFreshCharacterBaseline()noexcept{
        if(faulted_)return false;
        while(entries_.size()>1){bytes_-=entries_.front().frame.worldJson.size();entries_.pop_front();}
        started_=false;return true;
    }
    void Clear()noexcept{entries_.clear();bytes_=0;acceptedDay_=acceptedRevision_=0;started_=faulted_=false;}
    std::size_t Size()const noexcept{return entries_.size();}
    bool Faulted()const noexcept{return faulted_;}
private:bool Reject()noexcept{faulted_=true;return false;}
};
}
