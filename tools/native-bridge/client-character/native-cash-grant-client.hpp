#pragma once
#include "native-client-character.hpp"
#include "../src/native-session-bridge.hpp"
#include <functional>

namespace stonks::cashgrant {
// Sole engine-thread owner of the character-grant RPC. It accepts no local
// balance and never applies cash; NCC owns the checked pre-perk boundary.
class NativeCashGrantClient {
public:
    NativeCashGrantClient(game::NativeSessionBridge&,std::function<void(const std::string&)> log={});
    void Tick(std::uint32_t engineThread);
    bool Request(const clientcharacter::JoinWorld&);
    std::optional<Fact> Read(const clientcharacter::JoinWorld&)const;
    std::optional<std::string> Failure(const clientcharacter::JoinWorld&)const;
private:
    std::optional<game::JoinBootstrap> Source(const clientcharacter::JoinWorld&)const;
    void Fail(const char* message);
    game::NativeSessionBridge& session_;
    std::function<void(const std::string&)> log_;
    std::optional<game::JoinBootstrap> owner_;
    std::optional<Fact> fact_;
    std::optional<std::string> failure_;
    std::uint64_t pending_=0,nextAttempt_=0;
    std::uint32_t thread_=0;
    unsigned attempts_=0;
};
}
