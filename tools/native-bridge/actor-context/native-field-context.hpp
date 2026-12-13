#pragma once
#include "../actor-retirement/native-retirement.hpp"
#include "native-cold-object-census.hpp"
#include "native-cold-static-stats.hpp"
#include <functional>
#include <memory>
#include <span>
namespace stonks::hostopening {class NativeHostOpening;struct RetainedOpeningSpec;}
namespace stonks::clockrate {class NativeClockRate;}
#include <string>

namespace stonks::actorcontext::fieldcontext {
using EngineCodeEvent=FunctionWrapper<bool(YYTK::CInstance*,YYTK::CInstance*,YYTK::CCode*,YYTK::RValue*,int)>;
// Each family is a fixed source-enrolled closure with fixed invocation arguments.
// This is not a native routine/whole-day dispatch API.
enum class Family {AverageRead,ShortCostsReset,DebtDisplay};
enum class Routing {OwnedCells,OwnedRegistry,OwnedRegistryAtTitle};
enum class Field {
 CompanyExpense,BoughtCount,ShortCosts,ShortQuantity,
 Debt,Loans,SelfDebt,SelfDue,SelfDebtFlag
};
enum class Code {Disabled,Pending,Completed,WrongThread,WrongBuild,Conflict,
 Unsupported,Reentrant,ScopeFault,NativeCallFailed,BindingChanged,PrivateChanged};
struct CellBinding {
 Field field;
 // Caller-owned actual RValue storage, stable for this entire synchronous call.
 // Broker neither constructs nor frees its payload/resource handles. Native code
 // may write enrolled destinations / owned array COW state. No borrowed cells,
 // shared backing arrays, or handles whose lifetime is shorter than Invoke.
 YYTK::RValue* ownedCell=nullptr;
};
struct Result {
 Code code=Code::Disabled;const char* stage="disabled";
 unsigned originalCalls=0,getCalls=0,getLCalls=0,findCalls=0;
 unsigned redirectedFieldMask=0;
 bool scopeClosed=false,currentBindingUnchanged=false,realFieldsUnchanged=false;
 bool ownedRegistryChecked=false,ownedRegistryUsed=false;
 int registryExpectedSlot=-1,registryActualSlot=-1;
 bool enrolledFieldContextOnly=true,fullAliasIsolation=false,
      wholeActorReady=false,worldContinuation=false;
};
struct Callbacks {
 std::function<bool()> nativeBuildApproved;
 // Trusted readiness for Average/Short families (host OR native local client).
 // Missing rejects these families; it is never a whole actor/day permission.
 std::function<bool()> nativeCharacterReady;
 // Debt's current migration preflight uses the proved saved-host source.
 // Generic CellBinding has no host-only authority. No packet/GML identity.
 // Absent during cold Install; exact binding before/after Debt invocation.
 std::function<std::optional<retirement::Binding>()> currentSavedHost;
 // Missing/true rejects before patching. Root must reject all legacy average,
 // short-costs and Self probe flags; actual conflicting hook names are checked.
 std::function<bool()> conflictingProbeConfigured;
};
struct RngProbeResult {
 Code code=Code::Disabled;const char* stage="disabled";
 unsigned nativeDrawCalls=0;
 bool independentStreams=false,earlyExitRestored=false,worldRestored=false,
      coefficientUnchanged=false,scopeClosed=false;
};
struct GlobalBindingProbeResult {
 Code code=Code::Disabled;const char* stage="disabled";
 bool nativeGlobalAllocated=false,managedRootsAttached=false,
      scopeAliasMatched=false,dynamicReadsMatched=false,dynamicWritesMatched=false,
      averageMatched=false,earlyExitRestored=false,aliasesRestored=false,
      realFieldsUnchanged=false,rngUnchanged=false,scopeClosed=false;
 // A fixed capability gate, not a whole-program invocation or a character.
 bool wholeActorReady=false,worldContinuation=false;
};
struct FullCreateProbeResult {
 Code code=Code::Disabled;const char* stage="disabled";
 unsigned copiedFields=0,borrowedArrays=0,borrowedObjects=0,postFields=0,runtimeBootstrapFields=0;
 unsigned ownedArrays=0,arrayAliases=0,ownedDsLists=0,ownedDsMaps=0,dsAliases=0,
          candidateResourceRoots=0,unresolvedResourceRoots=0,borrowedNestedObjects=0;
 bool coldCopiesDisjoint=false,coldCopiesMatched=false,coldSourcesUnchanged=false,
      coldResourceLifetimeClosed=false;
 bool sourcePostflightAttempted=false,coldSourcesChanged=false,
      coldSourcesReadFailed=false,censusCompleted=false;
 // Data verification covers direct cold ARRAY graphs and the explicitly
 // enrolled DS roots; opaque OBJECT interiors and unresolved roots are excluded.
 unsigned unresolvedResourceMask=0,inactiveDsRoots=0;
 coldobjects::Summary coldObjectsBefore,coldObjectsAfter;
 bool staticIndexCachePointerChanged=false;
 coldstatics::Stats staticContext;
 bool staticContextPrepared=false,staticContextExecuted=false,staticSourcesVerified=false;
 std::string staticContextFailureStage;
 const char* openingStage="not_requested";
 int registryIndex=-1,registryValueKind=-1;unsigned countedDefinitions=0;
 std::string registryPerkId="none";
 bool numericComparison=false,driverUnlockMatched=false;
 double observedNumber=0,expectedNumber=0;
 unsigned nativeUnlockPredicates=0;
 unsigned openingOriginalCalls=0,openingSaveCalls=0,selectedPerks=0;
 bool openingRequested=false,openingReturned=false,openingSaveDeferred=false,openingScopeClosed=false,
      selectionMatched=false,nameBirthdayMatched=false,driverCarMatched=false,debtorLoanMatched=false;
 bool openingDeferred=false;
 double cashBefore=0,cashAfter=0,debtAfter=0,moneyPlus=0,moneyDebt=0;
 std::string fieldName;int nativeKind=-1,sourceCellKind=-1;unsigned fieldIndex=0;
 std::int64_t createdId=-1;
 bool spawnAttempted=false,spawnReturned=false,
      originalInvocationAttempted=false,originalInvocationReturned=false,
      aliasesRestored=false,rngRestored=false,coefficientRestored=false,
      controllersRestored=false,removed=false,scopeClosed=false;
 // Single owned graph/static context, with unresolved resource roots explicitly
 // reported. Disposable only; no complete ownership, save, or financial claim.
 bool shallowBorrowedSeed=false,wholeActorReady=false,worldContinuation=false;
 bool retained=false;
};
struct RetainedSwitchResult {
 Code code=Code::Disabled;const char* stage="not_entered";
 unsigned actors=0,visits=0;bool aliasesRestored=false,rngRestored=false;
 bool characterFieldsMatched=false,distinctGlobals=false;
 // Targeted retained diagnostic timings only; no general engine logger.
 double visitMs=0,rootsMs=0,bodyMs=0,readCheckMs=0,writeCheckMs=0;
 std::uint64_t readChecks=0,writeChecks=0;unsigned rootPublications=0;
 // A retained title diagnostic, not a playable financial/day checkpoint.
 bool wholeActorReady=false,worldContinuation=false;
};
struct RetainedAdvanceResult {
 Code code=Code::Disabled;const char* stage="not_entered";std::string failure;
 unsigned steps=0,alarms=0,cursorSteps=0;
 double onlyload=0,timer=0,date=0,initialDate=0,readyDate=0,startgame2=0,newday=0,startmode=0,cash=0,debt=0;
 unsigned warmupSteps=0;
 bool originalReturned=false,scopeClosed=false,warmupObserved=false,dateAdvanced=false,marketChanged=false,saveBoundary=false;
 bool selectionObserved=false,finalized=false;unsigned finalizers=0;
 double finalCashBefore=0,finalCashAfter=0,finalDebtAfter=0;unsigned selectedPerks=0;
 unsigned actor=0,boundCompanies=0;bool sharedBound=false,hostUnchanged=false;
 double boundDate=0;
 bool loanDateMatched=false;double loanIssuedDay=0,loanAccrualDay=0;
 bool birthClockBound=false,guestViewObserved=false;unsigned guestViewSteps=0;
 bool loanDayApplied=false,loanDayDuplicate=false;unsigned loanDayCalls=0;
 double loanDebtBefore=0,loanDebtAfter=0,loanInterestBefore=0,loanInterestAfter=0;
 // Trusted-client disposable experiment only. The shared bundle is partial;
 // these flags never grant production settlement/network/save readiness.
 bool clientDayRan=false,clientDayReconciled=false,clientDayReplay=false,clientPrivatePreserved=false;
 unsigned clientCompanyDifferences=0,clientOpeningDifferences=0;
 double clientCashBefore=0,clientDebtBefore=0;
 bool wholeActorReady=false,worldContinuation=false;
};

// Default OFF. One process-lifetime owner of the
// existing shared Get/GetL/directFind IMPLEMENTATION entries. No vtable changes.
// Any partial patch attempt must veto DLL unload; no hot removal or replacement.
// No native RValues are created during construction or off-thread destruction.
class NativeFieldContext {
public:
 NativeFieldContext(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,
                    Callbacks,bool explicitOptIn=false);
 ~NativeFieldContext();
 bool BindEngineThread(DWORD)noexcept;
 bool Install()noexcept;
 // actualObservedController comes from root's synchronous exact native control
 // event, never retained. All actual native identities/type/vtable/date are
 // validated; no SDK room-list lookup or fake Self. Unrelated engine lookup
 // calls forward original once. An unexpected enrolled caller/route faults the
 // invocation; it does not grant any unknown day/body field-routing permission.
 //
 // AverageRead: CompanyExpense + BoughtCount numeric ARRAY30, fixed slot REAL0.
 // ShortCostsReset: ShortCosts + ShortQuantity REAL ARRAY30, fixed slot REAL0.
 // DebtDisplay: Debt REALfinite >=0 + Loans empty ARRAY + Self REAL/Undefined cells;
 // original debt/display closure only. Real date stays canonical.
 // Exact required fields only; duplicate cells/field IDs or real cell/backing
 // aliases reject before invoking original. Output must be caller-owned, also
 // outside all mapped cells. Result is historical scope evidence, never Ready.
 // OwnedRegistry is an explicit AverageRead-only architecture experiment:
 // the engine creates a genuine struct, its own member IDs/Get/GetL/Find are
 // checked, and enrolled global lookups execute against that object. No
 // Global pointer swap, controller creation or whole-program permission.
 // OwnedRegistryAtTitle admits the SAME fixed read-only function only while
 // no controller/character exists, with an actual observed o_pc_menu owner.
 // It verifies absence/parity rather than inventing active actor/date state.
 Result Invoke(Family,YYTK::CInstance* actualObservedController,
               std::span<const CellBinding>,YYTK::RValue& output,
               Routing=Routing::OwnedCells)noexcept;
 // Default-off architecture gate. No callbacks, packets, caller-supplied RNG
 // bytes, or whole actor execution. Fixed original draws only at unused title;
 // the genuine world RNG is restored before any subsequent engine operation.
 RngProbeResult ProbeRngAtTitle(YYTK::CInstance* actualObservedTitle)noexcept;
 // Requires the root's two genuine, constructor-suppressed disposable controls,
 // both still active. Fixed numeric queries only; never executes Create/Gostart.
 // Native allocator and BOTH Global aliases are independently source-pinned.
 GlobalBindingProbeResult ProbeGlobalBindingAtTitle(YYTK::CInstance* actualObservedTitle,
               std::span<YYTK::CInstance* const,2> actualOwnedControllers)noexcept;
 // Separate disposable-process diagnostic. Root must first observe normal
 // native menu-rule derivation, prove an isolated fresh profile, and arrange
 // exactly one original natural Create event for this source-pinned code.
 // Every nested event bypasses root observers; all later events are frozen
 // until this exact test process is closed. The fixed numeric gate is unchanged.
 // Roots are genuine constructor-suppressed controls from that preceding gate.
 // Recreates a genuine Global and one cloned graph/static namespace,
 // selects the native empty-string load branch, and spawns through the actual
 // builtin/event dispatcher. This never invokes an arbitrary supplied callback.
 FullCreateProbeResult ProbeCreateAtTitle(YYTK::CInstance* actualObservedTitle,
               std::span<YYTK::CInstance* const,2> actualOwnedControllers,
               YYTK::CCode* actualObservedCreateCode,
               hostopening::NativeHostOpening* fixedDisposableOpening=nullptr,
               const hostopening::RetainedOpeningSpec* retainedOpening=nullptr)noexcept;
 // Fixed read-only alternation over two already sealed native characters.
 // Runs on separate genuine engine frames, outside their creation stack.
 RetainedSwitchResult ObserveRetainedAtTitle(YYTK::CInstance* actualObservedTitle)noexcept;
 // Separate continuation diagnostic: sole genuine A controller, natural
 // Step/Alarm startup, plus the sole observed world cursor's input event.
 // Every event runs inside A's sealed namespace; no readiness flags are set.
 bool BeginRetainedContinuation()noexcept;
 std::int64_t RetainedWorldController()const noexcept;
 std::int64_t RetainedWorldCursor()const noexcept;
 RetainedAdvanceResult ContinueRetainedEvent(EngineCodeEvent&,clockrate::NativeClockRate*)noexcept;
 RetainedAdvanceResult FinalizeRetainedSelection()noexcept;
 // Further default-off, isolated diagnostic only. Capture A after a real day,
 // warm B through genuine selection events, then bind detached shared DATA
 // before B's finalizer. This grants no authenticated session or actor Ready.
 RetainedAdvanceResult BeginRetainedGuestWarmup()noexcept;
 RetainedAdvanceResult BindRetainedSelectionWorld()noexcept;
 RetainedAdvanceResult VerifyRetainedWorldBinding()noexcept;
 // MP birth imports an actually observed completed host clock phase. It does
 // not execute a private day, consume first-turn notifications or grant Ready.
 RetainedAdvanceResult BeginRetainedGuestView()noexcept;
 bool RetainedGuestViewActive()const noexcept;
 RetainedAdvanceResult VerifyRetainedGuestView()noexcept;
 // Advance the actual host to its next ordinary day, then apply a separately
 // qualified private financial family. Never authorizes guest Other10/Ready.
 RetainedAdvanceResult BeginRetainedNextHostDay(bool trustedClientExperiment=false)noexcept;
 RetainedAdvanceResult ApplyRetainedLoanDay()noexcept;
 RetainedAdvanceResult BeginRetainedClientDay()noexcept;
 RetainedAdvanceResult FinishRetainedClientDay()noexcept;
 bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
