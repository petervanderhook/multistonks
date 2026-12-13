#pragma once
#include "../actor-initialization/host-opening.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
#include <array>
#include <functional>
#include <memory>
#include <optional>

namespace stonks::retiredworld {
using Key=hostopening::Key;using Digest=hostopening::Digest;
struct CivilDay {unsigned year=0,month=0,day=0;bool operator==(const CivilDay&)const=default;};
struct Binding {
 Key world{},session{},host{};std::uint64_t configurationRevision=0;std::int64_t controller=-1;
 bool operator==(const Binding&)const=default;
};
// Trusted LOCAL durable loss observation, never peer/GML input. Root must
// persist the actual native whole-original-return 0->1 transition before
// supplying its receipt/fingerprint. This module does not mint that receipt.
struct Retirement {
 Binding world;std::uint64_t actorIncarnation=0;Key receipt{};Digest fingerprint{};
 bool operator==(const Retirement&)const=default;
};
struct Watermark {std::uint64_t sequence=0;CivilDay day;bool operator==(const Watermark&)const=default;};
// Future shared calendar driver supplies exactly its next authoritative day,
// AFTER both native date fields/caches have been committed. This component
// never increments a timer/date, executes a control Step, or invents a day.
struct CanonicalDay {
 std::uint64_t sequence=0,previousSequence=0;CivilDay previous,day;double nativeDate=0;
 bool operator==(const CanonicalDay&)const=default;
};
enum class Code {Applied,Duplicate,Disabled,WrongThread,WrongRetirement,WrongOrder,
 InvalidInput,Busy,NotBound,Faulted,UnsupportedAnnualBoundary,Unavailable};
enum class CpiField:unsigned {Month,Rate,Index,YearStart,YearMonth,LastYearGrowth,Count};
struct Number {unsigned kind=0;std::uint64_t bits=0;bool operator==(const Number&)const=default;};
using CpiState=std::array<Number,static_cast<unsigned>(CpiField::Count)>;
struct Observation {
 Retirement retirement;CanonicalDay day;CpiState before{},after{};
 // One native family is not the complete shared daily simulation.
 bool nativeCpiApplied=false,completeWorldContinuation=false,replacementGranted=false,
      retiredActorResumed=false,restartReplayComplete=false;
};
struct Result {Code code=Code::Unavailable;const char* stage="not_started";std::optional<Observation> observation;};
namespace detail {
bool ValidRetirement(const Retirement&)noexcept;
bool ValidDay(const CanonicalDay&)noexcept;
bool NonAnnualMonth(const CanonicalDay&)noexcept;
bool ValidNonAnnualResult(unsigned nativeKind,std::uint64_t payloadBits)noexcept;
// Exact production same-process sequencing; failure after native entry is
// terminal, since economic effects cannot be safely rolled back/retried.
class OrderedDays {
public:
 bool Bind(const Retirement&,Watermark)noexcept;
 Code Begin(const Retirement& current,const CanonicalDay&)noexcept;
 Code Finish(bool originalReturnedAndVerified)noexcept;
 void Fault()noexcept;
 bool Active()const noexcept;bool Faulted()const noexcept;Watermark Observed()const noexcept;
private:
 std::optional<Retirement> retirement_;Watermark observed_{};
 std::optional<CanonicalDay> pending_,last_;bool active_=false,faulted_=false;
};
template<class Original,class Verify>Code InvokeOnce(OrderedDays& days,Original&& original,Verify&& verify)noexcept{
 if(!days.Active()||days.Faulted())return Code::WrongOrder;
 try{original();return days.Finish(verify());}catch(...){return days.Finish(false);}
}
}
struct Callbacks {
 // Must return the actually persisted retirement of the currently owned HOST
 // world/controller, independently of the lost actor's action capability.
 std::function<std::optional<Retirement>()> currentRetirement;
};
// Default OFF, UNWIRED prototype. Pins and invokes ONLY complete native CPI
// NONANNUAL month core and its proven dependencies. January/unproved annual
// boundary is explicitly refused BEFORE invocation and without advancing its
// watermark. No hooks, private Step/wages/body,
// bankruptcy reset, world recreation, save writes, or character grant.
// Full shared calendar/company/listing/NPC/corporate/delayed driver and durable
// retirement/replacement integration remain REQUIRED before world continuation.
class NativeRetiredWorldCpi {
public:
 NativeRetiredWorldCpi(YYTK::YYTKInterface*,bool steam,Callbacks,bool explicitOptIn=false);
 ~NativeRetiredWorldCpi();
 bool Bind(DWORD engineThread,const Retirement&,Watermark);
 // Trusted shared-driver phase ONLY: after complete ordered shared economic/
 // company/listing work and newspaper/chart calendar ticks, where native Step
 // normally invokes CPI. Those phases are not implemented by this component.
 Result RunDay(YYTK::CInstance* actualController,const CanonicalDay&)noexcept;
 bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
