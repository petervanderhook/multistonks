#include "options-clock.hpp"
#include <array>
#include <cmath>
#include <limits>
#include <utility>

namespace stonks::options {
using namespace YYTK;
using namespace Aurie;
namespace {
constexpr std::array names {
    "keyboard_check", "keyboard_check_pressed", "keyboard_check_released",
    "keyboard_check_direct", "mouse_check_button", "mouse_check_button_pressed",
    "mouse_check_button_released", "mouse_wheel_up", "mouse_wheel_down",
    "gamepad_button_check", "gamepad_button_check_pressed",
    "gamepad_button_check_released", "gamepad_button_value", "gamepad_axis_value",
    "device_mouse_check_button", "device_mouse_check_button_pressed",
    "device_mouse_check_button_released"
};
struct Hook {
    void* source = nullptr;
    TRoutine original = nullptr;
    std::string identifier;
    bool owned = false;
};
std::array<Hook, names.size()> hooks;
OptionsClock* owner = nullptr;
thread_local unsigned maskDepth = 0;
struct InputMask {
    InputMask() { ++maskDepth; }
    ~InputMask() { --maskDepth; }
    InputMask(const InputMask&) = delete;
    InputMask& operator=(const InputMask&) = delete;
};
template<std::size_t I>
void Query(RValue& result, CInstance* self, CInstance* other, int argc, RValue args[]) {
    if (maskDepth) { result = RValue(0.0); return; }
    if constexpr (I == 1) {
        if (owner && owner->DispatchPressedKey(self, argc, args)) { result = RValue(1.0); return; }
    }
    // A successful installation always publishes a validated trampoline before
    // reactivation. Retain it if hook removal fails so passthrough remains safe.
    if (const auto original = hooks[I].original) original(result, self, other, argc, args);
    else result = RValue(0.0); // fail closed only for an incomplete hook install
}
template<std::size_t... I>
constexpr auto Destinations(std::index_sequence<I...>) {
    return std::array<TRoutine, sizeof...(I)>{ &Query<I>... };
}
constexpr auto destinations = Destinations(std::make_index_sequence<names.size()>{});

bool Executable(void* address) {
    if (!address) return false;
    MEMORY_BASIC_INFORMATION page{};
    if (!VirtualQuery(address, &page, sizeof(page)) || page.State != MEM_COMMIT
        || (page.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    const auto access = page.Protect & 0xff;
    return access == PAGE_EXECUTE || access == PAGE_EXECUTE_READ
        || access == PAGE_EXECUTE_READWRITE || access == PAGE_EXECUTE_WRITECOPY;
}
bool Numeric(const RValue& value) {
    return value.m_Kind == VALUE_REAL || value.m_Kind == VALUE_INT32
        || value.m_Kind == VALUE_INT64 || value.m_Kind == VALUE_BOOL;
}
// The pinned runner's id builtin can return VALUE_REF (typed instance), not
// just a real/int. Convert only this trusted builtin result through the
// runner's INT64_RValue API; never decode its payload or use SDK object layout.
int NativeInstanceNumber(const RValue& id) {
    if (id.m_Kind == VALUE_REF) {
        const auto number = id.ToInt64();
        return number >= 0 && number <= std::numeric_limits<int>::max()
            ? static_cast<int>(number) : -1;
    }
    if (!Numeric(id)) return -1;
    const auto number = id.ToDouble();
    if (!std::isfinite(number) || number < 0 || std::floor(number) != number
        || number > std::numeric_limits<int>::max()) return -1;
    return static_cast<int>(number);
}
bool Step(const std::string& name) {
    return name == "gml_Object_o_control_Step_0"
        || name == "gml_Object_o_control_Step_1"
        || name == "gml_Object_o_control_Step_2";
}
} // namespace

OptionsClock::OptionsClock(YYTKInterface* engine, AurieModule* module,
    const std::filesystem::path& directory, Log log)
    : engine_(engine), module_(module), log_(std::move(log)) {
    // The root creates this adapter only for a supported native clock build.
    // Every activation still requires the live multiplayer ready/clock lease;
    // ordinary singleplayer/title/settings controllers remain native.
    allowed_ = engine_ && module_;
    if (allowed_) Say("available; waiting for ready multiplayer Options Create");
}
void OptionsClock::Say(const std::string& message) {
    if (log_) log_("options_clock " + message);
}
bool OptionsClock::OnThread() {
    const auto current = GetCurrentThreadId();
    if (!thread_) thread_ = current;
    return thread_ == current;
}
bool OptionsClock::WorldReady() {
    if (!engine_->CallBuiltin("variable_global_exists",
        {RValue("stonks_mp_native_world_ready")}).ToBoolean()) return false;
    const auto ready = engine_->CallBuiltin("variable_global_get",
        {RValue("stonks_mp_native_world_ready")});
    return Numeric(ready) && ready.ToDouble() == 1;
}
int OptionsClock::Id(CInstance* self) {
    RValue id;
    if (!self || !AurieSuccess(engine_->GetBuiltin("id", self, NULL_INDEX, id))) return -1;
    return NativeInstanceNumber(id);
}
bool OptionsClock::OptionsAlive() {
    return optionsId_ >= 0 && engine_->CallBuiltin("instance_exists",
        {RValue(optionsId_)}).ToBoolean();
}
RValue OptionsClock::ActiveControllerId() {
    const auto asset = engine_->CallBuiltin("asset_get_index", {RValue("o_control")});
    const auto found = engine_->CallBuiltin("instance_find", {asset, RValue(0)});
    return found;
}
int OptionsClock::InstanceId(const RValue& instance) {
    if (!engine_->CallBuiltin("instance_exists", {instance}).ToBoolean()) return -1;
    const auto id = engine_->CallBuiltin("variable_instance_get", {instance, RValue("id")});
    return NativeInstanceNumber(id);
}
bool OptionsClock::ReadyControllerId(const RValue& instance) {
    if (!WorldReady() || !engine_->CallBuiltin("instance_exists", {instance}).ToBoolean()
        || !engine_->CallBuiltin("variable_instance_exists",
            {instance, RValue("onlyload")}).ToBoolean()) return false;
    const auto replay = engine_->CallBuiltin("variable_instance_get",
        {instance, RValue("onlyload")});
    return Numeric(replay) && std::isfinite(replay.ToDouble()) && replay.ToDouble() < 0;
}
bool OptionsClock::ReadyController(CInstance* control) {
    if (!control || !WorldReady()) return false;
    RValue* replay = nullptr;
    if (!AurieSuccess(engine_->GetInstanceMember(RValue(control), "onlyload", replay))
        || !replay || !Numeric(*replay)) return false;
    const auto value = replay->ToDouble();
    return std::isfinite(value) && value < 0;
}
bool OptionsClock::Install() {
    if (installed_) return true;
    if (installFailed_ || (owner && owner != this)) return false;
    owner = this;
    std::array<void*, names.size()> resolved{};
    // Resolve and validate the whole required surface before changing any code.
    for (std::size_t i = 0; i != names.size(); ++i) {
        if (!AurieSuccess(engine_->GetNamedRoutinePointer(names[i], &resolved[i]))
            || !Executable(resolved[i])) {
            Say(std::string("required input query unavailable: ") + names[i]);
            installFailed_ = true;
            owner = nullptr;
            return false;
        }
    }
    std::size_t count = 0;
    for (std::size_t i = 0; i != names.size(); ++i) {
        bool alias = false;
        for (std::size_t j = 0; j != i; ++j) if (resolved[j] == resolved[i]) alias = true;
        if (alias) continue; // same address, same ABI and zero-result policy
        auto& hook = hooks[i];
        hook.source = resolved[i];
        hook.identifier = "StonksMP.Options.Input." + std::to_string(i);
        void* trampoline = nullptr;
        const auto status = MmCreateHook(module_, hook.identifier, hook.source,
            reinterpret_cast<void*>(destinations[i]), &trampoline);
        const auto present = MmHookExists(module_, hook.identifier);
        hook.owned = AurieSuccess(status) || AurieSuccess(present);
        if (!trampoline && hook.owned) trampoline = MmGetHookTrampoline(module_, hook.identifier);
        hook.original = reinterpret_cast<TRoutine>(trampoline);
        if (!AurieSuccess(status) || !AurieSuccess(present) || !Executable(trampoline)) {
            // Even a partially successful API call is included in rollback.
            Say(std::string("input hook install failed: ") + names[i]);
            installFailed_ = true;
            RemoveHooks();
            return false;
        }
        ++count;
    }
    installed_ = true;
    Say("input hooks ready; logical=" + std::to_string(names.size())
        + " unique=" + std::to_string(count));
    return true;
}
bool OptionsClock::RemoveHooks() {
    bool removed = true;
    for (std::size_t i = hooks.size(); i-- > 0;) {
        auto& hook = hooks[i];
        if (!hook.owned) continue;
        const auto status = MmRemoveHook(module_, hook.identifier);
        // Verify ownership disappearance, not just a status code (Aurie has
        // known misleading success/fallthrough returns in related hook APIs).
        const auto exists = MmHookExists(module_, hook.identifier);
        if ((status != AURIE_SUCCESS && status != AURIE_OBJECT_NOT_FOUND)
            || exists != AURIE_OBJECT_NOT_FOUND) {
            removed = false;
            Say("input hook removal failed; module must remain loaded");
        } else hook = Hook{};
    }
    installed_ = false;
    if (removed) owner = nullptr;
    return removed;
}
bool OptionsClock::SetPressedKeyOverride(void* expectedSource, PressedKeyOverride callback) {
    if (!allowed_ || !OnThread() || !expectedSource || !callback || pressedKeyOverride_) return false;
    void* resolved=nullptr;
    if (!AurieSuccess(engine_->GetNamedRoutinePointer("keyboard_check_pressed", &resolved))
        || resolved!=expectedSource || !Install() || hooks[1].source!=expectedSource
        || !hooks[1].owned || !Executable(hooks[1].original)
        || !AurieSuccess(MmHookExists(module_, hooks[1].identifier))) return false;
    pressedKeyOverride_=std::move(callback);
    return true;
}
bool OptionsClock::PressedKeyOverrideReady(const void* expectedSource) const noexcept {
    return installed_ && pressedKeyOverride_ && hooks[1].source==expectedSource
        && hooks[1].owned && hooks[1].original
        && AurieSuccess(MmHookExists(module_, hooks[1].identifier));
}
bool OptionsClock::ClearPressedKeyOverride(const void* expectedSource) noexcept {
    if (!thread_ || GetCurrentThreadId()!=thread_ || hooks[1].source!=expectedSource) return false;
    pressedKeyOverride_={};return true;
}
bool OptionsClock::DispatchPressedKey(CInstance* self,int argc,RValue* args) noexcept {
    if (maskDepth || !thread_ || GetCurrentThreadId()!=thread_ || !PressedKeyOverrideReady(hooks[1].source)) return false;
    try { return pressedKeyOverride_(self,argc,args); } catch (...) { return false; }
}
bool OptionsClock::Lifecycle(CodeEvent& event, const std::string& name, bool clockActive) {
    if (!allowed_ || !OnThread()) return false;
    if (name == "gml_Object_o_control_Destroy_0" || name == "gml_Object_o_control_CleanUp_0") {
        pending_ = ownedActivation_ = false;
        controllerId_ = -1;
        return false;
    }
    auto* self = std::get<0>(event.Arguments());
    if (name == "gml_Object_o_options_Destroy_0" || name == "gml_Object_o_options_CleanUp_0") {
        if (Id(self) == optionsId_) {
            optionsId_ = controllerId_ = -1;
            pending_ = ownedActivation_ = false;
            Say("native Options close; activation tracking cleared");
        }
        return false; // preserve original Destroy/exit3/settings-save lifecycle
    }
    if (name != "gml_Object_o_options_Create_0" || creating_ || event.CalledOriginal()) return false;
    const auto options = Id(self);
    if (options < 0) { Say("Options Create id conversion rejected; original left native"); return false; }
    creating_ = true;
    struct Leave { bool& value; ~Leave() { value = false; } } leave{creating_};
    // Capture only numeric identity/readiness while controller is STILL ACTIVE.
    // The original deactivates it; never retain a CInstance pointer across that.
    const auto before = clockActive ? ActiveControllerId() : RValue();
    const bool ready = clockActive && ReadyControllerId(before);
    const int controller = ready ? InstanceId(before) : -1;
    Say("Create lease options=" + std::to_string(options)
        + " clock=" + std::to_string(clockActive)
        + " replay_ready=" + std::to_string(ready)
        + " controller=" + std::to_string(controller));
    const bool hooksReady = controller >= 0 && Install();
    event.Call(); // exactly one complete native Create, with no input masking
    ownedActivation_ = false; // native Create just deactivated the controller
    optionsId_ = options;
    pending_ = hooksReady && OptionsAlive();
    controllerId_ = pending_ ? controller : -1;
    if (pending_) Say("controller reactivation queued for next cursor Begin Step");
    return true;
}
void OptionsClock::Tick(bool clockActive) {
    if (!allowed_ || !OnThread()) return;
    if (!OptionsAlive()) {
        optionsId_ = controllerId_ = -1;
        pending_ = ownedActivation_ = false;
        return;
    }
    if (!clockActive || !WorldReady() || !installed_) {
        pending_ = false;
        if (ownedActivation_) {
            const auto asset = engine_->CallBuiltin("asset_get_index", {RValue("o_control")});
            engine_->CallBuiltin("instance_deactivate_object", {asset});
            ownedActivation_ = false;
            Say("probe inactive/not ready; restored native controller deactivation");
        }
        return;
    }
    if (!pending_) return;
    pending_ = false;
    const auto asset = engine_->CallBuiltin("asset_get_index", {RValue("o_control")});
    engine_->CallBuiltin("instance_activate_object", {asset});
    // Re-resolve active state after activation; no cached inactive pointer used.
    const auto current = ActiveControllerId();
    if (!ReadyControllerId(current) || InstanceId(current) != controllerId_) {
        engine_->CallBuiltin("instance_deactivate_object", {asset});
        Say("reactivation validation failed; native deactivation restored");
        return;
    }
    ownedActivation_ = true;
    Say("controller active through native scheduler; Options keeps its input");
}
bool OptionsClock::HandleControl(CodeEvent& event, const std::string& name,
    bool clockActive, const WorldStep& runClockProbe) {
    if (!allowed_ || !installed_ || !ownedActivation_ || !clockActive || !OnThread()) return false;
    if (!Step(name) && !name.starts_with("gml_Object_o_control_Draw_")) return false;
    auto* self = std::get<0>(event.Arguments());
    if (!OptionsAlive() || Id(self) != controllerId_ || !ReadyController(self)) return false;
    if (name.starts_with("gml_Object_o_control_Draw_")) { event.Override(true); return true; }
    if (event.CalledOriginal()) return true;
    InputMask mask; // engine input arrays/held states are NEVER modified
    if (name == "gml_Object_o_control_Step_0" && runClockProbe
        && !runClockProbe(event, name)) {
        // A ready lease lost during dispatch must not fall through to an
        // independently advancing original Step (including ordered guest days).
        event.Override(true);
        return true;
    }
    // Force execution while the mask is alive. SDK must not auto-call afterward.
    if (!event.CalledOriginal()) event.Call();
    return true;
}
bool OptionsClock::CanShutdown() const noexcept {
    return !maskDepth && !creating_ && !ownedActivation_
        && (owner != this || !thread_ || thread_ == GetCurrentThreadId());
}
bool OptionsClock::Shutdown() {
    if (!CanShutdown()) {
        Say("shutdown refused: close Options and use the engine thread");
        return false;
    }
    allowed_ = false;
    pending_ = false;
    const bool removed = owner == this ? RemoveHooks() : true;
    if (removed) Say("input hooks removed");
    return removed;
}
} // namespace stonks::options
