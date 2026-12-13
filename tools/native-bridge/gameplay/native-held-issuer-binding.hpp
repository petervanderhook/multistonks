#pragma once
#include <cstdint>
namespace stonks::clientworld::detail {
// The first held-issuer binding comes from the trusted rejoin owner, after
// receipt reconciliation and an exact native portfolio/issuer readback. The
// constructor's temporary generation cache is not saved issuer provenance.
// Once a world frame has been applied, both local and previous generations
// must continue to match; the initial witness cannot authorize slot reuse.
inline bool HeldIssuerGeneration(bool previous,bool verifiedInitial,
 std::uint64_t observed,std::uint64_t prior,std::uint64_t incoming)noexcept{
 if(!incoming)return false;
 return previous?observed==incoming&&prior==incoming:verifiedInitial;
}
}
