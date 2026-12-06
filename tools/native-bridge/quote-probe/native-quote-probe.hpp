#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace stonks::quoteprobe {
// Development-only, one-shot observed-boundary probe. This does not enable an
// RPC, prove complete engine purity, or authorize a financial transaction.
class NativeQuoteProbe {
public:
    using Log = std::function<void(const std::string&)>;
    NativeQuoteProbe(YYTK::YYTKInterface*, const std::filesystem::path&, Log);
    NativeQuoteProbe(const NativeQuoteProbe&) = delete;
    NativeQuoteProbe& operator=(const NativeQuoteProbe&) = delete;
    // Caller must invoke from a trusted engine callback outside world Step,
    // settlement and native loading/replay, after world readiness is established.
    bool Probe();
    bool Allowed() const noexcept { return allowed_; }
    bool Attempted() const noexcept { return attempted_; }
    bool LimitedBoundaryPassed() const noexcept { return passed_; }
    std::uint64_t NativeCalls() const noexcept { return calls_; }
private:
    YYTK::YYTKInterface* engine_;
    Log log_;
    bool allowed_ = false, attempted_ = false, passed_ = false, running_ = false;
    DWORD thread_ = 0;
    int slot_ = -1;
    std::uint64_t calls_ = 0;
    // Assigned only fixed source-code labels, never native values/errors.
    const char* stage_ = "idle";
    const char* field_ = "none";
    const char* reason_ = "not_run";
    int unsupportedKind_ = -1; // enum metadata only, never a native value
    // Maximum observed snapshot counts: nodes, depth, maps, lists, aliases.
    std::array<std::size_t, 5> graphStats_{};
    void Report() noexcept;
};
}
