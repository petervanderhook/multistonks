#pragma once
#include "host-creation.hpp"
#include <memory>
namespace stonks::titlemenu {
// Construction/Install require the bridge's full pinned executable/data guard.
// Installation alone does not enable creation: root must also wire controller
// gates and durable provenance before SetContinuationGuardsReady(true).
class HostCreationSlotGuards {
public:
    HostCreationSlotGuards(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,DWORD engineThread,NativeHostCreation&);
    ~HostCreationSlotGuards();
    bool Install();
    bool Ready()const noexcept;
    bool CanShutdown()const noexcept;
    bool Shutdown();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
