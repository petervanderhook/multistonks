#pragma once
#include "host-opening.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace stonks::checkpoint {
using Key=hostopening::Key;
struct Context {
    Key world{},session{},host{};
    std::uint64_t creationEpoch=0;
    std::int64_t controllerId=-1;
    std::string slot;
    hostopening::Edition edition=hostopening::Edition::Steam;
    bool operator==(const Context&)const=default;
};
struct Stamp {
    Key world{},session{},host{};
    std::uint64_t creationEpoch=0;
    std::int64_t controllerId=-1;
    std::string_view slot;
};
struct Pins {
    std::uint64_t gostartEntry,saveEntry,creationSaveReturn,afterCreationReturn;
    std::uint64_t asyncEntry,worldCommitEntry,worldCommitReturn,worldDiscardEntry,worldDiscardReturn;
    std::uint64_t indexEntry,indexFromCommitReturn,indexFromAsyncReturn,indexGroupEndReturn;
    std::uint64_t alarm1Entry;
    std::uint64_t worldGroupEndReturn;
};
std::optional<Pins> NativePins(hostopening::Edition)noexcept;
enum class Code { Accepted,Duplicate,IgnoredForeign,WrongThread,InvalidInput,
    WrongBoundary,WrongOrder,MissingProof,Failed,Invalidated,Capacity };
enum class Failure { None,InvalidEvidence,WorldAsyncFailure,WorldDiscarded,
    IndexAsyncFailure,ConflictingReplay,NestedInvocation,Invalidated };
enum class Stage { Idle,Observing,AwaitingWorldResult,AwaitingIndexJob,
    AwaitingIndexResult,AwaitingAlarmReturn,ObservedBoundariesNotCheckpoint,
    Failed,Invalidated };
struct AsyncFields {
    std::uint64_t id=0;
    // Populate only from native numeric RValues (never string/bool coercion).
    // Both pinned runners emit status=1 on success and numeric error=0.
    std::optional<double> status;
    std::optional<double> errorCode;
};
struct Facts {
    bool armed=false,gostartReturned=false,creationCallbacksReturned=false;
    bool worldJobBound=false,worldCommitReturned=false,worldHandlerReturned=false;
    bool indexJobBound=false,indexFieldsAccepted=false,indexHandlerReturned=false,indexQueueIdleObserved=false;
    bool alarm1Entered=false,alarm1Returned=false,indexSubmissionDeferred=false;
    // Pending independent proof: read back exact expected index length/SHA from
    // this job's captured buffer, not a hash of an arbitrary existing file.
    bool indexExpectedPayloadReadbackProven=false;
    // Always false in this observer. Async callbacks and Alarm1 alone do not
    // prove disk/index checkpoint correspondence, crash reload or actor coverage.
    bool checkpointProven=false;
    unsigned foreignEvents=0,duplicateEvents=0,acceptedEvents=0;
    Failure failure=Failure::None;
};

// Engine-thread evidence observer only: no hooks, game calls, native save writes,
// persistence, Ready/publication or actor grants. Root must validate pinned image
// and script ownership, forward EVERY original invocation exactly once, and call
// post methods only after normal return of the WHOLE corresponding original.
// Code is evidence status, NEVER permission to suppress/reexecute native code.
// One instance observes one creation epoch. Native job IDs are from actual
// async_group_end/global saveid results, never a packet or savedcomplete flag.
// A Before* Accepted starts its matching lease. BeforeAsync MissingProof also
// starts a lease: still forward original and call AfterAsync to drain it.
// IgnoredForeign/WrongThread/other rejected Before calls start no new lease.
class NativeSaveCheckpoint {
public:
    explicit NativeSaveCheckpoint(std::uint32_t engineThread)noexcept;
    Code Arm(const Context&);
    Code BeforeGostart(const Stamp&,std::uint64_t invocation,std::uint64_t entryRva)noexcept;
    Code AfterCreationCallbacks(const Stamp&,std::uint64_t returnRva)noexcept;
    Code BeforeNativeSave(const Stamp&,std::uint64_t invocation,std::uint64_t entryRva,std::uint64_t callerReturnRva)noexcept;
    Code WorldGroupReturned(const Stamp&,std::uint64_t callerReturnRva,std::uint64_t actualGroupId)noexcept;
    Code AfterNativeSave(const Stamp&,std::uint64_t invocation,std::uint64_t globalSaveIdAfter)noexcept;
    Code AfterGostart(const Stamp&,std::uint64_t invocation)noexcept;
    Code BeforeAsync(const Stamp&,std::uint64_t invocation,std::uint64_t entryRva,const AsyncFields&)noexcept;
    Code BeforeWorldDisposition(const Stamp&,std::uint64_t invocation,bool commit,std::uint64_t entryRva,std::uint64_t callerReturnRva)noexcept;
    Code AfterWorldDisposition(const Stamp&,std::uint64_t invocation)noexcept;
    // Only a newly submitted index job can bind. If previous savedb_saveid was
    // already >=0, record a deferred submission without adopting that old job.
    Code BeforeIndexSave(const Stamp&,std::uint64_t invocation,std::uint64_t entryRva,
        std::uint64_t callerReturnRva,std::int64_t previousIndexId)noexcept;
    Code IndexGroupReturned(const Stamp&,std::uint64_t callerReturnRva,std::uint64_t actualGroupId)noexcept;
    Code AfterIndexSave(const Stamp&,std::uint64_t invocation,std::int64_t savedbIdAfter)noexcept;
    // savedbIdAfter must be -1 and both pending flags false to observe queue
    // idle; those values never substitute for matching successful async fields.
    Code AfterAsync(const Stamp&,std::uint64_t invocation,std::int64_t savedbIdAfter,
        bool savedbSavePending,bool savedbSwitchCommitPending)noexcept;
    Code BeforeAlarm1(const Stamp&,std::uint64_t invocation,std::uint64_t entryRva)noexcept;
    Code AfterAlarm1(const Stamp&,std::uint64_t invocation)noexcept;
    void Invalidate()noexcept;
    const Facts& Evidence()const noexcept{return facts_;}
    Stage CurrentStage()const noexcept;
    bool CanRelease()const noexcept;
private:
    std::uint32_t thread_;
    std::optional<Context> context_;
    Pins pins_{};Facts facts_;
    std::uint64_t gostart_=0,save_=0,async_=0,disposition_=0,index_=0,alarm_=0;
    std::optional<std::uint64_t> worldId_,worldGroup_,indexId_,indexGroup_;
    std::array<std::uint64_t,8> indexHistory_{};
    std::array<bool,8> indexFinished_{};
    unsigned indexCount_=0;
    std::uint64_t asyncJob_=0;
    std::int64_t previousIndex_=-1;
    enum class AsyncKind { None,World,Index } asyncKind_=AsyncKind::None;
    bool asyncFieldsGood_=false,asyncFieldsFailure_=false,commit_=false,invalidated_=false;
    Code Check(const Stamp&)noexcept;
    Code Fail(Failure,Code=Code::Failed)noexcept;
    Code Accepted()noexcept;
    Code Duplicate()noexcept;
};
const char* StageName(Stage)noexcept;
const char* CodeName(Code)noexcept;
}
