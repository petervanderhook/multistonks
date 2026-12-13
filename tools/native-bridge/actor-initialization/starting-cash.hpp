#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace stonks::onboarding {
using Key = std::array<unsigned char,16>;
constexpr std::uint64_t MaxMoney = 9007199254740991ULL;
constexpr unsigned RuleRevision = 1;
struct Date {
    int year=0,month=0,day=0;
    auto operator<=>(const Date&) const = default;
};
struct CompanyPrice {
    Key company{}; // durable issuer identity, not a presentation slot/name
    double unitPrice=0; // neutral native price_stock, not capitalization/fill quote
    bool operator==(const CompanyPrice&) const = default;
};
struct Market {
    std::uint64_t revision=0;
    Date date;
    std::vector<CompanyPrice> companies;
    bool operator==(const Market&) const = default;
};
struct Config {
    Key world{};
    Date start;
    std::uint64_t baseCash=0;
    unsigned ruleRevision=RuleRevision;
    bool operator==(const Config&) const = default;
};
struct Policy {
    Config config;
    std::optional<Market> reference,latest;
    bool operator==(const Policy&) const = default;
};
enum class Code { Accepted, Duplicate, InvalidConfig, InvalidDate, InvalidMarket,
    StaleMarket, ReferenceMissing, InvalidPolicy, Overflow };
struct Grant { Code code=Code::InvalidPolicy; std::uint64_t cash=0; bool scaled=false; };
bool ValidDate(Date) noexcept;
Date MonthBoundary(Date) noexcept; // calendar month, clamp to final target day
std::optional<Policy> Configure(const Config&);
// Trusted host settled snapshots only. Captures the exact boundary once;
// a missing boundary is rejected instead of silently using a later price level.
// On failure the policy is unchanged. Companies are canonicalized by identity.
Code Observe(Policy&,const Market&);
// Only for first/replacement characters. A surviving actor never enters here.
// Integer native currency, round nearest with exact halves rounded upward.
// Ratio arithmetic is exact over the captured IEEE754 unit prices; no cents
// conversion, floating accumulation or intermediate monetary overflow.
Grant StartingCash(const Policy&);
// Bounded private host storage, never an untrusted wire codec.
std::optional<std::string> Encode(const Policy&);
std::optional<Policy> Decode(std::string_view);
const char* CodeName(Code) noexcept;
}
