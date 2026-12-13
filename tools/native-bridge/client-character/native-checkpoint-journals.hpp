#pragma once
#include "client-checkpoint-reconcile.hpp"

namespace stonks::clientreconcile {
enum class InventoryCode {Copied,InvalidRoot,UnsafeFile,Changed,Capacity,Unavailable};
struct JournalInventory {
    InventoryCode code=InventoryCode::Unavailable;
    std::vector<JournalFile> files;
    std::vector<clientwallet::CoveredJournal> fingerprints;
    std::uint64_t byteCount=0;
};
// Read-only worker operation on the trusted profile's fixed private directory.
// Copies ALL .nwe entries; never imports a caller-selected subset or changes a
// journal. Rejects aliases, reparse points, hard links and concurrent changes.
// A copied inventory is DATA, not authentication, native-save correspondence,
// recovery permission or a lock surviving this call. The eventual Store/Bind
// gates must independently revalidate it before a resumed wallet is activated.
JournalInventory CopyJournalInventory(const std::filesystem::path& trustedRoot)noexcept;
const char* Name(InventoryCode)noexcept;
}
