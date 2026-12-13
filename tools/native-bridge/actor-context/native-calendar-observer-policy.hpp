#pragma once
#include "native-calendar-observer.hpp"
#include <cmath>
namespace stonks::actorcontext::calendar::detail {
inline bool Valid(const Context& c)noexcept{const auto nonzero=[](const auto& key){for(auto b:key)if(b)return true;return false;};return nonzero(c.world)&&nonzero(c.session)&&nonzero(c.host)&&c.requestId>0&&c.requestId<=hostopening::MaxExactId&&c.slot<=15;}
struct Sequence {
 unsigned holiday=0,storm=0;bool bad=false,holidayClosed=false,stormClosed=false;
 void Holiday(bool closed)noexcept{if(holiday||storm)bad=true;++holiday;holidayClosed=closed;}
 void Storm(bool closed)noexcept{if(holiday!=1||storm)bad=true;++storm;stormClosed=closed;}
 bool Complete()const noexcept{return !bad&&holiday==1&&storm==1;}
 bool Closed()const noexcept{return holidayClosed||stormClosed;}
};
inline bool Flag(unsigned kind,double value,bool storm,bool& result)noexcept{if(kind!=YYTK::VALUE_BOOL&&(storm||kind!=YYTK::VALUE_REAL))return false;if(!std::isfinite(value)||(value!=0&&value!=1))return false;result=value==1;return true;}
struct Lifetime {bool attempted=false;unsigned published=0,installed=0;bool Ready()const noexcept{return attempted&&published==7&&installed==7;}bool CanRelease(unsigned calls)const noexcept{return !attempted&&!calls;}};
inline bool Matches(const Observation& value,const Context& context,std::uint64_t generation,std::int64_t id,retirement::Number date)noexcept{return Valid(context)&&value.context==context&&generation>0&&value.creationGeneration==generation&&value.sequence>0&&value.controller==id&&value.date==date&&value.canonicalClosed==(value.calendarHoliday||value.storm)&&value.factualCalendarOnly&&!value.wholeActorReady&&!value.worldAuthority;}
template<class Original,class Abort>decltype(auto) ForwardOriginal(Original&& original,Abort&& abort){try{return original();}catch(...){try{abort();}catch(...){}throw;}}
}
