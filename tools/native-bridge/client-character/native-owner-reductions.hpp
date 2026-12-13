#pragma once
#include "owner-custody-release.hpp"
#include "../gameplay/native-client-world.hpp"
#include "../gameplay/native-market.hpp"
#include <array>
#include <algorithm>
#include <set>

namespace stonks::clienttrades {
// Authenticated owner status + host issuer registry + actual native LONG cells.
// A reduction releases allocation only. Increases require an allocation path;
// this helper cannot grant stock, cash or any other player's holdings.
inline std::optional<std::vector<ownerrelease::Reduction>> NativeOwnerReductions(
 const custody::Context& context,std::uint64_t incarnation,const clientcustody::Status& status,
 const clientworld::Snapshot& frame,const std::array<std::uint64_t,30>& native)noexcept{try{
 if(status.context!=context||status.revisions.incarnation!=incarnation||status.walletValidated||status.nativeApplied||status.wholeActorReady
  ||frame.world!=context.world||frame.session!=context.session||!clientworld::Validate(frame)||frame.economicRevision<status.revisions.marketRevision
  ||status.positions.size()>custody::MaxIssuers)return {};
 std::array<std::uint64_t,30> expected{};std::set<custody::Key> seen;std::vector<ownerrelease::Reduction> reductions;
 for(const auto& p:status.positions){if(!p.quantity||p.quantity>custody::Max||!p.generation||!seen.insert(p.issuer).second)return {};
  const auto found=std::find_if(frame.companies.begin(),frame.companies.end(),[&](const auto& c){return c.slot<30&&c.generation==p.generation&&c.liquidation!=1&&!c.name.empty()&&gameplay::FreshWorldIssuer(context.world,c.slot,c.generation)==p.issuer;});
  if(found==frame.companies.end()||expected[found->slot]||p.quantity>found->issued)return {};expected[found->slot]=p.quantity;
  if(native[found->slot]<p.quantity)reductions.push_back({found->slot,p.issuer,p.generation,p.quantity,native[found->slot]});
 }
 for(unsigned i=0;i<30;++i)if(native[i]>expected[i])return {};
 return reductions;
 }catch(...){return {};}}
}
