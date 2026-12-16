#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <cstdint>
#include <functional>
#include <memory>
namespace stonks::gameplay {
namespace detail {
// Shared by the actual native dispatch and a nonengine exception/forwarding
// fixture. Reference return and exceptions pass through without translation.
template<class Original,class Suppressed> decltype(auto) StockTimeForward(bool suppress,Original&& original,Suppressed&& suppressed){
    if(suppress)return suppressed();
    return original();
}
}
struct StockTimeCounts {std::uint64_t forwarded=0,suppressedAdd=0,suppressedRefund=0,scopeFailures=0;};
// Narrow local MP clock policy. Only the two pinned birza basket time methods
// are intercepted; no global timer/clock/engine hook is installed. Scope must
// describe the owned MP world, independently of guest financial availability.
class NativeStockTime {
public:
    using Scope=std::function<bool()>;
    NativeStockTime(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,Scope);
    ~NativeStockTime(); // installed state is retained for the process lifetime
    NativeStockTime(const NativeStockTime&)=delete;
    NativeStockTime& operator=(const NativeStockTime&)=delete;
    // Sole trusted engine thread, outside all originals. If Exchange is
    // still open, defer before touching any hooks and retry once closed.
    // Caller must already protect this module and YYTK for process lifetime.
    // This is the script-entry installation barrier; never call from
    // a worker or while another thread can invoke engine scripts.
    bool Install(DWORD engineThread);
    bool WaitingForExchange()const noexcept;
    bool CanShutdown() const noexcept;
    bool Shutdown();
    StockTimeCounts Counts() const noexcept;
    const char* Stage() const noexcept;
    // Native dispatch only; root never invokes these directly.
    static YYTK::RValue& Dispatch(unsigned,YYTK::CInstance*,YYTK::CInstance*,YYTK::RValue&,int,YYTK::RValue**);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
