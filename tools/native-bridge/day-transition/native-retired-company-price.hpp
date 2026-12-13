#pragma once
#include "native-retired-world-calendar.hpp"
#include <vector>

namespace stonks::retiredprice {
using Key=retirement::Key;using Number=retirement::Number;
constexpr unsigned MaxCompanies=30,MaxBacking=4096;
// Root supplies its CURRENT owned world registry. The adapter independently
// derives FreshWorldIssuer(world,slot,generation) and checks the actual native
// generation array. No packet slot/active boolean supplies issuer authority.
struct Issuer {Key id{};unsigned slot=0;std::uint64_t generation=0;bool operator==(const Issuer&)const=default;};
struct Registry {Key world{},session{};std::vector<Issuer> issuers;bool operator==(const Registry&)const=default;};
enum class Code {Applied,Duplicate,Disabled,NotBound,WrongThread,WrongAuthority,
 WrongBoundary,UnknownIssuer,InvalidInput,Busy,Faulted};
struct Observation {
 Key issuer{};unsigned slot=0;std::uint64_t generation=0,daySequence=0;
 Number before{},after{};bool nativePriceFamilyApplied=false;
 bool completeCompanyDay=false,completeWorldContinuation=false,
      retiredActorResumed=false,replacementGranted=false,restartReplayComplete=false;
};
struct Result {Code code=Code::NotBound;const char* stage="not_bound";std::optional<Observation> observation;};
namespace detail {
std::optional<double> Numeric(Number)noexcept;
bool ValidDay(const retiredcalendar::Day&)noexcept;
bool ValidRegistry(const Registry&)noexcept;
bool PriceOnlyChange(const std::vector<Number>& before,const std::vector<Number>& after,unsigned slot)noexcept;
// Same-process dedup, NOT durable native-save/day recovery. Failures after
// entry are terminal: never roll back/retry unknown native economic effects.
class Order {
public:
 bool Bind(const Key& world,const Key& session,std::uint64_t previousDaySequence)noexcept;
 Code Begin(const retiredcalendar::Day&,const Registry&,const Key& issuer)noexcept;
 Code Finish(bool verified)noexcept;void Fault()noexcept;
 bool Active()const noexcept;bool Faulted()const noexcept;
private:
 Key world_{},session_{};std::uint64_t sequence_=0;bool bound_=false,active_=false,faulted_=false;
 std::optional<retiredcalendar::Day> day_;std::optional<Registry> registry_;
 std::uint32_t applied_=0;unsigned pendingSlot_=0;
};
template<class Original,class Verify>Code InvokeOnce(Order& order,Original&& original,Verify&& verify)noexcept{
 if(!order.Active()||order.Faulted())return Code::WrongBoundary;
 try{original();return order.Finish(verify());}catch(...){return order.Finish(false);}
}
}
struct Callbacks {
 std::function<std::optional<retiredcalendar::Authority>()> currentAuthority;
 // Exact active calendar lease, between AfterAssetPhase and FinishDay.
 std::function<std::optional<retiredcalendar::Day>()> currentDay;
 std::function<std::optional<Registry>()> currentRegistry;
};
// Default OFF / UNWIRED. Calls ONLY original stockprice_daily_tick and its
// full pinned closure. Actual public upstream company_price/hype/sector and
// market work MUST already have run in source order. This adapter reads their
// actual state; it neither synthesizes those inputs nor proves their producer.
// The native wrapper also maintains the two derived controller hype caches.
// It does not execute Other10, company profit/trading loops, private wages,
// offers, PR/perk effects, loss resets, native saves or replacement creation.
class NativeRetiredCompanyPrice {
public:
 NativeRetiredCompanyPrice(YYTK::YYTKInterface*,bool steam,Callbacks,bool explicitOptIn=false);
 ~NativeRetiredCompanyPrice();
 bool Bind(DWORD engineThread,std::uint64_t previousDaySequence);
 Result RunIssuer(YYTK::CInstance* actualController,const Key& registeredIssuer)noexcept;
 bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
