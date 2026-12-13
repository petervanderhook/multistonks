#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace stonks::clientjournal {
// The base belongs to an already bound local world/player profile. Incarnation
// comes from the authenticated permit, never from a peer-supplied path. Keep
// incarnation1's legacy location; replacements cannot share its trade history.
inline std::optional<std::filesystem::path> RootForIncarnation(const std::filesystem::path& base,std::uint64_t incarnation)noexcept{try{
    if(!incarnation||incarnation>9007199254740991ULL||!base.is_absolute()||base!=base.lexically_normal())return {};
    auto root=incarnation==1?base:base/("incarnation-"+std::to_string(incarnation));
    if(root.native().size()>240)return {};
    return root;
}catch(...){return {};}}
}
