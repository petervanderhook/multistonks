// Generated from immutable original-EXE static string constructor references.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace stonks::timing {
inline constexpr std::size_t DailyFinePhaseCount=35;
inline constexpr std::array<const char*,DailyFinePhaseCount> DailyFineNames{
    "newday",
    "newday_mods_done",
    "newday_economy",
    "newday_impact",
    "newday_toys",
    "newday_employees",
    "newday_invest_build",
    "newday_status",
    "newday_autosave",
    "newday_assets",
    "newday_holiday",
    "newday_delayed",
    "newday_company_loop",
    "newday_companies_done",
    "newday_weekday",
    "newday_mycompany_step",
    "newday_weekday_fields",
    "newday_invest",
    "newday_lvl3",
    "newday_lvl4",
    "newday_top_year",
    "newday_lvl4b",
    "newday_lvl6",
    "newday_market_generate",
    "newday_art_prices",
    "newday_lvl6b",
    "newday_lvl7",
    "newday_lvl7b",
    "newday_lvl8",
    "newday_lvl9",
    "newday_lvl10",
    "newday_staff_moves",
    "newday_lvl11",
    "newday_lvl12",
    "newday_tail"};
inline constexpr std::array<std::uint32_t,DailyFinePhaseCount> SteamPhasePools{0x3946ca8,0x3946c38,0x3946488,0x3946a38,0x3946b18,0x39460a8,0x3945f38,0x3946308,0x3946178,0x3945f98,0x39467e8,0x3946c18,0x3946af8,0x39461d8,0x39463c8,0x3945f08,0x3946548,0x3946878,0x3946a68,0x39463e8,0x39465d8,0x3946a18,0x3946698,0x3946a08,0x3946d78,0x39461e8,0x3946a48,0x3946688,0x3946408,0x3946d48,0x39464d8,0x3946238,0x3946558,0x3946808,0x3946d68};
inline constexpr std::array<std::uint32_t,DailyFinePhaseCount> GogPhasePools{0x3901008,0x3901d58,0x3901718,0x3900f98,0x3901248,0x39011e8,0x3901748,0x3900ef8,0x3901c58,0x3901d68,0x3901648,0x3901148,0x3901028,0x39011b8,0x3901108,0x3901228,0x3901578,0x3901ad8,0x39011d8,0x3901c18,0x3901b28,0x3901018,0x3901ca8,0x3901808,0x3901a28,0x3901658,0x3900ff8,0x3901118,0x3901d98,0x39019c8,0x3901ac8,0x3901628,0x3901548,0x3901c98,0x39015e8};
inline constexpr std::array<std::size_t,10> CoarseFineIndices{8,12,15,16,20,21,23,24,25,31};
inline constexpr const char* FinePhaseName(std::size_t index) noexcept {return index<DailyFinePhaseCount?DailyFineNames[index]:"native_return_tail";}
}
