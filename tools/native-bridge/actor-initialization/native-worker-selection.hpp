#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
namespace stonks::hostopening {
// Trusted dedicated-world bootstrap only, after opening capture is armed.
// Qualifies and lowers the original selection UI's fixed empty-perk reset on
// an untouched fresh native controller. Does not finalize, save or grant cash.
// No GML/network binding; never use for a human character or a loaded actor.
bool PrepareWorldWorkerSelection(YYTK::YYTKInterface*,YYTK::CInstance*,bool steam)noexcept;
}
