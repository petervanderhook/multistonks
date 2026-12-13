#pragma once
#include "client-custody-protocol.hpp"
#include <filesystem>
#include <span>
namespace stonks::ownerrelease {
// Owner-reported native holding reduction, separate from a native wallet
// trade. The existing sell protocol releases allocation only; no local cash,
// fees, holdings or native functions may be applied from this record.
struct Record {
 custody::Key checkpoint{};custody::Digest checkpointFingerprint{};
 unsigned slot=0;std::uint64_t before=0,after=0;
 custody::Quote quote;std::optional<custody::Receipt> receipt;
 bool operator==(const Record&)const=default;
};
struct Reduction {unsigned slot=0;custody::Key issuer{};std::uint64_t generation=0,before=0,after=0;};
bool Valid(const Record&)noexcept;
std::optional<std::string> Encode(const Record&)noexcept;
std::optional<Record> Decode(std::string_view,const custody::Context&)noexcept;
// Root-owned sibling directory of the incarnation's trade journal. Immutable
// quoted/decision files, bounded and pinned. Read bytes grant no authority:
// every decision must be recovered from the authenticated current host.
std::filesystem::path Root(const std::filesystem::path& incarnationJournal);
std::optional<std::vector<Record>> Read(const std::filesystem::path&,const custody::Context&)noexcept;
bool Write(const std::filesystem::path&,const Record&)noexcept;
}
