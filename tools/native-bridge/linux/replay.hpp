#pragma once
#include "market.hpp"
#include "../src/native-day-history.hpp"
#include "../day-transition/native-day-distance.hpp"
#include "../transport/worker/session-worker.hpp"

namespace stonks::linuxclient {
// Download a continuous range while still on the character screen. A missing
// or invalid closing market must not leave the wallet partially advanced.
class Replay {
    using Time=std::chrono::steady_clock;
    unsigned next=0;
    int civil=0;
    std::uint64_t previous=0,revision=0,request=0;
    dayhistory::Reader reader;
    Time::time_point deadline{};
    std::deque<std::string> days;
    std::string current;
public:
    bool Active() const { return next!=0; }
    int Begin(unsigned saved,const clientworld::Clock& live) {
        if (Active() || !days.empty()) return -1;
        const std::chrono::year_month_day date{std::chrono::year(int(saved/10000)),
            std::chrono::month(saved/100%100),std::chrono::day(saved%100)};
        if (!date.ok()) return -1;
        const int today=clientworld::detail::CivilDay(live.year,live.month,live.day);
        civil=clientworld::detail::CivilDay(saved/10000,saved/100%100,saved%100);
        const auto start=clientworld::detail::HostSaveDay(live.nativeDate,today,civil);
        if (start<1 || civil>today || today-civil>int(dayhistory::MaxDays)) return -1;
        if (civil==today) return 0;
        next=static_cast<unsigned>(start);
        deadline=Time::now()+std::chrono::seconds(15);
        return today-civil;
    }
    const char* Pump(transport::SessionWorker& worker,const transport::SessionId& session,
                     std::uint64_t& lastId,const clientworld::Clock& live) {
        if (Time::now()>=deadline) return "HistoryTimeout";
        if (request) return nullptr;
        const auto limit=std::floor(live.nativeDate);
        if (next==limit && civil==clientworld::detail::CivilDay(live.year,live.month,live.day)) {
            if (!worker.GetStatus().ready) return "HistoryFailed";
            next=0;
            return "HistoryReady";
        }
        if (next>=limit || days.size()>=dayhistory::MaxDays) return "HistoryUnavailable";
        auto status=worker.SubmitGuestAction(session,lastId+1,reader.Next(next));
        if (status==transport::ActionResult::RateLimited) return nullptr;
        if (status!=transport::ActionResult::Queued) return "HistoryFailed";
        request=++lastId;
        return nullptr;
    }
    const char* Receive(const transport::Event& event,const clientworld::Key& world,
                        const transport::SessionId& session,std::uint64_t liveSequence,
                        std::uint64_t liveRevision) {
        if (!request || event.requestId!=request || event.sessionId!=session) return "HistoryInvalid";
        request=0;
        deadline=Time::now()+std::chrono::seconds(15);
        switch (reader.Receive(next,event.actionJson)) {
            case dayhistory::Result::Unavailable: return "HistoryUnavailable";
            case dayhistory::Result::Invalid: return "HistoryInvalid";
            case dayhistory::Result::More: return "HistoryPage";
            case dayhistory::Result::Complete: break;
        }
        auto frame=companycharts::DecodeArchived(reader.Bytes());
        if (!frame || !frame->market) return "HistoryInvalid";
        const auto& snapshot=frame->world;
        const auto& date=snapshot.clock;
        if (snapshot.schema!=clientworld::Schema || snapshot.world!=world || snapshot.session!=session ||
            std::floor(date.nativeDate)!=next || clientworld::detail::CivilDay(date.year,date.month,date.day)!=civil ||
            snapshot.sequence<=previous || snapshot.sequence>=liveSequence ||
            snapshot.economicRevision<revision || snapshot.economicRevision>liveRevision) return "HistoryInvalid";
        days.push_back(MarketData(*frame));
        previous=snapshot.sequence;
        revision=snapshot.economicRevision;
        reader={};
        ++next;
        ++civil;
        return "HistoryDay";
    }
    const char* Take() {
        if (Active() || days.empty()) return "";
        current=std::move(days.front());
        days.pop_front();
        return current.c_str();
    }
};
}
