#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include "transition-timing.hpp"
#include "native-phase-tags.generated.hpp"
#include "quiet-trace-sites.generated.hpp"
#include "trace-argument-policy.hpp"
#include <array>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace stonks::timing {
enum class Edition { Steam, Gog };
constexpr std::size_t DailyMarkerCount = 10;
constexpr std::size_t CompanyTraceSiteCount = 8;
struct StageReport {
    // A report contains exactly one runtime suppression policy. Disabled-mode
    // known whitelist calls execute native trace and count here, rather than
    // being reported as argument/type preservation failures.
    bool traceSuppressionEnabled = true;
    std::uint64_t policyPassthrough = 0;
    // Optional console-only policy. Preserved includes policy-off calls and
    // calls rejected by strict type/native-sink/callback guards.
    bool consoleSuppressionEnabled = false;
    std::uint64_t consoleSuppressed = 0, consolePreserved = 0;
    // Index0..9: elapsed gap ending at that exact native perf_lap call site.
    // Index10: remainder from the last observed marker until Other10 returns.
    // Branches can skip markers, so these are boundaries, not fixed workloads.
    std::array<Aggregate, DailyMarkerCount + 1> stages{};
    std::uint64_t completedSettlements = 0, rejectedSamples = 0;
    std::uint64_t nestedSettlements = 0, unmatchedInsideLease = 0;
    std::uint32_t seenMask = 0;
    // Fine boundaries observed from static native-string object identities.
    // Never contains actual argument contents or caller-supplied strings.
    std::array<Aggregate, DailyFinePhaseCount + 1> fineStages{};
    std::uint64_t fineSeenMask = 0, diagnosticMarkers = 0, unknownPhaseIds = 0;
    std::uint64_t diagnosticTraceSuppressed = 0, diagnosticTracePreserved = 0;
    std::uint64_t companyTraceSuppressed = 0, companyTracePreserved = 0;
    std::array<std::uint64_t,CompanyTraceSiteCount> companyTraceBySite{};
    std::uint64_t quietTraceSuppressed = 0, quietTracePreserved = 0;
    // Exact quiet site11 only; reasons: argument vector,payload kind,arg1,result.
    std::uint64_t investmentArrayTraceSuppressed = 0, investmentArrayTracePreserved = 0;
    std::array<std::uint64_t,TracePreserveReasonCount> investmentArrayPreserveReasons{};
};
// Diagnostic observation of the game's EXISTING perf_lap calls only. Never
// enables native perf/autotest settings or adds calls to native simulation.
class NativeDailyStages {
public:
    using Log = std::function<void(const std::string&)>;
    NativeDailyStages(YYTK::YYTKInterface*, Aurie::AurieModule*, Edition,
        const std::filesystem::path&, Log);
    ~NativeDailyStages(); // explicit checked Shutdown required before destruction
    NativeDailyStages(const NativeDailyStages&) = delete;
    NativeDailyStages& operator=(const NativeDailyStages&) = delete;
    // Call once at the established engine-thread cursor Begin Step, outside
    // settlement. Preflights name/RVA/module and all10 E8 native call targets.
    bool Install(DWORD engineThread);
    bool Allowed() const noexcept;
    bool Installed() const noexcept;
    // Engine-thread local A/B switch only; no network or GML command binding.
    // Requires installed trace hook, no active hook/settlement, and an empty
    // interval (normally immediately after TakeReport). Does not reinstall or
    // alter whitelist/type guards. The initial policy remains enabled.
    bool SetTraceSuppression(bool enabled);
    bool TraceSuppressionEnabled() const noexcept;
    // Independently switch the opt-in native-day-quiet-console.enabled hook.
    // Same drained-interval/thread/lease rules; unavailable hook rejects.
    // Defaults false even when installed. Preserves trace/logger execution.
    bool SetConsoleSuppression(bool enabled);
    bool ConsoleSuppressionEnabled() const noexcept;
    // Pair around every actual original Other10 execution on that engine thread.
    void BeginSettlement() noexcept;
    void EndSettlement() noexcept;
    // Drain alongside the outer ten-second numeric timing report, off critical
    // path. No logging happens inside the hook or settlement lease.
    StageReport TakeReport() noexcept;
    bool CanShutdown() const noexcept;
    bool Shutdown();
    // Native detour adapter only. Must never be exposed as a packet/GML command.
    void Observe(void* nativeReturnAddress, int argc, YYTK::RValue** args) noexcept;
    bool SuppressDiagnosticTrace(void* nativeReturnAddress, const YYTK::RValue& result,
        int argc, YYTK::RValue** args) noexcept;
    bool BeginLoadConsoleScope() noexcept;
    std::uint64_t EndLoadConsoleScope() noexcept;
    bool SuppressConsole(const YYTK::RValue& result,int argc,YYTK::RValue* args) noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
class SettlementStages {
public:
    explicit SettlementStages(NativeDailyStages* value) noexcept : value_(value) {
        if (value_) value_->BeginSettlement();
    }
    ~SettlementStages() noexcept { if (value_) value_->EndSettlement(); }
    SettlementStages(const SettlementStages&) = delete;
    SettlementStages& operator=(const SettlementStages&) = delete;
private:
    NativeDailyStages* value_;
};
} // namespace stonks::timing
