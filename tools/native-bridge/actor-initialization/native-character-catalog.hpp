#pragma once
#include "character-selection.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
namespace stonks::characterselection {
struct NativeCatalogContext {Key world{};std::uint64_t configurationRevision=0;DWORD engineThread=0;bool steam=false;};
enum class NativeCatalogCode { Observed,NotReady,Unsupported,Unavailable };
struct NativeCatalogResult {NativeCatalogCode code=NativeCatalogCode::Unavailable;std::optional<Catalog> catalog;const char* stage="not_read";};
// Trusted engine-thread actual-registry observation only. Never initializes a
// registry, runs unlock/effect/callable display callbacks or grants a character.
// Fixed pinned native txt is the ONLY script used, for actual label/description
// keys. Callable conditions remain locked without borrowing host progress.
// Every exported factory flag remainsfalse, independent of unlock visibility.
NativeCatalogResult ReadNativeCharacterCatalog(YYTK::YYTKInterface&,const NativeCatalogContext&)noexcept;
}
