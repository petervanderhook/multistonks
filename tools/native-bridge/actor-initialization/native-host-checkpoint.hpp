#pragma once
#include "native-client-checkpoint.hpp"

namespace stonks::hostcheckpoint {
// Actual host-local owner and public market captured at ordinary native Save.
// The native file carries the full native world; worldState retains the mod's
// typed company generations. This is not a replacement full-world snapshot.
struct Source {
    hostopening::Key world{},session{},host{},openingReceipt{};
    hostopening::Digest openingFingerprint{};
    std::uint64_t creationEpoch=0,configurationRevision=0,custodyRevision=0,marketRevision=0;
    // Present even for revision zero in new saves. Absent only in historical
    // v1 anchors, which cannot establish shared receipt-ledger correspondence.
    std::optional<std::uint64_t> receiptRevision;
    std::int64_t controller=-1;
    hostopening::Edition edition=hostopening::Edition::Steam;
    std::string slot,worldState;
    bool operator==(const Source&)const=default;
};
bool Valid(const Source&)noexcept;
bool SameOwner(const Source&,const Source&)noexcept;
std::optional<hostopening::Digest> Fingerprint(const Source&)noexcept;
// Shared ordinary-save machinery uses a private owner projection. It has no
// CompletedFrontier, guest affinity, wallet epoch or client-rejoin permission.
std::optional<clientcheckpoint::Context> WitnessOwner(const Source&,std::uint64_t captureSerial)noexcept;
struct Submission {
    Source source;std::uint64_t captureSerial=0;
    savewitness::Ticket ticket;std::uint64_t worldJobId=0;
    worldwitness::IndexRow pendingRow;clientcheckpoint::PrivateReadback privateReadback;
};
struct Observation {
    Source source;std::uint64_t captureSerial=0;
    savewitness::Ticket ticket;worldwitness::IndexRow row;
    worldwitness::CommitIndex commit;worldwitness::Result files;
    clientcheckpoint::Facts boundaries;
    bool nativeResumeProven=false,crashRecoveryComplete=false;
};
}
