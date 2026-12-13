#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include "native-client-permit.hpp"

namespace stonks::game {
using SessionApplicationKey=std::array<unsigned char,16>;
// Constructed solely from authenticated SessionWorker events. Connection is a
// delivery lifetime, never a durable actor/selection key. No packet can choose
// player, world, actor, balance, price or capability through this context.
struct AuthenticatedActionContext {
    SessionApplicationKey session{},player{};
    std::uint64_t requestId=0,connectionGeneration=0;
};
enum class ActorBootstrapPhase { WaitingWorld,SelectionPending,FinancialInitialized,Retired,NativeClientOwned,Unavailable };
struct ActorBootstrap {
    ActorBootstrapPhase phase=ActorBootstrapPhase::Unavailable;
    SessionApplicationKey world{},actor{};
    std::uint64_t incarnation=0,actorRevision=0,configurationRevision=0,worldRevision=0;
    bool financialEnabled=false;
    // Host-produced bounded financial projection only. Not raw HOP1, not a
    // complete actor, and never a client-supplied state/grant. Actor==player is
    // the current ledger contract; returning linkage comes from the host store.
    std::string privateStateJson;
    // Native characters keep their actual perks/private simulation locally.
    // This permit authorizes only a world/player-bound local creation flow.
    std::optional<NativeClientPermit> nativePermit;
};
using ActorBootstrapProvider=std::function<ActorBootstrap(const AuthenticatedActionContext&)>;
// A recognized mutation handler owns its domain transaction/durable dedup and
// returns that receipt directly. nullopt leaves an unsupported action to the
// bridge. The bridge MUST NOT wrap it in a second ReceiptStore::Record.
using NativeActionHandler=std::function<std::optional<std::string>(const AuthenticatedActionContext&,std::string_view)>;
}
