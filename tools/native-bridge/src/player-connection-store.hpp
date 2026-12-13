#pragma once
#include "../transport/worker/session-worker.hpp"
#include <filesystem>
#include <optional>
#include <string_view>

namespace stonks::playerconnection {
using Key=transport::Identity;
// Private local connection DATA only. Never exported to GML, save files,
// public snapshots or logs. Credential's destructor erases its owned key.
struct Record {
    Key world{},session{},host{};
    transport::Credential player;
    std::string address;
    std::uint16_t port=0;
};
enum class Code {Stored,Duplicate,Loaded,Missing,Conflict,Invalid,Corrupt,StorageFailure};
struct Result {Code code=Code::StorageFailure;std::optional<Record> record;const char* stage="not_started";std::uint32_t nativeError=0;};
bool Valid(const Record&)noexcept;
// Join must never send the saved credential to a different destination.
bool MatchesJoin(const Record&,const Key& world,const Key& player,std::string_view address,std::uint16_t port)noexcept;
bool SameAuthority(const Record&,const Key& world,const Key& session,const Key& host,const Key& player)noexcept;
// One bounded DPAPI record per world/player in an already validated private
// profile. Same authority/key may update the address after authenticated Join.
// Another world/session/host/key never silently replaces the stored identity.
Result Store(const std::filesystem::path& root,const Record&)noexcept;
Result Load(const std::filesystem::path& root,const Key& world,const Key& player)noexcept;
}
