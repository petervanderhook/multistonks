#pragma once
#include "../actor-initialization/native-client-checkpoint.hpp"
#include "client-custody-protocol.hpp"
#include "owner-custody-release.hpp"
#include <span>

namespace stonks::clientreconcile {
inline constexpr std::size_t MaxJournalFiles=32768,MaxJournalBytes=32u*1024u*1024u;
struct Source {
    custody::Context context;custody::Key host{};
    std::uint64_t incarnation=0,configurationRevision=0,creationEpoch=0,connectionGeneration=0;
};
struct JournalFile {std::string basename,bytes;};
struct MarketIssuer {unsigned slot=0;custody::Key issuer{};std::uint64_t generation=0;};
enum class Code {Matched,InvalidCheckpoint,WrongSource,JournalMismatch,
    ReceiptMismatch,UncheckpointedHostChange,PositionMismatch,IssuerMismatch,
    UnsupportedFinancialFamily,OwnerDecreaseRequired,Capacity,Unavailable};
struct Result {
    Code code=Code::Unavailable;
    bool localJournalHistoryMatched=false,hostReceiptsMatched=false;
    bool currentCustodyMatched=false,heldIssuerBindingsMatched=false;
    std::vector<ownerrelease::Reduction> ownerReductions;
    // This DATA comparison does not open/load a save, authenticate a packet,
    // issue a load lease, replay/refund a trade, or attest a remote wallet.
    bool nativeSaveCorrespondence=false,crashRecoveryComplete=false;
    bool serverWalletValidated=false,wholeActorReady=false,rejoinAuthorized=false;
};
// Root supplies the exact persisted observation, safe-worker copies of ALL
// .nwe files in its fixed private directory, authenticated immutable HOST
// recovery receipts IN FRONTIER ORDER, and a fresh authenticated custody status.
// Market mapping must come from the existing trusted host snapshot/issuer
// derivation, never fields from a local save or this journal. This function
// verifies DATA consistency only; it cannot establish those provenances.
// Same host session only; a persisted host restart binding is a separate gate.
Result Compare(const clientcheckpoint::Observation&,const Source& authenticated,
    std::span<const JournalFile> actualJournalFiles,
    std::span<const custody::Receipt> authenticatedRecoveryReceipts,
    const clientcustody::Status& authenticatedCurrentStatus,
    std::span<const MarketIssuer> actualCurrentMarket)noexcept;
const char* Name(Code)noexcept;
}
