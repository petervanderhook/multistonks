#include "native-calendar-observer-policy.hpp"
#include <array>
#include <bit>
#include <cstdio>
#include <limits>
#include <stdexcept>
namespace c=stonks::actorcontext::calendar;namespace d=c::detail;
namespace {unsigned checks=0;void Check(bool value,const char* label){if(!value)throw std::runtime_error(label);++checks;}c::Context Context(){c::Context v;v.world[0]=1;v.session[0]=2;v.host[0]=3;v.requestId=1;return v;}}
int main(){try{
 for(bool holiday:{false,true})for(bool storm:{false,true}){d::Sequence s;s.Holiday(holiday);s.Storm(storm);Check(s.Complete()&&s.Closed()==(holiday||storm),"canonical closure excludes any final private parttime overlay");}
 for(unsigned kind:{0u,1u,2u,3u,4u,5u,6u,7u,10u,13u,15u})for(double value:{-1.0,-0.0,0.0,0.5,0.99999,1.0,2.0,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})for(bool storm:{false,true}){bool out=false;const bool expected=(kind==YYTK::VALUE_BOOL||(!storm&&kind==YYTK::VALUE_REAL))&&(value==0||value==1);Check(d::Flag(kind,value,storm,out)==expected,"strict native return kinds and exact flag payloads");if(expected)Check(out==(value==1),"source-supported flag decodes exactly");}
 for(unsigned scenario=0;scenario<7;++scenario){d::Sequence s;switch(scenario){case 0:break;case 1:s.Holiday(false);break;case 2:s.Storm(false);break;case 3:s.Storm(false);s.Holiday(false);break;case 4:s.Holiday(false);s.Holiday(false);s.Storm(false);break;case 5:s.Holiday(false);s.Storm(false);s.Storm(false);break;default:s.Holiday(false);s.Storm(false);s.bad=true;break;}Check(!s.Complete(),"missing/duplicate/reordered/nested/error children cannot publish false calendar defaults");}
 c::Observation o;o.context=Context();o.creationGeneration=2;o.sequence=1;o.controller=123;o.date={YYTK::VALUE_REAL,std::bit_cast<std::uint64_t>(29222.29)};o.storm=true;o.canonicalClosed=true;Check(d::Matches(o,o.context,2,123,o.date),"exact ticket/controller/date/generation factual record valid");
 for(unsigned change=0;change<11;++change){auto context=o.context;auto generation=2ULL;auto id=123LL;auto date=o.date;auto observed=o;switch(change){case 0:context.world[0]^=1;break;case 1:context.session[0]^=1;break;case 2:context.host[0]^=1;break;case 3:++context.requestId;break;case 4:++context.slot;break;case 5:++generation;break;case 6:++id;break;case 7:++date.bits;break;case 8:date.kind=YYTK::VALUE_INT64;break;case 9:observed.canonicalClosed=false;break;default:observed.worldAuthority=true;break;}Check(!d::Matches(observed,context,generation,id,date),"cross-world/session/create/controller/date/authority observations unavailable");}
 for(unsigned published=0;published<8;++published)for(unsigned installed=0;installed<8;++installed){d::Lifetime life{true,published,installed};Check(life.Ready()==(published==7&&installed==7),"all three trampolines published and installed");Check(!life.CanRelease(0),"all partial patch attempts veto module unmap");}
 unsigned calls=0,aborts=0;int output=7;int& returned=d::ForwardOriginal([&]()->int&{++calls;return output;},[&]{++aborts;});Check(&returned==&output&&calls==1&&aborts==0,"normal original exactly once, output reference unchanged");
 bool caught=false;try{d::ForwardOriginal([&]()->int&{++calls;throw 31;},[&]{++aborts;throw 99;});}catch(int e){caught=e==31;}Check(caught&&calls==2&&aborts==1,"abort observer exception cannot change original exception or retry");
 std::printf("PASS %u passive calendar DATA/order/return/once/lifetime checks; no native calls\n",checks);return 0;
 }catch(const std::exception& e){std::printf("FAIL %s\n",e.what());return 1;}}
