#pragma once
namespace stonks {
// The dedicated worker has no character. Its owner uses one of these slots.
inline constexpr unsigned PlayerCapacity = 200;
inline constexpr unsigned RosterPageSize = 8;
static_assert(PlayerCapacity <= 255); // host-session count and owner pipe use one byte
}
