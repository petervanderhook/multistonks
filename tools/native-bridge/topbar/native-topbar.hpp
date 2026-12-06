#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace stonks::topbar {
// External bridge must first verify the complete supported executable/data
// fingerprints and call lifecycle methods only on its trusted engine thread.
class NativeTopbar {
public:
    using Log=std::function<void(const std::string&)>;
    NativeTopbar(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,Log);
    ~NativeTopbar();
    bool Install();
    bool Apply(bool enable);
    bool BeginDraw(const char* eventName,YYTK::CInstance* self,bool activeMultiplayer);
    void EndDraw() noexcept;
    bool Ready() const noexcept;
    std::uint64_t ShiftedCalls() const noexcept;
    bool CanShutdown() const noexcept;
    bool Shutdown();
    // Internal detour entry; never call from an engine/network command.
    YYTK::RValue& Dispatch(void* caller,YYTK::CInstance*,YYTK::CInstance*,
        YYTK::RValue&,int,YYTK::RValue**);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
