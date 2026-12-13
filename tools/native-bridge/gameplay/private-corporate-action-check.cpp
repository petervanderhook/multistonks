#include "private-corporate-action.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace stonks::privatecorporate;
namespace {unsigned checks=0;void Check(bool b,const char* s){if(!b)throw std::runtime_error(s);++checks;}
double FixtureRound(double n){const auto lo=std::floor(n),fraction=n-lo;return fraction<.5?lo:fraction>.5?lo+1:std::fmod(lo,2)==0?lo:lo+1;}
Fact Seed(){Fact f;f.world[0]=1;f.session[0]=2;f.action=1;f.day=19890102;f.issuerGeneration=1;f.oldIssued=10000;f.newIssued=20000;f.nativeFactor=2;return f;}}
int main(){try{auto f=Seed();Portfolio p{{101,11,100,13,5,7,9,-11,13,15}};
 Check(Validate(f),"exact native split fact valid");const auto a=MakePlan(f,p,FixtureRound);Check(a.has_value(),"forward plan exists");
 Check(a->after.values==std::array<double,FieldCount>{202,22,50,26,10,14,18,-22,26,30},"forward complete ten-field result");
 Check(a->before==p&&a->fact==f,"before witness and fact retained");
 f.nativeMode=1;f.newIssued=5000;const auto r=MakePlan(f,p,FixtureRound);Check(r.has_value(),"reverse plan exists");
 Check(r->after.values[0]==51&&r->after.values[1]==6&&r->after.values[3]==7,"native positive ceil rules");
 Check(r->after.values[2]==(100.0*101.0)/51.0,"average uses actual rounded new long quantity");
 Check(r->after.values[4]==2&&r->after.values[5]==4&&r->after.values[6]==4&&r->after.values[8]==6&&r->after.values[9]==8,"pending and histories use supplied native round tie rule");
 Check(r->after.values[7]==-6,"signed purchases round away from zero through abs and ceil");
 auto shortOnly=p;shortOnly.values[0]=0;auto s=MakePlan(f,shortOnly,FixtureRound);Check(s&&s->after.values[2]==(100.0*11)/6,"short-only basis follows native fallback");
 auto flat=shortOnly;flat.values[1]=0;auto z=MakePlan(f,flat,FixtureRound);Check(z&&z->after.values[2]==100,"flat basis left unchanged");
 f=Seed();f.nativeFactor=1.5;f.newIssued=15000;auto half=MakePlan(f,p,FixtureRound);Check(half&&half->after.values[0]==151.5&&half->after.values[1]==16,"forward long unrounded but short uses native round");
 Check(!MakePlan(f,p,{}),"no guessed rounding when dependency absent");Check(!MakePlan(f,p,[](double)->double{throw 1;}),"round failure produces no plan");Check(!MakePlan(f,p,[](double){return .1;}),"noninteger round callback rejected");
 for(const auto bad:{0.0,1.0,-2.0,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}){auto x=f;x.nativeFactor=bad;Check(!Validate(x),"invalid exact operand rejected");}
 for(const auto bad:{0u,30u}){auto x=f;if(bad==0)x.action=0;else x.slot=bad;Check(!Validate(x),"action and slot bounds");}
 {auto x=f;x.newIssued=14999;Check(!Validate(x),"old/new issued cannot disguise different native operand");}
 for(std::size_t i=0;i<FieldCount;++i){auto x=p;x.values[i]=std::numeric_limits<double>::quiet_NaN();Check(!MakePlan(f,x,FixtureRound),"nonfinite private field rejected before write");}
 {auto x=p;x.values[0]=20000;Check(!MakePlan(f,x,FixtureRound),"private ownership above issued rejected");}
 Sequence seq;Check(seq.Reserve(),"dedup capacity allocated before native writes");f=Seed();Check(seq.Inspect(f)==Code::Planned,"first fact planned");seq.Committed(f);Check(seq.Inspect(f)==Code::Duplicate,"identical action idempotent");
 auto conflict=f;conflict.nativeFactor=4;conflict.newIssued=40000;Check(seq.Inspect(conflict)==Code::Conflict,"changed action rejected");
 auto next=f;next.action=2;next.oldIssued=20000;next.newIssued=40000;Check(seq.Inspect(next)==Code::Planned,"consecutive same issuer proof matches prior output");seq.Committed(next);
 auto stale=f;stale.action=3;stale.day--;Check(seq.Inspect(stale)==Code::Stale,"older day cannot apply");
 auto wrong=next;wrong.action=3;wrong.world[0]=3;Check(seq.Inspect(wrong)==Code::WrongBinding,"foreign world cannot reuse sequence");
 auto gen=next;gen.action=3;gen.issuerGeneration=2;gen.oldIssued=40000;gen.newIssued=80000;Check(seq.Inspect(gen)==Code::Conflict,"same slot replacement not adopted as split");
 auto history=next;history.action=3;history.oldIssued=30000;history.newIssued=60000;Check(seq.Inspect(history)==Code::Conflict,"missing issued generation step rejected");
 {auto bad=Seed();bad.day=19890229;Check(!Validate(bad),"invalid calendar day rejected");bad.day=19880229;Check(Validate(bad),"actual leap day accepted");}
 {auto x=p;x.values[4]=-5;x.values[5]=-7;x.values[6]=-9;x.values[9]=-15;const auto signedHistory=MakePlan(Seed(),x,FixtureRound);Check(signedHistory&&signedHistory->after.values[4]==-10&&signedHistory->after.values[9]==-30,"native signed counters preserved without guessed coercion");}
 {Sequence bounded;Check(bounded.Reserve(),"bounded ledger preallocation");Fact first=Seed();for(std::size_t i=0;i<MaxActions;++i){auto item=Seed();item.action=i+1;if(i%2){item.nativeMode=1;item.oldIssued=20000;item.newIssued=10000;}if(bounded.Inspect(item)!=Code::Planned)throw std::runtime_error("bounded action history unexpectedly rejected");bounded.Committed(item);}Check(bounded.Inspect(first)==Code::Duplicate,"old exact duplicate remains idempotent at capacity");auto item=Seed();item.action=MaxActions+1;Check(bounded.Inspect(item)==Code::Capacity,"overflow fails closed before another native write");item=first;item.nativeFactor=4;item.newIssued=40000;Check(bounded.Inspect(item)==Code::Conflict,"changed duplicate still conflicts at capacity");}
 NativePrivateCorporateAction unattached(nullptr,false);Key world{},session{};world[0]=1;session[0]=2;Check(!unattached.Bind(1,world,session,100001),"unattached adapter cannot bind or read engine");Check(unattached.Apply({},Seed()).code==Code::WrongThread&&!unattached.Faulted(),"unattached apply returns before native calls");
 std::cout<<"PASS "<<checks<<" private corporate action DATA checks; native adapter unwired/recovery pending\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
