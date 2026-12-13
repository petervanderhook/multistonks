#pragma once
#include "../actor-initialization/host-opening.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace stonks::retirement {
using Key=hostopening::Key;using Digest=hostopening::Digest;
struct Actor {
 Key world{},player{},host{},localCreation{};Digest localCreationFingerprint{};
 std::uint64_t incarnation=0,configurationRevision=0;unsigned slot=0;
 bool operator==(const Actor&)const=default;
};
struct Binding {
 Actor actor;Key session{};std::uint64_t creationEpoch=0,connectionGeneration=0;
 std::int64_t controller=-1;hostopening::Edition edition=hostopening::Edition::Gog;
 bool operator==(const Binding&)const=default;
};
struct Number {unsigned kind=0;std::uint64_t bits=0;bool operator==(const Number&)const=default;};
// Both clocks are factual native values. Other10 runs before the outer Step
// updates its global date cache; never normalize one to pretend they agree.
struct NativeState {
 Number bankrupt,globalDate,controllerDate;
 bool operator==(const NativeState&)const=default;
};
struct Loss {
 Binding binding;std::uint64_t originalEntryRva=0;NativeState before,after;
 bool operator==(const Loss&)const=default;
};
struct Record {Loss loss;Key receipt{};Digest fingerprint{};bool operator==(const Record&)const=default;};
enum class Code {Watching,Observed,Queued,Stored,Duplicate,AlreadyRetired,Missing,Busy,
 InvalidInput,WrongThread,WrongBoundary,WrongBinding,Conflict,Corrupt,StorageFailure,Stopped,Unavailable};
struct StorageResult {Code code=Code::Unavailable;const char* stage="not_started";DWORD nativeError=0;std::optional<Record> record;
 bool newWriteFlushed=false,currentWitnessMatched=false;};
struct Notice {
 Actor actor;bool nativeLossObserved=false,historicalRetirement=false,historicalNativeLost=false,durable=false;
 std::optional<Key> retirementReceipt;
 bool replacementRequired=true,nativeCreationAuthorized=false,estateSettled=false,worldContinued=false;
};
struct Status {
 Code code=Code::Unavailable;const char* stage="disabled";bool bound=false,boundaryActive=false,
 lostIncarnationFenced=false,durableRetirement=false,worldAuthorityRetained=false;
 bool initialLookupComplete=false,storageHealthy=false,privateActionsBlocked=false;
 bool worldContinued=false,estateSettled=false,replacementGranted=false;
};
namespace detail {
bool ValidActor(const Actor&)noexcept;bool ValidBinding(const Binding&)noexcept;
bool SameActor(const Actor&,const Actor&)noexcept;
bool ValidLoss(const Loss&)noexcept;
bool ZeroFlag(Number)noexcept;
// Windows ordinary-path comparison only; actual ancestry is independently
// pinned by the native worker and private store before any private IO.
bool DisjointRoots(const std::filesystem::path&,const std::filesystem::path&)noexcept;
// Actual coordinator uses this DATA reducer AFTER native boundary validation.
// It is not a producer of native evidence, permissions, or replacement grants.
class Lifecycle {
public:
 bool Bind(const Actor&)noexcept;
 Code AcceptValidatedLoss(const Loss&)noexcept;
 Code AcceptStored(const Record&)noexcept;
 void OriginalAborted()noexcept;
 void AlreadyLostWithoutReceipt()noexcept;
 bool Blocks(const Actor&)const noexcept;
 std::optional<Notice> TakeNotice()noexcept;
 std::optional<Record> Durable()const;
 bool Fenced()const noexcept;
private:
 std::optional<Actor> actor_;std::optional<Loss> loss_;std::optional<Record> record_;
 bool fenced_=false,noticePending_=false,noticeTaken_=false,historicalLost_=false;
};
std::optional<std::string> Encode(const Record&)noexcept;
std::optional<Record> Decode(std::string_view)noexcept;
std::optional<Digest> Fingerprint(const Loss&,const Key& receipt)noexcept;
// DATA/storage functions are not native loss observers and convey no current
// authority. Coordinator's only producer is the real original boundary below.
StorageResult Persist(const std::filesystem::path& preexistingPrivateRoot,const Loss&)noexcept;
StorageResult Read(const std::filesystem::path& preexistingPrivateRoot,const Actor&)noexcept;
}
struct Callbacks {
 // Trusted root-owned immutable saved HOP/NCC provenance and current session.
 // Must keep returning the same saved actor THROUGH original loss observation,
 // independently of that actor's trading/action permission. No DTO/GML source.
 std::function<std::optional<Binding>()> currentSavedActor;
};
// Default OFF / UNWIRED. Installs NO hook and invokes NO original. Root pairs
// Before/After ONLY around the actual whole pinned o_control.Other10 Call.
// No public Submit(Loss), network/Meow endpoint, or caller-provided before flag.
class NativeRetirementCoordinator {
public:
 // Roots already exist, local, ordinary, disjoint. IO/flush/readback is worker
 // only. Native save/profile files are never opened, modified or deleted.
 NativeRetirementCoordinator(YYTK::YYTKInterface*,bool steam,
   const std::filesystem::path& privateRoot,const std::filesystem::path& trustedNativeProfileRoot,
   Callbacks,bool explicitOptIn=false);
 ~NativeRetirementCoordinator();
 bool BindEngineThread(DWORD);
 bool BeforeOther10(YYTK::CInstance* actualSelf,YYTK::CCode* actualCode,bool originalAlreadyCalled=false)noexcept;
 void AfterOther10(bool originalReturnedNormally)noexcept;
 void Tick()noexcept; // poll DATA ACKs; never wait on worker
 std::optional<Notice> TakeReplacementNotice()noexcept;
 // A revocation/block result only, never permission. Also blocks this actor
 // while its initial durable lookup is pending or storage is unavailable.
 bool BlocksPrivateActions(const Actor&)const noexcept;
 std::optional<Record> DurableRetirement()const;
 Status Inspect()const noexcept;
 bool CanShutdown()const noexcept;
 void Shutdown()noexcept; // after producers stopped; joins worker
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
