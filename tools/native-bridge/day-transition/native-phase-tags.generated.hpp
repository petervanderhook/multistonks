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
inline constexpr std::array<std::uint32_t,DailyFinePhaseCount> SteamPhasePools{0x39d9ce8,0x39d99a8,0x39d95d8,0x39da158,0x39d9e68,0x39d9418,0x39d9838,0x39d9f88,0x39d99b8,0x39d9848,0x39d9898,0x39d9b08,0x39da098,0x39d9d68,0x39d9e38,0x39da1c8,0x39d95c8,0x39d99c8,0x39d95a8,0x39d9f48,0x39d9f38,0x39d9e08,0x39d9488,0x39d9c08,0x39d9858,0x39d9c28,0x39d9498,0x39d9d98,0x39d99e8,0x39d9708,0x39d95e8,0x39d9eb8,0x39d9ff8,0x39d96d8,0x39da1b8};
inline constexpr std::array<std::uint32_t,DailyFinePhaseCount> GogPhasePools{0x39dd2e8,0x39dda78,0x39dd518,0x39de018,0x39ddcc8,0x39dde98,0x39ddf48,0x39dd498,0x39ddea8,0x39ddf38,0x39dd2d8,0x39dd238,0x39de048,0x39ddbd8,0x39dd258,0x39dd998,0x39dd538,0x39ddf98,0x39dd6c8,0x39dde88,0x39dd8b8,0x39dd7f8,0x39dd8e8,0x39dd758,0x39dde38,0x39de058,0x39dd788,0x39de078,0x39ddaa8,0x39de038,0x39dd378,0x39dddb8,0x39dd9f8,0x39dd3b8,0x39dda08};
inline constexpr std::array<std::size_t,10> CoarseFineIndices{8,12,15,16,20,21,23,24,25,31};
inline constexpr const char* FinePhaseName(std::size_t index) noexcept {return index<DailyFinePhaseCount?DailyFineNames[index]:"native_return_tail";}
}
