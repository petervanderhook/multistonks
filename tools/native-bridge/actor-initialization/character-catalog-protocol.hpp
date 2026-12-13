#pragma once
#include "character-selection.hpp"
namespace stonks::characterselection::catalogprotocol {
constexpr std::size_t MaxPageBytes=4096;
struct PageRequest {std::uint64_t page=0,configurationRevision=0;std::string catalogFingerprint;};
enum class Code { Encoded,InvalidCatalog,InvalidRequest,CatalogChanged,RowTooLarge,Unavailable };
struct PageResult {Code code=Code::Unavailable;std::optional<std::string> json;};
// Page/nextPage are row cursors, never native ordinals or durable perk IDs.
// First request is0/config0/empty fingerprint; continuations bind current
// config+64-hex fingerprint. Packs one or more WHOLE escaped rows<=4096 bytes.
PageResult EncodePage(const Catalog&,const PageRequest&)noexcept;
std::string FingerprintHex(const Digest&);
const char* CodeName(Code)noexcept;
}
