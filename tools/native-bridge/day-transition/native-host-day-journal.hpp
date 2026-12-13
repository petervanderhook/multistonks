#pragma once
#include "native-host-day-capture.hpp"
#include <filesystem>

namespace stonks::hostdayjournal {
using Digest=hostday::Digest;
constexpr std::size_t MaxOutstanding=8,MaxRecords=16384,MaxJournalBytes=256*1024*1024;
constexpr std::size_t MaxRecordBytes=2*clientworld::MaxEncodedBytes+2*companyday::MaxEncodedBytes+1024;
struct Origin {hostday::Binding binding;Digest firstFingerprint{};bool operator==(const Origin&)const=default;};
// Trusted local seam: ONLY the actual first copied native capture may establish
// this origin. Disk/peer DATA cannot establish or adopt a world/session/actor.
std::optional<Origin> OriginFromFirst(const hostday::Observation&)noexcept;
enum class Code {Queued,Stored,Duplicate,Read,Missing,Busy,InvalidInput,WrongOrigin,
 OutOfOrder,Conflict,Partial,Corrupt,Capacity,StorageFailure,Stopped};
struct Result {Code code=Code::StorageFailure;std::uint64_t sequence=0;Digest fingerprint{};
 const char* stage="not_started";bool durable=false;
 std::optional<hostday::Observation> observation;
 bool guestSettlementAuthorized=false,nativeSaveCoupled=false;};
struct Counts {std::size_t outstanding=0,retained=0,bytes=0;
 bool ready=false,failed=false,stopped=false;const char* stage="opening";};
class NativeHostDayJournal {
public:
 // Roots MUST already exist, be ordinary absolute local paths and disjoint.
 // All root/file IO runs on one worker, including startup prefix verification.
 // privateRoot is a dedicated container. The worker creates/validates one
 // ordinary child named from the complete trusted Origin hash, so a new
 // session/world never replaces or conflicts with an older retained history.
 NativeHostDayJournal(const std::filesystem::path& privateRoot,
   const std::filesystem::path& trustedNativeProfileRoot,const Origin&);
 ~NativeHostDayJournal();
 NativeHostDayJournal(const NativeHostDayJournal&)=delete;
 NativeHostDayJournal& operator=(const NativeHostDayJournal&)=delete;
 // Nonblocking bounded DATA/hash/copy only. Queued is NOT persistence success.
 // Busy retains caller ownership; retry the identical immutable observation.
 Result Queue(const hostday::Observation&)noexcept;
 Result RequestRead(std::uint64_t sequence)noexcept;
 std::vector<Result> Poll()noexcept;
 Counts Statistics()const noexcept;
 // Called only after root stops callbacks/queue producers. Joins bounded
 // queued work; synchronous local filesystem IO is confined to the worker.
 void Shutdown()noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
// Stored/Duplicate acknowledges FlushFileBuffers + exact canonical readback.
// Root may pass ONLY matched contiguous acknowledgments to the capture's
// AcknowledgeDurable API; the journal itself never releases capture memory.
// Read/Queued results are NOT acknowledgments. Resident limits still apply
// when the sink stalls. No durable file is deleted by memory retention.
// Prefix verification/reopen never resumes native settlement or grants Ready.
}
