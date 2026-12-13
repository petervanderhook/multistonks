#pragma once
#include "../actor-retirement/native-retirement.hpp"
#include <functional>
#include <memory>
namespace stonks::actorcontext::selfdebt {
enum class Code {Disabled,Pending,Completed,WrongThread,WrongBuild,Conflict,
 Unsupported,Reentrant,ScopeFault,NativeCallFailed,PrivateChanged};
struct Result {
 Code code=Code::Disabled;const char* stage="disabled";
 unsigned originalCalls=0,readRedirects=0,writeRedirects=0,readMask=0,writeMask=0;
 bool ownedSelfMatched=false,ownedGlobalsMatched=false,realFieldsUnchanged=false,
      realControllerDateUnchanged=false,scopeClosed=false;
 bool privateSelfMechanicalProofOnly=true,fullAliasIsolation=false,
      wholeActorReady=false,worldContinuation=false;
};
struct Callbacks {
 std::function<bool()> nativeBuildApproved;
 // Root actual saved HOST + current sole controller/session/slot binding.
 // No network/GML identity. Absent at cold install; required for Probe.
 std::function<std::optional<retirement::Binding>()> currentSavedHost;
 // Missing OR true rejects installation. Must include configured Avg/short
 // modes; implementation additionally checks their actual Aurie hook names.
 std::function<bool()> conflictingProbeConfigured;
};
// Default OFF / UNLINKED. Cold process-lifetime hooks of the EXISTING SHARED
// Get/GetL implementation entries, NEVER vtable replacement. Mutually exclusive
// with Avg/short-costs. Unrelated owner/field/caller/thread forwards once.
// Probe invokes original pinned dolg_get ONCE on actual unique native control,
// real date unchanged, Global.dolg owned REAL42, loans new empty owned ARRAY,
// Self.dooolg/dlg/all_dolg owned cells -> REAL42/0/0. all_dolg is the native
// threshold flag, not a sum. No fake instance/date,
// resource/saves/UI/grants or whole-actor isolation claim.
// Impl constructs no RValues; temporaries occur only in engine-thread Install/
// Probe after thread binding. Any patch
// attempt retains state and MUST veto module unload; no hot hook removal.
class NativeSelfDebtProbe {
public:
 NativeSelfDebtProbe(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,Callbacks,bool explicitOptIn=false);
 ~NativeSelfDebtProbe();
 bool BindEngineThread(DWORD)noexcept;
 bool Install()noexcept;
 // Called synchronously from root's exact native o_control Step_1 event using
 // that event's actual Self pointer. Never retained across events; validates
 // native sole-instance identity/type/vtable/id before AND after the call.
 // Does not require the SDK active-room instance list to contain this Self.
 // Pending if no saved host/observed controller yet; no original call then.
 // After actual invocation, one-shot even if native result/readback fails.
 Result Probe(YYTK::CInstance* observedController)noexcept;
 bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
