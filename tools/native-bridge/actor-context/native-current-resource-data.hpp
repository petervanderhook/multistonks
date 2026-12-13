#pragma once
#include "native-actor-cell-frame.hpp"
#include <span>

namespace stonks::actorcontext::resources {
class NativeContextResourceSnapshot;
inline constexpr unsigned CurrentRootCount=4;
enum class CurrentKind:unsigned {Scalar,Array,List,Map};
enum class CurrentAvailability:unsigned {Observed,Missing,Unsupported,Limit};
enum class CurrentProblem:unsigned {Missing,UnsupportedKind,NestedDsMarker,Cycle,Limit,
 OtherResource,ExpiredInitialization,JointCellAliasUnproved,MixedHandleEncoding,MapIterationUnproved};
struct CurrentNode {
 CurrentKind type=CurrentKind::Scalar;unsigned nativeKind=0;std::uint64_t bits=0;
 std::string stringBytes;std::vector<unsigned> items; // Map: key,value pairs.
 std::uint64_t sourceEntries=0; // Actual DS size; partial prefixes stay explicit.
 bool operator==(const CurrentNode&)const=default;
};
struct CurrentRoot {unsigned descriptor=0;CurrentAvailability availability=CurrentAvailability::Missing;std::optional<unsigned> node;bool operator==(const CurrentRoot&)const=default;};
struct CurrentIssue {unsigned descriptor=0;CurrentProblem problem=CurrentProblem::UnsupportedKind;std::vector<unsigned> path;bool operator==(const CurrentIssue&)const=default;};
struct CurrentData {
 actorcells::Source source;retirement::Number currentDate;
 std::array<CurrentRoot,CurrentRootCount> roots{{{8},{9},{0},{10}}}; // Existing3 slots preserved; art appended.
 std::vector<CurrentNode> nodes;std::vector<CurrentIssue> unresolved;
 hostopening::Digest fingerprint{};
 bool stable=false,knownRootsComplete=false,jointCellAliasesProved=false,
 resourceOwnershipComplete=false,wholeDayAdmission=false,worldContinuation=false;
};
namespace detail {
// Transient STRING wrappers are not mutable resource identity. Their kind and
// bytes are already in the typed graph fingerprint. Keep opaque references
// and ARRAY backings exact, and retain only INT32's semantic payload width.
constexpr std::uint64_t CurrentTraceBits(unsigned kind,std::uint64_t raw)noexcept{
 return kind==YYTK::VALUE_STRING?0:kind==YYTK::VALUE_INT32?static_cast<std::uint32_t>(raw):raw;
}
struct CurrentWitness {
 DWORD thread=0;YYTK::CInstance* actual=nullptr;bool active=false,validating=false;
 std::function<bool(YYTK::CInstance*)> revalidate;
 bool Enter(YYTK::CInstance* observed,DWORD currentThread)noexcept{if(!active||validating||!thread||currentThread!=thread||!actual||observed!=actual||!revalidate)return false;validating=true;return true;}
 void Leave()noexcept{validating=false;}
};
void AddCurrentGaps(CurrentData&);
bool ValidCurrent(const CurrentData&)noexcept;
bool SealCurrent(CurrentData&)noexcept;
}
// Snapshot constructs this only inside WithCurrent. The graph is detached and
// immutable; the weak native witness expires when that synchronous scope ends.
// Copying/persisting DATA cannot mint a new current witness or load permission.
class CurrentView {
 std::shared_ptr<const CurrentData> data_;std::weak_ptr<detail::CurrentWitness> witness_;
 CurrentView(std::shared_ptr<const CurrentData>,std::weak_ptr<detail::CurrentWitness>);
 friend class NativeContextResourceSnapshot;
public:
 const CurrentData& Data()const noexcept{return *data_;}
 bool Current(YYTK::CInstance* actualObservedController)const noexcept;
};
}
