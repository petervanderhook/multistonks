#pragma once
#include "host-opening-store.hpp"
#include "native-save-evidence.hpp"
#include "character-selection.hpp"
#include "../title-menu/creation-store.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
#include <filesystem>
#include <functional>
#include <memory>

namespace stonks::saveevidence {class NativeSaveEvidence;}
namespace stonks::hostopening {
enum class RetainedOpeningCase {DriverDebtor,NativeNoPerks};
struct RetainedOpeningSpec {
    GenerationIdentity identity;
    RetainedOpeningCase declaredCase=RetainedOpeningCase::DriverDebtor;
    characterselection::Selection selection;
    bool deferUntilWarmup=false;
};
using RetainedExecutionResult=saveevidence::RetainedExecutionResult;
struct DisposableGostartResult {
    const char* stage="not_entered";
    unsigned originalCalls=0;
    unsigned selectedPerks=0;
    int registryIndex=-1,registryValueKind=-1;
    unsigned countedDefinitions=0;
    std::string registryPerkId="none"; // known native ID, or fixed "unknown"
    unsigned nativeUnlockPredicates=0;
    bool driverUnlockMatched=false;
    bool numericComparison=false;
    double observedNumber=0,expectedNumber=0;
    bool nativeUiSetupApplied=false;
    bool retainedCustodyReserved=false,retainedCustodyCompleted=false;
    std::optional<GenerationIdentity> creationIdentity;
    bool originalReturned=false,saveDeferred=false,scopeClosed=false;
    bool selectionMatched=false,nameBirthdayMatched=false,driverCarMatched=false,debtorLoanMatched=false;
    double cashBefore=0,cashAfter=0,debtAfter=0,moneyPlus=0,moneyDebt=0;
    saveevidence::DisposableSaveResult save;
    bool wholeActorReady=false,spendable=false,worldContinuation=false;
};
// Trusted engine-thread RAW host capture. Arm only with the creation binding's
// durable CharacterSelecting ticket. This reader covers an explicit PARTIAL
// field allowlist, not the complete native actor or a recoverable checkpoint.
// It retains structured trait/asset data after creation callbacks and before
// native save submission. Originals execute exactly once except an explicitly
// failed ClientLocal continuation rejected by the trusted optional gate.
// A later Tick prepares durable asset identities from that committed receipt,
// outside the native creation stack. Both receipts remain explicitly PARTIAL.
// No guest mint, ledger initialization, Ready or publication follows.
class NativeHostOpening {
public:
    using Log=std::function<void(const std::string&)>;
    NativeHostOpening(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,
        const std::filesystem::path& privateRoot,Log={});
    ~NativeHostOpening(); // checked Shutdown must precede destruction
    bool Arm(const creation::Record&);
    // Native supervisor only: exact current ticket, capture hooks installed,
    // no active original/observer and no prior failure or invalidation.
    bool ReadyForFinalization(const creation::Record&)const noexcept;
    // Optional local diagnostics, configured before Arm. Never changes actor
    // readiness or the original native creation/save flow.
    bool BindSaveEvidence(saveevidence::NativeSaveEvidence*,const std::filesystem::path& nativeProfileRoot);
    // Cold engine-thread install of the EXISTING gostart detour for local
    // creation safety, independently of host capture Arm. Root supplies only
    // binding.AllowGostart (false exclusively owned ClientLocal Failed).
    // Required before a cash-grant client flow; no peer/GML setter. Reset
    // preserves this gate/hooks; Shutdown removes them normally.
    bool BindContinuationGate(DWORD engineThread,std::function<bool()> allow);
    // Trusted cold engine-thread observation only. Uses the same owned Mods
    // detour; exact native after_save_load emitters, original normal return,
    // and unchanged sole native controller emitter plus separately resolved
    // sole cursor are required. Accepts only the exact native with(o_control)
    // emitter; the no-controller fallback cannot witness restored finance.
    // Callback receives that actual CONTROLLER. No ready polling,
    // load permission, replay or recovery grant. Reset preserves the callback.
    // Optional trusted provider returns the actual cursor Self retained by the
    // root's current exact whole-Other72 load scope. Supplied null fails closed;
    // absent provider uses SDK lookup. Native ID/type/existence and both actual
    // pointers must match before/post original, including during room changes.
    bool BindAfterSaveLoadObserver(DWORD engineThread,
        std::function<void(YYTK::CInstance* actualController,std::uint64_t exactReturnRva)>,
        std::function<YYTK::CInstance*()> currentLoadCursor={});
    bool AllowsGostart()const noexcept;
    // Existing hook-owner custody only: a fixed original Gostart invocation on
    // the actual fresh controller while its genuine owned Global is bound.
    // The same save owner records the exact final save call as a typed intent;
    // no native save runs, no capture is armed, and this process must be disposed.
    // scopeClosed refers only to these two diagnostic owner leases; the caller
    // still owns aliases, RNG, activation and whole-process event quarantine.
    DisposableGostartResult RunDisposableGostart(YYTK::CInstance* actualFreshController,
        YYTK::YYObjectBase* expectedOwnedGlobal,std::int64_t observedControllerId)noexcept;
    // Separate opted-in retained diagnostic. Each stable creation key and
    // genuine controller/Global may be finalized once; failures consume the
    // key. It does not loosen canonical character-selection or actor readiness.
    DisposableGostartResult RunRetainedGostart(YYTK::CInstance* actualFreshController,
        YYTK::YYObjectBase* expectedOwnedGlobal,std::int64_t observedControllerId,
        const RetainedOpeningSpec&)noexcept;
    // Guard one actual retained event, after activation/aliases are selected.
    // End on both normal and exceptional exits, before restoring that scope.
    // Any native save entry throws before its original and makes End reject.
    bool BeginRetainedExecution(YYTK::CInstance*,YYTK::YYObjectBase*,std::int64_t,
        const GenerationIdentity&)noexcept;
    bool RegisterRetainedConstruction(YYTK::CInstance*,YYTK::YYObjectBase*,std::int64_t,
        const GenerationIdentity&)noexcept;
    bool BeginRetainedConstructionExecution(YYTK::CInstance*,YYTK::YYObjectBase*,std::int64_t,
        const GenerationIdentity&)noexcept;
    RetainedExecutionResult EndRetainedExecution()noexcept;
    // Root uses this exact engine-thread phase for nested observer quarantine.
    bool DisposableProgramActive()const noexcept;
    void Tick(); // trusted engine thread; no world/save mutation
    void Invalidate()noexcept;
    // Engine-thread epoch reset, only outside native script leases. Allocates
    // replacement configuration before unhooking; failure preserves old state.
    bool Reset();
    bool CanShutdown()const noexcept;
    bool Shutdown();
    const char* Stage()const noexcept;
    void BeforeGostart();
    void AfterGostart(bool originalReturned=true)noexcept;
    bool BeforeMods(YYTK::CInstance*,int,YYTK::RValue**,void* caller);
    void AfterMods(YYTK::CInstance*,bool matchingBoundary,bool originalReturned=true)noexcept;
private:
    bool BeginRetainedExecutionScope(YYTK::CInstance*,YYTK::YYObjectBase*,std::int64_t,
        const GenerationIdentity&,bool construction)noexcept;
    DisposableGostartResult RunFixedGostart(YYTK::CInstance*,YYTK::YYObjectBase*,std::int64_t,
        const RetainedOpeningSpec*)noexcept;
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
