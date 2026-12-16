#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace stonks::creation {
using Key=std::array<unsigned char,16>;
struct Context {
    // Revision 1 records are quarantined historical provenance. New native
    // creation uses revision 2: company count = 6 + nativeRules[5].
    unsigned mappingRevision=2;
    Key session{},host{};
    std::uint64_t requestId=0;
    std::string slotKey,playerName,gameName;
    unsigned requestedDifficulty=1,cashPreset=2,companyCount=12;
    unsigned dividendsOption=0,luckOption=0,playerLimit=4;
    double clockRate=0.6,startingCash=750000;
    std::array<unsigned,14> nativeRules{};
    bool operator==(const Context&) const=default;
};
enum class Phase : unsigned { Prepared,NativeAssigned,CharacterSelecting,Cancelled,Failed };
enum class FailureKind { Cancelled,Failed };
enum class Code { Committed,Duplicate,Missing,Conflict,Capacity,InvalidInput,Busy,StorageFailure };
struct Record {
    Context context;
    Key worldId{};
    Phase phase=Phase::Prepared;
    bool nativeAssigned=false;
};
struct Result { Code code=Code::StorageFailure; std::optional<Record> record; };

// Trusted host-only creation provenance, independent of the game engine.
// The explicit private root MUST be outside native save directories. No native
// files are opened. Every slot reservation is permanent, including cancellation
// before an assignment observation: a crash can hide a completed native write.
// Prepared/duplicate records never authorize replaying native slot assignment.
// SCJ1 records remain readable permanent reservations; no transition mutates
// them, and Prepare accepts only current mapping revision 2.
// This is not a world checkpoint, Ready state, actor or spendable cash grant.
// One caller thread per instance; concurrent instances use SQLite transactions.
class CreationStore {
public:
    explicit CreationStore(const std::filesystem::path& privateStateRoot);
    ~CreationStore();
    CreationStore(const CreationStore&)=delete;
    CreationStore& operator=(const CreationStore&)=delete;
    Result Prepare(const Context&);
    // Reinsert an authenticated checkpoint's original assignment only into
    // an empty reservation. Never re-run Prepare or allocate another ID.
    Result RestoreAssignment(const Record&);
    // Read-only numbering hint. Prepare still arbitrates permanent reservations.
    std::optional<std::uint64_t> NextRequestId(const Key& session,const Key& host);
    Result MarkNativeAssigned(const Key& worldId,const Key& session,const Key& host);
    Result MarkCharacterSelecting(const Key& worldId,const Key& session,const Key& host);
    Result CancelFailure(const Key& worldId,const Key& session,const Key& host,FailureKind);
    Result LookupWorld(const Key& worldId);
    Result LookupSlot(const std::string& canonicalSlotKey);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    Result Insert(const Context&,const Key* restored);
    Result Transition(const Key&,const Key&,const Key&,Phase);
};
const char* CodeName(Code) noexcept;
}
