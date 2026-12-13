#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace stonks::game {
struct NativeClientPermit {
    std::array<unsigned char,16> world{},player{},host{};
    std::uint64_t configurationRevision=0,creationEpoch=0,incarnation=0,startingCash=0;
    unsigned difficulty=0,cashPreset=0,companyCount=0,dividendsOption=0,luckOption=0,playerLimit=0;
    bool operator==(const NativeClientPermit&)const=default;
};
// Authenticated transport must bind this server-produced permit to its actual
// peer/session. The codec alone authenticates nothing and grants no balances,
// actor codec completeness or shared-world publication. Native rules match
// BuildNativeHostRules: clock is implicitly0.6, native RNG, no explicit seed.
std::optional<std::string> EncodeNativeClientPermit(const NativeClientPermit&)noexcept;
std::optional<NativeClientPermit> DecodeNativeClientPermit(std::string_view)noexcept;
}
