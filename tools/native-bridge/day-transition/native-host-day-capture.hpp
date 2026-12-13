#pragma once
#include "../gameplay/native-client-world.hpp"
#include "native-company-day-inputs.hpp"
#include <functional>
#include <memory>

namespace stonks::hostday {
using Key=clientworld::Key;using Digest=clientworld::Digest;
constexpr std::size_t MaxArchivedDays=512,MaxArchiveBytes=16*1024*1024;
struct Binding {Key world{},session{},host{};std::uint64_t configurationRevision=0;std::int64_t controller=-1;bool operator==(const Binding&)const=default;};
struct CivilDay {unsigned year=0,month=0,day=0;bool operator==(const CivilDay&)const=default;};
enum class Code {Bound,Begun,CapturedPartial,Duplicate,Disabled,WrongThread,WrongBinding,WrongBoundary,InvalidInput,OutOfOrder,Conflict,Capacity,Aborted,Faulted,Unavailable,Acknowledged};
struct Observation {
 Binding binding;std::uint64_t sequence=0,previousSequence=0;Digest previousFingerprint{},fingerprint{};
 clientworld::Snapshot before,after;
 std::optional<companyday::Frame> beforeCompanyInputs,afterCompanyInputs;
 bool completeDayInputs=false,privateOutcomesHostValidated=false,guestSettlementAuthorized=false,nativeSaveCoupled=false;
 bool operator==(const Observation&)const=default;
};
struct Result {Code code=Code::Unavailable;const char* stage="not_started";std::uint64_t sequence=0;};
// DATA-only fixed-world-view observations, not a complete day frame. Logical
// history is append-only; bounded resident payloads may be released ONLY after
// an exact contiguous trusted durable-journal acknowledgment. The newest full
// observation is always kept. Without acknowledgments the old caps still stop
// capture. No reset, disk deletion, restart adoption, wire or grant follows.
class Archive {
public:
 bool Bind(const Binding&,CivilDay actualBaseline)noexcept;
 Result Append(const Binding&,const clientworld::Snapshot& before,const clientworld::Snapshot& after,
     const std::optional<companyday::Frame>& beforeCompanyInputs={},
     const std::optional<companyday::Frame>& afterCompanyInputs={})noexcept;
 // Local trusted sink only: pass ONLY a verified Stored/Duplicate journal
 // acknowledgment after matching the actual resident observation. Older reads
 // are not durability acknowledgments. Only the latest acknowledgment retries
 // idempotently; gaps, stale acknowledgments and changed fingerprints reject.
 Result AcknowledgeDurable(const Binding&,std::uint64_t sequence,const Digest&)noexcept;
 std::optional<Observation> Lookup(std::uint64_t sequence)const noexcept;
 std::size_t Size()const noexcept;std::size_t Bytes()const noexcept;
 CivilDay Watermark()const noexcept;std::uint64_t LastSequence()const noexcept;
 std::uint64_t DurableThrough()const noexcept;std::uint64_t FirstResident()const noexcept;
private:
 struct Resident {Observation value;std::size_t bytes=0;};
 void ReleaseDurablePrefix()noexcept;
 std::optional<Binding> binding_;CivilDay baseline_,watermark_;
 std::vector<Resident> records_;std::size_t bytes_=0;
 std::uint64_t lastSequence_=0,durableThrough_=0;Digest lastFingerprint_{},durableFingerprint_{};
};
struct Callbacks {
 std::function<std::optional<Binding>()> currentHost;
 // MUST use existing actual HOST-bound NativeClientWorld::ReadHost. Never
 // return latest received guest packets or a peer-provided snapshot.
 std::function<std::optional<clientworld::Snapshot>()> readShared;
 // Optional fixed company-market family, read at the SAME native boundary.
 // Missing/unsupported cells stay explicitly partial; a failed adapter stops
 // this observation, never falls back to a frame omitting requested inputs.
 std::function<std::optional<companyday::Frame>(const clientworld::Snapshot&)> readCompanyInputs;
};
struct Counts {std::uint64_t begun=0,captured=0,rejected=0,aborted=0;std::size_t retained=0,bytes=0;bool active=false,faulted=false;
 std::uint64_t durableThrough=0,lastSequence=0,firstResident=0,companyInputDays=0,companyNumericDays=0;};
// Explicitly constructed/bound, no hooks or native writes. Before/After ONLY
// observe one real complete HOST Step on its original engine thread and real
// Self/Other/CCode. Before is called ONLY by the existing verified regular-clock
// BeforeRollover callback inside that Step, before its timer/date increment.
// After is called ONLY after that same WHOLE Step returns normally; root counts
// actual normal Other10 returns in that Step, and must supply exactly one.
// Original always remains root's responsibility. No mid-Step date repair.
class NativeHostDayCapture {
public:
 NativeHostDayCapture(YYTK::YYTKInterface*,bool steam,Callbacks,bool explicitOptIn=false);
 ~NativeHostDayCapture();
 bool Bind(DWORD,const Binding&)noexcept;
 Result Before(YYTK::CInstance* self,YYTK::CInstance* other,YYTK::CCode*)noexcept;
 Result After(YYTK::CInstance* self,YYTK::CInstance* other,YYTK::CCode*,std::uint64_t normalSettlements)noexcept;
 // Only on the bound engine thread after original unwinds. No normal After;
 // preserves older immutable observations, never retries the failed day.
 void OriginalAborted()noexcept;
 // Bound engine thread, outside an active Step/capture. Does not clear a
 // fault, resume a missed day, establish a native checkpoint or grant replay.
 Result AcknowledgeDurable(const Binding&,std::uint64_t sequence,const Digest&)noexcept;
 std::optional<Observation> Lookup(std::uint64_t sequence)const noexcept;
 Counts Statistics()const noexcept;bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
