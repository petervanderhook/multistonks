#pragma once
#include "native-actor-cell-frame.hpp"
#include "native-field-context.hpp"
#include <span>
#include <string>

namespace stonks::actorcontext::daycontext {
using Source=actorcells::Source;
constexpr unsigned RootCount=47,MaxNodes=32768,MaxArrayItems=4096,MaxEdges=65536,MaxDepth=32;
constexpr std::size_t MaxStringBytes=65536,MaxTotalStringBytes=1024*1024;
enum class Receiver {Global,Self,Unresolved};
enum class Availability {Observed,Missing,Undefined,Unsupported,Limit,ReceiverRequired,ResourceRequired};
enum class IssueKind {Receiver,Resource,Unsupported,Limit,EffectClosure,SourceChanged};
enum class Effect:unsigned {Autosave,PresentationAndInstances,Deferred,Rng,ActorWorldIntents,Count};
enum class Resource:unsigned {Inventory,Logs,ArtCollection,SelfCompaniesList,SelfCarsList,TasksContacts,Count};
struct Issue {IssueKind kind=IssueKind::Unsupported;unsigned root=0;std::vector<unsigned> path;};
// Array aliases use local graph-node indices, never native addresses/handles.
// Only supported DATA kinds have nodes. Runtime REF/OBJECT/resource handles
// cannot be represented as a fabricated scalar or empty object.
struct Node {
 unsigned kind=0;std::uint64_t bits=0;std::string stringBytes;std::vector<unsigned> items;
 bool operator==(const Node&)const=default;
};
struct Root {
 unsigned index=0;Receiver receiver=Receiver::Unresolved;std::string name;
 Availability sourceAvailability=Availability::Missing,availability=Availability::Missing;
 std::optional<unsigned> node;unsigned cellAlias=0; // First root with this exact source cell.
 bool operator==(const Root&)const=default;
};
struct Data {
 Source source;retirement::Number currentDate;
 std::array<Root,RootCount> roots{};std::vector<Node> nodes;std::vector<Issue> issues;
 hostopening::Digest fingerprint{};
 bool partial=true,wholeDayAdmission=false,wholeActorReady=false,worldContinuation=false;
};
struct CellBinding {
 unsigned index=0;Receiver receiver=Receiver::Unresolved;std::string_view name;
 int runtimeField=-1;YYTK::RValue* ownedCell=nullptr;
};
enum class Code {Disabled,Empty,CapturedPartial,Verified,Visited,Closed,Pending,
 WrongThread,Busy,WrongBuild,WrongBinding,Unsupported,Limit,NativeFailure,SourceChanged};
struct Result {
 Code code=Code::Disabled;const char* stage="disabled";unsigned root=0;
 unsigned captured=0,missing=0,unsupported=0,unresolvedReceivers=0,resourcesRequired=0;
 bool cellsLive=false,sourceUnchanged=false,ownedAliasGraphVerified=false;
 bool wholeDayAdmission=false,wholeActorReady=false,worldContinuation=false;
};
struct Callbacks {
 std::function<bool()> nativeBuildApproved;
 // Trusted factual current saved-origin binding, valid through retirement.
 // Does not depend on that actor's trading permission. No packet/GML source.
 std::function<std::optional<Source>()> currentSavedSource;
};
struct AverageReadResult {Result frame;fieldcontext::Result invocation;};
// Default OFF. No hook, arbitrary script/event invocation, global/Self setter,
// DS allocation/destruction, save, transport, ledger or readiness permission.
// Bulk CURRENT private DATA only, from the exact paired reviewed catalogue.
// Shared array backing is deep-owned ONCE per graph node, preserving cross-root
// and nested aliases. Cycles/objects/methods/REF/unknown receiver/resources stay
// explicit unsupported requirements. Missing never becomes a scratch default.
class NativeDayContextFrame {
public:
 NativeDayContextFrame(YYTK::YYTKInterface*,bool steam,Callbacks,bool explicitOptIn=false);
 ~NativeDayContextFrame();
 bool BindEngineThread(DWORD)noexcept;
 Result Capture(YYTK::CInstance* actualObservedController)noexcept;
 // Stable cells only for this synchronous trusted owned-DATA operation.
 // Visitor must not retain pointers, invoke original scripts/events, mutate
 // native globals/Self, attach borrowed arrays/handles or allocate resources.
 // Unsupported/aliased-to-source results reject; source parity is rechecked.
 // This initial frame accepts only its created array backings after visits.
 // Unknown/new COW backing needs a later explicit owned-allocation contract;
 // it is rejected rather than presumed private. Aliases between created
 // backings remain represented exactly. Arbitrary callback effects are not
 // attested by this trusted visitor contract.
 Result VisitCells(YYTK::CInstance*,const std::function<void(std::span<const CellBinding>)>&)noexcept;
 // Fixed exception to the DATA-only visitor contract: invoke the broker's
 // already pinned read-only average_ac_price family against this CURRENT
 // frame's expense/bought-count cells. No caller-selected script or arguments.
 // Both the whole owned graph and actual source must remain unchanged.
 AverageReadResult InvokeAverageRead(fieldcontext::NativeFieldContext&,
                                    YYTK::CInstance*,YYTK::RValue& output)noexcept;
 Result Inspect(YYTK::CInstance*)noexcept;
 std::optional<Data> Export()const; // Cached detached DATA only.
 Result Close()noexcept; // Bound engine thread; only created RValues/backing.
 bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
