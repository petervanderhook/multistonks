#pragma once
#include <array>
#include <cstddef>
#include <string_view>

namespace stonks::actorcontacts {
constexpr unsigned CandidateSchema = 1;
enum class Perspective { PlayerToNpc,PlayerConversation,PlayerKnowledge };
struct Descriptor {std::string_view name;Perspective perspective;};
inline constexpr std::array Fields {
    Descriptor{"human_friend",Perspective::PlayerToNpc},
    Descriptor{"human_talking",Perspective::PlayerConversation},
    Descriptor{"human_talking_today",Perspective::PlayerConversation},
    Descriptor{"human_known_relations",Perspective::PlayerKnowledge}
};
// Source-only private-perspective candidates, NOT an integrated actor codec.
// Native ARRAY get/set sites and saved-array names are proved in both builds.
// Generation seeds the first3 rows as REAL0; mark_known writes REAL1. These
// write sites do not prove every post-mod/load/runtime row kind or a BOOL type.
// Preserve exact kinds; no guessed range, meaning of counters or default rows.
// change_friend changes one player-to-NPC score. This is distinct from
// relations_add_friend's reciprocal NPC graph human_friends_list[a]/[b].
// mark_starting_contacts_known reads player friendship and calls mark_known;
// is_known consumes that perspective, without creating NPC relationship edges.

inline constexpr std::array<std::string_view,11> SharedNpcRegistryDependencies {
    "human_list","human_kol","human_name","human_surname","human_telephone",
    "human_spouse","human_parent1","human_parent2","human_children",
    "human_friends_list","human_type"
};
// human_telephone is a generated NPC NUMBER, formatted by o_human Alarm0.
// It is not an actor phonebook-membership/availability flag. Shared STORAGE
// does not imply public network disclosure: filter visible NPC data by each
// actor's knowledge/contacts. Do not copy/reset the shared registry per guest.
inline constexpr std::array<std::string_view,5> DeferredPrivateKnowledge {
    "human_hyst_known","megafriend_friend_points","megafriend_achiv_points_applied",
    "task_friend_pending","player_spouse_friend"
};
// Future observation budget ONLY. No native population/backing cap is proved.
// Do not impose256 on source NPC arrays, silently truncate them, fabricate zeros,
// or treat absent rows as an empty phonebook. Sparse DATA needs a separately
// proved collection rule plus stable host-owned NPC IDs and lifecycle bindings.
constexpr std::size_t ProposedObservationBudget = 256;
// Existing native indices, including player row0, are provenance ordinals only.
// Name/telephone/array position are not durable NPC identity. Today's conversation
// state needs the authoritative calendar/day stamp and once-per-actor reset proof.
constexpr bool NativePersonIndexIsDurableIdentity = false;
constexpr bool NativeTelephoneIsPrivateMembership = false;
constexpr bool RuntimeRowKindsProved = false;
constexpr bool PrivateDailyResetProved = false;
constexpr bool GuestContactInitializationProved = false;
constexpr bool CompleteContacts = false;
} // namespace stonks::actorcontacts
