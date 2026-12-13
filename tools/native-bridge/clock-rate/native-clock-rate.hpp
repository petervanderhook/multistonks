#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace stonks::clockrate {
struct BoundaryCounts {std::uint64_t callbacks=0,failures=0,reentrant=0;};
namespace detail {
std::optional<double> TimerNumber(unsigned nativeKind,std::uint64_t raw)noexcept;
bool CrossesDay(double oldTimer,double increment)noexcept;
void InvokeBeforeRollover(const std::function<void()>&,bool& active,BoundaryCounts&)noexcept;
}
// Changes only the regular world timer's native +0.5 operand, inside a
// validated ready controller Step. UI, loading and real-time deadlines retain
// their native cadence. Both executable fingerprints are checked by the bridge.
class NativeClockRate {
public:
    // Local trusted development option only. Never accept this from a peer.
    // Valid multipliers are1/2/3/5;4 stays invalid. Local benchmark5 is3x
    // original native pace; default1 remains regular release rate0.6.
    using BeforeRollover=std::function<void()>;
    NativeClockRate(Aurie::AurieModule*, bool steam, std::function<void(const std::string&)>, unsigned testMultiplier=1,BeforeRollover={});
    ~NativeClockRate();
    // A joined native character executes its controller UI but receives its
    // clock from the host. false changes ONLY this pinned +0.5 operand to0.
    bool Enter(DWORD engineThread,bool advanceClock=true);
    void Leave() noexcept;
    std::uint64_t ScaledSteps() const noexcept;
    double ActualRate() const noexcept;
    unsigned TestMultiplier() const noexcept;
    // Sole bound engine thread, outside a native Step/increment scope. Used by
    // the local soak completion callback to restore1, never by network/GML.
    bool SetTestMultiplier(DWORD engineThread,unsigned testMultiplier) noexcept;
    // Trusted engine-thread, quiescent registration only. Called inside the
    // pinned regular increment BEFORE the original when numeric timer plus
    // scaled operand is >100. Callback must retain the current controller,
    // timer and calendar, resolve only owned today-bound offers, and never
    // recursively advance the clock. Faults are counted; original still runs
    // once. No engine/interface knowledge or date swap is added here.
    // A callback/target fault latches this callback unavailable for the instance.
    bool SetBeforeRollover(DWORD engineThread,BeforeRollover)noexcept;
    BoundaryCounts RolloverCounts()const noexcept; // sole engine thread only
    bool RolloverAvailable()const noexcept; // additionally requires root MP scope
    std::uint64_t BoundaryFailures()const noexcept;
    bool CanShutdown() const noexcept;
    bool Shutdown();
    double Operand(void* caller, double value,const YYTK::RValue* target=nullptr) noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
