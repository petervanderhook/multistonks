#pragma once
#include "../actor-retirement/native-retirement.hpp"
#include "../actor-initialization/host-opening-store.hpp"
#include "native-current-resource-data.hpp"
#include <array>
#include <functional>
#include <memory>

namespace stonks::actorcontext::privateresources {
enum class Root:unsigned {Houses,Cars,PlayerInventory,ArtCollection};
inline constexpr unsigned OwnedRootCount=4;
enum class Access {ObserveOnly,MutateOwned};
enum class Code {Disabled,Empty,Created,AlreadyCreated,Verified,Visited,Closed,
 MissingCapture,UnsupportedData,WrongSource,WrongThread,WrongBuild,Busy,
 NativeFailure,OwnedChanged,CleanupPending};
struct RootSummary {
 Root root=Root::Houses;std::uint64_t entries=0;hostopening::Digest fingerprint{};
 bool owned=false,currentTypedDataVerified=false;
};
struct Result {
 Code code=Code::Disabled;const char* stage="disabled";
 std::array<RootSummary,OwnedRootCount> roots{{{Root::Houses},{Root::Cars},{Root::PlayerInventory},{Root::ArtCollection}}};
 unsigned activeRoots=3; // Legacy HOP path remains3; CURRENT schema2 supplies4.
 bool initialDataMatched=false,allCreatedResourcesClosed=false,cleanupUncertain=false;
 // Reconstructs CURRENT4 or legacy HOP3 observed resources, not a whole actor.
 bool resourceOwnershipComplete=false,wholeActorReady=false,worldContinuation=false,
      savePermission=false,transportAuthority=false;
};
struct Handles {
 const YYTK::RValue& houses;const YYTK::RValue& cars;const YYTK::RValue& playerInventory;
 const YYTK::RValue* artCollection=nullptr; // Present ONLY in CURRENT4 mode.
};
struct Callbacks {
 std::function<bool()> nativeBuildApproved;
 // Exact trusted current saved HOST origin/sole controller/slot/session checks.
 // The immutable HOP receipt/fingerprint must match Binding.localCreation.
 std::function<std::optional<retirement::Binding>()> currentSavedHost;
 std::function<std::optional<actorcells::Source>()> currentSavedSource;
};
// Default OFF / UNLINKED. Uses ONE canonical SHA-verified actual HOP: globals
// houses/cars STRING arrays + inventoryObservations' complete available typed
// enumeration (its metadata remains Partial). NBAS lacks inventory and is NOT
// mixed with post-callback HOP. Missing/unavailable capture rejects BEFORE any
// allocation. Numeric key/count kinds and string bytes stay exact; BOOL/REF,
// nested resources, unsupported kinds and nonfinite values are not normalized.
// CURRENT4 additionally requires its scoped source witness and preserves art
// collection's native encoded JSON STRING rows exactly, without parsing them.
// Creates only fresh private DS containers; NEVER global/Self assignments,
// native saves, scripts, hooks, transport, or deletion of borrowed handles.
class NativePrivateResourceSet {
public:
 NativePrivateResourceSet(YYTK::YYTKInterface*,bool steam,Callbacks,bool explicitOptIn=false);
 ~NativePrivateResourceSet();
 bool BindEngineThread(DWORD)noexcept;
 Result Create(const hostopening::Record& actualSavedOpening)noexcept;
 // Separate CURRENT source path. Requires the still-active snapshot view,
 // real observed controller/date and exact current source before AND after
 // allocation/readback. Detached/copied DATA alone is never accepted.
 Result CreateCurrent(const resources::CurrentView&,YYTK::CInstance*)noexcept;
 Result Inspect()noexcept; // Fresh bounded typed OWNED data readback, no real-global reads.
 // Trusted engine-thread lease only. const RValue does NOT make a DS immutable.
 // ObserveOnly compares exact typed before/after DATA; MutateOwned explicitly
 // permits owned DATA changes and validates the resulting bounded shape.
 // Callback must NOT retain/export handles, destroy/recreate containers, create
 // nested DS markers, or alter real global/Self resources. This API cannot
 // attest arbitrary callback effects; root owns the exact callback closure.
 Result VisitCreated(Access,const std::function<void(const Handles&)>&)noexcept;
 Result Close()noexcept; // Engine thread ONLY; destroys only handles created here.
 // Any ambiguous create/destroy outcome remains fenced; never blind-retry a
 // destroy against a possibly reused ID. Root must veto unload while false.
 bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
