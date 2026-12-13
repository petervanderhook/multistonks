#pragma once
#include "native-field-context.hpp"
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace stonks::actorcontext::actorcells {
using Family=fieldcontext::Family;using Field=fieldcontext::Field;
// This is trusted CURRENT native capture, not an import/adoption/codec API.
struct Source {
 retirement::Binding binding;
 hostopening::Provenance openingProvenance;
 bool operator==(const Source&)const=default;
};
enum class Availability {Observed,Missing,Undefined,Unsupported,Limit};
struct FieldData {
 Field field=Field::Debt;Availability sourceAvailability=Availability::Missing;
 Availability availability=Availability::Missing;
 // Missing has no value; explicit Undefined is monostate, not numeric zero.
 std::optional<hostopening::Value> value;
 bool operator==(const FieldData&)const=default;
};
struct Data {
 Source source;Family family=Family::DebtDisplay;
 // Actual current native controller date, separate from saved opening source.
 retirement::Number currentDate;
 std::vector<FieldData> fields;hostopening::Digest fingerprint{};
 bool nativeActorDataPartial=true,wholeActorReady=false,worldContinuation=false;
};
enum class Code {Disabled,Empty,Captured,Verified,Visited,Closed,Pending,
 WrongThread,Busy,WrongBuild,WrongBinding,Unsupported,Limit,NativeFailure,SourceChanged};
struct Result {
 Code code=Code::Disabled;const char* stage="disabled";unsigned field=0;
 bool cellsLive=false,sourceUnchanged=false,deepOwnedArrays=false;
 unsigned observed=0,missing=0,undefined=0,arrays=0;
 bool nativeActorDataPartial=true,wholeActorReady=false,worldContinuation=false;
};
struct Callbacks {
 std::function<bool()> nativeBuildApproved;
 // Root actual SavedHostOpening + durable origin/current controller binding,
 // never network/GML. The saved source is only provenance; CURRENT native
 // fields supply all captured values. Must remain exactly unchanged.
 std::function<std::optional<Source>()> currentSavedSource;
};
// Default OFF / unlinked until reviewed. No hook, global/Self setter, script,
// save, ledger, grant or borrowed DS ownership. Current three source-enrolled
// families ONLY. Arrays/scalars supported by those families; no arbitrary
// object/DS/REF decode, default invention or full actor claim.
// Constructor contains no native RValues. Every native value is created and
// destroyed only on the bound engine thread. Live cells veto module unload;
// wrong-thread destruction retains storage rather than freeing engine data.
class NativeActorCellFrame {
public:
 NativeActorCellFrame(YYTK::YYTKInterface*,bool steam,Callbacks,bool explicitOptIn=false);
 ~NativeActorCellFrame();
 bool BindEngineThread(DWORD)noexcept;
 Result Capture(Family,YYTK::CInstance* actualObservedController)noexcept;
 // Stable cells/owned backing exist only until Close, and may be borrowed only
 // inside this synchronous trusted callback. No retain, destroy, arbitrary
 // field injection or real native state writes. Broker Invoke is the intended
 // consumer. Reentry/Close during the callback is rejected.
 Result VisitCells(YYTK::CInstance* actualObservedController,
   const std::function<void(std::span<const fieldcontext::CellBinding>)>&)noexcept;
 // Read back owned native cells to typed detached DATA, preserving original
 // missingness separately: an absent cache becoming an owned value remains
 // distinguishable from an originally observed native field.
 Result Inspect(YYTK::CInstance* actualObservedController)noexcept;
 // Engine-thread only; detached cached DATA, no native call. No authenticity,
 // persistence or current readiness follows from its content fingerprint.
 std::optional<Data> Export()const;
 Result Close()noexcept;
 bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
