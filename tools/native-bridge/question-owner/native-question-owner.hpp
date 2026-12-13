#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>

namespace stonks::questions {
using EngineCodeEvent=FunctionWrapper<bool(YYTK::CInstance*,YYTK::CInstance*,YYTK::CCode*,YYTK::RValue*,int)>;
// Supplied only by the trusted native world binding. Never accept these fields
// from a peer or from a GML mailbox.
struct Context {
    std::array<std::uint8_t,16> world{};
    std::uint64_t epoch=0;
    std::int64_t controller=-1;
    bool operator==(const Context&) const =default;
};
struct View {
    std::uint64_t token=0;
    std::string title,text;
    unsigned secondsRemaining=0;
    bool awaitingSafeResolution=false;
};
struct Counts {
    std::uint64_t adopted=0,rejected=0,suppressed=0,yes=0,no=0,expired=0;
    std::uint64_t destroyed=0,cleaned=0,failed=0,overlaySuppressed=0;
};
namespace detail {
template<class Original,class Failed> decltype(auto) NativeOnce(Original&& original,Failed&& failed){
    static_assert(std::is_nothrow_invocable_v<Failed&>);
    try{return original();}catch(...){failed();throw;}
}
enum class Phase { Empty,Parked,QueuedYes,QueuedNo,Resolving,Terminal };
struct Decision {
    Phase phase=Phase::Empty;
    std::uint64_t token=0,deadline=0;
    bool Start(std::uint64_t next,std::uint64_t now) noexcept;
    bool Submit(std::uint64_t expected,bool yes) noexcept;
    bool Expire(std::uint64_t now) noexcept;
    bool Begin() noexcept;
};
}
// Opt-in diagnostic backend, NOT a generic callback allowlist or actor codec.
// Max ONE observed native criticism type2 receiver is retained. Active native
// o_window parent presence deliberately backpressures later queued popups.
// No callback is reconstructed: the actual whole native Yes/No event resolves
// the retained receiver and its original Destroy/Cleanup own its resources.
class NativeQuestionOwner {
public:
    using ContextProvider=std::function<std::optional<Context>()>;
    NativeQuestionOwner(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,
        ContextProvider,bool enabled=false);
    ~NativeQuestionOwner();
    NativeQuestionOwner(const NativeQuestionOwner&)=delete;
    NativeQuestionOwner& operator=(const NativeQuestionOwner&)=delete;
    // Engine thread, outside all originals. Root must already pin this module
    // and YYTK for process lifetime. No engine/OS input is synthesized.
    bool Install(DWORD engineThread);
    // MUST precede nested-dispatch early returns AND CaptureNewsBeforeDraw.
    // true means this wrapper has already called/suppressed the event.
    bool HandleCode(EngineCodeEvent&);
    // Root calls at an outer safe engine boundary, never from inside an event.
    void Tick();
    std::optional<View> CurrentView() const;
    // Display-only bridge marker. This ID is never accepted by Submit and
    // confers no authority if another mod overwrites the displayed copy.
    std::optional<std::int64_t> CurrentInstanceId() const noexcept;
    // Local UI only. A token selects the already owned receiver; never a script,
    // callback, native instance ID or peer-supplied receiver.
    bool Submit(std::uint64_t token,bool yes);
    bool Owns(std::int64_t instanceId) const noexcept;
    bool CanShutdown() const noexcept;
    bool Shutdown();
    Counts GetCounts() const noexcept;
    const char* Stage() const noexcept;
    static YYTK::RValue& OverlayDispatch(YYTK::CInstance*,YYTK::CInstance*,YYTK::RValue&,int,YYTK::RValue**);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
