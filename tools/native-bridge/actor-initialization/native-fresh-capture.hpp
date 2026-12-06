#pragma once
#include "actor-initialization.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
#include <filesystem>
#include <functional>
#include <memory>
#include <span>
#include <string>
namespace stonks::initialization {
// Integration contract:
// - Root must first pass pinned executable/data/YYTK guards. Constructor only
//   checks native-fresh-actor-probe.enabled; it never installs or runs scripts.
// - Arm only from a trusted engine callback using GetHostBootstrap identities;
//   never expose Arm/Before* to packets. One object handles one creation epoch.
// - gostart is a native question script-reference callback (Steam Draw0 RVA
//   1ED72E8 registration), so its return address is generic runner dispatch.
//   Completion instead requires the active original gostart lease, exact
//   mods_call_event caller return RVA87ABC8/86D5E8 and exact string argument0.
//   Installation validates the corresponding E8 native caller target/ownership.
// - Capture happens BEFORE original after_creating_character mod callbacks and
//   before savegame; it is the native seed, not arbitrary third-party mod awards.
// - Reads only canonical traits structs (legacy selection rejected), controller
//   money_plus/money_debt/t_bonus_rep, native cash/arrays/asset/log counts,
//   fees/access fields. check_level_rep is the only extra script called: pinned
//   myhouses/mycar are specifically live controller fields, not global fallbacks.
//   read-only char helper, categories0..6 each must return integral level<5.
//   Native exchange bonus defaults0 and changes only at level>=5, so supported
//   zero bonus is proven without guessing its formula/static category argument.
//   ordinaryAccess concerns profile bankruptcy/insider/company-start/debt/short
//   eligibility only. World holiday/weekend/market closure never blocks seed
//   capture; the separate stock-quotes Snapshot.marketOpen gate governs quotes.
// - Unknown field/type/predicate aborts with fixed Stage metadata only, never
//   logs balances. No financial helper, normalization, save, award or gostart
//   reexecution. Ordinary native gameplay always calls original exactly once.
// - Returned records always spendable=false; root persists/reviews them before
//   any economic integration. These hooks do not detect arbitrary outside mods
//   that independently mutate the native world; isolated pinned-copy proof is
//   still required. Shutdown preflight must precede every module's teardown.
class NativeFreshCapture {
public:
    using Log=std::function<void(const std::string&)>;
    NativeFreshCapture(YYTK::YYTKInterface*,Aurie::AurieModule*,Edition,
        const std::filesystem::path&,Log);
    ~NativeFreshCapture(); // caller MUST first complete checked Shutdown
    NativeFreshCapture(const NativeFreshCapture&)=delete;
    NativeFreshCapture& operator=(const NativeFreshCapture&)=delete;
    // Trusted actual engine callback, host-bootstrap only, before creation.
    bool Arm(const Key& session,const Key& seedId,std::uint64_t nonce,std::span<const Key> approvedRoster);
    // Trusted engine thread: on host-bootstrap loss/session change or first
    // actual ready-world Step (not reconstruction/generation Other10). Revokes
    // new capture/mints, preserves observed records, never clears active depth.
    // Before Arm it is a no-op. During gostart it latches failure until exit.
    void Invalidate()noexcept;
    std::span<const ActorRecord> ObservedRecords()const noexcept;
    bool CanShutdown()const noexcept;
    bool Shutdown();
    bool Allowed()const noexcept;
    const char* Stage()const noexcept;
    // Detour adapters; not network/public commands. Root must never expose them.
    void BeforeGostart();
    void AfterGostart()noexcept;
    void BeforeMods(YYTK::CInstance*,int,YYTK::RValue**,void* nativeReturnAddress);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
