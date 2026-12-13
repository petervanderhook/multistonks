#pragma once
#include "../transport/worker/session-worker.hpp"
#include <filesystem>
#include <optional>
#include <memory>

namespace stonks::hostsession {
// Private local identity material, not a native/world checkpoint. Never log or
// expose the record through GML, network DATA, or a path supplied by a peer.
struct Record {
    transport::SessionId session{};
    transport::Identity host{};
    std::vector<transport::Credential> guests;
};
enum class Code { Stored,Loaded,Missing,Conflict,InvalidRecord,Corrupt,StorageFailure };
struct Result {Code code=Code::StorageFailure;std::optional<Record> record;const char* stage="not_started";std::uint32_t nativeError=0;};
bool Valid(const Record&)noexcept;
std::optional<Record> Generate(unsigned playerLimit,bool worldWorker=false)noexcept;
// Immutable per-session files. Root must already exist and have no reparse
// ancestors. DPAPI binds secrets to the current Windows account. Files contain
// only bounded encrypted DATA; no native paths or executable values.
Result Store(const std::filesystem::path& root,const Record&)noexcept;
Result Load(const std::filesystem::path& root,const transport::SessionId&)noexcept;
// Holds the immutable file open without sharing, preventing two local hosts
// from using the same session simultaneously. Retain until worker quiescence.
class Lease {
public:
    ~Lease();
    static std::unique_ptr<Lease> Acquire(const std::filesystem::path&,const transport::SessionId&)noexcept;
private:
    Lease()=default;struct Impl;std::unique_ptr<Impl> impl_;
};
}
