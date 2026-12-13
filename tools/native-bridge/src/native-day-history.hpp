#pragma once
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

// Public host snapshots only. The existing authenticated action channel
// carries one bounded page per request. No player id or pathname on the wire.
namespace stonks::dayhistory {
constexpr unsigned MaxDay=4000000,MaxBytes=65516,PageBytes=3800;
constexpr unsigned MaxDays=366,Pages=(MaxBytes+PageBytes-1)/PageBytes;
constexpr std::string_view Prefix=R"({"kind":"market_day_v1","day":)";
constexpr std::string_view Missing=R"({"kind":"market_day_unavailable"})";

inline std::string Request(unsigned day,unsigned page){
    return std::string(Prefix)+std::to_string(day)+",\"page\":"+std::to_string(page)+"}";
}
inline bool Number(std::string_view& input,unsigned& n){
    const auto first=input.data();
    const auto parsed=std::from_chars(first,first+input.size(),n);
    if(parsed.ec!=std::errc{}||(parsed.ptr-first>1&&*first=='0'))return false;
    input.remove_prefix(parsed.ptr-first);return true;
}
inline bool Take(std::string_view& input,std::string_view token){
    if(!input.starts_with(token))return false;
    input.remove_prefix(token.size());return true;
}
class Archive {
    struct Entry {unsigned day;std::shared_ptr<const std::string> data;};
    std::deque<Entry> days_;
public:
    void Clear(){days_.clear();}
    std::size_t Size()const{return days_.size();}
    std::string Save()const{
        std::string out;
        for(const auto& e:days_){
            out+=std::to_string(e.day)+":"+std::to_string(e.data->size())+":";
            out+=*e.data;
        }
        return out;
    }
    // Verify the whole catalog before installing any day. The caller
    // validates each native envelope against the actual restored world.
    template<class Check> bool Load(std::string_view bytes,Check check){
        Archive incoming;
        unsigned previous=0,entries=0;
        while(!bytes.empty()){
            unsigned day=0,size=0;
            if(++entries>MaxDays+1||!Number(bytes,day)||day<=previous||day>MaxDay
               ||!Take(bytes,":")||!Number(bytes,size)||!size||size>MaxBytes
               ||!Take(bytes,":")||bytes.size()<size)return false;
            const auto frame=bytes.substr(0,size);
            if(!check(day,frame))return false;
            incoming.Observe(day,frame);
            previous=day;
            bytes.remove_prefix(size);
        }
        days_.swap(incoming.days_);
        return true;
    }
    void Observe(unsigned day,std::string_view bytes){
        if(!day||day>MaxDay||bytes.empty()||bytes.size()>MaxBytes)return;
        // Offer only a continuous suffix. A gap must be known before the
        // first personal settlement, never discovered after paying a bill.
        if(!days_.empty()&&(days_.back().day>day||day>days_.back().day+1))Clear();
        auto data=std::make_shared<const std::string>(bytes);
        if(!days_.empty()&&days_.back().day==day)days_.back().data=std::move(data);
        else{
            days_.push_back({day,std::move(data)});
            while(days_.size()>MaxDays+1)days_.pop_front();
        }
    }
    // One bounded view per authenticated connection. Closed frames are
    // shared, so crossing the retention boundary cannot evict page two
    // during a download. Refresh only when the reader reaches the live tail.
    std::optional<std::string> Reply(std::string_view request,Archive* view=nullptr)const{
        if(!Take(request,Prefix))return {};
        unsigned day=0,page=0;
        if(!Number(request,day)||!Take(request,",\"page\":")||!Number(request,page)||request!="}"
           ||page>=Pages||days_.empty()||day>=days_.back().day)return std::string(Missing);
        // Only closed days can be read, so pages cannot change mid-transfer.
        if(view&&(view->days_.empty()||day>=view->days_.back().day))*view=*this;
        const auto& range=view?view->days_:days_;
        if(day<range.front().day)return std::string(Missing);
        const auto& dataBytes=*range[day-range.front().day].data;
        const auto offset=page*PageBytes;
        if(offset>=dataBytes.size())return std::string(Missing);
        auto data=dataBytes.substr(offset,PageBytes);
        // Canonical native envelopes contain ASCII keys and hex chunks only.
        if(data.find_first_of("~\\")!=data.npos)return std::string(Missing);
        std::replace(data.begin(),data.end(),'"','~');
        auto out=Request(day,page);out.pop_back();
        return out+",\"size\":"+std::to_string(dataBytes.size())+",\"data\":\""+data+"\"}";
    }
};

// Only used before the first settlement, when the save predates available
// history. Probe page zero to find the earliest retained day in at most
// ceil(log2(MaxDays+1)) requests, using the existing read-only protocol.
class StartSearch {
    unsigned low_=0,high_=0;
public:
    bool Active()const{return low_<high_;}
    unsigned Begin(unsigned missing,unsigned live){
        high_=live;
        low_=std::max(missing+1,live>MaxDays?live-MaxDays:0u);
        return Probe();
    }
    unsigned Probe()const{return low_+(high_-low_)/2;}
    unsigned Observe(bool available){
        if(Active()){
            if(available)high_=Probe();
            else low_=Probe()+1;
        }
        return Probe();
    }
};

enum class Result {More,Complete,Unavailable,Invalid};
class Reader {
    unsigned size_=0;
    std::string bytes_;
public:
    const std::string& Bytes()const{return bytes_;}
    std::string Next(unsigned day)const{return Request(day,static_cast<unsigned>(bytes_.size()/PageBytes));}
    Result Receive(unsigned day,std::string_view reply){
        if(reply==Missing&&bytes_.empty())return Result::Unavailable;
        auto prefix=Next(day);prefix.pop_back();
        unsigned size=0;
        if(!Take(reply,prefix)||!Take(reply,",\"size\":")||!Number(reply,size)||size>MaxBytes
           ||size<=bytes_.size()||(size_&&size_!=size)||!Take(reply,",\"data\":\"")||!reply.ends_with("\"}"))
            return Result::Invalid;
        reply.remove_suffix(2);
        if(reply.size()!=std::min<std::size_t>(PageBytes,size-bytes_.size())
           ||reply.find_first_of("\"\\")!=reply.npos)return Result::Invalid;
        size_=size;
        for(char c:reply)bytes_.push_back(c=='~'?'"':c);
        return bytes_.size()==size_?Result::Complete:Result::More;
    }
};
}
