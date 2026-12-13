#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <filesystem>
#include <functional>
#include <string>

namespace stonks::options {
// Actual pinned HkExecuteIt ABI; the SDK's FWCodeEvent alias reverses its tail.
using CodeEvent = FunctionWrapper<bool(YYTK::CInstance*, YYTK::CInstance*,
    YYTK::CCode*, YYTK::RValue*, int)>;
using WorldStep = std::function<bool(CodeEvent&, const std::string&)>;

// Single instance per DLL. Engine methods must run on the engine callback thread.
// Never destroy/unload the module if Shutdown returns false.
class OptionsClock {
public:
    using Log = std::function<void(const std::string&)>;
    OptionsClock(YYTK::YYTKInterface*, Aurie::AurieModule*,
        const std::filesystem::path& gameDirectory, Log);
    OptionsClock(const OptionsClock&) = delete;
    OptionsClock& operator=(const OptionsClock&) = delete;
    ~OptionsClock() = default; // explicit checked Shutdown is required

    // Call for EVERY event, even nested ones, before the root reentrancy guard.
    // If true, original was already called once; root must return immediately.
    bool Lifecycle(CodeEvent&, const std::string& name, bool clockActive);
    // Only at actual o_cursor Step1 (Begin Step), before its original executes.
    void Tick(bool clockActive);
    // Call before other controller handlers. True means consumed/original called.
    bool HandleControl(CodeEvent&, const std::string&, bool clockActive,
        const WorldStep& runClockProbe);
    // Remove every owned hook. Refuse unsafe unload during masked execution or
    // while a native Options UI still relies on our controller reactivation.
    bool CanShutdown() const noexcept;
    bool Shutdown();
    bool Allowed() const { return allowed_; }
    bool HooksReady() const { return installed_; }
    using PressedKeyOverride = std::function<bool(YYTK::CInstance*,int,YYTK::RValue*)>;
    // One local toolbar subscriber shares our keyboard_check_pressed detour.
    // The Options mask always takes precedence; no second hook is installed.
    bool SetPressedKeyOverride(void* expectedSource, PressedKeyOverride);
    bool ClearPressedKeyOverride(const void* expectedSource) noexcept;
    bool PressedKeyOverrideReady(const void* expectedSource) const noexcept;
    bool DispatchPressedKey(YYTK::CInstance*,int,YYTK::RValue*) noexcept;

private:
    YYTK::YYTKInterface* engine_;
    Aurie::AurieModule* module_;
    Log log_;
    PressedKeyOverride pressedKeyOverride_;
    bool allowed_ = false, installed_ = false, installFailed_ = false;
    bool pending_ = false, ownedActivation_ = false, creating_ = false;
    int optionsId_ = -1, controllerId_ = -1;
    DWORD thread_ = 0;
    bool OnThread();
    bool WorldReady();
    bool OptionsAlive();
    bool ReadyController(YYTK::CInstance*);
    YYTK::RValue ActiveControllerId();
    bool ReadyControllerId(const YYTK::RValue&);
    int InstanceId(const YYTK::RValue&);
    int Id(YYTK::CInstance*);
    bool Install();
    bool RemoveHooks();
    void Say(const std::string&);
};
} // namespace stonks::options
