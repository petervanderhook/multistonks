#include "native-retired-world-cpi.hpp"
#include <chrono>
#include <iostream>
#include <limits>
#include <stdexcept>
namespace r=stonks::retiredworld;
namespace {unsigned checks=0;void Check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
r::Retirement Retirement(){r::Retirement out;out.world.world[0]=1;out.world.session[0]=2;out.world.host[0]=3;out.world.configurationRevision=1;out.world.controller=123;out.actorIncarnation=1;out.receipt[0]=4;out.fingerprint[0]=5;return out;}
r::CanonicalDay Day(){return {1,0,{1980,2,1},{1980,2,2},29253.0};}
}
int main(){try{
 auto loss=Retirement();auto day=Day();Check(r::detail::ValidRetirement(loss)&&r::detail::ValidDay(day),"actual-shaped trusted retirement and next day accepted");
 for(unsigned kind=0;kind<32;++kind)Check(r::detail::ValidNonAnnualResult(kind,0)==(kind==static_cast<unsigned>(YYTK::VALUE_BOOL)),"actual nonannual BOOLfalse result only, not UNDEFINED or numeric false");
 for(const std::uint64_t bits:{1ull,0x3ff0000000000000ull,0x8000000000000000ull,0x7ff8000000000000ull})Check(!r::detail::ValidNonAnnualResult(static_cast<unsigned>(YYTK::VALUE_BOOL),bits),"nonzero or unproved BOOL payload cannot authorize native CPI result");
 for(unsigned field=0;field<8;++field){auto bad=loss;switch(field){case 0:bad.world.world={};break;case 1:bad.world.session={};break;case 2:bad.world.host={};break;case 3:bad.world.configurationRevision=0;break;case 4:bad.world.controller=-1;break;case 5:bad.actorIncarnation=0;break;case 6:bad.receipt={};break;case 7:bad.fingerprint={};break;}Check(!r::detail::ValidRetirement(bad),"missing trusted retirement field rejected");}
 for(const double bad:{0.0,-1.0,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}){auto wrong=day;wrong.nativeDate=bad;Check(!r::detail::ValidDay(wrong),"invalid native date rejected");}
 for(unsigned field=0;field<5;++field){auto bad=day;if(field==0)bad.sequence=0;if(field==1)bad.previousSequence=2;if(field==2)bad.day={1980,2,30};if(field==3)bad.previous={1980,1,31};if(field==4)bad.day={10000,2,2};Check(!r::detail::ValidDay(bad),"invalid calendar/sequence cannot invent settlement");}
 r::detail::OrderedDays ordered;Check(ordered.Begin(loss,day)==r::Code::NotBound,"unbound days cannot run");Check(ordered.Bind(loss,{0,day.previous})&&ordered.Bind(loss,{0,day.previous}),"same retirement binding idempotent");
 for(unsigned field=0;field<8;++field){auto changed=loss;switch(field){case 0:++changed.world.world[0];break;case 1:++changed.world.session[0];break;case 2:++changed.world.host[0];break;case 3:++changed.world.configurationRevision;break;case 4:++changed.world.controller;break;case 5:++changed.actorIncarnation;break;case 6:++changed.receipt[0];break;case 7:++changed.fingerprint[0];break;}Check(ordered.Begin(changed,day)==r::Code::WrongRetirement&&!ordered.Active(),"cross-boundary receipt/source cannot invoke native CPI");}
 unsigned originals=0,verifies=0;Check(r::detail::InvokeOnce(ordered,[&]{++originals;},[&]{++verifies;return true;})==r::Code::WrongOrder&&originals==0&&verifies==0,"no original without admitted ordered lease");
 Check(ordered.Begin(loss,day)==r::Code::Applied,"owned exact next day admitted");Check(ordered.Begin(loss,day)==r::Code::Busy,"nested invocation cannot repeat original");
 Check(r::detail::InvokeOnce(ordered,[&]{++originals;Check(ordered.Active()&&verifies==0,"actual lease covers whole original before verification");},[&]{++verifies;Check(originals==1,"post readback only after original once");return true;})==r::Code::Applied,"verified original advances exact watermark");
 Check(originals==1&&verifies==1&&!ordered.Active()&&ordered.Observed()==r::Watermark{1,day.day},"one native call one verified day");Check(ordered.Begin(loss,day)==r::Code::Duplicate,"same immutable day is duplicate without native replay");
 auto conflict=day;conflict.nativeDate+=0.1;Check(ordered.Begin(loss,conflict)==r::Code::WrongOrder,"same sequence different data cannot replay");
 auto gap=day;gap.sequence=3;gap.previousSequence=2;gap.previous={1980,2,3};gap.day={1980,2,4};Check(ordered.Begin(loss,gap)==r::Code::WrongOrder,"missing canonical day never silently skipped");
 for(unsigned failure=0;failure<3;++failure){r::detail::OrderedDays state;Check(state.Bind(loss,{0,day.previous})&&state.Begin(loss,day)==r::Code::Applied,"failure fixture owns exact lease");unsigned called=0,post=0;volatile bool throws=true;
  const auto result=r::detail::InvokeOnce(state,[&]{++called;if(failure==0&&throws)throw 1;},[&]{++post;if(failure==1&&throws)throw 2;return failure!=2;});
  Check(result==r::Code::Faulted&&state.Faulted()&&!state.Active()&&state.Observed().sequence==0&&called==1,"original/verification failure preserves watermark and terminal unknown effects");
  Check(state.Begin(loss,day)==r::Code::Faulted&&!state.Bind(loss,{0,day.previous}),"partial native effects cannot be reset/retried");Check(post==(failure==0?0u:1u),"original exception never executes normal verification");
 }
 using namespace std::chrono;r::detail::OrderedDays year;const auto start=sys_days{1980y/February/1};Check(year.Bind(loss,{0,{1980,2,1}}),"calendar coverage starts after unsupported January");
 std::uint64_t seq=0;for(auto now=start+days{1};now<=sys_days{1980y/December/31};now+=days{1}){const year_month_day previous{now-days{1}},next{now};r::CanonicalDay f{seq+1,seq,{static_cast<unsigned>(int(previous.year())),unsigned(previous.month()),unsigned(previous.day())},{static_cast<unsigned>(int(next.year())),unsigned(next.month()),unsigned(next.day())},30000.0+static_cast<double>(seq)};
  Check(year.Begin(loss,f)==r::Code::Applied,"every ordered nonannual leap-year day admitted");Check(r::detail::InvokeOnce(year,[&]{++originals;},[]{return true;})==r::Code::Applied,"each supported canonical day executes one complete family");++seq;
 }
 const r::CanonicalDay january{seq+1,seq,{1980,12,31},{1981,1,1},30335};const auto prior=year.Observed();Check(year.Begin(loss,january)==r::Code::UnsupportedAnnualBoundary&&!year.Active()&&year.Observed()==prior,"January rejected before original without consuming calendar day");
 r::Observation partial;Check(!partial.nativeCpiApplied&&!partial.completeWorldContinuation&&!partial.replacementGranted&&!partial.retiredActorResumed&&!partial.restartReplayComplete,"no family fixture can imply whole world/replacement/recovery");
 std::cout<<checks<<" retired native CPI ordering/once/failure/calendar checks PASS; no native execution\n";return 0;
 }catch(const std::exception& error){std::cerr<<"FAIL "<<error.what()<<'\n';return 1;}catch(...){std::cerr<<"FAIL unexpected exception\n";return 1;}}
