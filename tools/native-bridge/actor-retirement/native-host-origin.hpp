#pragma once
#include "native-retirement.hpp"
#include "../title-menu/creation-store.hpp"
#include "../actor-initialization/host-opening-store.hpp"

namespace stonks::hostorigin {
// Trusted root callback ONLY: actual MatchesSavedOpening retained records,
// authenticated Host session and actual sole native controller/slot guards.
// This value is not accepted from a packet/GML or an arbitrary disk importer.
struct SavedHost {
 creation::Record creation;hostopening::Record opening;
 retirement::Key currentSession{},currentHost{};std::int64_t currentController=-1;
 std::string currentSlot;std::uint64_t configurationRevision=0;
 // Trusted callback: actual native checkpoint/ledger adoption has completed.
 // A resumed host may only reopen its existing initial identity registration.
 bool resumedNative=false;
};
struct Facts {
 retirement::Binding initial;hostopening::Provenance source;
 retirement::Digest creationFingerprint{};
 bool operator==(const Facts&)const=default;
};
struct Record {Facts facts;retirement::Key registrationReceipt{};retirement::Digest fingerprint{};bool operator==(const Record&)const=default;};
enum class Code {Disabled,WaitingSource,Queued,Stored,Duplicate,InvalidSource,Conflict,Corrupt,StorageFailure,WrongThread,Stopped};
struct StorageResult {Code code=Code::StorageFailure;const char* stage="not_started";DWORD nativeError=0;std::optional<Record> record;bool newWriteFlushed=false;};
struct Status {Code code=Code::Disabled;const char* stage="disabled";bool durableInitialOrigin=false,queued=false;
 bool observationIdentityOnly=true,moneyGranted=false,estateSettled=false,replacementGranted=false,wholeActorReady=false;};
namespace detail {
std::optional<Facts> FromSaved(const SavedHost&)noexcept;
bool ValidFacts(const Facts&)noexcept;
std::optional<retirement::Digest> Fingerprint(const Facts&,const retirement::Key&)noexcept;
std::optional<std::string> Encode(const Record&)noexcept;
std::optional<Record> Decode(std::string_view)noexcept;
// Explicit INITIAL-host registration, not inference from an existing HOP.
// Both roots must preexist and be ordinary/disjoint. No native files opened.
StorageResult RegisterInitial(const std::filesystem::path& privateRoot,const std::filesystem::path& nativeRoot,const Facts&,bool existingOnly=false)noexcept;
std::optional<retirement::Binding> Current(const Record&,const SavedHost&)noexcept;
}
struct Callbacks {std::function<std::optional<SavedHost>()> savedHost;};
// Default OFF. Worker stores bounded copied Facts; no engine/native calls.
// Explicitly registers incarnation1 ONCE per(world,authenticated host player),
// bound to immutable exact HOP + creation. No new-incarnation/fallback API.
class NativeHostOrigin {
public:
 NativeHostOrigin(std::filesystem::path privateRoot,std::filesystem::path nativeRoot,Callbacks,bool explicitOptIn=false);
 ~NativeHostOrigin();
 void Tick(DWORD actualEngineThread)noexcept;
 std::optional<retirement::Binding> CurrentBinding()noexcept;
 Status Inspect()const noexcept;
 bool CanShutdown()const noexcept;
 void Shutdown()noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
