#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace stonks::timing {
enum class DimEdition { Steam, Gog };
struct DimCounters { std::uint64_t suppressed = 0, preserved = 0; };
// Suppresses only the controller Draw0 legacy dim-helper call, during one
// trusted engine-thread Draw0 lease whose pure popup predicate already passed.
// Original popup initialization/alarms/Destroy and all unknown dim calls remain
// native. Root computes policy outside this hook; the hook has no engine calls.
class NativeDimPolicy {
public:
    using Log = std::function<void(const std::string&)>;
    NativeDimPolicy(YYTK::YYTKInterface*, Aurie::AurieModule*, DimEdition, Log);
    ~NativeDimPolicy(); // explicit checked Shutdown required before destruction
    NativeDimPolicy(const NativeDimPolicy&) = delete;
    NativeDimPolicy& operator=(const NativeDimPolicy&) = delete;
    bool Install(DWORD engineThread);
    bool Installed() const noexcept;
    // Preconditions for true: active multiplayer clock, ready nonreplay world,
    // no other window owner, and every legacy question is News-convertible.
    // Caller must default to false if any field/predicate/dispatch is unknown.
    void BeginDraw(bool suppressKnownNewsDim) noexcept;
    void EndDraw() noexcept;
    DimCounters TakeCounters() noexcept;
    bool CanShutdown() const noexcept;
    bool Shutdown();
    // Native detour adapter only, never bind to packet/GML commands.
    bool ShouldSuppress(void* nativeReturnAddress, int nativeArgumentCount) noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
class DimDrawScope {
public:
    DimDrawScope(NativeDimPolicy* value,bool suppress) noexcept : value_(value) {
        if(value_) value_->BeginDraw(suppress);
    }
    ~DimDrawScope() noexcept { if(value_) value_->EndDraw(); }
    DimDrawScope(const DimDrawScope&) = delete;
    DimDrawScope& operator=(const DimDrawScope&) = delete;
private:
    NativeDimPolicy* value_;
};
} // namespace stonks::timing
