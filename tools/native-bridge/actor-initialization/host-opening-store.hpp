#pragma once
#include "host-opening.hpp"
#include <filesystem>
#include <memory>

namespace stonks::hostopening {
enum class StoreCode { Committed,Duplicate,Missing,Conflict,InvalidInput,Capacity,Busy,StorageFailure };
enum class Phase { PreparedRawCapture };
struct Record {
    Key receiptId{};
    Digest fingerprint{}; // SHA256 of the canonical opening, computed locally
    Opening opening;
    Phase phase=Phase::PreparedRawCapture;
};
struct Result {StoreCode code=StoreCode::StorageFailure;std::optional<Record> record;};
// Host-only immutable prepared receipts. Explicit private root must be outside
// native slot directories. Does not touch native saves or create a ledger actor.
// One opening per world; exact canonical retry returns the same receipt. All
// changed provenance/fields conflict. Legacy schema data is never overwritten.
// No update/delete, grant, guest, Ready, publication or spending API exists.
// One caller thread per instance; concurrent instances serialize transactions.
class Store {
public:
    explicit Store(const std::filesystem::path& privateStateRoot);
    ~Store();
    Store(const Store&)=delete;
    Store& operator=(const Store&)=delete;
    Result Prepare(const Opening&);
    Result LookupWorld(const Key&);
    Result LookupRequest(const Key& session,const Key& host,std::uint64_t requestId);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
const char* StoreName(StoreCode)noexcept;
}
