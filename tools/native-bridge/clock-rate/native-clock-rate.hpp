#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace stonks::clockrate {
// Changes only the regular world timer's native +0.5 operand, inside a
// validated ready controller Step. UI, loading and real-time deadlines retain
// their native cadence. Both executable fingerprints are checked by the bridge.
class NativeClockRate {
public:
    NativeClockRate(Aurie::AurieModule*, bool steam, std::function<void(const std::string&)>);
    ~NativeClockRate();
    bool Enter(DWORD engineThread);
    void Leave() noexcept;
    std::uint64_t ScaledSteps() const noexcept;
    bool CanShutdown() const noexcept;
    bool Shutdown();
    double Operand(void* caller, double value) noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
