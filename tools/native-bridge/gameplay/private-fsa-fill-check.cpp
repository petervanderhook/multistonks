#include "private-fsa-fill.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace stonks::privatefsa;
namespace {unsigned checks=0;void Check(bool b,const char* s){if(!b)throw std::runtime_error(s);++checks;}
double Round(double n){const auto lo=std::floor(n),f=n-lo;return f<.5?lo:f>.5?lo+1:std::fmod(lo,2)==0?lo:lo+1;}}
int main(){try{
 State b{10000,5,0,1000};auto p=PlanFill(b,-1001,1,{});Check(p&&p->touched&&p->violationIntensity==10000,"long reverse flow violates strict floor threshold");Check(p->after==State{0,5,0,1000},"violation resets only K/R and skips final delta");
 p=PlanFill(b,-1000,1,{});Check(p&&!p->violationIntensity&&p->after.riznycya==-1000,"long threshold equality is allowed");
 b.floor=10000;p=PlanFill(b,-2501,1,{});Check(p&&p->violationIntensity==1000,"25percent bound and intensity denominator use original floor");p=PlanFill(b,-2500,1,{});Check(p&&!p->violationIntensity,"25percent equality allowed");
 b={-10000,5,0,1000};p=PlanFill(b,2501,1,{});Check(p&&p->violationIntensity==10000,"negative original position reverses above quarter threshold");p=PlanFill(b,2500,1,{});Check(p&&!p->violationIntensity&&p->after.riznycya==2500,"short threshold equality allowed");
 b={100,2,-20,0};p=PlanFill(b,-6,1,{});Check(p&&p->violationIntensity==100000,"zero floor denominator is native max1");b.floor=-10;p=PlanFill(b,-6,1,{});Check(p&&p->violationIntensity==100000,"negative native floor not normalized");
 b={1000,0,33,19};p=PlanFill(b,1000,1,Round);Check(p&&p->after==State{1000,2,1000,1000},"expired window signed native round delta400 and final accumulation");
 p=PlanFill(b,-1000,1,Round);Check(p&&p->after==State{-1000,-2,-1000,1000},"native negative checkdays preserved without abs or clamp repair");
 p=PlanFill(b,10000,1,Round);Check(p&&p->after.checkdays==7&&p->after.riznycya==10000,"expired window upper bound7");
 Check(!PlanFill(b,1000,1,{}),"required rounding cannot be guessed");Check(!PlanFill(b,1000,1,[](double)->double{throw 1;}),"native rounding failure yields no mutation plan");Check(!PlanFill(b,1000,1,[](double){return .5;}),"noninteger round result rejected");
 unsigned calls=0;const auto unexpected=[&](double){++calls;return 0.0;};
 for(const auto state:{State{0,0,7,2},State{0,8,7,2}}){p=PlanFill(state,10000,1,unexpected);Check(p&&!p->touched&&p->after==state&&!p->violationIntensity,"actual K0 outer branch bypasses unreachable initializer");}
 p=PlanFill(b,0,1,unexpected);Check(p&&!p->touched&&p->after==b,"zero actual holding delta unchanged");p=PlanFill(b,1000,0,unexpected);Check(p&&!p->touched&&p->after==b,"disabled native FSA unchanged");p=PlanFill(b,1000,2,unexpected);Check(p&&!p->touched&&p->after==b,"native exact diff1 gate retained");Check(calls==0,"untouched paths consume no rounding or RNG");
 for(const auto bad:{std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN(),MaxExact+1}){Check(!PlanFill(b,bad,1,Round),"invalid delta rejected");auto x=b;x.kupleno=bad;Check(!PlanFill(x,1,1,Round),"invalid K rejected");x=b;x.checkdays=bad;Check(!PlanFill(x,1,1,Round),"invalid C rejected");x=b;x.riznycya=bad;Check(!PlanFill(x,1,1,Round),"invalid R rejected");x=b;x.floor=bad;Check(!PlanFill(x,1,1,Round),"invalid floor rejected");}
 b={1,2,-MaxExact,1};Check(!PlanFill(b,-1,1,Round),"overflowing cumulative delta rejected");
 std::cout<<"PASS "<<checks<<" private FSA fill checks; no engine/native writes\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
