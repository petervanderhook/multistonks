#pragma once
#include "../title-menu/host-creation-binding.hpp"
#include "native-client-cash-grant.hpp"
#include <functional>
#include <memory>

namespace stonks::clientcharacter {
// This mode owns only the native local character/save. Shared market/event and
// trade application are separate host-authorized adapters, not actor Ready.
enum class OwnershipMode {NativeClientOwnedCharacters};
struct JoinWorld {
    titlemenu::ClientLocalAuthority authority;
    // Authenticated server world rules. Native character name/perks are chosen
    // in the ORIGINAL forms; no client balances/assets are accepted here.
    titlemenu::HostCreationRequest nativeRules;
};
struct LocalCharacter {
    titlemenu::ClientLocalAuthority affinity;
    creation::Record localCreation; // local provenance ID != remoteWorld
    std::int64_t controller=-1;
    bool nativeCharacterPresent=false,nativeSaveListed=false;
    bool serverActorReady=false,serverFinancialAuthority=false;
};
enum class Phase {Idle,WaitingProfile,WaitingGrant,OpeningNative,PickingSlot,Selecting,WaitingNativeSave,LocalCharacter,Cancelled,Failed};
struct Callbacks {
    // Per-profile private journal, outside native save directories. Never the
    // old host provenance root, and never a client-controlled wire path.
    std::filesystem::path creationJournalRoot;
    // Native bridge builds this from AUTHENTICATED Join/bootstrap. Returning
    // null invalidates the flow; no untrusted GML JSON or packet is a permit.
    std::function<std::optional<JoinWorld>()> joinedWorld;
    std::function<bool(const titlemenu::ClientLocalAuthority&)> bindProfile;
    std::function<bool(const titlemenu::ClientLocalAuthority&,unsigned slot)> reserveSlot;
    // Root owns authenticated Submit/Take(expectedID) and may defer while a
    // bootstrap is in flight. Both callbacks must be idempotent per affinity.
    // Registered surviving native characters never supply an applicable fact.
    std::function<bool(const JoinWorld&)> requestCashGrant;
    std::function<std::optional<cashgrant::Fact>(const JoinWorld&)> readCashGrant;
    // Fixed local human-readable error only (including Returning), never raw
    // native errors, private payloads or credentials. Null means still pending.
    std::function<std::optional<std::string>(const JoinWorld&)> cashGrantFailure;
    std::function<void(const std::string&)> log;
};
class NativeClientCharacter {
public:
    NativeClientCharacter(YYTK::YYTKInterface*,bool steam,titlemenu::HostCreationBinding&,Callbacks);
    ~NativeClientCharacter(); // checked Shutdown must release binding callbacks first
    // Called only at the outer engine-thread cursor boundary. Tick consumes a
    // bounded numeric local UI request, never a client-selected authority.
    void Tick(DWORD engineThread);
    bool Begin(DWORD engineThread);
    // EXACT bridge seam: binding.AfterControllerCreate AFTER original native
    // o_control.Create, BEFORE native name/birthday/perk forms or gostart. Only
    // money/start_money are written, once for this local creation/controller.
    // Native presets and later native perk/asset/TrueBusinessman effects stay
    // original. False for owned creation is a continuation failure, not a grant.
    bool AfterControllerCreate(DWORD engineThread);
    void Invalidate()noexcept;
    Phase CurrentPhase()const noexcept;
    bool OwnsLocalCreation()const noexcept;
    std::optional<LocalCharacter> Current()const;
    bool CanShutdown()const noexcept;
    bool Shutdown();
    static constexpr OwnershipMode Mode=OwnershipMode::NativeClientOwnedCharacters;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Phase)noexcept;
}
