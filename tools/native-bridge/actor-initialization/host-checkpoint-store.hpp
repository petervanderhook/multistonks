#pragma once
#include "native-host-checkpoint.hpp"
#include <filesystem>

namespace stonks::hostcheckpoint {
struct Anchor {
    Source source;worldwitness::IndexRow row;
    worldwitness::FileGeneration main,settings,index;
    hostopening::Digest fingerprint{};
};
enum class StoreCode {Stored,Duplicate,Missing,Conflict,InvalidInput,Corrupt,StorageFailure};
struct Stored {StoreCode code=StoreCode::StorageFailure;std::optional<Anchor> anchor;};
// Private append-only anchors, independently bound to actual native file hashes.
// Never writes native files or imports a record from a peer. An anchor alone
// does not restore a world or settle native/mod crash consistency.
Stored Persist(const std::filesystem::path& trustedPrivateRoot,const Observation&)noexcept;
Stored Lookup(const std::filesystem::path& trustedPrivateRoot,const hostopening::Key& world,std::uint64_t nativeSequence)noexcept;
// Bounded local archive decoding only; not native loading/recovery proof.
Stored DecodeArchive(std::string_view bytes)noexcept;
}
