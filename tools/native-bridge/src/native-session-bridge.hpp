#pragma once
#include <cstdint>
#include <array>
#include <functional>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace YYTK { struct YYTKInterface; }
namespace stonks::initialization { struct ActorRecord; }
namespace stonks::game {
bool BoundedWorldJson(std::string_view);
// Host-local approved identities only. No join keys or wire-controlled actor
// selection is exposed; the native creation adapter consumes this on its thread.
struct HostBootstrap {
    std::array<unsigned char,16> session{},hostIdentity{};
    std::vector<std::array<unsigned char,16>> approvedActors;
};
// Engine-thread adapter. The transport worker never receives engine pointers.
class NativeSessionBridge {
public:
    NativeSessionBridge(YYTK::YYTKInterface*, std::uint8_t adapter, const std::filesystem::path& directory,
        std::function<void(const std::string&)> logger, std::function<bool()> actorProbe = {});
    ~NativeSessionBridge();
    void Pump();
    bool Hosting() const;
    std::optional<HostBootstrap> GetHostBootstrap() const;
    // Trusted native creation adapter only; there is no packet/GML binding.
    // Persist before Pump can publish the queued first public world snapshot.
    bool InitializeFreshActors(std::span<const initialization::ActorRecord>);
    void Stop();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
