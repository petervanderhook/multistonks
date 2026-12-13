#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include "../src/native-session-bridge.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace stonks::titlemenu {
// These are native option indices, not the prototype form's unbound labels.
struct HostCreationRequest {
    std::uint64_t requestId=0;
    std::string playerName,gameName;
    unsigned difficulty=1,cashPreset=2,companyCount=12,dividendsOption=0,luckOption=0,playerLimit=4;
    double clockRate=0.6;
    std::optional<std::uint32_t> explicitSeed;
};
struct NativeHostRules {
    std::array<unsigned,14> level{};
    unsigned companyCount=0;
    double startingCash=0,clockRate=0.6;
};
bool BuildNativeHostRules(const HostCreationRequest&,unsigned preservedOption11,NativeHostRules&,std::string& error);

enum class HostCreationPhase {Idle,ClosingMenu,PickingSlot,SlotReserved,CreatingWorld,HostCharacter,Cancelled,Failed};
enum class CreationAuthorityKind {HostWorld,ClientLocal};
// AUTHENTICATED Join-world affinity supplied only by the native bridge. A
// ClientLocal continuation creates a local native character/save; it never
// impersonates a hosting transport or authorizes shared-world publication.
struct ClientLocalAuthority {
    std::array<unsigned char,16> session{},remoteWorld{},player{},remoteHost{};
    std::uint64_t configurationRevision=0,creationEpoch=0,incarnation=0,connectionGeneration=0;
    unsigned playerLimit=0;
    bool operator==(const ClientLocalAuthority&)const=default;
};
// Engine-thread coordinator. It does not install hooks or expose a packet/GML
// command. The bridge must wire BOTH slot-script guards and controller gates
// before enabling Begin; without that proof Begin refuses to mutate anything.
class NativeHostCreation {
public:
    using BootstrapReader=std::function<std::optional<game::HostBootstrap>()>;
    using PrepareSlot=std::function<bool(const game::HostBootstrap&,const HostCreationRequest&,const NativeHostRules&,const std::string&)>;
    using TransitionObserver=std::function<bool(HostCreationPhase)>;
    using ClientAuthorityReader=std::function<std::optional<ClientLocalAuthority>()>;
    using PrepareClientSlot=std::function<bool(const ClientLocalAuthority&,const HostCreationRequest&,const NativeHostRules&,const std::string&)>;
    NativeHostCreation(YYTK::YYTKInterface*,bool steam,DWORD engineThread,BootstrapReader,PrepareSlot,TransitionObserver = {},std::function<bool()> profileOnly = {});
    void SetContinuationGuardsReady(bool ready) noexcept;
    bool Begin(const HostCreationRequest&);
    // Trusted dedicated-process supervisor only. Replaces only the local UI
    // form-open precondition; transport, slot, rules and original-call gates
    // are identical to ordinary Host creation. Never used by GML or a peer.
    bool BeginWorldWorker(const HostCreationRequest&);
    bool SetClientLocalCallbacks(ClientAuthorityReader,PrepareClientSlot);
    bool ClearClientLocalCallbacks();
    bool BeginClientLocal(const HostCreationRequest&);
    CreationAuthorityKind AuthorityKind()const noexcept{return clientAuthority_?CreationAuthorityKind::ClientLocal:CreationAuthorityKind::HostWorld;}
    void Poll();
    // The savedb_assign_slot_for_new_game detour invokes BeforeAssignment,
    // original exactly once if true, then AfterAssignment. False suppresses
    // original (which otherwise unconditionally deletes the selected slot).
    bool BeforeAssignment(YYTK::CInstance*,int,YYTK::RValue**);
    void AfterAssignment();
    // _slot_picker_start_game must be suppressed unless this returns true.
    // AfterPickerContinue follows its original invocation exactly once.
    bool AllowPickerContinue(YYTK::CInstance*,int);
    void AfterPickerContinue();
    // Gate the initialized o_startgame Step BEFORE it can construct a
    // controller. Never suppress an already-created controller's Create body.
    bool AllowStartgameStep(YYTK::CInstance*);
    void ObserveControllerCreateBefore(YYTK::CInstance*);
    void AfterControllerCreate();
    // Trusted post-Create grant failure only. Retains the owned epoch and
    // reserved slot; never deletes/resets a native character or affects SP.
    bool FailClientCreation();
    void Cancel();
    bool ResetAtTitle();
    bool OwnsContinuation()const noexcept;
    bool Active()const noexcept;
    HostCreationPhase Phase()const noexcept;
    const std::string& Status()const noexcept;
    const std::optional<NativeHostRules>& AcceptedRules()const noexcept;
    unsigned ContinueMask()const noexcept{return continueMask_;}
    unsigned RuleMatchMask()const noexcept{return ruleMatchMask_;}
    // This component stops at character selection. It never authorizes world
    // publication, a financial actor, guest construction, or a saved resume.
private:
    YYTK::YYTKInterface* engine_;
    bool steam_,guards_=false,assignmentInFlight_=false;
    bool pickerContinueInFlight_=false,pickerContinued_=false;
    std::atomic<bool> ownsEpoch_{false};
    DWORD thread_;
    BootstrapReader bootstrapReader_;
    PrepareSlot prepareSlot_;
    TransitionObserver transitionObserver_;
    HostCreationPhase phase_=HostCreationPhase::Idle;
    std::string status_,slot_;
    std::uint64_t lastRequest_=0;
    std::optional<game::HostBootstrap> bootstrap_;
    std::optional<ClientLocalAuthority> clientAuthority_;
    ClientAuthorityReader clientReader_;
    PrepareClientSlot prepareClientSlot_;
    std::function<bool()> profileOnly_;
    std::optional<NativeHostRules> rules_;
    HostCreationRequest request_;
    std::int64_t menuId_=-1;
    YYTK::RValue savedMenuLevels_,savedGameMode_;
    bool menuSnapshot_=false;
    unsigned continueMask_=0,ruleMatchMask_=0;
    bool OnThread()const noexcept;
    bool CurrentSession()const;
    YYTK::RValue Global(const char*);
    YYTK::RValue* Member(YYTK::CInstance*,const char*);
    YYTK::RValue Call(const char*,YYTK::CInstance*,std::initializer_list<YYTK::RValue>);
    bool OneInstance(const char*,YYTK::RValue* id=nullptr);
    bool InstanceIs(YYTK::CInstance*,const char*);
    bool VerifyCopiedRules();
    void ResetPickerConfirmation();
    bool Fail(const char*);
    bool BeginWithAuthority(const HostCreationRequest&,bool clientLocal,bool dedicatedWorker=false);
    bool UnownedNativeAllowed()const noexcept;
};
}
