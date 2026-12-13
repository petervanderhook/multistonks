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
  {0x35cfe88,0x1cc2526,0x8758,0x1773630,0x1cea90f,0x1cea91f},
  {0x35cb5b8,0x1cc21a6,0x8758,0x17732b0,0x1cea58f,0x1cea59f},
 }}},
 {"short_procent",Scope::WorldCanonical,Cadence::Monthly,{{
  {0x35d0ca8,0x1cc387e,0x89d0,0x1773fa0,0x1d5585a,0x1d5586a},
  {0x35cc3b8,0x1cc34fe,0x89d0,0x1773c20,0x1d554da,0x1d554ea},
 }}},
 {"nalog",Scope::WorldCanonical,Cadence::Monthly,{{
  {0x35ceed8,0x1cc391c,0x89f8,0x17739e0,0x1da79e5,0x1da79f5},
  {0x35ca8a8,0x1cc359c,0x89f8,0x1773660,0x1da7665,0x1da7675},
 }}},
}};
// Editions are always GOG then Steam. Unknown means this supplement proves nothing.
constexpr const Fact* Find(std::string_view name) noexcept {for(const auto& f:Facts)if(f.name==name)return &f;return nullptr;}
constexpr Scope ScopeFor(std::string_view name) noexcept {const auto* f=Find(name);return f?f->scope:Scope::Unknown;}
static_assert(Facts.size()==3&&ScopeFor("kommisia")==Scope::WorldCanonical);
static_assert(ScopeFor("money")==Scope::Unknown&&ScopeFor("company_dohod")==Scope::Unknown);
static_assert(!WholeDayAuthority&&!RuntimeKindsProved&&!TypedDefaultsProved&&!RngPolicyProved);
}
