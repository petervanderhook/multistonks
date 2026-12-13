#pragma once
#include "../actor-retirement/native-retirement.hpp"
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <span>

namespace stonks::retiredcalendar {
using Number=retirement::Number;
struct Authority {
 retirement::Record retirement;retirement::Binding current;
 bool operator==(const Authority&)const=default;
};
enum class Code {Disabled,NotBound,Watching,StepActive,TimerAdvanced,DayPending,
 DayStarted,AssetTimerAdvanced,CalendarFinished,Busy,WrongThread,WrongBoundary,WrongAuthority,
 InvalidInput,Faulted};
enum class Field:unsigned {GlobalDate,ControllerDate,Month,Timer,Weekday,Day,Count};
using Clock=std::array<Number,static_cast<unsigned>(Field::Count)>;
struct Day {
 std::uint64_t sequence=0;Clock before{},prefix{},afterAssets{},finished{};
 unsigned previousYear=0,previousMonth=0,previousDay=0,year=0,month=0,day=0;
 bool operator==(const Day&)const=default;
};
struct Result {Code code=Code::NotBound;const char* stage="not_bound";std::optional<Day> day;
 bool completeWorldContinuation=false,replacementGranted=false,retiredActorResumed=false;};
namespace detail {
std::optional<double> Numeric(Number)noexcept;
Number Real(double)noexcept;
bool ValidAuthority(const Authority&)noexcept;
struct Tick {double before=0,after=0;bool rollover=false;};
std::optional<Tick> PlanTick(Number)noexcept;
// Normalize ONLY the two already source-proven root Step patches; caller
// must hash the complete result against the pinned original immediately.
bool NormalizeStep(std::span<unsigned char> copiedWholeBody)noexcept;
// Same-process order only; DATA supplies no native or retirement authority.
class Order {
public:
 bool Bind(const Authority&)noexcept;
 Code Before(const Clock&)noexcept;
 Code After(bool originalNormal,const Clock& unchanged)noexcept;
 Code Started(const Day&)noexcept;
 Code AssetFinished(const Day&)noexcept;
 Code Finished(const Day&)noexcept;
 void Fault()noexcept;
 Code State()const noexcept;std::uint64_t Sequence()const noexcept;
 const Clock& BeforeClock()const noexcept;
private:
 std::optional<Authority> authority_;Clock before_{};std::optional<Day> pending_;
 Code state_=Code::NotBound;std::uint64_t sequence_=0;
};
// Production primitive-write path: exact preflight, readback, and reverse
// rollback including the setter that throws/partly writes. Unknown rollback is
// terminal. Never use this for economic effects or a whole native daily body.
enum class WriteResult {Applied,PreflightMismatch,Restored,Unknown};
template<class Read,class Write>
WriteResult CheckedWrite(const Clock& before,const Clock& after,Read&& read,Write&& write)noexcept{
 std::array<unsigned,static_cast<unsigned>(Field::Count)> changed{};unsigned count=0;
 try{if(read()!=before)return WriteResult::PreflightMismatch;for(unsigned i=0;i<before.size();++i)if(before[i]!=after[i]){changed[count++]=i;write(i,after[i]);}if(read()==after)return WriteResult::Applied;}catch(...){}
 bool restored=true;while(count){const auto i=changed[--count];try{write(i,before[i]);}catch(...){restored=false;}}
 try{return read()==before&&restored?WriteResult::Restored:WriteResult::Unknown;}catch(...){return WriteResult::Unknown;}
}
}
struct Callbacks {std::function<std::optional<Authority>()> currentAuthority;};
// Default OFF / UNWIRED. Root owns the original whole Step and MUST call it
// exactly once, then AfterStep(normal). Original abort faults without writing.
// Uses the actual retired HOST controller; no fake Self/bankruptcy reset.
// This is the calendar portion, NOT a complete continuing world driver.
class NativeRetiredWorldCalendar {
public:
 NativeRetiredWorldCalendar(YYTK::YYTKInterface*,bool steam,Callbacks,bool explicitOptIn=false);
 ~NativeRetiredWorldCalendar();
 bool Bind(DWORD engineThread);
 bool BeforeStep(YYTK::CInstance* actualSelf,YYTK::CCode* actualCode,bool alreadyOriginal=false)noexcept;
 Result AfterStep(bool originalReturnedNormally)noexcept;
 // Only after DayPending, at the SAME trusted engine boundary. Prefix uses
 // native date_inc_day/getters; Self date/caches advance, global.mydata stays
 // OLD exactly as in original Step during shared daily work. Timer becomes0.
 Result BeginDay()noexcept;
 // At original newday_assets timer+=1 point ONLY, after preceding shared
 // asset work. Does not call any asset/private actor body. Fixed REAL0->1.
 Result AfterAssetPhase()noexcept;
 // Future COMPLETE synchronous shared driver runs between these calls. This
 // method only copies the date to global.mydata, never attests those phases.
 // Do not yield another native Step between BeginDay and FinishDay. No private
 // newday/charity/tasks/wages/stat/estate/loan writes are made or authorized.
 Result FinishDay()noexcept;
 void OriginalAborted()noexcept;
 bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
