#pragma once
#include "host-opening-store.hpp"
#include "native-world-witness.hpp"
#include <filesystem>
#include <memory>

namespace stonks::generation {
enum class Coverage { GenerationEvidenceOnly=1 };
enum class Code { Stored,Duplicate,Missing,Conflict,InvalidInput,Capacity,Busy,Corrupt,StorageFailure };
struct Manifest {
    unsigned schema=1;
    Coverage coverage=Coverage::GenerationEvidenceOnly;
    hostopening::Key openingReceipt{};
    hostopening::Digest openingFingerprint{};
    worldwitness::Submission submission;
    worldwitness::CommitIndex commit;
    worldwitness::Result world;
    bool checkpoint=false,ready=false;
};
struct Record {
    hostopening::Key receiptId{};
    hostopening::Digest fingerprint{}; // canonical NFG1 manifest, not HOP1
    Manifest manifest;
};
struct Result {Code code=Code::StorageFailure;std::optional<Record> record;};

// Internal trusted seam: callers supply the actual sealed local HOP receipt
// and matched native witness observations. No peer deserializer or adoption
// API exists. Prepare verifies the supplied HOP canonical hash; lookup verifies
// the manifest, but does not reopen/adopt a HOP receipt or a native checkpoint.
// One immutable generation per (opening receipt, native sequence). Job IDs may
// be zero and are evidence, not durable identities. Later sequences append;
// conflicting reuse never replaces previous evidence. No automatic "latest".
// Both roots are explicit absolute trusted host configuration. No native file
// content is read/written and no game calls are made. SQLite lives outside the
// native profile; this store's transaction does not make native files atomic.
class Store {
public:
    Store(const std::filesystem::path& privateRoot,const std::filesystem::path& nativeProfileRoot);
    ~Store();
    Store(const Store&)=delete;Store& operator=(const Store&)=delete;
    Result Prepare(const hostopening::Record&,const worldwitness::Submission&,
        const worldwitness::CommitIndex&,const worldwitness::Result&);
    Result LookupReceipt(const hostopening::Key&);
    Result LookupGeneration(const hostopening::Key& openingReceipt,std::uint64_t nativeSequence);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
