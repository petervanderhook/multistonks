#pragma once
#include "native-client-checkpoint-canonical.hpp"
#include <array>

namespace stonks::clientcheckpointrestored {
namespace cc=clientcheckpoint;
enum class Code {PreparedRestoredSubset,InvalidInput,UnsupportedShape,UnsupportedComparison,
 WrongThread,Reentrant,NativeBuildRejected,NativePinRejected,NativeMathFailed,Unavailable};
struct Result {
 Code code=Code::Unavailable;const char* stage="unavailable";unsigned slot=0;
 // Actual detached serialization result is retained UNCHANGED. Restored data
 // describes a separate pinned load-time repair, never file serialization.
 clientcheckpointcanonical::Result serializedSource;
 std::vector<cc::Field> restoredExpected;cc::Digest restoredFingerprint{};
 std::array<bool,30> healed{};unsigned comparedSlots=0,healedSlots=0,changedSlots=0;
 bool financialSubsetOnly=true,nativeSaveCorrespondence=false,crashRecoveryComplete=false,
      serverWalletValidated=false,wholeActorReady=false;
};
namespace detail {
struct Math {
 std::function<std::optional<bool>(const cc::Number&)> nativeZero;
 std::function<std::optional<cc::Number>(const cc::Number&,const cc::Number&)> nativeRealDivide;
};
Result Project(const clientcheckpointcanonical::Result&,const Math&)noexcept;
// Consistency only, never authentication of an arbitrary peer DTO.
bool Matches(const cc::Observation&,const Result&)noexcept;
std::optional<cc::Digest> RestoredFingerprint(const std::vector<cc::Field>&)noexcept;
}
struct Callbacks {std::function<bool()> nativeBuildApproved;};
// Sole engine-thread, owned scalar operands only. No global/instance setters,
// native array aliases, load/save/original replay, files/hooks or Ready. Native
// average_ac_price itself is NOT called because it reads live global arrays.
class NativeClientCheckpointRestored {
public:
 NativeClientCheckpointRestored(YYTK::YYTKInterface*,bool steam,Callbacks);
 bool BindEngineThread(DWORD)noexcept;
 Result PrepareExpected(const cc::Observation& actualImmutableHistory,
     const clientcheckpointcanonical::Result& actualNativeSerialized)noexcept;
private:
 YYTK::YYTKInterface* engine_;bool steam_;Callbacks callbacks_;DWORD thread_=0;bool running_=false;
};
const char* Name(Code)noexcept;
}
