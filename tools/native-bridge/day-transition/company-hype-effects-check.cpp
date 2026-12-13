#include "company-hype-effects.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <xmmintrin.h>
#include <smmintrin.h>
#include <intrin.h>
#pragma float_control(precise,on,push)
#pragma fenv_access(on)
namespace h=stonks::companyhype;
namespace {
unsigned checks=0;void Check(bool b,const char* message){if(!b)throw std::runtime_error(message);++checks;}
double Value(h::Number n){Check(n.nativeKind==0,"result remains REAL");return std::bit_cast<double>(n.bits);}
h::Entry Open(){return {h::Real(0),h::Real(0),h::Real(2),h::Real(1000)};}
h::State State(double effect,double hype=1){return {h::Real(effect),h::Real(hype)};}
h::Result Run(h::Entry entry,h::State state,std::span<const h::Sample> samples={}){
 const auto before=state;auto result=h::Transform(entry,state,samples,h::CurrentFpControl());
 Check(state==before,"input remains detached and unchanged");
 Check(!result.completeCompanyDay&&!result.worldContinuation&&!result.nativeMutation,"no execution/readiness authority");return result;
}
void Applied(const h::Result& r,double effect,unsigned consumed){Check(r.code==h::Code::Applied&&r.after.has_value(),"valid source path applied");Check(Value(r.after->effect)==effect,"exact updated effect");Check(r.consumed==consumed,"exact source RNG call count");}
struct RestoreFp{unsigned saved=_mm_getcsr();~RestoreFp(){_mm_setcsr(saved);}};
}
int main(){try{
 RestoreFp restore;_mm_setcsr((restore.saved&~0x6000u)|0x1f80u);
 const std::array up{h::Sample{h::Branch::PositiveEffect,0}},down{h::Sample{h::Branch::NegativeEffect,0}};
 auto result=Run(Open(),State(2),up);Applied(result,1,1);Check(result.draws[0].value==0.0015,"positive native lower literal");Check(Value(result.after->hype)==1.0015,"positive native add");
 result=Run(Open(),State(-2),down);Applied(result,-1,1);Check(result.draws[0].value==0.001,"negative native lower literal");Check(Value(result.after->hype)==0.999,"negative native subtract");
 for(double neutral:{0.0,-0.0,0.5,-0.5}){result=Run(Open(),State(neutral));Applied(result,neutral,0);Check(result.after->hype==h::Real(1),"nearest-even neutral path preserves hype bits");}
 Applied(Run(Open(),State(1.5),up),0.5,1);Applied(Run(Open(),State(-1.5),down),-0.5,1);
 Applied(Run(Open(),State(std::nextafter(0.5,1.0)),up),std::nextafter(0.5,1.0)-1,1);
 Applied(Run(Open(),State(std::nextafter(-0.5,-1.0)),down),1+std::nextafter(-0.5,-1.0),1);
 Check(Run(Open(),State(2)).code==h::Code::MissingSample,"missing sample never fabricates RNG");
 result=Run(Open(),State(2),down);Check(result.code==h::Code::WrongSampleOrder&&!result.after&&result.consumed==0,"wrong branch sample rejects atomically");
 const std::array extra{up[0],down[0]};result=Run(Open(),State(2),extra);Check(result.code==h::Code::UnexpectedSample&&!result.after,"extra sample cannot be silently consumed");
 auto entry=Open();entry.holyday=h::Real(1);Check(Run(entry,State(2)).code==h::Code::Skipped,"closed original gate consumes no RNG");
 Check(Run(entry,State(2),up).code==h::Code::UnexpectedSample,"closed gate rejects an irrelevant sample");
 entry.partTimeWorkDays=h::Real(1);Applied(Run(entry,State(2),up),1,1);entry.weekday=h::Real(3);Applied(Run(entry,State(2),up),1,1);
 entry.weekday=h::Real(4);Check(Run(entry,State(2)).code==h::Code::Skipped,"personal work exception is Monday to Wednesday only");
 for(double weekday:{0.,6.}){entry=Open();entry.weekday=h::Real(weekday);Check(Run(entry,State(2)).code==h::Code::Skipped,"source weekday gate skips weekend");}
 entry=Open();entry.companyPrice=h::Real(0.00001);Check(Run(entry,State(2)).code==h::Code::Skipped,"native inclusive epsilon treats tiny price as zero");
 entry.companyPrice=h::Real(std::nextafter(0.00001,1.0));Applied(Run(entry,State(2),up),1,1);
 entry=Open();entry.weekday=h::Real(2.5);Check(Run(entry,State(2)).code==h::Code::InvalidInput,"unsupported nonintegral weekday rejected");
 auto state=State(2);state.effect.nativeKind=7;Check(Run(Open(),state,up).code==h::Code::UnsupportedKind,"INT32 effect not guessed REAL");
 state=State(std::numeric_limits<double>::infinity());Check(Run(Open(),state).code==h::Code::InvalidInput,"infinity rejected");
 state=State(std::numeric_limits<double>::quiet_NaN());Check(Run(Open(),state).code==h::Code::InvalidInput,"NaN rejected");
 state=State(std::nextafter(4503599627370496.0,std::numeric_limits<double>::infinity()));Check(Run(Open(),state).code==h::Code::InvalidInput,"out-of-domain native integer rounding rejected");
 result=h::Transform(Open(),State(2),up,h::CurrentFpControl()^0x2000u);Check(result.code==h::Code::WrongFpControl&&!result.after,"stale FP mode rejected before sample use");
 result=h::Transform(Open(),State(2),up,h::CurrentFpControl()&~0x80u);Check(result.code==h::Code::WrongFpControl,"unmasked FP exceptions rejected");
 for(unsigned mode=0;mode<4;++mode){
  _mm_setcsr((restore.saved&~0x6000u)|0x1f80u|(mode<<13));
  // SSE rounding controls: nearest-even, down, up, toward zero.
  if(mode==2)Applied(Run(Open(),State(0.5),up),-0.5,1);else Applied(Run(Open(),State(0.5)),0.5,0);
  if(mode==1)Applied(Run(Open(),State(-0.5),down),0.5,1);else Applied(Run(Open(),State(-0.5)),-0.5,0);
  Applied(Run(Open(),State(1.5),up),0.5,1);Applied(Run(Open(),State(-1.5),down),-0.5,1);
 }
 _mm_setcsr((restore.saved&~0x6000u)|0x1f80u);
 bool nonfusedWitness=false;unsigned witnessWord=0;
 for(unsigned index=1;index<4096&&!nonfusedWitness;++index){
  const unsigned word=index*0x9e3779b9u; // fixed coverage of the UINT32 domain.
  const std::array sample{h::Sample{h::Branch::PositiveEffect,word}};
  result=Run(Open(),State(2),sample);Applied(result,1,1);
  const auto fused=std::fma(static_cast<double>(word)*0x1p-32,0.021-0.0015,0.0015);
  if(std::bit_cast<std::uint64_t>(fused)!=std::bit_cast<std::uint64_t>(result.draws[0].value)){nonfusedWitness=true;witnessWord=word;}
 }
 Check(nonfusedWitness,"native MULSD plus ADDSD differs from fused lerp on a real counterexample");
 const std::array endpoint{h::Sample{h::Branch::PositiveEffect,UINT32_MAX}};result=Run(Open(),State(2),endpoint);Applied(result,1,1);
 Check(result.draws[0].value>=0.0015&&result.draws[0].value<=0.021,"UINT32 maximum respects source range");
 int cpu[4]{};__cpuid(cpu,1);Check((cpu[2]&(1<<19))!=0,"SSE4.1 native-round reference available on this test machine");
 const std::array effects{0.0,-0.0,std::numeric_limits<double>::denorm_min(),-std::numeric_limits<double>::denorm_min(),
  std::nextafter(std::numeric_limits<double>::min(),0.0),-std::nextafter(std::numeric_limits<double>::min(),0.0),
  std::numeric_limits<double>::min(),-std::numeric_limits<double>::min(),
  0.5,-0.5,std::nextafter(0.5,1.0),std::nextafter(-0.5,-1.0),1.5,-1.5,4503599627370496.0,-4503599627370496.0};
 const auto nativeRound=[](double value){
  const auto rounded=_mm_round_sd(_mm_setzero_pd(),_mm_set_sd(value),_MM_FROUND_CUR_DIRECTION);
  return _mm_cvtsd_f64(_mm_cvtsi64_sd(_mm_setzero_pd(),_mm_cvttsd_si64(rounded)));
 };
 for(unsigned mode=0;mode<4;++mode)for(unsigned denormalMode=0;denormalMode<4;++denormalMode){
  const unsigned denormalBits=(denormalMode&1?0x40u:0u)|(denormalMode&2?0x8000u:0u);
  _mm_setcsr((restore.saved&~0xe040u)|0x1f80u|(mode<<13)|denormalBits);
  for(double effect:effects){
   const auto first=nativeRound(effect);double expectedEffect=effect;std::array<h::Sample,2> samples{};unsigned count=0;
   if(first>0){expectedEffect=_mm_cvtsd_f64(_mm_sub_sd(_mm_set_sd(expectedEffect),_mm_set_sd(1)));samples[count++]={h::Branch::PositiveEffect,1013904242};}
   if(nativeRound(expectedEffect)<0){expectedEffect=_mm_cvtsd_f64(_mm_add_sd(_mm_set_sd(1),_mm_set_sd(expectedEffect)));samples[count++]={h::Branch::NegativeEffect,1013904242};}
   result=Run(Open(),State(effect),std::span(samples).first(count));Applied(result,expectedEffect,count);
   Check(result.after->effect.bits==std::bit_cast<std::uint64_t>(expectedEffect),"ROUNDSD/CVTT native reference agrees including signed zero/subnormals");
   double expectedHype=1;
   for(unsigned draw=0;draw<count;++draw){
    volatile double low=samples[draw].branch==h::Branch::PositiveEffect?0.0015:0.001;
    volatile double high=samples[draw].branch==h::Branch::PositiveEffect?0.021:0.02;
    const auto unit=_mm_mul_sd(_mm_set_sd(static_cast<double>(samples[draw].word)),_mm_set_sd(0x1p-32));
    const auto width=_mm_sub_sd(_mm_set_sd(high),_mm_set_sd(low));
    const auto nativeRange=_mm_cvtsd_f64(_mm_add_sd(_mm_mul_sd(unit,width),_mm_set_sd(low)));
    Check(std::bit_cast<std::uint64_t>(result.draws[draw].value)==std::bit_cast<std::uint64_t>(nativeRange),"runtime-mode unfused RNG reference matches exact bits");
    expectedHype=samples[draw].branch==h::Branch::PositiveEffect?
     _mm_cvtsd_f64(_mm_add_sd(_mm_set_sd(nativeRange),_mm_set_sd(expectedHype))):
     _mm_cvtsd_f64(_mm_sub_sd(_mm_set_sd(expectedHype),_mm_set_sd(nativeRange)));
   }
   Check(result.after->hype.bits==std::bit_cast<std::uint64_t>(expectedHype),"all FP modes preserve native range then hype operation order");
  }
 }
 std::printf("PASS %u detached hype-stage checks; nonfused RNG witness word=%u; no native execution\n",checks,witnessWord);return 0;
 }catch(const std::exception& error){std::fprintf(stderr,"FAIL %s\n",error.what());return 1;}}
#pragma float_control(pop)
