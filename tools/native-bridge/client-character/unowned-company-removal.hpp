#pragma once
#include "client-custody-protocol.hpp"
#include <array>
#include <span>

namespace stonks::clienttrades::detail {
// This is a routing check, not a financial outcome or a load permit. The
// caller must obtain Status through a fresh authenticated, expected-ID reply
// and read all five quantities from the still-blocked local native actor.
inline bool MayMirrorUnownedRemoval(std::string_view dispositionError,
    const clientcustody::Status& status,const custody::Context& owner,
    std::uint64_t incarnation,const custody::Key& issuer,
    std::span<const double> nativeQuantities)noexcept {
    const auto nonzero=[](const auto& key){return std::any_of(key.begin(),key.end(),[](auto b){return b!=0;});};
    if(dispositionError!="custody_closure_missing"||!nonzero(owner.world)||!nonzero(owner.session)
        ||!nonzero(owner.player)||!nonzero(issuer)||!incarnation||incarnation>custody::Max
        ||status.context!=owner||status.revisions.incarnation!=incarnation
        ||status.walletValidated||status.nativeApplied||status.wholeActorReady
        ||nativeQuantities.size()!=5)return false;
    for(const auto value:nativeQuantities)if(!std::isfinite(value)||value!=0)return false;
    return std::none_of(status.positions.begin(),status.positions.end(),[&](const auto& p){return p.issuer==issuer;});
}
}
