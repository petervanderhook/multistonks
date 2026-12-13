#include "ordinary-long-eligibility.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace stonks::gameplay;
namespace ho=stonks::hostopening;
namespace {
unsigned checks=0;
void Check(bool value,const char* label){if(!value){std::cerr<<"FAIL "<<label<<'\n';std::exit(1);}++checks;}
ho::Value Num(double n){ho::Value v;v.data=n;return v;}
ho::Record Seed(){ho::Record r;r.receiptId[0]=1;r.fingerprint[0]=2;
    auto& p=r.opening.provenance;p.world[0]=3;p.session[0]=4;p.host[0]=5;p.requestId=6;p.creationEpoch=7;
    ho::Value b,k,g;b.data=ho::Value::Array(30,Num(100));k.data=ho::Value::Array(30,Num(0));
    g.data=ho::Value::Object{{"company_limit_kil",b},{"company_limit_kil_perk",k}};r.opening.fields={{"globals",g}};return r;
}
ho::Value::Array& Array(ho::Record& r,unsigned index){return std::get<ho::Value::Array>(std::get<ho::Value::Object>(r.opening.fields[0].second.data)[index].second.data);}
}
int main(){
    Check(NativeCustodyLimit(1000,100,0,0)==100,"ordinary base cap shares");
    Check(NativeCustodyLimit(80,100,500,4)==80,"issued caps all perks");
    Check(NativeCustodyLimit(1000,100,500,3)==100,"below rep4 no uplift");
    Check(NativeCustodyLimit(1000,100,500,4)==500,"rep4 positive perk uplift");
    Check(NativeCustodyLimit(1000,100,20,4)==100,"perk never lowers base");
    Check(NativeCustodyLimit(1000,-5,0,4)==0,"negative base clamped");
    Check(NativeCustodyLimit(1000,-5,50,4)==50,"positive eligible perk replaces negative base");
    Check(NativeCustodyLimit(1000,100,-5,4)==100,"negative perk ignored");
    Check(NativeCustodyLimit(1000,100.75,0,0)==100,"integer share boundary floors fractional limit");
    Check(NativeCustodyLimit(1000,.99,0,0)==0,"no fractional shares");
    Check(!NativeCustodyLimit(0,100,0,0),"zero issued rejected");
    Check(!NativeCustodyLimit(CustodyMax+1,100,0,0),"inexact issued rejected");
    Check(!NativeCustodyLimit(100, std::numeric_limits<double>::infinity(),0,0),"infinity rejected");
    Check(!NativeCustodyLimit(100,100,std::numeric_limits<double>::quiet_NaN(),0),"nan rejected even unused perk");
    Check(!NativeCustodyLimit(100,static_cast<double>(CustodyMax)+1,0,0),"unbounded limit rejected");
    Check(OrdinaryLongBuy(1000,100,99,1)==CustodyCode::Allowed,"buy reaches cap");
    Check(OrdinaryLongBuy(1000,100,99,2)==CustodyCode::CustodyExceeded,"buy cannot exceed total custody");
    Check(OrdinaryLongBuy(1000,100,100,1)==CustodyCode::CustodyExceeded,"second purchase blocked at cap");
    Check(OrdinaryLongBuy(1000,100,101,1)==CustodyCode::CustodyExceeded,"lowered cap cannot wrap subtraction");
    Check(OrdinaryLongBuy(80,100,79,2)==CustodyCode::CustodyExceeded,"issued binds lower cap");
    Check(OrdinaryLongBuy(1000,100.9,99,1)==CustodyCode::Allowed,"fractional native cap handled");
    Check(OrdinaryLongBuy(1000,100,0,0)==CustodyCode::InvalidInput,"zero order rejected");
    Check(OrdinaryLongBuy(1000,100,1001,1)==CustodyCode::InvalidInput,"impossible holdings rejected");
    Check(OrdinaryLongBuy(CustodyMax,static_cast<double>(CustodyMax),CustodyMax-1,1)==CustodyCode::Allowed,"max exact boundary accepted");
    Check(OrdinaryLongBuy(CustodyMax,static_cast<double>(CustodyMax),CustodyMax,1)==CustodyCode::CustodyExceeded,"max exact overflow avoided");
    Check(OrdinaryLongSell(101,101)==CustodyCode::Allowed,"sell all even above lowered cap");
    Check(OrdinaryLongSell(100,101)==CustodyCode::InsufficientShares,"no short sale");
    Check(OrdinaryLongSell(0,1)==CustodyCode::InsufficientShares,"empty sell rejected");
    Check(OrdinaryLongSell(100,0)==CustodyCode::InvalidInput,"zero sell rejected");
    auto r=Seed();auto seed=ReadOrdinaryCustodySeed(r);
    Check(seed&&seed->receipt==r.receiptId&&seed->fingerprint==r.fingerprint&&seed->world==r.opening.provenance.world,"seed preserves actual receipt provenance");
    Check(seed&&seed->openingBaseLimits[29]==100&&seed->requestId==6&&seed->creationEpoch==7,"all thirty limits retained");
    Array(r,1)[29]=Num(1);Check(!ReadOrdinaryCustodySeed(r),"one nonzero perk blocks ordinary");
    r=Seed();Array(r,1)[0].data=false;Check(!ReadOrdinaryCustodySeed(r),"bool is not numeric perk zero");
    r=Seed();Array(r,0)[0].data=std::string("100");Check(!ReadOrdinaryCustodySeed(r),"numeric strings rejected");
    r=Seed();Array(r,0).pop_back();Check(!ReadOrdinaryCustodySeed(r),"short native array rejected");
    r=Seed();Array(r,1).push_back(Num(0));Check(!ReadOrdinaryCustodySeed(r),"oversized native array rejected");
    r=Seed();Array(r,0)[0]=Num(std::numeric_limits<double>::quiet_NaN());Check(!ReadOrdinaryCustodySeed(r),"nonfinite seed rejected");
    r=Seed();Array(r,0)[0].data=std::int64_t(CustodyMax+1);Check(!ReadOrdinaryCustodySeed(r),"int64 precision loss rejected");
    r=Seed();r.receiptId={};Check(!ReadOrdinaryCustodySeed(r),"missing actual receipt rejected");
    r=Seed();r.opening.provenance.creationEpoch=0;Check(!ReadOrdinaryCustodySeed(r),"missing lifecycle rejected");
    r=Seed();r.opening.fields.push_back(r.opening.fields[0]);Check(!ReadOrdinaryCustodySeed(r),"duplicate relevant field rejected");
    r=Seed();auto& g=std::get<ho::Value::Object>(r.opening.fields[0].second.data);g.push_back(g[0]);Check(!ReadOrdinaryCustodySeed(r),"duplicate array key rejected");
    std::cout<<"PASS "<<checks<<" ordinary long eligibility checks\n";
}
