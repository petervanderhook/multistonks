#pragma once
#include "host-opening-store.hpp"
#include "native-save-witness.hpp"
#include "native-world-witness.hpp"
#include "native-world-observation.hpp"
#include "../title-menu/creation-store.hpp"
#include "native-client-checkpoint.hpp"
#include "native-host-checkpoint.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace stonks::hostopening {
class NativeHostOpening;
// Stable creation custody, supplied by the trusted retained-actor owner. This
// is neither a creation ticket nor permission to publish/spend actor state.
struct GenerationIdentity {
    Key world{},player{};
    std::uint64_t incarnation=0,creationEpoch=0;
    bool operator==(const GenerationIdentity&)const=default;
};
namespace detail {
// Same append-only replay fence is used independently by opening and save
// owners. Native identities are verified by those owners before reservation.
class CreationCustody {
    struct Entry {GenerationIdentity key;std::uintptr_t controller=0,global=0;
        std::int64_t id=-1;bool closed=false,completed=false;};
    std::vector<Entry> entries_;std::optional<std::size_t> active_;
public:
    static bool Valid(const GenerationIdentity& key)noexcept{
        const auto nonzero=[](const Key& value){for(auto b:value)if(b)return true;return false;};
        return nonzero(key.world)&&nonzero(key.player)&&key.incarnation&&key.incarnation<=MaxExactId
            &&key.creationEpoch&&key.creationEpoch<=MaxExactId;
    }
    bool Reserve(const GenerationIdentity& key,std::uintptr_t controller,std::uintptr_t global,std::int64_t id){
        if(active_||entries_.size()>=128||!Valid(key)||!controller||!global||id<100000||id>INT32_MAX)return false;
        for(const auto& old:entries_)if(old.key==key||old.id==id||old.global==global)return false;
        entries_.push_back({key,controller,global,id,false,false});active_=entries_.size()-1;return true;
    }
    bool Close(const GenerationIdentity& key,bool completed)noexcept{
        if(!active_||entries_[*active_].key!=key)return false;
        auto& row=entries_[*active_];row.closed=true;row.completed=completed;active_.reset();return true;
    }
    bool Empty()const noexcept{return entries_.empty();}
    bool Active()const noexcept{return active_.has_value();}
    bool Contains(const GenerationIdentity& key)const noexcept{
        for(const auto& row:entries_)if(row.key==key)return true;return false;
    }
    bool MatchesCompleted(const GenerationIdentity& key,std::uintptr_t controller,std::uintptr_t global,std::int64_t id)const noexcept{
        for(const auto& row:entries_)if(row.key==key)return row.closed&&row.completed
            &&row.controller==controller&&row.global==global&&row.id==id;
        return false;
    }
};
}
}

namespace stonks::saveevidence {

// A disposable constructor/finalization observation, not a save submission or
// checkpoint. Only the existing native opening owner may enter this scope.
struct DisposableSaveIntent {
    std::string slot,prefix;
    int optionKind=-1;
};
struct DisposableSaveResult {
    const char* stage="not_entered";
    unsigned calls=0;
    bool entered=false,closed=false,rejected=false;
    std::optional<DisposableSaveIntent> intent;
    std::optional<hostopening::GenerationIdentity> creationIdentity;
    bool nativeSaveExecuted=false,persistenceProven=false,spendable=false;
};
// A bounded continuation event observation. A save boundary throws before its
// original; this never reports successful cancellation, serialization or save.
struct RetainedExecutionResult {
    const char* stage="not_entered";
    bool entered=false,closed=false,rejected=false,attemptedSaveBoundary=false;
    unsigned saveBoundaries=0;int firstSaveScript=-1;
    bool nativeSaveExecuted=false,persistenceProven=false,wholeActorReady=false,spendable=false;
};
enum class Stage { Disabled,NeedsEarlyLaunch,GuardRejected,InstalledAwaitingEngine,
    EngineAttached,Armed,OpeningSealed,Observing,FileGenerationMatched,Unavailable,Invalidated };
struct Status {
    Stage stage=Stage::Disabled;
    bool processLifetimeHooks=false,openingSealed=false,fileGenerationMatched=false;
    bool originalAborted=false;
    // This component never provides checkpoint, actor, Ready or publication.
    bool checkpointProven=false;
    checkpoint::Facts boundaries;
    savewitness::Code writeCode=savewitness::Code::Pending;
    std::uint64_t matchedIndexJob=0,expectedBytes=0;
    bool worldEnabled=false,worldRowCaptured=false,worldCommittedRowObserved=false,worldFileSetMatched=false;
    savewitness::Code worldCode=savewitness::Code::Pending;
    unsigned worldMembers=0;
    std::uint64_t worldMainBytes=0,worldSettingsBytes=0,worldIndexBytes=0;
};
namespace detail {
// Reference-returning originals only. The failure callback observes ORIGINAL
// unwind; normal-post runs only after original normal return, exactly once.
template<class Original,class NormalPost,class Aborted>
auto ForwardOriginal(Original&& original,NormalPost&& normalPost,Aborted&& aborted)->decltype(original()){
    auto invoke=[&]()->decltype(original()){
        try{return original();}catch(...){aborted();throw;}
    };
    auto& result=invoke();normalPost(result);return result;
}
}
// Explicit opt-in. Install ONLY from the loader's actual ModulePreinitialize
// callback, with exact edition build already verified, before game entrypoint.
// Requires ElIsProcessSuspended success/true; there is NO runtime fallback.
// No YYTK, native-script or crypto calls occur in Install. Installed hooks and
// forwarding state are PROCESS-LIFETIME, even after partial install failure.
// Root must veto ModuleUnload whenever CanShutdown()==false and require restart.
// Exact Aurie2.0.2 ignores ModuleUnload's return. Lifetime is instead enforced
// with protected initial-owner hooks, process-only DLL pins and a narrow pinned
// MdUnmapImage guard for this module and its actual YYTK dependency only.
// Root MUST return successful init status after ANY partial hook attempt so the
// loader's failure-purge path cannot discard its forward-only integration state.
// Remains opt-in prototype: root review/live normal-exit test precede enabling.
class NativeSaveEvidence {
public:
    NativeSaveEvidence(Aurie::AurieModule*,hostopening::Edition);
    ~NativeSaveEvidence();
    NativeSaveEvidence(const NativeSaveEvidence&)=delete;
    NativeSaveEvidence& operator=(const NativeSaveEvidence&)=delete;
    // Root reads separate LOCAL native-world-evidence.enabled before entrypoint.
    // False leaves the original eight-hook index-only installation unchanged.
    bool Install(bool explicitOptIn,bool exactEditionBuildVerified,bool explicitWorldOptIn=false);
    // Call later, from trusted engine Tick/Initialize. Resolves exact script
    // metadata against already pinned entries; no script is executed here.
    bool AttachEngine(YYTK::YYTKInterface*,std::uint32_t engineThread);
    // Trusted engine-thread host lifecycle only. During a retired-world Step,
    // its reader returns the actual temporarily masked native loss cell.
    // The ordinary save sees loss=1 throughout serialization/observation;
    // the exact prior typed value is restored on normal or exceptional return.
    // No wire/Meow reader, arbitrary setter or native save replay is exposed.
    bool BindRetiredHostSaveFlagReader(std::function<YYTK::RValue*()>);
    std::uint64_t RetiredHostSaveFlagScopes()const noexcept;
    // Compose immediately AFTER NativeHostOpening::BeforeGostart prepared the
    // actual epoch/selection provenance, BEFORE forwarding original gostart.
    bool Arm(const hostopening::Provenance&,const creation::Record&,
        const std::filesystem::path& trustedNativeProfileGameRoot);
    void BeforeGostart()noexcept;
    void AfterGostart()noexcept; // only after WHOLE original normal return
    // Compose after actual AfterMods persisted its immutable HOP1 receipt, at
    // the already verified after-creation return site, before native save.
    bool SealOpening(const hostopening::Record&,std::uint64_t afterCreationReturnRva)noexcept;
    // Root composes actual pinned outer event boundaries (no duplicate hooks).
    // Every original executes exactly once; post methods require normal return.
    bool BeforeCursorOther72(YYTK::CInstance* actualCursor,std::uint64_t entryRva)noexcept;
    void AfterCursorOther72()noexcept;
    bool BeforeControlAlarm1(YYTK::CInstance* actualControl,std::uint64_t entryRva)noexcept;
    void AfterControlAlarm1()noexcept;
    // Failure ONLY. Root calls on exceptional original Gostart/Other72/Alarm1
    // exit, then rethrows unchanged. No success post or incomplete-lease release.
    void OriginalAborted()noexcept;
    void Tick()noexcept; // engine thread, outside ALL original native scopes
    void Invalidate()noexcept;
    Status Evidence()const noexcept;
    // Value-only, engine thread outside ALL hooks/original leases, after actual
    // matched WORLD evidence. No engine calls, native I/O, HOP payload or grant.
    std::optional<WorldObservation> WorldObservationForPersistence()const noexcept;
    // Separate trusted ordinary-client-save lease using the SAME cold hooks.
    // Provider must return the actual wallet getter, never wire/local JSON.
    // No save is invoked, no Gostart/HOP is fabricated, and no creation gate is
    // relaxed. Root must keep new trade reservations interlocked until settled.
    using ClientCheckpointProvider=std::function<std::optional<clientwallet::CompletedFrontier>()>;
    using HostCheckpointProvider=std::function<std::optional<hostcheckpoint::Source>()>;
    using HostCheckpointCut=std::function<bool(const hostcheckpoint::Source&,const savewitness::Ticket&)>;
    // Only the owning runner can accept the pinned newday autosave.
    // The callback must queue it before returning true. No engine pointers
    // may be retained across this call.
    using QueueMonthlySave=std::function<bool(YYTK::CInstance*,YYTK::CInstance*,int,YYTK::RValue**)>;
    bool BindHostCheckpointProvider(HostCheckpointProvider,const std::filesystem::path& trustedNativeProfileGameRoot,HostCheckpointCut = {},QueueMonthlySave = {});
    std::optional<clientcheckpoint::Facts> HostCheckpointEvidence()const noexcept;
    bool HostCheckpointBusy()const noexcept;
    std::optional<hostcheckpoint::Observation> HostCheckpointObservationForPersistence()const noexcept;
    // automaticOrdinarySaves arms only at the actual cold-hook savegame entry,
    // before its original runs. It observes repeated saves without a new trade
    // and does not hold trading while waiting for a future user save.
    bool BindClientCheckpointProvider(ClientCheckpointProvider,const std::filesystem::path& trustedNativeProfileGameRoot,bool automaticOrdinarySaves=false,QueueMonthlySave = {});
    bool ArmClientCheckpoint(); // outer engine boundary, actual native save later
    const char* ClientCheckpointPreparationStage()const noexcept;
    // True immediately after Arm, including BEFORE native save entry, and
    // throughout all async/file checks. An unfinished native scope stays busy;
    // terminal verification failure after native return releases runtime work
    // without publishing an observation or authorizing recovery from that file.
    bool ClientCheckpointBusy()const noexcept;
    // Identity of the actually armed save, not proof of its completion.
    std::optional<savewitness::Ticket> ClientCheckpointTicket()const noexcept;
    const char* ClientCheckpointFailureStage()const noexcept;
    clientcheckpoint::Facts ClientCheckpointEvidence()const noexcept;
    std::optional<clientcheckpoint::Observation> ClientCheckpointObservationForPersistence()const noexcept;
    bool CanShutdown()const noexcept;
    bool HasLifetimeHooks()const noexcept; // immutable after pre-entrypoint install
    bool Shutdown()noexcept; // never disables/removes installed hooks
#if defined(STONKS_NATIVE_SAVE_EVIDENCE_CHECK)
    static bool CheckOriginalAbortForTest()noexcept;
    static bool CheckRetainedSaveBoundaryForTest()noexcept;
    static bool CheckRetiredSaveFlagScopeForTest()noexcept;
#endif
private:
    friend class hostopening::NativeHostOpening;
    // Fixed local diagnostic only. These reuse Script<0>; no additional hook,
    // synthetic creation ticket, ordinary save cancellation or writer change.
    DisposableSaveResult BeginDisposableOpeningSave(YYTK::CInstance*,YYTK::YYObjectBase*,std::int64_t,
        const hostopening::GenerationIdentity* retainedCreation=nullptr,bool deferredConstruction=false)noexcept;
    DisposableSaveResult EndDisposableOpeningSave()noexcept;
    bool BeginRetainedExecution(YYTK::CInstance*,YYTK::YYObjectBase*,std::int64_t,
        const hostopening::GenerationIdentity&)noexcept;
    RetainedExecutionResult EndRetainedExecution()noexcept;
    bool RegisterRetainedConstruction(YYTK::CInstance*,YYTK::YYObjectBase*,std::int64_t,
        const hostopening::GenerationIdentity&)noexcept;
    bool BeginRetainedConstructionExecution(YYTK::CInstance*,YYTK::YYObjectBase*,std::int64_t,
        const hostopening::GenerationIdentity&)noexcept;
    bool BeginRetainedExecutionScope(YYTK::CInstance*,YYTK::YYObjectBase*,std::int64_t,
        const hostopening::GenerationIdentity&,bool construction)noexcept;
    struct Impl;std::unique_ptr<Impl> impl_;
};
const char* StageName(Stage)noexcept;
namespace detail {
using UnmapOriginal=Aurie::AurieStatus(*)(Aurie::AurieModule*);
// Pure routing seam used by the real pinned loader hook and standalone checks.
// original must be valid. All unprotected requests (including null) forward once.
Aurie::AurieStatus RouteUnmap(Aurie::AurieModule* target,Aurie::AurieModule* self,
    Aurie::AurieModule* dependency,UnmapOriginal original);
}
}
