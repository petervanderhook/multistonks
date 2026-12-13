#include "native-question-owner.hpp"
#include <cstdlib>
#include <iostream>
using namespace stonks::questions;
namespace {unsigned checks=0;void Check(bool v,const char* name){if(!v){std::cerr<<"FAIL "<<name<<'\n';std::exit(1);}++checks;}}
int main(){
 detail::Decision d;Check(!d.Submit(1,true),"unowned UI cannot submit");
 Check(!d.Start(0,1),"zero token rejected");Check(!d.Start(9007199254740992ULL,1),"inexact UI number rejected");
 Check(!d.Start(1,UINT64_MAX-29999),"deadline overflow rejected");
 Check(d.Start(7,1000)&&d.deadline==31000,"bounded thirty second lease");
 Check(!d.Start(8,2000)&&d.token==7,"max one lease cannot replace receiver");
 Check(!d.Submit(6,true)&&d.phase==detail::Phase::Parked,"stale token rejected");
 Check(!d.Expire(30999),"no early default choice");
 Check(d.Expire(31000)&&d.phase==detail::Phase::QueuedNo,"expiry queues native No");
 Check(!d.Submit(7,true),"late Yes cannot race expired No");
 Check(!d.Expire(32000),"expiry idempotent");Check(d.Begin(),"queued No begins once");
 Check(!d.Begin()&&!d.Submit(7,false),"resolving cannot replay");
 d.phase=detail::Phase::Terminal;Check(!d.Begin()&&!d.Submit(7,true)&&!d.Expire(40000),"terminal ambiguity cannot retry");
 detail::Decision yes;Check(yes.Start(9,0)&&yes.Submit(9,true)&&yes.phase==detail::Phase::QueuedYes,"explicit Yes selected");
 Check(!yes.Submit(9,false)&&!yes.Expire(30000),"explicit decision immutable while queued");
 Check(yes.Begin()&&!yes.Begin(),"Yes native invocation only once");
 detail::Decision no;Check(no.Start(10,0)&&no.Submit(10,false)&&no.Begin(),"explicit No uses same lease path");
 int calls=0,failures=0,value=7;auto failure=[&]()noexcept{++failures;};
 auto& result=detail::NativeOnce([&]()->int&{++calls;return value;},failure);
 Check(calls==1&&failures==0&&&result==&value,"actual forward helper preserves once and reference");
 struct Marker{} marker;bool identical=false;
 try{detail::NativeOnce([&]()->int&{++calls;throw &marker;},failure);}catch(Marker* p){identical=p==&marker;}
 Check(identical&&calls==2&&failures==1,"actual forward helper records and rethrows identical exception once");
 bool effect=false;detail::NativeOnce([&]{++calls;effect=true;},failure);
 Check(effect&&calls==3&&failures==1,"native side effect normal return preserved");
 NativeQuestionOwner disabled(nullptr,nullptr,false,[]{return std::optional<Context>{};});
 Check(!disabled.Install(GetCurrentThreadId()),"default off never installs");
 Check(!disabled.Submit(1,true)&&!disabled.Owns(1)&&!disabled.CurrentView(),"default off exports no receiver");
 disabled.Tick();Check(disabled.CanShutdown()&&disabled.Shutdown(),"default off shutdown safe");
 NativeQuestionOwner enabled(nullptr,nullptr,true,[]{return std::optional<Context>{};},true);
 Check(!enabled.Install(0)&&!enabled.Install(GetCurrentThreadId()),"missing engine/module rejects before hook");
 Check(enabled.CanShutdown()&&!enabled.CurrentView()&&!enabled.Submit(1,false),"failed install no native owner");
 const auto c=enabled.GetCounts();Check(c.adopted==0&&c.yes==0&&c.no==0&&c.failed==0,"preconditions cannot resolve native code");
 std::cout<<"PASS "<<checks<<" retained-question policy/precondition checks (no engine/hooks)\n";
}
