#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>

namespace stonks::quoteprobe {
enum class RegularSide : unsigned {Buy=1,Sell=2};
struct RegularQuote {
    double unitPrice=0,commission=0;
    std::array<unsigned char,32> inputFingerprint{};
};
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
    // Trusted host adapter only. Bind once from its established engine-thread
    // callback, outside native Step/settlement/load/action scopes. This is not
    // an RPC or financial capability grant and needs no diagnostic opt-in file.
    bool BindEngineThread(DWORD);
    // Exactly ONE pinned native fill-price call, with deep owned before/after
    // capture. Unknown/changed state, bounds, type or native identity => nullopt.
    // No setter, actor swap, impact mutation, restore, retry or logging of DATA.
    std::optional<RegularQuote> ObserveRegularQuote(int slot,std::uint64_t quantity,RegularSide);
    // Trusted engine-thread diagnostic witness. Deep DATA capture only; no
    // quote/native mutator call and no financial permission follows.
    std::optional<std::array<unsigned char,32>> ObserveStateFingerprint();
    const char* FixedStage()const noexcept{return stage_;}
    const char* FixedField()const noexcept{return field_;}
    const char* FixedReason()const noexcept{return reason_;}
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
