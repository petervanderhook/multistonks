#pragma once
#include "native-company-closure.hpp"
#include <charconv>
#include <functional>
#include <span>
#include <vector>

namespace stonks::companyclosure {
// Original positive-price share exchange. The enclosing native merger and
// its exact no-equity-payout deletion must BOTH return before this is retained.
struct Merger {
 Bankruptcy target,acquirer;std::uint64_t issuedAfter=0;
 bool operator==(const Merger&)const=default;
};
inline std::optional<double> ExchangeRatio(const Merger& m)noexcept{
 if(!Valid(m.target)||!Valid(m.acquirer)||m.target.slot==m.acquirer.slot||m.target.date!=m.acquirer.date
    ||m.target.stockValue<=0||m.acquirer.stockValue<=0||m.issuedAfter<m.acquirer.issued||m.issuedAfter>custody::Max)return {};
 const auto ratio=(m.target.stockValue/static_cast<double>(m.target.issued))/(m.acquirer.stockValue/static_cast<double>(m.acquirer.issued));
 if(!std::isfinite(ratio)||ratio<=0||!std::isfinite(ratio*static_cast<double>(m.target.issued))||ratio*static_cast<double>(m.target.issued)>static_cast<double>(custody::Max))return {};return ratio;
}
inline std::string EncodeMerger(const Merger& m){if(!ExchangeRatio(m))return {};
 return "NCM1:"+Encode(m.target)+":"+Encode(m.acquirer)+":"+std::to_string(m.issuedAfter);
}
inline std::optional<Merger> DecodeMerger(std::string_view s)noexcept{try{
 if(!s.starts_with("NCM1:")||s.size()>1900)return {};const auto first=s.find(':',5),second=first==s.npos?s.npos:s.find(':',first+1);
 if(first==s.npos||second==s.npos||s.find(':',second+1)!=s.npos)return {};
 auto target=Decode(s.substr(5,first-5)),acquirer=Decode(s.substr(first+1,second-first-1));if(!target||!acquirer)return {};
 Merger m{*target,*acquirer,0};const auto tail=s.substr(second+1);const auto r=std::from_chars(tail.data(),tail.data()+tail.size(),m.issuedAfter);
 if(r.ec!=std::errc{}||r.ptr!=tail.data()+tail.size()||EncodeMerger(m)!=s)return {};return m;
 }catch(...){return {};}}
inline std::optional<Merger> MergerFromSource(const custody::ClosureSource& s)noexcept{try{
 constexpr std::string_view marker=",\"mergerFact\":\"";const auto at=s.observation.rfind(marker);
 if(at==s.observation.npos||!s.observation.ends_with("\"}"))return {};const auto start=at+marker.size();
 auto m=DecodeMerger(std::string_view(s.observation).substr(start,s.observation.size()-start-2));
 if(!m||m->target.generation!=s.generation)return {};return m;
 }catch(...){return {};}}
using NativeRound=std::function<std::optional<std::uint64_t>(double)>;
inline std::optional<std::vector<custody::MergerGrant>> PlanMergerGrants(const Merger& m,
 std::span<const custody::MergerGrant> holders,std::uint64_t budget,const NativeRound& round)noexcept{try{
 const auto ratio=ExchangeRatio(m);if(!ratio||!round||holders.size()>custody::MaxPlayers||budget>m.issuedAfter-m.acquirer.issued)return {};
 const auto issued=round(static_cast<double>(m.target.issued) * *ratio);if(!issued||*issued!=m.issuedAfter-m.acquirer.issued)return {};
 auto grants=std::vector<custody::MergerGrant>(holders.begin(),holders.end());std::vector<double> exact;std::uint64_t total=0,owned=0;custody::Key prior{};
 for(auto& g:grants){if(g.player<=prior||!g.incarnation||g.incarnation>custody::Max||!g.sourceQuantity||g.sourceQuantity>m.target.issued-owned)return {};prior=g.player;owned+=g.sourceQuantity;
  const auto value=static_cast<double>(g.sourceQuantity) * *ratio;const auto n=round(value);if(!n||*n>custody::Max||*n>custody::Max-total)return {};g.quantity=*n;total+=*n;exact.push_back(value);
 }
 // Preserve native individual rounding unless it would allocate more shares
 // than were issued. Resolve only bounded rounding excess, deterministically
 // taking one share from the greatest rounded-up remainder (owner ID ties).
 if(total>budget&&total-budget>grants.size())return {};
 while(total>budget){std::optional<std::size_t> best;double error=0;
  for(std::size_t i=0;i<grants.size();++i)if(grants[i].quantity){const auto e=static_cast<double>(grants[i].quantity)-exact[i];if(!best||e>error){best=i;error=e;}}
  if(!best)return {};--grants[*best].quantity;--total;
 }return grants;
 }catch(...){return {};}}
}
