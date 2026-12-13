#include "native-self-debt-policy.hpp"
#include <cstdio>
#include <stdexcept>
#include <utility>
namespace d=stonks::actorcontext::selfdebt::detail;
namespace {unsigned checks=0;void Check(bool v,const char* label){if(!v)throw std::runtime_error(label);++checks;}}
int main(){try{
 d::Scope s;s.global=0x1000;s.self=0x2000;s.fields={11,22,33,44,55};s.thread=7;s.depth=1;s.active=true;
 constexpr unsigned readFields[]{0,1,2,2,3};for(unsigned i=0;i<5;++i)s.routes[i]={d::Hook::Get,readFields[i],0x3000+i*16};for(unsigned i=0;i<3;++i)s.routes[5+i]={d::Hook::GetL,i+2,0x4000+i*16};
 Check(d::Valid(s),"exact global+Self closure valid");
 for(const auto& route:s.routes)for(auto hook:{d::Hook::Get,d::Hook::GetL})for(auto owner:{s.global,s.self,std::uintptr_t(0x9000)})for(int field:s.fields){const int expected=hook==route.hook&&field==s.fields[route.field]&&owner==(route.field<2?s.global:s.self)?static_cast<int>(route.field):-1;Check(d::Select(s,hook,owner,route.caller,7,field)==expected,"cross product disallows foreign owner/field/hook routing");}
 for(const auto& r:s.routes){Check(d::Select(s,r.hook,r.field<2?s.global:s.self,r.caller+1,7,s.fields[r.field])==-1,"adjacent caller cannot redirect");Check(d::Select(s,r.hook,r.field<2?s.global:s.self,r.caller,8,s.fields[r.field])==-1,"foreign thread forwards");}
 Check(d::Select(s,d::Hook::Get,s.global,s.routes[1].caller,7,s.fields[1])==1,"owned loans actual first read route required independently from debt");
 for(unsigned fault=0;fault<11;++fault){auto bad=s;switch(fault){case 0:bad.active=false;break;case 1:bad.depth=0;break;case 2:bad.depth=2;break;case 3:bad.global=0;break;case 4:bad.self=0;break;case 5:bad.self=bad.global;break;case 6:bad.thread=0;break;case 7:bad.fields[0]=-1;break;case 8:bad.fields[1]=bad.fields[0];break;case 9:bad.routes[1].caller=0;break;default:bad.routes[5].field=0;break;}Check(!d::Valid(bad)&&d::Select(bad,d::Hook::GetL,s.self,s.routes[5].caller,7,33)==-1,"invalid/nested closure cannot route");}
 int real[5]{17,18,19,20,21},owned[5]{42,0,0,0,0};unsigned original=0,redirect=0;auto route=[&](const d::Route& r){return d::RouteValue(d::Select(s,r.hook,r.field<2?s.global:s.self,r.caller,7,s.fields[r.field]),[&]()->int*{++original;return &real[r.field];},[&](unsigned i)->int*{++redirect;return &owned[i];});};
 *route(s.routes[5])=*route(s.routes[0]);*route(s.routes[6])=*route(s.routes[1]);const bool positive=*route(s.routes[2])>0;*route(s.routes[7])=positive&&*route(s.routes[4])>=*route(s.routes[3])-0.5?1:0;
 Check(owned[2]==42&&owned[3]==0&&owned[4]==0,"native-proven threshold shape 42/0/0, not debt sum");Check(real[2]==19&&real[3]==20&&real[4]==21&&original==0&&redirect==8,"owned read/write selection preserves real cells; DATA only not native ABI proof");
 Check(d::RouteValue(-1,[&]()->int*{++original;return &real[0];},[&](unsigned)->int*{++redirect;return &owned[0];})==&real[0]&&original==1,"foreign original exactly once");
 for(int selected:{-1,0}){unsigned forwarded=0,selectedCalls=0;bool caught=false;try{d::RouteValue(selected,[&]()->int*{++forwarded;throw 23;},[&](unsigned)->int*{++selectedCalls;throw 23;});}catch(int value){caught=value==23;}Check(caught&&forwarded==(selected<0?1u:0u)&&selectedCalls==(selected>=0?1u:0u),"exceptions forward unchanged without retry");}
 {auto scoped=s;try{struct End{d::Scope& scope;~End(){scope.active=false;scope.depth=0;}}end{scoped};throw 29;}catch(int e){Check(e==29,"unwind preserved");}Check(!d::Valid(scoped),"owned pointers cannot remain routable after unwind");}
 for(unsigned published=0;published<4;++published)for(unsigned installed=0;installed<4;++installed){d::Lifetime life{true,published,installed};Check(life.CanProbe()==(published==3&&installed==3),"both Get and GetL published+installed before original invocation");Check(!life.CanRelease(0),"partial patch attempts prohibit DLL unmap");}d::Lifetime none;Check(none.CanRelease(0)&&!none.CanRelease(1)&&!none.CanProbe(),"unpatched release has no active dispatcher");
 std::printf("PASS %u Self debt DATA/routing/once/lifetime checks; no native invocation\n",checks);return 0;
 }catch(const std::exception& e){std::printf("FAIL %s\n",e.what());return 1;}}
