#pragma once
#include "native-client-trade-wallet.hpp"
#include "../gameplay/native-client-world.hpp"
#include "../gameplay/native-host-stock-guard.hpp"
#include "../src/native-session-bridge.hpp"
#include "../actor-initialization/client-checkpoint-store.hpp"

namespace stonks::clienttrades {
using CodeEvent=FunctionWrapper<bool(YYTK::CInstance*,YYTK::CInstance*,YYTK::CCode*,YYTK::RValue*,int)>;
struct Callbacks {
    std::filesystem::path journalRoot;
    std::function<std::optional<clientcharacter::LocalCharacter>()> currentCharacter;
    // Actual rejoin owner only: immutable Store-sealed epoch for this exact
    // loaded character. Missing proof retains the fresh Bind journal guard.
    std::function<std::vector<custody::SplitReceipt>(const clientcharacter::LocalCharacter&)> pendingTransfers;
    std::function<std::optional<clientwallet::ResumeEpoch>(const clientcharacter::LocalCharacter&)> resumedEpoch;
    std::function<std::optional<clientworld::Snapshot>()> currentWorld;
    std::function<std::optional<gameplay::CommodityPrices>()> commodityPrices;
    std::function<bool(std::int64_t controller)> guestController;
    // Trusted ordinary-save observer only. Holds new reservations while its
    // actual native serialization/file-generation lease is outstanding.
    std::function<bool()> checkpointBusy;
    // Root-owned native save provider and immutable Store readback. Allocation
    // release never writes personal finances or mints a resume epoch.
    std::function<std::optional<custody::Key>(const clientcharacter::LocalCharacter&)> beginAllocationCheckpoint;
    std::function<std::optional<clientcheckpointstore::Record>(const clientcharacter::LocalCharacter&,const custody::Key&)> allocationCheckpoint;
    // Latest authenticated frame, even while the local native day catches up.
    std::function<std::optional<clientworld::Snapshot>()> allocationWorld;
    // Let an already-started property transaction finish before taking its
    // native-save boundary; it may itself be waiting for stock quiescence.
    std::function<bool()> allocationReady;
    // Opt-in local scheduler regression only: hold the first status poll
    // through one real native day. No financial or custody changes.
    bool passiveAllocationProbe=false;
    std::function<void(const std::string&)> log;
};
class NativeClientTrades {
public:
    NativeClientTrades(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,game::NativeSessionBridge&,Callbacks);
    ~NativeClientTrades();
    void Tick(DWORD engineThread);
    std::optional<clientcharacter::LocalCharacter> InterruptedSaveOwner(const game::JoinBootstrap&)const;
    // Finish existing checkpoints without submitting drafts. Only durable,
    // already submitted quotes may be retried after a link loss.
    bool DrainInterruptedPoll(const game::JoinBootstrap&)noexcept;
    bool RetainInterruptedExecution()noexcept;
    bool ContinueInterruptedExecution(DWORD engineThread)noexcept;
    enum class Opening {Empty,Waiting,Confirmed};
    Opening PrepareOpening(const clientcharacter::LocalCharacter&,const clientworld::Snapshot&,DWORD);
    // Bounded local diagnostic only; does not change holdings or custody.
    void ObservePersonalShares(const char* stage)noexcept;
    // Before any frame may remove/replace an existing issuer, obtain its
    // immutable owner-filtered disposition. Holds native day/mirror and trades
    // until the original private outcome has completed on actual Step Self.
    bool PrepareCompanyClosures(const clientworld::Snapshot&)noexcept;
    void RunCompanyClosures(YYTK::CInstance* actualController,DWORD)noexcept;
    // Own the actual regular stock commit boundary BEFORE its native original.
    // Network requests are deferred to the outer engine-thread Tick.
    bool HandleStock(CodeEvent&,DWORD engineThread,const char* eventName);
    bool PortfolioReserved()const noexcept;
    // Owner reductions have already happened in native gameplay. Before a
    // durable release quote exists they reserve no shares or cash. Let days
    // continue so old-date offers can expire and closed markets can reopen;
    // the root still separately holds the actual async save boundary.
    bool PersonalDayReserved()const noexcept;
    bool AllocationRecoveryRequired()const noexcept;
    // Engine-thread lifecycle gate: no in-flight order, quote, receipt or
    // unresolved wallet transaction may be abandoned by character retirement.
    bool QuiescentForRetirement()const noexcept;
    // Trusted local retirement handoff only; keeps the session/callbacks but
    // drops the completed old wallet before another native character is born.
    bool ResetAfterRetirement()noexcept;
    // Trusted outer engine/save coordinator only. No save/rejoin authorization.
    std::optional<clientwallet::CompletedFrontier> CompletedForCheckpoint()const noexcept;
    bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
