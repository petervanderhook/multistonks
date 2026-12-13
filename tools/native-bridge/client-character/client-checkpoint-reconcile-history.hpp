#pragma once
#include "client-checkpoint-reconcile.hpp"
namespace stonks::clientcheckpointstore {struct History;struct Record;}

namespace stonks::clientreconcile {
// Consistency of an actual immutable Store lookup with a release and an
// existing history segment. No filesystem provenance or host authority.
bool OwnerReleaseWitnessMatches(const clientcheckpointstore::History&,
    const clientcheckpointstore::Record&,const ownerrelease::Record&)noexcept;
// Actual Store.ResolveHistory result, oldest record to exact requested leaf.
// Receipts are recovered in GLOBAL TRADE ORDER, not sorted coveredQuotes order.
// Verifies each NCWE1/NCWE2 segment against its own immutable character/epoch,
// each parent/anchor prefix, and the final leaf native quantities/current host
// status/issuer bindings. No store/network/native calls, grants or load permit.
// DATA consistency only: root supplies authenticated receipt/status/market and
// safe-worker copies of ALL journal files. Existing legacy Compare unchanged.
Result CompareHistory(const clientcheckpointstore::History&,const Source& authenticated,
    std::span<const JournalFile> actualJournalFiles,
    std::span<const custody::Receipt> authenticatedRecoveryReceipts,
    const clientcustody::Status& authenticatedCurrentStatus,
    std::span<const MarketIssuer> actualCurrentMarket,
 std::span<const clientcustody::CompanyClosure> authenticatedClosures={},
 std::span<const ownerrelease::Record> authenticatedOwnerReleases={})noexcept;
}
