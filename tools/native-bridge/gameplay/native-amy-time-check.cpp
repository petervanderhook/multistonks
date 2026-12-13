#include "native-amy-time.hpp"
#include <cstdlib>
#include <iostream>
using namespace stonks::gameplay;
namespace {unsigned checks=0;void Check(bool v,const char* name){if(!v){std::cerr<<"FAIL "<<name<<'\n';std::exit(1);}++checks;}}
int main(){
    int calls=0,restores=0,timer=17,value=21;bool outsideOriginal=false;
    auto original=[&]()->int&{++calls;timer+=20;outsideOriginal=true;return value;};
    auto restore=[&]() noexcept {++restores;timer=17;};
    auto& sp=detail::AmyTimeForward(false,original,restore);
    Check(calls==1&&restores==0&&timer==37,"singleplayer runs original once without timer policy");
    Check(&sp==&value&&sp==21,"singleplayer original reference/value preserved");
    timer=17;outsideOriginal=false;
    auto& mp=detail::AmyTimeForward(true,original,restore);
    Check(calls==2&&restores==1&&timer==17,"owned multiplayer restores timer after original once");
    Check(outsideOriginal&&&mp==&value,"other original effects and reference preserved");
    struct Marker{} marker;bool identical=false;timer=17;
    try{detail::AmyTimeForward(true,[&]()->int&{++calls;timer+=20;throw &marker;},restore);}catch(Marker* p){identical=p==&marker;}
    Check(identical&&calls==3&&restores==2&&timer==17,"unwind restores once and identical original exception propagates");
    identical=false;try{detail::AmyTimeForward(false,[&]()->int&{++calls;timer+=20;throw &marker;},restore);}catch(Marker* p){identical=p==&marker;}
    Check(identical&&calls==4&&restores==2&&timer==37,"unowned unwind forwards without restore or retry");
    bool reported=false;
    auto failedRestore=[&]() noexcept {++restores;reported=true;};
    detail::AmyTimeForward(true,original,failedRestore);
    Check(calls==5&&restores==3&&reported,"restoration fault reporting never retries original");
    NativeAmyTime empty(nullptr,nullptr,true,[]{return true;});
    Check(empty.CanShutdown()&&empty.Shutdown(),"uninstalled shutdown safe");
    Check(!empty.Install(0,0),"zero engine thread rejected");
    Check(!empty.Install(GetCurrentThreadId(),-1),"negative controller rejected");
    Check(!empty.Install(GetCurrentThreadId(),2147483648LL),"oversized controller rejected");
    Check(!empty.Install(GetCurrentThreadId(),0),"absent engine/module rejected before hooks");
    const auto count=empty.Counts();Check(!count.forwarded&&!count.preserved&&!count.scopeFailures,"precondition failures cannot dispatch native code");
    Check(empty.CanShutdown(),"failed precondition does not acquire lifetime hook");
    std::cout<<"PASS "<<checks<<" Amy time checks (no engine or hooks)\n";
}
