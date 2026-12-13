#pragma once
#include "native-client-character.hpp"
#include "../ledger/shared-stock-custody.hpp"
#include "native-trade-journal.hpp"
#include "native-wallet-epoch.hpp"
#include "../gameplay/native-client-world.hpp"
#include <memory>

namespace stonks::clientwallet {
// Trusted local profile setup only. Pins the ordinary base/child ancestry;
// creates only the fixed numeric incarnation directory, never copies journals.
bool PrepareCharacterJournalRoot(const std::filesystem::path& base,std::uint64_t incarnation)noexcept;
using Key=custody::Key;
enum class Code {Reserved,Applied,Refunded,Duplicate,Pending,InvalidInput,WrongBinding,
 InsufficientCash,InsufficientShares,PersonalLimit,UnsupportedShape,Conflict,StorageFailure,
 NativeFailure,RecoveryPending,WrongThread,Unavailable};
struct Result {Code code=Code::Unavailable;std::uint64_t localFee=0;
 const char* stage="input";
 bool escrowPending=false,applied=false,refunded=false,recoveryPending=false;
 // No native-save/journal atomicity or remote wallet validation is claimed.
 bool crashRecoveryComplete=false,serverWalletValidated=false,wholeActorReady=false;};
struct Callbacks {
 // Existing, explicit private directory, OUTSIDE native save roots. No mkdir.
 std::filesystem::path journalRoot;
 // Revalidate the actual saved local character at every mutation boundary.
 std::function<std::optional<clientcharacter::LocalCharacter>()> currentCharacter;
 // Trusted issuer registry binding; a native array slot is not an issuer ID.
 std::function<bool(const custody::Quote&,unsigned)> issuerCurrent;
 // Actual authenticated AND applied host frame for this current local actor.
 // Needed only for a NEW reservation; pending/duplicate/Resolve paths do not
 // gain or lose recovery rights when market/private availability changes.
 std::function<std::optional<clientworld::Snapshot>()> currentWorld;
};
struct JournalEvidence {
 clientjournal::Phase phase=clientjournal::Phase::Prepared;
 std::uint64_t byteCount=0;custody::Digest fingerprint{};
 bool operator==(const JournalEvidence&)const=default;
};
struct CompletedTrade {
 custody::Quote quote;custody::Receipt receipt;std::uint64_t localFee=0;
 Code result=Code::Unavailable;std::vector<JournalEvidence> journals;
};
struct CompletedFrontier {
 clientcharacter::LocalCharacter character;
 // Process-local successful-resolution order, NOT a native save sequence.
 std::uint64_t ordinal=0;custody::Digest fingerprint{};
 std::vector<CompletedTrade> trades;
 // Absent means byte-compatible NCWF1. A resumed epoch contains ONLY its new
 // trades; the immutable old prefix is referenced by this Store-bound anchor.
 std::optional<EpochData> epoch;
 // Only on the initial session's saves. The Store fingerprints this
 // separately from trades, which start at ordinal zero even with a perk.
 std::vector<HeldIssuer> opening;
 bool nativeSaveCorrespondence=false,crashRecoveryComplete=false;
 bool serverWalletValidated=false,wholeActorReady=false;
};
struct AcceptedReplayInputs {
 custody::Quote quote;custody::Receipt receipt;
 clientjournal::Record prepared,acceptance;
 custody::Key epoch{};custody::Digest epochFingerprint{},sourcePrivateFingerprint{},loadedPrivateFingerprint{};
};
// Only the owner that actually restored/read back the exact native pretrade
// save can seal this local replay grant. No DATA/GML constructor or file path.
class AcceptedReplay {
 friend class clientrejoin::NativeClientRejoin;
 friend class NativeClientTradeWallet;
 explicit AcceptedReplay(AcceptedReplayInputs input):inputs_(std::move(input)){}
 AcceptedReplayInputs inputs_;
};
class NativeClientTradeWallet {
public:
 NativeClientTradeWallet(YYTK::YYTKInterface*,bool steam,Callbacks);
 ~NativeClientTradeWallet();
 bool Bind(DWORD engineThread,const clientcharacter::LocalCharacter&)noexcept;
 bool BindResumed(DWORD engineThread,const clientcharacter::LocalCharacter&,const ResumeEpoch&)noexcept;
 // One regular LONG issuer, host fee=0, whole_yen_v1 gross. Client fee is
 // independently computed from actual native kommisia at reservation time.
 Result Reserve(const custody::Quote&,unsigned nativeSlot,bool newsOffer=false)noexcept;
 // Rebuild local escrow from an already accepted, authenticated operation.
 // Never requotes, executes on the host, applies days or changes shared state.
 Result ReserveRecovered(const AcceptedReplay&)noexcept;
 // Only an authenticated immutable HOST receipt may enter this method.
 // Missing/timeout/disconnect is NOT rejection: retain Pending and retry the
 // SAME quote. Root must interlock ALL native guest stock mutations and
 // private corporate-action apply while BlocksNativeTrading() is true.
 Result Resolve(const custody::Quote&,const custody::Receipt&)noexcept;
 std::optional<custody::Quote> Pending()const;
 // Detached fixed-schema private intent, not a receipt or replay grant. The
 // coordinator persists it against the actual pretrade save before Execute.
 std::optional<std::string> AcceptancePlan()const noexcept;
 // Trusted engine-thread COPY, only after complete authenticated Resolve and
 // durable terminal journal/readback. Invalidated before the next new Reserve.
 // A later native day can change private DATA: this is a trade frontier, NOT
 // a cash snapshot, save proof, file-import permission or checkpoint grant.
 std::optional<CompletedFrontier> CompletedForCheckpoint()const noexcept;
 bool BlocksNativeTrading()const noexcept;
 bool RecoveryPending()const noexcept;
 bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
