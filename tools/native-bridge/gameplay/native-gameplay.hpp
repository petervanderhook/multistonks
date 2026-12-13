#pragma once
#include "../title-menu/creation-store.hpp"
#include "../actor-initialization/host-opening-store.hpp"
#include "../actor-initialization/native-world-observation.hpp"
#include "../actor-initialization/native-host-checkpoint.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
#include <algorithm>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
namespace stonks::game {class NativeSessionBridge;struct AuthenticatedActionContext;}
namespace stonks::custody {struct Intent;}
namespace stonks::actorcontext::calendar {class NativeCalendarObserver;}
namespace stonks::quoteprobe {class NativeQuoteProbe;}
namespace stonks::hostload {class NativeHostLoad;}
namespace stonks::gameplay {
inline constexpr std::uint64_t NativeConfigurationRevision=1;
struct NativeHostWorld {
    creation::Key world{},session{};std::int64_t controller=-1;std::uint64_t economicRevision=0;
    creation::Key host{};std::uint64_t configurationRevision=0;
};
// Retained original creation provenance, exposed only after actual saved-world
// matching and native host binding. No incarnation, spending or replacement
// permission is inferred from this value. The initial host identity registry
// must durably register its explicit first incarnation separately.
struct NativeSavedHostOpening {
    creation::Record creation;hostopening::Record opening;
    // Set only by the actual native host-load adoption, never a packet/import.
    std::optional<std::int64_t> resumedController;
};
namespace detail {
// Trusted value-only binding, not a peer importer or a new save proof. The
// caller must obtain opening from its actual immutable Store lookup and proof
// from NativeSaveEvidence's gated getter. Old/missing evidence stays pending.
inline bool MatchesSavedOpening(const creation::Record& pending,const hostopening::Record& opening,
    const saveevidence::WorldObservation& proof) noexcept {
    const auto& p=opening.opening.provenance;const auto& s=proof.submission;const auto& c=s.context;
    const auto nonzero=[](const auto& value){return std::any_of(value.begin(),value.end(),[](auto n){return n!=0;});};
    return opening.phase==hostopening::Phase::PreparedRawCapture&&nonzero(opening.receiptId)&&nonzero(opening.fingerprint)
        &&p.world==pending.worldId&&p.session==pending.context.session&&p.host==pending.context.host
        &&p.requestId==pending.context.requestId&&p.requestId&&p.creationEpoch&&p.controllerId>=0
        &&proof.openingReceiptId==opening.receiptId&&proof.openingFingerprint==opening.fingerprint
        &&s.openingProvenance==p&&c.world==p.world&&c.session==p.session&&c.host==p.host
        &&c.creationEpoch==p.creationEpoch&&c.controllerId==p.controllerId&&c.edition==p.edition
        &&c.slot==pending.context.slotKey&&s.pendingRow.slot==c.slot
        &&proof.result.code==savewitness::Code::FileGenerationMatched&&proof.result.fileSetGenerationsMatched
        &&proof.result.nativeRowWitnessBound&&proof.result.ticket==s.ticket
        &&proof.result.worldJobId==s.worldJobId&&proof.commit.worldJobId==s.worldJobId
        &&proof.result.indexJobId==proof.commit.indexJobId;
}
}
// Binds an actually saved native host world independently of guest finance.
// Normal native perk selection owns this world's clock and public market.
// Native-client custody is separate from the dormant server-private financial
// factory. It owns shared share quantities only, never a client's wallet.
class NativeGameplay {
public:
    using Log=std::function<void(const std::string&)>;
    NativeGameplay(YYTK::YYTKInterface*,Aurie::AurieModule*,game::NativeSessionBridge*,quoteprobe::NativeQuoteProbe*,
        bool steam,std::filesystem::path privateRoot,Log,
        actorcontext::calendar::NativeCalendarObserver* calendar=nullptr,
        const std::filesystem::path& localConfigurationDirectory={});
    ~NativeGameplay();
    void Tick(DWORD engineThread,const std::optional<creation::Record>&,
        const std::optional<saveevidence::WorldObservation>&);
    // Fixed isolated development fixture only; never invoked by wire actions.
    // Self must come directly from the original o_control Step callback.
    void RunLocalCompanyFixture(DWORD,YYTK::CInstance* actualController)noexcept;
    // Financial supply protection only. NativeStockTime separately retains
    // owned-world clock scope even while no guest factory is available.
    bool Active()const noexcept;
    bool WorldAvailable()const noexcept;
    // Actual normal-return host load only; retains existing ledgers. Requires
    // exact recorded receipt/custody revisions and native market correspondence.
    bool ResumeSavedHost(DWORD,hostload::NativeHostLoad&);
    bool OwnsWorldClock()const noexcept;
    std::optional<NativeHostWorld> HostWorld()const noexcept;
    // Remains available through native character loss / financial suspension.
    // Exact current host session and sole original controller still required.
    std::optional<NativeSavedHostOpening> SavedHostOpening()const noexcept;
    // Ordinary host-save identity only, with an already reconciled native
    // market/custody revision. Root supplies the typed company-generation view.
    std::optional<hostcheckpoint::Source> HostCheckpointOwner()const noexcept;
    // Engine-thread serial. Ordinary price ticks do not dirty player records.
    std::uint64_t PlayerChangeSerial()const noexcept;
    bool ConfirmStockThrough(std::uint64_t revision) noexcept;
    // Existing durable custody registrations, not a connected-peer count.
    unsigned RegisteredNativeGuests()const noexcept;
    // Trusted host lifecycle only, never a packet boolean. Default unavailable.
    // Root's cooperative client lifecycle coordinates escrow and exact durable
    // quote retries before execution. No remote-wallet attestation or native
    // save atomicity is claimed; walletValidated remains false.
    using CustodyExecutionGate=std::function<bool(const game::AuthenticatedActionContext&,const custody::Intent&)>;
    bool SetCustodyExecutionGate(CustodyExecutionGate);
    bool BeforeNativeHostStock(unsigned slot,std::int64_t delta);
    bool ReconcileNativeHostStock();
    bool DeferReverseSplit(YYTK::CInstance*,unsigned slot,unsigned factor)noexcept;
    // Exact original HOST delete-company boundary, engine-thread local only.
    // Copies before/normal-return DATA for durable retention outside the
    // native script. Does not grant custody disposition or financial apply.
    bool ObserveNativeCompanyDelete(YYTK::CInstance*,YYTK::CInstance*,int,
        YYTK::RValue**,std::uint64_t callerRva,bool originalReturned)noexcept;
    bool ObserveNativeCompanyMerge(YYTK::CInstance*,YYTK::CInstance*,int,
        YYTK::RValue**,std::uint64_t callerRva,bool originalReturned,const YYTK::RValue* result)noexcept;
    void Suspend()noexcept;
    bool CanShutdown()const noexcept;
    bool Shutdown();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
