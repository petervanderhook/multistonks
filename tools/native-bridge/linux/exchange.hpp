#pragma once
#include "identity.hpp"
#include "../client-character/client-custody-protocol.hpp"
#include "../client-character/native-client-cash-grant.hpp"
#include "../gameplay/fresh-issuer-input.hpp"
#include <charconv>
#include <chrono>
#include <cmath>
#include <stdexcept>

namespace stonks::linuxclient {
// The save holds the last applied player revision. Journal every intent before
// it can leave this process. On replay the host either returns the original
// receipt or fences a request it never executed. Never submit Execute twice.
class Exchange {
    using Time=std::chrono::steady_clock;
    enum class Phase {Idle, Register, Status, Quote, Execute, Recover};
    Phase phase=Phase::Idle;
    custody::Context context{};
    std::uint64_t incarnation=0,revision=0,day=0,request=0;
    int directory=-1;
    std::string prefix,outgoing;
    Time::time_point deadline{};
    custody::Key issuer{};
    unsigned slot=0;
    std::uint64_t generation=0,held=0,quantity=0,net=0;
    custody::Side side=custody::Side::Buy;
    double balance=0,retained=0;
    custody::Quote quote{};
    bool initialized=false,ordering=false;
    unsigned retries=0;

    static custody::Key Issuer(const custody::Key& world,unsigned index,std::uint64_t gen) {
        const auto bytes=gameplay::FreshIssuerInput(world,index,gen);
        if(!bytes) throw std::invalid_argument("issuer");
        const auto hash=ledger::Fingerprint(*bytes);
        custody::Key key{};
        std::copy_n(hash.begin(),key.size(),key.begin());
        return key;
    }
    void Queue(Phase next,std::string payload) {
        phase=next;
        request=0;
        outgoing=std::move(payload);
        deadline=Time::now()+std::chrono::seconds(12);
    }
    std::string File() const { return prefix+std::to_string(revision); }
    bool Save(std::string_view raw) const {
        auto body=std::to_string(day)+" "+std::to_string(slot)+" "+std::to_string(held)+" "+
            std::to_string(net)+" "+std::string(raw);
        const auto name=File(),tmp=name+".tmp";
        // One writer holds the endpoint lock. A previous temp file never
        // authorized execution and can be discarded before staging a new one.
        if(unlinkat(directory,tmp.c_str(),0) && errno!=ENOENT) return false;
        Descriptor fd(openat(directory,tmp.c_str(),O_CREAT|O_EXCL|O_WRONLY|O_NOFOLLOW|O_CLOEXEC,0600));
        if(fd.get()<0 || write(fd.get(),body.data(),body.size())!=ssize_t(body.size()) ||
           fsync(fd.get()) || renameat(directory,tmp.c_str(),directory,name.c_str())) return false;
        return fsync(directory)==0;
    }
    // Recover only on the day the local player placed the order. Applying all
    // later buys to an older save before daily expenses would change dividends.
    bool Recover(std::uint64_t through) {
        Descriptor fd(openat(directory,File().c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK));
        if(fd.get()<0 && errno==ENOENT && revision==through) return false;
        struct stat info{};
        std::array<char,transport::MaxActionBytes+128> buf{};
        if(fd.get()<0 || fstat(fd.get(),&info) || !S_ISREG(info.st_mode) || info.st_uid!=geteuid() ||
           (info.st_mode&0077) || info.st_nlink!=1 || info.st_size<=0 || info.st_size>ssize_t(buf.size()) ||
           read(fd.get(),buf.data(),info.st_size)!=info.st_size) throw std::runtime_error("journal");
        auto end=buf.data()+info.st_size;
        const char* pos=buf.data();
        auto field=[&](auto& v) {
            const auto [p,e]=std::from_chars(pos,end,v);
            if(e!=std::errc{} || p==end || *p!=' ') throw std::runtime_error("journal field");
            pos=p+1;
        };
        std::uint64_t date{};
        field(date);field(slot);field(held);field(net);
        auto q=clientcustody::ReadQuote({pos,std::size_t(end-pos)},context);
        if(!q || q->playerRevision!=revision || q->incarnation!=incarnation || held>custody::Max ||
           q->issuer!=Issuer(context.world,slot,q->generation) || net>q->gross ||
           (q->side==custody::Side::Buy ? net!=q->gross : q->quantity>held))
            throw std::runtime_error("journal binding");
        if(date>day) { nextDay=date; return false; }
        quote=*q;
        Queue(Phase::Recover,clientcustody::CancelRequest(quote));
        return true;
    }
    const char* Finish(const char* event) {
        phase=Phase::Idle;
        ordering=false;
        request=0;
        return event;
    }
    std::uint64_t nextDay=0;
public:
    bool Busy() const { return phase!=Phase::Idle; }
    bool Start(const cashgrant::Context& grant,int dir,const std::string& scope,
               std::uint64_t saved,std::uint64_t date) {
        if(Busy() || initialized || dir<0 || scope.size()!=64) return false;
        directory=dir;
        prefix=scope+"-"+std::to_string(grant.incarnation)+".trade-";
        context={grant.world,grant.session,grant.player};
        incarnation=grant.incarnation;
        revision=saved;
        day=date;
        Queue(Phase::Register,clientcustody::RegisterRequest(grant.configurationRevision,incarnation));
        return true;
    }
    bool Advance(std::uint64_t date) {
        if(!initialized || Busy() || date<day) return false;
        day=date;
        if(!nextDay || day<nextDay) return false;
        nextDay=0;
        Queue(Phase::Status,clientcustody::StatusRequest(incarnation));
        return true;
    }
    bool Order(unsigned index,std::uint64_t gen,std::int64_t delta,std::uint64_t before,
               double cash,double commission) {
        if(Busy() || !initialized || nextDay || !delta || !std::isfinite(cash) ||
           !std::isfinite(commission) || commission<0 || commission>1) return false;
        issuer=Issuer(context.world,index,gen);
        slot=index; generation=gen; held=before;
        quantity=std::abs(delta); side=delta>0 ? custody::Side::Buy : custody::Side::Sell;
        balance=cash; retained=commission;
        ordering=true; retries=0;
        Queue(Phase::Status,clientcustody::StatusRequest(incarnation));
        return true;
    }
    const char* Pump(transport::SessionWorker& worker,std::uint64_t& lastId) {
        if(Time::now()>=deadline) return "StockInterrupted";
        if(request) return nullptr;
        const auto id=std::max<std::uint64_t>(lastId,2)+1;
        auto result=worker.SubmitGuestAction(context.session,id,outgoing);
        if(result==transport::ActionResult::RateLimited) return nullptr;
        if(result==transport::ActionResult::Stopped || result==transport::ActionResult::NotConnected)
            return "StockInterrupted";
        if(result!=transport::ActionResult::Queued) return "StockFault";
        lastId=request=id;
        return nullptr;
    }
    const char* Receive(transport::Event& event) {
        if(!request || event.requestId!=request || event.sessionId!=context.session)
            return Finish("StockFault");
        const auto& raw=event.actionJson;
        if(phase==Phase::Register) {
            auto reg=clientcustody::ReadRegistration(raw,context,incarnation);
            if(!reg || reg->playerRevision<revision) return Finish("StockFault");
            Queue(Phase::Status,clientcustody::StatusRequest(incarnation));
            return "StockWait";
        }
        if(phase==Phase::Status) {
            auto status=clientcustody::ReadStatus(raw,context,incarnation);
            if(!status || status->revisions.playerRevision<revision) return Finish("StockFault");
            if(!ordering) {
                initialized=true;
                if(Recover(status->revisions.playerRevision)) return "StockWait";
                return Finish("StockReady");
            }
            if(status->revisions.playerRevision!=revision) return Finish("StockChanged");
            std::uint64_t actual=0;
            for(const auto& p:status->positions) if(p.issuer==issuer && p.generation==generation) actual=p.quantity;
            if(actual!=held || (side==custody::Side::Sell && quantity>held)) return Finish("StockChanged");
            Queue(Phase::Quote,clientcustody::QuoteRequest(issuer,side,quantity,incarnation,revision,status->revisions.marketRevision));
            return "StockWait";
        }
        if(phase==Phase::Quote) {
            auto q=clientcustody::ReadQuote(raw,context);
            if(!q) {
                auto code=clientcustody::ReadError(raw);
                if(code=="custody_stale_quote_request" && retries++<3) {
                    Queue(Phase::Status,clientcustody::StatusRequest(incarnation));
                    return "StockWait";
                }
                if(code=="custody_supply_exceeded") return Finish("StockSoldOut");
                return Finish("StockRejected");
            }
            if(q->issuer!=issuer || q->generation!=generation || q->quantity!=quantity || q->side!=side ||
               q->playerRevision!=revision || q->incarnation!=incarnation) return Finish("StockFault");
            if(side==custody::Side::Buy && balance<q->gross) return Finish("StockFunds");
            net=side==custody::Side::Buy ? q->gross : std::uint64_t(std::nearbyint(q->gross*retained));
            if(!Save(raw)) return Finish("StockFault");
            quote=*q;
            Queue(Phase::Execute,clientcustody::ExecuteRequest(quote));
            return "StockWait";
        }
        const bool recovering=phase==Phase::Recover;
        auto receipt=clientcustody::ReadReceipt(raw,quote);
        if(!receipt) {
            if(recovering) return Finish("StockFault");
            Queue(Phase::Recover,clientcustody::CancelRequest(quote));
            return "StockWait";
        }
        if(!receipt->custodyCommitted) {
            if(unlinkat(directory,File().c_str(),0) || fsync(directory)) return Finish("StockFault");
            return Finish(ordering ? "StockRejected" : "StockReady");
        }
        const bool buy=quote.side==custody::Side::Buy;
        auto after=buy ? held+quote.quantity : held-quote.quantity;
        if(receipt->playerRevision!=revision+1 || receipt->playerQuantity!=after) return Finish("StockFault");
        ++revision;
        event.actionJson="["+std::to_string(slot)+","+std::to_string(quote.generation)+","+
            std::to_string(held)+","+std::to_string(after)+","+std::to_string(net)+","+std::to_string(revision)+"]";
        if(!ordering) {
            Queue(Phase::Status,clientcustody::StatusRequest(incarnation));
            return "StockReplay";
        }
        return Finish("StockFilled");
    }
};
}
