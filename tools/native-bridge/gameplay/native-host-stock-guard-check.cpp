#include "native-host-stock-guard.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
namespace g=stonks::gameplay;
namespace {
unsigned checks=0;
void Check(bool yes,const char* text){if(!yes)throw std::runtime_error(text);++checks;std::cout<<"PASS "<<text<<'\n';}
void Model(){
    {
        const g::CommodityPrices prices{91220,2158,4878,8673,197668,264837};
        g::CommodityQuantities own{0,2,0,0,0,1},changes{0,-2,1,0,0,-1};
        Check(g::CommodityBasketFits(prices,prices,own,changes),"combined oil buy, silver and aluminum sales");
        Check(!g::CommodityBasketFits(prices,prices,own,{}),"empty order");
        auto stale=prices;stale[2]++;
        Check(!g::CommodityBasketFits(prices,stale,own,changes),"stale commodity price denied");
        auto bad=prices;bad[1]=std::numeric_limits<double>::infinity();
        Check(!g::CommodityBasketFits(bad,bad,own,changes),"nonfinite price denied");
        changes[5]=-2;
        Check(!g::CommodityBasketFits(prices,prices,own,changes),"oversell in last row denies entire basket");
        changes[5]=std::numeric_limits<std::int64_t>::min();
        Check(!g::CommodityBasketFits(prices,prices,own,changes),"extreme negative sale");
        changes[5]=g::MaxHostStockQuantity-1;
        Check(!g::CommodityBasketFits(prices,prices,own,changes),"order value exceeds exact native range");
    }
    Check(g::NativeShortDeltaFits(100,0,0,1),"borrowing does not require owned shares");
    Check(g::NativeShortDeltaFits(100,3,2,-2),"return can use available holdings");
    Check(!g::NativeShortDeltaFits(100,1,2,-2),"return cannot create owned shares");
    Check(!g::NativeShortDeltaFits(100,3,1,-2),"return cannot exceed debt");
    Check(!g::NativeShortDeltaFits(100,1,99,2),"borrow cannot exceed issuance");
    Check(!g::NativeShortDeltaFits(100,1,.5,1),"fractional short position rejected");
    Check(!g::NativeShortDeltaFits(100,1,1,std::numeric_limits<std::int64_t>::min()),"extreme signed delta denied");
    std::array<std::int64_t,g::HostStockSlots> basket{};
    unsigned calls=0;const auto allow=[&](unsigned,std::int64_t){++calls;return true;};
    Check(g::CheckNativeStockBasket(0,basket,allow).AllowOriginal()&&calls==0,"empty regular basket does not invent a purchase");
    basket[0]=10;basket[29]=20;
    Check(g::CheckNativeStockBasket(0,basket,allow).code==g::HostStockCode::Approved&&calls==2,"all30 slots including final slot checked");
    calls=0;basket[29]=std::numeric_limits<std::int64_t>::min();
    Check(g::CheckNativeStockBasket(0,basket,allow).code==g::HostStockCode::InvalidBasket&&calls==0,"invalid last row rejects before any policy evaluation");
    basket[29]=g::MaxHostStockQuantity+1;
    Check(g::CheckNativeStockBasket(0,basket,allow).code==g::HostStockCode::InvalidBasket&&calls==0,"oversized final delta never reaches predicate");
    basket[29]=20;
    Check(g::CheckNativeStockBasket(0,std::span(basket).first(29),allow).code==g::HostStockCode::InvalidBasket,"truncated basket cannot hide final purchase");
    Check(g::CheckNativeStockBasket(1,basket,allow).code==g::HostStockCode::UnsupportedTab&&g::CheckNativeStockBasket(g::CommodityTab,basket,allow).code==g::HostStockCode::UnsupportedTab,"short and commodity tabs are outside regular stock capability");
    Check(g::CheckNativeStockBasket(0,basket,{}).code==g::HostStockCode::PredicateUnavailable,"no host policy fails closed");
    Check(g::CheckNativeStockBasket(0,basket,[](unsigned,std::int64_t)->bool{throw 1;}).code==g::HostStockCode::PredicateFailure,"throwing host supply reader fails closed");
    calls=0;const auto lastReject=[&](unsigned slot,std::int64_t){++calls;return slot!=29;};
    Check(g::CheckNativeStockBasket(0,basket,lastReject).code==g::HostStockCode::SupplyRejected&&calls==2,"oversupply in later basket row denies whole original");
    Check(g::NativeStockDeltaFits(100,40,50,10)&&!g::NativeStockDeltaFits(100,40,50,11),"host buys only residual shares after other MP holdings");
    Check(g::NativeStockDeltaFits(100,40,60,0)&&!g::NativeStockDeltaFits(100,40,60,1),"full aggregate ownership allows no additional native host buy");
    Check(g::NativeStockDeltaFits(100,40,60,-40)&&!g::NativeStockDeltaFits(100,40,60,-41),"native sell may release own shares but cannot oversell");
    Check(!g::NativeStockDeltaFits(100,101,0,-1)&&!g::NativeStockDeltaFits(100,40,61,-1),"inconsistent existing aggregate cannot authorize an order");
    Check(g::NativeStockDeltaFits(g::MaxHostStockQuantity,0,0,g::MaxHostStockQuantity),"maximum exact native quantity has no intermediate overflow");
    Check(!g::NativeStockDeltaFits(g::MaxHostStockQuantity,1,g::MaxHostStockQuantity,1)&&!g::NativeStockDeltaFits(100,0,0,std::numeric_limits<std::int64_t>::min()),"overflow and INT64_MIN fail before dangerous arithmetic");
    Check(g::NativeStockDeltaFits(0,0,0,0)&&!g::NativeStockDeltaFits(0,0,0,1),"empty slot cannot supply invented shares");
    bool exact=true;for(std::uint64_t issued=0;issued<=30;++issued)for(std::uint64_t host=0;host<=issued;++host)
        for(std::uint64_t guest=0;guest<=issued-host;++guest)for(std::int64_t delta=-31;delta<=31;++delta){
            const auto expected=static_cast<std::int64_t>(host)+delta;
            const bool fits=expected>=0&&static_cast<std::uint64_t>(expected)+guest<=issued;
            exact&=g::NativeStockDeltaFits(issued,host,guest,delta)==fits;
        }
    Check(exact,"independent exhaustive small supply matrix matches conservation bound");
    basket.fill(0);basket[3]=20;basket[10]=-5;
    const auto original=basket;
    const auto decision=g::CheckNativeStockBasket(0,basket,[](unsigned slot,std::int64_t delta){return g::NativeStockDeltaFits(100,slot==3?70:10,slot==3?15:0,delta);});
    Check(decision.code==g::HostStockCode::SupplyRejected&&basket==original,"rejected mixed buy sell basket is observed without filtering or mutation");
    Check(g::AfterNativeHostStock({g::HostStockCode::Approved},true)==g::HostStockPost::NativeSyncRequired,"normal original return requires fresh native reconciliation");
    Check(g::AfterNativeHostStock({g::HostStockCode::Approved},false)==g::HostStockPost::RevokeGuestTrading,"original exception revokes instead of success post");
    Check(g::AfterNativeHostStock({g::HostStockCode::PassThrough},true)==g::HostStockPost::Unchanged&&g::AfterNativeHostStock({g::HostStockCode::SupplyRejected},false)==g::HostStockPost::Unchanged,"disabled or rejected paths create no original completion evidence");
    for(auto code:{g::HostStockCode::WrongThread,g::HostStockCode::AlreadyHandled,g::HostStockCode::WrongBoundary,
        g::HostStockCode::InvalidInstance,g::HostStockCode::UnsupportedTab,g::HostStockCode::InvalidBasket,g::HostStockCode::SupplyRejected,
        g::HostStockCode::PredicateUnavailable,g::HostStockCode::PredicateFailure,g::HostStockCode::BasketChanged,g::HostStockCode::ReadFailure})
        Check(!g::HostStockDecision{code}.AllowOriginal(),"unproved matched event does not authorize native trade");
}
}
int main(){try{Model();std::cout<<checks<<" native host stock guard checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
