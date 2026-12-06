#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <array>
#include <filesystem>
#include <functional>
#include <span>
#include <string>

namespace stonks::actors {
struct AwardInput {
    enum class Kind : unsigned char { Unsupported, Number, String };
    unsigned argumentCount=0, capturedCount=0;
    std::array<double,4> values{};
    std::array<Kind,4> kinds{};
    std::array<std::array<char,129>,4> strings{};
    bool unsupported=false, overflow=false;
};
class ActorGuards {
public:
    using Log=std::function<void(const std::string&)>;
    ActorGuards(YYTK::YYTKInterface*,Aurie::AurieModule*,const std::filesystem::path&,Log);
    ~ActorGuards()=default; // checked Shutdown required before destruction/unload
    ActorGuards(const ActorGuards&)=delete;
    ActorGuards& operator=(const ActorGuards&)=delete;
    bool Install(); // trusted, pinned engine callback only; constructor installs nothing
    bool Probe();   // Pusto outside/inside + invalid achivka(-1) inside only
    bool ProbeVerified()const noexcept;
    bool CanShutdown()const noexcept; // preflight only; no removals/state changes
    bool Shutdown(); // false => keep object/DLL alive
    bool Allowed()const{return allowed_;}
    bool HooksReady()const{return installed_;}
    std::size_t DrainAwards(std::span<AwardInput>)noexcept;
    std::uint64_t DroppedAwards()const noexcept{return dropped_;}
    bool CaptureOverflowed()const noexcept{return captureOverflowed_;}
    class GuestScope {
    public:
        explicit GuestScope(ActorGuards&)noexcept;
        ~GuestScope();
        GuestScope(const GuestScope&)=delete;
        GuestScope& operator=(const GuestScope&)=delete;
        explicit operator bool()const noexcept{return active_;}
    private:
        ActorGuards* owner_;DWORD thread_;bool active_;
    };
    // Called only by local detours. No engine lookup/log/allocation here.
    void Capture(int,YYTK::RValue**)noexcept;
private:
    YYTK::YYTKInterface* engine_;
    Aurie::AurieModule* module_;
    Log log_;
    bool allowed_=false,installed_=false,failed_=false,verified_=false;
    DWORD thread_=0;
    std::array<AwardInput,64> awards_{};
    std::size_t count_=0;
    std::uint64_t dropped_=0;
    bool captureOverflowed_=false;
    bool OnThread();bool RemoveHooks();
    void Say(const std::string&);
};
}
