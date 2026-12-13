#include "unowned-company-removal.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
namespace c=stonks::custody;namespace d=stonks::clienttrades::detail;
int main(){try{
    c::Context owner;owner.world.fill(1);owner.session.fill(2);owner.player.fill(3);c::Key issuer{};issuer.fill(4);
    stonks::clientcustody::Status status;status.context=owner;status.revisions={1,2,3,4};
    const std::array<double,5> zero{};
    const auto allowed=[&](const auto& s,const auto& quantities,std::string_view error="custody_closure_missing"){return d::MayMirrorUnownedRemoval(error,s,owner,1,issuer,quantities);};
    const auto need=[](bool b,const char* why){if(!b)throw std::runtime_error(why);};
    need(allowed(status,zero),"fresh same-owner status and all five zero exposures permit a nonfinancial removal");
    auto other=issuer;other[0]^=1;status.positions.push_back({other,1,9});
    need(allowed(status,zero),"holding another issuer must not freeze an unrelated removal");
    status.positions.push_back({issuer,1,1});need(!allowed(status,zero),"host-owned old issuer must retain its disposition gate");status.positions.pop_back();
    for(unsigned i=0;i<5;++i)for(double quantity:{1.,-1.,.5,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}){auto exposed=zero;exposed[i]=quantity;need(!allowed(status,exposed),"long, short, borrowed and both pending families reject every nonzero or malformed value");}
    for(unsigned i=0;i<4;++i){auto foreign=status;switch(i){case 0:foreign.context.world[0]^=1;break;case 1:foreign.context.session[0]^=1;break;case 2:foreign.context.player[0]^=1;break;default:++foreign.revisions.incarnation;break;}need(!allowed(foreign,zero),"another world, session, player or incarnation cannot clear the gate");}
    for(std::string_view error:{"","custody_closure_unavailable","custody_world_not_ready","malformed"})need(!allowed(status,zero,error),"missing bankruptcy receipt is the only eligible error");
    for(unsigned i=0;i<3;++i){auto invalid=status;switch(i){case 0:invalid.walletValidated=true;break;case 1:invalid.nativeApplied=true;break;default:invalid.wholeActorReady=true;break;}need(!allowed(invalid,zero),"routing evidence cannot assert native or remote financial authority");}
    need(!allowed(status,std::span<const double>(zero).first(4)),"all five native families are mandatory");
    need(!d::MayMirrorUnownedRemoval("custody_closure_missing",status,{},1,issuer,zero),"missing owner affinity rejects");
    need(!d::MayMirrorUnownedRemoval("custody_closure_missing",status,owner,1,{},zero),"missing issuer identity rejects");
    std::cout<<"PASS unowned merger/removal routing: unrelated holdings continue; every owned, pending, short, foreign or malformed case retains the gate\n";return 0;
}catch(const std::exception& error){std::cerr<<"FAIL "<<error.what()<<'\n';return 1;}}
