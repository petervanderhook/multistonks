#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <functional>
#include <memory>

namespace stonks::actorcontext {
enum class Code {Disabled,Pending,Completed,WrongThread,WrongBuild,Unsupported,
    Reentrant,ScopeFault,NativeCallFailed,PrivateChanged};
struct Result {
    Code code=Code::Disabled;const char* stage="disabled";
    unsigned originalCalls=0,redirectedCalls=0,redirectedFieldMask=0;
    bool ownedResultMatched=false,originalArraysUnchanged=false;
    bool dispatchRestored=false,pageProtectionRestored=false;
    bool nativeReadOnlyContextProofOnly=true,worldContinuation=false,
        serverWalletValidated=false,wholeActorReady=false;
};
struct Callbacks {
    // Trusted root build/lifecycle observations only. No network/GML source.
    std::function<bool()> nativeBuildApproved;
    std::function<bool()> nativeCharacterReady;
};
// Default OFF. This narrowly tests the ORIGINAL, pinned READ-ONLY
// average_ac_price(0) against TWO newly owned numeric arrays. It never calls
// money_add, settlement, creation, save, native actor setters or arbitrary code.
//
// The original uses a direct map lookup, not a virtual getter. A cold-installed
// owned hook intercepts only that EXACT caller, global object, engine thread,
// field IDs and synchronous read-only invocation. Every foreign lookup forwards
// once. No object pointer, map, vtable or native field is replaced. In particular
// vtable slot0 is a deleting destructor and is NEVER called or changed.
// Once installed, the pass-through hook requires process-lifetime module
// retention, including partial installation, matching the existing native hooks.
// This is NOT a private-actor inverse codec or a continuing-world driver.
class NativeGlobalAverageProbe {
public:
    NativeGlobalAverageProbe(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,Callbacks,bool explicitOptIn=false);
    ~NativeGlobalAverageProbe();
    bool BindEngineThread(DWORD)noexcept;
    bool Install()noexcept;
    Result Probe()noexcept;
    bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
