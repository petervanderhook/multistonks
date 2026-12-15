#pragma once
#include "../ledger/shared-stock-custody.hpp"
#include "../gameplay/native-company-closure.hpp"
#include "../gameplay/native-company-merger.hpp"
#include <string_view>

namespace stonks::clientcustody {
struct Registration {
    std::uint64_t incarnation=0,playerRevision=0,worldRevision=0,marketRevision=0;
};
struct Status {
    custody::Context context;
    Registration revisions;
    std::vector<custody::Position> positions;
    // Custody proof only. No remote wallet or loaded-save authority.
    bool walletValidated=false,nativeApplied=false,wholeActorReady=false;
    bool hasSplits=false;
    std::vector<custody::SplitReceipt> splits;
};
// Roll a detached status back one authenticated split. Cannot cross a trade,
// closure or release. Used only to compare a save before replaying its days.
inline bool UndoLastSplit(Status& status) noexcept {
    if(status.splits.empty())return false;
    const auto& r=status.splits.back();
    if(r.Swap()||!r.Valid()||r.playerRevision!=status.revisions.playerRevision)return false;
    for(auto& p:status.positions)if(p.issuer==r.issuer){
        if(p.generation!=r.generation||p.quantity!=r.after)return false;
        p.quantity=r.before;--status.revisions.playerRevision;
        status.splits.pop_back();status.hasSplits=!status.splits.empty();return true;
    }
    return false;
}
// Compare a detached copy with the checkpoint immediately before one
// atomic player trade. Never rewind just one leg or cross a later action.
inline bool UndoLastTransfer(Status& status) {
    if(status.splits.empty()||!status.splits.back().Swap())return false;
    const auto world=status.splits.back().worldRevision;
    const auto day=status.splits.back().day;
    auto prior=status;
    bool seen[custody::MaxIssuers]{};
    while(!prior.splits.empty()&&prior.splits.back().worldRevision==world){
        const auto& r=prior.splits.back();
        if(!r.Valid()||!r.Swap()||r.day!=day||seen[r.swapSlot]
           ||r.playerRevision!=prior.revisions.playerRevision)return false;
        seen[r.swapSlot]=true;
        auto it=prior.positions.begin();
        while(it!=prior.positions.end()&&it->issuer!=r.issuer)++it;
        if(!r.after){
            if(it!=prior.positions.end()||prior.positions.size()>=custody::MaxIssuers)return false;
            prior.positions.push_back({r.issuer,r.generation,r.before});
        }else{
            if(it==prior.positions.end()||it->generation!=r.generation||it->quantity!=r.after)return false;
            if(!r.before)prior.positions.erase(it);
            else it->quantity=r.before;
        }
        --prior.revisions.playerRevision;
        prior.splits.pop_back();
    }
    prior.hasSplits=!prior.splits.empty();
    status=std::move(prior);
    return true;
}
struct SplitReply {custody::SplitReceipt receipt;bool more=false;};
std::string SplitRequest(std::uint64_t incarnation,std::uint64_t after,std::uint64_t through);
std::optional<SplitReply> ReadSplit(std::string_view,const Status&,std::uint64_t after)noexcept;
struct CompanyClosure {
 custody::Context context;custody::Key event{},issuer{};custody::Digest fingerprint{};
 std::uint64_t incarnation=0,generation=0,worldRevision=0,marketRevision=0,quantity=0;
 companyclosure::Bankruptcy fact;
 struct Merger {companyclosure::Bankruptcy acquirer;std::uint64_t issuedAfter=0,beforeQuantity=0,afterQuantity=0;};
 std::optional<Merger> merger;
};
std::optional<CompanyClosure> ReadCompanyClosure(std::string_view,const custody::Context&,std::uint64_t incarnation,const custody::Key& issuer,std::uint64_t generation)noexcept;
std::string CompanyClosureRequest(std::uint64_t incarnation,const custody::Key& issuer,std::uint64_t generation);
// Fixed DATA-only response grammar. No engine parser, variable names, paths,
// handles or executable callbacks can be conveyed by this protocol.
std::optional<Registration> ReadRegistration(std::string_view,const custody::Context&,std::uint64_t incarnation)noexcept;
std::optional<Status> ReadStatus(std::string_view,const custody::Context&,std::uint64_t incarnation)noexcept;
std::optional<custody::Quote> ReadQuote(std::string_view,const custody::Context&)noexcept;
std::optional<custody::Receipt> ReadReceipt(std::string_view,const custody::Quote&)noexcept;
std::optional<std::string> ReadError(std::string_view)noexcept;
std::string RegisterRequest(std::uint64_t configurationRevision,std::uint64_t incarnation);
std::string StatusRequest(std::uint64_t incarnation);
std::string QuoteRequest(const custody::Key& issuer,custody::Side,std::uint64_t quantity,
    std::uint64_t incarnation,std::uint64_t playerRevision,std::uint64_t marketRevision);
std::string OfferRequest(const custody::Key& issuer,std::uint64_t quantity,std::uint64_t total,
    std::uint64_t incarnation,std::uint64_t playerRevision,std::uint64_t marketRevision);
std::string ExecuteRequest(const custody::Quote&);
// Read-only host lookup. Missing receipt never executes/refunds the quote.
std::string RecoverRequest(const custody::Quote&);
std::string CancelRequest(const custody::Quote&);
// Comparison-only view for loading one exact pretrade checkpoint while that
// ONE authenticated accepted order awaits private replay. Never publish this
// as current custody or expose the character as ready from this projection.
std::optional<Status> BeforeAcceptedStatus(const Status& actual,const custody::Quote&,const custody::Receipt&)noexcept;
}
