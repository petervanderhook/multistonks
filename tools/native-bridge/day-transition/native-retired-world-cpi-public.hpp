#pragma once
#include "native-retired-world-calendar.hpp"
#include <string>

namespace stonks::retiredcpi {
using Authority=retiredcalendar::Authority;using Day=retiredcalendar::Day;
using Number=retirement::Number;using Digest=retirement::Digest;
constexpr std::size_t MaxTitleBytes=512,MaxBodyBytes=8192;
enum class Code {Disabled,Installed,Bound,Applied,Duplicate,WrongThread,WrongOrder,
 WrongBinding,WrongBoundary,InvalidInput,Busy,PinRejected,Faulted,Unavailable,UnsupportedDebug};
enum class Field:unsigned {Month,Rate,Index,YearStart,YearMonth,LastYearGrowth,Count};
using State=std::array<Number,static_cast<unsigned>(Field::Count)>;
struct PublicNews {
 retirement::Key world{},session{},retirementReceipt{};std::uint64_t daySequence=0;
 unsigned year=0;Number growth{};std::string title,body;
 // Actual native localized content, not private notification/window delivery.
 bool deliveryPending=true,privateNotificationInvoked=false;
};
struct Observation {Authority authority;Day day;State before{},after{};std::optional<PublicNews> news;
 bool nativeMonthCoreApplied=false,publicNewsCaptured=false,worldContinuationComplete=false,
 retiredActorResumed=false,replacementGranted=false,restartReplayComplete=false;};
struct Result {Code code=Code::Unavailable;const char* stage="not_started";std::optional<Observation> observation;};
namespace detail {
bool ValidPublicText(std::string_view,std::size_t maximum)noexcept;
// Pure routing matches the exact native CALL return, not any callback name.
bool NotificationScope(bool lease,bool engineThread,std::uint64_t callerRva,bool steam)noexcept;
bool ValidNativeResult(unsigned kind,std::uint64_t bits,bool newsCaptured)noexcept;
bool SupportedDebugFlag(Number)noexcept;
class Order {
public:
 bool Bind(const Authority&,unsigned year,unsigned month,unsigned day)noexcept;
 Code Begin(const Authority&,const Day&)noexcept;
 Code Finish(bool verified)noexcept;
 void Fault()noexcept;
 bool Active()const noexcept;bool Faulted()const noexcept;
private:
 std::optional<Authority> authority_;std::optional<Day> pending_,last_;
 unsigned year_=0,month_=0,day_=0;std::uint64_t sequence_=0;bool active_=false,faulted_=false;
};
template<class Original,class Capture>decltype(auto) ForwardNotification(bool scoped,Original&& original,Capture&& capture){
 if(scoped)return capture();return original();
}
}
struct Callbacks {std::function<std::optional<Authority>()> currentAuthority;};
// Default OFF, UNWIRED. Whole actual pinned native month core, including
// January arithmetic, exactly once. Only its exact create_notification call
// is captured as owned public news; unrelated calls forward exactly once.
// Native txt/formatting ring bookkeeping is preserved. cpi_idle_month is a
// shared idle-notice watermark, not frozen character wealth: valid existing
// REAL input avoids ensure's initializer; the excluded idle/Amy wrapper is
// not this month-core phase. No RNG/calendar writes/private daily replay.
// Supported native text route requires autotest_txt_identity exactly false
// before/after, plus pinned round/is_real/REAL multiplication. The native
// ramen number therefore bypasses realfix's trace error path. The unrelated
// trace body may retain the owner's performance hook; no reachable pin is
// relaxed. Debug/unsupported routes never enter the month original.
// Requires root's module+YYTK process-lifetime protection. Installed hooks
// cannot detach/hot-unload, including partial installation. Exit game normally.
class NativeRetiredWorldPublicCpi {
public:
 NativeRetiredWorldPublicCpi(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,Callbacks,bool explicitOptIn=false);
 ~NativeRetiredWorldPublicCpi();
 // Sole engine-thread script barrier, outside originals; lifetime protected
// BEFORE Install. Constructor registers nothing. No runtime fallback.
 bool Install(DWORD engineThread)noexcept;
 bool Bind(YYTK::CInstance* actualRetiredController)noexcept;
 // After actual calendar BeginDay + asset phase, before FinishDay: global
// date OLD, Self date NEW, timer1. Root must not yield a Step between phases.
 Result RunDay(YYTK::CInstance* actualRetiredController,const Day&)noexcept;
 bool CanShutdown()const noexcept;
 static YYTK::RValue& Notification(YYTK::CInstance*,YYTK::CInstance*,YYTK::RValue&,int,YYTK::RValue**,void* actualCaller);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
