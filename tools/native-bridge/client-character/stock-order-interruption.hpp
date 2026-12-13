#pragma once
#include "native-checkpoint-journals.hpp"
#include "../actor-initialization/client-checkpoint-store.hpp"

namespace stonks::stockinterruption {
// Detached local reference to an ACTUAL Store-returned checkpoint. This is
// neither a wire message nor a financial/rejoin permission by itself.
struct Anchor {
 custody::Key world{},player{},receipt{};custody::Digest checkpoint{};
 std::uint64_t incarnation=0;
 std::optional<std::pair<custody::Key,custody::Digest>> epoch;
 bool operator==(const Anchor&)const=default;
};
Anchor Reference(const clientcheckpointstore::Record&);
bool WritePreflight(const std::filesystem::path& journalRoot,const custody::Quote&,const Anchor&)noexcept;
// Exact pre-execution private financial intent. No receipt/authority, native
// pointers, arbitrary fields or remote paths; original terms remain immutable.
bool WriteAcceptance(const std::filesystem::path& journalRoot,const custody::Quote&,const Anchor&,std::string_view nativePlan)noexcept;
std::optional<clientjournal::Record> ReadAcceptance(const std::filesystem::path& journalRoot,const custody::Quote&,const Anchor&)noexcept;
enum class Code {NoPending,Prepared,Conflict,Unavailable,Resolution,Replay};
struct Plan {
 Code code=Code::Unavailable;custody::Quote quote;Anchor anchor;
 std::vector<clientreconcile::JournalFile> remaining;
};
// All covered files must still match the immutable history. Only one extra
// prepared/reserved quote, bound to this EXACT pretrade checkpoint, is eligible.
// Accepted/in-progress native resolution is deliberately not discarded here.
Plan Inspect(const std::filesystem::path& journalRoot,const std::filesystem::path& archiveRoot,
 const Anchor&,const clientreconcile::JournalInventory&,std::span<const clientwallet::CoveredJournal>)noexcept;
// Requires the current authenticated host's immutable CANCELLED receipt.
// Preserves the receipt and moves original journals into a private archive.
// No native writes/refund/replay, and partial moves can resume after a crash.
bool ArchiveCancelled(const std::filesystem::path& journalRoot,const std::filesystem::path& archiveRoot,
 const Plan&,const custody::Receipt&)noexcept;
// Accepted operations retain their original journals under a DIFFERENT local
// recovery archive, never masquerading as cancellation. A durable manifest is
// written before moving originals. Repeated repair attempts retain their own
// Store-created epoch descriptor and immutable phase files.
bool RetainAccepted(const std::filesystem::path& journalRoot,const Plan&,const custody::Receipt&)noexcept;
std::optional<clientjournal::Record> OriginalPrepared(const std::filesystem::path& journalRoot,const Plan&)noexcept;
bool BeginReplayAttempt(const std::filesystem::path& journalRoot,const Plan&,const clientwallet::ResumeEpoch&)noexcept;
}
