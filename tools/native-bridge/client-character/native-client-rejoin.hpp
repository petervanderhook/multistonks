#pragma once
#include "native-client-character.hpp"
#include "client-custody-protocol.hpp"
#include "../actor-initialization/native-multiplayer-profile.hpp"
#include "../gameplay/native-client-world.hpp"
#include "native-checkpoint-reconcile.hpp"
#include "native-multiplayer-load-guard.hpp"
#include "../actor-initialization/client-checkpoint-store.hpp"

namespace stonks::clientrejoin {
// Source connection is supplied by the authenticated native-world delivery,
// including while its frame is pending first application. Never infer source
// identity from the JSON body alone or accept a GML/peer supplied filepath.
struct WorldView {clientworld::Context source;clientworld::Snapshot snapshot;};
enum class Phase {Idle,WaitingHost,WaitingWorld,Loading,Ready,Failed,Reconciling,Rechecking,CancellingOrder,Repairing,VerifyingRepair};
enum class OwnedStep {NotOwned,Forward,Hold};
struct Callbacks {
 std::filesystem::path creationJournalRoot,tradeJournalRoot;
 std::function<std::optional<clientcharacter::JoinWorld>()> joinedWorld;
 std::function<std::optional<WorldView>()> latestAuthenticatedWorld;
 std::function<std::optional<nativecheckpointreconcile::AuthenticatedWorldSnapshot>()> checkpointWorld;
 std::function<bool()> nativeBuildApproved;
 // Monotonic native adapter fact: no host frame has EVER been applied in this
 // runner. Missing proof denies reconstruction; Reset must never erase it.
 std::function<bool()> noGuestFrameApplied;
 // Explicit local/native UI selection. Never automatic older-save fallback.
 std::function<std::optional<hostopening::Key>()> selectedCheckpoint;
 std::function<std::optional<clientcharacter::NativeLoadSelection>()> selectedNativeLoad;
 std::function<bool(YYTK::CInstance*,std::string_view,std::string_view)> launchNativeLoad;
 std::function<std::optional<custody::Key>(const clientcharacter::LocalCharacter&)> beginRepairCheckpoint;
 std::function<std::optional<clientcheckpointstore::Record>(const clientcharacter::LocalCharacter&,const custody::Key&)> repairCheckpoint;
 // Local test rollout switch only; never a peer-controlled recovery permit.
 bool tradedCheckpointResumeEnabled=false;
 std::function<void(const std::string&)> log;
 std::function<void(const std::string&)> replayStatus;
};
namespace detail {
// Classify a local title hint only. The caller has already authenticated the
// current authority; NativeClientCharacter still requires its host cash-grant
// permit and an empty native slot. An older save never grants native load or
// creation authority and must not hide a surviving current-incarnation slot.
inline bool OlderTitleCharacter(const mpprofile::LocalSlotTag& tag,
    const titlemenu::ClientLocalAuthority& current,std::uint16_t currentSlots)noexcept {
 return !currentSlots&&tag.slot<16&&tag.context.world==current.remoteWorld
     &&tag.context.player==current.player&&tag.incarnation>0
     &&tag.incarnation<current.incarnation;
}
enum class ReconstructionEvent {Step,Settlement,Alarm};
// Shared pinned original-event check. Accounts only for the existing approved
// clock patches; neither a caller-supplied address nor an arbitrary event name.
bool NativeReconstructionBoundary(YYTK::CCode*,bool steam,ReconstructionEvent);
// DATA-only bookkeeping, never a permit by itself. Native binding/pins and the
// monotonic pre-mirror proof are checked by the owner at every boundary.
struct Reconstruction {
 static constexpr unsigned MaxSteps=4096,MaxChildren=512;
 unsigned steps=0,children=0,mainChildren=0,stepChildren=0;
 bool stepActive=false,childActive=false,alarmActive=false,alarmReturned=false,stepReturned=false,complete=false,failed=false;
 bool BeginStep()noexcept {if(failed||complete||stepActive||childActive||alarmActive||steps>=MaxSteps){failed=true;return false;}++steps;stepChildren=0;stepActive=true;return true;}
 bool BeginChild(bool main)noexcept {if(failed||!stepActive||childActive||stepChildren||children>=MaxChildren||(main&&mainChildren)){failed=true;return false;}childActive=true;++stepChildren;++children;if(main)++mainChildren;return true;}
 bool EndChild(bool normal)noexcept {if(failed||!stepActive||!childActive||!normal){failed=true;childActive=false;return false;}childActive=false;return true;}
 bool BeginAlarm()noexcept {if(failed||stepActive||childActive||alarmActive||alarmReturned){failed=true;return false;}alarmActive=true;return true;}
 bool EndAlarm(bool normal)noexcept {if(failed||!alarmActive||!normal){failed=true;alarmActive=false;return false;}alarmActive=false;alarmReturned=true;return true;}
 bool EndStep(bool normal,bool nativeComplete)noexcept {if(failed||!stepActive||childActive||!normal){failed=true;stepActive=false;return false;}stepActive=false;stepReturned=true;complete=nativeComplete&&alarmReturned;return true;}
 bool Ready()const noexcept{return complete&&stepReturned&&alarmReturned&&!failed&&!stepActive&&!childActive&&!alarmActive;}
};
bool EligibleTicket(const creation::Record&,unsigned slot,const clientcharacter::JoinWorld&) noexcept;
bool CheckpointOwner(unsigned slot,const clientcharacter::JoinWorld&,const clientcharacter::LocalCharacter&) noexcept;
bool CheckpointTicket(const creation::Record&,unsigned slot,const clientcharacter::JoinWorld&,
                      const clientcharacter::LocalCharacter&) noexcept;
bool RecoverTicket(creation::Record&,unsigned slot,const clientcharacter::JoinWorld&,
                   const std::filesystem::path& nativeRoot) noexcept;
bool NoTradeHostProof(const clientcharacter::JoinWorld&,const clientcustody::Registration&,const WorldView&) noexcept;
bool SafeNativePath(std::string_view) noexcept;
bool NoTradeJournals(const std::filesystem::path&) noexcept;
bool SingleMatchingSlot(std::uint16_t mask,unsigned slot)noexcept;
// Native path + ".save" is original loadgame's proved suffix, not guessed
// index formatting. Exact root/descendants, final path, regular single-link
// nonempty bounded file only. No decoder/checkpoint/atomic-load claim.
bool NativeFilePreflight(const std::filesystem::path& nativeGameRoot,std::string_view nativeBase,const char** fixedStage=nullptr)noexcept;
struct NativeGeneration {std::uint64_t byteCount=0;hostopening::Digest sha256{};};
std::optional<NativeGeneration> ReadNativeFileGeneration(const std::filesystem::path&,std::string_view,const char** fixedStage=nullptr)noexcept;
// Read-only selected-file content observation against an ACTUAL immutable
// checkpoint's expected generation. No load permission, decoder or persistent
// lock is conferred. Caller separately binds the exact live native catalog row.
bool NativeFileGenerationMatches(const std::filesystem::path& nativeGameRoot,std::string_view nativeBase,
    std::uint64_t expectedByteCount,const hostopening::Digest& expectedSha256,const char** fixedStage=nullptr)noexcept;
}
// Native save decode/warm-up without Gostart, new grant, slot assignment
// or manual daily replay. Default retains strict NO-TRADE
// behavior. Local opt-in traded mode requires exact Store/native generation,
// all journals, authenticated host recovery, immediate+post-warmup readback,
// and a sealed durable resume epoch before exposing the native character.
// An interrupted accepted trade additionally repairs its exact private plan
// and completes an original native save plus readback before release.
class NativeClientRejoin {
public:
 NativeClientRejoin(YYTK::YYTKInterface*,bool steam,mpprofile::NativeMultiplayerProfile&,
     game::NativeSessionBridge&,Callbacks);
 ~NativeClientRejoin();
 bool Begin(DWORD engineThread,unsigned taggedSlot);
 void Tick(DWORD engineThread);
 // Root composes with its existing guards. Called only at the original
 // o_startgame Step and existing loadgame AllowPath boundaries respectively.
 // A load lease consumes exactly one exact native catalog path, on this same
 // trusted thread and controller. Unrelated native loads stay denied in MP.
 bool OwnsLoadContinuation()const noexcept;
 // Ownership survives failed restoration and does not depend on onlyload.
 // Use for blocking native financial actions during reconstruction; the
 // narrower clock predicate waits for native replay to finish.
 bool OwnsRestoredController(std::int64_t actualController)const noexcept;
 bool RetainsWorldClock()const noexcept;
 bool HoldsRestoredController(std::int64_t actualController)const noexcept;
 // Root forwards the WHOLE pinned native Step once on Forward, before any MP
 // clock override, and always reports normal return/abort. Hold skips only
 // this owned world Step; cursor/UI/alarms remain separate native events.
 OwnedStep BeginReconstructionStep(YYTK::CInstance*,YYTK::CCode*)noexcept;
 bool AllowReconstructionSettlement(YYTK::CInstance*,YYTK::CCode*)noexcept;
 void AfterReconstructionSettlement(YYTK::CInstance*,YYTK::CCode*,bool originalReturned)noexcept;
 void AfterReconstructionStep(YYTK::CInstance*,YYTK::CCode*,bool originalReturned)noexcept;
 bool BeforeStartgameStep(YYTK::CInstance* actualSelf);
 bool AllowNativeLoad(std::string_view actualPath);
 bool AllowNativeLoadStart(YYTK::CInstance*,std::string_view path,std::string_view slot);
 // Trusted exact native after_save_load normal-return post, BEFORE native
 // warm-up continues. Root's owned Mods detour validates emitter + sole Self.
 // Never a ready-global poll, network event or asynchronous loadgame return.
 void ObserveAfterSaveLoad(std::int64_t actualController)noexcept;
 void ObserveNativeLoadOutcome(std::string_view actualPath,bool originalReturned)noexcept;
 // Separate actual asynchronous load_script normal/abort boundary. A return
 // from loadgame alone never establishes this prerequisite.
 void ObserveNativeLoadScriptOutcome(bool originalReturned)noexcept;
 // Whole actual native control.Alarm1 during the owned post-load warmup.
 // Root forwards that original once; a normal return is a separate fact.
 bool BeforeWarmupAlarm1(YYTK::CInstance*,YYTK::CCode*)noexcept;
 void AfterWarmupAlarm1(YYTK::CInstance*,YYTK::CCode*)noexcept;
 std::optional<clientcharacter::LocalCharacter> Current()const;
 std::vector<custody::SplitReceipt> PendingTransfers(const clientcharacter::LocalCharacter&)const;
 std::optional<clientwallet::ResumeEpoch> WalletEpoch(const clientcharacter::LocalCharacter&)const;
 // Save-provider access only. These never expose Current/Ready or allow a
 // personal day during repair, and accept no peer-supplied context or paths.
 std::optional<clientcharacter::LocalCharacter> RepairCharacterForSave()const;
 std::optional<clientwallet::CompletedFrontier> RepairFrontierForSave()const;
 Phase CurrentPhase()const noexcept;
 const char* Stage()const noexcept;
 void Invalidate()noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Phase)noexcept;
}
