#include "native-global-average-probe.hpp"
#include "native-global-average-policy.hpp"
#include <cstdio>
#include <stdexcept>

namespace {unsigned checks=0;void Check(bool b,const char* message){if(!b)throw std::runtime_error(message);++checks;}}
int main(){try{using namespace stonks::actorcontext;using detail::ReadScope;const ReadScope valid{0x1110,0x2220,77,{13,91},1,true};
 Check(detail::Select(valid,0x1110,0x2220,77,13)==0,"exact first field redirects");Check(detail::Select(valid,0x1110,0x2220,77,91)==1,"exact second field redirects");
 for(const auto field:{-1,0,12,14,90,92,INT32_MAX})Check(detail::Select(valid,0x1110,0x2220,77,field)==-1,"foreign field forwards");
 for(const auto delta:{-1,0,1}){if(delta){Check(detail::Select(valid,0x1110+delta,0x2220,77,13)==-1,"wrong owner forwards");Check(detail::Select(valid,0x1110,0x2220+delta,77,13)==-1,"neighbor caller forwards");Check(detail::Select(valid,0x1110,0x2220,77+delta,13)==-1,"foreign thread forwards");}}
 for(unsigned depth=0;depth<5;++depth){auto s=valid;s.depth=depth;Check((detail::Select(s,0x1110,0x2220,77,13)==0)==(depth==1),"only one active invocation");}
 for(unsigned i=0;i<6;++i){auto s=valid;switch(i){case 0:s.active=false;break;case 1:s.owner=0;break;case 2:s.caller=0;break;case 3:s.thread=0;break;case 4:s.fields[0]=-1;break;case 5:s.fields[1]=s.fields[0];break;}Check(detail::Select(s,0x1110,0x2220,77,13)==-1,"invalid binding never redirects");}
 // Exercise an original-once forwarding harness around the production router.
 unsigned forwarded=0,redirected=0;auto run=[&](const ReadScope& s,int field){const auto selected=detail::Select(s,0x1110,0x2220,77,field);if(selected<0){++forwarded;return 99;}++redirected;return selected;};
 Check(run(valid,13)==0&&forwarded==0&&redirected==1,"redirect never calls original");Check(run(valid,15)==99&&forwarded==1,"foreign invokes original once");auto ended=valid;ended.active=false;Check(run(ended,13)==99&&forwarded==2,"ended lease restores pass through");
 ReadScope live=valid;try{struct End{ReadScope& s;~End(){s.active=false;s.depth=0;}}end{live};throw 42;}catch(int n){Check(n==42,"original exception unchanged");}Check(detail::Select(live,0x1110,0x2220,77,13)==-1,"throw ends scope before later lookup");
 detail::Lifetime state;Check(state.CanRelease(0)&&!state.CanProbe(),"uninstalled state releaseable");Check(!state.CanRelease(1),"active dispatch prevents release");state.patchAttempted=true;Check(!state.CanRelease(0)&&!state.CanProbe(),"partial attempt retains owner");state.originalPublished=true;Check(!state.CanProbe(),"publication alone not enabled");state.installed=true;Check(state.CanProbe()&&!state.CanRelease(0),"installed probe remains restart only");state.installed=false;Check(!state.CanRelease(0),"failed installation never recycles callback state");
 NativeGlobalAverageProbe disabled(nullptr,nullptr,false,{});Check(!disabled.BindEngineThread(GetCurrentThreadId()),"absent engine rejects binding");Check(!disabled.Install(),"default OFF never installs");const auto r=disabled.Probe();Check(r.code==Code::Disabled&&r.originalCalls==0&&r.redirectedCalls==0,"default OFF makes no native call");Check(disabled.CanShutdown(),"disabled owner may release");Check(!r.worldContinuation&&!r.serverWalletValidated&&!r.wholeActorReady,"probe has no authority grants");
 std::printf("PASS %u native average routing/lifetime checks (no engine/native invocation)\n",checks);return 0;
 }catch(const std::exception& e){std::printf("FAIL %s\n",e.what());return 1;}}
