#include "company-hype-effects.hpp"
#include <bit>
#include <emmintrin.h>
#pragma float_control(precise,on,push)
#pragma fenv_access(on)

namespace stonks::companyhype {
namespace {
constexpr std::uint32_t ControlMask=0xffc0,ExceptionMasks=0x1f80;
constexpr double Epsilon=0.00001,RoundBound=4503599627370496.0;
bool Finite(double value)noexcept{return (std::bit_cast<std::uint64_t>(value)&0x7ff0000000000000ull)!=0x7ff0000000000000ull;}
double Value(Number n)noexcept{return std::bit_cast<double>(n.bits);}
double Add(double a,double b)noexcept{return _mm_cvtsd_f64(_mm_add_sd(_mm_set_sd(a),_mm_set_sd(b)));}
double Sub(double a,double b)noexcept{return _mm_cvtsd_f64(_mm_sub_sd(_mm_set_sd(a),_mm_set_sd(b)));}
double Mul(double a,double b)noexcept{return _mm_cvtsd_f64(_mm_mul_sd(_mm_set_sd(a),_mm_set_sd(b)));}
int Compare(double a,double b)noexcept{
 const auto difference=Sub(a,b);
 const auto magnitude=std::bit_cast<double>(std::bit_cast<std::uint64_t>(difference)&0x7fffffffffffffffull);
 return magnitude<=Epsilon?0:difference<0?-1:1;
}
double Round(double value)noexcept{
 // Native round's finite bounded SSE path uses current-mode ROUNDSD then
 // CVTTSD2SI->CVTSI2SD. CVTSD2SI directly performs the same current-mode
 // integer rounding here; conversion back is exact within the admitted bound.
 const auto integer=_mm_cvtsd_si64(_mm_set_sd(value));
 return _mm_cvtsd_f64(_mm_cvtsi64_sd(_mm_setzero_pd(),integer));
}
}
Number Real(double value)noexcept{return {0,std::bit_cast<std::uint64_t>(value)};}
std::uint32_t CurrentFpControl()noexcept{return _mm_getcsr()&ControlMask;}
Result Transform(const Entry& entry,const State& input,std::span<const Sample> samples,std::uint32_t control)noexcept{
 Result result;
 if((control&~ControlMask)||control!=CurrentFpControl()||(control&ExceptionMasks)!=ExceptionMasks){result.code=Code::WrongFpControl;return result;}
 for(const auto* number:{&entry.holyday,&entry.partTimeWorkDays,&entry.weekday,&entry.companyPrice,&input.effect,&input.hype}){
  if(number->nativeKind!=0){result.code=Code::UnsupportedKind;return result;}
  if(!Finite(Value(*number)))return result;
 }
 const auto holyday=Value(entry.holyday),work=Value(entry.partTimeWorkDays),weekday=Value(entry.weekday),price=Value(entry.companyPrice);
 if((holyday!=0&&holyday!=1)||weekday<0||weekday>6||Round(weekday)!=weekday)return result;
 auto effect=Value(input.effect),hype=Value(input.hype);
 if(effect>RoundBound||effect<-RoundBound)return result;
 const bool originalOuter=Compare(holyday,0)==0||(Compare(work,0)>0&&Compare(weekday,0)>0&&Compare(weekday,3)<=0);
 const bool weekdayOpen=Compare(weekday,0)>0&&Compare(weekday,6)<0;
 if(!originalOuter||!weekdayOpen||Compare(price,0)<=0){
  if(!samples.empty()){result.code=Code::UnexpectedSample;return result;}
  result.code=Code::Skipped;result.after=input;return result;
 }
 auto draw=[&](Branch branch,double low,double high)->std::optional<double>{
  if(result.consumed>=samples.size()){result.code=Code::MissingSample;return {};}
  const auto& sample=samples[result.consumed];
  if(sample.branch!=branch){result.code=Code::WrongSampleOrder;return {};}
  // Native unit service: UINT32 -> DOUBLE * exact2^-32. Range helper then
  // executes separate MULSD and ADDSD; never replace this with fused lerp.
  const double unit=Mul(static_cast<double>(sample.word),0x1p-32);
  const double ranged=Add(Mul(unit,Sub(high,low)),low);
  if(!Finite(ranged)||ranged<low||ranged>high){result.code=Code::NonfiniteResult;return {};}
  result.draws[result.consumed++]={branch,sample.word,low,high,ranged};return ranged;
 };
 if(Compare(Round(effect),0)>0){
  // Native ctor FCEC0 converts literal integer1 to a REAL RValue first.
  effect=Sub(effect,1.0);
  const auto sample=draw(Branch::PositiveEffect,0.0015,0.021);if(!sample)return result;
  hype=Add(*sample,hype); // add-double native operand order.
 }
 // An independent second source IF re-reads the UPDATED effect. Do not turn
 // this into an else branch or retain a sign computed from the opening state.
 if(Compare(Round(effect),0)<0){
  effect=Add(1.0,effect); // native int-overload REAL branch's operand order.
  const auto sample=draw(Branch::NegativeEffect,0.001,0.02);if(!sample)return result;
  hype=Sub(hype,*sample);
 }
 if(result.consumed!=samples.size()){result.code=Code::UnexpectedSample;return result;}
 if(!Finite(effect)||!Finite(hype)){result.code=Code::NonfiniteResult;return result;}
 result.code=Code::Applied;result.after=State{Real(effect),Real(hype)};return result;
}
}
#pragma float_control(pop)
