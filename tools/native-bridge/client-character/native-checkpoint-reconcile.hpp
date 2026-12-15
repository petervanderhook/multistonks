#pragma once
#include "native-checkpoint-journals.hpp"
#include "../src/native-session-bridge.hpp"
#include "../gameplay/native-client-world.hpp"
#include <functional>
#include <memory>
namespace stonks::clientcheckpointstore {struct History;}

namespace stonks::nativecheckpointreconcile {
// Root retains this exact source from its authenticated NativeWorldConsumer,
// after fixed typed decoding/world+session checks. It need not be APPLIED to
// a local controller. No source reconstruction or peer authentication boolean.
struct AuthenticatedWorldSnapshot {game::JoinBootstrap source;clientworld::Snapshot world;};
struct PendingAcceptance {custody::Quote quote;custody::Receipt receipt;};
struct Callbacks {
 std::function<std::optional<clientcharacter::JoinWorld>()> joinedWorld;
 std::function<std::optional<AuthenticatedWorldSnapshot>()> authenticatedWorldSnapshot;
};
enum class Phase {Idle,NeedRecover,AwaitRecover,NeedStatus,AwaitStatus,WaitingWorld,NeedClosure,AwaitClosure,NeedOwnerRecover,AwaitOwnerRecover,NeedSplit,AwaitSplit,Matched,Failed};
enum class Code {Idle,Armed,Waiting,RequestSubmitted,ReceiptRecovered,StatusReceived,Matched,
 InvalidCheckpoint,InvalidInventory,EpochHistoryUnavailable,WrongSource,OutcomeUnknown,
 ReceiptMissing,HostRejected,MalformedResponse,RequestTimeout,ClockRegression,
 ReconcileMismatch,WrongThread,WrongOrder,Unavailable};
struct Result {
 Code code=Code::Idle;Phase phase=Phase::Idle;const char* stage="idle";
 clientcheckpoint::Context historicalContext;clientreconcile::Source authenticatedSource;
 custody::Digest sourcePrivateRawFingerprint{},sourceFrontierFingerprint{};
 std::uint64_t pendingRequestId=0,worldSequence=0,worldEconomicRevision=0;
 unsigned expectedReceipts=0,processedReceipts=0,historySegments=0;
 clientreconcile::Result comparison;
 // Trusted detached copies, available for the root's independent next gates.
 // These are not load permits or evidence that a remote wallet is authentic.
 std::vector<custody::Receipt> recoveredReceipts;
 std::vector<clientcustody::CompanyClosure> recoveredClosures;
 std::vector<ownerrelease::Record> recoveredOwnerReleases;
 std::optional<clientcustody::Status> currentStatus;
 // Explicit comparison-only pretrade view. currentStatus remains the REAL
 // authenticated custody; neither this view nor Matched releases a character.
 std::optional<clientcustody::Status> beforePendingAcceptance;
 bool checkpointBeforeTransfer=false;
 std::optional<custody::Receipt> recoveredPendingAcceptance;
 std::vector<clientreconcile::MarketIssuer> market;
 std::vector<clientwallet::CoveredJournal> journalInventory;
 bool financialSubsetOnly=true,nativeSaveCorrespondence=false,crashRecoveryComplete=false;
 bool serverWalletValidated=false,wholeActorReady=false,rejoinAuthorized=false;
};
namespace detail {
struct CurrentSource {game::JoinBootstrap bootstrap;clientcharacter::JoinWorld joined;AuthenticatedWorldSnapshot snapshot;};
// Testable in-process IO boundary. Production's Session adapter below supplies
// direct NativeSessionBridge getters/Submit/Take(expectedID); no wire binding.
struct Io {
 std::function<std::optional<CurrentSource>()> current;
 std::function<std::optional<std::uint64_t>(std::string_view)> submit;
 std::function<std::optional<game::NativeActionResult>(std::uint64_t)> take;
};
class Coordinator {
public:
 explicit Coordinator(Io);~Coordinator();
 Coordinator(const Coordinator&)=delete;Coordinator& operator=(const Coordinator&)=delete;
 Code Arm(const clientcheckpoint::Observation&,const clientreconcile::JournalInventory&,std::uint64_t localNowMs)noexcept;
 Code ArmHistory(const clientcheckpointstore::History&,const clientreconcile::JournalInventory&,std::uint64_t localNowMs,std::span<const ownerrelease::Record> releases={},std::optional<PendingAcceptance> pending={})noexcept;
 Code Tick(std::uint64_t localNowMs)noexcept;
 const Result& Evidence()const noexcept;
private:struct State;std::unique_ptr<State> state_;
};
}
// Sole trusted engine thread. Session and root callbacks must outlive this
// coordinator. No hooks/engine calls/files/listener/network in construction.
// Tick sends only read-only custody_recover/status/closure requests.
// No Execute/Register/Quote, refund, grant, load, native setters or Ready.
class NativeCheckpointReconcile {
public:
 NativeCheckpointReconcile(game::NativeSessionBridge&,Callbacks);
 bool BindEngineThread(DWORD)noexcept;
 // Actual immutable Store observation + actual worker CopyJournalInventory.
 // A consistency-checked DTO alone cannot authenticate either provenance.
 // Resumed-epoch observations explicitly unavailable until ancestry support.
 Code Arm(const clientcheckpoint::Observation&,const clientreconcile::JournalInventory&)noexcept;
 // Actual readonly Store.ResolveHistory plus ALL ancestral journal files.
 // Every segment is recovered in execution order; existing Arm stays legacy.
 Code ArmHistory(const clientcheckpointstore::History&,const clientreconcile::JournalInventory&,std::span<const ownerrelease::Record> releases={},std::optional<PendingAcceptance> pending={})noexcept;
 Code Tick()noexcept;
 Result Evidence()const noexcept;
private:
 detail::Coordinator coordinator_;DWORD thread_=0;bool running_=false;
 bool Thread()const noexcept;
};
const char* Name(Code)noexcept;
}
