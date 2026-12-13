#include "native-stock-time.hpp"
#include <cstdlib>
#include <iostream>
using namespace stonks::gameplay;
namespace {unsigned count=0;void Check(bool yes,const char* label){if(!yes){std::cerr<<"FAIL "<<label<<'\n';std::exit(1);}++count;}}
int main(){
    int original=0,suppressed=0,value=17;
    auto forward=[&]()->int&{++original;return value;};auto block=[&]()->int&{++suppressed;value=0;return value;};
    auto& first=detail::StockTimeForward(false,forward,block);
    Check(&first==&value&&first==17,"singleplayer preserves original reference/value");
    Check(original==1&&suppressed==0,"singleplayer original exactly once");
    auto& second=detail::StockTimeForward(true,forward,block);
    Check(&second==&value&&second==0,"mp uses suppression output reference");
    Check(original==1&&suppressed==1,"mp never calls original");
    struct Marker{} marker;bool same=false;
    try{detail::StockTimeForward(false,[&]()->int&{++original;throw &marker;},block);}catch(Marker* p){same=p==&marker;}
    Check(same&&original==2&&suppressed==1,"original exception rethrown identically without suppressed path");
    same=false;try{detail::StockTimeForward(true,forward,[&]()->int&{++suppressed;throw &marker;});}catch(Marker* p){same=p==&marker;}
    Check(same&&original==2&&suppressed==2,"suppression exception cannot run original fallback");
    NativeStockTime empty(nullptr,nullptr,true,[]{return true;});
    Check(empty.CanShutdown()&&empty.Shutdown(),"uninstalled component shutdown safe");
    Check(!empty.Install(0),"zero thread rejected without engine lookup");
    Check(!empty.Install(GetCurrentThreadId()),"missing engine/module rejected without hook calls");
    const auto stats=empty.Counts();Check(!stats.forwarded&&!stats.suppressedAdd&&!stats.suppressedRefund&&!stats.scopeFailures,"failed precondition no native dispatch");
    std::cout<<"PASS "<<count<<" native stock time checks (no engine or hooks)\n";
}
