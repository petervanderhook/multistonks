#include "native-clock-rate.hpp"
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
namespace c=stonks::clockrate;
namespace {unsigned checks=0;void Check(bool x,const char* label){++checks;if(!x)throw std::runtime_error(label);}}
int main(){try{
 Check(!c::detail::CrossesDay(99.7,0.3),"native threshold is strictly greater than100");
 Check(c::detail::CrossesDay(99.8,0.3),"regular0.3 frame crossing");
 Check(!c::detail::CrossesDay(99.1,0.9)&&c::detail::CrossesDay(99.2,0.9),"test-rate operand uses same strict day threshold");
 Check(!c::detail::CrossesDay(98.5,1.5)&&c::detail::CrossesDay(98.6,1.5),"3x original benchmark increment retains strict >100 boundary");
 for(const auto n:{std::nan(""),std::numeric_limits<double>::infinity(),-1.0})Check(!c::detail::CrossesDay(n,0.3),"invalid old timer never invokes resolver");
 for(const auto n:{std::nan(""),std::numeric_limits<double>::infinity(),0.0,-0.3})Check(!c::detail::CrossesDay(100,n),"invalid increment never invokes resolver");
 Check(c::detail::TimerNumber(YYTK::VALUE_REAL,std::bit_cast<std::uint64_t>(99.8))==99.8,"native REAL timer copied without engine conversion");
 Check(c::detail::TimerNumber(YYTK::VALUE_INT32,100)==100,"native INT32 timer");Check(c::detail::TimerNumber(YYTK::VALUE_INT64,100)==100,"native INT64 timer");
 Check(c::detail::TimerNumber(YYTK::VALUE_INT32,0xffffffffULL)==-1,"signed INT32 conversion stays exact");
 Check(!c::detail::TimerNumber(YYTK::VALUE_INT64,9007199254740992ULL),"INT64 outside exact numeric bound rejected");
 Check(!c::detail::TimerNumber(YYTK::VALUE_REAL,std::bit_cast<std::uint64_t>(std::nan(""))),"nonfinite REAL timer rejected");
 for(const auto kind:{YYTK::VALUE_REF,YYTK::VALUE_BOOL,YYTK::VALUE_OBJECT,YYTK::VALUE_PTR,YYTK::VALUE_STRING,YYTK::VALUE_UNDEFINED})Check(!c::detail::TimerNumber(kind,100),"references and other native kinds are never numeric timer values");
 bool active=false;c::BoundaryCounts counts;unsigned calls=0;
 c::detail::InvokeBeforeRollover({},active,counts);Check(counts.callbacks==0&&!active,"unconfigured callback remains unavailable");
 const std::function<void()> nested=[&]{++calls;c::detail::InvokeBeforeRollover([&]{calls+=100;},active,counts);};
 c::detail::InvokeBeforeRollover(nested,active,counts);Check(calls==1&&counts.callbacks==1&&counts.reentrant==1&&counts.failures==0&&!active,"nested engine entry cannot duplicate resolver invocation");
 unsigned forwarded=0;c::detail::InvokeBeforeRollover([&]{++calls;throw 7;},active,counts);++forwarded;
 Check(calls==2&&counts.callbacks==2&&counts.failures==1&&!active&&forwarded==1,"callback exception is counted without escaping or skipping native continuation");
 c::detail::InvokeBeforeRollover([&]{++calls;},active,counts);Check(calls==3&&counts.callbacks==3&&counts.failures==1&&!active,"failure remains visible without a stuck reentry lease");
 c::NativeClockRate clock(nullptr,false,[](const std::string&){},1);
 Check(!clock.RolloverAvailable()&&clock.BoundaryFailures()==0,"no preinstall availability claim");Check(!clock.SetBeforeRollover(0,[]{ }),"registration requires actual bound engine thread");
 Check(clock.SetBeforeRollover(GetCurrentThreadId(),[&]{++calls;}),"trusted quiescent callback registration");
 Check(!clock.RolloverAvailable()&&clock.Operand(nullptr,0.5)==0.5&&calls==3,"uninstalled or foreign caller cannot invoke callback");
 Check(clock.SetBeforeRollover(GetCurrentThreadId(),{}),"quiescent callback can be disabled");
 Check(clock.SetTestMultiplier(GetCurrentThreadId(),5)&&clock.TestMultiplier()==5&&clock.ActualRate()==3.0,"local benchmark5 is supported only after trusted engine-thread binding");
 for(const auto unsupported:{0u,4u,6u,100u})Check(!clock.SetTestMultiplier(GetCurrentThreadId(),unsupported)&&clock.TestMultiplier()==5,"sparse supported benchmark set cannot admit4 or arbitrary faster rate");
 Check(clock.SetTestMultiplier(GetCurrentThreadId(),1)&&clock.TestMultiplier()==1&&std::abs(clock.ActualRate()-0.6)<1e-12,"benchmark restores unchanged release rate");
 c::NativeClockRate benchmark(nullptr,false,[](const std::string&){},5),invalid(nullptr,false,[](const std::string&){},4);
 Check(benchmark.TestMultiplier()==5&&benchmark.ActualRate()==3.0&&!benchmark.RolloverAvailable(),"constructor benchmark does not install hooks implicitly");
 Check(!invalid.Enter(GetCurrentThreadId()),"constructor4 still rejects before native hook installation");
 std::cout<<"PASS "<<checks<<" native regular-clock boundary checks; no hooks or engine calls\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
