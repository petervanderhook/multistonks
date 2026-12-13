#pragma once
#include <cstdint>
#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace stonks::gameplay::actionjson {
constexpr std::size_t MaxBytes=4096,MaxKeys=16,MaxStringBytes=1024;
constexpr std::uint64_t MaxInteger=9007199254740991ULL;
constexpr std::size_t MaxSelectedPerks=3,MaxPerkIdBytes=64;
using StringArray=std::vector<std::string>;
using Value=std::variant<std::string,std::uint64_t,StringArray>;
using Object=std::map<std::string,Value,std::less<>>;
// A single flat JSON object. Values are decoded UTF-8 STRING or exact unsigned
// integer DATA, plus selectedPerks:[1..3 bounded STRING IDs] only. No other
// containers, bool/null, duplicate decoded keys, NUL,
// nonfinite/rounded/fractional numbers, coercion or native calls. Decimal/exponent
// notation is accepted only when exact string arithmetic yields an integer.
std::optional<Object> Parse(std::string_view) noexcept;
const std::string* String(const Object&,std::string_view key) noexcept;
const StringArray* Strings(const Object&,std::string_view key) noexcept;
std::optional<std::uint64_t> Integer(const Object&,std::string_view key) noexcept;
// Handler must call this with its entire fixed allowlist before extracting DATA.
bool ExactKeys(const Object&,std::initializer_list<std::string_view>) noexcept;
}
