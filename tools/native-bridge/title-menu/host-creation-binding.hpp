#pragma once
#include "host-creation.hpp"
#include "creation-store.hpp"
#include <filesystem>
#include <memory>
namespace stonks::titlemenu {
// Local engine-thread Host form adapter. It never consumes packets or enables
// gameplay publication; full private character/checkpoint commit is separate.
class HostCreationBinding {
public:
    // Trusted local callback only: after a cancelled, unreserved picker has
    // safely returned to native title. Never invoked for an actor/world loss.
    HostCreationBinding(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,
        const std::filesystem::path& privateRoot,NativeHostCreation::BootstrapReader,
        std::function<void(const std::string&)> logger={},
        std::function<void()> cancelUnassignedTransport={},
        std::function<bool()> profileOnly={});
    ~HostCreationBinding();
    void Tick(DWORD engineThread);
    bool OwnsContinuation()const noexcept;
    bool BeforeStartgameStep(YYTK::CInstance*);
    void BeforeControllerCreate(YYTK::CInstance*);
    void AfterControllerCreate();
    // Fixed trusted failure, no packet/reason argument. Persists failure of
    // the current ClientLocal ticket and keeps the owned epoch fail closed.
    // Bridge must also deny original gostart for owned ClientLocal Failed.
    bool FailClientCreation();
    bool AllowGostart()const noexcept;
    // Engine-thread only; returns the durable ticket for this exact active
    // host session. It conveys capture provenance, never world readiness.
    std::optional<creation::Record> PendingHostCharacter()const;
    // Read-only provenance during the actual native controller Create scope.
    // The durable NativeAssigned ticket precedes CharacterSelecting. This is
    // for passive calendar observation, never Ready, an actor or a cash grant.
    std::optional<creation::Record> PendingHostConstruction()const;
    // Native bridge only; no packet/GML endpoint. The reader authenticates the
    // joined remote world/player. Slot preparation must persist isolated local
    // affinity BEFORE the original native assignment can delete/write a slot.
    bool BindClientLocalAuthority(NativeHostCreation::ClientAuthorityReader,
        NativeHostCreation::PrepareClientSlot,const std::filesystem::path& clientJournalRoot);
    bool ClearClientLocalAuthority();
    bool BeginTrustedClient(DWORD engineThread,const HostCreationRequest&);
    // Dedicated canonical-world process ONLY, called by a local native
    // supervisor after transport/roster creation. Uses original guarded empty
    // slot assignment and original character finalization, with no perks for
    // the non-player worker actor. Never used for a visible player's choices.
    bool BeginTrustedWorldWorker(DWORD engineThread,const HostCreationRequest&,std::function<bool()> captureReady);
    std::optional<creation::Record> PendingLocalCharacter()const;
    // Only after the actual native save has been listed for this ticket.
    bool ConfirmLocalSave(const creation::Record&);
    CreationAuthorityKind AuthorityKind()const noexcept;
    HostCreationPhase Phase()const noexcept;
    bool CanShutdown()const noexcept;
    bool Shutdown();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
