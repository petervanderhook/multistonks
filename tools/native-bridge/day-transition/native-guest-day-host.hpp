#pragma once
#include "native-guest-day.hpp"

namespace stonks::guestday {
// Trusted native HOST ownership, supplied by the existing saved-world binder.
// This is not a packet decoder and conveys no private actor/financial grant.
struct HostBinding {
 Key world{},session{},host{};std::uint64_t configurationRevision=0;
 std::int64_t controller=-1;
 bool operator==(const HostBinding&)const=default;
};
enum class HostReadCode {Captured,CapturedPartial,Duplicate,Disabled,WrongThread,
 WrongBinding,WrongBoundary,OutOfOrder,Unsupported,Unstable,Limit,Conflict,Unavailable};
enum class UnavailableReason {Missing,Undefined,UnsupportedKind,Limit,InvalidData};
struct UnavailableField {
 ListingField field;UnavailableReason reason;int nativeKind=-1;
 bool operator==(const UnavailableField&)const=default;
};
struct HostListingDay {
 HostBinding binding;std::uint64_t sequence=0,previousSequence=0;
 clientworld::Snapshot shared;
 // Host-owned observed generator generations. Caller must obtain these from
 // its actual ordered native generator observations; zero is allowed only
 // as an explicitly supplied observed value. The reader invents none.
 std::array<std::uint64_t,FamilyCount> listingGenerations{};
 std::vector<Field> listings;std::vector<UnavailableField> unavailable;
 // Capturing these four outputs is NOT all inputs for the mixed native day.
 bool completePersonalDay=false,localPerkListingSemanticsComplete=false,
      nativeSaveCouplingComplete=false;
};
struct HostReadResult {
 HostReadCode code=HostReadCode::Unavailable;
 const char* stage="not_started"; // fixed labels only
 std::optional<HostListingDay> observation;
};
struct HostReadCallbacks {
 std::function<std::optional<HostBinding>()> currentHost;
 // Must call the existing actually HOST-bound NativeClientWorld::ReadHost.
 // Called before and after both fixed-field passes; never reads peer DATA.
 std::function<std::optional<clientworld::Snapshot>()> readShared;
};
// Only fixed schema field IDs can be addressed to an authenticated guest. A
// partial observation remains partial; its family mask cannot activate a lease.
std::optional<DayFrame> AddressHostDay(const HostListingDay&,const Source& authenticatedGuest)noexcept;
namespace detail {
bool ValidateHostDay(const HostListingDay&)noexcept;
bool SameHostDayData(const HostListingDay&,const HostListingDay&)noexcept;
const char* ListingGlobal(ListingField)noexcept; // immutable whitelist; not an input endpoint
}
// Read-only, default OFF, UNWIRED. No hooks, setters, RNG calls, private globals,
// native file APIs, mid-function entry or original event execution. Root must
// call ONLY after its real complete host Other10 returned normally. Passing a
// boolean from a peer/Meow/console is not a valid boundary witness.
class NativeHostDayReader {
public:
 NativeHostDayReader(YYTK::YYTKInterface*,bool steam,HostReadCallbacks,bool explicitOptIn=false);
 ~NativeHostDayReader();
 bool Bind(DWORD engineThread,const HostBinding&,Watermark actualPreviousDay)noexcept;
 HostReadResult AfterHostDay(YYTK::CInstance* actualSelf,YYTK::CCode* actualCode,
   bool originalReturnedNormally,std::uint64_t sequence,std::uint64_t previousSequence,
   const std::array<std::uint64_t,FamilyCount>& actualObservedGenerations)noexcept;
 bool Reset()noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(HostReadCode)noexcept;
}
