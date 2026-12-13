#pragma once
#include "native-client-checkpoint.hpp"
#include <filesystem>
#include <memory>

namespace stonks::clientcheckpointstore {
using Key=hostopening::Key;using Digest=hostopening::Digest;
enum class Code {Stored,Duplicate,Missing,Conflict,InvalidInput,Capacity,Busy,Corrupt,StorageFailure};
inline unsigned Schema(const clientwallet::CompletedFrontier& frontier) noexcept {
 return frontier.epoch?2u:frontier.opening.empty()?1u:3u;
}
struct Record {
 unsigned schema=1;Key receiptId{};Digest fingerprint{};
 clientcheckpoint::Observation observation;
 bool historicalFileGenerationOnly=true,nativeBytesArchived=false;
 bool nativeSaveCorrespondence=false,crashRecoveryComplete=false;
 bool serverWalletValidated=false,wholeActorReady=false;
};
struct Result {Code code=Code::StorageFailure;std::optional<Record> record;};
struct EpochResult {Code code=Code::StorageFailure;std::optional<clientwallet::ResumeEpoch> epoch;};
inline constexpr std::size_t MaxHistoryRecords=32,MaxHistoryTrades=4096;
struct History {
 std::vector<Record> records; // verified oldest -> EXACT requested leaf
 // Exact immutable Store lookups referenced by owner allocation releases.
 // These can be intermediate saves in an epoch, not resume ancestors. They
 // never add trades/epochs to records or change the requested leaf.
 std::vector<Record> releaseWitnesses;
 std::vector<clientwallet::CoveredJournal> journals; // sorted full ancestry union
 std::vector<Key> coveredQuotes; // sorted membership IDs, not execution order
 // Last locally recorded trade/epoch revision. Authenticated closure replay
 // may advance it; this structural history does not authorize a resume.
 std::uint64_t totalOrdinal=0,endPlayerRevision=0;
 bool historicalFileGenerationOnly=true,nativeBytesArchived=false;
 bool nativeSaveCorrespondence=false,crashRecoveryComplete=false;
 bool serverWalletValidated=false,wholeActorReady=false,rejoinAuthorized=false;
};
struct HistoryResult {Code code=Code::StorageFailure;std::optional<History> history;};
// Shape/canonical consistency ONLY. These functions do not authenticate an
// Observation, prove its origin, read native files or authorize any recovery.
bool ValidateObservation(const clientcheckpoint::Observation&)noexcept;
std::optional<Digest> FingerprintObservation(const clientcheckpoint::Observation&)noexcept;
// Trusted root calls Prepare only with the ACTUAL native evidence getter DTO.
// Metadata and bounded financial observations only: native save BYTES are NOT
// archived. Lookup verifies this private DB, never current native file contents.
// No JSON importer, automatic latest, adoption, refund, grant or native setter.
// One immutable observation per world/player/incarnation/native sequence in
// its fixed native slot. Multiple native saves at one trade frontier are valid.
// Exact duplicate precedes monotonic checks. New generations increase sequence
// and retain/extend the exact completed trade prefix without ordinal regression.
// Existing good records never change; there is no automatic latest fallback.
// Private root must be separate from the fixed trusted native game directory.
// System32 SQLite FULL synchronous transactions + verified payload readback.
class Store {
public:
 Store(const std::filesystem::path& trustedPrivateRoot,const std::filesystem::path& trustedNativeGameRoot);
 ~Store();Store(const Store&)=delete;Store& operator=(const Store&)=delete;
 Result Prepare(const clientcheckpoint::Observation&);
 Result LookupReceipt(const Key&);
 // Shared-action ancestry only. Does not select which personal save to load.
 Result LookupResourceHead(const Key& world,const Key& player,std::uint64_t incarnation);
 // Read-only early check for the exact selected receipt. Conflict means a
 // newer committed observation exists in this character's active history. Never selects a
 // substitute save or grants a load lease; BeginResumeEpoch checks again.
 Code CheckResumeParent(const Key& exactReceipt);
 // Trusted local cold-world recovery only. Selects an earlier personal save
 // ONLY when no shared-action frontier or complete journal inventory changed.
 // A no-trade resume epoch alone does not change that resource frontier.
 // Keeps every later immutable observation; grants no native load/rejoin lease.
 // The caller must verify the native file and matching restored world date.
 Code SelectRecoveryParent(const Key& exactReceipt,const Key& restoredWorldGeneration,
     const std::vector<clientwallet::CoveredJournal>& actualJournalInventory);
 // Explicit local native Save selection under the trusted-owner model. Same
 // unchanged-frontier/inventory gates as cold recovery, with a separate audit
 // identity; grants no host rollback, native load lease or financial authority.
 // Caller verifies the exact selected native bytes; host reconciliation and
 // native calendar/readback checks still run before a character becomes ready.
 Code SelectExplicitResumeParent(const Key& exactReceipt,
     const std::vector<clientwallet::CoveredJournal>& actualJournalInventory);
 Result LookupFrontier(const Key& world,const Key& player,std::uint64_t incarnation,std::uint64_t ordinal);
 // Exact actual catalog row only. A newer unobserved native save is Missing;
 // LookupFrontier returns Conflict when several generations share an ordinal.
 Result LookupNativeRow(const Key& world,const Key& player,std::uint64_t incarnation,const worldwitness::IndexRow&);
 // The proof is mintable only by the actual rejoin lease owner, after its
 // load/canonical/host reconciliation gates. Store independently resolves the
 // immutable parent and complete old history before committing the epoch.
 EpochResult BeginResumeEpoch(const clientwallet::ResumeProof&);
 // Actual immutable DB rows only, inside one read transaction. No latest
 // fallback/import, networking, native I/O, load permit or authority grant.
 HistoryResult ResolveHistory(const Key& exactLeafReceipt);
private:
 struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
