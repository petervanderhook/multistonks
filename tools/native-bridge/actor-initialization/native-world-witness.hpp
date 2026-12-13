#pragma once
#include "native-save-witness.hpp"
#include <optional>
#include <string>

namespace stonks::worldwitness {
using Code=savewitness::Code;
using Ticket=savewitness::Ticket;
using Digest=savewitness::Digest;
// Copy ONLY from the actual native pending/committed row on the engine thread.
// relativeMainPath is the actual savedb_slot_get_filepath result + ".save";
// never reconstruct it by guessing native prefix/index formatting. The bounded
// ASCII path subset is deliberately narrower than native's possible strings.
struct IndexRow {
    std::string slot,prefix,relativeMainPath;
    // Native first save has sequence ZERO. Both values are exact 0..MaxExactId;
    // record/optional presence carries missing evidence, never these numbers.
    std::uint64_t index=0,sequence=0;
    bool operator==(const IndexRow&)const=default;
};
struct Submission {
    savewitness::Context context;
    Ticket ticket;
    hostopening::Provenance openingProvenance;
    std::uint64_t worldJobId=0,saveIdAfter=0,worldGroupReturnRva=0;
    IndexRow pendingRow;
    bool operator==(const Submission&)const=default;
};
// Independent direct observation of savedb_cache's INI map, not a STRUCT copy
// of pending state. Values are copied from native keys and pair.val STRING.
struct CommittedIndexRow {
    std::string sectionKey,sequenceKey,rawSequenceValue;
    bool operator==(const CommittedIndexRow&)const=default;
};
struct CommitIndex {
    std::uint64_t worldJobId=0,indexJobId=0;
    std::uint64_t commitEntryRva=0,commitCallerReturnRva=0,indexCallerReturnRva=0;
    IndexRow pendingBeforeCommit;
    CommittedIndexRow committedBeforeIndex;
    bool operator==(const CommitIndex&)const=default;
};
struct Completion {
    checkpoint::AsyncFields world;
    bool wholeWorldHandlerReturned=false,wholeCommitReturned=false,wholeAlarm1Returned=false;
};
struct FileGeneration {std::uint64_t byteCount=0;Digest expectedSha256{};};
struct Result {
    Code code=Code::Pending;
    Ticket ticket;
    std::uint64_t worldJobId=0,indexJobId=0;
    FileGeneration main,settings,index;
    bool nativeRowWitnessBound=false,fileSetGenerationsMatched=false;
    // Generation evidence is historical. No promise of cross-file atomicity,
    // fsync/power-loss durability, decoded disk index row or native loadability.
    bool diskIndexRowDecoded=false,reloadProven=false,checkpointProven=false,ready=false;
};

// Default-unwired engine-thread component. Reuses ONLY actual copied worker
// records in the supplied source; never receives/retains native pointers, adds
// hooks, calls the game, writes files, grants actors, or retries automatically.
// Source must outlive this object and all in-flight worker scopes. Arm/Bind are
// trusted native adapter seams, not network/peer deserializers. Caller composes
// existing save/commit/index leases and calls posts only on WHOLE normal return.
class NativeWorldSaveWitness {
public:
    // Pin the exact already-sealed HOP1 receipt provenance, not a request from
    // Arm's caller. Trust that receipt's local store/adoption separately.
    NativeWorldSaveWitness(std::uint32_t engineThread,savewitness::NativeSaveWitness& source,
        const hostopening::Provenance& sealedOpeningProvenance)noexcept;
    Code Arm(const Submission&)noexcept;
    // Initial scope accepts the direct commit -> new index submission only.
    // Deferred indexFromAsyncReturn is unsupported and fails closed; it needs
    // a separately retained/proved committed row when that new job is bound.
    Code BindCommittedIndex(const CommitIndex&)noexcept;
    Result Verify(const Completion&)noexcept;
    Result Evidence()const noexcept;
private:
    std::uint32_t thread_;
    savewitness::NativeSaveWitness& source_;
    hostopening::Provenance sealedProvenance_;
    std::optional<Submission> submission_;
    std::optional<CommitIndex> commit_;
    Result result_;
    std::size_t verifiedWrites_=0;
    Code failure_=Code::Accepted;
    Code Fail(Code)noexcept;
};
}
