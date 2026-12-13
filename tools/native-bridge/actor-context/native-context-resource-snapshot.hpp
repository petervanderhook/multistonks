#pragma once
#include "../actor-retirement/native-retirement.hpp"
#include "native-current-resource-data.hpp"
#include <array>
#include <climits>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace stonks::actorcontext::resources {
enum class Storage:unsigned {Global,Self};enum class Container:unsigned {List=2,Map=1};
enum class Lifetime:unsigned {RuntimeCandidate,EndedOnNormalCreateReturn};
struct Descriptor {const char* name;Storage storage;Container container;Lifetime lifetime=Lifetime::RuntimeCandidate;};
std::span<const Descriptor> Roots()noexcept; // Fixed16, source-proven roots ONLY.
inline constexpr unsigned RootCount=16,MaxDepth=8,MaxItems=2048,MaxIssues=64;
inline constexpr std::size_t MaxNodes=65536,MaxBytes=4*1024*1024,MaxStringBytes=65536;
enum class Code {Disabled,Observed,Partial,Unsupported,WrongThread,WrongBuild,WrongBinding,Reentrant,Unstable,Limit};
enum class Problem {Missing,Undefined,Unset,UnsupportedKind,Nonfinite,ContainerMissing,
 NestedDsMarker,InstanceOrMethod,Cycle,Limit,MissingBuiltin,Unstable,InitialAllocationExpired};
enum class Edge:unsigned {ListItem,MapKey,MapValue,ArrayItem,StructField};
struct Step {Edge edge;unsigned ordinal;bool operator==(const Step&)const=default;};
struct Issue {unsigned root=0;std::vector<Step> path;Problem problem=Problem::UnsupportedKind;int nativeKind=-1;};
struct Counts {std::uint64_t nodes=0,items=0,strings=0,stringBytes=0,arrays=0,structs=0,
 aliases=0,cycles=0,opaque=0;std::array<std::uint64_t,16> nativeKinds{};bool operator==(const Counts&)const=default;};
struct RootSummary {unsigned index=0;bool present=false,containerValid=false,walkComplete=false,initialAllocationExpired=false;
 std::uint64_t entries=0;Counts counts;retirement::Digest fingerprint{};};
enum class RowStatus {NotRun,MissingRoot,InvalidContainer,Empty,Read,Unsupported,Limit,AllocationExpired};
enum class ReflectionStatus {NotApplicable,MissingApi,Observed,Unsupported,Cycle,Limit};
struct StaticShape {int nativeKind=-1;bool ownNamesKnown=false;std::uint64_t ownNames=0;bool operator==(const StaticShape&)const=default;};
struct RowShape {
 RowStatus status=RowStatus::NotRun;int nativeKind=-1;
 // Sizes only. Never scalar payloads, strings, reference tags, handles or addresses.
 bool scalarSizeKnown=false,stringSizeKnown=false;unsigned scalarBytes=0;std::uint64_t stringBytes=0;
 ReflectionStatus methodStatus=ReflectionStatus::NotApplicable,staticStatus=ReflectionStatus::NotApplicable;
 bool isMethod=false,ownNamesKnown=false;std::uint64_t ownNames=0;
 unsigned staticNodes=0;std::array<StaticShape,MaxDepth> statics{};
 bool operator==(const RowShape&)const=default;
};
struct RowCrossCheck {unsigned rootIndex=0;RowShape early,late;bool sameShape=false;};
enum class FinancialProblem {MissingRoot,WrongRootKind,UnsupportedKind,Nonfinite,Method,
 UnknownObject,UnknownOwnField,HiddenCloneValue,Cycle,Limit,Unstable};
inline constexpr unsigned FinancialUnknownMember=UINT_MAX;
struct FinancialFieldShape {unsigned knownMember=FinancialUnknownMember,nameBytes=0,node=0;
 bool operator==(const FinancialFieldShape&)const=default;};
struct FinancialNodeShape {
 int nativeKind=-1;unsigned ordinal=0;std::uint64_t extent=0;bool finiteKnown=false,finite=false;
 bool methodKnown=false,isMethod=false,structKnown=false,isStruct=false;
 unsigned objectSubtype=UINT_MAX,rawSlots=0,cloneEligible=0,excludedUnset=0,visibleNames=0;
 bool visibleComplete=false,expectedOwnSet=false,link28Present=false;
 bool ordinaryRow=false,sharedStatic=false,prototypePathProven=false;
 ReflectionStatus staticStatus=ReflectionStatus::NotApplicable;
 std::optional<unsigned> staticNode;
 std::vector<unsigned> items;std::vector<FinancialFieldShape> fields;
 bool operator==(const FinancialNodeShape&)const=default;
};
struct FinancialRootShape {unsigned index=0;bool present=false;int nativeKind=-1;
 std::uint64_t entries=0;std::vector<unsigned> rows;bool operator==(const FinancialRootShape&)const=default;};
struct FinancialIssue {unsigned root=0,row=0,node=0;FinancialProblem problem=FinancialProblem::UnsupportedKind;
 int nativeKind=-1;bool operator==(const FinancialIssue&)const=default;};
struct FinancialRowsResult {
 Code code=Code::Disabled;const char* stage="disabled";
 std::array<FinancialRootShape,2> roots{{{0},{1}}}; // Global loans, bonds.
 std::vector<FinancialNodeShape> nodes;std::vector<FinancialIssue> unresolved;
 retirement::Digest shapeFingerprint{};bool stable=false,completeMetadata=false;
 bool ownershipComplete=false,clonePermission=false,wholeActorReady=false,
      worldContinuation=false,savePermission=false;
};
struct Result {Code code=Code::Disabled;const char* stage="disabled";std::array<RootSummary,RootCount> roots{};
 // houses[0], before ANY marker/enum walk and after BOTH full walks.
 // The initialization-only humans pool is reported AllocationExpired without
 // reading a stale DS handle. Its original allocation is destroyed on every
 // normal constructor return in both pinned builds.
 // sameShape is metadata equality only, not DATA equality or cloning permission.
 std::array<RowCrossCheck,2> rowCrossChecks{{{8},{11}}};
 std::vector<Issue> unresolved;Counts totals;retirement::Digest fingerprint{};
 bool stable=false,allRootsWalked=false,issuesTruncated=false,processLocalDiagnostic=true;
 bool resourceOwnershipComplete=false,wholeActorReady=false,worldContinuation=false,savePermission=false;};
struct Callbacks {
 std::function<bool()> nativeBuildApproved;
 // Root actual durable initial origin + immutable saved HOP/current session,
 // actual sole-controller and native slot guards. No packet/GML authority.
 std::function<std::optional<retirement::Binding>()> currentSavedHost;
 // Required only for CURRENT typed export/scoped owned reconstruction.
 std::function<std::optional<actorcells::Source>()> currentSavedSource;
};
// DefaultOFF. No hooks, setters, DS creation/clone/destruction, save/file IO,
// scripts, worker or permission. DS root handles/pointers never leave Impl.
// Builtin key/name enumeration may return engine-owned temporary arrays.
// Two complete bounded reads + actual root identities/current owner are
// compared before returning any stable summary. No private contents/addresses
// or DS IDs are returned; fingerprints retain supported DATA kinds/bits.
// Native nested DS markers are explicitly unresolved: none of these16root
// descriptors proves a child DS edge. Numeric DATA is NEVER guessed a handle.
class NativeContextResourceSnapshot {
public:
 NativeContextResourceSnapshot(YYTK::YYTKInterface*,bool steam,Callbacks,bool explicitOptIn=false);
 ~NativeContextResourceSnapshot();
 bool BindEngineThread(DWORD)noexcept;
 Result Capture()noexcept;
 // Read-only CURRENT loans/bonds row/own-map/static metadata. No private
 // values, strings, identities or native references escape this operation.
 // Stable metadata is not clone/ownership/day admission. Missing/unknown
 // prototype or filtered own-map values remain explicit unresolved entries.
 FinancialRowsResult InspectFinancialRows(YYTK::CInstance*,const actorcells::Source&)noexcept;
 // The four source-proven private roots only; all other resource/alias gaps
 // remain explicit. Same Source/controller/date and actual root typed handles,
 // marker states and supported contents are read twice and revalidated.
 Result CaptureCurrent(YYTK::CInstance*,const actorcells::Source&)noexcept;
 Result WithCurrent(YYTK::CInstance*,const actorcells::Source&,
   const std::function<void(const CurrentView&)>&)noexcept;
 std::optional<CurrentData> ExportCurrent()const;
 bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;const char* Name(Problem)noexcept;
const char* Name(RowStatus)noexcept;const char* Name(ReflectionStatus)noexcept;
const char* Name(FinancialProblem)noexcept;
}
