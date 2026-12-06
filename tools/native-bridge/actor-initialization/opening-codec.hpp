#pragma once
#include "actor-initialization.hpp"
#include <optional>
#include <string>
namespace stonks::initialization {
constexpr std::size_t MaxOpeningBytes=65516;
// Trusted one-way export of actual NativeFreshCapture::ObservedRecords only.
// No decoder, packet import, financial writes or lifecycle reconstruction.
// Rejects records outside the initializer's ordinary zero-portfolio subset.
// Fixed schema1 JSON keys/order, lowercase hex IDs, exact-safe integers and
// locale-independent finite doubles with max_digits10 roundtrip precision.
// nullopt => do not initialize/persist an actor from guessed/fallback values.
std::optional<std::string> EncodeOpening(const ActorRecord&);
}
