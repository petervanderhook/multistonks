#pragma once
#include "host-opening-store.hpp"
#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace stonks::actorstate {
using Key=hostopening::Key;
using Digest=hostopening::Digest;
constexpr unsigned AssetIdentitySchema=1;
enum class AssetKind { Car,House };
struct NativeAssetBinding {
    Key assetId{}; // opaque, host-assigned, scoped to the immutable world
    AssetKind kind=AssetKind::Car;
    unsigned openingOrdinal=0; // provenance only, NEVER a durable native ID
    std::string rawRow;
    // EXACT raw fields1/2/3 witnessing the native composite. Numeric parser
    // equivalence/normalization is NOT proved, so these are not a native ID.
    // Cars have no proved native instance ID; duplicate model rows stay distinct.
    std::optional<std::array<std::string,3>> houseCompositeWitness;
    bool operator==(const NativeAssetBinding&)const=default;
};
enum class Coverage { PreparedAssetIdentities };
struct PreparedAssets {
    hostopening::Provenance provenance;
    Key owner{}; // trusted host for HOP1; future guests need another contract
    Key sourceOpeningReceipt{},bindingReceipt{};
    Digest sourceOpeningFingerprint{},bindingFingerprint{};
    std::vector<NativeAssetBinding> cars,houses;
    Coverage coverage=Coverage::PreparedAssetIdentities;
};
enum class Code { Committed,Duplicate,Missing,Conflict,InvalidCapture,
    UnsupportedNativeRows,Capacity,Busy,StorageFailure };
struct Result {Code code=Code::StorageFailure;std::optional<PreparedAssets> assets;};

// Necessary foundation for a COMPLETE actor codec; this does not claim one.
// Reads only exact Prepared raw host opening receipts and canonical native
// cars/houses DATA rows. Derivation never executes native parsing/edit scripts.
// Each actual opening car occurrence gets one persistent opaque identity, even
// when two rows are byte-identical. Houses also retain their native composite.
// Atomic entire-manifest storage; immutable retries, world/host/request binding.
// Later index movement/deletion/transfer needs proved native lifecycle events
// referencing these IDs; no heuristic fingerprint/position reconciliation API.
// The OS must support the full root/namespace/SQLite filename; an overlong
// production root fails closed with StorageFailure and adopts no identities.
// No guest adoption, loan/portfolio grant, Complete, Ready or spending API.
class AssetIdentityStore {
public:
    explicit AssetIdentityStore(const std::filesystem::path& privateStateRoot);
    ~AssetIdentityStore();
    AssetIdentityStore(const AssetIdentityStore&)=delete;
    AssetIdentityStore& operator=(const AssetIdentityStore&)=delete;
    Result Prepare(const hostopening::Record& actualHostOpening,const Key& trustedOwner);
    Result Lookup(const Key& world,const Key& owner,std::uint64_t creationEpoch);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
const char* CodeName(Code)noexcept;
}
