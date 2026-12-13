#pragma once
#include "host-checkpoint-store.hpp"
#include <filesystem>
#include <functional>
#include <memory>
#include <vector>

namespace stonks::worldbundle {
enum class Code {Staged,Committed,Missing,Conflict,Invalid,Failed};
struct Result {Code code=Code::Failed;hostopening::Key generation{};const char* stage="not_started";};
struct File {std::string logical,stored;std::uint64_t bytes=0;hostopening::Digest hash{};};
struct Bundle {
    std::filesystem::path directory;hostopening::Key generation{};
    hostopening::Digest manifestHash{};hostcheckpoint::Anchor anchor;std::vector<File> files;
};
enum class ReadCode {Verified,Restored,Busy,Missing,Invalid,Failed};
struct ReadResult {ReadCode code=ReadCode::Failed;const char* stage="not_started";std::optional<Bundle> bundle;std::filesystem::path archive;};
// Trusted local paths only, never DATA entry points. Verify checks every file,
// native anchor, SQLite integrity/frontier and encrypted identity binding.
// This does not load or publish a game.
ReadResult Read(const std::filesystem::path& cut,const hostopening::Key& expectedWorld)noexcept;
// Stream the local catalog, keeping only the newest verified, eligible cut.
// A directory enumeration failure propagates to the caller.
std::optional<Bundle> Latest(const std::filesystem::path& directory,const hostopening::Key& world,
    const std::function<bool(const Bundle&)>& eligible);
// Cold restore into the SAME profile under exclusive profile/session leases.
// Stages all data, journals a roll-forward and archives newer state. Interrupted
// restores remain fenced by world-restore.pending until this call completes.
ReadResult Restore(const std::filesystem::path& profile,const std::filesystem::path& game,
    const hostopening::Key& world,const hostopening::Key& generation)noexcept;
// Reads the protected restore launch reference and revalidates its source cut.
// The native loader still has to verify/adopt the installed world and ledgers.
std::optional<Bundle> ResumeCut(const std::filesystem::path& profile)noexcept;
std::optional<std::string> ReadDayHistory(const std::filesystem::path& profile)noexcept;
// Engine-thread checkpoint cut. Native paths and the session database are
// derived from trusted process roots and the actual save witness, never DATA.
// Stage snapshots live SQLite databases with the system backup API; Commit
// accepts only the observed native file generations and publishes last.
class Store {
public:
    using IdentityWriter=std::function<bool(const std::filesystem::path&)>;
    Store(std::filesystem::path profile,std::filesystem::path game,IdentityWriter);
    ~Store();
    Result Stage(const hostcheckpoint::Source&,const savewitness::Ticket&,const std::string& publicDays={})noexcept;
    Result Commit(const hostcheckpoint::Observation&,const std::filesystem::path& anchor)noexcept;
    Result Last()const noexcept;
    void Abandon()noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
