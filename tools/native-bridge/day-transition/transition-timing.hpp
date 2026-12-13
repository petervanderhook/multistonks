#pragma once
#include <windows.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace stonks::timing {
// Engine-thread-only diagnostics. No engine access, locks, allocation, logging,
// worker, or behavior changes occur while timing a native call.
enum class Category : std::size_t { Settlement, WorldStep, FlushLog, SessionPump, Count };
constexpr const char* Name(Category value) noexcept {
    switch (value) {
    case Category::Settlement: return "settlement";
    case Category::WorldStep: return "world_step";
    case Category::FlushLog: return "flush_log";
    case Category::SessionPump: return "session_pump";
    default: return "unknown";
    }
}
struct Aggregate {
    std::uint64_t calls = 0, totalUs = 0, maxUs = 0, over10ms = 0;
};
struct Report {
    std::array<Aggregate, static_cast<std::size_t>(Category::Count)> categories{};
    std::uint64_t intervalUs = 0, rejectedSamples = 0;
    // Exact bounded settlement durations, drained outside native simulation.
    std::array<std::uint64_t,64> settlementUs{};
    std::size_t settlementCount=0;
    std::uint64_t settlementDropped=0;
};
struct Stamp { LONGLONG ticks = 0; bool valid = false; };

class Profiler {
public:
    explicit Profiler(bool enabled = false) noexcept { Enable(enabled); }
    void Enable(bool enabled) noexcept {
        enabled_ = false;
        stats_ = {};
        frequency_ = 0;
        windowStart_ = {};
        if (!enabled) return;
        LARGE_INTEGER frequency{}, now{};
        if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0
            || !QueryPerformanceCounter(&now) || now.QuadPart < 0) return;
        frequency_ = frequency.QuadPart;
        windowStart_ = {now.QuadPart, true};
        enabled_ = true;
    }
    bool Enabled() const noexcept { return enabled_; }
    Stamp Begin() noexcept {
        if (!enabled_) return {};
        LARGE_INTEGER now{};
        if (!QueryPerformanceCounter(&now) || now.QuadPart < 0) {
            Add(stats_.rejectedSamples, 1);
            return {};
        }
        return {now.QuadPart, true};
    }
    void End(Category category, Stamp start) noexcept {
        if (!enabled_ || !start.valid) return;
        const auto index = static_cast<std::size_t>(category);
        if (index >= stats_.categories.size()) { Add(stats_.rejectedSamples, 1); return; }
        const auto end = Begin();
        if (!end.valid) return;
        if (end.ticks < start.ticks) { Add(stats_.rejectedSamples, 1); return; }
        const auto elapsed = Microseconds(end.ticks - start.ticks);
        auto& aggregate = stats_.categories[index];
        Add(aggregate.calls, 1);
        Add(aggregate.totalUs, elapsed);
        if (elapsed > aggregate.maxUs) aggregate.maxUs = elapsed;
        if (elapsed >= 10000) Add(aggregate.over10ms, 1);
        if(category==Category::Settlement){
            if(stats_.settlementCount<stats_.settlementUs.size())stats_.settlementUs[stats_.settlementCount++]=elapsed;
            else Add(stats_.settlementDropped,1);
        }
    }
    // Call outside measured/native sections, e.g. cursor Begin Step. At most
    // one numeric report per ten real seconds. TakeReport itself never logs.
    std::optional<Report> TakeReport() noexcept {
        if (!enabled_ || !windowStart_.valid) return std::nullopt;
        const auto now = Begin();
        if (!now.valid) return std::nullopt;
        if (now.ticks < windowStart_.ticks) {
            Add(stats_.rejectedSamples, 1);
            windowStart_ = now;
            return std::nullopt;
        }
        const auto elapsed = Microseconds(now.ticks - windowStart_.ticks);
        if (elapsed < 10000000) return std::nullopt;
        stats_.intervalUs = elapsed;
        const auto result = stats_;
        stats_ = {};
        windowStart_ = now;
        return result;
    }
private:
    bool enabled_ = false;
    LONGLONG frequency_ = 0;
    Stamp windowStart_{};
    Report stats_{};
    static void Add(std::uint64_t& value, std::uint64_t amount) noexcept {
        constexpr auto maximum = (std::numeric_limits<std::uint64_t>::max)();
        value = amount > maximum - value ? maximum : value + amount;
    }
    std::uint64_t Microseconds(LONGLONG ticks) const noexcept {
        if (ticks <= 0 || frequency_ <= 0) return 0;
        constexpr auto maximum = (std::numeric_limits<std::uint64_t>::max)();
        // Avoid overflow from multiplying raw QPC ticks by one million.
        const long double result = static_cast<long double>(ticks) * 1000000.0L
            / static_cast<long double>(frequency_);
        if (result >= static_cast<long double>(maximum)) return maximum;
        return static_cast<std::uint64_t>(result);
    }
};
class Scope {
public:
    Scope(Profiler& profiler, Category category) noexcept
        : profiler_(profiler), category_(category), start_(profiler.Begin()) {}
    ~Scope() noexcept { profiler_.End(category_, start_); }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    Scope(Scope&&) = delete;
    Scope& operator=(Scope&&) = delete;
private:
    Profiler& profiler_;
    Category category_;
    Stamp start_;
};
} // namespace stonks::timing
