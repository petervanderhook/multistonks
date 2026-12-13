#pragma once
#include "native-generation-store.hpp"

namespace stonks::nativesnapshot {
enum class Code { Preserved,Duplicate,MissingReceipt,ReceiptRejected,InvalidRoot,
    PathRejected,SourceReadFailure,SourceChanged,PrivateWriteFailure,Conflict,Capacity,Unavailable };
struct Result {
    Code code=Code::Unavailable;
    hostopening::Key generationReceipt{};
    std::filesystem::path completePath,retainedStagingPath;
    bool preservedGeneration=false;
    // A private copy of historical bytes, never native-load adoption or an
    // atomic native/mod checkpoint, power-loss guarantee, actor/Ready grant.
    bool reloadProven=false,checkpointProven=false,ready=false;
};
// Optional local bridge diagnostic, disabled unless explicitly opted in; no
// default recovery or load adoption. Both roots must already exist, be absolute ordinary local directories
// with no reparse ancestry, and be disjoint. No caller-supplied Manifest/DTO is
// accepted: the actual Store revalidates the immutable receipt on every call.
// Reads native files with READ|WRITE|DELETE sharing, never modifies native files.
// Fixed private roles: world.save, settings.ini, savedb.9800, generation.nfs1.
// Complete directories are immutable by convention; every Duplicate revalidates
// exact metadata and all three private byte hashes. Conflicts never overwrite.
// Fresh random incomplete directories are preserved on all failures; no delete,
// repair, latest selection, automatic retry, engine call, hook or network API.
Result Stage(generation::Store&,const hostopening::Key& receiptId,
    const std::filesystem::path& trustedNativeProfileRoot,
    const std::filesystem::path& privateSnapshotRoot)noexcept;
const char* Name(Code)noexcept;
}
