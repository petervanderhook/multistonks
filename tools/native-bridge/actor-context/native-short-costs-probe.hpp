#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <functional>
#include <memory>
namespace stonks::actorcontext::shortcosts {
enum class Code {Disabled,Pending,Completed,WrongThread,WrongBuild,Conflict,Unsupported,
 Reentrant,ScopeFault,NativeCallFailed,PrivateChanged};
struct Result {
 Code code=Code::Disabled;const char* stage="disabled";
 unsigned originalCalls=0,readRedirects=0,writeRedirects=0,readMask=0,writeMask=0;
 bool ownedWriteMatched=false,originalArraysUnchanged=false,scopeClosed=false;
 bool ownedArrayWriteProofOnly=true,fullAliasIsolation=false,wholeActorReady=false,
      serverWalletValidated=false,worldContinuation=false;
};
struct Callbacks {
 std::function<bool()> nativeBuildApproved,nativeCharacterReady;
 // Required explicit local configuration check. True OR missing rejects the
 // install before any patch. Root must treat the Average flag as conflicting.
 std::function<bool()> conflictingProbeConfigured;
};
// Default OFF / UNWIRED. The one supported invocation is the ORIGINAL pinned
// short_costs_reset(REAL0), two newly owned30-cell numeric arrays: costs[0]
// REAL42 -> REAL0. The native short/array-index validation remains original.
// REAL-only source guards exclude parser/trace paths; no RNG/UI/save/DS work.
// Virtual Get and direct-Find setter lookups are distinct exact caller scopes.
// Vtable, global object/map and real native fields are NEVER replaced/written.
// Native assignment may manage its OWNED array/COW/GC bookkeeping; this probe
// tests only the stated two arrays, not all aliases or private actor isolation.
// Cold installation before character/load continuation requires root's YYTK
// and module lifetime protection BEFORE Install. Any partial attempt is
// restart-only: no hook removal/hot unload, even after a successful scope.
class NativeShortCostsProbe {
public:
 NativeShortCostsProbe(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,Callbacks,bool explicitOptIn=false);
 ~NativeShortCostsProbe();
 bool BindEngineThread(DWORD)noexcept;bool Install()noexcept;
 Result Probe()noexcept;bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
