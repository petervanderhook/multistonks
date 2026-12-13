#include "native-field-context-policy.hpp"
#include "native-global-binding-policy.hpp"
#include <cstdio>
#include <stdexcept>
#include <cmath>
#include <limits>
namespace f=stonks::actorcontext::fieldcontext;
namespace d=f::detail;
namespace {unsigned checks=0;void Check(bool v,const char* text){if(!v)throw std::runtime_error(text);++checks;}
d::Scope Make(f::Family family){d::Scope s;s.global=0x1000;s.self=0x2000;s.thread=71;s.depth=1;s.active=true;
 for(unsigned i=0;i<9;++i)if(d::Required(family,i))s.fields[i]=static_cast<int>(i*13+5);
 if(family==f::Family::AverageRead){s.routeCount=2;s.routes[0]={d::Lookup::Find,0,0x3000};s.routes[1]={d::Lookup::Find,1,0x3000};}
 else if(family==f::Family::ShortCostsReset){s.routeCount=3;s.routes[0]={d::Lookup::Get,2,0x3010};s.routes[1]={d::Lookup::Get,3,0x3020};s.routes[2]={d::Lookup::Find,2,0x3030};}
 else{s.routeCount=8;const unsigned fields[]{4,5,6,6,7,6,7,8};for(unsigned i=0;i<8;++i)s.routes[i]={i<5?d::Lookup::Get:d::Lookup::GetL,fields[i],0x4000+i*16};}return s;}
}
int main(){try{
 {
  int realObject=0,ownedObject=0,otherObject=0;void* real=&realObject;void* owned=&ownedObject;
  void* volatile primary=real;void* volatile exposed=real;void* untouched=&otherObject;
  std::array<void* volatile*,8> order{};unsigned writes=0;
  const auto exchange=[&](void* volatile* slot,void* value)noexcept->void*{
   if(writes<order.size())order[writes]=slot;++writes;auto* old=*slot;*slot=value;return old;};
  using Lease=d::GlobalAliasLease<decltype(exchange)>;
  static_assert(!std::is_copy_constructible_v<Lease>);
  {Lease lease(exchange,&primary,&exposed,real,owned);
   Check(primary==owned&&exposed==owned,"both Global aliases bind the same owned object");}
  Check(primary==real&&exposed==real&&untouched==&otherObject,"normal scope restores both aliases and no unrelated slot");
  Check(writes==4&&order[0]==&primary&&order[1]==&exposed&&order[2]==&exposed&&order[3]==&primary,"alias updates have no engine callback between them and restore in reverse order");
  try{Lease lease(exchange,&primary,&exposed,real,owned);throw 17;}catch(int value){Check(value==17,"early failure propagated after alias restoration");}
  Check(primary==real&&exposed==real&&writes==8,"early failure restores both aliases exactly once");
 }
 for(auto family:{f::Family::AverageRead,f::Family::ShortCostsReset,f::Family::DebtDisplay}){
  auto s=Make(family);Check(d::Valid(s),"fixed enrolled family valid");unsigned required=0;for(unsigned i=0;i<9;++i)required+=d::Required(family,i)?1u:0u;Check(required==d::RequiredCount(family),"fixed field set exact");
  for(unsigned i=0;i<s.routeCount;++i){const auto& r=s.routes[i];for(auto hook:{d::Lookup::Get,d::Lookup::GetL,d::Lookup::Find})for(auto owner:{s.global,s.self,std::uintptr_t(0x9999)})for(int field:{-1,5,18,31,44,57,70,83,96,109,INT32_MAX}){int expected=-1;for(unsigned n=0;n<s.routeCount;++n){const auto& route=s.routes[n];if(route.hook==hook&&route.caller==r.caller&&s.fields[route.field]==field&&owner==(d::Self(route.field)?s.self:s.global))expected=static_cast<int>(route.field);}Check(d::Select(s,hook,owner,r.caller,71,field)==expected,"every owner/field/lookup route combination fenced");}
   Check(d::Select(s,r.hook,d::Self(r.field)?s.self:s.global,r.caller+1,71,s.fields[r.field])==-1,"adjacent native return cannot enter scope");Check(d::Select(s,r.hook,d::Self(r.field)?s.self:s.global,r.caller,72,s.fields[r.field])==-1,"foreign thread forwards");
  }
  for(unsigned fault=0;fault<13;++fault){auto bad=s;switch(fault){case 0:bad.active=false;break;case 1:bad.depth=0;break;case 2:bad.depth=2;break;case 3:bad.global=0;break;case 4:bad.self=0;break;case 5:bad.self=bad.global;break;case 6:bad.thread=0;break;case 7:bad.routeCount=0;break;case 8:bad.routeCount=9;break;case 9:bad.routes[0].caller=0;break;case 10:bad.routes[0].field=9;break;case 11:bad.routes[0].hook=static_cast<d::Lookup>(3);break;default:bad.fields[bad.routes[0].field]=-1;break;}Check(!d::Valid(bad),"malformed/nested scope rejected");}
  auto duplicate=s;duplicate.routes[1]=duplicate.routes[0];Check(!d::Valid(duplicate),"same hook/caller/field may not enroll twice");auto duplicatedId=s;duplicatedId.fields[s.routes[1].field]=s.fields[s.routes[0].field];Check(!d::Valid(duplicatedId),"distinct mapped fields require distinct runtime IDs");
  {auto scoped=s;try{struct End{d::Scope& s;~End(){s.active=false;s.depth=0;}}end{scoped};throw 47;}catch(int e){Check(e==47,"exception unchanged");}Check(!d::Valid(scoped),"unwind closes all field routing before external storage release");}
 }
 Check(d::RequiredCount(static_cast<f::Family>(99))==0,"unknown family has no enrollment");
 for(double zeroPath:{-0.0,0.0,std::numeric_limits<double>::denorm_min(),std::nextafter(0.00001,0.0),0.00001}){const auto path=d::EmptyLoansDebt(zeroPath);Check(path.getCount==3&&!path.flag,"inclusive native epsilon nonpositive path uses three reads and false flag");}
 for(double smallPositive:{std::nextafter(0.00001,1.0),0.1,0.49999,0.5,0.50001}){const auto path=d::EmptyLoansDebt(smallPositive);Check(path.getCount==5&&path.flag,"small positive native debt may select true threshold flag with empty loans");}
 for(double largePositive:{std::nextafter(0.50001,1.0),1.0,42.0,std::numeric_limits<double>::max()}){const auto path=d::EmptyLoansDebt(largePositive);Check(path.getCount==5&&!path.flag,"native subtraction and inclusive epsilon boundary select false only beyond exact threshold");}
 for(unsigned published=0;published<8;++published)for(unsigned installed=0;installed<8;++installed){d::Lifetime l{true,published,installed};Check(l.CanInvoke()==(published==7&&installed==7),"all three forwarding trampolines and installed hooks required");Check(!l.CanRelease(0),"every partial installed owner vetoes module unload");}
 d::Lifetime cold;Check(!cold.CanInvoke()&&cold.CanRelease(0)&&!cold.CanRelease(1),"cold owner no calls can release");
 int real[9]{},owned[9]{};unsigned forwarded=0,redirected=0;auto s=Make(f::Family::DebtDisplay);for(unsigned i=0;i<s.routeCount;++i){const auto& r=s.routes[i];auto* cell=d::RouteValue(d::Select(s,r.hook,d::Self(r.field)?s.self:s.global,r.caller,71,s.fields[r.field]),[&]()->int*{++forwarded;return &real[r.field];},[&](unsigned field)->int*{++redirected;return &owned[field];});if(r.hook==d::Lookup::GetL)*cell=static_cast<int>(r.field);}
 Check(forwarded==0&&redirected==8&&real[6]==0&&real[7]==0&&real[8]==0&&owned[6]==6&&owned[7]==7&&owned[8]==8,"actual production reducer routes cached Self destinations to external owned storage");
 Check(d::RouteValue(-1,[&]()->int*{++forwarded;return &real[0];},[&](unsigned)->int*{++redirected;return &owned[0];})==&real[0]&&forwarded==1,"unrelated native call forwards once");
 for(int route:{-1,0}){unsigned original=0,selected=0;bool caught=false;try{d::RouteValue(route,[&]()->int*{++original;throw 53;},[&](unsigned)->int*{++selected;throw 53;});}catch(int e){caught=e==53;}Check(caught&&original==(route<0?1u:0u)&&selected==(route<0?0u:1u),"dispatch exception identity preserved and never retried");}
 std::printf("PASS %u broker catalogue/routing/once/lifetime DATA checks; no native calls\n",checks);return 0;
 }catch(const std::exception& e){std::printf("FAIL %s\n",e.what());return 1;}}
