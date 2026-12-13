#pragma once
#include "native-client-checkpoint.hpp"
#include <functional>

namespace stonks::clientcheckpointcanonical {
namespace cc=clientcheckpoint;
enum class Code {PreparedSerializedSubset,InvalidInput,UnsupportedArrayLength,
 TransientNonzero,WrongThread,Reentrant,NativeBuildRejected,NativePinRejected,
 NativeShape,NativeConversionFailed,Unavailable};
enum class Route {IniReal,JsonArray,TransientZeroOnly};
struct TransientZeroContract {std::string name;std::size_t storedLength=0;
 // No normal save entry has been proved for these fields. Never manufacture
 // serialized expected cells from the constructor's zero literal.
 bool serialized=false,expectedAvailable=false;};
struct Result {
 Code code=Code::Unavailable;const char* stage="unavailable";unsigned field=0;
 cc::Context sourceContext;cc::Digest sourcePrivateRawFingerprint{};
 // Exactly19 fixed fields, in their original relative order. This is native
 // SERIALIZATION MATH on detached historical data, never a loaded observation.
 std::vector<cc::Field> serializedExpected;cc::Digest serializedFingerprint{};
 std::vector<TransientZeroContract> transientZeroOnly;
 unsigned iniCells=0,jsonArrays=0;
 bool financialSubsetOnly=true,all21ExpectedAvailable=false;
 bool nativeSaveCorrespondence=false,crashRecoveryComplete=false;
 bool serverWalletValidated=false,wholeActorReady=false;
};
namespace detail {
// DATA routing core. Production supplies only the fixed native conversions
// below; these callbacks do not authenticate an observation or grant state.
struct Conversions {
 std::function<std::optional<cc::Number>(const cc::Number&)> ini;
 std::function<std::optional<std::vector<cc::Number>>(const std::vector<cc::Number>&)> json;
};
Route FieldRoute(unsigned)noexcept;
Result Project(const cc::PrivateReadback&,const Conversions&)noexcept;
std::optional<cc::Digest> SerializedFingerprint(const std::vector<cc::Field>&)noexcept;
}
struct Callbacks {
 // REQUIRED trusted root compatibility gate for these exact original runners.
 // Not configurable from peer input. The adapter additionally checks named
 // script metadata/full body pins and exact native builtin entry regions.
 std::function<bool()> nativeBuildApproved;
};
// No construction-time engine calls, hooks, files, global/instance setters,
// original load/save execution, native graph aliases, grants or Ready. Call on
// the sole trusted engine thread, with no helper reentry, outside serialization
// and native JSON callbacks. JSON arrays are freshly owned temporaries.
class NativeClientCheckpointCanonical {
public:
 NativeClientCheckpointCanonical(YYTK::YYTKInterface*,bool steam,Callbacks);
 bool BindEngineThread(DWORD)noexcept;
 // Must be the actual immutable private Store lookup, never client state.
 // Shape validation is not authentication. Existing strict load verifier is
 // deliberately unchanged; pending2 remain a separate unavailable contract.
 Result PrepareExpected(const cc::Observation& actualHistorical)noexcept;
private:
 YYTK::YYTKInterface* engine_;bool steam_;Callbacks callbacks_;
 DWORD thread_=0;bool running_=false;
};
const char* Name(Code)noexcept;
}
