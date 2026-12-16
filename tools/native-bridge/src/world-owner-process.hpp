#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace stonks::worldprocess {
using Key=std::array<unsigned char,16>;
struct Configuration {
    std::uint64_t request=0;
    std::string playerName,gameName;
    unsigned difficulty=1,cashPreset=2,companies=12,dividends=0,luck=0,players=4;
    std::uint16_t port=0;
    bool allInterfaces=false;
    // Zero selects the original native cash preset on saves made before custom grants.
    unsigned startingCash=0, speedPercent=60;
    bool openMarket=false;
};
bool Valid(const Configuration&)noexcept;
struct Invitation {
    Key session{},world{},identity{};
    std::array<unsigned char,32> secret{};
    unsigned index=0,count=0;
    std::uint16_t port=0;
    ~Invitation();
};
enum class State {Starting,Ready,Exited,Failed};
// Local native supervisor only. Launches THIS executable with a newly created
// private profile and an explicitly inherited local pipe capability. No shell,
// game asset copying, secret arguments, arbitrary executable or remote path.
class Owner {
public:
    static std::unique_ptr<Owner> Launch(const Configuration&,unsigned edition,
        const std::filesystem::path& validatedProfilesContainer)noexcept;
    // Local catalog + bound creator only. Restore the complete inactive cut,
    // then launch this executable against that same private world profile.
    static std::unique_ptr<Owner> Resume(const Configuration&,unsigned edition,
        const std::filesystem::path& validatedProfilesContainer,const std::filesystem::path& profile,
        const Key& world,const Key& generation,const Key& creator,const char*& stage)noexcept;
    ~Owner();
    State Poll()noexcept;
    std::optional<Invitation> TakeInvitation()noexcept;
    bool RequestInvitation(unsigned index)noexcept;
    std::uint32_t ProcessId()const noexcept;
    const std::filesystem::path& ProfileRoot()const noexcept;
private:
    static std::unique_ptr<Owner> LaunchAt(const Configuration&,unsigned,
        const std::filesystem::path&,const std::optional<std::filesystem::path>&)noexcept;
    Owner();struct Impl;std::unique_ptr<Impl> impl_;
};
class Worker {
public:
    // A present but invalid inherited capability is an error, never a request
    // to start an ordinary worker or join another session. No engine access.
    static bool Requested()noexcept;
    static std::unique_ptr<Worker> Adopt()noexcept;
    ~Worker();
    const Configuration& Initial()const noexcept;
    bool StopRequested()const noexcept;
    bool SendReady(const Invitation&)noexcept;
    std::optional<unsigned> TakeInvitationRequest()noexcept;
    bool ReplyInvitation(const Invitation&)noexcept;
private:
    Worker();struct Impl;std::unique_ptr<Impl> impl_;
};
}
