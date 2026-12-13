#pragma once
#include "host-opening-store.hpp"
#include "character-selection.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
#include <functional>
#include <optional>

namespace stonks::perkdraft {
using Key=hostopening::Key;using Digest=hostopening::Digest;
struct Context {
    Key world{},session{},player{};
    std::uint64_t requestId=0,creationEpoch=0;
    Digest selectionFingerprint{};
    bool operator==(const Context&)const=default;
};
// Supplied ONLY by a trusted durable host random-choice owner. This module
// neither samples RNG nor accepts random/economic DATA from a network parser.
struct TrustedGamblerInput {
    Context context;Key receiptId{};Digest fingerprint{};
    std::int64_t moneyDelta=0; // exact native range -150000..300000
};
struct Descriptor {
    std::string id;
    hostopening::Value::Object economicFields;
    bool requiresGamblerInput=false,trueBusinessmanMetadataApply=false;
};
struct Draft {
    Context context;
    hostopening::Edition edition=hostopening::Edition::Steam;
    std::vector<std::string> selectedPerks;
    Digest definitionFingerprint{};
    double moneyPlus=0,moneyDebt=0;
    std::array<double,7> reputationChanges{};
    bool gamblerInputSubstituted=false,trueBusinessmanMetadataApplied=false;
    Key hostRandomReceipt{};Digest hostRandomFingerprint{};
    // Native selection accumulation ONLY. These known next stages remain
    // pending for every selected profile, including static/display-only perks.
    bool nativeActorInitializationPending=true,wholeActorReady=false;
};
enum class Code { DescriptorsRead,DraftEvaluated,SelectionMatched,InvalidInput,
    WrongThread,Reentrant,RegistryUnavailable,UnsupportedDescriptor,MissingGamblerInput,
    NativePinRejected,MethodBindingUnavailable,NativeEvaluationFailed,HostChanged,SelectionMismatch };
enum class Stage { None,HostWitnessBefore,RegistryPresence,RegistryArray,Definition,
    DefinitionId,Hidden,Compatibility,Effects,EffectNames,EffectName,EffectValue,
    EffectData,DescriptorValidation,ScriptLookup,DraftCreate,DraftBinding,Clone,
    NativeCall,ReadResult,HostWitnessAfter,Complete,BindCreate,BindIsMethod,BindIndex,BindSelf };
enum class Field { None,Id,Hidden,IncompatibleWith,Effects,MoneyPlus,MoneyDebt,
    RepChanges,Apply,BonusLines,BonusVars,MoneyAmount,Unknown };
struct Diagnostic {
    Stage stage=Stage::None;Field field=Field::None;
    int nativeKind=-1; // fixed RValue kind only; no native values or identifiers
};
struct Result {
    Code code=Code::InvalidInput;std::vector<Descriptor> descriptors;std::optional<Draft> draft;
    // Set immediately before method_call and retained on every failure path.
    // Preflight/witness/binding rejection has not invoked the native evaluator.
    bool nativeEvaluationInvoked=false;
    Diagnostic diagnostic;
};
namespace detail {
Field FieldOf(std::string_view)noexcept;
// Only the pinned trusted method_get_index result: exact Script asset REF tag.
// This does not make references valid numeric economic DATA.
std::optional<int> BoundScriptIndex(unsigned nativeKind,std::uint64_t raw)noexcept;
template<class Invoke> decltype(auto) InvokeDraft(Result& result,Invoke&& invoke){
    result.nativeEvaluationInvoked=true;
    return invoke();
}
}
bool ValidContext(const Context&)noexcept;
bool ValidDescriptor(const Descriptor&)noexcept;
bool ValidRequest(const Context&,const std::vector<std::string>&,const std::optional<TrustedGamblerInput>&)noexcept;
Code CompareCapturedSelection(const Draft&,const hostopening::Record&)noexcept;
const char* Name(Code)noexcept;
const char* Name(Stage)noexcept;
const char* Name(Field)noexcept;

// Default-unwired, no hooks or constructor engine calls. Root must call only on
// its trusted engine thread outside originals/load/save/settlement scopes.
// World/actor lifecycle ownership is the caller's obligation. No actor/global
// swap, CInstance cast, control creation, gostart, native RNG, grant or save.
// Root must first validate the actual catalog's current unlock/configuration
// policy and bind that approved request to Context.selectionFingerprint. This
// evaluator independently rejects hidden/incompatible native definitions but
// never executes unlock callbacks or grants a factory capability.
class NativePerkDraft {
public:
    // Optional additional canonical host/world witness supplied by the root.
    // If supplied, both observations must exist and match around evaluation.
    using HostWitness=std::function<std::optional<Digest>()>;
    NativePerkDraft(YYTK::YYTKInterface*,bool steam,HostWitness={});
    bool BindEngineThread(DWORD)noexcept;
    Result ReadDescriptors(const Context&,const std::vector<std::string>&);
    Result Evaluate(const Context&,const std::vector<std::string>&,
        const std::optional<TrustedGamblerInput>& randomInput=std::nullopt);
private:
    YYTK::YYTKInterface* engine_;bool steam_,running_=false;DWORD thread_=0;HostWitness witness_;
};
}
