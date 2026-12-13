#pragma once
#include "native-client-checkpoint.hpp"
#include <functional>
namespace stonks::clientcheckpointcanonical {struct Result;}
namespace stonks::clientcheckpointrestored {struct Result;}

namespace stonks::clientcheckpointload {
namespace cc=clientcheckpoint;
constexpr std::size_t MaxMismatchDetails=16;
enum class Code {Armed,LoadBound,FinancialMatched,FinancialMismatch,InvalidInput,
 WrongThread,WrongOrder,WrongBoundary,WrongBinding,CrossSessionUnavailable,
 NativeShape,OriginalAborted,Unavailable,CanonicalFinancialMatched,CanonicalFinancialMismatch,
 PostWarmupMatched,PostWarmupMismatch,WalletHandoffMatched,WalletHandoffMismatch,
 RestoredFinancialMatched,RestoredFinancialMismatch,PostAlarm1Bound,PostAlarm1Observed,
 OwnerNativeRestored,OwnerNativeWarmupMatched,OwnerNativeWarmupMismatch,OwnerNativeHandoffMatched,OwnerNativeHandoffMismatch};
enum class Phase {Idle,Armed,LoadBound,Compared,Failed};
enum class Difference {Length,Kind,Bits,TransientNonzero};
enum class ComparisonMode {StrictRaw,NativeSerializedSubset,NativeRestoredSubset,OwnerSelectedNative};
enum class ObservationStage {ImmediateRestoration,PostWarmup,WalletHandoff,RepairedSaveHandoff};
struct Mismatch {unsigned field=0,index=0;Difference difference=Difference::Bits;};
struct Result {
 Code code=Code::Unavailable;
 std::uint64_t loadLease=0,currentConnectionGeneration=0;
 std::int64_t currentController=-1;
 unsigned comparedFields=0,comparedCells=0,mismatchedFields=0,mismatchedCells=0;
 std::vector<Mismatch> mismatches;
 std::optional<cc::PrivateReadback> observed;
 bool financialReadbackObserved=false,financialReadbackMatched=false;
 ComparisonMode comparisonMode=ComparisonMode::StrictRaw;
 ObservationStage stage=ObservationStage::ImmediateRestoration;
 unsigned serializedComparedFields=0,transientZeroComparedFields=0,restoredComparedFields=0;
 cc::Digest sourcePrivateRawFingerprint{},canonicalExpectedFingerprint{},restoredExpectedFingerprint{};
 bool warmupAlarm1Observed=false;cc::Digest postAlarmExpectedFingerprint{};
 // This is one financial-subset prerequisite, never a checkpoint/load grant.
 bool nativeSaveCorrespondence=false,crashRecoveryComplete=false;
 bool serverWalletValidated=false,wholeActorReady=false;
};
namespace detail {
std::uint64_t LoadEntry(hostopening::Edition)noexcept;
bool SameTicket(const creation::Record&,const creation::Record&)noexcept;
// DATA-only owner/ordering core used by the actual engine adapter. JoinWorld
// arguments are observations from its REQUIRED authenticated callback, never
// a packet parser/GML argument. The core alone authenticates nothing.
class Sequence {
public:
 explicit Sequence(hostopening::Edition)noexcept;
 Code Arm(const cc::Observation& trustedHistorical,const creation::Record& actualTicket,
     unsigned taggedSlot,std::uint64_t localLoadLease,std::string_view exactNativeBase,
     const clientcharacter::JoinWorld& authenticatedJoin)noexcept;
 Code ArmCanonical(const cc::Observation&,const clientcheckpointcanonical::Result& actualNativeExpected,
     const creation::Record&,unsigned taggedSlot,std::uint64_t localLoadLease,
     std::string_view exactNativeBase,const clientcharacter::JoinWorld&)noexcept;
 Code ArmRestored(const cc::Observation&,const clientcheckpointrestored::Result& actualNativeExpected,
     const creation::Record&,unsigned taggedSlot,std::uint64_t localLoadLease,
     std::string_view exactNativeBase,const clientcharacter::JoinWorld&)noexcept;
 Code ArmOwnerNative(const cc::Observation& resourceParent,const clientwallet::OwnerNativeSave&,
     const creation::Record&,unsigned,std::uint64_t,std::string_view,const clientcharacter::JoinWorld&)noexcept;
 Code ObserveNativeLoad(std::uint64_t lease,std::uint64_t actualEntryRva,
     std::string_view actualBase,std::int64_t actualController,std::string_view actualSlot,
     const clientcharacter::JoinWorld& authenticatedJoin)noexcept;
 Result AfterOriginalCallbacksReturned(std::uint64_t lease,std::int64_t actualController,
     std::string_view actualSlot,const clientcharacter::JoinWorld& authenticatedJoin,
     const cc::PrivateReadback& actualReadback)noexcept;
 Result ObservePostWarmup(std::uint64_t lease,std::int64_t actualController,
     std::string_view actualSlot,const clientcharacter::JoinWorld&,
     const cc::PrivateReadback& actualReadback)noexcept;
 Result RejectPostWarmup(Code)noexcept;
 bool CanObservePostWarmup()const noexcept;
 Result ObserveWalletHandoff(std::uint64_t lease,std::int64_t actualController,
     std::string_view actualSlot,const clientcharacter::JoinWorld&,
     const cc::PrivateReadback& actualReadback)noexcept;
 Result RejectWalletHandoff(Code)noexcept;
 bool CanObserveWalletHandoff()const noexcept;
 bool WantsWarmupAlarm1()const noexcept;
 Code BeforeWarmupAlarm1(std::uint64_t lease,std::uint64_t entry,std::int64_t controller,
     std::string_view slot,const clientcharacter::JoinWorld&,const cc::PrivateReadback&)noexcept;
 Code AfterWarmupAlarm1(std::uint64_t lease,std::uint64_t entry,std::int64_t controller,
     std::string_view slot,const clientcharacter::JoinWorld&)noexcept;
 void Fail(Code=Code::OriginalAborted)noexcept;
 Phase CurrentPhase()const noexcept{return phase_;}
 const Result& Evidence()const noexcept{return result_;}
 const std::optional<clientcharacter::JoinWorld>& Joined()const noexcept{return joined_;}
 bool SlotMatches(std::string_view actual)const noexcept{return historical_&&actual==slot_;}
private:
 hostopening::Edition edition_;Phase phase_=Phase::Idle;Result result_;
 std::optional<clientcharacter::JoinWorld> joined_;
 std::optional<cc::Context> historical_;cc::PrivateReadback expected_;
 std::shared_ptr<const clientcheckpointcanonical::Result> canonical_;
 std::shared_ptr<const clientcheckpointrestored::Result> restored_;
 std::shared_ptr<const clientcheckpointrestored::Result> postAlarm_;
 std::optional<clientwallet::OwnerNativeSave> ownerNative_;
 std::optional<cc::PrivateReadback> ownerPostAlarm_;
 bool alarmActive_=false,alarmAttempted_=false;
 bool postWarmupAttempted_=false;
 bool postWarmupMatched_=false,walletHandoffAttempted_=false;
 std::string slot_,base_;std::int64_t controller_=-1;
 bool CurrentJoin(const clientcharacter::JoinWorld&)noexcept;
};
}
struct Callbacks {
 // REQUIRED: fresh actual AUTHENTICATED JoinWorld from the root/transport
 // lifecycle, including its current connectionGeneration. No override value
 // or wire affinity can be supplied to the public adapter methods.
 std::function<std::optional<clientcharacter::JoinWorld>()> joinedWorld;
};
// No hooks/callback registration, loads, engine calls in construction, file
// access, .nwe waiver, wallet writes, repair, refund, grant or Ready. One object
// observes ONE load lease. Root owns the actual native path permission and
// original forwarding exactly once; returned Codes are evidence, not permits.
// Sole trusted engine thread, no helper reentry. At the immediate restoration
// seam the outer load_script/bridge lease MAY still be active: only the WHOLE
// matching mods_call_event original/callback chain must have returned. The
// helper calls fixed read-only builtins and never reexecutes a native original.
class NativeClientCheckpointLoad {
public:
 NativeClientCheckpointLoad(YYTK::YYTKInterface*,bool steam,Callbacks);
 bool BindEngineThread(DWORD)noexcept;
 // Historical must come from the actual private checkpoint Store lookup.
 // The helper validates consistency but cannot authenticate arbitrary DTOs.
 Code Arm(const cc::Observation&,const creation::Record& actualExistingTicket,
     unsigned taggedSlot,std::uint64_t localLoadLease,std::string_view exactNativeBase)noexcept;
 // Explicit opt-in: actualNativeExpected must be the direct trusted native
 // PrepareExpected result for this EXACT immutable historical observation.
 // Consistency checks do not authenticate an arbitrary peer-supplied DTO.
 Code ArmCanonical(const cc::Observation&,const clientcheckpointcanonical::Result& actualNativeExpected,
     const creation::Record& actualExistingTicket,unsigned taggedSlot,
     std::uint64_t localLoadLease,std::string_view exactNativeBase)noexcept;
 // Separate explicit native restoration recipe, preserving serialized math.
 Code ArmRestored(const cc::Observation&,const clientcheckpointrestored::Result& actualNativeExpected,
     const creation::Record& actualExistingTicket,unsigned taggedSlot,
     std::uint64_t localLoadLease,std::string_view exactNativeBase)noexcept;
 // Owner personal state comes from this exact local native file, not from the
 // resource ancestor's old finances. Immediate restoration is observed, then
 // warmup/handoff stability and host-owned scarcity are checked separately.
 Code ArmOwnerNative(const cc::Observation& resourceParent,const clientwallet::OwnerNativeSave&,
     const creation::Record&,unsigned,std::uint64_t,std::string_view)noexcept;
 // Root invokes INSIDE its already-pinned actual loadgame guard for the exact
 // permitted load. The controller is read/verified now, never from history.
 Code ObserveNativeLoad(std::uint64_t lease,std::uint64_t actualEntryRva,
     std::string_view actualBase,std::int64_t actualCurrentController)noexcept;
 // Root calls ONLY AFTER the WHOLE original after_save_load callback chain
 // returned normally, for this consumed load. Outer load_script may remain
 // on the stack: read immediately before that original continues/warm-up.
 // Never call from a ready-global/boolean/network poll. Native loadgame's
 // async return is insufficient. Do not wait for warm-up/day replay first:
 // this method proves the exact immediate restored financial observation.
 Result AfterOriginalAfterSaveLoadReturned(std::uint64_t lease,
     std::int64_t actualCurrentController)noexcept;
 // Root invokes ONCE at its trusted post-warmup seam, outside original load
 // and callbacks. Requires prior immediate canonical match, same lease/current
 // real controller/slot/authenticated connection. Does not load, normalize,
 // repair or grant. Original immediate Evidence remains historical/separate.
 Result ObservePostWarmup(std::uint64_t lease,std::int64_t actualCurrentController)noexcept;
 // Root invokes ONCE synchronously after its fresh host reconciliation, RIGHT
 // BEFORE ResumeProof/BeginEpoch. Requires actual successful post-warmup on
 // this same helper; rechecks current owner/controller/slot/lease and canonical
 //19+2 DATA. Any original abort or failed warm-up forbids handoff. The returned
 // fresh observation is distinct; immediate Evidence remains historical.
 Result ObserveWalletHandoff(std::uint64_t lease,std::int64_t actualCurrentController)noexcept;
 // After the original pretrade load and its successful handoff, the owning
 // recovery coordinator may compare a newly completed ORIGINAL native save
 // with live private data. This is raw post-repair save readback, not another
 // load, a claim that the new save was loaded, or a financial-write permission.
 Result ObserveRepairedSave(std::uint64_t lease,const cc::Observation& actualSaved)noexcept;
 // Optional explicit recipe: pair around the WHOLE actual control.Alarm1,
 // after immediate restoration matched and before post-warmup. Never call
 // After on unwind. Root forwards the original exactly once independently.
 bool WantsWarmupAlarm1()const noexcept;
 bool BeforeWarmupAlarm1(std::uint64_t lease,YYTK::CInstance* actualSelf,YYTK::CCode* actualCode)noexcept;
 bool AfterWarmupAlarm1(std::uint64_t lease,YYTK::CInstance* actualSelf,YYTK::CCode* actualCode)noexcept;
 void OriginalAborted()noexcept;
 Phase CurrentPhase()const noexcept;
 Result Evidence()const noexcept;
private:
 YYTK::YYTKInterface* engine_;Callbacks callbacks_;DWORD thread_=0;bool running_=false;
 detail::Sequence sequence_;
 bool steam_=false;YYTK::CInstance* alarmSelf_=nullptr;YYTK::CCode* alarmCode_=nullptr;
 bool walletHandoffMatched_=false;
 bool Thread()const noexcept;
};
const char* Name(Code)noexcept;
}
