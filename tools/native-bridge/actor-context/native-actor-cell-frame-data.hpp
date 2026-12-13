#pragma once
#include "native-actor-cell-frame.hpp"
#include <string_view>
namespace stonks::actorcontext::actorcells::detail {
std::string_view FieldName(Field)noexcept;
bool Scratch(Family,Field)noexcept;
bool ValidSource(const Source&)noexcept;
// Source DATA only. No native construction, field initialization or authority.
bool Supported(Family,const FieldData&)noexcept;
// Canonical typed DATA fingerprint; preserves REAL -0 and exact integer kinds.
bool Seal(Data&)noexcept;
bool SameValue(const hostopening::Value&,const hostopening::Value&)noexcept;
}
