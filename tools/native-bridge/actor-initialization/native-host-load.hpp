#pragma once
#include "host-checkpoint-store.hpp"
#include "host-opening-store.hpp"
#include "../client-character/native-client-rejoin.hpp"
#include "../title-menu/creation-store.hpp"

namespace stonks::hostload {
// Creation UI failure/cancellation can follow an orderly session shutdown.
// This predicate is provenance only: the loader ALSO requires the immutable
// completed ordinary-save anchor, matching opening and actual native file.
inline bool HasAssignedCharacterStage(const creation::Record& r)noexcept{
 return r.nativeAssigned&&r.context.mappingRevision==2&&(r.phase==creation::Phase::CharacterSelecting
  ||r.phase==creation::Phase::Failed||r.phase==creation::Phase::Cancelled);
}
enum class Phase {Idle,WaitingSession,Loading,AwaitingSharedRecovery,Failed,Ready};
struct ResumeCandidate {
 creation::Record creation;hostopening::Record opening;hostcheckpoint::Anchor anchor;
 std::int64_t controller=-1;clientworld::Snapshot observed;
};
struct Callbacks {
 std::filesystem::path privateRoot,nativeRoot,checkpointRoot;
 std::function<bool()> buildApproved,bindAfterLoad;
 std::function<bool()> recover;
 actorcontext::calendar::NativeCalendarObserver* calendar=nullptr;
 std::function<bool(YYTK::CInstance*,std::string_view,std::string_view)> launch;
 std::function<void(const std::string&)> log;
 // Trusted inherited worker capability only; never sourced from UI/packets.
 bool worldWorker=false;
};
// Local native catalog selection only. Reopens existing encrypted identities,
// then forwards the original load and bounded native reconstruction. The loaded
// controller remains held until a separate shared-state recovery adopts it.
// No character creation, cash grant, file write, peer path or publication permit.
class NativeHostLoad {
public:
 NativeHostLoad(YYTK::YYTKInterface*,bool steam,game::NativeSessionBridge&,Callbacks);
 ~NativeHostLoad();
 bool TaggedSlot(unsigned)const noexcept;
 clientcharacter::HostLoadRoute Route(DWORD,YYTK::CInstance*,const clientcharacter::NativeLoadSelection&,std::uint16_t port,bool allInterfaces=false);
 void Tick(DWORD)noexcept;
 // Only an actually completed, still-held original native load can supply it.
 // Restores the mod-owned issuer-generation array, never native market values.
 std::optional<ResumeCandidate> Candidate();
 bool AllowStart(YYTK::CInstance*,std::string_view path,std::string_view slot);
 bool AllowLoad(std::string_view path);
 bool BeforeStartup(YYTK::CInstance*);
 void BeforeControllerCreate(YYTK::CInstance*)noexcept;
 void AfterSaveLoad(std::int64_t controller)noexcept;
 void LoadReturned(std::string_view path,bool normal)noexcept;
 void ScriptReturned(bool normal)noexcept;
 clientrejoin::OwnedStep BeginStep(YYTK::CInstance*,YYTK::CCode*)noexcept;
 void EndStep(YYTK::CInstance*,YYTK::CCode*,bool normal)noexcept;
 bool BeginChild(YYTK::CInstance*,YYTK::CCode*)noexcept;
 void EndChild(YYTK::CInstance*,YYTK::CCode*,bool normal)noexcept;
 bool BeginAlarm(YYTK::CInstance*,YYTK::CCode*)noexcept;
 void EndAlarm(YYTK::CInstance*,YYTK::CCode*,bool normal)noexcept;
 bool OwnsContinuation()const noexcept;
 bool Loading()const noexcept;
 bool Ready()const noexcept;
 bool OwnsController(std::int64_t)const noexcept;
 std::optional<creation::Record> Ticket()const;
 Phase CurrentPhase()const noexcept;
 const char* Stage()const noexcept;
 void Invalidate()noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
