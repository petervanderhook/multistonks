#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <functional>
#include <memory>
#include <string>

namespace stonks::options { class OptionsClock; }
namespace stonks::toolbar {
// Local UI mailbox adapter, not a network command. The bridge must first pass
// the pinned executable/full .text guards, then wrap exactly one original
// o_control_Step_2 invocation with BeginEndStep / RAII EndEndStep. It leaves all
// native tab cleanup, chart cycling and vacation behavior in that original.
class NativeToolbarCommand {
public:
    using Log=std::function<void(const std::string&)>;
    NativeToolbarCommand(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,stonks::options::OptionsClock*,Log={});
    ~NativeToolbarCommand(); // checked Shutdown before module destruction
    bool BeginEndStep(const char* eventName,YYTK::CInstance* self,bool activeMultiplayer);
    void EndEndStep()noexcept;
    bool CanShutdown()const noexcept;
    bool Shutdown();
    // Exact YYTK TRoutine ABI: owned detour or shared Options input subscriber.
    bool Override(YYTK::CInstance*,int,YYTK::RValue*);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
