#pragma once
#include "world-owner-process.hpp"
#include "native-session-bridge.hpp"
#include "../actor-initialization/native-multiplayer-profile.hpp"
#include "../client-character/native-multiplayer-load-guard.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
#include <functional>
namespace stonks::worldprocess {
enum class SavedWorldStart {NotLocal,Running,Starting,Rejected};
class NativeWorldSupervisor {
public:
    using ChildInvitation=std::function<std::optional<Invitation>(unsigned)>;
    NativeWorldSupervisor(YYTK::YYTKInterface*,game::NativeSessionBridge&,mpprofile::NativeMultiplayerProfile&,
        unsigned edition,bool parentEnabled,std::unique_ptr<Worker>,ChildInvitation,
        std::function<void(const std::string&)> logger,std::function<std::string(bool)> childSave = {});
    ~NativeWorldSupervisor();
    void SyncWindow(DWORD engineThread)noexcept;
    void Tick(DWORD engineThread,bool (*finishWorld)())noexcept;
    bool SaveCurrentWorld()noexcept;
    SavedWorldStart ResumeForCharacter(const game::SavedPlayerContext&,const clientcharacter::NativeLoadSelection&)noexcept;
    const char* ResumeFailureMessage()const noexcept;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
