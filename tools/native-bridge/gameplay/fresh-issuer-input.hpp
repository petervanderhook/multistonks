#pragma once
#include "../ledger/trade-domain.hpp"
#include <algorithm>
#include <optional>
#include <string>

namespace stonks::gameplay {
// Shared preimage for the existing world/slot/generation issuer identity.
// Keep native publication and checkpoint replay on the same byte encoding.
inline std::optional<std::string> FreshIssuerInput(const trade::Key& world,unsigned slot,std::uint64_t generation){
 if(!std::any_of(world.begin(),world.end(),[](auto n){return n!=0;})||slot>=30||!generation||generation>trade::Max)return {};
 std::string bytes="STONKS-ISSUER-FRESH-v1";bytes.append(reinterpret_cast<const char*>(world.data()),world.size());
 bytes+=static_cast<char>(slot);for(unsigned n=0;n<8;++n)bytes+=static_cast<char>((generation>>(8*n))&255);return bytes;
}
}
