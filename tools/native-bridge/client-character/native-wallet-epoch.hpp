#pragma once
#include "native-client-character.hpp"
#include "native-trade-journal.hpp"
#include "client-custody-protocol.hpp"
#include "owner-custody-release.hpp"
#include "../actor-initialization/native-world-witness.hpp"

namespace stonks::clientrejoin {class NativeClientRejoin;}
namespace stonks::clientcheckpointstore {class Store;}
namespace stonks::clientwallet {
inline constexpr std::size_t MaxEpochDepth=32,MaxHistoryJournals=32768;
struct CoveredJournal {std::string basename;std::uint64_t byteCount=0;custody::Digest fingerprint{};bool operator==(const CoveredJournal&)const=default;};
struct HeldIssuer {custody::Key issuer{};std::uint64_t generation=0,quantity=0;unsigned slot=0;bool operator==(const HeldIssuer&)const=default;};
// Explicit local owner-selected save, separate from the validated shared-action
// checkpoint ancestor. It makes no claim about a failed serialization observer.
struct OwnerNativeSave {
 worldwitness::IndexRow row;
 std::uint64_t byteCount=0;
 custody::Digest sha256{};
 bool operator==(const OwnerNativeSave&)const=default;
};
bool ValidOwnerNativeSave(const OwnerNativeSave&,const worldwitness::IndexRow& resourceParent)noexcept;
struct CheckpointAnchor {
 custody::Key receipt{};custody::Digest recordFingerprint{},frontierFingerprint{},sourcePrivateFingerprint{},loadedPrivateFingerprint{};
 worldwitness::IndexRow nativeRow;
 std::uint64_t ordinal=0,playerRevision=0;
 // Canonical issuer order. Slots must have been uniquely derived from the
 // actual authenticated registry; native array indices are never issuer IDs.
 std::vector<HeldIssuer> held;
};
struct EpochData {
 // Retain decoded revision: NCWA2 hashes must never be re-encoded as NCWA3.
 unsigned format=3;
 custody::Key id{};CheckpointAnchor anchor;clientcharacter::LocalCharacter character;
 std::uint64_t depth=0,journalCount=0;custody::Digest inventoryFingerprint{},fingerprint{};
 std::string journalRoot;
 std::optional<OwnerNativeSave> ownerNativeSave; // NCWA4 only; NCWA2/3 unchanged
 // This epoch permits only bounded native character / financial-subset work.
 bool financialSubsetOnly=true,nativeCharacterOnly=true;
 bool serverWalletValidated=false,wholeActorReady=false;
};
struct ResumeInputs {
 // source is the immutable persisted raw snapshot. loaded is the actual
 // successful post-warm-up readback, AFTER immediate canonical match. Native
 // serialization may change numeric kinds/bits; neither hash replaces the other.
 custody::Key parentReceipt{};custody::Digest parentFingerprint{},sourcePrivateFingerprint{},loadedPrivateFingerprint{};
 clientcharacter::LocalCharacter current;
 std::filesystem::path journalRoot;
 std::vector<CoveredJournal> actualVerifiedJournalInventory;
 std::uint64_t authenticatedPlayerRevision=0;
 std::vector<HeldIssuer> authenticatedHeldIssuers;
 // Actual readonly reconciliation owner only; not a remote financial grant.
 std::vector<clientcustody::CompanyClosure> authenticatedClosures;
 std::vector<ownerrelease::Record> authenticatedOwnerReleases;
 std::vector<custody::SplitReceipt> authenticatedSplits;
 std::optional<OwnerNativeSave> ownerNativeSave;
 std::array<std::uint64_t,30> ownerNativeHeld{};
 bool ownerNativeNoPending=false;
};
// Only the ACTUAL native load-lease owner may mint this proof, after Store /
// current native-file hash / canonical restored readback / normal warm-up /
// authenticated receipts+status / issuer+ALL-journal checks. No public factory,
// wire/GML importer, boolean approval, defaults or caller-supplied effects.
class ResumeProof {
 friend class clientrejoin::NativeClientRejoin;
 friend class clientcheckpointstore::Store;
 explicit ResumeProof(ResumeInputs input):inputs_(std::move(input)){}
 ResumeInputs inputs_;
public:ResumeProof(const ResumeProof&)=default;ResumeProof(ResumeProof&&)=default;
};
// Constructible only by the actual private Store after resolving the parent
// receipt and committing this immutable epoch. DATA inspection grants nothing.
class ResumeEpoch {
 friend class clientcheckpointstore::Store;
 ResumeEpoch(EpochData e,std::vector<CoveredJournal> j,std::vector<custody::Key> q):data_(std::move(e)),journals_(std::move(j)),quotes_(std::move(q)){}
 EpochData data_;std::vector<CoveredJournal> journals_;std::vector<custody::Key> quotes_;
public:
 ResumeEpoch(const ResumeEpoch&)=default;ResumeEpoch(ResumeEpoch&&)=default;
 const EpochData& Data()const noexcept{return data_;}
 const std::vector<CoveredJournal>& Journals()const noexcept{return journals_;}
 const std::vector<custody::Key>& CoveredQuotes()const noexcept{return quotes_;}
};
bool SameCharacter(const clientcharacter::LocalCharacter&,const clientcharacter::LocalCharacter&)noexcept;
// Identity-bound empty trade history. This is not a trade or a money grant.
std::optional<custody::Digest> InitialFrontier(const clientcharacter::LocalCharacter&)noexcept;
std::optional<custody::Digest> FingerprintInventory(const std::vector<CoveredJournal>&)noexcept;
std::optional<std::string> EncodeEpoch(const EpochData&)noexcept;
std::optional<EpochData> DecodeEpoch(std::string_view)noexcept;
std::optional<custody::Digest> FingerprintEpoch(const EpochData&)noexcept;
std::optional<custody::Digest> EpochStep(const EpochData&,const custody::Digest& previous,
 const custody::Digest& exactLegacyTradeDigest,std::uint64_t epochTradeIndex)noexcept;
// NCWE2 wraps the EXACT legacy NCWE1 body with immutable epoch bindings.
// Legacy Decode remains unchanged. These helpers do not read/write files.
struct EpochJournal {custody::Key epoch{};custody::Digest epochFingerprint{};clientjournal::Record record;};
std::optional<std::string> WrapEpochJournal(std::string_view actualLegacy,const EpochData&)noexcept;
std::optional<EpochJournal> DecodeEpochJournal(std::string_view basename,std::string_view)noexcept;
}
