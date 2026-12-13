// Generated source facts only. No native execution/default/type authority.
#pragma once
#include <array>
#include <cstdint>
#include <string_view>
namespace stonks::worlddayroles {
inline constexpr unsigned Schema=1;
inline constexpr bool SourceOnly=true,WholeDayAuthority=false,RuntimeKindsProved=false,TypedDefaultsProved=false,RngPolicyProved=false;
inline constexpr std::string_view SourceSha256="529405fe5488dfa7521718a4d23736be1ac9aade7984581fd65f114c4ed44a41";
enum class Scope {Unknown,WorldCanonical};
enum class Cadence {Daily,Monthly};
struct Evidence {std::uint32_t fieldIdLocation,outerGet,cacheOffset,producerEntry,producerCall,copyCall;};
struct Fact {std::string_view name;Scope scope;Cadence cadence;std::array<Evidence,2> editions;};
inline constexpr std::array<Fact,3> Facts{{
 {"kommisia",Scope::WorldCanonical,Cadence::Daily,{{
  {0x347dcf8,0x1c1e736,0x86f0,0x16e63e0,0x1c46968,0x1c46978},
  {0x35236b0,0x1c518d6,0x8738,0x1718170,0x1c79cbf,0x1c79ccf},
 }}},
 {"short_procent",Scope::WorldCanonical,Cadence::Monthly,{{
  {0x347ecf8,0x1c1faf0,0x8968,0x16e6d50,0x1cb1ba7,0x1cb1bb7},
  {0x3524470,0x1c52c2e,0x89b0,0x1718ae0,0x1ce4c0a,0x1ce4c1a},
 }}},
 {"nalog",Scope::WorldCanonical,Cadence::Monthly,{{
  {0x347d0c8,0x1c1fb8e,0x8990,0x16e6790,0x1d03aed,0x1d03afd},
  {0x35225b0,0x1c52ccc,0x89d8,0x1718520,0x1d36a8c,0x1d36a9c},
 }}},
}};
// Editions are always GOG then Steam. Unknown means this supplement proves nothing.
constexpr const Fact* Find(std::string_view name) noexcept {for(const auto& f:Facts)if(f.name==name)return &f;return nullptr;}
constexpr Scope ScopeFor(std::string_view name) noexcept {const auto* f=Find(name);return f?f->scope:Scope::Unknown;}
static_assert(Facts.size()==3&&ScopeFor("kommisia")==Scope::WorldCanonical);
static_assert(ScopeFor("money")==Scope::Unknown&&ScopeFor("company_dohod")==Scope::Unknown);
static_assert(!WholeDayAuthority&&!RuntimeKindsProved&&!TypedDefaultsProved&&!RngPolicyProved);
}
