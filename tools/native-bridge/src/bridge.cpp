// Build-guarded development bridge. Network sessions require an explicit local
// flag plus a Host/Join command; the current integration binds host to loopback.
#include <YYToolkit/YYTK_Shared.hpp>
#include "native-session-bridge.hpp"
#include "../options/options-clock.hpp"
#include "../actor-guards/actor-guards.hpp"
#include "../quote-probe/native-quote-probe.hpp"
#include "../actor-initialization/native-fresh-capture.hpp"
#include "../clock-rate/native-clock-rate.hpp"
#include "../day-transition/transition-timing.hpp"
#include "../day-transition/native-daily-stages.hpp"
#include "../day-transition/native-dim-policy.hpp"
#include "../title-menu/native-title-menu.hpp"
#include "../topbar/native-topbar.hpp"
#include "speed-policy.generated.hpp"
#include <bcrypt.h>
#include <array>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <stdexcept>

using namespace Aurie;
using namespace YYTK;
namespace fs = std::filesystem;

namespace {
struct Build {
    const char* edition;
    const char* version;
    const char* codeHash;
    const char* dataHash;
    uint32_t cityClockBranch;
    uint32_t outgoingDayBranch;
    const stonks::native_patches::Patch* speedPolicy;
    std::size_t speedPolicyCount;
};
constexpr Build builds[] = {
    {"Steam", "0.11.0.4", "7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8",
     "e2a4a9eca706c5894617b744917ac27d9edbeb25137beda3491b93a3fc1ff634", 0x1c395ef, 0x8cbdd9,
     stonks::native_patches::steamSpeed.data(),stonks::native_patches::steamSpeed.size()},
    {"GOG", "0.11.0.3", "c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159",
     "c1b71a7c06cb69a9d6ebaf586264e4158a46f9290c630ed5460c143f1c058580", 0x1c0644f, 0x8be7f9,
     stonks::native_patches::gogSpeed.data(),stonks::native_patches::gogSpeed.size()}
};
YYTKInterface* engine = nullptr;
fs::path gameDirectory;
const Build* currentBuild = nullptr;
DWORD engineThread = 0;
ULONGLONG nextProbe = 0;
bool engineReadsDisabled = false;
thread_local bool insideCallback = false;
std::set<std::string> seenEvents;
AurieModule* toolkitModule = nullptr;
bool toolkitErrorHookDisabled = false;
bool clockProbeAllowed = false;
bool clockProbeActive = false;
bool clockProbeKeyDown = false;
bool developmentGatesPatched = false;
bool newsDispatchReported = false;
bool newsConversionReported = false;
std::unique_ptr<stonks::game::NativeSessionBridge> nativeSession;
std::unique_ptr<stonks::options::OptionsClock> optionsClock;
std::unique_ptr<stonks::actors::ActorGuards> actorGuards;
std::unique_ptr<stonks::quoteprobe::NativeQuoteProbe> quoteProbe;
std::unique_ptr<stonks::initialization::NativeFreshCapture> freshCapture;
std::unique_ptr<stonks::clockrate::NativeClockRate> worldClockRate;
std::array<unsigned char,16> freshSession{};
bool freshArmAttempted = false;
bool freshPersistenceAttempted = false;
bool nativeClockOwned = false;
uint64_t worldSteps = 0;
uint64_t settlementEvents = 0;
std::string lastWorldDate;
int64_t activeBarId = -1;
double barEntryDay = 0;
stonks::timing::Profiler transitionTiming;
std::unique_ptr<stonks::timing::NativeDailyStages> dailyStages;
std::unique_ptr<stonks::timing::NativeDimPolicy> nativeDimPolicy;
std::unique_ptr<stonks::titlemenu::NativeTitleMenu> nativeTitleMenu;
std::unique_ptr<stonks::topbar::NativeTopbar> nativeTopbar;
bool topbarUiReady = false;
std::string uiRoomName;

void Log(const std::string& message) {
    DbgPrint("[STONKS MP] %s", message.c_str());
    std::ofstream(gameDirectory / "native-bridge.log", std::ios::app)
        << GetTickCount64() << " " << message << '\n';
}

void FlushDevelopmentLog() {
    stonks::timing::Scope timing(transitionTiming,stonks::timing::Category::FlushLog);
    if (!clockProbeAllowed) return;
    CInstance* global = nullptr;
    if (!AurieSuccess(engine->GetGlobalInstance(&global)) || !global) return;
    RValue* queue = nullptr;
    if (!AurieSuccess(engine->GetInstanceMember(RValue(global), "stonks_mp_native_log", queue))
        || !queue || queue->m_Kind != VALUE_STRING) return;
    auto messages = queue->ToString();
    if (messages.empty()) return;
    *queue = RValue("");
    if (messages.size() > 131072) messages.erase(0, messages.size() - 131072);
    Log("mod " + messages);
}

bool PatchBranch(uint32_t rva, unsigned char original, unsigned char displacement, bool enable) {
    auto* address = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr)) + rva;
    const unsigned char expected = enable ? original : 0xeb;
    const unsigned char desired = enable ? 0xeb : original;
    if (address[0] != expected || address[1] != displacement) return false;
    DWORD previous = 0;
    if (!VirtualProtect(address, 2, PAGE_EXECUTE_READWRITE, &previous)) return false;
    // The displacement is unchanged; only the one-byte condition changes.
    *static_cast<volatile unsigned char*>(address) = desired;
    FlushInstructionCache(GetCurrentProcess(), address, 2);
    DWORD ignored = 0;
    if (!VirtualProtect(address, 2, previous, &ignored)) {
        Log("Could not restore native branch page protection");
    }
    return address[0] == desired && address[1] == displacement;
}

bool WriteSpeedPatch(const stonks::native_patches::Patch& patch, bool enable) {
    auto* address = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr)) + patch.rva;
    const auto& expected = enable ? patch.original : patch.replacement;
    const auto& desired = enable ? patch.replacement : patch.original;
    if (std::memcmp(address,expected.data(),patch.size) != 0) return false;
    DWORD protection = 0;
    if (!VirtualProtect(address,patch.size,PAGE_EXECUTE_READWRITE,&protection)) return false;
    std::memcpy(address,desired.data(),patch.size);
    FlushInstructionCache(GetCurrentProcess(),address,patch.size);
    DWORD ignored = 0;
    if (!VirtualProtect(address,patch.size,protection,&ignored)) Log("Could not restore speed-policy page protection");
    return std::memcmp(address,desired.data(),patch.size) == 0;
}

bool SetSpeedPolicy(bool enable) {
    if (!currentBuild) return false;
    const auto base = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    // Preflight the complete surface before changing the first instruction.
    for (std::size_t i = 0; i < currentBuild->speedPolicyCount; ++i) {
        const auto& patch = currentBuild->speedPolicy[i];
        const auto& expected = enable ? patch.original : patch.replacement;
        if (patch.size < 5 || patch.size > 6 || std::memcmp(base+patch.rva,expected.data(),patch.size) != 0)
            return false;
    }
    std::size_t changed = 0;
    for (; changed < currentBuild->speedPolicyCount; ++changed) {
        if (!WriteSpeedPatch(currentBuild->speedPolicy[changed],enable)) {
            while (changed) {
                --changed;
                if (!WriteSpeedPatch(currentBuild->speedPolicy[changed],!enable))
                    Log("Speed policy rollback verification failed");
            }
            return false;
        }
    }
    return true;
}

bool SetDevelopmentGates(bool enable) {
    if (developmentGatesPatched == enable) return true;
    if (!currentBuild) return false;
    if (!PatchBranch(currentBuild->cityClockBranch, 0x75, 0x52, enable)) return false;
    if (!PatchBranch(currentBuild->outgoingDayBranch, 0x74, 0x08, enable)) {
        PatchBranch(currentBuild->cityClockBranch, 0x75, 0x52, !enable);
        return false;
    }
    if (!SetSpeedPolicy(enable)) {
        PatchBranch(currentBuild->outgoingDayBranch,0x74,0x08,!enable);
        PatchBranch(currentBuild->cityClockBranch,0x75,0x52,!enable);
        return false;
    }
    if (nativeTopbar && ((enable && !nativeTopbar->Install()) || !nativeTopbar->Apply(enable))) {
        SetSpeedPolicy(!enable);
        PatchBranch(currentBuild->outgoingDayBranch,0x74,0x08,!enable);
        PatchBranch(currentBuild->cityClockBranch,0x75,0x52,!enable);
        return false;
    }
    developmentGatesPatched = enable;
    topbarUiReady = false;
    if (engine && GetCurrentThreadId() == engineThread) {
        engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_speed_controls_suppressed"),RValue(enable ? 1.0 : 0.0)});
        engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_topbar_ready"),
            RValue(0.0)});
    }
    Log(std::string("Native speed controls and their input ") + (enable ? "suppressed" : "restored"));
    Log(std::string("Verified native city clock / daily outing gates ") + (enable ? "enabled" : "restored"));
    return true;
}

// Hash on-disk bytes, not relocated process memory. Aurie's added PE section does
// not alter .text, allowing the same guard after installation at another path.
std::string HashRange(std::ifstream& file, uint64_t offset, uint64_t length) {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    auto check = [](NTSTATUS status) { if (status < 0) throw std::runtime_error("SHA-256 failed"); };
    try {
        check(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0));
        check(BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0));
        file.seekg(static_cast<std::streamoff>(offset));
        std::array<char, 32768> bytes;
        while (length) {
            const auto count = static_cast<std::streamsize>(std::min<uint64_t>(length, bytes.size()));
            if (!file.read(bytes.data(), count)) throw std::runtime_error("Short file read");
            check(BCryptHashData(hash, reinterpret_cast<PUCHAR>(bytes.data()), static_cast<ULONG>(count), 0));
            length -= count;
        }
        std::array<unsigned char, 32> digest;
        check(BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0));
        BCryptDestroyHash(hash); hash = nullptr;
        BCryptCloseAlgorithmProvider(algorithm, 0); algorithm = nullptr;
        std::ostringstream text;
        for (auto byte : digest) text << std::hex << std::setfill('0') << std::setw(2) << unsigned(byte);
        return text.str();
    } catch (...) {
        if (hash) BCryptDestroyHash(hash);
        if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
        throw;
    }
}

std::string HashData(const fs::path& path) {
    const auto size = fs::file_size(path);
    if (size > 64 * 1024 * 1024) throw std::runtime_error("Unexpected data size");
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open game data");
    return HashRange(file, 0, size);
}

std::string HashCode(const fs::path& path) {
    const auto size = fs::file_size(path);
    std::ifstream file(path, std::ios::binary);
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!file.read(reinterpret_cast<char*>(&dos), sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE
        || dos.e_lfanew < 0 || uint64_t(dos.e_lfanew) + sizeof(nt) > size)
        throw std::runtime_error("Invalid executable header");
    file.seekg(dos.e_lfanew);
    if (!file.read(reinterpret_cast<char*>(&nt), sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE
        || nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 || nt.FileHeader.NumberOfSections > 64)
        throw std::runtime_error("Unsupported executable format");
    file.seekg(uint64_t(dos.e_lfanew) + 4 + sizeof(IMAGE_FILE_HEADER) + nt.FileHeader.SizeOfOptionalHeader);
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER section{};
        if (!file.read(reinterpret_cast<char*>(&section), sizeof(section))) break;
        if (memcmp(section.Name, ".text\0\0\0", 8) != 0) continue;
        if (uint64_t(section.PointerToRawData) + section.SizeOfRawData > size)
            throw std::runtime_error("Invalid code section");
        return HashRange(file, section.PointerToRawData, section.SizeOfRawData);
    }
    throw std::runtime_error("Missing code section");
}

bool VerifySpeedPolicyFile(const fs::path& path, const Build& build) {
    std::ifstream file(path,std::ios::binary);
    IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS64 nt{};
    if (!file.read(reinterpret_cast<char*>(&dos),sizeof(dos))) return false;
    file.seekg(dos.e_lfanew);
    if (!file.read(reinterpret_cast<char*>(&nt),sizeof(nt))
        || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;
    file.seekg(std::uint64_t(dos.e_lfanew)+4+sizeof(IMAGE_FILE_HEADER)+nt.FileHeader.SizeOfOptionalHeader);
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER section{};
        if (!file.read(reinterpret_cast<char*>(&section),sizeof(section))) return false;
        if (std::memcmp(section.Name,".text\0\0\0",8) != 0) continue;
        for (std::size_t j = 0; j < build.speedPolicyCount; ++j) {
            const auto& patch = build.speedPolicy[j];
            if (patch.rva < section.VirtualAddress || patch.size < 5 || patch.size > 6
                || std::uint64_t(patch.rva)+patch.size > std::uint64_t(section.VirtualAddress)+section.SizeOfRawData)
                return false;
            std::array<unsigned char,6> original{};
            file.seekg(std::uint64_t(section.PointerToRawData)+patch.rva-section.VirtualAddress);
            if (!file.read(reinterpret_cast<char*>(original.data()),patch.size)
                || std::memcmp(original.data(),patch.original.data(),patch.size) != 0) return false;
        }
        return true;
    }
    return false;
}

const Build* DetectBuild(const fs::path& executable) {
    const auto code = HashCode(executable);
    const auto data = HashData(executable.parent_path() / "data.win");
    for (const auto& build : builds) if (code == build.codeHash && data == build.dataHash
        && VerifySpeedPolicyFile(executable,build)) return &build;
    return nullptr;
}

bool ErrorEntryMatchesNative(const fs::path& executable) {
    const auto address = reinterpret_cast<uintptr_t>(engine->GetRunnerInterface().YYError);
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (address < base || address - base > UINT32_MAX) return false;
    const auto rva = static_cast<uint32_t>(address - base);
    std::ifstream file(executable, std::ios::binary);
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!file.read(reinterpret_cast<char*>(&dos), sizeof(dos))) return false;
    file.seekg(dos.e_lfanew);
    if (!file.read(reinterpret_cast<char*>(&nt), sizeof(nt))) return false;
    file.seekg(uint64_t(dos.e_lfanew) + 4 + sizeof(IMAGE_FILE_HEADER) + nt.FileHeader.SizeOfOptionalHeader);
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER section{};
        if (!file.read(reinterpret_cast<char*>(&section), sizeof(section))) return false;
        if (memcmp(section.Name, ".text\0\0\0", 8) != 0 || rva < section.VirtualAddress
            || uint64_t(rva) + 16 > uint64_t(section.VirtualAddress) + section.SizeOfRawData) continue;
        std::array<unsigned char, 16> original{};
        file.seekg(uint64_t(section.PointerToRawData) + rva - section.VirtualAddress);
        if (!file.read(reinterpret_cast<char*>(original.data()), original.size())) return false;
        return memcmp(reinterpret_cast<const void*>(address), original.data(), original.size()) == 0;
    }
    return false;
}

std::string Member(CInstance* instance, const char* name) {
    if (!instance) return "unavailable";
    RValue* value = nullptr;
    const auto status = engine->GetInstanceMember(RValue(instance), name, value);
    if (!AurieSuccess(status) || !value) return "unavailable";
    // Diagnostics only: no player balances, portfolios or credentials.
    if (value->m_Kind != VALUE_REAL && value->m_Kind != VALUE_INT32
        && value->m_Kind != VALUE_INT64 && value->m_Kind != VALUE_BOOL) return "non-numeric";
    return value->ToString();
}

RValue* NumberRef(CInstance* instance, const char* name) {
    if (!instance) return nullptr;
    RValue* value = nullptr;
    if (!AurieSuccess(engine->GetInstanceMember(RValue(instance), name, value)) || !value) return nullptr;
    return value->m_Kind == VALUE_REAL || value->m_Kind == VALUE_INT32
        || value->m_Kind == VALUE_INT64 || value->m_Kind == VALUE_BOOL ? value : nullptr;
}

class ScopedNumber {
    RValue* target;
    RValue original;
    double temporary;
public:
    ScopedNumber(RValue* target, double temporary) : target(target), temporary(temporary) {
        if (target) { original = *target; *target = RValue(temporary); }
    }
    ~ScopedNumber() {
        // Keep a new UI pause written by the native event; otherwise restore
        // the local UI's original state after its complete world step.
        if (target && target->IsNumberConvertible() && target->ToDouble() == temporary) *target = original;
    }
};

void ReadEngineState(const std::string& eventName, CInstance* context) {
    RValue room;
    const auto roomStatus = engine->GetBuiltin("room", nullptr, NULL_INDEX, room);
    auto width = engine->CallBuiltin("window_get_width", {});
    auto height = engine->CallBuiltin("window_get_height", {});
    CInstance* global = nullptr;
    const auto globalStatus = engine->GetGlobalInstance(&global);
    const RValue controlName("o_control");
    const auto controlAsset = engine->CallBuiltin("asset_get_index", {controlName});
    const auto controlId = engine->CallBuiltin("instance_find", {controlAsset, RValue(0)});
    // Use the actual engine callback's self for the controller. This avoids
    // relying on a CRoom/CInstance member layout merely to locate that instance.
    CInstance* control = eventName.starts_with("gml_Object_o_control_") ? context : nullptr;
    if (!control && controlId.m_Kind == VALUE_OBJECT) control = controlId.ToInstance();
    RValue directory;
    engine->GetBuiltin("working_directory", nullptr, NULL_INDEX, directory);
    std::ostringstream message;
    message << "engine_probe edition=" << currentBuild->edition << " version=" << currentBuild->version
        << " thread=" << engineThread << " event=" << eventName
        << " window=" << width.ToInt32() << 'x' << height.ToInt32()
        << " room_status=" << AurieStatusToString(roomStatus)
        << " room=" << (AurieSuccess(roomStatus) ? room.ToString() : "unavailable")
        << " global_status=" << AurieStatusToString(globalStatus)
        << " working_directory=" << directory.ToString()
        << " asset_argument=" << controlName.ToString() << " argument_kind=" << controlName.m_Kind
        << " control_asset=" << controlAsset.ToString() << " asset_kind=" << controlAsset.m_Kind
        << " control_id=" << controlId.ToString() << " id_kind=" << controlId.m_Kind
        << " tab=" << Member(global, "vybrano") << " stop=" << Member(global, "stop")
        << " stoptime=" << Member(global, "stoptime")
        << " control=" << (control ? "present" : "absent")
        << " speed=" << Member(control, "time_speed")
        << " date=" << Member(control, "mydatetime") << " timer=" << Member(control, "timer");
    Log(message.str());
}

// v5.0.0c's FWCodeEvent alias has its last two parameters reversed. This is the
// exact wrapper signature in the pinned Hooks.cpp::HkExecuteIt implementation.
using EngineCodeEvent = FunctionWrapper<bool(CInstance*, CInstance*, CCode*, RValue*, int)>;

bool CaptureNewsBeforeDraw(EngineCodeEvent& event, const std::string& eventName) {
    const bool initialized = eventName == "gml_Object_o_window_q_Alarm_4";
    const bool drawing = eventName == "gml_Object_o_window_q_Draw_73";
    if (!clockProbeActive || (!initialized && !drawing)) return false;
    auto* self = std::get<0>(event.Arguments());
    RValue id;
    if (!self || !AurieSuccess(engine->GetBuiltin("id", self, NULL_INDEX, id))) return false;
    if (initialized) {
        // Alarm3 rebuilds title/text; Alarm4 applies notification filtering.
        // Preserve both originals before copying any content into News.
        if (!event.CalledOriginal()) event.Call();
        if (!engine->CallBuiltin("instance_exists", {id}).ToBoolean()) return true;
        engine->CallBuiltin("variable_instance_set", {id, RValue("mp_news_ready"), RValue(true)});
    } else {
        if (engine->CallBuiltin("variable_instance_exists", {id, RValue("mp_news_dispatched")}).ToBoolean()
            && engine->CallBuiltin("variable_instance_get", {id, RValue("mp_news_dispatched")}).ToBoolean()) return false;
        // A popup may already be open when F10 enables this experiment.
        // Native Draw_73 itself waits until timer>=5, after both alarms.
        const auto* timer = NumberRef(self, "timer");
        if (!timer || timer->ToDouble() < 5) return false;
        engine->CallBuiltin("variable_instance_set", {id, RValue("mp_news_ready"), RValue(true)});
    }
    engine->CallBuiltin("variable_instance_set", {id, RValue("mp_news_dispatched"), RValue(true)});
    CInstance* stableContext = nullptr;
    if (!AurieSuccess(engine->GetGlobalInstance(&stableContext)) || !stableContext) return initialized;
    RValue result;
    // mods_call_event's second argument REBINDS Catspeak Self. It is not
    // payload. A popup may be destroyed by conversion, so never bind to it.
    auto status = engine->CallGameScriptEx(result, "gml_Script_mods_call_event",
        stableContext, stableContext, {RValue("mp_window_before_draw"), RValue(stableContext)});
    if (status == AURIE_OBJECT_NOT_FOUND) {
        status = engine->CallGameScriptEx(result, "mods_call_event",
            stableContext, stableContext, {RValue("mp_window_before_draw"), RValue(stableContext)});
    }
    if (!newsDispatchReported) {
        newsDispatchReported = true;
        Log(std::string("Initialized News callback dispatch: ") + AurieStatusToString(status));
    }
    if (!AurieSuccess(status)) return initialized;
    // Only a popup actually consumed by the mod's allowlist loses its draw.
    // Never touch Self after its native Destroy/CleanUp path has run.
    const auto exists = engine->CallBuiltin("instance_exists", {id});
    if (!exists.ToBoolean() && !newsConversionReported) {
        newsConversionReported = true;
        Log("News bridge consumed initialized notification before its native dimming draw");
    }
    if (drawing && !exists.ToBoolean()) {
        event.Override(true);
        return true;
    }
    return initialized;
}

bool RunBarVisit(EngineCodeEvent& event, const std::string& eventName) {
    if (!clockProbeActive || eventName != "gml_Object_o_bar_Step_0") return false;
    auto* bar = std::get<0>(event.Arguments());
    RValue id;
    if (!bar || !AurieSuccess(engine->GetBuiltin("id", bar, NULL_INDEX, id))) return false;
    const auto controlAsset = engine->CallBuiltin("asset_get_index", {RValue("o_control")});
    const auto control = engine->CallBuiltin("instance_find", {controlAsset, RValue(0)});
    if (!engine->CallBuiltin("instance_exists", {control}).ToBoolean()) return false;
    auto read = [&](const char* field) { return engine->CallBuiltin("variable_instance_get", {control, RValue(field)}); };
    auto write = [&](const char* field, const RValue& value) {
        engine->CallBuiltin("variable_instance_set", {control, RValue(field), value});
    };
    const auto date = read("mydatetime");
    const auto previousTimer = read("timer");
    if (!date.IsNumberConvertible() || !previousTimer.IsNumberConvertible()) return false;
    const double day = std::floor(date.ToDouble());
        if (activeBarId != id.ToInt64()) {
            activeBarId = id.ToInt64();
            barEntryDay = day;
            Log("bar_visit started; normal-speed exit at next calendar day");
        }
        if (day > barEntryDay) {
            activeBarId = -1;
            // Preserve native Destroy: charges, reservation cleanup and hooks.
            engine->CallBuiltin("instance_destroy", {id});
            write("vybr", RValue(1.0));
            event.Override(true);
            Log("bar_visit ended at next day; returning Home");
            return true;
        }
        const double previousDate = date.ToDouble();
        if (!event.CalledOriginal()) event.Call();
        if (!engine->CallBuiltin("instance_exists", {control}).ToBoolean()) return true;
        // The bar's independent +0.5 write must not accelerate the canonical
        // controller. Do not undo an unexpected calendar/timer transition.
        if (read("mydatetime").ToDouble() == previousDate
            && std::abs(read("timer").ToDouble() - previousTimer.ToDouble() - 0.5) < 1e-9) {
            write("timer", previousTimer);
        }
        write("time_speed", RValue(2.0));
        write("time_speed_now", RValue(2.0));
    return true;
}

bool DrawWithoutKnownNewsDim(EngineCodeEvent& event,const std::string& eventName) {
    if (!clockProbeActive || eventName!="gml_Object_o_control_Draw_0"
        || !nativeDimPolicy || !nativeDimPolicy->Installed()) return false;
    bool suppress=false;
    auto* control=std::get<0>(event.Arguments());
    CInstance* global=nullptr;
    if (AurieSuccess(engine->GetGlobalInstance(&global)) && global) {
        engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_hide_legacy_dim"),RValue(0.0)});
        auto* replay=NumberRef(control,"onlyload");
        auto* ready=NumberRef(global,"stonks_mp_native_world_ready");
        if (replay && std::isfinite(replay->ToDouble()) && replay->ToDouble()<0
            && ready && ready->ToDouble()==1) {
            RValue result;
            const auto status=engine->CallGameScriptEx(result,"gml_Script_mods_call_event",global,global,
                {RValue("mp_legacy_dim_policy"),RValue(global)});
            auto* allowed=NumberRef(global,"stonks_mp_hide_legacy_dim");
            suppress=AurieSuccess(status) && allowed && allowed->ToDouble()==1;
        }
    }
    stonks::timing::DimDrawScope dim(nativeDimPolicy.get(),suppress);
    if (!event.CalledOriginal()) event.Call();
    return true;
}

bool RunClockProbe(EngineCodeEvent& event, const std::string& eventName) {
    if (!clockProbeActive || eventName != "gml_Object_o_control_Step_0") return false;
    auto* control = std::get<0>(event.Arguments());
    CInstance* global = nullptr;
    if (!AurieSuccess(engine->GetGlobalInstance(&global)) || !global) return false;
    auto* date = NumberRef(control, "mydatetime");
    auto* timer = NumberRef(control, "timer");
    auto* replay = NumberRef(control, "onlyload");
    auto* bankrupt = NumberRef(global, "totalbankrupt");
    // startgame2 is a one-shot forced settlement flag, reset to zero by
    // Other10. Loading/creation readiness comes from the completed lifecycle
    // callbacks instead; never force the loading controller's clock.
    // Native loadgame also reconstructs days after its save-load callback.
    // Leave that replay entirely to the game's original loading path.
    if (!date || !timer || !replay || !std::isfinite(date->ToDouble())
        || !std::isfinite(timer->ToDouble()) || !std::isfinite(replay->ToDouble())
        || replay->ToDouble() >= 0
        || !bankrupt || bankrupt->ToDouble() != 0) return false;
    if (!engine->CallBuiltin("variable_global_exists", {RValue("stonks_mp_native_world_ready")}).ToBoolean())
        return false;
    const auto ready = engine->CallBuiltin("variable_global_get", {RValue("stonks_mp_native_world_ready")});
    if (!ready.IsNumberConvertible() || ready.ToDouble() != 1) return false;
    // A native fresh creation mints all approved nonspendable records at its
    // verified completion callback. Ordinary world progress closes that epoch;
    // replay never reaches this ready/onlyload<0 boundary.
    if (freshCapture) freshCapture->Invalidate();
    if (dailyStages && dailyStages->Allowed() && !dailyStages->Installed()) dailyStages->Install(engineThread);
    if (nativeDimPolicy && !nativeDimPolicy->Installed()) nativeDimPolicy->Install(engineThread);
    if (auto* speed = NumberRef(control, "time_speed")) *speed = RValue(2.0);
    if (auto* speed = NumberRef(control, "time_speed_now")) *speed = RValue(2.0);
    if (!worldClockRate || !worldClockRate->Enter(engineThread)) {
        clockProbeActive=false;
        if (nativeSession && nativeClockOwned) nativeSession->Stop();
        SetDevelopmentGates(false);
        Log("World clock override disabled: requested rate unavailable");
        return false;
    }
    struct RateScope {~RateScope(){worldClockRate->Leave();}} rateScope;
    auto* tab = NumberRef(global, "vybrano");
    RValue* gatedTab = nullptr;
    if (tab && (tab->ToDouble() == 4 || tab->ToDouble() == 5 || tab->ToDouble() == 31)) gatedTab = tab;
    {
        ScopedNumber stop(NumberRef(global, "stop"), 0);
        ScopedNumber stopTime(NumberRef(global, "stoptime"), 0);
        // The native timer has a separate windowopen==0 guard even after
        // the surrounding stop/stoptime world-update gates are satisfied.
        ScopedNumber windowOpen(NumberRef(global, "windowopen"), 0);
        ScopedNumber worldTab(gatedTab, 0);
        // Execute the actual complete controller Step once. Calendar changes,
        // daily effects and settlement remain in their native order.
        if (!event.CalledOriginal()) {
            stonks::timing::Scope timing(transitionTiming,stonks::timing::Category::WorldStep);
            event.Call();
        }
    }
    ++worldSteps;
    const auto currentDate = Member(control, "mydatetime");
    if (currentDate != lastWorldDate) {
        lastWorldDate = currentDate;
        Log("clock_probe date=" + currentDate + " steps=" + std::to_string(worldSteps)
            + " settlement_events=" + std::to_string(settlementEvents)
            + " scaled_steps=" + std::to_string(worldClockRate->ScaledSteps()) + " rate=0.6"
            + " local_tab=" + Member(global, "vybrano")
            + " local_stop=" + Member(global, "stop") + " local_stoptime=" + Member(global, "stoptime"));
    }
    return true;
}

void OnCode(EngineCodeEvent& event) {
    if (engineReadsDisabled) return;
    if (insideCallback) {
        // Native world Step can dispatch its settlement as a nested event.
        // Count that dispatch without recursively probing or advancing it.
        const auto nestedCode = std::get<2>(event.Arguments());
        const auto nestedName = nestedCode ? nestedCode->GetName() : nullptr;
        if (nestedName && optionsClock && optionsClock->Lifecycle(event,
            std::string(nestedName,strnlen(nestedName,180)),clockProbeActive)) return;
        if (nestedName && strcmp(nestedName, "gml_Object_o_control_Other_10") == 0) {
            ++settlementEvents;
            stonks::timing::Scope timing(transitionTiming,stonks::timing::Category::Settlement);
            stonks::timing::SettlementStages stages(dailyStages.get());
            if (!event.CalledOriginal()) event.Call();
        }
        return;
    }
    insideCallback = true;
    struct Leave { ~Leave() { insideCallback = false; } } leave;
    const auto thread = GetCurrentThreadId();
    if (!engineThread) engineThread = thread;
    if (thread != engineThread) {
        engineReadsDisabled = true;
        Log("Engine callback changed threads; probe disabled");
        return;
    }
    const auto code = std::get<2>(event.Arguments());
    const char* name = code ? code->GetName() : nullptr;
    if (!name) return;
    const std::string eventName(name, strnlen(name, 180));
    // Custom multiplayer screens own title input and draw. Keep the native
    // menu from reacting behind them, including gamepad paths, without masking
    // any gameplay/controller event. Draw setup in the native world pass so
    // its boxes and text receive the same CRT filter as the original menu.
    if (eventName=="gml_Object_o_pc_menu_Step_0" || eventName=="gml_Object_o_pc_menu_Draw_0") {
        CInstance* global=nullptr;
        if (AurieSuccess(engine->GetGlobalInstance(&global)) && global) {
            auto* custom=NumberRef(global,"stonks_mp_custom_title_open");
            if (custom && custom->ToDouble()==1) {
                const auto controller=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
                if (engine->CallBuiltin("instance_number",{controller}).ToDouble()==0) {
                    if (eventName=="gml_Object_o_pc_menu_Draw_0") {
                        RValue result;
                        engine->CallGameScriptEx(result,"gml_Script_mods_call_event",global,global,
                            {RValue("mp_setup_world_draw"),RValue(global)});
                    }
                    event.Override(true);
                    return;
                }
            }
        }
    }
    if (eventName=="gml_Object_o_pc_menu_Draw_0" && nativeTitleMenu) {
        stonks::titlemenu::MenuDrawScope menu(nativeTitleMenu.get(),std::get<0>(event.Arguments()),engineThread);
        if (!event.CalledOriginal()) event.Call();
        return;
    }
    if (eventName=="gml_Object_o_control_Draw_73" && nativeTopbar
        && nativeTopbar->BeginDraw(name,std::get<0>(event.Arguments()),clockProbeActive)) {
        const auto shiftedBefore=nativeTopbar->ShiftedCalls();
        {
            struct EndTopbar { stonks::topbar::NativeTopbar* value; ~EndTopbar(){value->EndDraw();} } end{nativeTopbar.get()};
            if (!event.CalledOriginal()) event.Call();
        }
        CInstance* global=nullptr;
        if (AurieSuccess(engine->GetGlobalInstance(&global)) && global) {
            const bool shiftedPair=nativeTopbar->Ready() && nativeTopbar->ShiftedCalls()-shiftedBefore==2;
            if (shiftedPair!=topbarUiReady) {
                topbarUiReady=shiftedPair;
                engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_topbar_ready"),
                    RValue(topbarUiReady ? 1.0 : 0.0)});
            }
            RValue result;
            engine->CallGameScriptEx(result,"gml_Script_mods_call_event",global,global,
                {RValue("mp_topbar_draw"),RValue(global)});
        }
        return;
    }
    if (optionsClock && optionsClock->Lifecycle(event,eventName,clockProbeActive)) return;
    if (nativeSession && (eventName == "gml_Object_o_cursor_Draw_64"
        || eventName == "gml_Object_obj_OLDTVFilter_PresetBase_Draw_64")) {
        // The CRT filter's later GUI pass can cover earlier GUI drawing.
        // Draw after that pass when present; otherwise use the cursor GUI.
        if (!event.CalledOriginal()) event.Call();
        if (eventName == "gml_Object_o_cursor_Draw_64") {
            const auto filter = engine->CallBuiltin("asset_get_index", {RValue("obj_OLDTVFilter_PresetBase")});
            if (engine->CallBuiltin("instance_exists", {filter}).ToBoolean()) return;
        }
        const auto title = engine->CallBuiltin("asset_get_index", {RValue("o_pc_menu")});
        if (engine->CallBuiltin("instance_exists", {title}).ToBoolean()) {
            CInstance* global = nullptr;
            if (AurieSuccess(engine->GetGlobalInstance(&global)) && global) {
                RValue result;
                engine->CallGameScriptEx(result, "gml_Script_mods_call_event", global, global,
                    {RValue("mp_title_draw"), RValue(global)});
            }
        }
        return;
    }
    if (eventName == "gml_Object_o_bar_Destroy_0") activeBarId = -1;
    if (eventName == "gml_Object_o_control_Other_10") {
        ++settlementEvents;
        stonks::timing::Scope timing(transitionTiming,stonks::timing::Category::Settlement);
        stonks::timing::SettlementStages stages(dailyStages.get());
        if (!event.CalledOriginal()) event.Call();
        return;
    }
    if (clockProbeAllowed && eventName == "gml_Object_o_cursor_Step_1") {
        // Catspeak exposes callable builtins, but a bare `room` identifier is
        // not the runner's built-in variable. Publish a plain trusted room name
        // for HUD visibility; no reference-bit decoding or guessed room IDs.
        RValue nativeRoom;
        if (AurieSuccess(engine->GetBuiltin("room",nullptr,NULL_INDEX,nativeRoom))) {
            const auto roomName=engine->CallBuiltin("room_get_name",{nativeRoom});
            if (roomName.m_Kind==VALUE_STRING && roomName.ToString()!=uiRoomName) {
                uiRoomName=roomName.ToString();
                engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_room_name"),roomName});
            }
        }
        FlushDevelopmentLog();
        if (const auto report=transitionTiming.TakeReport()) {
            std::ostringstream summary;
            summary << "day_timing interval_us=" << report->intervalUs << " rejected=" << report->rejectedSamples;
            for (std::size_t i=0;i<report->categories.size();++i) {
                const auto& stat=report->categories[i];
                summary << ' ' << stonks::timing::Name(static_cast<stonks::timing::Category>(i))
                    << "_calls=" << stat.calls << " total_us=" << stat.totalUs
                    << " max_us=" << stat.maxUs << " over10ms=" << stat.over10ms;
            }
            Log(summary.str());
            if (nativeTopbar && nativeTopbar->Ready())
                Log("topbar shifted_calls="+std::to_string(nativeTopbar->ShiftedCalls())
                    +" ticker_ready="+std::to_string(topbarUiReady ? 1 : 0));
            if (nativeDimPolicy && nativeDimPolicy->Installed()) {
                const auto dim=nativeDimPolicy->TakeCounters();
                Log("news_dim suppressed="+std::to_string(dim.suppressed)+" preserved="+std::to_string(dim.preserved));
            }
            if (dailyStages && dailyStages->Installed()) {
                const auto stageReport=dailyStages->TakeReport();
                std::ostringstream stages;
                stages << "daily_stages completed=" << stageReport.completedSettlements
                    << " seen_mask=" << stageReport.seenMask << " rejected=" << stageReport.rejectedSamples
                    << " nested=" << stageReport.nestedSettlements << " unmatched=" << stageReport.unmatchedInsideLease;
                for (std::size_t i=0;i<stageReport.stages.size();++i) {
                    const auto& value=stageReport.stages[i];
                    stages << " s" << i << "_calls=" << value.calls << " s" << i << "_us=" << value.totalUs
                        << " s" << i << "_max=" << value.maxUs;
                }
                Log(stages.str());
                std::ostringstream fine;
                fine << "daily_fine completed=" << stageReport.completedSettlements
                    << " seen_mask=" << stageReport.fineSeenMask << " markers=" << stageReport.diagnosticMarkers
                    << " unknown=" << stageReport.unknownPhaseIds
                    << " trace_suppressed=" << stageReport.diagnosticTraceSuppressed
                    << " trace_preserved=" << stageReport.diagnosticTracePreserved
                    << " company_trace_suppressed=" << stageReport.companyTraceSuppressed
                    << " company_trace_preserved=" << stageReport.companyTracePreserved
                    << " quiet_trace_suppressed=" << stageReport.quietTraceSuppressed
                    << " quiet_trace_preserved=" << stageReport.quietTracePreserved;
                for (std::size_t i=0;i<stageReport.companyTraceBySite.size();++i)
                    fine << " ct" << i << '=' << stageReport.companyTraceBySite[i];
                for (std::size_t i=0;i<stageReport.fineStages.size();++i) {
                    const auto& value=stageReport.fineStages[i];
                    if (!value.calls) continue;
                    fine << " f" << i << "_calls=" << value.calls << " f" << i << "_us=" << value.totalUs
                        << " f" << i << "_max=" << value.maxUs;
                }
                Log(fine.str());
            }
        }
        if (nativeSession) {
            // Native completion already froze/minted the cohort before its mod
            // callbacks. Persist it before Pump drains their first publication.
            if (freshCapture && !freshPersistenceAttempted && !freshCapture->ObservedRecords().empty()) {
                freshPersistenceAttempted=true;
                if (!nativeSession->InitializeFreshActors(freshCapture->ObservedRecords()))
                    Log("Native fresh seed storage rejected; player spending remains disabled");
            }
            {
                stonks::timing::Scope timing(transitionTiming,stonks::timing::Category::SessionPump);
                nativeSession->Pump();
            }
            if (freshCapture && freshCapture->Allowed()) {
                const auto bootstrap=nativeSession->GetHostBootstrap();
                if (!bootstrap || (freshArmAttempted && freshSession!=bootstrap->session)) {
                    if (freshArmAttempted) freshCapture->Invalidate();
                } else if (!freshArmAttempted) {
                    freshArmAttempted=true; freshSession=bootstrap->session;
                    std::array<unsigned char,16> seed{};
                    std::uint64_t nonce=0;
                    if (BCryptGenRandom(nullptr,seed.data(),static_cast<ULONG>(seed.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0
                        && BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&nonce),sizeof(nonce),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0) {
                        nonce &= 9007199254740991ULL;
                        if (nonce && freshCapture->Arm(bootstrap->session,seed,nonce,bootstrap->approvedActors))
                            Log("Native fresh actor capture armed from the host-approved roster; records remain nonspendable");
                        else Log("Native fresh actor capture unavailable; financial initialization remains disabled");
                    } else Log("Native fresh actor capture not armed: random source unavailable");
                }
            }
            const bool owningClock = nativeSession->Hosting();
            if (owningClock && !nativeClockOwned) {
                if (SetDevelopmentGates(true)) {
                    nativeClockOwned = true;
                    clockProbeActive = true;
                    activeBarId = -1;
                    Log("Native host owns the normal-speed world clock");
                } else {
                    nativeSession->Stop();
                    Log("Native host stopped: world clock branch verification failed");
                }
            } else if (!owningClock && nativeClockOwned) {
                nativeClockOwned = false;
                clockProbeActive = false;
                SetDevelopmentGates(false);
            }
        }
        const bool down = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
        DWORD foregroundProcess = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &foregroundProcess);
        if (down && !clockProbeKeyDown && foregroundProcess == GetCurrentProcessId()) {
            if (nativeClockOwned) {
                engine->CallBuiltin("keyboard_clear", {RValue(static_cast<double>(VK_F10))});
                clockProbeKeyDown = down;
                if (optionsClock) optionsClock->Tick(clockProbeActive);
                return;
            }
            if (!SetDevelopmentGates(!clockProbeActive)) {
                Log("Native branch verification failed; clock probe state unchanged");
                clockProbeKeyDown = down;
                return;
            }
            clockProbeActive = !clockProbeActive;
            activeBarId = -1;
            // F10 is also a native menu shortcut. The experiment must not
            // open a controller-deactivating screen as it is toggled.
            engine->CallBuiltin("keyboard_clear", {RValue(static_cast<double>(VK_F10))});
            Log(std::string("Development clock probe ") + (clockProbeActive ? "enabled" : "disabled"));
        }
        clockProbeKeyDown = down;
        if (optionsClock) optionsClock->Tick(clockProbeActive);
        // First complete ready-world Step is the scheduling boundary. This
        // actual cursor Begin Step runs outside settlement/load reconstruction;
        // the probe independently revalidates its complete required context.
        if (clockProbeActive && worldSteps && quoteProbe && quoteProbe->Allowed()
            && !quoteProbe->Attempted()) quoteProbe->Probe();
    }
    if (CaptureNewsBeforeDraw(event, eventName)) return;
    if (DrawWithoutKnownNewsDim(event,eventName)) return;
    if (RunBarVisit(event, eventName)) return;
    if (optionsClock && optionsClock->HandleControl(event,eventName,clockProbeActive,RunClockProbe)) return;
    if (RunClockProbe(event, eventName)) return;
    if (seenEvents.size() < 16 && seenEvents.insert(eventName).second) Log("engine_event " + eventName);
    if (eventName.find("_Step_") == std::string::npos || GetTickCount64() < nextProbe) return;
    nextProbe = GetTickCount64() + 5000;
    // Let native event complete once, then inspect state in that engine context.
    if (!event.CalledOriginal()) event.Call();
    try { ReadEngineState(eventName, std::get<0>(event.Arguments())); }
    catch (const std::exception& error) {
        engineReadsDisabled = true;
        Log(std::string("Engine probe disabled: ") + error.what());
    }
}
} // namespace

// Standalone read-only diagnostic; usable without starting Aurie or the game.
// 1=Steam adapter, 2=GOG adapter, 0=unsupported/unreadable. No hooks are installed.
EXPORTED int stonks_mp_probe_json_bounds(const char* json, unsigned size) {
    return json && stonks::game::BoundedWorldJson(std::string_view(json, size)) ? 1 : 0;
}

EXPORTED int stonks_mp_probe_build(const wchar_t* executable) {
    if (!executable) return 0;
    try {
        const auto match = DetectBuild(fs::path(executable));
        return match ? static_cast<int>(match - builds) + 1 : 0;
    } catch (...) { return 0; }
}

EXPORTED AurieStatus ModuleInitialize(AurieModule* module, const fs::path&) {
    wchar_t path[32768];
    const auto length = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    if (!length || length >= std::size(path)) return AURIE_MODULE_INITIALIZATION_FAILED;
    const fs::path executable(std::wstring(path, length));
    gameDirectory = executable.parent_path();
    clockProbeAllowed = fs::exists(gameDirectory / "native-clock-probe.enabled");
    try { currentBuild = DetectBuild(executable); }
    catch (const std::exception& error) { Log(std::string("Build guard failed: ") + error.what()); }
    if (!currentBuild) {
        Log("Unsupported executable/data pair; native bridge disabled before callback registration");
        return AURIE_MODULE_INITIALIZATION_FAILED;
    }
    const auto toolkitPath = gameDirectory / "mods" / "Aurie" / "YYToolkit.dll";
    try {
        if (HashData(toolkitPath) != "ae7809f136f9222e5f49393d7ce7c3ad4c375c171308e2414660946d4ba0378a") {
            Log("Unsupported YYToolkit binary; bridge disabled");
            return AURIE_MODULE_INITIALIZATION_FAILED;
        }
    } catch (...) { Log("Cannot verify YYToolkit binary"); return AURIE_MODULE_INITIALIZATION_FAILED; }
    engine = GetInterface();
    if (!engine) { Log("YYToolkit interface missing"); return AURIE_MODULE_INITIALIZATION_FAILED; }
    short major = 0, minor = 0, patch = 0;
    engine->QueryVersion(major, minor, patch);
    if (major != 5 || minor != 0 || patch != 0) {
        Log("Unsupported YYToolkit interface version");
        return AURIE_MODULE_INITIALIZATION_FAILED;
    }
    Log(std::string("Build guard accepted ") + currentBuild->edition + " " + currentBuild->version);
    transitionTiming.Enable(fs::exists(gameDirectory / "native-day-timing.enabled"));
    if (clockProbeAllowed) dailyStages=std::make_unique<stonks::timing::NativeDailyStages>(engine,module,
        currentBuild==&builds[0]?stonks::timing::Edition::Steam:stonks::timing::Edition::Gog,gameDirectory,Log);
    if (clockProbeAllowed) nativeDimPolicy=std::make_unique<stonks::timing::NativeDimPolicy>(engine,module,
        currentBuild==&builds[0]?stonks::timing::DimEdition::Steam:stonks::timing::DimEdition::Gog,Log);
    if (clockProbeAllowed) nativeTitleMenu=std::make_unique<stonks::titlemenu::NativeTitleMenu>(engine,module,currentBuild==&builds[0],Log);
    if (clockProbeAllowed) nativeTopbar=std::make_unique<stonks::topbar::NativeTopbar>(engine,module,currentBuild==&builds[0],Log);
    // STONKS deliberately catches real(string) failures in realfix. YYTK's
    // optional YYError diagnostic intercepts even those expected throws and
    // performs expensive stack symbolization. Restore the game's native error
    // path; genuine errors still throw/fail exactly as they do without YYTK.
    if (AurieSuccess(Internal::MdpLookupModuleByPath(toolkitPath, toolkitModule))) {
        const bool alreadyNative = ErrorEntryMatchesNative(executable);
        if (!alreadyNative && AurieSuccess(MmHookExists(toolkitModule, "YYError"))) {
            const auto restoreStatus = MmDisableHook(toolkitModule, "YYError");
            // Aurie 2.0.2 MmpDisableHook has no success return and falls through
            // to OBJECT_NOT_FOUND even after disabling the hook. Verify the
            // actual code bytes instead of accepting that misleading status.
            toolkitErrorHookDisabled = ErrorEntryMatchesNative(executable);
            Log(std::string("Native runner error entry verified=") + (toolkitErrorHookDisabled ? "true" : "false")
                + " hook_api_status=" + AurieStatusToString(restoreStatus));
        } else if (alreadyNative) Log("Native runner error entry already matches original");
        else Log("YYError diagnostic hook owner was not found; entry left unchanged");
    }
    const auto status = engine->CreateCallback(module, EVENT_OBJECT_CALL, reinterpret_cast<void*>(OnCode), 0);
    Log(std::string("Read-only engine callback registration: ") + AurieStatusToString(status));
    if (clockProbeAllowed) Log("Development clock probe available on F10; initially disabled");
    if (clockProbeAllowed) optionsClock = std::make_unique<stonks::options::OptionsClock>(engine,module,gameDirectory,Log);
    if (clockProbeAllowed) worldClockRate = std::make_unique<stonks::clockrate::NativeClockRate>(module,currentBuild==&builds[0],Log);
    if (clockProbeAllowed) actorGuards = std::make_unique<stonks::actors::ActorGuards>(engine,module,gameDirectory,Log);
    if (clockProbeAllowed) quoteProbe = std::make_unique<stonks::quoteprobe::NativeQuoteProbe>(engine,gameDirectory,Log);
    if (clockProbeAllowed) freshCapture = std::make_unique<stonks::initialization::NativeFreshCapture>(engine,module,
        currentBuild==&builds[0] ? stonks::initialization::Edition::Steam : stonks::initialization::Edition::Gog,gameDirectory,Log);
    if (clockProbeAllowed && fs::exists(gameDirectory / "native-session-probe.enabled")) {
        std::function<bool()> probe;
        if (actorGuards && actorGuards->Allowed()) probe = [] { return actorGuards->Install() && actorGuards->Probe(); };
        nativeSession = std::make_unique<stonks::game::NativeSessionBridge>(engine,
            static_cast<std::uint8_t>(currentBuild - builds + 1), gameDirectory, Log, std::move(probe));
        Log("Native loopback session bridge enabled; waiting for explicit Host/Join");
    }
    return status;
}

EXPORTED AurieStatus ModuleUnload(AurieModule* module, const fs::path&) {
    if ((engineThread && GetCurrentThreadId() != engineThread) || insideCallback)
        return AURIE_UNAVAILABLE;
    // Check all nonmutating vetoes before changing either module's ownership.
    if ((freshCapture && !freshCapture->CanShutdown())
        || (nativeTopbar && !nativeTopbar->CanShutdown())
        || (nativeTitleMenu && !nativeTitleMenu->CanShutdown())
        || (nativeDimPolicy && !nativeDimPolicy->CanShutdown())
        || (dailyStages && !dailyStages->CanShutdown())
        || (worldClockRate && !worldClockRate->CanShutdown())
        || (optionsClock && !optionsClock->CanShutdown())
        || (actorGuards && !actorGuards->CanShutdown())) return AURIE_UNAVAILABLE;
    if (developmentGatesPatched && !SetDevelopmentGates(false)) return AURIE_UNAVAILABLE;
    if (freshCapture && !freshCapture->Shutdown()) return AURIE_UNAVAILABLE;
    if (nativeTopbar && !nativeTopbar->Shutdown()) return AURIE_UNAVAILABLE;
    if (nativeTitleMenu && !nativeTitleMenu->Shutdown()) return AURIE_UNAVAILABLE;
    if (nativeDimPolicy && !nativeDimPolicy->Shutdown()) return AURIE_UNAVAILABLE;
    if (dailyStages && !dailyStages->Shutdown()) return AURIE_UNAVAILABLE;
    if (worldClockRate && !worldClockRate->Shutdown()) return AURIE_UNAVAILABLE;
    if (optionsClock && !optionsClock->Shutdown()) return AURIE_UNAVAILABLE;
    if (actorGuards && !actorGuards->Shutdown()) return AURIE_UNAVAILABLE;
    if (engine && !AurieSuccess(engine->RemoveCallback(module, reinterpret_cast<void*>(OnCode))))
        return AURIE_UNAVAILABLE;
    quoteProbe.reset();
    freshCapture.reset();
    nativeTopbar.reset();
    nativeTitleMenu.reset();
    nativeDimPolicy.reset();
    dailyStages.reset();
    worldClockRate.reset();
    optionsClock.reset();
    actorGuards.reset();
    if (nativeSession) { nativeSession->Stop(); nativeSession.reset(); }
    if (toolkitErrorHookDisabled && toolkitModule) MmEnableHook(toolkitModule, "YYError");
    return AURIE_SUCCESS;
}
