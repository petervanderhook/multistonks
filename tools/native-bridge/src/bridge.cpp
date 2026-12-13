// Build-guarded development bridge. Network sessions require an explicit local
// flag plus a Host/Join command; the current integration binds host to loopback.
#include <YYToolkit/YYTK_Shared.hpp>
#include "native-session-bridge.hpp"
#include "native-day-history.hpp"
#include "../client-character/native-client-properties.hpp"
#include "native-world-supervisor.hpp"
#include "../gameplay/action-json.hpp"
#include "../options/options-clock.hpp"
#include "../actor-guards/actor-guards.hpp"
#include "../quote-probe/native-quote-probe.hpp"
#include "../actor-initialization/native-fresh-capture.hpp"
#include "../actor-initialization/native-host-opening.hpp"
#include "../actor-context/native-global-average-probe.hpp"
#include "../actor-context/native-short-costs-probe.hpp"
#include "../actor-context/native-context-resource-snapshot.hpp"
#include "../actor-context/native-private-resources.hpp"
#include "../actor-context/native-self-debt-probe.hpp"
#include "../actor-context/native-field-context.hpp"
#include "../actor-context/native-actor-cell-frame.hpp"
#include "../actor-context/native-day-context-frame.hpp"
#include "../actor-context/native-current-resource-data.hpp"
#include "../actor-context/native-calendar-observer.hpp"
#include "../actor-retirement/native-host-origin.hpp"
#include "../actor-initialization/native-save-evidence.hpp"
#include "../actor-initialization/client-checkpoint-store.hpp"
#include "../actor-initialization/host-checkpoint-store.hpp"
#include "../actor-initialization/world-checkpoint-bundle.hpp"
#include "../actor-initialization/native-host-load.hpp"
#include "../actor-initialization/native-client-checkpoint-canonical.hpp"
#include "../actor-initialization/native-generation-store.hpp"
#include "../actor-initialization/native-snapshot-stager.hpp"
#include "../gameplay/native-gameplay.hpp"
#include "../gameplay/native-host-stock-guard.hpp"
#include "../gameplay/native-client-world.hpp"
#include "../gameplay/native-company-charts.hpp"
#include "../gameplay/client-stock-split.hpp"
#include "../day-transition/native-guest-company-delete.hpp"
#include "../gameplay/native-market.hpp"
#include "../gameplay/native-stock-time.hpp"
#include "../client-character/native-client-character.hpp"
#include "../client-character/native-cash-grant-client.hpp"
#include "../client-character/native-multiplayer-load-guard.hpp"
#include "../client-character/native-client-trades.hpp"
#include "../client-character/native-client-rejoin.hpp"
#include "../actor-initialization/native-multiplayer-profile.hpp"
#include "../clock-rate/native-clock-rate.hpp"
#include "../clock-rate/calendar-soak.hpp"
#include "../day-transition/transition-timing.hpp"
#include "../day-transition/native-save-timing.hpp"
#include "../day-transition/native-daily-stages.hpp"
#include "../day-transition/native-dim-policy.hpp"
#include "../day-transition/native-host-day-capture.hpp"
#include "../day-transition/native-host-day-journal.hpp"
#include "../day-transition/native-day-distance.hpp"
#include "../day-transition/native-day-ui-scope.hpp"
#include "../title-menu/native-title-menu.hpp"
#include "../title-menu/host-creation-binding.hpp"
#include "../title-menu/native-toolbar-command.hpp"
#include "../topbar/native-topbar.hpp"
#include "speed-policy.generated.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <charconv>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>

using namespace Aurie;
using namespace YYTK;
namespace fs = std::filesystem;
std::optional<stonks::game::NativePublicWorld> ProduceNativeWorld();
bool ConsumeNativeWorld(const stonks::game::JoinBootstrap&,std::string_view);

namespace {
using EngineCodeEvent = FunctionWrapper<bool(CInstance*, CInstance*, CCode*, RValue*, int)>;
struct Build {
    const char* edition;
    const char* version;
    const char* codeHash;
    const char* dataHash;
    uint32_t cityClockBranch;
    uint32_t outgoingDayBranch;
    const stonks::native_patches::Patch* speedPolicy;
    std::size_t speedPolicyCount;
};
constexpr Build builds[] = {
    {"Steam", "0.11.0.5", "4b14f420f830496721ad0917dca1ec4b93643e78f46f997d6678162feeebf212",
     "c49e7e5ca96d6f7331489cccd64b5a2468c37d0e9587b550cf599d333438b534", 0x1ca9ebf, 0x8ceca9,
     stonks::native_patches::steamSpeed.data(),stonks::native_patches::steamSpeed.size()},
    {"GOG", "0.11.0.5", "e41f8261a3edc5821703112879ceb0bcead339c55761c5a71b290dabc9bb8dd0",
     "98d933535152646252cf89a884b5763862ad5afc98b113b1cd69b072bf7d5df0", 0x1caa23f, 0x8cf5c9,
     stonks::native_patches::gogSpeed.data(),stonks::native_patches::gogSpeed.size()}
};
YYTKInterface* engine = nullptr;
fs::path gameDirectory,nativeHostStateRoot;
fs::path nativeLogName="native-bridge.log";
std::unique_ptr<stonks::worldprocess::Worker> nativeWorkerEndpoint;
std::optional<stonks::worldprocess::Configuration> nativeWorkerConfiguration;
std::unique_ptr<stonks::worldprocess::NativeWorldSupervisor> nativeWorldSupervisor;
bool nativeWorkerCapabilityInvalid=false;
const Build* currentBuild = nullptr;
DWORD engineThread = 0;
ULONGLONG nextProbe = 0;
bool engineReadsDisabled = false;
std::atomic<bool> bridgeInitializationComplete{false};
thread_local bool insideCallback = false;
std::set<std::string> seenEvents;
AurieModule* toolkitModule = nullptr;
bool toolkitErrorHookDisabled = false;
bool clockProbeAllowed = false;
bool loadTimingEnabled = false;
LONGLONG loadTimingFrequency = 0;
std::array<unsigned,2> loadTimingCounts{};
bool loadAsyncTimingArmed = false;
bool clockProbeActive = false;
bool clockProbeKeyDown = false;
bool developmentGatesPatched = false;
bool newsDispatchReported = false;
bool newsConversionReported = false;
std::unique_ptr<stonks::game::NativeSessionBridge> nativeSession;
std::unique_ptr<stonks::options::OptionsClock> optionsClock;
std::unique_ptr<stonks::actors::ActorGuards> actorGuards;
std::unique_ptr<stonks::quoteprobe::NativeQuoteProbe> quoteProbe;
std::unique_ptr<stonks::initialization::NativeFreshCapture> freshCapture;
std::unique_ptr<stonks::hostopening::NativeHostOpening> hostOpening;
std::unique_ptr<stonks::actorcontext::NativeGlobalAverageProbe> nativeGlobalAverageProbe;
bool nativeGlobalAverageInstallAttempted=false,nativeGlobalAverageInstalled=false,nativeGlobalAverageAttempted=false;
std::unique_ptr<stonks::actorcontext::shortcosts::NativeShortCostsProbe> nativeShortCostsProbe;
bool nativeShortCostsInstallAttempted=false,nativeShortCostsInstalled=false,nativeShortCostsAttempted=false;
std::unique_ptr<stonks::actorcontext::resources::NativeContextResourceSnapshot> nativeContextResources;
bool nativeContextResourcesAttempted=false;
std::unique_ptr<stonks::actorcontext::privateresources::NativePrivateResourceSet> nativePrivateResources;
bool nativePrivateResourcesAttempted=false;
std::unique_ptr<stonks::actorcontext::selfdebt::NativeSelfDebtProbe> nativeSelfDebtProbe;
bool nativeSelfDebtInstallAttempted=false,nativeSelfDebtInstalled=false,nativeSelfDebtAttempted=false;
std::string nativeSelfDebtDiagnostic;
std::unique_ptr<stonks::actorcontext::fieldcontext::NativeFieldContext> nativeFieldContext;
bool nativeFieldContextInstallAttempted=false,nativeFieldContextInstalled=false,nativeFieldContextAttempted=false;
bool nativeFieldContextMigrationEnabled=false;
bool nativeFieldNamespaceEnabled=false;
bool nativeColdRegistryAttempted=false;
// Local opt-in native lifecycle gate, never an actor factory or network input.
// Retain only exact retired IDs so deferred cleanup cannot run uninitialized
// game scripts after the synchronous gate has returned.
struct ControllerLifecycleGate {
    bool active=false,failed=false;DWORD thread=0;std::int64_t object=-1;
    std::array<std::int64_t,2> ids{{-1,-1}};
    std::array<CInstance*,2> pointers{};
    unsigned creating=2,createSuppressed=0,otherSuppressed=0;
    // A separate disposable full-constructor observation, never a factory.
    CCode* observedCreate=nullptr;
    bool menuRulesReturned=false,permitFullCreate=false,fullCreateOnStack=false,frozen=false;
    struct CreationAttempt {
        bool fullCreateConsumed=false,fullPreCreateReturned=false;
        std::int64_t fullCreateId=-1;unsigned fullCreateCalls=0,fullPreCreateCalls=0;
    };
    std::array<CreationAttempt,2> creationAttempts{};unsigned creationOrdinal=0,nestedForwarded=0;
    CreationAttempt& Current(){return creationAttempts.at(creationOrdinal);}
    bool retainedRequested=false,retainedPrepared=false;
    unsigned retainedFrames=0;
    bool retainedContinuation=false,retainedWorldRunning=false,retainedWorldOnStack=false;
    bool retainedDeferred=false,retainedBinding=false;
    bool retainedGuestViewRequested=false,retainedGuestViewRunning=false;
    bool retainedLoanRequested=false,retainedLoanAwaitingHost=false;
    bool retainedClientDayRequested=false,retainedClientDayAwaitingHost=false,retainedClientDayRunning=false;
    unsigned retainedClientDayCalls=0;
    unsigned retainedGuestDaysDenied=0;
    unsigned retainedWorldEvents=0,retainedWorldSettlements=0;
    std::array<std::int64_t,64> nestedCreatedIds{};
    unsigned nestedCreatedCount=0;
} controllerLifecycleGate;
std::unique_ptr<stonks::actorcontext::actorcells::NativeActorCellFrame> nativeActorCellFrame;
bool nativeActorCellFrameAttempted=false;
std::unique_ptr<stonks::actorcontext::daycontext::NativeDayContextFrame> nativeDayContextFrame;
std::array<bool,2> nativeDayContextFrameAttempted{};
bool nativeDayContextFamilyEnabled=false;
bool nativeFinancialRowsEnabled=false,nativeFinancialRowsBaselineAttempted=false;
std::uint64_t nativeFinancialRowsRequest=0,nativeFinancialRowsNextPoll=0;
std::unique_ptr<stonks::actorcontext::resources::NativeContextResourceSnapshot> nativeDayCurrentSnapshot;
std::unique_ptr<stonks::actorcontext::privateresources::NativePrivateResourceSet> nativeDayCurrentResources;
std::unique_ptr<stonks::actorcontext::calendar::NativeCalendarObserver> nativeCalendarObserver;
bool nativeCalendarInstallAttempted=false,nativeCalendarInstalled=false;
std::uint64_t nativeCalendarLoggedSequence=0;
std::string nativeCalendarDiagnostic;
std::unique_ptr<stonks::hostorigin::NativeHostOrigin> nativeHostOrigin;
std::unique_ptr<stonks::retirement::NativeRetirementCoordinator> nativeHostRetirement;
bool nativeHostRetirementBindAttempted=false,nativeBankruptcyFixtureEnabled=false,nativeBankruptcyFixtureAttempted=false;
bool nativeBankruptcyFixtureWaitGuest=false,nativeRetiredWorldClockProbeEnabled=false;
bool nativeGuestBankruptcyFixtureEnabled=false,nativeGuestBankruptcyFixtureAttempted=false;
bool nativeWorldsaveScenarioEnabled=false,nativeWorldsaveScenarioRejected=false;
std::uint64_t nativeWorldsaveScenarioNextPoll=0;
// Bounded native startup experiment, not the production Host launcher. The
// eventual supervisor supplies validated settings/isolated process ownership.
bool nativeWorldWorkerRequested=false;
unsigned nativeWorldWorkerStartup=0;
bool nativeWorkerResumeChecked=false;
std::optional<stonks::worldbundle::Bundle> nativeWorkerResumeCut;
struct NativeGuestRetirementReport {
    std::optional<stonks::clientcharacter::LocalCharacter> source;
    std::uint64_t request=0,nextAttempt=0;
    bool acknowledged=false,handoffStarted=false,titleCreated=false,creationStarted=false;
    bool voluntary=false,titleRejected=false;
    std::uint64_t deadline=0;
} nativeGuestRetirementReport;
bool nativeRetiredWorldClockProbeEntered=false,nativeRetiredWorldClockProbeFinished=false;
double nativeRetiredWorldClockProbeFirstDate=0;
bool nativeRetiredHostSaveFlagReady=false,nativeRetiredWorldClockScopeActive=false;
std::uint64_t nativeRetiredSaveScopesLogged=0;
bool nativeParttimeCalendarFixtureEnabled=false,nativeParttimeCalendarFixtureAttempted=false;
bool nativeGuestParttimeCalendarFixtureEnabled=false,nativeGuestParttimeCalendarFixtureAttempted=false;
std::uint64_t nativeParttimeCalendarFixtureNextPoll=0,nativeGuestParttimeCalendarFixtureNextPoll=0;
std::string nativeHostOriginDiagnostic,nativeHostRetirementDiagnostic;
std::unique_ptr<stonks::saveevidence::NativeSaveEvidence> saveEvidence;
std::unique_ptr<stonks::gameplay::NativeGameplay> nativeGameplay;
std::unique_ptr<stonks::gameplay::NativeStockTime> nativeGuestStockTime;
bool nativeGuestStockTimeReady=false;
bool nativeGuestStockTimeAttempted=false;
std::unique_ptr<stonks::clientworld::NativeClientWorld> nativeClientWorld;
stonks::companycharts::NativeMirror nativeCompanyChartMirror;
stonks::companycharts::PendingHistory pendingCompanyCharts;
std::uint64_t nativeCompanyChartPage=0;
std::string nativeCompanyChartDiagnostic;
std::unique_ptr<stonks::guestcompany::NativeGuestCompanyDelete> nativeGuestCompanyDelete;
bool nativeGuestCompanyDeleteAttempted=false;
std::unique_ptr<stonks::clientcharacter::NativeClientCharacter> nativeClientCharacter;
std::unique_ptr<stonks::cashgrant::NativeCashGrantClient> nativeCashGrantClient;
bool nativeClientContinuationGateReady=false,nativeClientContinuationGateAttempted=false;
std::unique_ptr<stonks::clienttrades::NativeClientTrades> nativeClientTrades;
std::unique_ptr<stonks::clientproperties::NativeClientProperties> nativeClientProperties;
bool clientCheckpointEnabled=false,clientCheckpointProviderBound=false;
bool hostCheckpointEnabled=false,hostCheckpointProviderBound=false;
std::unique_ptr<stonks::worldbundle::Store> nativeWorldBundle;
struct WorldSaveJob {
    struct Monthly {
        stonks::hostopening::Key world,session;
        std::int64_t controller;
        std::string slot;
        bool zeroOption;
    };
    std::optional<Monthly> monthly;
    bool savingMonthly=false;
    unsigned state=0;
    ULONGLONG started=0,retryAfter=0;
    stonks::hostopening::Key generation{};
    std::string waiting;
    std::uint64_t stagedChanges=0,savedChanges=0;

    // Keep a manual request's answer stable while background saves run.
    std::uint64_t request=0;
    unsigned manualState=0;
    stonks::hostopening::Key manualGeneration{};

    void Finish(bool committed){
        savingMonthly=false;
        state=committed?3:4;
        if(committed)savedChanges=stagedChanges;
        else retryAfter=GetTickCount64()+5000;
        if(manualState==2){
            manualState=state;
            manualGeneration=generation;
        }
    }
} worldSaveJob;
bool stopAfterHostCheckpoint=false;
std::optional<stonks::hostopening::Key> hostCheckpointObservedGeneration;
std::optional<std::uint32_t> hostCheckpointDiagnostic;
bool clientCheckpointStoreEnabled=false,clientCheckpointStoreFailed=false;
thread_local bool readingCheckpointFrontier=false;
std::unique_ptr<stonks::clientcheckpointstore::Store> clientCheckpointStore;
std::optional<stonks::hostopening::Key> clientCheckpointObservedGeneration;
std::optional<stonks::clientcheckpoint::Observation> clientCheckpointDurableObservation;
std::optional<stonks::clientcharacter::LocalCharacter> pendingOpeningSave;
bool openingHistoryReady=false;
ULONGLONG facilitiesSaveDeadline=0;
bool clientCheckpointCanonicalProbeEnabled=false,clientCheckpointCanonicalProbeAttempted=false;
std::uint64_t clientCheckpointArmOrdinal=0,clientCheckpointObservedOrdinal=0,clientCheckpointNextAttempt=0;
std::optional<std::uint32_t> clientCheckpointDiagnostic;
std::unique_ptr<stonks::clientrejoin::NativeClientRejoin> nativeClientRejoin;
std::unique_ptr<stonks::hostload::NativeHostLoad> nativeHostLoad;
stonks::hostload::NativeHostLoad* nativeHostLoadAsyncOwner=nullptr;
CInstance* nativeHostLoadAsyncCursor=nullptr;
unsigned nativeHostLoadAsyncImmediate=0;
stonks::hostload::NativeHostLoad* nativeHostLoadgameOwner=nullptr;
unsigned nativeHostLoadgameImmediate=0;
bool BindNativeAfterLoadObserver();
std::optional<stonks::clientrejoin::WorldView> latestAuthenticatedGuestWorld;
std::optional<stonks::game::JoinBootstrap> latestAuthenticatedGuestWorldSource;
std::optional<stonks::titlemenu::ClientLocalAuthority> nativeRejoinAttempt;
bool nativeAfterLoadObserverAttempted=false,nativeAfterLoadObserverReady=false;
stonks::clientrejoin::NativeClientRejoin* nativeRejoinAsyncOwner=nullptr;
YYTK::CInstance* nativeRejoinAsyncCursor=nullptr;
unsigned nativeRejoinAsyncImmediate=0;
stonks::clientrejoin::NativeClientRejoin* nativeRejoinLoadgameOwner=nullptr;
unsigned nativeRejoinLoadgameImmediate=0;
std::optional<stonks::clientcharacter::LocalCharacter> CurrentLocalCharacter(){
    if(nativeClientRejoin)if(auto restored=nativeClientRejoin->Current())return restored;
    return nativeClientCharacter?nativeClientCharacter->Current():std::nullopt;
}
bool TickNativeRejoin(const char* activeNativeEvent,CInstance* actualSelf);
CInstance* nativeRejoinSaveControl=nullptr; // synchronous End Step only; never retained across callbacks
std::optional<stonks::clientworld::Snapshot> lastGuestWorldSnapshot;
// Valid only alongside lastGuestWorldSnapshot, which keeps host journal keys.
stonks::clientworld::Clock lastGuestLocalClock{};
static_assert(stonks::gameplay::CommoditySlots==stonks::companycharts::CommodityCount);
std::optional<stonks::gameplay::CommodityPrices> lastGuestCommodityPrices;
// A returning character starts at the saved day's closing market. While
// pulling the following days, keep the live frame queued and coalescing.
void Log(const std::string& message);
struct RejoinDays {
    unsigned first=0,next=0,unavailable=0;
    std::uint64_t request=0;
    stonks::dayhistory::Reader reader;
    stonks::dayhistory::StartSearch search;
    std::string shown;
    std::uint64_t clearAt=0;
    bool ready=false,failed=false;
    bool Active()const{return next!=0;}
    void Status(std::string text){
        if(shown==text)return;
        engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_replay_status"),RValue(text.c_str())});
        shown=std::move(text);
    }
    void Reset(){
        Status({});
        *this={};
    }
    void Finish(){
        const auto skipped=unavailable;
        Reset();
        if(skipped){
            Status(std::to_string(skipped)+(skipped==1?" day unavailable":" days unavailable"));
            clearAt=GetTickCount64()+10000;
        }
    }
    void Fail(const char* stage){
        if(!failed)Log(std::string("rejoin_days failed stage=")+stage);
        failed=true;
        Status("Sync failed - reload");
    }
} rejoinDays;
// Friends-only native-day integration experiment. One native character per
// process; the transport still authenticates the owner and carries DATA only.
// The existing public snapshot is partial, so this does not grant release,
// complete-world, checkpoint/rejoin or economic-parity readiness.
struct NativeClientDay {
    bool enabled=false,active=false,faulted=false,attempted=false,returned=false;
    CInstance* observedControl=nullptr;CCode* observedStep=nullptr;
    std::int64_t controller=-1;unsigned steps=0,settlements=0,completed=0;
    double targetDate=0;std::string diagnostic;
};
NativeClientDay nativeClientDay;
std::unique_ptr<stonks::clientcharacter::NativeMultiplayerLoadGuard> nativeMultiplayerLoadGuard;
bool multiplayerLoadGuardAttempted=false,multiplayerLoadGuardReady=false;
std::optional<stonks::clientcharacter::NativeLoadSelection> nativeTitleLoadSelection;
std::uint64_t nativeTitleLoadSequence=0;
std::unique_ptr<stonks::mpprofile::NativeMultiplayerProfile> multiplayerProfile;
std::optional<stonks::clientworld::Context> nativeWorldBinding;
std::int64_t nativeWorldController=-1;
std::uint64_t nativeWorldSequence=0,nativeWorldNextPublish=0;
bool nativeWorldHandlersReady=false,nativeWorldHandlerFailureReported=false;
std::unique_ptr<stonks::hostday::NativeHostDayCapture> nativeHostDayCapture;
std::unique_ptr<stonks::companyday::NativeCompanyDayInputs> nativeCompanyDayInputs;
std::unique_ptr<stonks::hostdayjournal::NativeHostDayJournal> nativeHostDayJournal;
std::optional<stonks::hostdayjournal::Origin> nativeHostDayJournalOrigin;
std::uint64_t nativeHostDayJournalQueued=0,nativeHostDayJournalStored=0;
bool nativeHostDayJournalFailed=false;
bool nativeHostDayCaptureEnabled=false,nativeHostDayCaptureBound=false;
std::string hostDayCaptureDiagnostic;
struct HostCaptureStep {
    CInstance* self=nullptr;CInstance* other=nullptr;CCode* code=nullptr;
    std::uint64_t normalSettlements=0;bool armed=false;
};
HostCaptureStep* activeHostCaptureStep=nullptr;
bool guestWorldReported=false;
std::string guestWorldDiagnostic;
std::int64_t LocalControllerId(CInstance* self){
    RValue id;if(!self||!AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,id)))return -1;
    const auto n=id.ToInt64();return n>=0&&n<=INT32_MAX?n:-1;
}
bool SuppressGuestIndependentDay(CInstance* self){
    const auto id=LocalControllerId(self);if(id<0)return false;
    // Only an engine-thread lease created from an authenticated next-day frame
    // may admit its actual native Step's one daily child. Ordinary client
    // clocks and out-of-lease daily events remain suppressed.
    if(nativeClientDay.active&&!nativeClientDay.faulted&&GetCurrentThreadId()==engineThread
        &&self==nativeClientDay.observedControl&&id==nativeClientDay.controller&&nativeClientDay.steps==1)return false;
    // Restored ownership is a fence, including while onlyload is crossing0.
    // The exact original reconstruction child is admitted separately FIRST;
    // an extra/out-of-lease child must not escape through a live counter test.
    if(nativeClientRejoin&&nativeClientRejoin->OwnsRestoredController(id))return true;
    if(nativeClientWorld&&nativeClientWorld->SuppressIndependentSettlement(id))return true;
    // A completed native guest may become ready one outer tick before its
    // first shared frame is applied. Freeze that gap too. Native creation and
    // original load reconstruction have no completed LocalCharacter yet.
    if(!nativeSession||nativeSession->Hosting())return false;
    const auto local=CurrentLocalCharacter();return local&&local->controller==id;
}
bool saveEvidenceAttachAttempted=false;
bool saveEvidenceLifetime=false; // set only during cold preinit, before game entry
std::optional<stonks::saveevidence::Stage> lastSaveEvidenceStage;
std::uint32_t lastSaveEvidenceMask=UINT32_MAX;
std::uint32_t lastWorldEvidenceMask=UINT32_MAX;
fs::path nativeEvidenceProfileRoot;
bool generationManifestEnabled=false,generationManifestAttempted=false;
bool nativeSnapshotEnabled=false;
std::optional<stonks::creation::Key> hostOpeningWorld;
std::unique_ptr<stonks::clockrate::NativeClockRate> worldClockRate;
std::unique_ptr<stonks::soak::CalendarSoak> timelineSoak;
fs::path timelineSoakPath;
unsigned timelineTestMultiplier=1;
bool retentionSoakEnabled=false,retentionSoakRestored=false,retentionSoakRunning=false;
std::uint64_t retentionSoakStarted=0;
std::optional<bool> rolloverPublished;
std::uint64_t rolloverFailuresReported=0;
std::array<unsigned char,16> freshSession{};
bool freshArmAttempted = false;
bool freshPersistenceAttempted = false;
bool nativeClockOwned = false;
bool legacyWorldPreview = false;
uint64_t worldSteps = 0;
uint64_t settlementEvents = 0;
std::string lastWorldDate;
int64_t activeBarId = -1;
double barEntryDay = 0;
stonks::timing::Profiler transitionTiming;
std::unique_ptr<stonks::timing::NativeDailyStages> dailyStages;
std::unique_ptr<stonks::timing::NativeDimPolicy> nativeDimPolicy;
std::unique_ptr<stonks::titlemenu::NativeTitleMenu> nativeTitleMenu;
std::unique_ptr<stonks::titlemenu::HostCreationBinding> nativeHostCreation;
std::unique_ptr<stonks::toolbar::NativeToolbarCommand> nativeToolbarCommand;
std::unique_ptr<stonks::topbar::NativeTopbar> nativeTopbar;
bool topbarUiReady = false;
std::string uiRoomName;

void Log(const std::string& message) {
    DbgPrint("[STONKS MP] %s", message.c_str());
    std::ofstream(gameDirectory / nativeLogName, std::ios::app)
        << GetTickCount64() << " " << message << '\n';
}

bool BindNativeAfterLoadObserver(){
    if(nativeAfterLoadObserverAttempted)return nativeAfterLoadObserverReady;
    nativeAfterLoadObserverAttempted=true;
    nativeAfterLoadObserverReady=hostOpening&&hostOpening->BindAfterSaveLoadObserver(engineThread,
        [](CInstance* actualSelf,std::uint64_t exactReturnRva){
            RValue id;if(!engine||!actualSelf||!AurieSuccess(engine->GetBuiltin("id",actualSelf,NULL_INDEX,id)))return;
            if(id.m_Kind!=VALUE_REF&&id.m_Kind!=VALUE_REAL&&id.m_Kind!=VALUE_INT32&&id.m_Kind!=VALUE_INT64)return;
            const auto actual=id.ToInt64();if(actual<0||actual>INT32_MAX)return;
            if(nativeHostLoad&&nativeHostLoad->Loading()){
                auto* owner=nativeHostLoad.get();owner->AfterSaveLoad(actual);
                if(owner->Loading()){
                    if(nativeHostLoadAsyncOwner==owner)++nativeHostLoadAsyncImmediate;
                    if(nativeHostLoadgameOwner==owner)++nativeHostLoadgameImmediate;
                }
                Log("native_host_load immediate_after_save_load observed="+std::to_string(owner->Loading())+" emitter_rva="+std::to_string(exactReturnRva));
                return;
            }
            if(!nativeClientRejoin||!nativeClientRejoin->OwnsLoadContinuation()
                ||nativeClientRejoin->CurrentPhase()!=stonks::clientrejoin::Phase::Loading)return;
            auto* owner=nativeClientRejoin.get();owner->ObserveAfterSaveLoad(actual);
            if(owner->CurrentPhase()==stonks::clientrejoin::Phase::Loading){
                if(nativeRejoinAsyncOwner==owner)++nativeRejoinAsyncImmediate;
                if(nativeRejoinLoadgameOwner==owner)++nativeRejoinLoadgameImmediate;
            }
            Log("native_client_rejoin immediate_native_after_save_load observed="
                +std::to_string(owner->CurrentPhase()!=stonks::clientrejoin::Phase::Failed)
                +" emitter_rva="+std::to_string(exactReturnRva)+" native_save_correspondence=0");
        },[]()->CInstance*{
            if(nativeHostLoadAsyncOwner&&nativeHostLoad.get()==nativeHostLoadAsyncOwner)return nativeHostLoadAsyncCursor;
            return nativeRejoinAsyncOwner&&nativeClientRejoin.get()==nativeRejoinAsyncOwner?nativeRejoinAsyncCursor:nullptr;
        });
    Log(std::string("native_after_save_load observer_ready=")+(nativeAfterLoadObserverReady?"1":"0"));
    return nativeAfterLoadObserverReady;
}

std::optional<stonks::hostorigin::SavedHost> CurrentSavedNativeHost() {
    if(!nativeGameplay||!nativeSession||!nativeSession->Hosting()||!engineThread||GetCurrentThreadId()!=engineThread)return {};
    const auto saved=nativeGameplay->SavedHostOpening();const auto host=nativeSession->GetHostBootstrap();
    if(!saved||!host)return {};
    const auto control=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
    if(engine->CallBuiltin("instance_number",{control}).ToDouble()!=1)return {};
    const auto instance=engine->CallBuiltin("instance_find",{control,RValue(0)});
    const auto id=engine->CallBuiltin("variable_instance_get",{instance,RValue("id")});
    if(id.ToInt64()!=saved->resumedController.value_or(saved->opening.opening.provenance.controllerId))return {};
    const auto slot=engine->CallBuiltin("variable_global_get",{RValue("current_save_slot")});
    if(slot.m_Kind!=VALUE_STRING)return {};
    return stonks::hostorigin::SavedHost{saved->creation,saved->opening,host->session,host->hostIdentity,
        id.ToInt64(),slot.ToString(),stonks::gameplay::NativeConfigurationRevision,saved->resumedController.has_value()};
}

std::optional<stonks::actorcontext::calendar::Context> CurrentNativeCalendarContext(){
    if(!nativeHostCreation||!nativeSession||!nativeSession->Hosting()||GetCurrentThreadId()!=engineThread)return {};
    auto pending=nativeHostCreation->PendingHostCharacter();
    if(!pending)pending=nativeHostCreation->PendingHostConstruction();
    if(!pending&&nativeHostLoad)pending=nativeHostLoad->Ticket();
    if(!pending)return {};
    const auto& slot=pending->context.slotKey;
    if(!slot.starts_with("saveslot_"))return {};
    unsigned index=0;const auto parsed=std::from_chars(slot.data()+9,slot.data()+slot.size(),index);
    if(parsed.ec!=std::errc{}||parsed.ptr!=slot.data()+slot.size()||index>=16||slot!="saveslot_"+std::to_string(index))return {};
    return stonks::actorcontext::calendar::Context{pending->worldId,pending->context.session,pending->context.host,pending->context.requestId,index};
}

void ReportNativeCalendar(CInstance* actualController)noexcept{try{
    if(!nativeCalendarObserver||!nativeCalendarInstalled||!actualController)return;
    const auto summary=nativeCalendarObserver->Inspect();
    if(summary.observationAvailable&&summary.completed==nativeCalendarLoggedSequence)return;
    RValue id;if(!AurieSuccess(engine->GetBuiltin("id",actualController,NULL_INDEX,id)))return;
    const auto observed=nativeCalendarObserver->Read(id.ToInt64());
    if(!observed){
        const auto stats=nativeCalendarObserver->Inspect();
        const std::string diagnostic=std::string(stats.stage)+" checks="+std::to_string(stats.checkCalls)
            +" holiday="+std::to_string(stats.holidayCalls)+" storm="+std::to_string(stats.stormCalls)+" rejected="+std::to_string(stats.rejected);
        if(diagnostic!=nativeCalendarDiagnostic){nativeCalendarDiagnostic=diagnostic;Log("calendar_observer pending="+diagnostic);}
        return;
    }
    if(observed->sequence==nativeCalendarLoggedSequence)return;
    if(!engine->CallBuiltin("variable_instance_exists",{id,RValue("holyday")}).ToBoolean())return;
    const auto personal=engine->CallBuiltin("variable_instance_get",{id,RValue("holyday")});
    const auto stats=nativeCalendarObserver->Inspect();
    Log("calendar_observer sequence="+std::to_string(observed->sequence)+" generation="+std::to_string(observed->creationGeneration)
        +" native_date_kind="+std::to_string(observed->date.kind)+" native_date_bits="+std::to_string(observed->date.bits)
        +" calendar_holiday="+std::to_string(observed->calendarHoliday)+" storm="+std::to_string(observed->storm)
        +" canonical_closed="+std::to_string(observed->canonicalClosed)+" host_personal_closed="+std::to_string(personal.ToDouble())
        +" check_calls="+std::to_string(stats.checkCalls)+" holiday_calls="+std::to_string(stats.holidayCalls)+" storm_calls="+std::to_string(stats.stormCalls)
        +" original_replay=0 whole_actor_ready=0");
    nativeCalendarLoggedSequence=observed->sequence;
}catch(...){} }

// Explicit local validation of the production owned-container primitive.
// All operations run in one engine-thread tick, outside native originals.
// The callback receives only newly created handles; source handles are kept
// separately as opaque witnesses, never used as mutation/destroy arguments.
void ProbeNativePrivateResources() noexcept {
    namespace owned=stonks::actorcontext::privateresources;
    if(!nativePrivateResources||nativePrivateResourcesAttempted||!nativeContextResources)return;
    nativePrivateResourcesAttempted=true;
    bool initial=false,mutated=false,observed=false,sourceData=false,sourceHandles=false,closeAttempted=false;
    const char* stage="saved_opening";
    const char* componentStage="not_attempted";
    owned::Code componentCode=owned::Code::Disabled;
    owned::Result closed;
    try {
        const auto saved=nativeGameplay->SavedHostOpening();
        if(!saved||!nativePrivateResources->BindEngineThread(engineThread))throw 1;
        const auto binding=nativeHostOrigin->CurrentBinding();
        if(!binding)throw 1;
        constexpr const char* names[]{"houses","cars","player_inventory"};
        const auto handles=[&]{std::array<RValue,3> result;
            for(unsigned i=0;i<result.size();++i)
                result[i]=engine->CallBuiltin("variable_global_get",{RValue(names[i])});
            return result;};
        const auto sameHandle=[](const RValue& a,const RValue& b){
            return a.m_Kind==b.m_Kind&&a.m_Flags==b.m_Flags&&!std::memcmp(&a,&b,8);};
        stage="source_before";
        const auto beforeHandles=handles();
        const auto before=nativeContextResources->Capture();
        if(!before.stable||!before.roots[0].containerValid||!before.roots[8].containerValid
            ||!before.roots[9].containerValid||!before.roots[11].initialAllocationExpired)throw 1;
        stage="owned_create";
        const auto created=nativePrivateResources->Create(saved->opening);
        componentCode=created.code;componentStage=created.stage;
        initial=created.code==owned::Code::Created&&created.initialDataMatched;
        if(!initial||created.activeRoots!=3||created.roots[3].owned)throw 1;
        for(unsigned i=0;i<created.activeRoots;++i){const auto& root=created.roots[i];
            if(!root.owned||!root.currentTypedDataVerified||root.entries>=stonks::hostopening::MaxContainerItems)throw 1;}
        stage="owned_mutation";
        constexpr const char* marker="__stonks_mp_owned_resource_probe__";
        const auto visit=nativePrivateResources->VisitCreated(owned::Access::MutateOwned,[&](const owned::Handles& fresh){
            if(fresh.artCollection)throw 1;
            if(engine->CallBuiltin("ds_map_exists",{fresh.playerInventory,RValue(marker)}).ToBoolean())throw 1;
            engine->CallBuiltin("ds_list_add",{fresh.houses,RValue(marker)});
            engine->CallBuiltin("ds_map_add",{fresh.playerInventory,RValue(marker),RValue(42.0)});
        });
        componentCode=visit.code;componentStage=visit.stage;
        if(visit.code!=owned::Code::Visited)throw 1;
        const auto current=nativePrivateResources->Inspect();
        componentCode=current.code;componentStage=current.stage;
        if(current.code!=owned::Code::Verified||current.activeRoots!=3||current.roots[3].owned)throw 1;
        for(unsigned i=0;i<current.activeRoots;++i)if(!current.roots[i].owned||!current.roots[i].currentTypedDataVerified)throw 1;
        mutated=current.roots[0].entries==created.roots[0].entries+1
            &&current.roots[1].entries==created.roots[1].entries
            &&current.roots[2].entries==created.roots[2].entries+1;
        if(!mutated)throw 1;
        stage="owned_readback";
        const auto readback=nativePrivateResources->VisitCreated(owned::Access::ObserveOnly,[&](const owned::Handles& fresh){
            const auto last=engine->CallBuiltin("ds_list_find_value",{fresh.houses,RValue(static_cast<double>(created.roots[0].entries))});
            const auto count=engine->CallBuiltin("ds_map_find_value",{fresh.playerInventory,RValue(marker)});
            if(last.m_Kind!=VALUE_STRING||last.ToString()!=marker||count.m_Kind!=VALUE_REAL||count.m_Real!=42.0)throw 1;
            observed=true;
        });
        componentCode=readback.code;componentStage=readback.stage;
        if(readback.code!=owned::Code::Visited||!observed)throw 1;
        stage="owned_close";
        closeAttempted=true;
        closed=nativePrivateResources->Close();
        if(closed.code!=owned::Code::Closed||!closed.allCreatedResourcesClosed||!nativePrivateResources->CanShutdown())throw 1;
        stage="source_after";
        const auto afterHandles=handles();
        sourceHandles=true;
        for(unsigned i=0;i<beforeHandles.size();++i)
            sourceHandles=sourceHandles&&sameHandle(beforeHandles[i],afterHandles[i]);
        const auto after=nativeContextResources->Capture();
        sourceData=after.stable&&before.fingerprint==after.fingerprint&&before.totals==after.totals;
        if(!sourceHandles||!sourceData||nativeHostOrigin->CurrentBinding()!=binding)throw 1;
        stage="complete";
    }catch(...) {
        // Close knows which handles it actually created and never retries an
        // ambiguous native destroy. CanShutdown retains the unload fence.
        if(!closeAttempted)closed=nativePrivateResources->Close();
    }
    Log(std::string("private_resources stage=")+stage+" component_code="+owned::Name(componentCode)
        +" component_stage="+componentStage+" close_code="+owned::Name(closed.code)
        +" initial_data_matched="+std::to_string(initial)+" mutated_owned="+std::to_string(mutated)
        +" observed_owned="+std::to_string(observed)+" source_data_unchanged="+std::to_string(sourceData)
        +" source_handles_unchanged="+std::to_string(sourceHandles)
        +" all_created_closed="+std::to_string(closed.allCreatedResourcesClosed)
        +" cleanup_uncertain="+std::to_string(closed.cleanupUncertain)
        +" whole_actor_ready=0 world_continuation=0");
}

// Deliberate owned-DATA test only: no original script, live field or resource
// mutation is permitted. Direct scalar/leaf writes preserve existing backing.
bool MutateDayContextNumber(RValue& value) noexcept {
    if(value.m_Kind==VALUE_REAL){if(!std::isfinite(value.m_Real))return false;value.m_Real=value.m_Real==0?1.0:0.0;return true;}
    if(value.m_Kind==VALUE_INT32){value.m_i32^=1;return true;}
    if(value.m_Kind==VALUE_INT64){value.m_i64^=1;return true;}
    return false;
}
bool CaptureNativeDayResources(CInstance* actual,const stonks::actorcontext::daycontext::Data& cells,unsigned phase) noexcept {
    namespace snapshot=stonks::actorcontext::resources;
    namespace owned=stonks::actorcontext::privateresources;
    if(!nativeDayCurrentSnapshot||!nativeDayCurrentResources)return false;
    const char* stage="bind_current_resource_threads";
    snapshot::Result source;owned::Result created,current,closed;
    bool closeAttempted=false,scopeEntered=false,observed=false,mutated=false,aliasViews=false,finished=false;
    stonks::hostopening::Digest sourceFingerprint{};
    try {
        if(!nativeDayCurrentSnapshot->CanShutdown()||!nativeDayCurrentResources->CanShutdown()
            ||!nativeDayCurrentSnapshot->BindEngineThread(engineThread)||!nativeDayCurrentResources->BindEngineThread(engineThread))throw 1;
        stage="scoped_current_resource_snapshot";
        source=nativeDayCurrentSnapshot->WithCurrent(actual,cells.source,[&](const snapshot::CurrentView& view){
            scopeEntered=true;
            // Close on EVERY exit while the real current-view token is live.
            // Close itself never retries an ambiguous destroy/reused DS ID.
            struct CloseOwned {owned::NativePrivateResourceSet& set;owned::Result& result;bool& attempted;
                ~CloseOwned(){if(!attempted){attempted=true;result=set.Close();}}
            }cleanup{*nativeDayCurrentResources,closed,closeAttempted};
            stage="current_resource_schema";
            const auto& data=view.Data();
            if(!view.Current(actual)||!data.stable||!data.knownRootsComplete||data.source!=cells.source||data.currentDate!=cells.currentDate
                ||data.jointCellAliasesProved||data.resourceOwnershipComplete||data.wholeDayAdmission||data.worldContinuation)throw 1;
            for(const auto& root:data.roots)if(!root.node||*root.node>=data.nodes.size()
                ||data.nodes[*root.node].sourceEntries>=stonks::hostopening::MaxContainerItems-1)throw 1;
            sourceFingerprint=data.fingerprint;
            stage="current_owned_create";
            created=nativeDayCurrentResources->CreateCurrent(view,actual);
            if(created.code!=owned::Code::Created||!created.initialDataMatched||created.activeRoots!=snapshot::CurrentRootCount)throw 1;
            current=nativeDayCurrentResources->Inspect();
            if(current.code!=owned::Code::Verified||current.activeRoots!=created.activeRoots)throw 1;
            for(const auto& root:current.roots)if(!root.owned||!root.currentTypedDataVerified||root.entries+1>=stonks::hostopening::MaxContainerItems)throw 1;
            stage="current_owned_observe";
            const auto initial=nativeDayCurrentResources->VisitCreated(owned::Access::ObserveOnly,[&](const owned::Handles& fresh){
                if(!fresh.artCollection)throw 1;
                const auto houseCount=engine->CallBuiltin("ds_list_size",{fresh.houses});
                const auto carCount=engine->CallBuiltin("ds_list_size",{fresh.cars});
                const auto itemCount=engine->CallBuiltin("ds_map_size",{fresh.playerInventory});
                const auto artCount=engine->CallBuiltin("ds_list_size",{*fresh.artCollection});
                const auto equal=[](const RValue& n,std::uint64_t expected){return (n.m_Kind==VALUE_REAL||n.m_Kind==VALUE_INT32||n.m_Kind==VALUE_INT64)
                    &&std::isfinite(n.ToDouble())&&n.ToDouble()==static_cast<double>(expected);};
                if(!equal(houseCount,created.roots[0].entries)||!equal(carCount,created.roots[1].entries)
                    ||!equal(itemCount,created.roots[2].entries)||!equal(artCount,created.roots[3].entries))throw 1;
                observed=true;
            });
            if(initial.code!=owned::Code::Visited||!observed)throw 1;
            stage="current_owned_mutation";
            const char marker[]="__stonks_mp_owned_current_resource_probe__";
            const auto visit=nativeDayCurrentResources->VisitCreated(owned::Access::MutateOwned,[&](const owned::Handles& fresh){
                if(!fresh.artCollection||engine->CallBuiltin("ds_map_exists",{fresh.playerInventory,RValue(marker)}).ToBoolean())throw 1;
                // List aliases retain one created physical backing. Append once
                // per distinct list; both logical views must observe the change.
                // The scoped graph provides alias identity; do not decode IDs.
                const std::array<const RValue*,3> lists{{&fresh.houses,&fresh.cars,fresh.artCollection}};
                constexpr std::array<unsigned,3> roots{{0,1,3}};
                for(unsigned i=0;i<lists.size();++i){
                    bool alias=false;
                    for(unsigned j=0;j<i;++j)alias|=data.roots[roots[i]].node==data.roots[roots[j]].node;
                    if(!alias)engine->CallBuiltin("ds_list_add",{*lists[i],RValue(marker)});
                }
                engine->CallBuiltin("ds_map_add",{fresh.playerInventory,RValue(marker),RValue(42.0)});
            });
            if(visit.code!=owned::Code::Visited)throw 1;
            current=nativeDayCurrentResources->Inspect();
            if(current.code!=owned::Code::Verified||current.activeRoots!=created.activeRoots)throw 1;
            for(unsigned i=0;i<current.roots.size();++i)if(!current.roots[i].owned||!current.roots[i].currentTypedDataVerified
                ||current.roots[i].entries!=created.roots[i].entries+1)throw 1;
            mutated=true;
            stage="current_owned_readback";
            const auto readback=nativeDayCurrentResources->VisitCreated(owned::Access::ObserveOnly,[&](const owned::Handles& fresh){
                if(!fresh.artCollection)throw 1;
                const auto house=engine->CallBuiltin("ds_list_find_value",{fresh.houses,RValue(static_cast<double>(created.roots[0].entries))});
                const auto car=engine->CallBuiltin("ds_list_find_value",{fresh.cars,RValue(static_cast<double>(created.roots[1].entries))});
                const auto count=engine->CallBuiltin("ds_map_find_value",{fresh.playerInventory,RValue(marker)});
                const auto art=engine->CallBuiltin("ds_list_find_value",{*fresh.artCollection,RValue(static_cast<double>(created.roots[3].entries))});
                if(house.m_Kind!=VALUE_STRING||house.ToString()!=marker||car.m_Kind!=VALUE_STRING||car.ToString()!=marker
                    ||count.m_Kind!=VALUE_REAL||count.m_Real!=42.0||art.m_Kind!=VALUE_STRING||art.ToString()!=marker)throw 1;
                aliasViews=true;
            });
            if(readback.code!=owned::Code::Visited||!aliasViews||!view.Current(actual))throw 1;
            stage="current_owned_close_inside_view";
            closeAttempted=true;closed=nativeDayCurrentResources->Close();
            if(closed.code!=owned::Code::Closed||!closed.allCreatedResourcesClosed||!nativeDayCurrentResources->CanShutdown())throw 1;
            finished=true;
        });
        const auto detached=nativeDayCurrentSnapshot->ExportCurrent();
        if(!source.stable||source.code!=snapshot::Code::Partial||!finished||!detached||detached->source!=cells.source
            ||detached->currentDate!=cells.currentDate||detached->fingerprint!=sourceFingerprint
            ||detached->jointCellAliasesProved||detached->resourceOwnershipComplete||detached->wholeDayAdmission||detached->worldContinuation
            ||!nativeDayCurrentSnapshot->CanShutdown()||!nativeDayCurrentResources->CanShutdown())throw 1;
        stage="complete";
    }catch(...){/* Native ownership reducers retain any uncertain cleanup fence. */}
    const auto fingerprint=[](const auto& digest){std::ostringstream out;for(const auto byte:digest)out<<std::hex<<std::setfill('0')<<std::setw(2)<<static_cast<unsigned>(byte);return out.str();};
    try{Log(std::string("day_context_resources stage=")+stage+" phase="+(phase?"after_durable_loss":"before_loss")
        +" source_code="+snapshot::Name(source.code)+" source_stage="+source.stage+" scope_entered="+std::to_string(scopeEntered)
        +" create_code="+owned::Name(created.code)+" create_stage="+created.stage+" inspect_code="+owned::Name(current.code)
        +" close_code="+owned::Name(closed.code)+" initial_data_matched="+std::to_string(created.initialDataMatched)
        +" observed_owned="+std::to_string(observed)+" mutated_owned="+std::to_string(mutated)+" alias_views_verified="+std::to_string(aliasViews)
        +" source_unchanged="+std::to_string(source.stable)+" source_fingerprint="+fingerprint(sourceFingerprint)
        +" houses_entries="+std::to_string(current.roots[0].entries)+" cars_entries="+std::to_string(current.roots[1].entries)
        +" inventory_entries="+std::to_string(current.roots[2].entries)+" houses_fingerprint="+fingerprint(current.roots[0].fingerprint)
        +" cars_fingerprint="+fingerprint(current.roots[1].fingerprint)+" inventory_fingerprint="+fingerprint(current.roots[2].fingerprint)
        +" active_roots="+std::to_string(current.activeRoots)+" art_entries="+std::to_string(current.roots[3].entries)
        +" art_fingerprint="+fingerprint(current.roots[3].fingerprint)
        +" all_created_closed="+std::to_string(closed.allCreatedResourcesClosed)+" cleanup_uncertain="+std::to_string(closed.cleanupUncertain)
        +" resources_can_shutdown="+std::to_string(nativeDayCurrentResources->CanShutdown())
        +" joint_cell_resource_aliases=0 original_calls=0 whole_day_admission=0 whole_actor_ready=0 world_continuation=0");}catch(...){return false;}
    return std::strcmp(stage,"complete")==0;
}
void InspectNativeFinancialRows(CInstance* actual) noexcept {
    if(!nativeFinancialRowsEnabled||!actual||!nativeDayCurrentSnapshot||!nativeHostOrigin)return;
    const auto now=GetTickCount64();
    if(now<nativeFinancialRowsNextPoll)return;
    nativeFinancialRowsNextPoll=now+500;
    try{
        std::uint64_t request=0;
        if(nativeFinancialRowsBaselineAttempted){
            const auto path=gameDirectory/"native-financial-rows.request";
            std::error_code error;
            if(!fs::is_regular_file(path,error)||error||fs::file_size(path,error)>32||error)return;
            std::ifstream input(path,std::ios::binary);char extra=0;
            if(!(input>>request)||(input>>extra)||request<=nativeFinancialRowsRequest||request>16)return;
        }
        const auto saved=CurrentSavedNativeHost();
        const auto binding=nativeHostOrigin->CurrentBinding();
        if(!saved||!binding)return;
        const auto facts=stonks::hostorigin::detail::FromSaved(*saved);
        if(!facts||facts->initial!=*binding)return;
        const stonks::actorcontext::actorcells::Source source{*binding,facts->source};
        nativeFinancialRowsBaselineAttempted=true;nativeFinancialRowsRequest=request;
        if(!nativeDayCurrentSnapshot->BindEngineThread(engineThread))throw 1;
        const auto result=nativeDayCurrentSnapshot->InspectFinancialRows(actual,source);
        if(result.ownershipComplete||result.clonePermission||result.wholeActorReady||result.worldContinuation||result.savePermission)throw 1;
        std::ostringstream json;json<<std::boolalpha;
        json<<"{\"schema\":1,\"request\":"<<request<<",\"code\":"<<static_cast<unsigned>(result.code)
            <<",\"stable\":"<<result.stable<<",\"completeMetadata\":"<<result.completeMetadata
            <<",\"ownershipComplete\":false,\"clonePermission\":false,\"wholeActorReady\":false,\"worldContinuation\":false,\"savePermission\":false,\"roots\":[";
        for(unsigned i=0;i<result.roots.size();++i){const auto& root=result.roots[i];if(i)json<<',';
            json<<"{\"index\":"<<root.index<<",\"present\":"<<root.present<<",\"nativeKind\":"<<root.nativeKind<<",\"entries\":"<<root.entries<<",\"rows\":[";
            for(unsigned j=0;j<root.rows.size();++j){if(j)json<<',';json<<root.rows[j];}json<<"]}";
        }
        json<<"],\"shapeFingerprint\":\"";
        for(const auto byte:result.shapeFingerprint)json<<std::hex<<std::setw(2)<<std::setfill('0')<<static_cast<unsigned>(byte);
        json<<std::dec<<"\",\"nodes\":[";
        for(unsigned i=0;i<result.nodes.size();++i){const auto& node=result.nodes[i];if(i)json<<',';
            json<<"{\"ordinal\":"<<node.ordinal<<",\"nativeKind\":"<<node.nativeKind<<",\"extent\":"<<node.extent<<",\"finiteKnown\":"<<node.finiteKnown<<",\"finite\":"<<node.finite
                <<",\"methodKnown\":"<<node.methodKnown<<",\"isMethod\":"<<node.isMethod<<",\"structKnown\":"<<node.structKnown<<",\"isStruct\":"<<node.isStruct
                <<",\"objectSubtype\":"<<node.objectSubtype<<",\"rawSlots\":"<<node.rawSlots<<",\"cloneEligible\":"<<node.cloneEligible<<",\"excludedUnset\":"<<node.excludedUnset
                <<",\"visibleNames\":"<<node.visibleNames<<",\"visibleComplete\":"<<node.visibleComplete<<",\"expectedOwnSet\":"<<node.expectedOwnSet
                <<",\"link28Present\":"<<node.link28Present<<",\"ordinaryRow\":"<<node.ordinaryRow<<",\"sharedStatic\":"<<node.sharedStatic
                <<",\"prototypePathProven\":"<<node.prototypePathProven<<",\"staticStatus\":"<<static_cast<unsigned>(node.staticStatus)<<",\"staticNode\":";
            if(node.staticNode)json<<*node.staticNode;else json<<"null";
            json<<",\"items\":[";for(unsigned j=0;j<node.items.size();++j){if(j)json<<',';json<<node.items[j];}
            json<<"],\"fields\":[";for(unsigned j=0;j<node.fields.size();++j){const auto& field=node.fields[j];if(j)json<<',';
                json<<"{\"knownMember\":"<<field.knownMember<<",\"nameBytes\":"<<field.nameBytes<<",\"node\":"<<field.node<<'}';}json<<"]}";
        }
        json<<"],\"issues\":[";
        for(unsigned i=0;i<result.unresolved.size();++i){const auto& issue=result.unresolved[i];if(i)json<<',';
            json<<"{\"root\":"<<issue.root<<",\"row\":"<<issue.row<<",\"node\":"<<issue.node<<",\"problem\":"<<static_cast<unsigned>(issue.problem)<<",\"nativeKind\":"<<issue.nativeKind<<'}';}
        json<<"]}\n";
        const auto payload=json.str();if(payload.size()>4*1024*1024)throw 1;
        const auto outputPath=gameDirectory/("native-financial-rows-"+std::to_string(request)+"-results.json");
        std::ofstream output(outputPath,std::ios::binary|std::ios::trunc);output.write(payload.data(),static_cast<std::streamsize>(payload.size()));
        output.close();if(!output)throw 1;
        Log(std::string("financial_rows request=")+std::to_string(request)+" code="+stonks::actorcontext::resources::Name(result.code)+" stage="+result.stage
            +" stable="+std::to_string(result.stable)+" complete_metadata="+std::to_string(result.completeMetadata)
            +" loans="+std::to_string(result.roots[0].entries)+" bonds="+std::to_string(result.roots[1].entries)+" nodes="+std::to_string(result.nodes.size())
            +" issues="+std::to_string(result.unresolved.size())+" report_saved=1 clone_permission=0 whole_actor_ready=0 world_continuation=0");
    }catch(...){try{Log("financial_rows report_failed=1 clone_permission=0 whole_actor_ready=0 world_continuation=0");}catch(...){}}
}
void CaptureNativeDayContext(CInstance* observedController) noexcept {
    namespace day=stonks::actorcontext::daycontext;
    if(!observedController||!nativeDayContextFrame||!nativeHostOrigin||!nativeHostRetirement)return;
    const auto binding=nativeHostOrigin->CurrentBinding();
    const auto retired=nativeHostRetirement->Inspect();
    if(!binding||!retired.bound||!retired.initialLookupComplete||!retired.storageHealthy)return;
    // Loss is not permission to mutate the actor. It is solely the second
    // factual capture boundary, after the native loss has become durable.
    if(retired.lostIncarnationFenced&&!retired.durableRetirement)return;
    const unsigned phase=retired.durableRetirement?1u:0u;
    if(nativeDayContextFrameAttempted[phase])return;
    nativeDayContextFrameAttempted[phase]=true;
    const char* stage="bind_engine_thread";
    unsigned scalarWrites=0,arrayLeafWrites=0,originals=0;
    try {
        if(!nativeDayContextFrame->BindEngineThread(engineThread))throw 1;
        stage="capture_current_private_data";
        const auto captured=nativeDayContextFrame->Capture(observedController);
        if(captured.code!=day::Code::CapturedPartial||!captured.cellsLive||!captured.sourceUnchanged||!captured.ownedAliasGraphVerified){
            Log(std::string("day_context capture_code=")+day::Name(captured.code)+" stage="+captured.stage+" root="+std::to_string(captured.root));throw 1;
        }
        const auto before=nativeDayContextFrame->Export();
        if(!before||before->source.binding!=*binding||!before->partial||before->wholeDayAdmission||before->wholeActorReady||before->worldContinuation)throw 1;
        if(nativeDayContextFamilyEnabled){
            stage="enrolled_average_read";
            if(!nativeFieldContext||!nativeFieldContextInstalled)throw 1;
            RValue output;
            const auto read=nativeDayContextFrame->InvokeAverageRead(*nativeFieldContext,observedController,output);
            originals=read.invocation.originalCalls;
            const bool completed=read.frame.code==day::Code::Visited&&read.frame.sourceUnchanged
                &&read.frame.ownedAliasGraphVerified&&read.invocation.code==stonks::actorcontext::fieldcontext::Code::Completed
                &&originals==1&&read.invocation.scopeClosed&&read.invocation.realFieldsUnchanged
                &&read.invocation.currentBindingUnchanged&&output.m_Kind==VALUE_REAL&&std::isfinite(output.m_Real);
            Log(std::string("day_context_family family=AverageRead phase=")+(phase?"after_durable_loss":"before_loss")
                +" completed="+std::to_string(completed)+" frame_code="+day::Name(read.frame.code)+" frame_stage="+read.frame.stage
                +" native_code="+stonks::actorcontext::fieldcontext::Name(read.invocation.code)+" native_stage="+read.invocation.stage
                +" original_calls="+std::to_string(originals)+" find_calls="+std::to_string(read.invocation.findCalls)
                +" source_unchanged="+std::to_string(read.frame.sourceUnchanged)+" whole_owned_graph_unchanged="+std::to_string(read.frame.code==day::Code::Visited)
                +" actual_native_inputs=1 marker_inputs=0 whole_day_admission=0 whole_actor_ready=0 world_continuation=0");
            if(!completed)throw 1;
        }
        stage="visit_owned_data_only";
        const auto visited=nativeDayContextFrame->VisitCells(observedController,[&](const auto cells){
            for(const auto& cell:cells){if(cell.ownedCell&&MutateDayContextNumber(*cell.ownedCell)){scalarWrites=1;break;}}
            // GetArrayEntry returns a leaf in an already created owned backing.
            // Never assign an array, allocate one or presume a new COW backing.
            for(const auto& cell:cells){
                if(arrayLeafWrites)break;
                if(!cell.ownedCell||cell.ownedCell->m_Kind!=VALUE_ARRAY)continue;
                std::size_t size=0;if(!AurieSuccess(engine->GetArraySize(*cell.ownedCell,size))||size>day::MaxArrayItems)throw 1;
                for(std::size_t index=0;index<size;++index){RValue* leaf=nullptr;
                    if(!AurieSuccess(engine->GetArrayEntry(*cell.ownedCell,index,leaf))||!leaf)throw 1;
                    if(MutateDayContextNumber(*leaf)){arrayLeafWrites=1;break;}
                }
            }
        });
        if(visited.code!=day::Code::Visited||!visited.sourceUnchanged||!visited.ownedAliasGraphVerified||scalarWrites!=1)throw 1;
        const bool resourceOptIn=nativeDayCurrentSnapshot&&nativeDayCurrentResources;
        const bool resourcesVerified=!resourceOptIn||CaptureNativeDayResources(observedController,*before,phase);
        stage="verify_owned_data_and_source";
        const auto verified=nativeDayContextFrame->Inspect(observedController);
        const auto after=nativeDayContextFrame->Export();
        if(verified.code!=day::Code::Verified||!verified.cellsLive||!verified.sourceUnchanged||!verified.ownedAliasGraphVerified||!after
            ||after->source!=before->source||after->currentDate!=before->currentDate||after->fingerprint==before->fingerprint
            ||!after->partial||after->wholeDayAdmission||after->wholeActorReady||after->worldContinuation
            ||nativeHostOrigin->CurrentBinding()!=binding)throw 1;
        if(!resourcesVerified){stage="current_resources_rejected_after_cell_source_parity";throw 1;}
        stage="close_created_cells";
        const auto closed=nativeDayContextFrame->Close();
        if(closed.code!=day::Code::Closed||closed.cellsLive||!nativeDayContextFrame->CanShutdown())throw 1;
        std::ostringstream fingerprint;for(const auto byte:after->fingerprint)fingerprint<<std::hex<<std::setfill('0')<<std::setw(2)<<static_cast<unsigned>(byte);
        Log(std::string("day_context captured_partial=1 phase=")+(phase?"after_durable_loss":"before_loss")
            +" captured="+std::to_string(verified.captured)+" missing="+std::to_string(verified.missing)
            +" unsupported="+std::to_string(verified.unsupported)+" unresolved_receivers="+std::to_string(verified.unresolvedReceivers)
            +" resources_required="+std::to_string(verified.resourcesRequired)+" nodes="+std::to_string(after->nodes.size())
            +" issues="+std::to_string(after->issues.size())+" fingerprint="+fingerprint.str()
            +" owned_scalar_writes="+std::to_string(scalarWrites)+" owned_array_leaf_writes="+std::to_string(arrayLeafWrites)
            +" source_unchanged=1 source_date_unchanged=1 owned_alias_graph_verified=1 created_cells_closed=1 original_calls="+std::to_string(originals)
            +" whole_day_admission=0 whole_actor_ready=0 world_continuation=0");
    }catch(...){
        const auto closed=nativeDayContextFrame->Close();
        Log(std::string("day_context failed=1 phase=")+(phase?"after_durable_loss":"before_loss")+" stage="+stage
            +" close_code="+day::Name(closed.code)+" original_calls="+std::to_string(originals)+" whole_day_admission=0 whole_actor_ready=0 world_continuation=0");
    }
}

void CaptureNativeActorCells(CInstance* observedController) noexcept {
    namespace cells=stonks::actorcontext::actorcells;
    namespace context=stonks::actorcontext::fieldcontext;
    if(!observedController||!nativeActorCellFrame||nativeActorCellFrameAttempted
        ||!nativeFieldContext||!nativeFieldContextInstalled||!nativeHostOrigin||!nativeHostRetirement)return;
    const auto binding=nativeHostOrigin->CurrentBinding();
    const auto retired=nativeHostRetirement->Inspect();
    if(!binding||!retired.bound||!retired.initialLookupComplete||!retired.storageHealthy||retired.lostIncarnationFenced)return;
    nativeActorCellFrameAttempted=true;
    const char* stage="bind_engine_thread";
    unsigned originals=0;
    try {
        if(!nativeActorCellFrame->BindEngineThread(engineThread))throw 1;
        for(const auto family:{context::Family::AverageRead,context::Family::ShortCostsReset,context::Family::DebtDisplay}){
            stage="capture_actual_native_fields";
            const auto captured=nativeActorCellFrame->Capture(family,observedController);
            if(captured.code!=cells::Code::Captured||!captured.cellsLive||!captured.sourceUnchanged||!captured.deepOwnedArrays){
                Log(std::string("actor_cells capture_code=")+cells::Name(captured.code)+" stage="+captured.stage+" field="+std::to_string(captured.field));
                throw 1;
            }
            const auto before=nativeActorCellFrame->Export();
            if(!before||before->source.binding!=*binding)throw 1;
            stage="invoke_enrolled_native_family";
            context::Result invocation;
            RValue output;
            const auto visited=nativeActorCellFrame->VisitCells(observedController,[&](const auto owned){
                invocation=nativeFieldContext->Invoke(family,observedController,owned,output);
            });
            originals+=invocation.originalCalls;
            if(visited.code!=cells::Code::Visited||!visited.sourceUnchanged||invocation.code!=context::Code::Completed
                ||invocation.originalCalls!=1||!invocation.scopeClosed||!invocation.realFieldsUnchanged||!invocation.currentBindingUnchanged)throw 1;
            stage="verify_owned_data_and_source";
            const auto verified=nativeActorCellFrame->Inspect(observedController);
            const auto after=nativeActorCellFrame->Export();
            if(verified.code!=cells::Code::Verified||!verified.sourceUnchanged||!after
                ||after->source!=before->source||after->currentDate!=before->currentDate||after->fields.size()!=before->fields.size()
                ||after->wholeActorReady||after->worldContinuation)throw 1;
            stage="close_created_cells";
            const auto closed=nativeActorCellFrame->Close();
            if(closed.code!=cells::Code::Closed||closed.cellsLive||!nativeActorCellFrame->CanShutdown())throw 1;
            Log("actor_cells family="+std::to_string(static_cast<unsigned>(family))+" code=Completed actual_native_inputs=1 marker_inputs=0"
                +" fields="+std::to_string(after->fields.size())+" source_missing="+std::to_string(verified.missing)
                +" original_calls="+std::to_string(invocation.originalCalls)+" get_calls="+std::to_string(invocation.getCalls)
                +" getl_calls="+std::to_string(invocation.getLCalls)+" find_calls="+std::to_string(invocation.findCalls)
                +" source_unchanged=1 source_date_unchanged=1 scope_closed=1 created_cells_closed=1 whole_actor_ready=0 world_continuation=0");
        }
        if(nativeHostOrigin->CurrentBinding()!=binding||originals!=3)throw 1;
        Log("actor_cells complete=1 original_calls=3 actual_native_inputs=1 whole_actor_ready=0 world_continuation=0");
    }catch(...){
        const auto closed=nativeActorCellFrame->Close();
        Log(std::string("actor_cells failed=1 stage=")+stage+" original_calls="+std::to_string(originals)
            +" close_code="+cells::Name(closed.code)+" whole_actor_ready=0 world_continuation=0");
    }
}

// Whole-Create investigation is allowed only in an explicit local clone with
// an empty isolated native profile. It borrows cold title resources and freezes
// all later events: the test process must be disposed, never used for play.
bool DisposableFullCreateRequested() noexcept {try{
    static std::optional<bool> checked;
    if(checked)return *checked;
    checked=false;
    if(!fs::is_regular_file(gameDirectory/"native-full-create.enabled"))return false;
    wchar_t tag[32]{},local[1024]{},roaming[1024]{};
    const auto n=GetEnvironmentVariableW(L"STONKS_DEV_TEST_NAMESPACE",tag,32);
    if(!n||n>12)return false;
    const std::wstring suffix(tag,n);
    if(suffix.front()<L'a'||suffix.front()>L'z'
        ||suffix.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789-")!=std::wstring::npos)return false;
    const auto root=fs::weakly_canonical(gameDirectory);
    const bool steam=currentBuild==&builds[0];
    if(root.filename()!=((steam?L"smoke-steam-":L"smoke-gog-")+suffix)
        ||root.parent_path().filename()!=L"build")return false;
    const auto ln=GetEnvironmentVariableW(L"LOCALAPPDATA",local,1024),rn=GetEnvironmentVariableW(L"APPDATA",roaming,1024);
    if(!ln||ln>=1024||!rn||rn>=1024)return false;
    const auto l=fs::weakly_canonical(fs::path(local)),r=fs::weakly_canonical(fs::path(roaming));
    const auto profile=l.parent_path();
    if(l.filename()!=L"l"||r!=profile/L"r"||profile.parent_path()!=root.parent_path()/L"p"
        ||profile.filename().wstring().rfind((steam?L"s-":L"g-")+suffix+L"-",0)!=0)return false;
    for(const auto& p:{root,profile,l,r,l/L"STONKS_9800"}){
        const auto a=GetFileAttributesW(p.c_str());
        if(a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT))return false;
    }
    for(const auto& item:fs::directory_iterator(l/L"STONKS_9800")){
        const auto a=GetFileAttributesW(item.path().c_str());
        if(a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT)||!item.is_regular_file())return false;
        const auto name=item.path().filename();
        if(name!=L"settings.ini"&&name!=L"stonks.9800")return false;
    }
    *checked=true;return true;
}catch(...){return false;}}

bool HandleControllerLifecycleGate(EngineCodeEvent& event) noexcept {try{
    auto& gate=controllerLifecycleGate;
    // After the constructor investigation no engine event may run against the
    // restored title namespace with borrowed/deferred constructor references.
    if(gate.frozen){if(!event.CalledOriginal())event.Override(true);return true;}
    if(gate.retainedWorldOnStack){
        const auto* code=std::get<2>(event.Arguments());const auto* name=code?code->GetName():nullptr;
        auto* self=std::get<0>(event.Arguments());
        if(name&&std::strncmp(name,"gml_Object_o_control_",21)==0){RValue id;
            if(!self||!AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,id))
                ||id.ToInt64()!=nativeFieldContext->RetainedWorldController()){
                gate.failed=true;if(!event.CalledOriginal())event.Override(true);return true;}}
        if(name&&std::strcmp(name,"gml_Object_o_control_Other_10")==0){
            if(nativeFieldContext->RetainedGuestViewActive()){
                ++gate.retainedGuestDaysDenied;gate.failed=true;event.Override(true);
                Log("retained_guest_world_day_denied original_calls=0 whole_actor_ready=0");return true;
            }
            const auto expected=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+(currentBuild==&builds[0]?0x1cc1350u:0x1cc16d0u);
            if(!code->m_Functions||reinterpret_cast<void*>(code->m_Functions->m_CodeFunction)!=expected){gate.failed=true;if(!event.CalledOriginal())event.Override(true);return true;}}
        try{if(!event.CalledOriginal())event.Call();
            if(name&&std::strcmp(name,"gml_Object_o_control_Other_10")==0){++gate.retainedWorldSettlements;
                if(gate.retainedClientDayRunning)++gate.retainedClientDayCalls;}
        }catch(...){gate.failed=true;event.Override(true);}
        return true;
    }
    if(gate.retainedWorldRunning){
        const auto* code=std::get<2>(event.Arguments());const auto* name=code?code->GetName():nullptr;
        const bool owned=name&&(std::strcmp(name,"gml_Object_o_control_Step_0")==0
            ||std::strcmp(name,"gml_Object_o_control_Alarm_1")==0||std::strcmp(name,"gml_Object_o_cursor_Step_1")==0);
        if(owned){
            gate.retainedWorldOnStack=true;
            struct LeaveWorld{bool& active;~LeaveWorld(){active=false;}}leaveWorld{gate.retainedWorldOnStack};
            auto result=nativeFieldContext->ContinueRetainedEvent(event,worldClockRate.get());++gate.retainedWorldEvents;
            if(result.code==stonks::actorcontext::fieldcontext::Code::Completed&&result.selectionObserved){
                Log("retained_native_selection warmup_complete=1 natural_onlyload="+std::to_string(result.onlyload)
                    +" actor="+std::to_string(result.actor)
                    +" startmode="+std::to_string(result.startmode)+" startgame2="+std::to_string(result.startgame2)
                    +" newday="+std::to_string(result.newday)+" date="+std::to_string(result.date)
                    +" initial_date="+std::to_string(result.initialDate)+" settlements="+std::to_string(gate.retainedWorldSettlements)
                    +" cash_before_finalizer="+std::to_string(result.cash)+" debt_before_finalizer="+std::to_string(result.debt));
                if(gate.retainedBinding&&result.actor==1){
                    result=nativeFieldContext->BindRetainedSelectionWorld();
                    Log(std::string("retained_native_selection_world code=")+stonks::actorcontext::fieldcontext::Name(result.code)
                        +" stage="+result.stage+" shared_bound="+std::to_string(result.sharedBound)
                        +" date="+std::to_string(result.boundDate)+" companies="+std::to_string(result.boundCompanies));
                }
                if(result.code==stonks::actorcontext::fieldcontext::Code::Completed)result=nativeFieldContext->FinalizeRetainedSelection();
                Log(std::string("retained_native_finalization code=")+stonks::actorcontext::fieldcontext::Name(result.code)
                    +" stage="+result.stage+" failure="+result.failure+" actor="+std::to_string(result.actor)+" finalizers="+std::to_string(result.finalizers)
                    +" selected_perks="+std::to_string(result.selectedPerks)+" cash_before="+std::to_string(result.finalCashBefore)
                    +" cash_after="+std::to_string(result.finalCashAfter)+" debt_after="+std::to_string(result.finalDebtAfter)
                    +" original_returned="+std::to_string(result.originalReturned)+" scope_closed="+std::to_string(result.scopeClosed)
                    +" whole_actor_ready=0 world_continuation=0");
            }
            if(gate.retainedWorldEvents<=8||gate.retainedWorldEvents%120==0||result.dateAdvanced||result.code!=stonks::actorcontext::fieldcontext::Code::Completed)
                Log(std::string("retained_native_continuation code=")+stonks::actorcontext::fieldcontext::Name(result.code)
                    +" stage="+result.stage+" failure="+result.failure+" steps="+std::to_string(result.steps)
                    +" actor="+std::to_string(result.actor)
                    +" alarms="+std::to_string(result.alarms)+" cursor_steps="+std::to_string(result.cursorSteps)
                    +" settlements="+std::to_string(gate.retainedWorldSettlements)+" onlyload="+std::to_string(result.onlyload)
                    +" timer="+std::to_string(result.timer)+" date="+std::to_string(result.date)+" initial_date="+std::to_string(result.initialDate)
                    +" ready_date="+std::to_string(result.readyDate)+" warmup_steps="+std::to_string(result.warmupSteps)
                    +" startgame2="+std::to_string(result.startgame2)+" newday="+std::to_string(result.newday)+" startmode="+std::to_string(result.startmode)
                    +" cash="+std::to_string(result.cash)+" debt="+std::to_string(result.debt)+" warmup="+std::to_string(result.warmupObserved)
                    +" advanced="+std::to_string(result.dateAdvanced)+" market_changed="+std::to_string(result.marketChanged)
                    +" birth_clock_bound="+std::to_string(result.birthClockBound)+" guest_view_steps="+std::to_string(result.guestViewSteps)
                    +" original_returned="+std::to_string(result.originalReturned)+" scope_closed="+std::to_string(result.scopeClosed)
                    +" save_boundary="+std::to_string(result.saveBoundary)+" nested_failed="+std::to_string(gate.failed)
                    +" whole_actor_ready=0 world_continuation=0");
            if(gate.failed||result.code!=stonks::actorcontext::fieldcontext::Code::Completed||result.saveBoundary||gate.retainedWorldEvents>=4800)gate.frozen=true;
            else if(gate.retainedClientDayAwaitingHost){
                if(result.actor!=0){gate.failed=true;gate.frozen=true;}
                else if(result.dateAdvanced){const auto client=nativeFieldContext->BeginRetainedClientDay();
                    Log(std::string("retained_native_client_day_begin code=")+stonks::actorcontext::fieldcontext::Name(client.code)
                        +" stage="+client.stage+" failure="+client.failure+" date="+std::to_string(client.date)
                        +" scope_closed="+std::to_string(client.scopeClosed)+" networked=0 whole_actor_ready=0");
                    gate.retainedClientDayAwaitingHost=false;gate.retainedClientDayRunning=client.code==stonks::actorcontext::fieldcontext::Code::Completed;
                    if(!gate.retainedClientDayRunning)gate.frozen=true;
                }
            }else if(gate.retainedClientDayRunning){
                if(result.actor!=1||gate.retainedClientDayCalls>1){gate.failed=true;gate.frozen=true;}
                else if(result.dateAdvanced){const auto settled=nativeFieldContext->FinishRetainedClientDay();
                    const auto replay=nativeFieldContext->FinishRetainedClientDay();
                    Log(std::string("retained_native_client_day code=")+stonks::actorcontext::fieldcontext::Name(settled.code)
                        +" stage="+settled.stage+" failure="+settled.failure+" full_native_calls="+std::to_string(gate.retainedClientDayCalls)
                        +" ran="+std::to_string(settled.clientDayRan)+" partial_world_reconciled="+std::to_string(settled.clientDayReconciled)
                        +" duplicate_no_call="+std::to_string(replay.code==stonks::actorcontext::fieldcontext::Code::Completed&&replay.clientDayReplay)
                        +" private_preserved="+std::to_string(settled.clientPrivatePreserved)
                        +" company_differences="+std::to_string(settled.clientCompanyDifferences)+" opening_differences="+std::to_string(settled.clientOpeningDifferences)
                        +" cash_before="+std::to_string(settled.clientCashBefore)+" cash_after="+std::to_string(settled.cash)
                        +" debt_before="+std::to_string(settled.clientDebtBefore)+" debt_after="+std::to_string(settled.debt)
                        +" interest_after="+std::to_string(settled.loanInterestAfter)+" date="+std::to_string(settled.date)
                        +" host_unchanged="+std::to_string(settled.hostUnchanged)+" scope_closed="+std::to_string(settled.scopeClosed)
                        +" networked=0 complete_world=0 whole_actor_ready=0 persistence_proven=0");
                    gate.frozen=true;
                }
            }else if(gate.retainedLoanAwaitingHost){
                if(result.actor!=0){gate.failed=true;gate.frozen=true;}
                else if(result.dateAdvanced){const auto settled=nativeFieldContext->ApplyRetainedLoanDay();
                    Log(std::string("retained_native_loan_day code=")+stonks::actorcontext::fieldcontext::Name(settled.code)
                        +" stage="+settled.stage+" failure="+settled.failure+" applied="+std::to_string(settled.loanDayApplied)
                        +" duplicate_no_call="+std::to_string(settled.loanDayDuplicate)+" original_calls="+std::to_string(settled.loanDayCalls)
                        +" debt_before="+std::to_string(settled.loanDebtBefore)+" debt_after="+std::to_string(settled.loanDebtAfter)
                        +" interest_before="+std::to_string(settled.loanInterestBefore)+" interest_after="+std::to_string(settled.loanInterestAfter)
                        +" cash="+std::to_string(settled.cash)+" date="+std::to_string(settled.date)
                        +" host_unchanged="+std::to_string(settled.hostUnchanged)+" scope_closed="+std::to_string(settled.scopeClosed)
                        +" settlements="+std::to_string(gate.retainedWorldSettlements)+" private_daily_completed=0 same_month_only=1 whole_actor_ready=0 world_continuation=0");
                    gate.frozen=true;
                }
            }else if(gate.retainedGuestViewRunning){
                if(result.guestViewObserved){const auto verified=nativeFieldContext->VerifyRetainedGuestView();
                    Log(std::string("retained_native_guest_view code=")+stonks::actorcontext::fieldcontext::Name(verified.code)
                        +" stage="+verified.stage+" failure="+verified.failure+" steps="+std::to_string(verified.guestViewSteps)
                        +" host_unchanged="+std::to_string(verified.hostUnchanged)+" date="+std::to_string(verified.date)
                        +" bound_date="+std::to_string(verified.boundDate)+" cash="+std::to_string(verified.cash)+" debt="+std::to_string(verified.debt)
                        +" denied_days="+std::to_string(gate.retainedGuestDaysDenied)+" settlements="+std::to_string(gate.retainedWorldSettlements)
                        +" first_turn_private=1 scope_closed="+std::to_string(verified.scopeClosed)+" private_daily_completed=0 whole_actor_ready=0 world_continuation=0");
                    if((gate.retainedLoanRequested||gate.retainedClientDayRequested)&&verified.code==stonks::actorcontext::fieldcontext::Code::Completed){
                        const auto resumed=nativeFieldContext->BeginRetainedNextHostDay(gate.retainedClientDayRequested);
                        Log(std::string("retained_native_resume_host code=")+stonks::actorcontext::fieldcontext::Name(resumed.code)
                            +" stage="+resumed.stage+" failure="+resumed.failure+" date="+std::to_string(resumed.readyDate)
                            +" scope_closed="+std::to_string(resumed.scopeClosed)+" whole_actor_ready=0");
                        gate.retainedGuestViewRunning=false;const bool ready=resumed.code==stonks::actorcontext::fieldcontext::Code::Completed;
                        gate.retainedLoanAwaitingHost=ready&&gate.retainedLoanRequested;gate.retainedClientDayAwaitingHost=ready&&gate.retainedClientDayRequested;
                        if(!ready)gate.frozen=true;
                    }else gate.frozen=true;
                }
            }else if(gate.retainedBinding&&result.actor==1&&result.finalized){
                const auto verified=nativeFieldContext->VerifyRetainedWorldBinding();
                Log(std::string("retained_native_shared_world code=")+stonks::actorcontext::fieldcontext::Name(verified.code)
                    +" stage="+verified.stage+" failure="+verified.failure+" shared_bound="+std::to_string(verified.sharedBound)
                    +" host_unchanged="+std::to_string(verified.hostUnchanged)+" loan_date_matched="+std::to_string(verified.loanDateMatched)
                    +" loan_issued_day="+std::to_string(verified.loanIssuedDay)+" loan_accrual_day="+std::to_string(verified.loanAccrualDay)
                    +" date="+std::to_string(verified.boundDate)+" companies="+std::to_string(verified.boundCompanies)
                    +" scope_closed="+std::to_string(verified.scopeClosed)+" guest_world_days=0 whole_actor_ready=0 world_continuation=0");
                if(gate.retainedGuestViewRequested&&verified.code==stonks::actorcontext::fieldcontext::Code::Completed){
                    const auto begun=nativeFieldContext->BeginRetainedGuestView();
                    Log(std::string("retained_native_birth_clock code=")+stonks::actorcontext::fieldcontext::Name(begun.code)
                        +" stage="+begun.stage+" failure="+begun.failure+" bound="+std::to_string(begun.birthClockBound)
                        +" scope_closed="+std::to_string(begun.scopeClosed)+" private_daily_completed=0 whole_actor_ready=0");
                    gate.retainedGuestViewRunning=begun.code==stonks::actorcontext::fieldcontext::Code::Completed;
                    if(!gate.retainedGuestViewRunning)gate.frozen=true;
                }else gate.frozen=true;
            }else if(result.dateAdvanced&&result.marketChanged){
                if(gate.retainedBinding){const auto next=nativeFieldContext->BeginRetainedGuestWarmup();
                    Log(std::string("retained_native_guest_construction code=")+stonks::actorcontext::fieldcontext::Name(next.code)
                        +" stage="+next.stage+" failure="+next.failure+" actor="+std::to_string(next.actor)
                        +" shared_bound="+std::to_string(next.sharedBound)+" date="+std::to_string(next.boundDate)
                        +" companies="+std::to_string(next.boundCompanies)+" canonical_date_import=1 onlyload_setter_called=0 before_guest_alarm=1 scope_closed="+std::to_string(next.scopeClosed));
                    if(next.code!=stonks::actorcontext::fieldcontext::Code::Completed)gate.frozen=true;
                }else gate.frozen=true;
            }
        }else if(!event.CalledOriginal())event.Override(true);
        return true;
    }
    if(gate.retainedPrepared){
        const auto* code=std::get<2>(event.Arguments());const auto* name=code?code->GetName():nullptr;
        if(name&&std::strcmp(name,"gml_Object_o_pc_menu_Step_0")==0){
            const auto result=nativeFieldContext->ObserveRetainedAtTitle(std::get<0>(event.Arguments()));
            ++gate.retainedFrames;
            if(gate.retainedFrames<=6||gate.retainedFrames==120||result.code!=stonks::actorcontext::fieldcontext::Code::Completed)
                Log(std::string("retained_native_characters code=")+stonks::actorcontext::fieldcontext::Name(result.code)
                    +" stage="+result.stage+" actors="+std::to_string(result.actors)+" visits="+std::to_string(result.visits)
                    +" matched="+std::to_string(result.characterFieldsMatched)+" distinct_globals="+std::to_string(result.distinctGlobals)
                    +" aliases_restored="+std::to_string(result.aliasesRestored)+" rng_restored="+std::to_string(result.rngRestored)
                    +" visit_ms="+std::to_string(result.visitMs)+" roots_ms="+std::to_string(result.rootsMs)+" body_ms="+std::to_string(result.bodyMs)
                    +" read_check_ms="+std::to_string(result.readCheckMs)+" write_check_ms="+std::to_string(result.writeCheckMs)
                    +" read_checks="+std::to_string(result.readChecks)+" write_checks="+std::to_string(result.writeChecks)
                    +" root_publications="+std::to_string(result.rootPublications)
                    +" creation_stack_returned=1 whole_actor_ready=0 world_continuation=0");
            if(result.code!=stonks::actorcontext::fieldcontext::Code::Completed)gate.frozen=true;
            else if(gate.retainedFrames>=120){
                if(gate.retainedContinuation&&nativeFieldContext->BeginRetainedContinuation()){
                    gate.retainedWorldRunning=true;gate.retainedPrepared=false;
                    Log("retained_native_continuation activated=1 natural_events_only=1 date_setter_called=0 onlyload_setter_called=0 whole_actor_ready=0 world_continuation=0");
                }else gate.frozen=true;
            }
        }
        // Retained title diagnostic only. No uninitialized keeper, inactive
        // actor, or constructor-created scene may run in the title namespace.
        if(!event.CalledOriginal())event.Override(true);return true;
    }
    if(gate.fullCreateOnStack||(gate.permitFullCreate&&gate.Current().fullCreateConsumed
        &&hostOpening&&hostOpening->DisposableProgramActive())){
        const auto* code=std::get<2>(event.Arguments());
        const auto* name=code?code->GetName():nullptr;
        auto* self=std::get<0>(event.Arguments());
        if(name&&std::strncmp(name,"gml_Object_o_control_",21)==0){
            RValue id;
            if(!self||!AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,id))||id.ToInt64()!=gate.Current().fullCreateId){
                gate.failed=true;if(!event.CalledOriginal())event.Override(true);return true;
            }
        }
        if(self&&name&&std::string_view(name).ends_with("_Create_0")){
            RValue id;
            if(!AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,id))||id.ToInt64()<100000
                ||gate.nestedCreatedCount>=gate.nestedCreatedIds.size()){
                gate.failed=true;if(!event.CalledOriginal())event.Override(true);return true;
            }
            gate.nestedCreatedIds[gate.nestedCreatedCount++]=id.ToInt64();
        }
        ++gate.nestedForwarded;
        if(!event.CalledOriginal())event.Call();
        return true; // no creation/rejoin/finance observers in this experiment
    }
    if(!gate.thread||GetCurrentThreadId()!=gate.thread||!engine||gate.object<0)return false;
    auto* self=std::get<0>(event.Arguments());if(!self){if(gate.active)throw 1;return false;}
    RValue type,id;
    if(!AurieSuccess(engine->GetBuiltin("object_index",self,NULL_INDEX,type)))throw 1;
    if(type.ToInt64()!=gate.object)return false;
    if(!AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,id))||id.ToInt64()<100000){
        gate.failed=true;if(gate.active&&!event.CalledOriginal())event.Override(true);return gate.active;}
    const auto actual=id.ToInt64();
    const auto* observed=std::get<2>(event.Arguments());
    const auto* observedName=observed?observed->GetName():nullptr;
    const auto anchor=[&](){
        RValue* managedRoots=nullptr;RValue* ownedNamespace=nullptr;
        if(!AurieSuccess(engine->GetInstanceMember(RValue(gate.pointers[0]),"__stonksmp_native_global_roots",managedRoots))
            ||!managedRoots||managedRoots->m_Kind!=VALUE_ARRAY
            ||!AurieSuccess(engine->GetInstanceMember(RValue(gate.pointers[0]),"__stonksmp_native_global_owned",ownedNamespace))
            ||!ownedNamespace||ownedNamespace->m_Kind!=VALUE_OBJECT)throw 1;
        engine->CallBuiltin("variable_instance_set",{RValue(actual),RValue("__stonksmp_native_global_roots"),*managedRoots});
        engine->CallBuiltin("variable_instance_set",{RValue(actual),RValue("__stonksmp_native_global_owned"),*ownedNamespace});
    };
    if(gate.active&&gate.permitFullCreate&&!gate.Current().fullCreateConsumed
        &&actual!=gate.ids[0]&&actual!=gate.ids[1]
        &&observedName&&std::strcmp(observedName,"gml_Object_o_control_PreCreate_0")==0){
        const auto expected=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr))
            +(currentBuild==&builds[0]?0x2018af0u:0x2018e70u);
        if(event.CalledOriginal()||gate.Current().fullPreCreateCalls||gate.Current().fullCreateId>=0||!observed->m_Functions
            ||reinterpret_cast<std::uintptr_t>(observed->m_Functions->m_CodeFunction)!=expected)throw 1;
        gate.Current().fullCreateId=actual;anchor();gate.fullCreateOnStack=true;
        struct LeavePreCreate{bool& active;~LeavePreCreate(){active=false;}}leave{gate.fullCreateOnStack};
        ++gate.Current().fullPreCreateCalls;
        event.Call(); // actual PreCreate sets Self.variable_name=REAL0
        engine->CallBuiltin("variable_instance_set",{RValue(actual),RValue("__stonksmp_full_precreate_returned"),RValue(1.0)});
        gate.Current().fullPreCreateReturned=true;
        return true;
    }
    if(gate.active&&gate.permitFullCreate&&!gate.Current().fullCreateConsumed
        &&actual!=gate.ids[0]&&actual!=gate.ids[1]
        &&observedName&&std::strcmp(observedName,"gml_Object_o_control_Create_0")==0){
        if(event.CalledOriginal()||gate.Current().fullCreateId!=actual||gate.Current().fullPreCreateCalls!=1||!gate.Current().fullPreCreateReturned
            ||!gate.observedCreate||observed!=gate.observedCreate
            ||!observed->m_Functions||!gate.observedCreate->m_Functions
            ||observed->m_Functions->m_CodeFunction!=gate.observedCreate->m_Functions->m_CodeFunction)throw 1;
        gate.Current().fullCreateConsumed=true;gate.Current().fullCreateId=actual;
        // The active new Self anchors both namespaces while A/B are inactive.
        anchor();
        RValue actualSelf;actualSelf.m_Kind=VALUE_OBJECT;actualSelf.m_Pointer=self;
        engine->CallBuiltin("variable_instance_set",{RValue(actual),RValue("__stonksmp_full_create_self"),actualSelf});
        engine->CallBuiltin("variable_instance_set",{RValue(actual),RValue("__stonksmp_full_create_started"),RValue(1.0)});
        gate.fullCreateOnStack=true;
        struct LeaveCreate{bool& active;~LeaveCreate(){active=false;}}leave{gate.fullCreateOnStack};
        ++gate.Current().fullCreateCalls;
        Log("disposable_full_create original_entered=1 native_event_context=1 process_must_dispose=1 whole_actor_ready=0");
        try {
            event.Call(); // natural ExecuteIt context and exactly one original
        } catch(...) {
            // Call() sets CalledOriginal before invoking the function. Its
            // default false result would make the runner dereference an unset
            // error context after this swallowed exception. Acknowledge only
            // this disposable dispatch; leave the returned marker ABSENT so
            // the existing owner rejects creation and unwinds both leases.
            gate.failed=true;event.Override(true);
            Log("disposable_full_create original_failed=1 exception_caught=1 original_returned=0 whole_actor_ready=0");
            try {
                engine->CallBuiltin("variable_instance_set",{RValue(actual),RValue("__stonksmp_full_create_failed"),RValue(1.0)});
                CInstance* currentGlobal=nullptr;
                if(!AurieSuccess(engine->GetGlobalInstance(&currentGlobal))||!currentGlobal)throw 1;
                for(const char* field:{"human_kol","human_kol2","human_relations_arrays_len","human_spouse","human_parent1","human_friends_list"}){
                    auto local=engine->CallBuiltin("variable_struct_get",{RValue(currentGlobal),RValue(field)});
                    auto existence=engine->CallBuiltin("variable_global_exists",{RValue(field)});
                    const bool exists=(existence.m_Kind==VALUE_BOOL||existence.m_Kind==VALUE_REAL||existence.m_Kind==VALUE_INT32)
                        &&existence.ToDouble()==1;
                    const auto shape=[&](RValue& value){
                        std::string result="kind="+std::to_string(static_cast<int>(value.m_Kind));
                        if(value.m_Kind==VALUE_ARRAY){std::size_t count=0;
                            if(AurieSuccess(engine->GetArraySize(value,count)))result+=",length="+std::to_string(count);
                        }else if(value.m_Kind==VALUE_REAL||value.m_Kind==VALUE_INT32||value.m_Kind==VALUE_INT64){
                            const auto number=value.ToDouble();if(std::isfinite(number))result+=",value="+std::to_string(number);
                        }
                        return result;
                    };
                    std::string note=std::string("disposable_constructor_field name=")+field+" struct{"+shape(local)+"} global_exists="+(exists?"1":"0");
                    if(exists){auto publicValue=engine->CallBuiltin("variable_global_get",{RValue(field)});
                        note+=" public{"+shape(publicValue)+"}";
                        if(local.m_Kind==VALUE_ARRAY&&publicValue.m_Kind==VALUE_ARRAY)
                            note+=" same_array="+std::string(local.m_Pointer==publicValue.m_Pointer?"1":"0");
                    }
                    Log(note);
                }
            }catch(...){Log("disposable_constructor_field unavailable=1");}
            return true;
        }
        engine->CallBuiltin("variable_instance_set",{RValue(actual),RValue("__stonksmp_full_create_returned"),RValue(1.0)});
        return true;
    }
    if(gate.active&&gate.creating<2&&gate.ids[gate.creating]<0){gate.ids[gate.creating]=actual;gate.pointers[gate.creating]=self;}
    const bool owned=actual==gate.ids[0]||actual==gate.ids[1]||actual==gate.Current().fullCreateId;
    if(!owned&&!gate.active)return false;
    if(!owned||event.CalledOriginal())gate.failed=true;
    const auto* code=std::get<2>(event.Arguments());const auto* name=code?code->GetName():nullptr;
    if(name&&std::strcmp(name,"gml_Object_o_control_Create_0")==0){
        ++gate.createSuppressed;
        if(!gate.observedCreate)gate.observedCreate=std::get<2>(event.Arguments());
    }
    else ++gate.otherSuppressed;
    // Framework Override also prevents its automatic original call. Intercept
    // before creation/rejoin/clock observers can adopt this disposable object.
    if(!event.CalledOriginal())event.Override(true);
    return true;
}catch(...){
    auto& gate=controllerLifecycleGate;gate.failed=true;
    // A malformed observation during our own synchronous spawn must not fall
    // through to the very constructor this experiment promises to suppress.
    const auto* code=std::get<2>(event.Arguments());const auto* name=code?code->GetName():nullptr;
    if(gate.active&&name&&std::strncmp(name,"gml_Object_o_control_",21)==0){
        if(!event.CalledOriginal())event.Override(true);return true;}
    return false;
}}

void ProbeNativeControllerLifecycle(CInstance* title) noexcept {
    auto& gate=controllerLifecycleGate;const char* stage="preflight";bool completed=false,clean=false;
    try {
        if(!fs::is_regular_file(gameDirectory/"native-controller-lifecycle.enabled"))return;
        if(!engine||!currentBuild||engineReadsDisabled||!title||GetCurrentThreadId()!=engineThread
            ||CurrentLocalCharacter()||(nativeHostOrigin&&nativeHostOrigin->CurrentBinding()))throw 1;
        gate.retainedRequested=fs::is_regular_file(gameDirectory/"native-retained-characters.enabled");
        gate.retainedContinuation=gate.retainedRequested&&fs::is_regular_file(gameDirectory/"native-retained-continuation.enabled");
        gate.retainedDeferred=gate.retainedContinuation&&fs::is_regular_file(gameDirectory/"native-retained-deferred.enabled");
        gate.retainedBinding=gate.retainedDeferred&&fs::is_regular_file(gameDirectory/"native-retained-world-bind.enabled");
        gate.retainedGuestViewRequested=gate.retainedBinding&&fs::is_regular_file(gameDirectory/"native-retained-birth-view.enabled");
        gate.retainedLoanRequested=gate.retainedGuestViewRequested&&fs::is_regular_file(gameDirectory/"native-retained-loan-day.enabled");
        gate.retainedClientDayRequested=gate.retainedGuestViewRequested&&fs::is_regular_file(gameDirectory/"native-retained-client-day.enabled");
        if(gate.retainedLoanRequested&&gate.retainedClientDayRequested)throw 1;
        if(gate.retainedRequested&&(!DisposableFullCreateRequested()
            ||!fs::is_regular_file(gameDirectory/"native-full-opening.enabled")))throw 1;
        if(DisposableFullCreateRequested()&&fs::is_regular_file(gameDirectory/"native-full-opening.enabled")){
            stage="cold_opening_owner";
            // The ordinary client path installs this owner before requesting a
            // cash grant. The title-only diagnostic has no grant/ticket path.
            if(!hostOpening||!hostOpening->BindContinuationGate(engineThread,[]{
                return !nativeHostCreation||nativeHostCreation->AllowGostart();}))throw 1;
        }
        const auto object=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        const auto count=[&](){return engine->CallBuiltin("instance_number",{object}).ToDouble();};
        if(count()!=0||gate.thread)throw 1;
        gate.thread=engineThread;gate.object=object.ToInt64();gate.active=true;
        const auto call=[&](const char* name,std::vector<RValue> args){RValue result;
            if(!AurieSuccess(engine->CallBuiltinEx(result,name,title,title,std::move(args))))throw 1;return result;};
        stage="create_without_gml";
        for(unsigned i=0;i<2;++i){gate.creating=i;
            const auto result=call("instance_create_depth",{RValue(0.0),RValue(0.0),RValue(0.0),object});
            if(gate.failed||gate.ids[i]<100000||result.ToInt64()!=gate.ids[i]||gate.createSuppressed!=i+1||count()!=i+1)throw 1;
        }
        gate.creating=2;if(gate.ids[0]==gate.ids[1])throw 1;
        if(fs::is_regular_file(gameDirectory/"native-global-binding.enabled")){
            stage="owned_global_binding";
            if(!nativeFieldContext||!gate.pointers[0]||!gate.pointers[1])throw 1;
            const auto result=nativeFieldContext->ProbeGlobalBindingAtTitle(title,gate.pointers);
            namespace context=stonks::actorcontext::fieldcontext;
            Log(std::string("owned_global_binding code=")+context::Name(result.code)+" stage="+result.stage
                +" allocated="+std::to_string(result.nativeGlobalAllocated)+" managed_roots="+std::to_string(result.managedRootsAttached)
                +" scope_alias="+std::to_string(result.scopeAliasMatched)+" dynamic_reads="+std::to_string(result.dynamicReadsMatched)
                +" dynamic_writes="+std::to_string(result.dynamicWritesMatched)+" average="+std::to_string(result.averageMatched)
                +" early_exit_restored="+std::to_string(result.earlyExitRestored)+" aliases_restored="+std::to_string(result.aliasesRestored)
                +" real_fields_unchanged="+std::to_string(result.realFieldsUnchanged)+" rng_unchanged="+std::to_string(result.rngUnchanged)
                +" scope_closed="+std::to_string(result.scopeClosed)+" whole_actor_ready=0 world_continuation=0");
            if(result.code!=context::Code::Completed||!result.scopeClosed||!result.aliasesRestored)throw 1;
        }
        if(DisposableFullCreateRequested()){
          for(unsigned actorIndex=0;actorIndex<(gate.retainedRequested?2u:1u);++actorIndex){
            gate.creationOrdinal=actorIndex;
            stage="disposable_full_create";
            if(!gate.menuRulesReturned||!gate.observedCreate||!nativeFieldContext)throw 1;
            gate.permitFullCreate=true;
            const bool fullOpening=fs::is_regular_file(gameDirectory/"native-full-opening.enabled");
            if(fullOpening&&!hostOpening)throw 1;
            stonks::hostopening::RetainedOpeningSpec retained;
            if(gate.retainedRequested){
                retained.identity.world[0]=1;retained.identity.player[0]=static_cast<unsigned char>(actorIndex+1);
                retained.identity.incarnation=1;retained.identity.creationEpoch=actorIndex+1;
                retained.deferUntilWarmup=gate.retainedDeferred;
                retained.declaredCase=actorIndex&&!gate.retainedBinding?stonks::hostopening::RetainedOpeningCase::NativeNoPerks
                    :stonks::hostopening::RetainedOpeningCase::DriverDebtor;
                retained.selection.name=actorIndex?"ACTOR B":"ACTOR A";
                retained.selection.birthday=stonks::characterselection::Birthday{actorIndex?11u:6u,actorIndex?3u:15u};
                if(!actorIndex||gate.retainedBinding)retained.selection.selectedPerks={"debtor","driver"};
            }
            const auto result=nativeFieldContext->ProbeCreateAtTitle(title,gate.pointers,gate.observedCreate,
                fullOpening?hostOpening.get():nullptr,gate.retainedRequested?&retained:nullptr);
            gate.permitFullCreate=false;
            const auto field=result.fieldName.empty()?std::string("none"):
                result.fieldName.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_@$")
                    ==std::string::npos?result.fieldName:std::string("redacted");
            Log(std::string("disposable_full_create code=")+stonks::actorcontext::fieldcontext::Name(result.code)
                +" stage="+result.stage+" field="+field+" field_index="+std::to_string(result.fieldIndex)
                +" native_kind="+std::to_string(result.nativeKind)+" source_cell_kind="+std::to_string(result.sourceCellKind)
                +" copied_fields="+std::to_string(result.copiedFields)
                +" runtime_bootstrap_fields="+std::to_string(result.runtimeBootstrapFields)
                +" borrowed_arrays="+std::to_string(result.borrowedArrays)+" borrowed_objects="+std::to_string(result.borrowedObjects)
                +" owned_arrays="+std::to_string(result.ownedArrays)+" array_aliases="+std::to_string(result.arrayAliases)
                +" owned_lists="+std::to_string(result.ownedDsLists)+" owned_maps="+std::to_string(result.ownedDsMaps)
                +" ds_aliases="+std::to_string(result.dsAliases)+" resource_candidates="+std::to_string(result.candidateResourceRoots)
                +" unresolved_resources="+std::to_string(result.unresolvedResourceRoots)
                +" unresolved_resource_mask="+std::to_string(result.unresolvedResourceMask)
                +" inactive_ds_roots="+std::to_string(result.inactiveDsRoots)
                +" borrowed_nested_objects="+std::to_string(result.borrowedNestedObjects)
                +" cold_copies_disjoint="+std::to_string(result.coldCopiesDisjoint)
                +" cold_copies_matched="+std::to_string(result.coldCopiesMatched)
                +" cold_sources_unchanged="+std::to_string(result.coldSourcesUnchanged)
                +" cold_data_sources_unchanged="+std::to_string(result.coldSourcesUnchanged)
                +" source_postflight_attempted="+std::to_string(result.sourcePostflightAttempted)
                +" cold_sources_changed="+std::to_string(result.coldSourcesChanged)
                +" cold_sources_read_failed="+std::to_string(result.coldSourcesReadFailed)
                +" cold_census_completed="+std::to_string(result.censusCompleted)
                +" post_fields="+std::to_string(result.postFields)+" spawn_attempted="+std::to_string(result.spawnAttempted)
                +" spawn_returned="+std::to_string(result.spawnReturned)
                +" original_attempted="+std::to_string(result.originalInvocationAttempted)
                +" original_returned="+std::to_string(result.originalInvocationReturned)
                +" original_calls="+std::to_string(gate.Current().fullCreateCalls)+" precreate_calls="+std::to_string(gate.Current().fullPreCreateCalls)
                +" precreate_returned="+std::to_string(gate.Current().fullPreCreateReturned)
                +" nested_events="+std::to_string(gate.nestedForwarded)
                +" nested_created="+std::to_string(gate.nestedCreatedCount)
                +" aliases_restored="+std::to_string(result.aliasesRestored)+" rng_restored="+std::to_string(result.rngRestored)
                +" coefficient_restored="+std::to_string(result.coefficientRestored)
                +" roots_restored="+std::to_string(result.controllersRestored)+" controller_removed="+std::to_string(result.removed)
                +" scope_closed="+std::to_string(result.scopeClosed)
                +" cold_seed_shallow=1 process_must_dispose=1 full_alias_isolation=0 whole_actor_ready=0 world_continuation=0");
            const auto census=[&](const char* phase,const auto& value){
                Log(std::string("disposable_cold_objects phase=")+phase+" objects="+std::to_string(value.uniqueObjects)
                    +" script_refs="+std::to_string(value.scriptRefs)+" bound_real="+std::to_string(value.boundReal)
                    +" bound_owned="+std::to_string(value.boundOwned)+" bound_other="+std::to_string(value.boundOther)
                    +" scope_unset="+std::to_string(value.scopeUnset)+" scope_other="+std::to_string(value.scopeOther)
                    +" statics="+std::to_string(value.uniqueStatics)+" static_metadata_match="+std::to_string(value.staticMetadataMatch)
                    +" static_metadata_mismatch="+std::to_string(value.staticMetadataMismatch)
                    +" prototype_match="+std::to_string(value.codePrototypeMatch)+" prototype_mismatch="+std::to_string(value.codePrototypeMismatch)
                    +" metadata_missing="+std::to_string(value.scriptMetadataMiss)+" unreadable="+std::to_string(value.unreadable)
                    +" binding_changes="+std::to_string(value.bindingChanges)+" scope_changes="+std::to_string(value.scopeChanges)
                    +" static_link_changes="+std::to_string(value.staticLinkChanges)+" metadata_changes="+std::to_string(value.metadataChanges)
                    +" missing_prior_refs="+std::to_string(value.missingPriorRefs)+" new_refs="+std::to_string(value.newRefs)
                    +" static_contents_verified=0 full_alias_isolation=0 whole_actor_ready=0");};
            census("before",result.coldObjectsBefore);census("after",result.coldObjectsAfter);
            Log("disposable_cold_objects cache_pointer_changed="+std::to_string(result.staticIndexCachePointerChanged)
                +" cache_contents_verified=0 process_must_dispose=1");
            const auto& statics=result.staticContext;
            Log(std::string("disposable_static_context stage=")+statics.stage
                +" failure_stage="+result.staticContextFailureStage
                +" prepared="+std::to_string(result.staticContextPrepared)
                +" executed="+std::to_string(result.staticContextExecuted)
                +" source_verified="+std::to_string(result.staticSourcesVerified)
                +" value_kind="+std::to_string(statics.failingValueKind)
                +" node_index="+std::to_string(statics.failingNodeIndex)
                +" field="+statics.failingFieldName
                +" array_index="+std::to_string(statics.failingArrayIndex)
                +" root_pointer_count="+std::to_string(statics.rootPointerCount)
                +" root_pointer_fields="+statics.rootPointerFields
                +" scripts="+std::to_string(statics.scripts)+" script_holes="+std::to_string(statics.scriptHoles)
                +" code_objects="+std::to_string(statics.codeObjects)+" metadata_slots="+std::to_string(statics.metadataSlots)
                +" graph_nodes="+std::to_string(statics.graphNodes)+" arrays="+std::to_string(statics.arrays)
                +" objects="+std::to_string(statics.objects)+" script_refs="+std::to_string(statics.scriptRefs)
                +" edges="+std::to_string(statics.edges)+" repaired_statics="+std::to_string(statics.repairedStatics)
                +" repaired_bindings="+std::to_string(statics.repairedBindings)
                +" repaired_scopes="+std::to_string(statics.repairedScopes)
                +" repaired_parents="+std::to_string(statics.repairedParents)
                +" constructor_flags="+std::to_string(statics.constructorFlagsPreserved)
                +" runtime_container_edges="+std::to_string(statics.runtimeContainerEdges)
                +" borrowed_refs="+std::to_string(statics.borrowedRefValues)
                +" lazy_metadata_changes="+std::to_string(statics.lazyMetadataChanges)
                +" metadata_restored="+std::to_string(statics.metadataRestored)
                +" cache_restored="+std::to_string(statics.cacheRestored)
                +" process_must_dispose=1 full_alias_isolation=0 whole_actor_ready=0");
            if(!statics.rootResourceSummary.empty())Log("disposable_pool_resources "+statics.rootResourceSummary);
            if(result.openingRequested)Log(std::string("disposable_native_opening stage=")+result.openingStage
                +" registry_index="+std::to_string(result.registryIndex)+" registry_kind="+std::to_string(result.registryValueKind)
                +" definition_count="+std::to_string(result.countedDefinitions)+" registry_perk="+result.registryPerkId
                +" numeric_comparison="+std::to_string(result.numericComparison)
                +" observed="+std::to_string(result.observedNumber)+" expected="+std::to_string(result.expectedNumber)
                +" native_unlock_checks="+std::to_string(result.nativeUnlockPredicates)
                +" driver_unlock_matched="+std::to_string(result.driverUnlockMatched)
                +" original_calls="+std::to_string(result.openingOriginalCalls)+" original_returned="+std::to_string(result.openingReturned)
                +" selected_perks="+std::to_string(result.selectedPerks)+" selection_matched="+std::to_string(result.selectionMatched)
                +" name_birthday_matched="+std::to_string(result.nameBirthdayMatched)
                +" driver_car_matched="+std::to_string(result.driverCarMatched)+" debtor_loan_matched="+std::to_string(result.debtorLoanMatched)
                +" cash_before="+std::to_string(result.cashBefore)+" money_plus="+std::to_string(result.moneyPlus)
                +" money_debt="+std::to_string(result.moneyDebt)+" cash_after="+std::to_string(result.cashAfter)
                +" debt_after="+std::to_string(result.debtAfter)+" save_calls="+std::to_string(result.openingSaveCalls)
                +" save_deferred="+std::to_string(result.openingSaveDeferred)+" scope_closed="+std::to_string(result.openingScopeClosed)
                +" native_save_executed=0 persistence_proven=0 whole_actor_ready=0 world_continuation=0");
            // This investigation intentionally has no reusable process state.
            // Root cleanup below uses builtins; all later events are suppressed.
            gate.frozen=!gate.retainedRequested;
            if(result.code!=stonks::actorcontext::fieldcontext::Code::Completed||gate.failed
                ||gate.Current().fullCreateCalls!=1||gate.Current().fullPreCreateCalls!=1||!gate.Current().fullPreCreateReturned||!result.originalInvocationReturned)throw 1;
            if(gate.retainedRequested&&!result.retained)throw 1;
          }
          if(gate.retainedRequested){
              gate.retainedPrepared=true;gate.active=false;gate.permitFullCreate=false;
              if(gate.retainedDeferred){
                  if(!nativeFieldContext->BeginRetainedContinuation())throw 1;
                  gate.retainedWorldRunning=true;gate.retainedPrepared=false;
                  Log("retained_native_construction prepared=2 finalizers=0 natural_events_only=1 date_setter_called=0 onlyload_setter_called=0 whole_actor_ready=0 world_continuation=0");
                  return;
              }
              Log("retained_native_characters prepared=2 native_creation_calls=2 native_save_intents=2 awaiting_engine_frames=1 whole_actor_ready=0 world_continuation=0");
              return; // keep actual native keeper roots; observe on later frames
          }
        }
        const auto activate=[&](unsigned i){call("instance_activate_object",{RValue(gate.ids[i])});};
        const auto deactivate=[&](unsigned i){call("instance_deactivate_object",{RValue(gate.ids[i])});};
        const auto only=[&](unsigned i){return count()==1&&call("instance_find",{object,RValue(0.0)}).ToInt64()==gate.ids[i];};
        stage="activation_selection";
        deactivate(0);if(!only(1))throw 1;
        deactivate(1);if(count()!=0)throw 1;
        activate(0);if(!only(0))throw 1;
        activate(1);if(count()!=2)throw 1;
        stage="destroy_without_gml";
        for(unsigned i=0;i<2;++i){call("instance_destroy",{RValue(gate.ids[i]),RValue(false)});if(count()!=1-i)throw 1;}
        clean=count()==0;completed=clean&&!gate.failed&&!CurrentLocalCharacter()
            &&!(nativeHostOrigin&&nativeHostOrigin->CurrentBinding());
        stage=completed?"complete":"final_parity";
    }catch(...){
        // Exact trusted IDs only. Reactivate before destroy: the native destroy
        // selector excludes deactivated instances. Cleanup remains intercepted.
        gate.creating=2;
        for(const auto id:gate.ids)if(id>=100000)try{
            RValue ignored;engine->CallBuiltinEx(ignored,"instance_activate_object",title,title,{RValue(id)});
            engine->CallBuiltinEx(ignored,"instance_destroy",title,title,{RValue(id),RValue(false)});
        }catch(...){}
        try{const auto object=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
            clean=engine->CallBuiltin("instance_number",{object}).ToDouble()==0;}catch(...){}
    }
    gate.permitFullCreate=false;gate.fullCreateOnStack=false;
    if(DisposableFullCreateRequested())gate.frozen=true;
    gate.active=false;gate.pointers.fill(nullptr);
    try{Log(std::string("owned_controller_title completed=")+std::to_string(completed)+" stage="+stage
        +" create_suppressed="+std::to_string(gate.createSuppressed)+" other_gml_suppressed="+std::to_string(gate.otherSuppressed)
        +" removed="+std::to_string(clean)
        +(gate.Current().fullCreateCalls?" gate_original_calls="+std::to_string(gate.Current().fullCreateCalls+gate.Current().fullPreCreateCalls)+" native_constructor_observed=1":" gate_original_calls=0 no_player_character_initialized=1")
        +" whole_actor_ready=0 world_continuation=0");}catch(...){}
}

void ProbeNativeRegistryAtTitle(CInstance* observedTitle) noexcept {try{
    namespace context=stonks::actorcontext::fieldcontext;
    if(!nativeFieldNamespaceEnabled||!nativeFieldContextInstalled||!nativeFieldContext||nativeColdRegistryAttempted||!observedTitle)return;
    if(DisposableFullCreateRequested()&&!controllerLifecycleGate.menuRulesReturned)return;
    nativeColdRegistryAttempted=true;
    for(unsigned round=0;round<2;++round){
        std::array<RValue,2> cells;
        for(unsigned i=0;i<2;++i){cells[i]=engine->CallBuiltin("array_create",{RValue(30.0),RValue(0.0)});RValue* first=nullptr;
            if(!AurieSuccess(engine->GetArrayEntry(cells[i],0,first))||!first)throw 1;*first=RValue((i==0?126.0:3.0)*(round+1));}
        const std::array<context::CellBinding,2> bindings{{{context::Field::CompanyExpense,&cells[0]},{context::Field::BoughtCount,&cells[1]}}};
        RValue output;const auto result=nativeFieldContext->Invoke(context::Family::AverageRead,observedTitle,bindings,output,context::Routing::OwnedRegistryAtTitle);
        const bool matched=output.m_Kind==VALUE_REAL&&output.m_Real==42.0;
        Log(std::string("owned_registry_title round=")+std::to_string(round)+" code="+context::Name(result.code)+" stage="+result.stage
            +" original_calls="+std::to_string(result.originalCalls)+" find_calls="+std::to_string(result.findCalls)
            +" expected_slot="+std::to_string(result.registryExpectedSlot)+" actual_slot="+std::to_string(result.registryActualSlot)
            +" registry_checked="+std::to_string(result.ownedRegistryChecked)+" registry_used="+std::to_string(result.ownedRegistryUsed)
            +" output_matched="+std::to_string(matched)+" source_unchanged="+std::to_string(result.realFieldsUnchanged)
            +" binding_unchanged="+std::to_string(result.currentBindingUnchanged)+" scope_closed="+std::to_string(result.scopeClosed)
            +" no_character_created=1 whole_actor_ready=0 world_continuation=0");
        if(result.code!=context::Code::Completed||!matched||!result.ownedRegistryChecked||!result.ownedRegistryUsed
            ||!result.realFieldsUnchanged||!result.currentBindingUnchanged||!result.scopeClosed||result.originalCalls!=1)throw 1;
    }
    const auto rng=nativeFieldContext->ProbeRngAtTitle(observedTitle);
    Log(std::string("owned_rng_title code=")+context::Name(rng.code)+" stage="+rng.stage
        +" native_draw_calls="+std::to_string(rng.nativeDrawCalls)+" independent_streams="+std::to_string(rng.independentStreams)
        +" early_exit_restored="+std::to_string(rng.earlyExitRestored)+" world_restored="+std::to_string(rng.worldRestored)
        +" coefficient_unchanged="+std::to_string(rng.coefficientUnchanged)+" scope_closed="+std::to_string(rng.scopeClosed)
        +" no_character_created=1 whole_actor_ready=0 world_continuation=0");
    if(rng.code==context::Code::Completed)ProbeNativeControllerLifecycle(observedTitle);
}catch(...){try{Log("owned_registry_title failed=1 whole_actor_ready=0 world_continuation=0");}catch(...){}}}

void ProbeNativeFieldContext(CInstance* observedController) noexcept {try{
    namespace context=stonks::actorcontext::fieldcontext;
    // Marker migration is an isolated diagnostic, never implicit production
    // actor input when the shared field broker is enabled.
    if(!nativeFieldContextMigrationEnabled
        ||!observedController||!nativeFieldContext||!nativeFieldContextInstalled||nativeFieldContextAttempted
        ||!nativeHostOrigin||!nativeHostRetirement)return;
    const auto binding=nativeHostOrigin->CurrentBinding();
    const auto retired=nativeHostRetirement->Inspect();
    if(!binding||!retired.bound||!retired.initialLookupComplete||!retired.storageHealthy||retired.lostIncarnationFenced)return;
    nativeFieldContextAttempted=true;
    // Caller storage owns every cell/backing array for the full synchronous
    // invocation. Reuse these frames across rounds; the broker owns no values.
    std::array<RValue,9> cells;
    for(unsigned i=0;i<4;++i)cells[i]=engine->CallBuiltin("array_create",{RValue(30.0),RValue(0.0)});
    cells[4]=RValue(42.0);cells[5]=engine->CallBuiltin("array_create",{RValue(0.0)});
    for(unsigned i=6;i<9;++i)cells[i]=RValue(-77.0);
    const auto setFirst=[&](unsigned i,double amount){RValue* cell=nullptr;
        if(!AurieSuccess(engine->GetArrayEntry(cells[i],0,cell))||!cell)throw 1;
        *cell=RValue(amount);};
    const std::array<context::CellBinding,2> average{{
        {context::Field::CompanyExpense,&cells[0]},{context::Field::BoughtCount,&cells[1]}}};
    const std::array<context::CellBinding,2> shorts{{
        {context::Field::ShortCosts,&cells[2]},{context::Field::ShortQuantity,&cells[3]}}};
    const std::array<context::CellBinding,5> debt{{
        {context::Field::Debt,&cells[4]},{context::Field::Loans,&cells[5]},
        {context::Field::SelfDebt,&cells[6]},{context::Field::SelfDue,&cells[7]},{context::Field::SelfDebtFlag,&cells[8]}}};
    unsigned originals=0;
    const auto report=[&](const char* family,unsigned round,const context::Result& result,bool outputMatched){
        originals+=result.originalCalls;
        Log(std::string("field_context family=")+family+" round="+std::to_string(round)
            +" code="+context::Name(result.code)+" stage="+result.stage
            +" original_calls="+std::to_string(result.originalCalls)
            +" get_calls="+std::to_string(result.getCalls)+" getl_calls="+std::to_string(result.getLCalls)
            +" find_calls="+std::to_string(result.findCalls)+" field_mask="+std::to_string(result.redirectedFieldMask)
            +" output_matched="+std::to_string(outputMatched)+" real_fields_unchanged="+std::to_string(result.realFieldsUnchanged)
            +" binding_unchanged="+std::to_string(result.currentBindingUnchanged)+" scope_closed="+std::to_string(result.scopeClosed)
            +" owned_registry_checked="+std::to_string(result.ownedRegistryChecked)+" owned_registry_used="+std::to_string(result.ownedRegistryUsed)
            +" whole_actor_ready=0 world_continuation=0");
        if(result.code!=context::Code::Completed||!outputMatched||!result.realFieldsUnchanged
            ||!result.currentBindingUnchanged||!result.scopeClosed||result.originalCalls!=1)throw 1;
    };
    for(unsigned round=0;round<2;++round){
        setFirst(0,42.0*(round+1));setFirst(1,2.0*(round+1));
        RValue averageOutput;
        const auto a=nativeFieldContext->Invoke(context::Family::AverageRead,observedController,average,averageOutput);
        report("average",round,a,averageOutput.m_Kind==VALUE_REAL&&averageOutput.m_Real==21.0);
        setFirst(2,42.0+round);
        RValue shortOutput;
        const auto s=nativeFieldContext->Invoke(context::Family::ShortCostsReset,observedController,shorts,shortOutput);
        RValue* cost=nullptr;
        const bool costRead=AurieSuccess(engine->GetArrayEntry(cells[2],0,cost))&&cost;
        report("short",round,s,shortOutput.m_Kind==VALUE_UNDEFINED&&costRead&&cost->m_Kind==VALUE_REAL&&cost->m_Real==0.0);
        cells[4]=RValue(42.0*(round+1));
        for(unsigned i=6;i<9;++i)cells[i]=RValue(-77.0);
        RValue debtOutput;
        const auto d=nativeFieldContext->Invoke(context::Family::DebtDisplay,observedController,debt,debtOutput);
        const bool debtMatched=debtOutput.m_Kind==VALUE_UNDEFINED&&cells[6].m_Kind==VALUE_REAL
            &&cells[6].m_Real==42.0*(round+1)&&cells[7].m_Kind==VALUE_REAL&&cells[7].m_Real==0.0
            &&cells[8].m_Kind==VALUE_REAL&&cells[8].m_Real==0.0;
        report("debt",round,d,debtMatched);
    }
    if(nativeFieldNamespaceEnabled)for(unsigned round=0;round<2;++round){
        setFirst(0,126.0*(round+1));setFirst(1,3.0*(round+1));RValue output;
        const auto result=nativeFieldContext->Invoke(context::Family::AverageRead,observedController,average,output,context::Routing::OwnedRegistry);
        report("owned_registry_average",round,result,output.m_Kind==VALUE_REAL&&output.m_Real==42.0&&result.ownedRegistryChecked&&result.ownedRegistryUsed);
    }
    const unsigned expectedOriginals=nativeFieldNamespaceEnabled?8u:6u;
    if(nativeHostOrigin->CurrentBinding()!=binding||originals!=expectedOriginals)throw 1;
    Log(std::string("field_context migration_complete=1 rounds=2 original_calls=")+std::to_string(originals)+" source_binding_unchanged=1 whole_actor_ready=0 world_continuation=0");
}catch(...){try{Log("field_context migration_failed=1 whole_actor_ready=0 world_continuation=0");}catch(...){}}}

void ProbeNativeSelfDebt(CInstance* observedController) noexcept {try{
    if(!observedController||!nativeSelfDebtProbe||!nativeSelfDebtInstalled||nativeSelfDebtAttempted
        ||!nativeHostOrigin||!nativeHostRetirement)return;
    const auto binding=nativeHostOrigin->CurrentBinding();
    const auto retired=nativeHostRetirement->Inspect();
    if(!binding||!retired.bound||!retired.initialLookupComplete||!retired.storageHealthy||retired.lostIncarnationFenced)return;
    // This pointer is valid only within the current actual control Step1
    // event. Never retain it across events or resolve it through the SDK's
    // unavailable room list; the probe rechecks native identity/type/vtable.
    const auto probe=nativeSelfDebtProbe->Probe(observedController);
    nativeSelfDebtAttempted=probe.code!=stonks::actorcontext::selfdebt::Code::Pending;
    const std::string diagnostic=std::string(stonks::actorcontext::selfdebt::Name(probe.code))+":"+probe.stage;
    if(diagnostic==nativeSelfDebtDiagnostic)return;
    nativeSelfDebtDiagnostic=diagnostic;
    Log(std::string("native_self_debt code=")+stonks::actorcontext::selfdebt::Name(probe.code)
        +" stage="+probe.stage+" original_calls="+std::to_string(probe.originalCalls)
        +" read_redirects="+std::to_string(probe.readRedirects)+" write_redirects="+std::to_string(probe.writeRedirects)
        +" read_mask="+std::to_string(probe.readMask)+" write_mask="+std::to_string(probe.writeMask)
        +" owned_self_matched="+std::to_string(probe.ownedSelfMatched)
        +" owned_globals_matched="+std::to_string(probe.ownedGlobalsMatched)
        +" real_fields_unchanged="+std::to_string(probe.realFieldsUnchanged)
        +" real_controller_date_unchanged="+std::to_string(probe.realControllerDateUnchanged)
        +" scope_closed="+std::to_string(probe.scopeClosed)
        +" actual_control_event=1 sdk_room_lookup_used=0"
        +" full_alias_isolation=0 whole_actor_ready=0 world_continuation=0");
}catch(...){try{Log("native_self_debt root_adapter_unavailable");}catch(...){}}}

void TickNativeGuestRetirement() noexcept {try{
    namespace aj=stonks::gameplay::actionjson;
    if(!nativeSession||nativeSession->Hosting()||!nativeClientTrades||GetCurrentThreadId()!=engineThread
        ||(nativeClientProperties&&!nativeClientProperties->Quiescent()))return;
    auto& report=nativeGuestRetirementReport;
    const auto local=CurrentLocalCharacter();
    if(report.acknowledged){
        if(local&&report.source&&local->affinity.remoteWorld==report.source->affinity.remoteWorld
            &&local->affinity.player==report.source->affinity.player&&local->affinity.incarnation>report.source->affinity.incarnation)report={};
        else{
            if(!report.source||!nativeHostCreation||!nativeClientCharacter||!nativeClientWorld)return;
            const auto& old=report.source->affinity;const auto joined=nativeSession->GetJoinBootstrap();
            if(!joined||joined->session!=old.session||joined->player!=old.player||joined->permit.world!=old.remoteWorld
                ||joined->permit.host!=old.remoteHost||joined->permit.incarnation!=old.incarnation+1
                ||joined->connectionGeneration!=old.connectionGeneration)return;
            if(!report.handoffStarted){
                if((saveEvidence&&saveEvidence->ClientCheckpointBusy())||nativeClientDay.active||!nativeClientTrades->QuiescentForRetirement())return;
                if(nativeHostCreation->OwnsContinuation()){
                    if(nativeHostCreation->AuthorityKind()!=stonks::titlemenu::CreationAuthorityKind::ClientLocal)return;
                    if(nativeHostCreation->Phase()!=stonks::titlemenu::HostCreationPhase::Failed&&!nativeHostCreation->FailClientCreation())return;
                }
                // A restored character has no active creation continuation.
                // Retire its original local provenance as well as fresh ones.
                if(!multiplayerProfile)return;
                stonks::creation::CreationStore creationJournal(multiplayerProfile->NativeGameRoot().parent_path().parent_path()/"character-state");
                const auto& ticket=report.source->localCreation;
                const auto retired=creationJournal.CancelFailure(ticket.worldId,ticket.context.session,ticket.context.host,stonks::creation::FailureKind::Failed);
                if(retired.code!=stonks::creation::Code::Committed&&retired.code!=stonks::creation::Code::Duplicate)return;
                if(!nativeClientTrades->ResetAfterRetirement())return;
                // The old actor is durably fenced and all trade work resolved.
                // Its queued days must not become the replacement's personal
                // history. Coalesce to the latest host baseline throughout
                // journey review and native creation, without rewinding the
                // transport or world revision high-water marks.
                if(!nativeSession->BeginReplacementWorldBaseline(*joined,old.incarnation))return;
                nativeClientCharacter->Invalidate();if(nativeClientRejoin)nativeClientRejoin->Invalidate();
                nativeRejoinAttempt.reset();nativeTitleLoadSelection.reset();latestAuthenticatedGuestWorld.reset();latestAuthenticatedGuestWorldSource.reset();lastGuestWorldSnapshot.reset();
                nativeClientWorld=std::make_unique<stonks::clientworld::NativeClientWorld>(engine,currentBuild==&builds[0],nativeCalendarObserver.get());
                pendingOpeningSave.reset();
                rejoinDays.Reset();
                nativeWorldBinding.reset();nativeWorldController=-1;nativeWorldSequence=0;guestWorldReported=false;guestWorldDiagnostic.clear();
                const bool daysEnabled=nativeClientDay.enabled;nativeClientDay={};nativeClientDay.enabled=daysEnabled;
                CInstance* global=nullptr;if(!AurieSuccess(engine->GetGlobalInstance(&global))||!global)throw 1;
                RValue ignored;engine->CallGameScriptEx(ignored,"gml_Script_mods_call_event",global,global,{RValue("mp_character_replacement_begin"),RValue(global)});
                engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_world_ready"),RValue(0.0)});
                if(report.voluntary){
                    // A failed title restore never created a controller. The
                    // next tick can open the ordinary replacement form here.
                    engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_rejoin_selected"),RValue(0.0)});
                    report.handoffStarted=true;
                    Log("native_guest_replacement retired_at_title=1 host_session_preserved=1");
                    return;
                }
                // o_control persists across room restarts. Retire only this
                // acknowledged local guest controller, running its ordinary
                // Destroy/Cleanup events before the new title is constructed.
                const auto controlType=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
                if(engine->CallBuiltin("instance_number",{controlType}).ToDouble()!=1)throw 1;
                const auto retiredControl=engine->CallBuiltin("instance_find",{controlType,RValue(0.0)});
                if(retiredControl.ToInt64()!=report.source->controller)throw 1;
                // The native Exchange GUI also outlives its controller. Close
                // it while the retired controller still exists for cleanup;
                // its basket has already reached a resolved host receipt.
                const auto exchangeType=engine->CallBuiltin("asset_get_index",{RValue("o_birza")});
                const auto exchangeCount=engine->CallBuiltin("instance_number",{exchangeType}).ToDouble();
                if(exchangeCount!=0&&exchangeCount!=1)throw 1;
                if(exchangeCount==1)engine->CallBuiltin("instance_destroy",{engine->CallBuiltin("instance_find",{exchangeType,RValue(0.0)})});
                if(engine->CallBuiltin("instance_number",{exchangeType}).ToDouble()!=0)throw 1;
                const auto questionType=engine->CallBuiltin("asset_get_index",{RValue("o_window_q")});
                const auto questions=engine->CallBuiltin("instance_number",{questionType}).ToDouble();
                if(questions<0||questions>64||questions!=std::floor(questions))throw 1;
                for(unsigned i=0;i<static_cast<unsigned>(questions);++i){
                    engine->CallBuiltin("instance_destroy",{engine->CallBuiltin("instance_find",{questionType,RValue(0.0)})});
                    if(engine->CallBuiltin("instance_number",{questionType}).ToDouble()!=questions-i-1)throw 1;
                }
                engine->CallBuiltin("instance_destroy",{retiredControl});
                if(engine->CallBuiltin("instance_number",{controlType}).ToDouble()!=0)throw 1;
                // The retired actor is durably fenced and no longer exists.
                // This transient scene flag must not create a fresh Game Over
                // dialog over the replacement title. Native save history stays.
                engine->CallBuiltin("variable_global_set",{RValue("totalbankrupt"),RValue(0.0)});
                report.handoffStarted=true;
                engine->CallBuiltin("room_restart",{});
                Log("native_guest_replacement retired_local_controller_removed=1 local_room_restart=1 host_session_preserved=1 next_incarnation="+std::to_string(old.incarnation+1));
                return;
            }
            if(!report.creationStarted){
                const auto count=[&](const char* name){return engine->CallBuiltin("instance_number",{engine->CallBuiltin("asset_get_index",{RValue(name)})}).ToDouble();};
                if(count("o_control")!=0||count("o_startgame")!=0||count("o_slot_picker")!=0)return;
                // Original controller cleanup/room restart can recreate a
                // retired phone prompt after the first teardown. No retired
                // question may run its callbacks against a new character.
                // This gate is AFTER authenticated retirement, with no live
                // controller, picker or new-character form, and stops as soon
                // as replacement creation begins.
                const auto questions=count("o_window_q");
                if(questions<0||questions>64||questions!=std::floor(questions))throw 1;
                const auto questionType=engine->CallBuiltin("asset_get_index",{RValue("o_window_q")});
                for(unsigned i=0;i<static_cast<unsigned>(questions);++i){
                    engine->CallBuiltin("instance_destroy",{engine->CallBuiltin("instance_find",{questionType,RValue(0.0)})});
                    if(count("o_window_q")!=questions-i-1)throw 1;
                }
                if(questions)Log("native_guest_replacement retired_questions_discarded="+std::to_string(static_cast<unsigned>(questions))+" answer_actions_invoked=0 host_session_preserved=1");
                if(count("o_pc_menu")==0&&!report.titleCreated){
                    // The persistent cursor normally creates the first title
                    // in its Create event; room restart does not replay that.
                    // Construct the ordinary title once after guest teardown.
                    engine->CallBuiltin("variable_global_set",{RValue("tab"),RValue(0.0)});
                    const auto titleType=engine->CallBuiltin("asset_get_index",{RValue("o_pc_menu")});
                    engine->CallBuiltin("instance_create_depth",{RValue(0.0),RValue(0.0),RValue(-10000.0),titleType});
                    if(count("o_pc_menu")!=1)throw 1;
                    report.titleCreated=true;
                    Log("native_guest_replacement original_title_created=1 host_session_preserved=1");
                    return;
                }
                if(count("o_pc_menu")!=1)return;
                if(engine->CallBuiltin("variable_global_exists",{RValue("stonks_mp_journey_pending")}).ToBoolean()){
                    const auto pending=engine->CallBuiltin("variable_global_get",{RValue("stonks_mp_journey_pending")});
                    if(pending.IsNumberConvertible()&&pending.ToDouble()==1){
                        engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_custom_title_open"),RValue(1.0)});
                        return; // Local review never blocks the host timeline.
                    }
                }
                if(nativeClientCharacter->Begin(engineThread)){report.creationStarted=true;
                    engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_replacement_required"),RValue(0.0)});
                    Log("native_guest_replacement original_character_flow_opened=1 native_perks_required=1 world_reset=0");}
            }
            return;
        }
    }
    if(!report.source&&!local)return;
    CInstance* global=nullptr;if(!AurieSuccess(engine->GetGlobalInstance(&global))||!global)return;
    if(!report.source){
        if(!engine->CallBuiltin("variable_global_exists",{RValue("totalbankrupt")}).ToBoolean())return;
        const auto loss=engine->CallBuiltin("variable_global_get",{RValue("totalbankrupt")});
        if(!local||!nativeClientTrades->QuiescentForRetirement())return;
        // Fixed isolated reproduction only: cash alone is changed AFTER one
        // completed native trade. Original personal days must cause the loss.
        if(nativeGuestBankruptcyFixtureEnabled&&!nativeGuestBankruptcyFixtureAttempted&&loss.IsNumberConvertible()&&loss.ToDouble()==0
            &&nativeClientTrades->CompletedForCheckpoint()){
            nativeGuestBankruptcyFixtureAttempted=true;
            engine->CallBuiltin("variable_global_set",{RValue("money"),RValue(-1000000000.0)});
            Log("guest_bankruptcy_fixture cash_after=-1000000000 totalbankrupt_setter_called=0 original_loss_pending=1");
        }
        if(!loss.IsNumberConvertible()||loss.ToDouble()!=1)return;
        const auto joined=nativeSession->GetJoinBootstrap();if(!joined||joined->session!=local->affinity.session
            ||joined->player!=local->affinity.player||joined->permit.world!=local->affinity.remoteWorld
            ||joined->permit.incarnation!=local->affinity.incarnation)return;
        report.source=local;
        Log("native_guest_retirement terminal_flag_observed=1 stock_order_quiescent=1 incarnation="+std::to_string(local->affinity.incarnation));
    }
    const auto& a=report.source->affinity;
    if(report.request)if(const auto result=nativeSession->TakeNativeActionResultFor(report.request)){
        report.request=0;report.nextAttempt=GetTickCount64()+500;
        const auto& s=result->source;
        const bool same=s.session==a.session&&s.player==a.player&&s.permit.world==a.remoteWorld&&s.permit.host==a.remoteHost
            &&s.permit.configurationRevision==a.configurationRevision&&s.permit.creationEpoch==a.creationEpoch
            &&s.permit.incarnation==a.incarnation&&s.connectionGeneration==a.connectionGeneration;
        const auto response=same&&result->delivery==stonks::game::NativeActionDelivery::Receipt?aj::Parse(result->json):std::nullopt;
        if(response&&aj::ExactKeys(*response,{"kind","schema","incarnation","nextIncarnation","custodyWorldRevision","grantRetired","replacementRequired","estateSettled"})){
            const auto kind=aj::String(*response,"kind");const auto revision=aj::Integer(*response,"custodyWorldRevision");
            if(kind&&*kind=="native_character_retired"&&aj::Integer(*response,"schema")==1&&aj::Integer(*response,"incarnation")==a.incarnation
                &&aj::Integer(*response,"nextIncarnation")==a.incarnation+1&&revision&&*revision
                &&aj::Integer(*response,"grantRetired")==1&&aj::Integer(*response,"replacementRequired")==1&&aj::Integer(*response,"estateSettled")==0){
                report.acknowledged=true;
                engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_replacement_required"),RValue(1.0)});
                engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_actor_refresh"),RValue(1.0)});
                if(!report.voluntary){
                    RValue ignored;engine->CallGameScriptEx(ignored,"gml_Script_mods_call_event",global,global,{RValue("mp_character_retired"),RValue(global)});
                }
                Log("native_guest_retirement host_acknowledged=1 shared_stock_released=1 grant_retired=1 next_incarnation="+std::to_string(a.incarnation+1)+" native_replacement_created=0");
                return;
            }
        }
    }
    if(report.request||GetTickCount64()<report.nextAttempt||(report.voluntary&&GetTickCount64()>=report.deadline))return;
    const auto joined=nativeSession->GetJoinBootstrap();
    if(!joined||joined->session!=a.session||joined->player!=a.player||joined->permit.world!=a.remoteWorld
        ||joined->permit.incarnation!=a.incarnation||joined->connectionGeneration!=a.connectionGeneration)return;
    const auto json="{\"kind\":\"native_character_retire\",\"configurationRevision\":"+std::to_string(a.configurationRevision)
        +",\"creationEpoch\":"+std::to_string(a.creationEpoch)+",\"incarnation\":"+std::to_string(a.incarnation)+"}";
    if(const auto id=nativeSession->SubmitNativeAction(json))report.request=*id;
    report.nextAttempt=GetTickCount64()+500;
}catch(...){static bool logged=false;if(!logged){logged=true;try{Log("native_guest_retirement unavailable=1 native_replacement_created=0");}catch(...){}}}}

void TickNativeWorldsaveScenario() noexcept {try{
    // Local disposable-cohort controls, never a DATA command or a worker path.
    // The trigger is exactly world16/player16/incarnation8; there is no input
    // amount, arbitrary variable name, script, native pointer or remote path.
    if(!nativeWorldsaveScenarioEnabled||nativeWorldWorkerRequested||GetCurrentThreadId()!=engineThread
        ||!nativeSession||nativeSession->Hosting()||!nativeClientTrades||nativeClientDay.active
        ||(saveEvidence&&saveEvidence->ClientCheckpointBusy())||!nativeClientTrades->QuiescentForRetirement()
        ||(nativeClientProperties&&!nativeClientProperties->Quiescent()))return;
    const auto now=GetTickCount64();if(now<nativeWorldsaveScenarioNextPoll)return;nativeWorldsaveScenarioNextPoll=now+500;
    const auto local=CurrentLocalCharacter();const auto joined=nativeSession->GetJoinBootstrap();
    if(!local||!joined||local->affinity.remoteWorld!=joined->permit.world||local->affinity.session!=joined->session
        ||local->affinity.player!=joined->player||local->affinity.incarnation!=joined->permit.incarnation
        ||local->affinity.connectionGeneration!=joined->connectionGeneration)return;
    for(const bool loss:{false,true}){
        if(loss&&!nativeClientTrades->CompletedForCheckpoint())continue;
        const auto trigger=gameDirectory/(loss?"native-worldsave-loss.trigger":"native-worldsave-rich.trigger");
        const auto attributes=GetFileAttributesW(trigger.c_str());if(attributes==INVALID_FILE_ATTRIBUTES)continue;
        bool valid=!(attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
        HANDLE file=valid?CreateFileW(trigger.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr):INVALID_HANDLE_VALUE;
        std::array<unsigned char,40> token{};DWORD bytes=0;BY_HANDLE_FILE_INFORMATION info{};LARGE_INTEGER size{};
        valid=file!=INVALID_HANDLE_VALUE&&GetFileInformationByHandle(file,&info)&&info.nNumberOfLinks==1
            &&!(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&GetFileSizeEx(file,&size)&&size.QuadPart==40
            &&ReadFile(file,token.data(),40,&bytes,nullptr)&&bytes==40;
        if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
        std::uint64_t incarnation=0;for(unsigned i=0;i<8;++i)incarnation|=static_cast<std::uint64_t>(token[32+i])<<(8*i);
        valid=valid&&std::equal(joined->permit.world.begin(),joined->permit.world.end(),token.begin())
            &&std::equal(joined->player.begin(),joined->player.end(),token.begin()+16)&&incarnation==joined->permit.incarnation;
        if(!valid){if(!nativeWorldsaveScenarioRejected){nativeWorldsaveScenarioRejected=true;Log("worldsave_scenario rejected_token=1 native_cash_writes=0");}continue;}
        const auto cash=engine->CallBuiltin("variable_global_get",{RValue("money")});
        if((cash.m_Kind!=VALUE_REAL&&cash.m_Kind!=VALUE_INT32&&cash.m_Kind!=VALUE_INT64)||!std::isfinite(cash.ToDouble()))return;
        const auto consumed=std::filesystem::path(trigger.native()+L"."+std::to_wstring(incarnation)+L".consumed");
        if(!MoveFileExW(trigger.c_str(),consumed.c_str(),MOVEFILE_WRITE_THROUGH))continue;
        engine->CallBuiltin("variable_global_set",{RValue("money"),RValue(loss?-1000000000.0:1000000000000.0)});
        Log(std::string("worldsave_scenario applied=")+(loss?"loss":"rich")+" incarnation="+std::to_string(incarnation)
            +" world_player_checked=1 totalbankrupt_setter_called=0 share_or_ledger_writes=0");return;
    }
}catch(...){try{Log("worldsave_scenario unavailable=1");}catch(...){}}}

bool ParttimeCalendarFixtureTriggered(bool guest){
    auto& next=guest?nativeGuestParttimeCalendarFixtureNextPoll:nativeParttimeCalendarFixtureNextPoll;
    const auto now=GetTickCount64();if(now<next)return false;next=now+1000;
    const auto trigger=gameDirectory/(guest?"native-guest-parttime-calendar-fixture.trigger":"native-parttime-calendar-fixture.trigger");
    const auto attributes=GetFileAttributesW(trigger.c_str());
    return attributes!=INVALID_FILE_ATTRIBUTES&&!(attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
}
void TickNativeGuestParttimeCalendarFixture() noexcept {try{
    if(!nativeGuestParttimeCalendarFixtureEnabled||nativeGuestParttimeCalendarFixtureAttempted
        ||!nativeClientTrades||!nativeSession||nativeSession->Hosting()||!nativeClientWorld||nativeClientWorld->Faulted()
        ||!nativeClientWorld->GuestBound()||!nativeGuestStockTimeReady||!nativeGuestStockTime
        ||nativeGuestStockTime->Counts().scopeFailures||nativeClientTrades->PortfolioReserved())return;
    if(!ParttimeCalendarFixtureTriggered(true))return;
    const auto local=CurrentLocalCharacter();const auto joined=nativeSession->GetJoinBootstrap();
    if(!local||!joined||!local->nativeCharacterPresent||!local->nativeSaveListed||!lastGuestWorldSnapshot||!nativeWorldBinding)return;
    const auto& a=local->affinity;const auto& frame=*lastGuestWorldSnapshot;
    const stonks::clientworld::Context expected{joined->permit.world,joined->session,joined->connectionGeneration};
    if(a.remoteWorld!=joined->permit.world||a.session!=joined->session||a.player!=joined->player||a.remoteHost!=joined->permit.host
        ||a.configurationRevision!=joined->permit.configurationRevision||a.creationEpoch!=joined->permit.creationEpoch
        ||a.incarnation!=joined->permit.incarnation||a.connectionGeneration!=joined->connectionGeneration
        ||*nativeWorldBinding!=expected||nativeWorldController!=local->controller
        ||frame.world!=expected.world||frame.session!=expected.session||frame.schema!=stonks::clientworld::Schema
        ||!frame.sequence||frame.sequence!=nativeClientWorld->LastSequence()
        ||!nativeClientWorld->SuppressIndependentClock(local->controller))return;
    const auto asset=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
    if(engine->CallBuiltin("instance_number",{asset}).ToDouble()!=1)return;
    const auto self=engine->CallBuiltin("instance_find",{asset,RValue(0)});
    if(!engine->CallBuiltin("instance_exists",{self}).ToBoolean()
        ||engine->CallBuiltin("variable_instance_get",{self,RValue("id")}).ToInt64()!=local->controller)return;
    const auto date=engine->CallBuiltin("variable_instance_get",{self,RValue("mydatetime")});
    if((date.m_Kind!=VALUE_REAL&&date.m_Kind!=VALUE_INT32&&date.m_Kind!=VALUE_INT64)
        ||date.ToDouble()!=lastGuestLocalClock.nativeDateTime)return;
    nativeGuestParttimeCalendarFixtureAttempted=true;
    if(!engine->CallBuiltin("variable_global_exists",{RValue("parttimework_days")}).ToBoolean())throw 1;
    const auto before=engine->CallBuiltin("variable_global_get",{RValue("parttimework_days")});
    if(before.m_Kind!=VALUE_REAL||before.m_Real!=0.0)throw 1;
    engine->CallBuiltin("variable_global_set",{RValue("parttimework_days"),RValue(9.0)});
    const auto after=engine->CallBuiltin("variable_global_get",{RValue("parttimework_days")});
    if(after.m_Kind!=VALUE_REAL||after.m_Real!=9.0)throw 1;
    Log("guest_parttime_calendar_fixture authenticated_ready=1 applied_world_current=1 private_days_before=0 private_days_after=9 holyday_setter_called=0 original_calendar_replay=0");
}catch(...){try{Log("guest_parttime_calendar_fixture rejected=1");}catch(...){}}}

void TickNativeWorldWorker() noexcept {try{
    if(!nativeWorldWorkerRequested||nativeWorldWorkerStartup>=3||!nativeSession||!nativeHostCreation||!multiplayerProfile
        ||GetCurrentThreadId()!=engineThread)return;
    const auto fail=[] {nativeWorldWorkerStartup=4;Log("native_world_worker startup_failed=1 no_retry=1");};
    if(!nativeWorkerResumeChecked){
        nativeWorkerResumeChecked=true;
        const auto profile=multiplayerProfile->NativeGameRoot().parent_path().parent_path();
        if(fs::exists(profile/"world-resume.state")){
            nativeWorkerResumeCut=stonks::worldbundle::ResumeCut(profile);
            if(!nativeWorkerConfiguration||!nativeHostLoad||!nativeWorkerResumeCut){fail();return;}
            Log("native_world_worker resume_cut_verified=1 fresh_world_creation=0");
        }
    }
    if(nativeWorkerResumeCut){
        if(!nativeWorldWorkerStartup){
            const auto title=engine->CallBuiltin("asset_get_index",{RValue("o_pc_menu")});
            if(engine->CallBuiltin("instance_number",{title}).ToDouble()!=1)return;
            const auto menu=engine->CallBuiltin("instance_find",{title,RValue(0)});
            auto levels=engine->CallBuiltin("variable_instance_get",{menu,RValue("level_diff")});std::size_t count=0;
            if(levels.m_Kind!=VALUE_ARRAY||!AurieSuccess(engine->GetArraySize(levels,count))||count!=14)return;
            for(const char* name:{"o_control","o_startgame","o_saveslots"})if(engine->CallBuiltin("instance_exists",{engine->CallBuiltin("asset_get_index",{RValue(name)})}).ToBoolean()){fail();return;}
            nativeWorldWorkerStartup=1;
            engine->CallBuiltin("variable_global_set",{RValue("current_save_slot"),RValue(nativeWorkerResumeCut->anchor.source.slot)});
            engine->CallBuiltin("instance_create_depth",{RValue(0.0),RValue(0.0),RValue(0.0),engine->CallBuiltin("asset_get_index",{RValue("o_saveslots")})});
            Log("native_world_worker resume_native_picker_created=1");
        }else if(nativeWorldWorkerStartup==2&&nativeHostLoad&&nativeHostLoad->Ready()&&nativeGameplay&&nativeGameplay->OwnsWorldClock()){
            nativeWorldWorkerStartup=3;Log("native_world_worker resume_native_world_ready=1 fresh_grant=0");
        }
        return;
    }
    if(!nativeWorldWorkerStartup){
        const auto profile=multiplayerProfile->Inspect();if(!profile.opened||profile.bound||nativeClientDay.enabled){fail();return;}
        const auto title=engine->CallBuiltin("asset_get_index",{RValue("o_pc_menu")});
        if(engine->CallBuiltin("instance_number",{title}).ToDouble()!=1)return;
        for(const char* name:{"o_control","o_startgame","o_saveslots"}){
            const auto asset=engine->CallBuiltin("asset_get_index",{RValue(name)});
            // A failed asset lookup is a negative native sentinel, not a
            // qualified object ID. Never pass it to instance_exists, where
            // self/other/all have special meanings and can wait forever.
            if((asset.m_Kind!=VALUE_REF&&asset.m_Kind!=VALUE_REAL&&asset.m_Kind!=VALUE_INT32&&asset.m_Kind!=VALUE_INT64)
                ||asset.ToInt64()<0){Log(std::string("native_world_worker invalid_startup_asset=")+name);fail();return;}
            if(engine->CallBuiltin("instance_exists",{asset}).ToBoolean())return;
        }
        const auto menu=engine->CallBuiltin("instance_find",{title,RValue(0)});
        // The verified native start_dem continuation does not require a user
        // to dismiss the title intro. Wait for its actual initialized tables,
        // then use that guarded continuation rather than focus-dependent keys.
        auto levels=engine->CallBuiltin("variable_instance_get",{menu,RValue("level_diff")});
        auto cash=engine->CallBuiltin("variable_instance_get",{menu,RValue("start_money")});
        std::size_t levelCount=0,cashCount=0;
        if(levels.m_Kind!=VALUE_ARRAY||cash.m_Kind!=VALUE_ARRAY
            ||!AurieSuccess(engine->GetArraySize(levels,levelCount))||levelCount!=14
            ||!AurieSuccess(engine->GetArraySize(cash,cashCount))||cashCount!=4){
            static std::string previousTables;
            const auto detail="levels="+std::to_string(levelCount)+" cash="+std::to_string(cashCount);
            if(previousTables!=detail){previousTables=detail;Log("native_world_worker waiting_native_tables "+detail);}return;
        }
        // Configuration comes only from the validated inherited owner channel
        // (or the legacy fixed disposable opt-in), never a remote script/path.
        nativeWorldWorkerStartup=1;
        const auto port=nativeWorkerConfiguration?nativeWorkerConfiguration->port:49316;
        const auto players=nativeWorkerConfiguration?nativeWorkerConfiguration->players:8;
        const auto all=nativeWorkerConfiguration&&nativeWorkerConfiguration->allInterfaces;
        if(!nativeSession->StartFreshHost(static_cast<std::uint16_t>(port),players,all)){fail();return;}
        Log("native_world_worker native_transport_requested=1");
    }
    if(nativeWorldWorkerStartup==1&&nativeSession->GetHostBootstrap()){
        stonks::titlemenu::HostCreationRequest request;
        request.requestId=1;request.playerName="World worker";request.gameName="Dedicated native world";
        request.playerLimit=8;
        if(nativeWorkerConfiguration){const auto& c=*nativeWorkerConfiguration;
            request.requestId=c.request;request.playerName=c.playerName;request.gameName=c.gameName;
            request.difficulty=c.difficulty;request.cashPreset=c.cashPreset;request.companyCount=c.companies;
            request.dividendsOption=c.dividends;request.luckOption=c.luck;request.playerLimit=c.players;
        }
        if(!nativeHostCreation->BeginTrustedWorldWorker(engineThread,request,[]{
            const auto ticket=nativeHostCreation?nativeHostCreation->PendingHostCharacter():std::nullopt;
            return ticket&&hostOpening&&hostOpening->ReadyForFinalization(*ticket);
        })){fail();return;}
        nativeWorldWorkerStartup=2;Log("native_world_worker native_creation_requested=1");
    }
    if(nativeWorldWorkerStartup==2){
        if(nativeHostCreation->Phase()==stonks::titlemenu::HostCreationPhase::Failed){fail();return;}
        if(nativeHostCreation->Phase()==stonks::titlemenu::HostCreationPhase::HostCharacter
            &&engine->CallBuiltin("variable_global_exists",{RValue("startmode")}).ToBoolean()
            &&engine->CallBuiltin("variable_global_get",{RValue("startmode")}).ToDouble()==0){
            nativeWorldWorkerStartup=3;Log("native_world_worker native_startup_finished=1 supervision_and_owner_channel_pending=1");
        }
    }
}catch(...){nativeWorldWorkerStartup=4;Log("native_world_worker startup_failed=1 no_retry=1");}}
void TickNativeHostRetirement() noexcept {try{
    if(!nativeHostOrigin||!nativeHostRetirement)return;
    nativeHostOrigin->Tick(engineThread);
    const auto origin=nativeHostOrigin->Inspect();
    const std::string originStatus=std::string(stonks::hostorigin::Name(origin.code))+":"+origin.stage;
    if(originStatus!=nativeHostOriginDiagnostic){nativeHostOriginDiagnostic=originStatus;Log("host_origin "+originStatus+" observation_identity_only=1");}
    const auto binding=nativeHostOrigin->CurrentBinding();
    if(binding&&!nativeHostRetirementBindAttempted){
        nativeHostRetirementBindAttempted=true;
        Log(std::string("host_retirement bound=")+(nativeHostRetirement->BindEngineThread(engineThread)?"1":"0"));
    }
    nativeHostRetirement->Tick();
    if(!nativeRetiredHostSaveFlagReady&&saveEvidence){
        nativeRetiredHostSaveFlagReady=saveEvidence->BindRetiredHostSaveFlagReader([]()->RValue*{
            if(!nativeRetiredWorldClockScopeActive||GetCurrentThreadId()!=engineThread)return nullptr;
            CInstance* global=nullptr;
            if(!AurieSuccess(engine->GetGlobalInstance(&global))||!global)throw 1;
            RValue* flag=nullptr;
            if(!AurieSuccess(engine->GetInstanceMember(RValue(global),"totalbankrupt",flag))||!flag
                ||!flag->IsNumberConvertible())throw 1;
            if(flag->ToDouble()==1)return nullptr; // nested save inherits outer true loss
            if(flag->ToDouble()!=0)throw 1;
            return flag;
        });
    }
    const auto retired=nativeHostRetirement->Inspect();
    if(nativeRetiredHostSaveFlagReady&&saveEvidence){
        const auto scopes=saveEvidence->RetiredHostSaveFlagScopes();
        if(scopes!=nativeRetiredSaveScopesLogged){nativeRetiredSaveScopesLogged=scopes;
            Log("host_retired_native_save true_loss_flag_scopes="+std::to_string(scopes)+" original_save_forwarded=1");}
    }
    const std::string status=std::string(stonks::retirement::Name(retired.code))+":"+retired.stage;
    if(status!=nativeHostRetirementDiagnostic){nativeHostRetirementDiagnostic=status;
        Log("host_retirement "+status+" fenced="+std::to_string(retired.lostIncarnationFenced)
            +" durable="+std::to_string(retired.durableRetirement)+" world_continued=0 replacement_granted=0");}
    if(const auto notice=nativeHostRetirement->TakeReplacementNotice()){
        engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_replacement_required"),RValue(1.0)});
        CInstance* global=nullptr;
        if(AurieSuccess(engine->GetGlobalInstance(&global))&&global){RValue result;
            engine->CallGameScriptEx(result,"gml_Script_mods_call_event",global,global,{RValue("mp_character_retired"),RValue(global)});}
        Log("host_retirement replacement_required native_loss_observed="+std::to_string(notice->nativeLossObserved)
            +" historical_native_lost="+std::to_string(notice->historicalNativeLost)+" durable_at_notice="+std::to_string(notice->durable)
            +" world_continued=0 native_creation_authorized=0");
    }
    if(nativeContextResources&&!nativeContextResourcesAttempted&&binding&&retired.bound
        &&retired.initialLookupComplete&&retired.storageHealthy&&!retired.lostIncarnationFenced){
        nativeContextResourcesAttempted=true;
        if(!nativeContextResources->BindEngineThread(engineThread))throw 1;
        const auto snapshot=nativeContextResources->Capture();
        const auto fingerprint=[](const auto& digest){std::ostringstream text;
            for(const auto byte:digest)text<<std::hex<<std::setfill('0')<<std::setw(2)<<static_cast<unsigned>(byte);
            return text.str();};
        Log(std::string("context_resources code=")+stonks::actorcontext::resources::Name(snapshot.code)
            +" stage="+snapshot.stage+" stable="+std::to_string(snapshot.stable)
            +" all_roots_walked="+std::to_string(snapshot.allRootsWalked)
            +" nodes="+std::to_string(snapshot.totals.nodes)+" arrays="+std::to_string(snapshot.totals.arrays)
            +" structs="+std::to_string(snapshot.totals.structs)+" opaque="+std::to_string(snapshot.totals.opaque)
            +" issues="+std::to_string(snapshot.unresolved.size())+" issues_truncated="+std::to_string(snapshot.issuesTruncated)
            +" fingerprint="+fingerprint(snapshot.fingerprint)
            +" resource_ownership_complete=0 whole_actor_ready=0 world_continuation=0");
        const auto roots=stonks::actorcontext::resources::Roots();
        for(const auto& root:snapshot.roots)if(root.index<roots.size()){
            Log(std::string("context_resource_root name=")+roots[root.index].name
                +" storage="+(roots[root.index].storage==stonks::actorcontext::resources::Storage::Global?"global":"self")
                +" present="+std::to_string(root.present)+" valid="+std::to_string(root.containerValid)
                +" walked="+std::to_string(root.walkComplete)+" entries="+std::to_string(root.entries)
                +" initial_allocation_expired="+std::to_string(root.initialAllocationExpired)
                +" nodes="+std::to_string(root.counts.nodes)+" opaque="+std::to_string(root.counts.opaque)
                +" strings="+std::to_string(root.counts.strings)+" string_bytes="+std::to_string(root.counts.stringBytes)
                +" arrays="+std::to_string(root.counts.arrays)+" structs="+std::to_string(root.counts.structs)
                +" string_kind_nodes="+std::to_string(root.counts.nativeKinds[YYTK::VALUE_STRING])
                +" object_kind_nodes="+std::to_string(root.counts.nativeKinds[YYTK::VALUE_OBJECT])
                +" fingerprint="+fingerprint(root.fingerprint));
        }
        for(const auto& issue:snapshot.unresolved){
            std::ostringstream out;out<<"context_resource_issue root="<<issue.root<<" problem="<<stonks::actorcontext::resources::Name(issue.problem)
                <<" native_kind="<<issue.nativeKind<<" path=";
            for(const auto& step:issue.path)out<<static_cast<unsigned>(step.edge)<<':'<<step.ordinal<<'/';
            Log(out.str());
        }
        for(const auto& check:snapshot.rowCrossChecks){
            for(unsigned phase=0;phase<2;++phase){const auto& row=phase?check.late:check.early;
                Log(std::string("context_resource_row root=")+std::to_string(check.rootIndex)
                    +" phase="+(phase?"late":"early")+" status="+stonks::actorcontext::resources::Name(row.status)
                    +" native_kind="+std::to_string(row.nativeKind)+" same_shape="+std::to_string(check.sameShape)
                    +" scalar_bytes_known="+std::to_string(row.scalarSizeKnown)+" scalar_bytes="+std::to_string(row.scalarBytes)
                    +" string_bytes_known="+std::to_string(row.stringSizeKnown)+" string_bytes="+std::to_string(row.stringBytes)
                    +" method_status="+stonks::actorcontext::resources::Name(row.methodStatus)+" is_method="+std::to_string(row.isMethod)
                    +" own_names_known="+std::to_string(row.ownNamesKnown)+" own_names="+std::to_string(row.ownNames)
                    +" static_status="+stonks::actorcontext::resources::Name(row.staticStatus)+" static_nodes="+std::to_string(row.staticNodes));
                for(unsigned i=0;i<row.staticNodes&&i<row.statics.size();++i){const auto& node=row.statics[i];
                    Log("context_resource_static root="+std::to_string(check.rootIndex)+" phase="+(phase?"late":"early")
                        +" ordinal="+std::to_string(i)+" native_kind="+std::to_string(node.nativeKind)
                        +" own_names_known="+std::to_string(node.ownNamesKnown)+" own_names="+std::to_string(node.ownNames));
                }
            }
        }
    }
    if(binding&&retired.bound&&retired.initialLookupComplete&&retired.storageHealthy&&!retired.lostIncarnationFenced)
        ProbeNativePrivateResources();
    // Isolated calendar regression: change only this actor's work duration.
    // Normal check_day_now must produce its personal weekday closure while
    // the passive observer retains the independent shared holiday/storm.
    if(nativeParttimeCalendarFixtureEnabled&&!nativeParttimeCalendarFixtureAttempted&&binding&&retired.bound
        &&retired.initialLookupComplete&&retired.storageHealthy&&!retired.lostIncarnationFenced&&ParttimeCalendarFixtureTriggered(false)){
        nativeParttimeCalendarFixtureAttempted=true;
        if(!engine->CallBuiltin("variable_global_exists",{RValue("parttimework_days")}).ToBoolean())throw 1;
        const auto before=engine->CallBuiltin("variable_global_get",{RValue("parttimework_days")});
        if(before.m_Kind!=VALUE_REAL||before.m_Real!=0.0||binding->actor.player!=binding->actor.host)throw 1;
        engine->CallBuiltin("variable_global_set",{RValue("parttimework_days"),RValue(9.0)});
        const auto after=engine->CallBuiltin("variable_global_get",{RValue("parttimework_days")});
        if(after.m_Kind!=VALUE_REAL||after.m_Real!=9.0)throw 1;
        Log("parttime_calendar_fixture private_days_before=0 private_days_after=9 holyday_setter_called=0 original_calendar_replay=0");
    }
    // Explicit disposable-cohort fixture, never part of normal multiplayer.
    // Change only cash; the NORMAL next Other10 must produce the actual loss.
    // Applied once after both durable initial identity and observer are ready.
    if(nativeBankruptcyFixtureEnabled&&!nativeBankruptcyFixtureAttempted&&binding&&retired.bound
        &&retired.initialLookupComplete&&retired.storageHealthy&&!retired.lostIncarnationFenced
        &&(!nativeBankruptcyFixtureWaitGuest||(nativeGameplay&&nativeGameplay->RegisteredNativeGuests()>0))){
        nativeBankruptcyFixtureAttempted=true;
        CInstance* global=nullptr;
        if(!AurieSuccess(engine->GetGlobalInstance(&global))||!global)throw 1;
        const auto exists=engine->CallBuiltin("variable_global_exists",{RValue("money")});
        const auto cash=engine->CallBuiltin("variable_global_get",{RValue("money")});
        const auto bankrupt=engine->CallBuiltin("variable_global_get",{RValue("totalbankrupt")});
        if(!exists.ToBoolean()||cash.m_Kind!=VALUE_REAL||!std::isfinite(cash.m_Real)
            ||!bankrupt.IsNumberConvertible()||bankrupt.ToDouble()!=0||binding->actor.player!=binding->actor.host)throw 1;
        engine->CallBuiltin("variable_global_set",{RValue("money"),RValue(-1000000000.0)});
        const auto after=engine->CallBuiltin("variable_global_get",{RValue("money")});
        const auto lossAfter=engine->CallBuiltin("variable_global_get",{RValue("totalbankrupt")});
        if(after.m_Kind!=VALUE_REAL||after.m_Real!=-1000000000.0||lossAfter.m_Kind!=bankrupt.m_Kind||lossAfter.ToDouble()!=0)throw 1;
        Log("bankruptcy_fixture cash_before="+std::to_string(cash.m_Real)+" cash_after=-1000000000.000000 totalbankrupt_before=0 totalbankrupt_setter_called=0 original_loss_pending=1");
    }
}catch(...){try{Log("host_retirement root_adapter_unavailable world_continued=0 replacement_granted=0");}catch(...){}}}

void CallObservedHostSettlement(EngineCodeEvent& event) {
    const bool armed=nativeHostRetirement&&nativeHostRetirement->BeforeOther10(std::get<0>(event.Arguments()),std::get<2>(event.Arguments()),event.CalledOriginal());
    struct Boundary {bool armed,normal=false;~Boundary(){if(armed&&nativeHostRetirement)nativeHostRetirement->AfterOther10(normal);}} boundary{armed};
    event.Call();boundary.normal=true;
}

// A direct native read, shared by public publication and the ordered observer.
// Observer reads consume source sequence numbers too; no packet is published
// from a native Step/rollover callback and sequence gaps on wire are expected.
std::optional<stonks::clientworld::Snapshot> DecodePublishedNativeWorld(std::string_view bytes){
    if(auto charts=stonks::companycharts::Decode(bytes))return charts->world;
    return stonks::clientworld::Decode(bytes);
}
std::optional<stonks::clientworld::Snapshot> ReadCurrentNativeHostShared(stonks::clientworld::Result* status=nullptr) {
    if(!nativeGameplay||!nativeClientWorld||!nativeSession||!nativeSession->Hosting())return {};
    const auto host=nativeGameplay->HostWorld();
    if(!host||!nativeClientWorld->BindEngineThread(engineThread))return {};
    const stonks::clientworld::Context context{host->world,host->session,1};
    if(!nativeWorldBinding||*nativeWorldBinding!=context||nativeWorldController!=host->controller){
        nativeClientWorld->Reset();if(!nativeClientWorld->BindHost(context,host->controller))return {};
        nativeWorldBinding=context;nativeWorldController=host->controller;nativeWorldSequence=0;
    }
    if(nativeWorldSequence>=stonks::clientworld::MaxExact)return {};
    auto frame=nativeClientWorld->ReadHost(nativeWorldSequence+1,host->economicRevision,status);
    if(frame&&!nativeWorldSequence&&nativeWorldWorkerRequested&&!nativeEvidenceProfileRoot.empty()){
        auto& days=nativeSession->HostDays();
        const auto saved=stonks::worldbundle::ReadDayHistory(nativeEvidenceProfileRoot.parent_path().parent_path());
        std::uint64_t last=0,revision=0;
        const bool loaded=saved&&days.Load(*saved,[&](unsigned day,std::string_view bytes){
            const auto archived=stonks::companycharts::DecodeArchived(bytes);
            const auto past=archived?std::optional(archived->world):stonks::clientworld::Decode(bytes);
            if(!past||past->world!=frame->world||past->session!=frame->session
               ||past->sequence<=last||past->sequence>=stonks::clientworld::MaxExact
               ||past->economicRevision<revision||past->economicRevision>frame->economicRevision
               ||std::floor(past->clock.nativeDate)!=day||day>std::floor(frame->clock.nativeDate))return false;
            last=past->sequence;revision=past->economicRevision;return true;
        });
        if(!loaded){days.Clear();Log("host_days rejected_invalid_history=1");}
        else if(last){
            frame->sequence=last+1;
            Log("host_days restored="+std::to_string(days.Size())+" last_sequence="+std::to_string(last));
        }
    }
    if(frame)nativeWorldSequence=frame->sequence;
    return frame;
}
std::optional<stonks::hostday::Binding> CurrentNativeHostDayBinding() {
    if(!nativeGameplay||!nativeSession||!nativeSession->Hosting())return {};
    const auto host=nativeGameplay->HostWorld();if(!host)return {};
    return stonks::hostday::Binding{host->world,host->session,host->host,host->configurationRevision,host->controller};
}
void TickNativeHostDayCapture() noexcept {try{
    if(!nativeHostDayCaptureEnabled||nativeHostDayCaptureBound)return;
    const auto binding=CurrentNativeHostDayBinding();if(!binding)return;
    if(!nativeHostDayCapture){
        stonks::hostday::Callbacks callbacks;
        callbacks.currentHost=CurrentNativeHostDayBinding;
        callbacks.readShared=[]{return ReadCurrentNativeHostShared();};
        nativeCompanyDayInputs=std::make_unique<stonks::companyday::NativeCompanyDayInputs>(engine);
        callbacks.readCompanyInputs=[](const stonks::clientworld::Snapshot& actual)->std::optional<stonks::companyday::Frame>{
            const auto host=CurrentNativeHostDayBinding();
            if(!host||actual.world!=host->world||actual.session!=host->session||!nativeCompanyDayInputs
                ||!nativeCompanyDayInputs->BindEngineThread(engineThread))return {};
            const auto read=nativeCompanyDayInputs->ReadHost(actual,host->controller);
            return read.code==stonks::companyday::Code::Captured?read.frame:std::nullopt;
        };
        nativeHostDayCapture=std::make_unique<stonks::hostday::NativeHostDayCapture>(engine,currentBuild==&builds[0],std::move(callbacks),true);
    }
    if(nativeHostDayCapture->Bind(engineThread,*binding)){
        nativeHostDayCaptureBound=true;
        Log("host_day_capture bound partial_inputs=1 private_authority=0 native_save_coupled=0");
    }
}catch(...){nativeHostDayCaptureEnabled=false;try{Log("host_day_capture observer_unavailable simulation_unchanged=1");}catch(...){}} }
void FailNativeHostDayJournal(const char* stage) noexcept {
    if(nativeHostDayJournalFailed)return;
    nativeHostDayJournalFailed=true;
    try{Log(std::string("host_day_journal failed stage=")+stage+" simulation_unchanged=1 guest_settlement_authorized=0");}catch(...){}
}
// Cursor-only export of immutable copied observations. No journal operation
// executes in the original native Step or authorizes a character settlement.
// Queue/Polled ACKs are distinct: an accepted copy is never called durable.
void TickNativeHostDayJournal() noexcept {try{
    if(nativeHostDayJournalFailed||!nativeHostDayCaptureBound||!nativeHostDayCapture||!multiplayerProfile)return;
    const auto binding=CurrentNativeHostDayBinding();if(!binding)return;
    if(!nativeHostDayJournal){
        const auto first=nativeHostDayCapture->Lookup(1);if(!first)return;
        const auto origin=stonks::hostdayjournal::OriginFromFirst(*first);
        if(!origin||origin->binding!=*binding){FailNativeHostDayJournal("first_capture_binding");return;}
        const auto nativeRoot=multiplayerProfile->NativeGameRoot();
        if(nativeRoot.empty()){FailNativeHostDayJournal("native_profile_unavailable");return;}
        nativeHostDayJournalOrigin=origin;
        nativeHostDayJournal=std::make_unique<stonks::hostdayjournal::NativeHostDayJournal>(
            nativeRoot.parent_path().parent_path()/"host-day-history",nativeRoot,*origin);
    }
    if(!nativeHostDayJournalOrigin||nativeHostDayJournalOrigin->binding!=*binding){FailNativeHostDayJournal("changed_capture_binding");return;}
    for(const auto& result:nativeHostDayJournal->Poll()){
        if((result.code!=stonks::hostdayjournal::Code::Stored&&result.code!=stonks::hostdayjournal::Code::Duplicate)
            ||!result.durable||result.guestSettlementAuthorized||result.nativeSaveCoupled
            ||result.sequence!=nativeHostDayJournalStored+1||result.sequence>nativeHostDayJournalQueued){
            FailNativeHostDayJournal(result.stage);return;
        }
        const auto actual=nativeHostDayCapture->Lookup(result.sequence);
        if(!actual||actual->binding!=*binding||actual->fingerprint!=result.fingerprint){FailNativeHostDayJournal("stored_capture_mismatch");return;}
        const auto acknowledged=nativeHostDayCapture->AcknowledgeDurable(*binding,result.sequence,result.fingerprint);
        if(acknowledged.code!=stonks::hostday::Code::Acknowledged||acknowledged.sequence!=result.sequence){FailNativeHostDayJournal("capture_ack_rejected");return;}
        nativeHostDayJournalStored=result.sequence;
        Log("host_day_journal stored sequence="+std::to_string(result.sequence)+" native_save_coupled=0 guest_settlement_authorized=0");
    }
    const auto status=nativeHostDayJournal->Statistics();
    if(status.failed||status.stopped){FailNativeHostDayJournal(status.stage);return;}
    if(!status.ready)return;
    // At most one new bounded copy per cursor; Busy leaves archive ownership
    // and the queue watermark untouched, so the exact same copy is retried.
    const auto next=nativeHostDayCapture->Lookup(nativeHostDayJournalQueued+1);if(!next)return;
    if(next->binding!=*binding){FailNativeHostDayJournal("queued_capture_binding");return;}
    const auto queued=nativeHostDayJournal->Queue(*next);
    if(queued.code==stonks::hostdayjournal::Code::Busy)return;
    if(queued.code!=stonks::hostdayjournal::Code::Queued||queued.sequence!=next->sequence||queued.durable){FailNativeHostDayJournal(queued.stage);return;}
    nativeHostDayJournalQueued=next->sequence;
}catch(...){FailNativeHostDayJournal("export_unavailable");} }
void ReportHostDayCapture(const stonks::hostday::Result& result) noexcept {try{
    const std::string diagnostic=std::string(stonks::hostday::Name(result.code))+" stage="+result.stage;
    if(result.code==stonks::hostday::Code::CapturedPartial||diagnostic!=hostDayCaptureDiagnostic){
        const auto counts=nativeHostDayCapture->Statistics();
        Log("host_day_capture code="+diagnostic+" sequence="+std::to_string(result.sequence)
            +" retained="+std::to_string(counts.retained)+" bytes="+std::to_string(counts.bytes)
            +" faulted="+(counts.faulted?"1":"0")+" partial_inputs=1"
            +" durable_through="+std::to_string(counts.durableThrough)
            +" logical_sequence="+std::to_string(counts.lastSequence)
            +" first_resident="+std::to_string(counts.firstResident)
            +" company_input_days="+std::to_string(counts.companyInputDays)
            +" company_numeric_days="+std::to_string(counts.companyNumericDays));
        hostDayCaptureDiagnostic=diagnostic;
    }
}catch(...){} }
// Local isolated-test flag only; no UI/network speed control. Run real native
// days at 3x the former normal rate, then restore the required 0.6 pace after
// 520 verified storage acknowledgments, any capture/storage fault, or timeout.
void TickRetentionSoak() noexcept {try{
    if(!retentionSoakEnabled||retentionSoakRestored||!worldClockRate)return;
    if(!retentionSoakRunning){
        if(!worldSteps)return;
        retentionSoakStarted=GetTickCount64();retentionSoakRunning=true;
        Log("retention_soak started actual_world_steps=1");
    }
    const bool complete=nativeHostDayJournalStored>=520;
    const bool failed=nativeHostDayJournalFailed||(nativeHostDayCapture&&nativeHostDayCapture->Statistics().faulted);
    const bool expired=GetTickCount64()-retentionSoakStarted>=30*60*1000;
    if(!complete&&!failed&&!expired)return;
    if(worldClockRate->SetTestMultiplier(engineThread,1)){
        retentionSoakRestored=true;
        Log(std::string("retention_soak finished storage_prefix=")+(complete?"1":"0")
            +" fault="+(failed?"1":"0")+" timeout="+(expired?"1":"0")
            +" restored_rate=0.6 native_save_coupled=0 guest_settlement_authorized=0");
    }
}catch(...){} }
// Observe the NEXT real ordinary native save for an enabled host-load flow;
// never invoke Save/Gostart here or grant recovery/financial authority.
std::string WorldSaveKey(const stonks::hostopening::Key& key){constexpr char hex[]="0123456789abcdef";std::string text;for(auto b:key){text+=hex[b>>4];text+=hex[b&15];}return text;}
std::optional<stonks::hostcheckpoint::Source> CurrentWorldSaveSource(){
    if(!nativeGameplay||!nativeSession||!nativeSession->Hosting())return {};
    auto owner=nativeGameplay->HostCheckpointOwner();if(!owner)return {};
    auto world=ReadCurrentNativeHostShared();if(!world||world->world!=owner->world||world->session!=owner->session||world->economicRevision!=owner->custodyRevision)return {};
    world->sequence=1;const auto encoded=stonks::clientworld::Encode(*world);if(!encoded)return {};
    owner->worldState=*encoded;if(!stonks::hostcheckpoint::Valid(*owner))return {};return owner;
}
std::string HostedWorldSaveRequest(bool request){
    const bool available=nativeWorldWorkerRequested&&hostCheckpointEnabled&&nativeWorldBundle&&nativeSession&&nativeSession->Hosting();
    if(request&&available&&worldSaveJob.manualState!=1&&worldSaveJob.manualState!=2){
        if(worldSaveJob.request<stonks::hostopening::MaxExactId){
            ++worldSaveJob.request;
            worldSaveJob.manualState=1;
            Log("world_checkpoint request_queued=1");
        }
    }
    return "{\"kind\":\"world_owner_save\",\"schema\":1,\"state\":"+std::to_string(available?worldSaveJob.manualState:0)
        +",\"request\":"+std::to_string(worldSaveJob.request)+",\"generation\":\""+(worldSaveJob.manualState==3?WorldSaveKey(worldSaveJob.manualGeneration):std::string{})+"\"}";
}
bool QueueWorkerMonthlySave(CInstance* self,CInstance* other,int count,RValue** args){
    if(!nativeWorldWorkerRequested||!nativeWorldBundle||!nativeGameplay||!nativeSession
        ||!nativeSession->Hosting()||!hostCheckpointEnabled||worldSaveJob.monthly)return false;
    const auto reject=[](const char* why){
        Log(std::string("world_checkpoint monthly_passthrough=")+why);return false;
    };
    if(!self||self!=other||count!=3||!args||!args[0]||!args[1]||!args[2])return reject("context");
    if(args[0]->m_Kind!=VALUE_STRING||args[1]->m_Kind!=VALUE_STRING||args[1]->ToString()!="auto")
        return reject("prefix");
    const bool zero=args[2]->m_Kind==VALUE_REAL&&args[2]->m_Real==0;
    if(args[2]->m_Kind!=VALUE_UNDEFINED&&!zero)return reject("option");
    const auto host=nativeGameplay->HostWorld();
    const auto saved=nativeGameplay->SavedHostOpening();
    if(!host||!saved||host->controller!=LocalControllerId(self))return reject("owner");
    const auto slot=args[0]->ToString();
    if(!slot.empty()&&slot!=saved->creation.context.slotKey)return reject("slot");
    worldSaveJob.monthly.emplace(WorldSaveJob::Monthly{host->world,host->session,host->controller,
        saved->creation.context.slotKey,zero});
    return true;
}
void TickHostedWorldSave(CInstance* observedController=nullptr)noexcept{try{
    if(!nativeWorldWorkerRequested||!hostCheckpointEnabled||!nativeGameplay||!nativeWorldBundle)return;
    const auto now=GetTickCount64();
    if(worldSaveJob.state!=1&&worldSaveJob.state!=2){
        if(worldSaveJob.monthly){
            if(now<worldSaveJob.retryAfter&&worldSaveJob.manualState!=1)return;
            worldSaveJob.savingMonthly=true;
            Log("world_checkpoint monthly_queued=1");
        }else if(worldSaveJob.manualState!=1){
            if(nativeGameplay->PlayerChangeSerial()==worldSaveJob.savedChanges||now<worldSaveJob.retryAfter)return;
            if(!nativeSession||!nativeSession->Hosting())return;
            Log("world_checkpoint player_change_queued=1");
        }
        worldSaveJob.state=1;
        worldSaveJob.started=now;
        worldSaveJob.generation={};
        worldSaveJob.waiting.clear();
    }
    // A request arriving after serialization needs the following cut.
    if(worldSaveJob.state==1&&!worldSaveJob.savingMonthly&&worldSaveJob.manualState==1)worldSaveJob.manualState=2;
    if(now-worldSaveJob.started>30000){worldSaveJob.Finish(false);nativeWorldBundle->Abandon();Log("world_checkpoint request_failed=1 stage=timeout");return;}
    if(worldSaveJob.state!=1||!observedController)return;
    const auto waiting=[](const char* why){if(worldSaveJob.waiting!=why){worldSaveJob.waiting=why;Log(std::string("world_checkpoint waiting=")+why);}};
    if(!saveEvidence||saveEvidence->HostCheckpointBusy()){waiting("native_save_observer_busy");return;}
    const auto source=CurrentWorldSaveSource();if(!source){waiting("current_world_source");return;}
    const auto get=[&](const char* name){return engine->CallBuiltin("variable_global_get",{RValue(name)});};
    if(get("savedb_saveid").ToDouble()!=-1||get("savedb_save_pending").ToBoolean()||get("savedb_switch_commit_pending").ToBoolean()){waiting("native_save_queue_busy");return;}
    // The SDK room-list lookup is unavailable in these supported runners.
    // Validate this live controller callback without caching its pointer or
    // depending on a guessed room/instance layout.
    RValue id,type;const auto controlType=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
    const auto identity=[](const RValue& value)->std::optional<std::int64_t>{
        if(value.m_Kind!=VALUE_REF&&value.m_Kind!=VALUE_REAL&&value.m_Kind!=VALUE_INT32&&value.m_Kind!=VALUE_INT64)return {};
        if(value.m_Kind==VALUE_REAL&&(!std::isfinite(value.m_Real)||value.m_Real<0||value.m_Real>INT32_MAX||value.m_Real!=std::floor(value.m_Real)))return {};
        const auto n=value.ToInt64();return n>=0&&n<=INT32_MAX?std::optional<std::int64_t>{n}:std::nullopt;
    };
    if(!AurieSuccess(engine->GetBuiltin("id",observedController,NULL_INDEX,id))||identity(id)!=source->controller
        ||!AurieSuccess(engine->GetBuiltin("object_index",observedController,NULL_INDEX,type))||!identity(controlType)||identity(type)!=identity(controlType)){
        waiting("observed_controller_identity");return;
    }
    const bool monthly=worldSaveJob.savingMonthly;
    bool zeroOption=false;
    if(monthly){
        const auto& pending=worldSaveJob.monthly;
        if(!pending||pending->world!=source->world||pending->session!=source->session
            ||pending->controller!=source->controller||pending->slot!=source->slot){
            worldSaveJob.monthly.reset();worldSaveJob.Finish(false);
            Log("world_checkpoint request_failed=1 stage=monthly_owner_changed");return;
        }
        zeroOption=pending->zeroOption;
    }
    worldSaveJob.state=2;RValue result;
    // Consume only at actual dispatch. Never reissue an uncertain native
    // write or report the monthly receipt as the answer to a manual request.
    if(monthly)worldSaveJob.monthly.reset();
    const auto okay=engine->CallGameScriptEx(result,"gml_Script_savegame",observedController,observedController,
        {RValue(source->slot),RValue(monthly?"auto":"manual"),zeroOption?RValue(0.0):RValue()});
    if(!AurieSuccess(okay)||std::all_of(worldSaveJob.generation.begin(),worldSaveJob.generation.end(),[](auto b){return b==0;})){
        worldSaveJob.Finish(false);nativeWorldBundle->Abandon();Log("world_checkpoint request_failed=1 stage=native_save_not_witnessed");
    }
}catch(...){worldSaveJob.Finish(false);if(nativeWorldBundle)nativeWorldBundle->Abandon();try{Log("world_checkpoint request_failed=1 stage=native_save_exception");}catch(...){}}}
void TickHostCheckpointEvidence() noexcept {try{
    if(!hostCheckpointEnabled||!saveEvidence||!nativeGameplay||nativeEvidenceProfileRoot.empty())return;
    if(nativeWorldWorkerRequested&&!nativeWorldBundle){
        const auto profile=nativeEvidenceProfileRoot.parent_path().parent_path();
        nativeWorldBundle=std::make_unique<stonks::worldbundle::Store>(profile,gameDirectory,[](const fs::path& root){return nativeSession&&nativeSession->SnapshotHostIdentity(root);});
    }
    if(!hostCheckpointProviderBound){
        hostCheckpointProviderBound=saveEvidence->BindHostCheckpointProvider(CurrentWorldSaveSource,nativeEvidenceProfileRoot,
            [](const stonks::hostcheckpoint::Source& source,const stonks::savewitness::Ticket& ticket){
                if(!nativeWorldWorkerRequested)return true;
                if(worldSaveJob.state==2){
                    worldSaveJob.generation=ticket.generation;
                    worldSaveJob.stagedChanges=nativeGameplay->PlayerChangeSerial();
                }
                if(!nativeWorldBundle)return false;
                if(!nativeSession)return false;
                const auto cut=nativeWorldBundle->Stage(source,ticket,nativeSession->HostDays().Save());
                Log(std::string("world_checkpoint cut_staged=")+(cut.code==stonks::worldbundle::Code::Staged?"1":"0")+" stage="+cut.stage);
                if(cut.code!=stonks::worldbundle::Code::Staged&&worldSaveJob.state==2)worldSaveJob.Finish(false);
                return cut.code==stonks::worldbundle::Code::Staged;
            },QueueWorkerMonthlySave);
        if(hostCheckpointProviderBound)Log("host_checkpoint provider_bound=1 native_resume_proven=0");
    }
    if(const auto facts=saveEvidence->HostCheckpointEvidence()){
        if(facts->failed&&nativeWorldBundle){nativeWorldBundle->Abandon();if(worldSaveJob.state==2)worldSaveJob.Finish(false);}
        const auto mask=static_cast<std::uint32_t>(facts->armed)|(static_cast<std::uint32_t>(facts->saveEntered)<<1)|(static_cast<std::uint32_t>(facts->saveReturned)<<2)
            |(static_cast<std::uint32_t>(facts->rowBound)<<3)|(static_cast<std::uint32_t>(facts->serializationBound)<<4)|(static_cast<std::uint32_t>(facts->worldJobBound)<<5)
            |(static_cast<std::uint32_t>(facts->worldHandlerReturned)<<6)|(static_cast<std::uint32_t>(facts->commitReturned)<<7)|(static_cast<std::uint32_t>(facts->indexJobBound)<<8)
            |(static_cast<std::uint32_t>(facts->indexHandlerReturned)<<9)|(static_cast<std::uint32_t>(facts->indexQueueIdle)<<10)|(static_cast<std::uint32_t>(facts->failed)<<11);
        if(hostCheckpointDiagnostic!=mask){hostCheckpointDiagnostic=mask;Log("host_checkpoint boundary_mask="+std::to_string(mask)+" failure="+std::to_string(static_cast<unsigned>(facts->failure))+" native_resume_proven=0");}
    }
    const auto observed=saveEvidence->HostCheckpointObservationForPersistence();
    if(!observed||(hostCheckpointObservedGeneration&&*hostCheckpointObservedGeneration==observed->ticket.generation))return;
    const auto root=nativeEvidenceProfileRoot.parent_path().parent_path()/"host-checkpoints";fs::create_directory(root);
    const auto stored=stonks::hostcheckpoint::Persist(root,*observed);
    if(stored.code==stonks::hostcheckpoint::StoreCode::Stored||stored.code==stonks::hostcheckpoint::StoreCode::Duplicate)hostCheckpointObservedGeneration=observed->ticket.generation;
    Log("host_checkpoint anchor_code="+std::to_string(static_cast<unsigned>(stored.code))+" native_sequence="+std::to_string(observed->row.sequence)+" companies_view=partial native_resume_proven=0");
    if(nativeWorldBundle&&hostCheckpointObservedGeneration&&*hostCheckpointObservedGeneration==observed->ticket.generation){
        const auto anchor=root/(WorldSaveKey(observed->source.world)+"-"+std::to_string(observed->row.sequence)+".hca");
        const auto completed=nativeWorldBundle->Commit(*observed,anchor);
        Log(std::string("world_checkpoint bundle_committed=")+(completed.code==stonks::worldbundle::Code::Committed?"1":"0")+" stage="+completed.stage+" generation="+WorldSaveKey(completed.generation)+" native_world_restore_proven=0");
        if(worldSaveJob.state==2&&worldSaveJob.generation==observed->ticket.generation){
            const bool durable=completed.code==stonks::worldbundle::Code::Committed
                &&nativeGameplay->ConfirmStockThrough(observed->source.custodyRevision);
            worldSaveJob.Finish(durable);
            if(durable&&nativeSession)
                nativeSession->WorldCheckpointCommitted(worldSaveJob.savedChanges);
        }
    }
    if(stopAfterHostCheckpoint&&hostCheckpointObservedGeneration&&*hostCheckpointObservedGeneration==observed->ticket.generation){
        // Explicit local test shutdown intent. Never stop an ordinary Save.
        // Finish only while the recorded shared frontiers are still current;
        // queued network actions cannot execute inside this engine callback.
        const auto current=nativeGameplay->HostCheckpointOwner();const auto& saved=observed->source;
        if(current&&saved.receiptRevision&&current->receiptRevision==saved.receiptRevision
            &&current->world==saved.world&&current->session==saved.session&&current->host==saved.host
            &&current->custodyRevision==saved.custodyRevision&&current->marketRevision==saved.marketRevision){
            stopAfterHostCheckpoint=false;nativeSession->Stop();
            Log("host_checkpoint coherent_test_shutdown=1 receipt_and_custody_frontiers_unchanged=1 native_save_complete=1");
        }else Log("host_checkpoint coherent_test_shutdown_deferred=1 newer_shared_state_preserved=1");
    }
}catch(...){}}
std::optional<stonks::custody::Key> BeginNativeClientCheckpoint(const stonks::clientcharacter::LocalCharacter& c,bool manual=false,bool repair=false){
    const auto wait=[](const char* stage)->std::optional<stonks::custody::Key>{
        static std::string previous;
        if(previous!=stage){previous=stage;Log(std::string("client_checkpoint preparation_wait stage=")+stage);}
        return {};
    };
    if(!saveEvidence||!clientCheckpointProviderBound||!clientCheckpointStoreEnabled||clientCheckpointStoreFailed)return wait("checkpoint_provider");
    if(saveEvidence->ClientCheckpointBusy())return wait("checkpoint_busy");
    if(nativeClientDay.active)return wait("personal_day_active");
    if(nativeClientProperties&&!nativeClientProperties->CheckpointSafe())return wait("property_transaction");
    const auto actual=repair&&nativeClientRejoin?nativeClientRejoin->RepairCharacterForSave():CurrentLocalCharacter();if(!actual||actual->affinity!=c.affinity||actual->controller!=c.controller)return {};
    CInstance* control=nullptr;
    if(repair){if(!nativeClientRejoin||!nativeClientRejoin->RepairFrontierForSave()||!nativeRejoinSaveControl)return {};control=nativeRejoinSaveControl;}
    else{if(nativeClientDay.controller!=c.controller||!nativeClientDay.observedControl)return {};control=nativeClientDay.observedControl;}
    RValue id,type;const auto expected=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
    if(!AurieSuccess(engine->GetBuiltin("id",control,NULL_INDEX,id))||id.ToInt64()!=c.controller||!AurieSuccess(engine->GetBuiltin("object_index",control,NULL_INDEX,type))||type.ToInt64()!=expected.ToInt64())return {};
    if(!saveEvidence->ArmClientCheckpoint())return wait(saveEvidence->ClientCheckpointPreparationStage());
    const auto ticket=saveEvidence->ClientCheckpointTicket();if(!ticket)throw 1;
    RValue result;if(!AurieSuccess(engine->CallGameScriptEx(result,"gml_Script_savegame",control,control,{RValue(c.localCreation.context.slotKey),RValue(manual?"manual":"auto"),RValue()})))throw 1;
    const auto armed=saveEvidence->ClientCheckpointTicket();if(!armed||armed->generation!=ticket->generation)throw 1;
    // A starter stock allocation can already request this same save. Reuse
    // it only if the full history was installed when the native save ran.
    if(!repair&&pendingOpeningSave&&openingHistoryReady&&stonks::clientwallet::SameCharacter(*pendingOpeningSave,c))
        pendingOpeningSave.reset();
    return ticket->generation;
}
std::optional<stonks::clientcheckpointstore::Record> NativeClientCheckpointRecord(const stonks::clientcharacter::LocalCharacter& c,const stonks::custody::Key& generation){
    if(clientCheckpointStoreFailed||!clientCheckpointStore||!clientCheckpointDurableObservation)return {};const auto& saved=*clientCheckpointDurableObservation;const auto& context=saved.context;
    if(saved.ticket.generation!=generation||context.world!=c.affinity.remoteWorld||context.session!=c.affinity.session||context.player!=c.affinity.player||context.incarnation!=c.affinity.incarnation
        ||context.connectionGeneration!=c.affinity.connectionGeneration||context.controller!=c.controller||context.slot!=c.localCreation.context.slotKey)return {};
    const auto record=clientCheckpointStore->LookupNativeRow(context.world,context.player,context.incarnation,saved.pendingRow);
    if(record.code!=stonks::clientcheckpointstore::Code::Stored||!record.record||record.record->observation.ticket.generation!=generation)throw 1;return record.record;
}
void TickNativeManualSaveTest()noexcept{try{
    // Explicit local candidate-runner gate only. The only action is the fixed
    // original native Save routine; no DATA command, setter or supplied path.
    if(gameDirectory.filename()!="smoke-gog-stock22"||currentBuild!=&builds[1]||nativeWorldWorkerRequested
        ||!nativeClientTrades||!nativeClientTrades->QuiescentForRetirement()||!multiplayerProfile
        ||!fs::is_regular_file(gameDirectory/"native-checkpoint-save-test.enabled"))return;
    static bool requested=false;static std::uint64_t next=0;if(requested||GetTickCount64()<next)return;next=GetTickCount64()+500;
    const auto local=CurrentLocalCharacter();if(!local)return;
    const auto path=gameDirectory/"native-checkpoint-save-test.trigger";
    HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);if(file==INVALID_HANDLE_VALUE)return;
    std::array<unsigned char,40> token{};BY_HANDLE_FILE_INFORMATION info{};DWORD n=0;
    const bool regular=GetFileInformationByHandle(file,&info)&&info.nNumberOfLinks==1&&info.nFileSizeHigh==0&&info.nFileSizeLow==token.size()
        &&!(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&ReadFile(file,token.data(),static_cast<DWORD>(token.size()),&n,nullptr)&&n==token.size();CloseHandle(file);
    std::uint64_t incarnation=0;for(unsigned i=0;i<8;++i)incarnation|=static_cast<std::uint64_t>(token[32+i])<<(8*i);
    if(!regular||!std::equal(local->affinity.remoteWorld.begin(),local->affinity.remoteWorld.end(),token.begin())
        ||!std::equal(local->affinity.player.begin(),local->affinity.player.end(),token.begin()+16)||incarnation!=local->affinity.incarnation)return;
    if(BeginNativeClientCheckpoint(*local,true)){requested=true;const auto consumed=fs::path(path.native()+L".consumed");
        if(!MoveFileExW(path.c_str(),consumed.c_str(),MOVEFILE_WRITE_THROUGH))Log("manual_save_test trigger_retained=1 rearm_forbidden=1");
        Log("manual_save_test original_native_save_requested=1 native_financial_writes=0");}
}catch(...){try{Log("manual_save_test failed=1 original_files_preserved=1");}catch(...){}}}
// The native monthly save runs halfway through the personal day. Publish it
// after the host market has replaced local estimates, including IPO history.
// Only the verified newday caller can set pending. Keep ordinary saves intact.
struct ClientMonthlySave {
    const stonks::clientcharacter::LocalCharacter& owner;
    bool pending=false,zero=false,historyInstalled=false;
    static inline thread_local ClientMonthlySave* active=nullptr;
    explicit ClientMonthlySave(const stonks::clientcharacter::LocalCharacter& c):owner(c){
        if(!active)active=this;
    }
    static bool Queue(CInstance* self,CInstance* other,int count,RValue** args){
        auto* job=active;
        if(!job||job->pending||nativeWorldWorkerRequested||!nativeClientDay.active
           ||!self||self!=other||self!=nativeClientDay.observedControl||LocalControllerId(self)!=job->owner.controller
           ||count!=3||!args||!args[0]||!args[1]||!args[2]||args[0]->m_Kind!=VALUE_STRING
           ||args[1]->m_Kind!=VALUE_STRING||args[1]->ToString()!="auto")return false;
        const auto slot=args[0]->ToString();
        if(!slot.empty()&&slot!=job->owner.localCreation.context.slotKey)return false;
        job->zero=args[2]->m_Kind==VALUE_REAL&&args[2]->m_Real==0;
        if(!job->zero&&args[2]->m_Kind!=VALUE_UNDEFINED)return false;
        job->pending=true;
        return true;
    }
    ~ClientMonthlySave(){
        if(active!=this)return;
        active=nullptr;
        if(!pending||rejoinDays.Active())return;
        try{
            const auto local=CurrentLocalCharacter();
            auto* control=nativeClientDay.observedControl;
            if(!local||local->affinity!=owner.affinity||local->controller!=owner.controller
                ||!control||nativeClientDay.active||nativeClientDay.faulted
                ||nativeClientDay.controller!=owner.controller||LocalControllerId(control)!=owner.controller)
                throw 1;
            // A catch-up can finish on the autosave day before the last
            // chart page arrives. Coalesce the monthly and opening saves
            // through the existing character-bound, retryable checkpoint.
            if(clientCheckpointStoreEnabled&&(!historyInstalled||pendingOpeningSave)){
                pendingOpeningSave=*local;
                openingHistoryReady=historyInstalled;
                Log("client_checkpoint monthly_queued_for_market=1");
                return;
            }
            RValue result;
            if(!AurieSuccess(engine->CallGameScriptEx(result,"gml_Script_savegame",control,control,
                {RValue(owner.localCreation.context.slotKey),RValue("auto"),zero?RValue(0.0):RValue()})))throw 1;
        }catch(...){Log("client_checkpoint monthly_save_failed=1");}
    }
};
void TickClientCheckpointEvidence() noexcept {try{
    if(!clientCheckpointEnabled||!saveEvidence||!nativeClientTrades||nativeEvidenceProfileRoot.empty())return;
    if(!clientCheckpointProviderBound){
        if(GetTickCount64()<clientCheckpointNextAttempt)return;
        clientCheckpointNextAttempt=GetTickCount64()+1000;
        clientCheckpointProviderBound=saveEvidence->BindClientCheckpointProvider([]{
            if(nativeClientProperties&&!nativeClientProperties->CheckpointSafe())return std::optional<stonks::clientwallet::CompletedFrontier>{};
            if(nativeClientRejoin)if(auto repair=nativeClientRejoin->RepairFrontierForSave())return repair;
            struct ReadScope {
                bool prior=readingCheckpointFrontier;
                ReadScope(){readingCheckpointFrontier=true;}
                ~ReadScope(){readingCheckpointFrontier=prior;}
            } reading;
            return nativeClientTrades?nativeClientTrades->CompletedForCheckpoint():std::nullopt;
        },nativeEvidenceProfileRoot,clientCheckpointStoreEnabled,ClientMonthlySave::Queue);
        if(!clientCheckpointProviderBound)return;
        Log("client_checkpoint provider_bound=1 native_save_correspondence=0 crash_recovery_complete=0");
    }
    const auto observed=saveEvidence->ClientCheckpointObservationForPersistence();
    if(observed&&(!clientCheckpointObservedGeneration||*clientCheckpointObservedGeneration!=observed->ticket.generation)){
        clientCheckpointObservedOrdinal=observed->context.frontierOrdinal;
        clientCheckpointObservedGeneration=observed->ticket.generation;
        Log("client_checkpoint historical_file_generation=1 frontier_ordinal="+std::to_string(clientCheckpointObservedOrdinal)
            +" native_save_correspondence=0 crash_recovery_complete=0 server_wallet_validated=0");
        if(clientCheckpointStoreEnabled&&!clientCheckpointStoreFailed)try{
            if(!clientCheckpointStore){
                if(!multiplayerProfile)throw 1;
                const auto nativeRoot=multiplayerProfile->NativeGameRoot();
                const auto privateRoot=nativeRoot.parent_path().parent_path()/"client-checkpoints";
                fs::create_directory(privateRoot);
                clientCheckpointStore=std::make_unique<stonks::clientcheckpointstore::Store>(privateRoot,nativeRoot);
            }
            const auto actualFingerprint=stonks::clientcheckpointstore::FingerprintObservation(*observed);
            const auto saved=clientCheckpointStore->Prepare(*observed);
            using Code=stonks::clientcheckpointstore::Code;
            const bool stored=(saved.code==Code::Stored||saved.code==Code::Duplicate)&&saved.record&&actualFingerprint
                &&saved.record->fingerprint==*actualFingerprint&&saved.record->historicalFileGenerationOnly
                &&!saved.record->nativeBytesArchived&&!saved.record->nativeSaveCorrespondence&&!saved.record->crashRecoveryComplete
                &&!saved.record->serverWalletValidated&&!saved.record->wholeActorReady;
            Log(std::string("client_checkpoint durable_metadata code=")+stonks::clientcheckpointstore::Name(saved.code)
                +" stored="+std::to_string(stored)+" frontier_ordinal="+std::to_string(clientCheckpointObservedOrdinal)
                +" native_sequence="+std::to_string(observed->pendingRow.sequence)
                +" native_bytes_archived=0 native_save_correspondence=0 crash_recovery_complete=0");
            if(!stored)clientCheckpointStoreFailed=true;
            else{clientCheckpointDurableObservation=*observed;if(observed->pendingRow.prefix!="auto"&&nativeWorldSupervisor&&!nativeWorldWorkerRequested)nativeWorldSupervisor->SaveCurrentWorld();}
        }catch(...){clientCheckpointStoreFailed=true;Log("client_checkpoint durable_metadata failed=1 trading_fenced=1 native_save_correspondence=0");}
    }
    if(!clientCheckpointStoreEnabled&&!saveEvidence->ClientCheckpointBusy()&&GetTickCount64()>=clientCheckpointNextAttempt){
        clientCheckpointNextAttempt=GetTickCount64()+1000;
        const auto frontier=nativeClientTrades->CompletedForCheckpoint();
        if(frontier&&frontier->ordinal>clientCheckpointArmOrdinal&&saveEvidence->ArmClientCheckpoint()){
            clientCheckpointArmOrdinal=frontier->ordinal;
            Log("client_checkpoint armed=1 frontier_ordinal="+std::to_string(clientCheckpointArmOrdinal)+" awaiting_actual_native_save=1");
        }
    }
    const auto f=saveEvidence->ClientCheckpointEvidence();
    const std::array<bool,12> flags{f.armed,f.saveEntered,f.saveReturned,f.rowBound,f.serializationBound,
        f.worldJobBound,f.worldHandlerReturned,f.commitReturned,f.indexJobBound,f.indexHandlerReturned,f.indexQueueIdle,f.failed};
    std::uint32_t mask=0;for(std::size_t i=0;i<flags.size();++i)if(flags[i])mask|=1u<<i;
    mask|=static_cast<std::uint32_t>(f.failure)<<12;
    if(!clientCheckpointDiagnostic||*clientCheckpointDiagnostic!=mask){
        clientCheckpointDiagnostic=mask;
        Log("client_checkpoint boundary_mask="+std::to_string(mask)+" busy="+std::to_string(saveEvidence->ClientCheckpointBusy())
            +" stage="+saveEvidence->ClientCheckpointFailureStage()
            +" native_save_correspondence=0 crash_recovery_complete=0");
    }
}catch(...){} }
// Local read-only native-math experiment. The input is a fixed-size receipt
// identifier for this process profile's immutable Store, never a DTO, native
// path, script name, load permission or wire payload. It can run at the title
// screen without loading or changing the stored character.
void TickClientCheckpointCanonicalProbe() noexcept {try{
    if(!clientCheckpointCanonicalProbeEnabled||clientCheckpointCanonicalProbeAttempted||!multiplayerProfile
        ||!multiplayerProfile->Inspect().opened||!engine||!engineThread)return;
    clientCheckpointCanonicalProbeAttempted=true;
    const auto receiptPath=gameDirectory/"native-client-checkpoint-canonical.receipt";
    const auto attributes=GetFileAttributesW(receiptPath.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES||(attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))throw 1;
    stonks::hostopening::Key receipt{};std::ifstream input(receiptPath,std::ios::binary);
    input.read(reinterpret_cast<char*>(receipt.data()),receipt.size());
    if(input.gcount()!=static_cast<std::streamsize>(receipt.size())||input.peek()!=std::char_traits<char>::eof())throw 1;
    const auto nativeRoot=multiplayerProfile->NativeGameRoot();
    stonks::clientcheckpointstore::Store historical(nativeRoot.parent_path().parent_path()/"client-checkpoints",nativeRoot);
    const auto record=historical.LookupReceipt(receipt);
    if(record.code!=stonks::clientcheckpointstore::Code::Stored||!record.record)throw 1;
    stonks::clientcheckpointcanonical::Callbacks callbacks;
    callbacks.nativeBuildApproved=[]{return currentBuild&&!engineReadsDisabled;};
    stonks::clientcheckpointcanonical::NativeClientCheckpointCanonical canonical(engine,currentBuild==&builds[0],std::move(callbacks));
    if(!canonical.BindEngineThread(engineThread))throw 1;
    const auto result=canonical.PrepareExpected(record.record->observation);
    unsigned kindChanges=0,bitChanges=0;
    const auto& raw=record.record->observation.privateReadback;
    if(result.code==stonks::clientcheckpointcanonical::Code::PreparedSerializedSubset){
        if(result.sourceContext!=record.record->observation.context||result.sourcePrivateRawFingerprint!=raw.fingerprint
            ||result.serializedExpected.size()!=19||result.transientZeroOnly.size()!=2||result.all21ExpectedAvailable
            ||result.nativeSaveCorrespondence||result.crashRecoveryComplete||result.serverWalletValidated||result.wholeActorReady)throw 1;
        for(std::size_t f=0;f<result.serializedExpected.size();++f){const auto& a=raw.fields[f];const auto& b=result.serializedExpected[f];
            if(a.name!=b.name||a.values.size()!=b.values.size())throw 1;
            for(std::size_t i=0;i<a.values.size();++i){kindChanges+=a.values[i].kind!=b.values[i].kind;bitChanges+=a.values[i].bits!=b.values[i].bits;}
        }
    }
    Log(std::string("client_checkpoint canonical_probe code=")+stonks::clientcheckpointcanonical::Name(result.code)
        +" stage="+result.stage+" field="+std::to_string(result.field)
        +" serialized_fields="+std::to_string(result.serializedExpected.size())+" transient_contracts="+std::to_string(result.transientZeroOnly.size())
        +" ini_cells="+std::to_string(result.iniCells)+" json_arrays="+std::to_string(result.jsonArrays)
        +" kind_changes="+std::to_string(kindChanges)+" value_bit_changes="+std::to_string(bitChanges)
        +" actual_native_math=1 native_load_executed=0 native_save_correspondence=0 crash_recovery_complete=0");
}catch(...){Log("client_checkpoint canonical_probe failed=1 native_load_executed=0 native_save_correspondence=0");}}
void ArmHostDayCaptureBeforeRollover() {
    // Called only by the existing exact regular-increment callback, while the
    // complete owned controller Step is on the stack and its old date applies.
    if(!nativeHostDayCaptureBound||!nativeHostDayCapture||!activeHostCaptureStep)return;
    auto& step=*activeHostCaptureStep;
    const auto result=nativeHostDayCapture->Before(step.self,step.other,step.code);
    step.armed=result.code==stonks::hostday::Code::Begun;
    if(!step.armed)ReportHostDayCapture(result);
}
void ObserveCapturedHostSettlement(CInstance* self,CCode* code) {
    if(!activeHostCaptureStep||!activeHostCaptureStep->armed)return;
    auto& step=*activeHostCaptureStep;
    const auto expected=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr))
        +(currentBuild==&builds[0]?0x1cc1350u:0x1cc16d0u);
    if(self!=step.self||!code||!code->m_Functions
        ||reinterpret_cast<std::uintptr_t>(code->m_Functions->m_CodeFunction)!=expected
        ||step.normalSettlements==UINT64_MAX){step.normalSettlements=UINT64_MAX;return;}
    ++step.normalSettlements;
}
class HostDayCaptureStepScope {
    HostCaptureStep step_;bool engaged_=false,finished_=false;
public:
    explicit HostDayCaptureStepScope(EngineCodeEvent& event) {
        if(!nativeHostDayCaptureBound||!nativeSession||!nativeSession->Hosting())return;
        if(activeHostCaptureStep){activeHostCaptureStep->normalSettlements=UINT64_MAX;return;}
        step_.self=std::get<0>(event.Arguments());step_.other=std::get<1>(event.Arguments());step_.code=std::get<2>(event.Arguments());
        activeHostCaptureStep=&step_;engaged_=true;
    }
    ~HostDayCaptureStepScope(){
        if(!engaged_)return;
        if(step_.armed&&!finished_)nativeHostDayCapture->OriginalAborted();
        activeHostCaptureStep=nullptr;
    }
    void Returned() noexcept {
        if(!engaged_)return;
        finished_=true;
        if(step_.armed)ReportHostDayCapture(nativeHostDayCapture->After(step_.self,step_.other,step_.code,step_.normalSettlements));
    }
};

void PersistNativeGenerationEvidence() {
    if(!generationManifestEnabled||generationManifestAttempted||!saveEvidence||nativeEvidenceProfileRoot.empty())return;
    const auto observed=saveEvidence->WorldObservationForPersistence();
    if(!observed)return;
    // One attempt after the actual owned WORLD proof, outside native scopes.
    // A storage failure never authorizes creation replay or actor publication.
    generationManifestAttempted=true;
    try{
        const auto privateRoot=nativeHostStateRoot;
        stonks::hostopening::Store openings(privateRoot);
        const auto sealed=openings.LookupWorld(observed->submission.context.world);
        if(sealed.code!=stonks::hostopening::StoreCode::Committed||!sealed.record
            ||sealed.record->receiptId!=observed->openingReceiptId||sealed.record->fingerprint!=observed->openingFingerprint
            ||sealed.record->opening.provenance!=observed->submission.openingProvenance){
            Log("native_generation_store opening_receipt_mismatch checkpoint=0 ready=0");return;
        }
        stonks::generation::Store manifests(privateRoot,nativeEvidenceProfileRoot);
        const auto result=manifests.Prepare(*sealed.record,observed->submission,observed->commit,observed->result);
        Log(std::string("native_generation_store code=")+stonks::generation::Name(result.code)
            +" checkpoint=0 ready=0");
        if(nativeSnapshotEnabled&&result.record&&(result.code==stonks::generation::Code::Stored
            ||result.code==stonks::generation::Code::Duplicate)){
            // Local diagnostic only, after native scopes have drained. The
            // private destination must already exist; never create/fallback to
            // a native save location or retry a failed creation/save.
            const auto snapshot=stonks::nativesnapshot::Stage(manifests,result.record->receiptId,
                nativeEvidenceProfileRoot,privateRoot/"native-snapshots");
            Log(std::string("native_snapshot_stage code=")+stonks::nativesnapshot::Name(snapshot.code)
                +" preserved="+(snapshot.preservedGeneration?"1":"0")+" reload=0 checkpoint=0 ready=0");
        }
    }catch(...){Log("native_generation_store unavailable checkpoint=0 ready=0");}
}

void ApplyDailyTracePolicy() {
    // Local diagnostics only, once per drained ten-second report. There is no
    // network/GML endpoint and no filesystem work inside a settlement lease.
    if(!transitionTiming.Enabled()||!dailyStages||!dailyStages->Installed())return;
    std::ifstream input(gameDirectory/"native-day-trace.mode",std::ios::binary);
    if(!input)return;
    std::array<char,4> bytes{};input.read(bytes.data(),bytes.size());const auto count=input.gcount();
    if(count<1||count>3||(bytes[0]!='0'&&bytes[0]!='1'&&bytes[0]!='2')
        ||(count==2&&bytes[1]!='\n')||(count==3&&(bytes[1]!='\r'||bytes[2]!='\n')))return;
    const bool enabled=bytes[0]!='0',console=bytes[0]=='2';
    const bool previousConsole=dailyStages->ConsoleSuppressionEnabled();
    const bool consoleChanged=console!=previousConsole;
    const bool traceChanged=enabled!=dailyStages->TraceSuppressionEnabled();
    if(!consoleChanged&&!traceChanged)return;
    // A requested console experiment requires its separately preflighted hook.
    // Change both policies only at this drained boundary, or restore the first
    // if the second setter refuses. No partially changed epoch is recorded.
    if(consoleChanged&&!dailyStages->SetConsoleSuppression(console))return;
    if(traceChanged&&!dailyStages->SetTraceSuppression(enabled)){
        if(consoleChanged)dailyStages->SetConsoleSuppression(previousConsole);
        return;
    }
    Log(std::string("day_trace_policy enabled=")+(enabled?"1":"0")
        +" console="+(console?"1":"0")+" clean_boundary=1");
}

void FlushDevelopmentLog() {
    stonks::timing::Scope timing(transitionTiming,stonks::timing::Category::FlushLog);
    if (!clockProbeAllowed) return;
    CInstance* global = nullptr;
    if (!AurieSuccess(engine->GetGlobalInstance(&global)) || !global) return;
    RValue* queue = nullptr;
    if (!AurieSuccess(engine->GetInstanceMember(RValue(global), "stonks_mp_native_log", queue))
        || !queue || queue->m_Kind != VALUE_STRING) return;
    auto messages = queue->ToString();
    if (messages.empty()) return;
    *queue = RValue("");
    if (messages.size() > 131072) messages.erase(0, messages.size() - 131072);
    Log("mod " + messages);
}

bool PatchBranch(uint32_t rva, unsigned char original, unsigned char displacement, bool enable) {
    auto* address = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr)) + rva;
    const unsigned char expected = enable ? original : 0xeb;
    const unsigned char desired = enable ? 0xeb : original;
    if (address[0] != expected || address[1] != displacement) return false;
    DWORD previous = 0;
    if (!VirtualProtect(address, 2, PAGE_EXECUTE_READWRITE, &previous)) return false;
    // The displacement is unchanged; only the one-byte condition changes.
    *static_cast<volatile unsigned char*>(address) = desired;
    FlushInstructionCache(GetCurrentProcess(), address, 2);
    DWORD ignored = 0;
    if (!VirtualProtect(address, 2, previous, &ignored)) {
        Log("Could not restore native branch page protection");
    }
    return address[0] == desired && address[1] == displacement;
}

bool WriteSpeedPatch(const stonks::native_patches::Patch& patch, bool enable) {
    auto* address = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr)) + patch.rva;
    const auto& expected = enable ? patch.original : patch.replacement;
    const auto& desired = enable ? patch.replacement : patch.original;
    if (std::memcmp(address,expected.data(),patch.size) != 0) return false;
    DWORD protection = 0;
    if (!VirtualProtect(address,patch.size,PAGE_EXECUTE_READWRITE,&protection)) return false;
    std::memcpy(address,desired.data(),patch.size);
    FlushInstructionCache(GetCurrentProcess(),address,patch.size);
    DWORD ignored = 0;
    if (!VirtualProtect(address,patch.size,protection,&ignored)) Log("Could not restore speed-policy page protection");
    return std::memcmp(address,desired.data(),patch.size) == 0;
}

bool SetSpeedPolicy(bool enable) {
    if (!currentBuild) return false;
    const auto base = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    // Preflight the complete surface before changing the first instruction.
    for (std::size_t i = 0; i < currentBuild->speedPolicyCount; ++i) {
        const auto& patch = currentBuild->speedPolicy[i];
        const auto& expected = enable ? patch.original : patch.replacement;
        if (patch.size < 5 || patch.size > 6 || std::memcmp(base+patch.rva,expected.data(),patch.size) != 0)
            return false;
    }
    std::size_t changed = 0;
    for (; changed < currentBuild->speedPolicyCount; ++changed) {
        if (!WriteSpeedPatch(currentBuild->speedPolicy[changed],enable)) {
            while (changed) {
                --changed;
                if (!WriteSpeedPatch(currentBuild->speedPolicy[changed],!enable))
                    Log("Speed policy rollback verification failed");
            }
            return false;
        }
    }
    return true;
}

bool SetDevelopmentGates(bool enable) {
    if (developmentGatesPatched == enable) return true;
    if (!currentBuild) return false;
    if (!PatchBranch(currentBuild->cityClockBranch, 0x75, 0x52, enable)) return false;
    if (!PatchBranch(currentBuild->outgoingDayBranch, 0x74, 0x08, enable)) {
        PatchBranch(currentBuild->cityClockBranch, 0x75, 0x52, !enable);
        return false;
    }
    if (!SetSpeedPolicy(enable)) {
        PatchBranch(currentBuild->outgoingDayBranch,0x74,0x08,!enable);
        PatchBranch(currentBuild->cityClockBranch,0x75,0x52,!enable);
        return false;
    }
    if (nativeTopbar && ((enable && !nativeTopbar->Install()) || !nativeTopbar->Apply(enable))) {
        SetSpeedPolicy(!enable);
        PatchBranch(currentBuild->outgoingDayBranch,0x74,0x08,!enable);
        PatchBranch(currentBuild->cityClockBranch,0x75,0x52,!enable);
        return false;
    }
    developmentGatesPatched = enable;
    topbarUiReady = false;
    if (engine && GetCurrentThreadId() == engineThread) {
        engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_speed_controls_suppressed"),RValue(enable ? 1.0 : 0.0)});
        engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_topbar_ready"),
            RValue(0.0)});
    }
    Log(std::string("Native speed controls and their input ") + (enable ? "suppressed" : "restored"));
    Log(std::string("Verified native city clock / daily outing gates ") + (enable ? "enabled" : "restored"));
    return true;
}

// Hash on-disk bytes, not relocated process memory. Aurie's added PE section does
// not alter .text, allowing the same guard after installation at another path.
std::string HashRange(std::ifstream& file, uint64_t offset, uint64_t length) {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    auto check = [](NTSTATUS status) { if (status < 0) throw std::runtime_error("SHA-256 failed"); };
    try {
        check(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0));
        check(BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0));
        file.seekg(static_cast<std::streamoff>(offset));
        std::array<char, 32768> bytes;
        while (length) {
            const auto count = static_cast<std::streamsize>(std::min<uint64_t>(length, bytes.size()));
            if (!file.read(bytes.data(), count)) throw std::runtime_error("Short file read");
            check(BCryptHashData(hash, reinterpret_cast<PUCHAR>(bytes.data()), static_cast<ULONG>(count), 0));
            length -= count;
        }
        std::array<unsigned char, 32> digest;
        check(BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0));
        BCryptDestroyHash(hash); hash = nullptr;
        BCryptCloseAlgorithmProvider(algorithm, 0); algorithm = nullptr;
        std::ostringstream text;
        for (auto byte : digest) text << std::hex << std::setfill('0') << std::setw(2) << unsigned(byte);
        return text.str();
    } catch (...) {
        if (hash) BCryptDestroyHash(hash);
        if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
        throw;
    }
}

std::string HashData(const fs::path& path) {
    const auto size = fs::file_size(path);
    if (size > 64 * 1024 * 1024) throw std::runtime_error("Unexpected data size");
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open game data");
    return HashRange(file, 0, size);
}

std::string HashCode(const fs::path& path) {
    const auto size = fs::file_size(path);
    std::ifstream file(path, std::ios::binary);
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!file.read(reinterpret_cast<char*>(&dos), sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE
        || dos.e_lfanew < 0 || uint64_t(dos.e_lfanew) + sizeof(nt) > size)
        throw std::runtime_error("Invalid executable header");
    file.seekg(dos.e_lfanew);
    if (!file.read(reinterpret_cast<char*>(&nt), sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE
        || nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 || nt.FileHeader.NumberOfSections > 64)
        throw std::runtime_error("Unsupported executable format");
    file.seekg(uint64_t(dos.e_lfanew) + 4 + sizeof(IMAGE_FILE_HEADER) + nt.FileHeader.SizeOfOptionalHeader);
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER section{};
        if (!file.read(reinterpret_cast<char*>(&section), sizeof(section))) break;
        if (memcmp(section.Name, ".text\0\0\0", 8) != 0) continue;
        if (uint64_t(section.PointerToRawData) + section.SizeOfRawData > size)
            throw std::runtime_error("Invalid code section");
        return HashRange(file, section.PointerToRawData, section.SizeOfRawData);
    }
    throw std::runtime_error("Missing code section");
}

bool VerifySpeedPolicyFile(const fs::path& path, const Build& build) {
    std::ifstream file(path,std::ios::binary);
    IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS64 nt{};
    if (!file.read(reinterpret_cast<char*>(&dos),sizeof(dos))) return false;
    file.seekg(dos.e_lfanew);
    if (!file.read(reinterpret_cast<char*>(&nt),sizeof(nt))
        || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;
    file.seekg(std::uint64_t(dos.e_lfanew)+4+sizeof(IMAGE_FILE_HEADER)+nt.FileHeader.SizeOfOptionalHeader);
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER section{};
        if (!file.read(reinterpret_cast<char*>(&section),sizeof(section))) return false;
        if (std::memcmp(section.Name,".text\0\0\0",8) != 0) continue;
        for (std::size_t j = 0; j < build.speedPolicyCount; ++j) {
            const auto& patch = build.speedPolicy[j];
            if (patch.rva < section.VirtualAddress || patch.size < 5 || patch.size > 6
                || std::uint64_t(patch.rva)+patch.size > std::uint64_t(section.VirtualAddress)+section.SizeOfRawData)
                return false;
            std::array<unsigned char,6> original{};
            file.seekg(std::uint64_t(section.PointerToRawData)+patch.rva-section.VirtualAddress);
            if (!file.read(reinterpret_cast<char*>(original.data()),patch.size)
                || std::memcmp(original.data(),patch.original.data(),patch.size) != 0) return false;
        }
        return true;
    }
    return false;
}

const Build* DetectBuild(const fs::path& executable) {
    const auto code = HashCode(executable);
    const auto data = HashData(executable.parent_path() / "data.win");
    for (const auto& build : builds) if (code == build.codeHash && data == build.dataHash
        && VerifySpeedPolicyFile(executable,build)) return &build;
    return nullptr;
}

bool ErrorEntryMatchesNative(const fs::path& executable) {
    const auto address = reinterpret_cast<uintptr_t>(engine->GetRunnerInterface().YYError);
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (address < base || address - base > UINT32_MAX) return false;
    const auto rva = static_cast<uint32_t>(address - base);
    std::ifstream file(executable, std::ios::binary);
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!file.read(reinterpret_cast<char*>(&dos), sizeof(dos))) return false;
    file.seekg(dos.e_lfanew);
    if (!file.read(reinterpret_cast<char*>(&nt), sizeof(nt))) return false;
    file.seekg(uint64_t(dos.e_lfanew) + 4 + sizeof(IMAGE_FILE_HEADER) + nt.FileHeader.SizeOfOptionalHeader);
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER section{};
        if (!file.read(reinterpret_cast<char*>(&section), sizeof(section))) return false;
        if (memcmp(section.Name, ".text\0\0\0", 8) != 0 || rva < section.VirtualAddress
            || uint64_t(rva) + 16 > uint64_t(section.VirtualAddress) + section.SizeOfRawData) continue;
        std::array<unsigned char, 16> original{};
        file.seekg(uint64_t(section.PointerToRawData) + rva - section.VirtualAddress);
        if (!file.read(reinterpret_cast<char*>(original.data()), original.size())) return false;
        return memcmp(reinterpret_cast<const void*>(address), original.data(), original.size()) == 0;
    }
    return false;
}

std::string Member(CInstance* instance, const char* name) {
    if (!instance) return "unavailable";
    RValue* value = nullptr;
    const auto status = engine->GetInstanceMember(RValue(instance), name, value);
    if (!AurieSuccess(status) || !value) return "unavailable";
    // Diagnostics only: no player balances, portfolios or credentials.
    if (value->m_Kind != VALUE_REAL && value->m_Kind != VALUE_INT32
        && value->m_Kind != VALUE_INT64 && value->m_Kind != VALUE_BOOL) return "non-numeric";
    return value->ToString();
}

RValue* NumberRef(CInstance* instance, const char* name) {
    if (!instance) return nullptr;
    RValue* value = nullptr;
    if (!AurieSuccess(engine->GetInstanceMember(RValue(instance), name, value)) || !value) return nullptr;
    return value->m_Kind == VALUE_REAL || value->m_Kind == VALUE_INT32
        || value->m_Kind == VALUE_INT64 || value->m_Kind == VALUE_BOOL ? value : nullptr;
}

bool SoakNumeric(const RValue& value) {
    return (value.m_Kind==VALUE_REAL||value.m_Kind==VALUE_INT32||value.m_Kind==VALUE_INT64)&&std::isfinite(value.ToDouble());
}
std::optional<RValue> SoakController() {
    const auto asset=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
    const auto count=engine->CallBuiltin("instance_number",{asset});
    if(!SoakNumeric(count)||count.ToDouble()!=1)return {};
    const auto control=engine->CallBuiltin("instance_find",{asset,RValue(0)});
    if(!engine->CallBuiltin("instance_exists",{control}).ToBoolean())return {};
    return control;
}
RValue SoakMember(const RValue& control,const char* name) {
    return engine->CallBuiltin("variable_instance_get",{control,RValue(name)});
}
stonks::soak::Date SoakDate(const RValue& control) {
    const auto date=SoakMember(control,"mydatetime");
    if(!SoakNumeric(date))return {};
    auto part=[&](const char* name){const auto n=engine->CallBuiltin(name,{date});
        if(!SoakNumeric(n)||n.ToDouble()<0||n.ToDouble()>9999||std::floor(n.ToDouble())!=n.ToDouble())return 0;
        return static_cast<int>(n.ToDouble());};
    return {part("date_get_year"),part("date_get_month"),part("date_get_day")};
}
void ObserveSoakSettlement() {
    if(!timelineSoak||GetCurrentThreadId()!=engineThread)return;
    try{const auto control=SoakController();timelineSoak->ObserveSettlement(control?SoakDate(*control):stonks::soak::Date{});}
    catch(...){timelineSoak->ObserveSettlement({});}
}
void ObserveSoakSample() {
    if(!timelineSoak||GetCurrentThreadId()!=engineThread)return;
    stonks::soak::NativeSample sample;sample.monotonicMs=GetTickCount64();sample.timer=std::numeric_limits<double>::quiet_NaN();
    try{const auto control=SoakController();CInstance* global=nullptr;
        if(control&&AurieSuccess(engine->GetGlobalInstance(&global))&&global){
            const auto id=SoakMember(*control,"id");const auto nativeId=id.ToInt64();
            if(nativeId>=0)sample.controller=static_cast<std::uint64_t>(nativeId);
            sample.date=SoakDate(*control);const auto timer=SoakMember(*control,"timer"),replay=SoakMember(*control,"onlyload");
            if(SoakNumeric(timer))sample.timer=timer.ToDouble();
            const auto* ready=NumberRef(global,"stonks_mp_native_world_ready");
            sample.ready=nativeClockOwned&&clockProbeActive&&(!nativeGameplay||nativeGameplay->WorldAvailable())&&ready&&ready->ToDouble()==1
                &&SoakNumeric(timer)&&SoakNumeric(replay)&&replay.ToDouble()<0;
            const auto* stop=NumberRef(global,"stop");const auto* stopTime=NumberRef(global,"stoptime");
            sample.stopped=(stop&&stop->ToDouble()!=0)||(stopTime&&stopTime->ToDouble()!=0);
            const auto* tab=NumberRef(global,"vybrano");sample.menu=tab&&tab->ToDouble()!=1;
            const auto questions=engine->CallBuiltin("asset_get_index",{RValue("o_window_q")});
            if(questions.ToInt64()>=0)sample.popup=engine->CallBuiltin("instance_number",{questions}).ToDouble()>0;
        }
    }catch(...){sample.ready=false;}
    timelineSoak->TickNativeSample(sample);
}

// Sole engine-thread callers supply their already checked local controller.
// Resolve today-bound native offers BEFORE either owned clock path changes the
// date. Network messages cannot choose this event, a script, or its arguments.
void DispatchBeforeDayRollover(const RValue& control) {
    if(!engine||GetCurrentThreadId()!=engineThread)throw std::runtime_error("Rollover thread unavailable");
    const auto before=SoakMember(control,"mydatetime");
    const auto globalBefore=engine->CallBuiltin("variable_global_get",{RValue("mydata")});
    if(!SoakNumeric(before)||!SoakNumeric(globalBefore)||before.ToDouble()!=globalBefore.ToDouble())
        throw std::runtime_error("Rollover date unavailable");
    CInstance* stable=nullptr;if(!AurieSuccess(engine->GetGlobalInstance(&stable))||!stable)throw std::runtime_error("Rollover context unavailable");
    RValue result;
    auto status=engine->CallGameScriptEx(result,"gml_Script_mods_call_event",stable,stable,{RValue("mp_before_day_rollover"),RValue(stable)});
    if(status==AURIE_OBJECT_NOT_FOUND)status=engine->CallGameScriptEx(result,"mods_call_event",stable,stable,{RValue("mp_before_day_rollover"),RValue(stable)});
    if(!AurieSuccess(status))throw std::runtime_error("Rollover resolver unavailable");
    const auto same=[](const RValue& a,const RValue& b){return SoakNumeric(a)&&SoakNumeric(b)&&a.m_Kind==b.m_Kind
        &&(a.m_Kind==VALUE_REAL?std::memcmp(&a.m_Real,&b.m_Real,sizeof(double))==0
            :a.m_Kind==VALUE_INT32?a.m_i32==b.m_i32:a.m_i64==b.m_i64);};
    if(!engine->CallBuiltin("instance_exists",{control}).ToBoolean()
        ||!same(before,SoakMember(control,"mydatetime"))
        ||!same(globalBefore,engine->CallBuiltin("variable_global_get",{RValue("mydata")})))
        throw std::runtime_error("Rollover resolver changed calendar");
}
// The regular-increment hook belongs only to the canonical world producer.
void ResolveBeforeDayRollover() {
    if(!engine||GetCurrentThreadId()!=engineThread||!nativeClockOwned||!clockProbeActive
        ||!nativeSession||!nativeSession->Hosting()||!nativeGameplay||!nativeGameplay->WorldAvailable()||!nativeGameplay->OwnsWorldClock())return;
    const auto control=SoakController();if(!control)throw std::runtime_error("Rollover controller unavailable");
    DispatchBeforeDayRollover(*control);
    if(!nativeGameplay->OwnsWorldClock())throw std::runtime_error("Rollover clock owner changed");
    ArmHostDayCaptureBeforeRollover();
}
bool ClientRolloverAvailable()noexcept{try{
    if(GetCurrentThreadId()!=engineThread||!nativeClientDay.enabled||nativeClientDay.faulted
        ||nativeClientDay.active||nativeClientDay.attempted||!nativeClientDay.observedControl||!nativeClientDay.observedStep
        ||!nativeGuestCompanyDelete||!nativeGuestCompanyDelete->Installed()
        ||!nativeSession||nativeSession->Hosting()||!nativeClientWorld||!nativeClientWorld->GuestBound()
        ||!nativeWorldBinding||!lastGuestWorldSnapshot)return false;
    const auto local=CurrentLocalCharacter();const auto joined=nativeSession->GetJoinBootstrap();
    return local&&joined&&local->nativeCharacterPresent&&local->nativeSaveListed
        &&local->controller==nativeClientDay.controller&&local->controller==nativeWorldController
        &&LocalControllerId(nativeClientDay.observedControl)==local->controller
        &&nativeWorldBinding->world==joined->permit.world&&nativeWorldBinding->session==joined->session
        &&nativeWorldBinding->connectionGeneration==joined->connectionGeneration
        &&lastGuestWorldSnapshot->world==joined->permit.world&&lastGuestWorldSnapshot->session==joined->session;
}catch(...){return false;}}
// The native registration save is required to create the character, but
// it contains the local seed market. Issue one normal, witnessed autosave
// after the shared market and this character's wallet are both installed.
void TickOpeningSave()noexcept{try{
    if(!pendingOpeningSave||!openingHistoryReady||!ClientRolloverAvailable()
        ||!nativeClientTrades||!nativeClientTrades->QuiescentForRetirement())return;
    const auto local=CurrentLocalCharacter();
    if(!local||!stonks::clientwallet::SameCharacter(*pendingOpeningSave,*local)){
        pendingOpeningSave.reset();return;
    }
    if(!BeginNativeClientCheckpoint(*local))return;
    Log("client_checkpoint opening_save_requested=1 market_history_installed=1");
}catch(...){
    // Never replay a native call whose completion is uncertain.
    pendingOpeningSave.reset();
    Log("client_checkpoint opening_save_failed=1");
}}
void PublishRolloverAvailability() {
    const bool hostAvailable=worldClockRate&&worldClockRate->RolloverAvailable()&&nativeClockOwned&&clockProbeActive
        &&nativeSession&&nativeSession->Hosting()&&nativeGameplay&&nativeGameplay->WorldAvailable()&&nativeGameplay->OwnsWorldClock();
    const bool available=hostAvailable||ClientRolloverAvailable();
    if(!rolloverPublished||*rolloverPublished!=available){
        engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_before_day_rollover_available"),RValue(available?1.0:0.0)});
        rolloverPublished=available;Log(std::string("clock_before_rollover available=")+(available?"1":"0"));
    }
    if(worldClockRate&&worldClockRate->BoundaryFailures()!=rolloverFailuresReported){
        rolloverFailuresReported=worldClockRate->BoundaryFailures();
        Log("clock_before_rollover resolver_faults="+std::to_string(rolloverFailuresReported));
        if(nativeGameplay)nativeGameplay->Suspend();
    }
}

class ScopedNumber {
    RValue* target;
    RValue original;
    double temporary;
public:
    ScopedNumber(RValue* target, double temporary) : target(target), temporary(temporary) {
        if (target) { original = *target; *target = RValue(temporary); }
    }
    ~ScopedNumber() {
        // Keep a new UI pause written by the native event; otherwise restore
        // the local UI's original state after its complete world step.
        if (target && target->IsNumberConvertible() && target->ToDouble() == temporary) *target = original;
    }
};

void ReadEngineState(const std::string& eventName, CInstance* context) {
    RValue room;
    const auto roomStatus = engine->GetBuiltin("room", nullptr, NULL_INDEX, room);
    auto width = engine->CallBuiltin("window_get_width", {});
    auto height = engine->CallBuiltin("window_get_height", {});
    CInstance* global = nullptr;
    const auto globalStatus = engine->GetGlobalInstance(&global);
    const RValue controlName("o_control");
    const auto controlAsset = engine->CallBuiltin("asset_get_index", {controlName});
    const auto controlId = engine->CallBuiltin("instance_find", {controlAsset, RValue(0)});
    // Use the actual engine callback's self for the controller. This avoids
    // relying on a CRoom/CInstance member layout merely to locate that instance.
    CInstance* control = eventName.starts_with("gml_Object_o_control_") ? context : nullptr;
    const char* controlLookup=control?"actual_event":"invalid_id";
    if(!control){
        const auto identity=[](const RValue& value)->std::optional<std::int32_t>{
            if(value.m_Kind!=VALUE_REF&&value.m_Kind!=VALUE_REAL&&value.m_Kind!=VALUE_INT32&&value.m_Kind!=VALUE_INT64)return {};
            if(value.m_Kind==VALUE_REAL&&(!std::isfinite(value.m_Real)||value.m_Real<0||value.m_Real>INT32_MAX||value.m_Real!=std::floor(value.m_Real)))return {};
            const auto id=value.ToInt64();if(id<0||id>INT32_MAX)return {};return static_cast<std::int32_t>(id);
        };
        const auto expected=identity(controlId),asset=identity(controlAsset);
        if(expected&&asset){
            CInstance* candidate=nullptr;
            if(AurieSuccess(engine->GetInstanceObject(*expected,candidate))&&candidate){
                RValue actualId,actualObject;
                if(AurieSuccess(engine->GetBuiltin("id",candidate,NULL_INDEX,actualId))
                    &&AurieSuccess(engine->GetBuiltin("object_index",candidate,NULL_INDEX,actualObject))
                    &&identity(actualId)==expected&&identity(actualObject)==asset){control=candidate;controlLookup="resolved";}
                else controlLookup="identity_mismatch";
            }else controlLookup="lookup_failed";
        }
    }
    RValue directory;
    engine->GetBuiltin("working_directory", nullptr, NULL_INDEX, directory);
    std::ostringstream message;
    message << "engine_probe edition=" << currentBuild->edition << " version=" << currentBuild->version
        << " thread=" << engineThread << " event=" << eventName
        << " window=" << width.ToInt32() << 'x' << height.ToInt32()
        << " room_status=" << AurieStatusToString(roomStatus)
        << " room=" << (AurieSuccess(roomStatus) ? room.ToString() : "unavailable")
        << " global_status=" << AurieStatusToString(globalStatus)
        << " working_directory=" << directory.ToString()
        << " asset_argument=" << controlName.ToString() << " argument_kind=" << controlName.m_Kind
        << " control_asset=" << controlAsset.ToString() << " asset_kind=" << controlAsset.m_Kind
        << " control_id=" << controlId.ToString() << " id_kind=" << controlId.m_Kind
        << " tab=" << Member(global, "vybrano") << " stop=" << Member(global, "stop")
        << " stoptime=" << Member(global, "stoptime")
        << " control=" << (control ? "present" : "absent")
        << " control_lookup=" << controlLookup
        << " speed=" << Member(control, "time_speed")
        << " choice=" << Member(control, "vybr")
        << " date=" << Member(control, "mydatetime") << " timer=" << Member(control, "timer");
    Log(message.str());
}

// v5.0.0c's FWCodeEvent alias has its last two parameters reversed. This is the
// exact wrapper signature in the pinned Hooks.cpp::HkExecuteIt implementation.

bool CaptureNewsBeforeDraw(EngineCodeEvent& event, const std::string& eventName) {
    const bool initialized = eventName == "gml_Object_o_window_q_Alarm_4";
    const bool drawing = eventName == "gml_Object_o_window_q_Draw_73";
    if (!clockProbeActive || (!initialized && !drawing)) return false;
    auto* self = std::get<0>(event.Arguments());
    RValue id;
    if (!self || !AurieSuccess(engine->GetBuiltin("id", self, NULL_INDEX, id))) return false;
    if (initialized) {
        // Alarm3 rebuilds title/text; Alarm4 applies notification filtering.
        // Preserve both originals before copying any content into News.
        if (!event.CalledOriginal()) event.Call();
        if (!engine->CallBuiltin("instance_exists", {id}).ToBoolean()) return true;
        engine->CallBuiltin("variable_instance_set", {id, RValue("mp_news_ready"), RValue(true)});
    } else {
        if (engine->CallBuiltin("variable_instance_exists", {id, RValue("mp_news_dispatched")}).ToBoolean()
            && engine->CallBuiltin("variable_instance_get", {id, RValue("mp_news_dispatched")}).ToBoolean()) return false;
        // A popup may already be open when F10 enables this experiment.
        // Native Draw_73 itself waits until timer>=5, after both alarms.
        const auto* timer = NumberRef(self, "timer");
        if (!timer || timer->ToDouble() < 5) return false;
        engine->CallBuiltin("variable_instance_set", {id, RValue("mp_news_ready"), RValue(true)});
    }
    engine->CallBuiltin("variable_instance_set", {id, RValue("mp_news_dispatched"), RValue(true)});
    CInstance* stableContext = nullptr;
    if (!AurieSuccess(engine->GetGlobalInstance(&stableContext)) || !stableContext) return initialized;
    RValue result;
    // mods_call_event's second argument REBINDS Catspeak Self. It is not
    // payload. A popup may be destroyed by conversion, so never bind to it.
    auto status = engine->CallGameScriptEx(result, "gml_Script_mods_call_event",
        stableContext, stableContext, {RValue("mp_window_before_draw"), RValue(stableContext)});
    if (status == AURIE_OBJECT_NOT_FOUND) {
        status = engine->CallGameScriptEx(result, "mods_call_event",
            stableContext, stableContext, {RValue("mp_window_before_draw"), RValue(stableContext)});
    }
    if (!newsDispatchReported) {
        newsDispatchReported = true;
        Log(std::string("Initialized News callback dispatch: ") + AurieStatusToString(status));
    }
    if (!AurieSuccess(status)) return initialized;
    // Only a popup actually consumed by the mod's allowlist loses its draw.
    // Never touch Self after its native Destroy/CleanUp path has run.
    const auto exists = engine->CallBuiltin("instance_exists", {id});
    if (!exists.ToBoolean() && !newsConversionReported) {
        newsConversionReported = true;
        Log("News bridge consumed initialized notification before its native dimming draw");
    }
    if (drawing && !exists.ToBoolean()) {
        event.Override(true);
        return true;
    }
    return initialized;
}

bool RunBarVisit(EngineCodeEvent& event, const std::string& eventName) {
    if (!clockProbeActive || eventName != "gml_Object_o_bar_Step_0") return false;
    auto* bar = std::get<0>(event.Arguments());
    RValue id;
    if (!bar || !AurieSuccess(engine->GetBuiltin("id", bar, NULL_INDEX, id))) return false;
    const auto controlAsset = engine->CallBuiltin("asset_get_index", {RValue("o_control")});
    const auto control = engine->CallBuiltin("instance_find", {controlAsset, RValue(0)});
    if (!engine->CallBuiltin("instance_exists", {control}).ToBoolean()) return false;
    auto read = [&](const char* field) { return engine->CallBuiltin("variable_instance_get", {control, RValue(field)}); };
    auto write = [&](const char* field, const RValue& value) {
        engine->CallBuiltin("variable_instance_set", {control, RValue(field), value});
    };
    const auto date = read("mydatetime");
    const auto previousTimer = read("timer");
    if (!date.IsNumberConvertible() || !previousTimer.IsNumberConvertible()) return false;
    const double day = std::floor(date.ToDouble());
        if (activeBarId != id.ToInt64()) {
            activeBarId = id.ToInt64();
            barEntryDay = day;
            Log("bar_visit started; normal-speed exit at next calendar day");
        }
        if (day > barEntryDay) {
            // A choice can outlive the visit. Returning Home underneath it
            // would put the Home panels over a subsequent Blackjack hand.
            // Keep the scene alive without stepping another bar encounter.
            // The player's daily updates run separately from this event.
            for (const char* name : {"o_window_q", "o_blackjack", "o_controlblackjack"}) {
                const auto asset = engine->CallBuiltin("asset_get_index", {RValue(name)});
                if (engine->CallBuiltin("instance_exists", {asset}).ToBoolean()) {
                    event.Override(true);
                    return true;
                }
            }
            activeBarId = -1;
            // Preserve native Destroy: charges, reservation cleanup and hooks.
            engine->CallBuiltin("instance_destroy", {id});
            write("vybr", RValue(1.0));
            event.Override(true);
            Log("bar_visit ended at next day; returning Home");
            return true;
        }
        const double previousDate = date.ToDouble();
        if (!event.CalledOriginal()) event.Call();
        if (!engine->CallBuiltin("instance_exists", {control}).ToBoolean()) return true;
        // The bar's independent +0.5 write must not accelerate the canonical
        // controller. Do not undo an unexpected calendar/timer transition.
        if (read("mydatetime").ToDouble() == previousDate
            && std::abs(read("timer").ToDouble() - previousTimer.ToDouble() - 0.5) < 1e-9) {
            write("timer", previousTimer);
        }
        write("time_speed", RValue(2.0));
        write("time_speed_now", RValue(2.0));
    return true;
}

// Ask the same read-only classifier as the native dimmer. It checks the
// controller's replay state, the entire popup family and managed stack.
bool OnlyKnownNewsWindows(CInstance* global) {
    // The classifier requires a live question. Avoid dispatching a script
    // through every mod on every ordinary frame with no question to inspect.
    const auto questions=engine->CallBuiltin("asset_get_index",{RValue("o_window_q")});
    if(!engine->CallBuiltin("instance_exists",{questions}).ToBoolean())return false;
    engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_hide_legacy_dim"),RValue(0.0)});
    RValue result;
    const auto status=engine->CallGameScriptEx(result,"gml_Script_mods_call_event",global,global,
        {RValue("mp_legacy_dim_policy"),RValue(global)});
    const auto* allowed=NumberRef(global,"stonks_mp_hide_legacy_dim");
    return AurieSuccess(status)&&allowed&&allowed->ToDouble()==1;
}

// After Alarm4 converts a notice, windowopen outlives the popup by a few
// frames. The controller draws the shade and Exchange draws the table.
// Each draws once per frame and must independently see the same clean end
// of the notice, even if the other draw does not run on this screen.
// Never touch a prompt, advance alarms or bypass a visible choice.
struct NewsDrawTail {CInstance* window=nullptr;unsigned day=0,remaining=0;};
bool NewsOnlyDuringDraw(NewsDrawTail& last,CInstance* window,CInstance* global) {
    auto* open=NumberRef(global,"windowopen");
    if(!open||open->ToDouble()!=1){last={};return false;}
    const auto family=engine->CallBuiltin("asset_get_index",{RValue("o_window")});
    if(engine->CallBuiltin("instance_exists",{family}).ToBoolean()){
        last={};
        if(!OnlyKnownNewsWindows(global))return false;
        last={window,nativeClientDay.completed,4};
    }else{
        if(!last.remaining||last.window!=window||last.day!=nativeClientDay.completed){last={};return false;}
        --last.remaining;
        auto stack=engine->CallBuiltin("variable_global_get",{RValue("window_stack")});
        std::size_t size=0;
        if(stack.m_Kind!=VALUE_ARRAY||!AurieSuccess(engine->GetArraySize(stack,size))||size){last={};return false;}
    }
    return true;
}

// Draw the native rows through the last two timer units. The controller,
// holidays, personal restrictions and the actual Deal cutoff are unchanged.
bool DrawExchangeCutoff(EngineCodeEvent& event,CInstance* window) {
    auto* timeout=NumberRef(window,"timeout");
    if(!timeout||timeout->m_Kind!=VALUE_REAL||!std::isfinite(timeout->m_Real)||timeout->m_Real<1)return false;
    RValue type;
    if(!AurieSuccess(engine->GetBuiltin("object_index",window,NULL_INDEX,type))
        ||type.ToInt64()!=engine->CallBuiltin("asset_get_index",{RValue("o_birza")}).ToInt64())return false;
    const auto id=LocalControllerId(window);
    const auto local=CurrentLocalCharacter();if(id<0||!local)return false;
    const auto* closed=NumberRef(window,"holyday");
    if(!closed||closed->ToDouble()!=0)return false;
    // GetInstanceObject can fail during Draw even when the controller is
    // active. Use the same runner lookup as the native trade cutoff check.
    const auto asset=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
    if(engine->CallBuiltin("instance_number",{asset}).ToDouble()!=1)return false;
    const auto control=engine->CallBuiltin("instance_find",{asset,RValue(0)});
    if(!engine->CallBuiltin("instance_exists",{control}).ToBoolean()
        ||engine->CallBuiltin("variable_instance_get",{control,RValue("id")}).ToInt64()!=local->controller)return false;
    const auto timer=engine->CallBuiltin("variable_instance_get",{control,RValue("timer")});
    if(!timer.IsNumberConvertible()||!(timer.ToDouble()>98.00001))return false;
    struct Restore {
        RValue id;double value;
        ~Restore(){
            // Draw can close the Exchange. Avoid retaining a field pointer
            // across the call or overwriting a new timeout set by the game.
            if(!engine->CallBuiltin("instance_exists",{id}).ToBoolean())return;
            const auto field=engine->CallBuiltin("variable_instance_get",{id,RValue("timeout")});
            if(field.m_Kind==VALUE_REAL&&field.m_Real==0)
                engine->CallBuiltin("variable_instance_set",{id,RValue("timeout"),RValue(value)});
        }
    } restore{RValue(static_cast<double>(id)),timeout->m_Real};
    timeout->m_Real=0;
    event.Call();
    return true;
}

bool DrawExchangeRollover(EngineCodeEvent& event,const std::string& eventName) {
    if(eventName!="gml_Object_o_birza_Draw_0"||event.CalledOriginal()||!nativeClientTrades
        ||!nativeSession||nativeSession->Hosting()||!clockProbeActive)return false;
    auto* window=std::get<0>(event.Arguments());
    if(!window)return false;
    CInstance* global=nullptr;
    static NewsDrawTail table;
    if(AurieSuccess(engine->GetGlobalInstance(&global))&&global&&NewsOnlyDuringDraw(table,window,global)){
        // A notice can arrive in the last two timer units. Apply both visual
        // fixes around the same native draw, keeping mouse input suppressed.
        ScopedNumber suppressMouse(NumberRef(global,"window_mouse_suppress"),1);
        ScopedNumber hideNotice(NumberRef(global,"windowopen"),0);
        if(!DrawExchangeCutoff(event,window))event.Call();
        return true;
    }
    return DrawExchangeCutoff(event,window);
}

// Measure receipts only during the local game's payout callbacks. Comparing
// end-of-day balances here would count unrelated deposits and dividends.
bool ObserveGameWinnings(EngineCodeEvent& event, const std::string& name) {
    if (!clockProbeActive || event.CalledOriginal()) return false;
    const bool blackjack = name == "gml_Object_o_blackjack_Step_0"
        || name.starts_with("gml_Object_o_blackjack_Alarm_")
        || name.starts_with("gml_Object_o_controlblackjack_Alarm_");
    if (!blackjack && name != "gml_Object_obj_poker_control_Draw_0"
        && name != "gml_Object_obj_poker_control_Step_0"
        && !name.starts_with("gml_Object_obj_poker_control_Alarm_")
        && name != "gml_Object_o_horse_Collision_o_finish"
        && name != "gml_Object_o_skachki_Step_0" && name != "gml_Object_o_skachki_Draw_0"
        && name != "gml_Object_o_pachihall_Draw_0" && name != "gml_Object_o_pachihall_Step_0"
        && name != "gml_Object_o_pachinko_Step_0" && name != "gml_Object_o_pachislot_Draw_0")
        return false;
    CInstance* global = nullptr;
    if (!AurieSuccess(engine->GetGlobalInstance(&global)) || !global
        || !NumberRef(global,"stonks_mp_winnings")) return false;
    auto* cash = NumberRef(global,"money");
    if (!cash) return false;
    const double before = cash->ToDouble();
    // Blackjack settles into the table balance before leaving the room.
    // Exclude pre-deal refunds and avoid counting the same award twice.
    auto* playing = blackjack ? NumberRef(global,"game_started") : nullptr;
    auto* stack = playing && playing->ToDouble() ? NumberRef(global,"blackjack_money") : nullptr;
    const double chips = stack ? stack->ToDouble() : 0;
    const bool dealt = stack != nullptr;
    event.Call();
    auto* total = NumberRef(global,"stonks_mp_winnings");
    cash = NumberRef(global,"money");
    if (!total || !cash) return true;
    double earned = cash->ToDouble() - before;
    if (dealt && earned == 0) {
        if (auto* balance = NumberRef(global,"blackjack_money")) earned = balance->ToDouble() - chips;
    }
    if (std::isfinite(earned) && earned > 0 && earned <= 1e15)
        *total = RValue((std::min)(1e15, total->ToDouble() + std::round(earned)));
    return true;
}

// City buildings paint their labels separately in Draw End. Translate only
// that pass on the bottom row so sprites and native hit tests stay put.
bool DrawCityLabel(EngineCodeEvent& event, const std::string& eventName) {
    if (!clockProbeActive || eventName != "gml_Object_o_city_main_Draw_73"
        || event.CalledOriginal()) return false;
    auto* place = std::get<0>(event.Arguments());
    RValue y;
    if (!place || !AurieSuccess(engine->GetBuiltin("y", place, NULL_INDEX, y))
        || !y.IsNumberConvertible() || y.ToDouble() < 205.0) return false;

    const RValue world(2.0); // GameMaker matrix_world
    const auto saved = engine->CallBuiltin("matrix_get", {world});
    const RValue zero(0.0), one(1.0);
    const auto lift = engine->CallBuiltin("matrix_build",
        {zero, RValue(-19.0), zero, zero, zero, zero, one, one, one});
    const auto translated = engine->CallBuiltin("matrix_multiply", {lift, saved});
    engine->CallBuiltin("matrix_set", {world, translated});
    struct RestoreMatrix {
        const RValue& world;
        const RValue& saved;
        ~RestoreMatrix() { engine->CallBuiltin("matrix_set", {world, saved}); }
    } restore{world, saved};
    event.Call();
    return true;
}

bool DrawWithoutKnownNewsDim(EngineCodeEvent& event,const std::string& eventName) {
    if (!clockProbeActive || eventName!="gml_Object_o_control_Draw_0"
        || !nativeDimPolicy || !nativeDimPolicy->Installed()) return false;
    CInstance* global=nullptr;
    static NewsDrawTail shade;
    auto* control=std::get<0>(event.Arguments());
    auto* replay=NumberRef(control,"onlyload");
    bool suppress=false;
    if(replay&&replay->ToDouble()<0&&AurieSuccess(engine->GetGlobalInstance(&global))&&global){
        const auto* ready=NumberRef(global,"stonks_mp_native_world_ready");
        if(ready&&ready->ToDouble()==1)suppress=NewsOnlyDuringDraw(shade,control,global);
    }
    if(!suppress)shade={};
    stonks::timing::DimDrawScope dim(nativeDimPolicy.get(),suppress);
    if (!event.CalledOriginal()) event.Call();
    return true;
}

bool RunClockProbe(EngineCodeEvent& event, const std::string& eventName) {
    if (!clockProbeActive || eventName != "gml_Object_o_control_Step_0") return false;
    auto* control = std::get<0>(event.Arguments());
    CInstance* global = nullptr;
    if (!AurieSuccess(engine->GetGlobalInstance(&global)) || !global) return false;
    auto* date = NumberRef(control, "mydatetime");
    auto* timer = NumberRef(control, "timer");
    auto* replay = NumberRef(control, "onlyload");
    auto* bankrupt = NumberRef(global, "totalbankrupt");
    // Keep the existing world running after this host character's real loss.
    // Requires its durable retirement, private stock-action fence and a save
    // scope that serializes the true loss flag. This is not a new character.
    // The explicit disposable probe alone stops after16 days; ordinary owned
    // MP worlds continue while replacement is pending.
    bool retiredWorldProbe=false;
    if(nativeRetiredHostSaveFlagReady&&(!nativeRetiredWorldClockProbeEnabled||!nativeRetiredWorldClockProbeFinished)
        &&bankrupt&&bankrupt->ToDouble()==1&&date&&std::isfinite(date->ToDouble())
        &&nativeSession&&nativeSession->Hosting()&&nativeGameplay&&nativeHostOrigin&&nativeHostRetirement){
        const auto current=nativeHostOrigin->CurrentBinding();
        const auto record=nativeHostRetirement->DurableRetirement();
        const auto world=nativeGameplay->HostWorld();
        const auto status=nativeHostRetirement->Inspect();
        if(current&&record&&world&&record->loss.binding==*current&&status.lostIncarnationFenced
            &&status.storageHealthy&&status.privateActionsBlocked
            &&world->world==current->actor.world&&world->session==current->session
            &&world->controller==LocalControllerId(control)&&current->controller==world->controller){
            if(!nativeRetiredWorldClockProbeEntered){
                nativeRetiredWorldClockProbeEntered=true;nativeRetiredWorldClockProbeFirstDate=std::floor(date->ToDouble());
                Log(nativeRetiredWorldClockProbeEnabled
                    ?"retired_world_clock_probe entered=1 durable_original_loss=1 private_actions_blocked=1 max_days=16 production_replacement=0"
                    :"host_retired_world_clock active=1 durable_original_loss=1 stock_actions_blocked=1 native_save_loss_preserved=1 replacement_pending=1");
            }
            if(nativeRetiredWorldClockProbeEnabled&&std::floor(date->ToDouble())-nativeRetiredWorldClockProbeFirstDate>=16){
                nativeRetiredWorldClockProbeFinished=true;
                Log("retired_world_clock_probe completed=1 native_days=16 loss_flag_restored=1 production_replacement=0");
            }else retiredWorldProbe=true;
        }
    }
    // startgame2 is a one-shot forced settlement flag, reset to zero by
    // Other10. Loading/creation readiness comes from the completed lifecycle
    // callbacks instead; never force the loading controller's clock.
    // Native loadgame also reconstructs days after its save-load callback.
    // Leave that replay entirely to the game's original loading path.
    if (!date || !timer || !replay || !std::isfinite(date->ToDouble())
        || !std::isfinite(timer->ToDouble()) || !std::isfinite(replay->ToDouble())
        || replay->ToDouble() >= 0
        || !bankrupt || (bankrupt->ToDouble() != 0&&!retiredWorldProbe)) return false;
    const bool retainedGuest=nativeClientRejoin&&nativeClientRejoin->HoldsRestoredController(LocalControllerId(control));
    if(!retainedGuest){
        if (!engine->CallBuiltin("variable_global_exists", {RValue("stonks_mp_native_world_ready")}).ToBoolean())return false;
        const auto ready = engine->CallBuiltin("variable_global_get", {RValue("stonks_mp_native_world_ready")});
        if (!ready.IsNumberConvertible() || ready.ToDouble() != 1) return false;
    }
    // A native fresh creation mints all approved nonspendable records at its
    // verified completion callback. Ordinary world progress closes that epoch;
    // replay never reaches this ready/onlyload<0 boundary.
    if (freshCapture) freshCapture->Invalidate();
    if (dailyStages && dailyStages->Allowed() && !dailyStages->Installed()) dailyStages->Install(engineThread);
    if (nativeDimPolicy && !nativeDimPolicy->Installed()) nativeDimPolicy->Install(engineThread);
    if (auto* speed = NumberRef(control, "time_speed")) *speed = RValue(2.0);
    if (auto* speed = NumberRef(control, "time_speed_now")) *speed = RValue(2.0);
    const bool guestMirror=nativeClientDay.active||SuppressGuestIndependentDay(control);
    if (!worldClockRate || !worldClockRate->Enter(engineThread,!guestMirror)) {
        clockProbeActive=false;
        if (nativeSession && nativeClockOwned) nativeSession->Stop();
        SetDevelopmentGates(false);
        Log("World clock override disabled: requested rate unavailable");
        return false;
    }
    struct RateScope {~RateScope(){worldClockRate->Leave();}} rateScope;
    auto* tab = NumberRef(global, "vybrano");
    RValue* gatedTab = nullptr;
    if (tab && (tab->ToDouble() == 4 || tab->ToDouble() == 5 || tab->ToDouble() == 31)) gatedTab = tab;
    HostDayCaptureStepScope hostCaptureStep(event);
    {
        ScopedNumber stop(NumberRef(global, "stop"), 0);
        ScopedNumber stopTime(NumberRef(global, "stoptime"), 0);
        // The native timer has a separate windowopen==0 guard even after
        // the surrounding stop/stoptime world-update gates are satisfied.
        ScopedNumber windowOpen(NumberRef(global, "windowopen"), 0);
        ScopedNumber worldTab(gatedTab, 0);
        ScopedNumber retiredClockScope(retiredWorldProbe?bankrupt:nullptr,0);
        struct RetiredStepScope {
            bool previous=nativeRetiredWorldClockScopeActive;
            explicit RetiredStepScope(bool active){nativeRetiredWorldClockScopeActive=active;}
            ~RetiredStepScope(){nativeRetiredWorldClockScopeActive=previous;}
        } retiredStep(retiredWorldProbe);
        // Execute the actual complete controller Step once. Calendar changes,
        // daily effects and settlement remain in their native order.
        if (!event.CalledOriginal()) {
            stonks::timing::Scope timing(transitionTiming,stonks::timing::Category::WorldStep);
            event.Call();
        }
    }
    hostCaptureStep.Returned();
    ++worldSteps;
    const auto currentDate = Member(control, "mydatetime");
    if (currentDate != lastWorldDate) {
        lastWorldDate = currentDate;
        Log("clock_probe date=" + currentDate + " steps=" + std::to_string(worldSteps)
            + " settlement_events=" + std::to_string(settlementEvents)
            + " scaled_steps=" + std::to_string(worldClockRate->ScaledSteps()) + " rate=" + std::to_string(worldClockRate->ActualRate())
            + " local_tab=" + Member(global, "vybrano")
            + " local_stop=" + Member(global, "stop") + " local_stoptime=" + Member(global, "stoptime"));
    }
    return true;
}

bool HandleNativeClientDayEvent(EngineCodeEvent& event) {
    auto& day=nativeClientDay;
    if(!day.enabled||GetCurrentThreadId()!=engineThread)return false;
    const auto* code=std::get<2>(event.Arguments());const auto* name=code?code->GetName():nullptr;
    if(!name)return false;
    const bool step=std::strcmp(name,"gml_Object_o_control_Step_0")==0;
    const bool settlement=std::strcmp(name,"gml_Object_o_control_Other_10")==0;
    if(!step&&!settlement)return false;
    auto* self=std::get<0>(event.Arguments());const auto local=CurrentLocalCharacter();
    if(!nativeSession||nativeSession->Hosting()||!local||local->controller!=LocalControllerId(self))return false;
    const auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    const auto expected=base+(step?(currentBuild==&builds[0]?0x1ca7530u:0x1ca78b0u)
        :(currentBuild==&builds[0]?0x1cc1350u:0x1cc16d0u));
    const bool pinned=code->m_Functions&&reinterpret_cast<const void*>(code->m_Functions->m_CodeFunction)==expected;
    if(!day.active){
        if(step&&pinned&&!event.CalledOriginal()){
            day.observedControl=self;day.observedStep=const_cast<CCode*>(code);day.controller=local->controller;
        }
        return false;
    }
    if(day.faulted||!pinned||self!=day.observedControl||event.CalledOriginal()
        ||(step&&(code!=day.observedStep||++day.steps!=1))
        ||(settlement&&(day.steps!=1||++day.settlements!=1))){
        day.faulted=true;if(!event.CalledOriginal())event.Override(true);return true;
    }
    if(settlement)return false; // existing dispatcher calls the exact original
    // Ordered guest days enter here before the ordinary options handler.
    // Preserve the same input mask while the native settings menu owns input;
    // otherwise a settings click could also act on the reactivated character.
    if(optionsClock&&optionsClock->HandleControl(event,name,clockProbeActive,RunClockProbe))return true;
    if(!RunClockProbe(event,name)){
        day.faulted=true;if(!event.CalledOriginal())event.Override(true);
    }
    return true;
}
bool RunNativeClientDay(const stonks::game::JoinBootstrap& joined,
    const stonks::clientcharacter::LocalCharacter& local,const stonks::clientworld::Snapshot& frame,
    const stonks::clientworld::Clock& localClock){
    auto& day=nativeClientDay;
    if(!day.enabled||!lastGuestWorldSnapshot)return true;
    const auto report=[&](const char* stage){
        if(day.diagnostic!=stage){day.diagnostic=stage;Log(std::string("native_client_day pending stage=")+stage+" complete_world=0");}
        return false;
    };
    if(GetCurrentThreadId()!=engineThread||day.active||day.faulted)return report("recovery_required");
    if(!nativeGuestCompanyDelete||!nativeGuestCompanyDelete->Installed())return report("company_delete_guard_unavailable");
    const auto& previous=*lastGuestWorldSnapshot;
    if(previous.world!=joined.permit.world||previous.session!=joined.session
        ||frame.world!=previous.world||frame.session!=previous.session)return report("context_changed");
    const auto delta=stonks::clientworld::detail::NativeDayDistance(previous.clock.nativeDate,frame.clock.nativeDate);
    if(!delta)return report("invalid_day_frame");
    if(*delta==0)return true;
    if(frame.sequence<=previous.sequence||frame.economicRevision<previous.economicRevision)return report("stale_day_frame");
    if(*delta!=1){
        if(day.diagnostic!="ordered_day_history_required"){
            std::ostringstream detail;detail<<std::setprecision(17)
                <<"native_client_day gap previous="<<previous.clock.nativeDate<<" incoming="<<frame.clock.nativeDate
                <<" previous_sequence="<<previous.sequence<<" incoming_sequence="<<frame.sequence;
            Log(detail.str());
        }
        return report("ordered_day_history_required");
    }
    // A native body that returned is never retried if its following mirror
    // has to wait/retry. A later day cannot overtake that reconciliation.
    if(day.attempted)return day.returned&&day.targetDate==frame.clock.nativeDate;
    if(!clockProbeActive||!day.observedControl||!day.observedStep||day.controller!=local.controller)
        return report("waiting_for_native_step");
    if((nativeClientTrades&&nativeClientTrades->PersonalDayReserved())
        ||(saveEvidence&&saveEvidence->ClientCheckpointBusy()))return report("waiting_for_transaction_or_save");
    const auto source=nativeSession?nativeSession->GetJoinBootstrap():std::nullopt;
    if(!source||source->session!=joined.session||source->player!=joined.player
        ||source->connectionGeneration!=joined.connectionGeneration)return report("connection_changed");
    const auto controlType=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
    if(engine->CallBuiltin("instance_number",{controlType}).ToDouble()!=1)return report("controller_unavailable");
    const auto control=engine->CallBuiltin("instance_find",{controlType,RValue(0)});
    if(engine->CallBuiltin("variable_instance_get",{control,RValue("id")}).ToInt64()!=local.controller
        ||LocalControllerId(day.observedControl)!=local.controller)return report("controller_changed");
    const auto field=[&](const char* name){return engine->CallBuiltin("variable_instance_get",{control,RValue(name)}).ToDouble();};
    const auto date=engine->CallBuiltin("variable_global_get",{RValue("mydata")}).ToDouble();
    if(date!=lastGuestLocalClock.nativeDate)return report("previous_global_date");
    if(field("mydatetime")!=lastGuestLocalClock.nativeDateTime)return report("previous_controller_date");
    if(field("onlyload")>=0)return report("previous_loading");
    if(field("startgame2")!=0)return report("previous_starting");
    if(field("newday")!=0)return report("previous_day_not_finished");
    const auto timer=field("timer");if(!std::isfinite(timer)||timer<0||timer>100)return report("native_timer_unavailable");
    if(!nativeClientWorld)return report("world_adapter_unavailable");
    const auto capacity=nativeClientWorld->CheckLocalDayCapacity();
    if(capacity.code!=stonks::clientworld::Code::Captured)return report(capacity.stage);
    day.attempted=true;day.returned=false;day.steps=0;day.settlements=0;day.targetDate=frame.clock.nativeDate;
    day.active=true;struct Finish {NativeClientDay& day;~Finish(){day.active=false;}}finish{day};
    // Trigger the actual ready Step's existing date_inc_day -> user-event0
    // path. Its regular increment remains zero; no client clock runs freely.
    // No financial member, date, daily script address or code is taken from a
    // packet. Native Step performs all calendar/personal work in native order.
    const char* attemptStage="resolve_old_day_offers";
    stonks::gameplay::NativeDayUiScope menuReceivers(*engine);
    try{
        // This is the same old-date boundary used by the world worker. Clients
        // do not own its regular-increment hook: their day comes from the
        // authenticated ordered frame above, once per attempted native body.
        if(nativeClientTrades)nativeClientTrades->ObservePersonalShares("before_old_day_offers");
        DispatchBeforeDayRollover(control);
        if(nativeClientTrades)nativeClientTrades->ObservePersonalShares("after_old_day_offers");
        if(day.faulted)throw 1;
        attemptStage="isolate_native_menu_receivers";
        if(!menuReceivers.Hide())throw 1;
        attemptStage="set_native_timer";
        engine->CallBuiltin("variable_instance_set",{control,RValue("timer"),RValue(100.1)});
        attemptStage="perform_native_step";
        RValue output;const auto status=engine->CallBuiltinEx(output,"event_perform",day.observedControl,day.observedControl,{RValue(3),RValue(0)});
        attemptStage="restore_native_menu_receivers";
        if(!menuReceivers.Restore())throw 1;
        if(nativeClientTrades)nativeClientTrades->ObservePersonalShares("after_native_day");
        attemptStage="verify_native_day";
        const auto matches=[&](double actual,double expected){
            const bool projected=localClock.nativeDate!=frame.clock.nativeDate
                ||lastGuestLocalClock.nativeDate!=previous.clock.nativeDate;
            return actual==expected||((projected||rejoinDays.Active())
                &&stonks::clientworld::detail::ReplayDateMatches(actual,expected));
        };
        const auto actualDate=engine->CallBuiltin("variable_global_get",{RValue("mydata")}).ToDouble();
        const auto actualTime=field("mydatetime");
        // January 1 can reconstruct local midnight an hour away from
        // the projected host value. Never replay that completed settlement.
        const auto sameCivilDay=[&](double raw){
            const RValue value(raw);
            return engine->CallBuiltin("date_get_year",{value}).ToDouble()==localClock.year
                &&engine->CallBuiltin("date_get_month",{value}).ToDouble()==localClock.month
                &&engine->CallBuiltin("date_get_day",{value}).ToDouble()==localClock.day;
        };
        const bool aligned=matches(actualDate,localClock.nativeDate)&&matches(actualTime,localClock.nativeDateTime);
        const bool shifted=!aligned&&previous.clock.month==12&&previous.clock.day==31
            &&previous.clock.year+1==localClock.year
            &&stonks::clientworld::detail::NewYearClockShift(localClock.month,localClock.day,
                actualDate,actualTime,localClock.nativeDate,localClock.nativeDateTime)
            &&sameCivilDay(actualDate)&&sameCivilDay(actualTime);
        if(!AurieSuccess(status)||day.faulted||day.steps!=1||day.settlements!=1||(!aligned&&!shifted)){
            Log("native_client_day failed_shape call_ok="+std::to_string(AurieSuccess(status))
                +" hook_fault="+std::to_string(day.faulted)+" steps="+std::to_string(day.steps)
                +" settlements="+std::to_string(day.settlements)
                +" date_match="+std::to_string(matches(actualDate,localClock.nativeDate))
                +" datetime_match="+std::to_string(matches(actualTime,localClock.nativeDateTime))
                +" date_delta_ms="+std::to_string((actualDate-localClock.nativeDate)*86400000.0)
                +" datetime_delta_ms="+std::to_string((actualTime-localClock.nativeDateTime)*86400000.0));
            throw 1;
        }
        // ApplyHost writes both exact projected timestamps immediately after return.
        if(shifted)Log("native_client_day new_year_clock_shift=1 settlement_replayed=0");
        day.returned=true;day.diagnostic.clear();++day.completed;
        Log("native_client_day completed="+std::to_string(day.completed)+" host_sequence="+std::to_string(frame.sequence)
            +" date="+std::to_string(frame.clock.nativeDate)+" native_steps=1 native_settlements=1 menu_receivers_hidden="+std::to_string(menuReceivers.Count())+" complete_world=0 checkpoint_proven=0");
        return true;
    }catch(...){const auto menusRestored=menuReceivers.Restore();Log(std::string("native_client_day failed_stage=")+attemptStage+" menu_receivers_restored="+std::to_string(menusRestored)+" no_retry=1");day.faulted=true;return report("attempted_native_day_failed_no_retry");}
}
bool HandleHostCreationEvent(EngineCodeEvent& event,const char* name) {
    const bool controllerCreate=name&&std::strcmp(name,"gml_Object_o_control_Create_0")==0;
    const auto calendarCreate=[&]{if(controllerCreate&&nativeCalendarObserver){
        const bool bound=nativeCalendarObserver->BeforeControllerCreate(std::get<0>(event.Arguments()));
        Log("calendar_observer create_generation="+std::to_string(nativeCalendarObserver->Inspect().generations)+" context_bound="+std::to_string(bound));
    }};
    if(name&&nativeHostLoad&&nativeHostLoad->OwnsContinuation()){
        if(std::strcmp(name,"gml_Object_o_startgame_Step_0")==0){
            if(!nativeHostLoad->BeforeStartup(std::get<0>(event.Arguments())))event.Override(true);
            else if(!event.CalledOriginal())event.Call();
            return true;
        }
        if(controllerCreate&&nativeHostLoad->Loading()){
            nativeHostLoad->BeforeControllerCreate(std::get<0>(event.Arguments()));
            calendarCreate();if(!event.CalledOriginal())event.Call();return true;
        }
    }
    if(name&&nativeClientRejoin&&nativeClientRejoin->OwnsLoadContinuation()){
        if(std::strcmp(name,"gml_Object_o_startgame_Step_0")==0){
            if(!nativeClientRejoin->BeforeStartgameStep(std::get<0>(event.Arguments())))event.Override(true);
            else if(!event.CalledOriginal())event.Call();
            return true;
        }
        if(std::strcmp(name,"gml_Object_o_control_Create_0")==0
            &&nativeClientRejoin->CurrentPhase()==stonks::clientrejoin::Phase::Loading){
            // An exact leased native LOAD initializes this controller. It is
            // outside fresh-character assignment and pre-perk cash grants.
            calendarCreate();
            if(!event.CalledOriginal())event.Call();
            return true;
        }
    }
    if(!nativeHostCreation||!name){calendarCreate();return false;}
    const bool profileOnly=multiplayerProfile&&multiplayerProfile->Inspect().requested&&!multiplayerProfile->AllowsSinglePlayerStart();
    if(!nativeHostCreation->OwnsContinuation()&&!profileOnly){calendarCreate();return false;}
    if(std::strcmp(name,"gml_Object_o_startgame_Step_0")==0) {
        if(!nativeHostCreation->BeforeStartgameStep(std::get<0>(event.Arguments()))) {
            event.Override(true);return true;
        }
        if(!event.CalledOriginal())event.Call();
        return true;
    }
    if(std::strcmp(name,"gml_Object_o_control_Create_0")==0) {
        nativeHostCreation->BeforeControllerCreate(std::get<0>(event.Arguments()));
        calendarCreate();
        // Allocation has already occurred: never leave an uninitialized live
        // controller by skipping Create. Prevention is the startup Step gate.
        if(!event.CalledOriginal())event.Call();
        nativeHostCreation->AfterControllerCreate();
        if(nativeHostCreation->AuthorityKind()==stonks::titlemenu::CreationAuthorityKind::ClientLocal
            &&nativeClientCharacter&&!nativeClientCharacter->AfterControllerCreate(engineThread)){
            nativeHostCreation->FailClientCreation();
            Log("native_client_character pre_perk_grant_rejected continuation_failed=1");
        }
        return true;
    }
    return false;
}
bool HandleToolbarCommandEvent(EngineCodeEvent& event,const char* name) {
    if(!nativeToolbarCommand||!name||event.CalledOriginal()
        ||std::strcmp(name,"gml_Object_o_control_Step_2")!=0)return false;
    if(!nativeToolbarCommand->BeginEndStep(name,std::get<0>(event.Arguments()),clockProbeActive))return false;
    struct End {~End(){nativeToolbarCommand->EndEndStep();}} end;
    event.Call();
    return true;
}
bool HandleNativeHostStockEvent(EngineCodeEvent& event,const char* name) {
    if(name&&std::strcmp(name,stonks::gameplay::HostStockEventName)==0&&nativeSession&&nativeSession->Hosting()
        &&nativeHostOrigin&&nativeHostRetirement){
        const auto binding=nativeHostOrigin->CurrentBinding();
        if(binding&&nativeHostRetirement->BlocksPrivateActions(binding->actor)){
            if(!event.CalledOriginal())event.Override(true);
            else if(nativeGameplay)nativeGameplay->Suspend();
            return true;
        }
    }
    if(name&&std::strcmp(name,stonks::gameplay::HostStockEventName)==0&&nativeClientRejoin
        &&nativeSession&&!nativeSession->Hosting()&&!nativeClientRejoin->Current()){
        const auto object=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        if(engine->CallBuiltin("instance_number",{object}).ToDouble()==1){
            const auto control=engine->CallBuiltin("instance_find",{object,RValue(0)});
            const auto id=engine->CallBuiltin("variable_instance_get",{control,RValue("id")}).ToInt64();
            if(nativeClientRejoin->OwnsRestoredController(id)){
                if(!event.CalledOriginal())event.Override(true);
                return true; // Pending/failed restoration cannot run a vanilla fill.
            }
        }
    }
    if(rejoinDays.Active()&&name&&!std::strcmp(name,stonks::gameplay::HostStockEventName)){
        event.Override(true);return true;
    }
    if(nativeClientTrades&&nativeClientTrades->HandleStock(event,engineThread,name))return true;
    if(name&&std::strcmp(name,stonks::gameplay::HostStockEventName)==0&&nativeSession&&!nativeSession->Hosting()
        &&CurrentLocalCharacter()){
        // A completed native guest may exist before its first world/escrow
        // adapter is ready. Never let that gap run a divergent native fill.
        if(!event.CalledOriginal())event.Override(true);
        engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_guest_trade_status"),RValue("Waiting for the host's trading state.")});
        return true;
    }
    if(name&&std::strcmp(name,stonks::gameplay::HostStockEventName)==0&&nativeClientWorld&&nativeClientWorld->GuestBound()
        &&nativeWorldController>=0){
        const auto asset=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        const auto actual=engine->CallBuiltin("instance_find",{asset,RValue(0)});
        if(!engine->CallBuiltin("instance_exists",{actual}).ToBoolean()){if(!event.CalledOriginal())event.Override(true);return true;}
        const auto id=engine->CallBuiltin("variable_instance_get",{actual,RValue("id")}).ToInt64();
        if(nativeClientWorld->SuppressIndependentClock(id)){
            // Until the host receipt/escrow adapter is attached, never let a
            // mirrored client silently complete a private divergent purchase.
            if(!event.CalledOriginal())event.Override(true);
            engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_guest_trade_status"),RValue("Host-approved trading is not enabled in this development build.")});
            return true;
        }
    }
    if(!nativeGameplay||!name||std::strcmp(name,stonks::gameplay::HostStockEventName)!=0
        ||!nativeGameplay->Active())return false;
    if(event.CalledOriginal()){nativeGameplay->Suspend();return true;}
    // Snapshot current native holdings and the SAME ledger's available supply
    // before inspecting the entire basket. Predicate calls remain read-only.
    if(!nativeGameplay->ReconcileNativeHostStock()){event.Override(true);return true;}
    const auto decision=stonks::gameplay::BeforeNativeHostStock(*engine,currentBuild==&builds[0],engineThread,
        std::get<0>(event.Arguments()),std::get<2>(event.Arguments()),true,false,
        [](unsigned slot,std::int64_t delta){return nativeGameplay->BeforeNativeHostStock(slot,delta);});
    if(!decision.AllowOriginal()){
        Log(std::string("gameplay native_stock_rejected code=")+stonks::gameplay::HostStockCodeName(decision.code));
        event.Override(true);return true;
    }
    struct Finish {bool returned=false;~Finish(){if(!returned&&nativeGameplay)nativeGameplay->Suspend();}} finish;
    event.Call();finish.returned=true;
    // Reconcile owns both real failure fencing and pending-source deferral.
    // An already-returned original must not turn the latter into a fault.
    nativeGameplay->ReconcileNativeHostStock();
    return true;
}
bool HandleSaveEvidenceEvent(EngineCodeEvent& event,const char* name) {
    if(!saveEvidence||!name||!engineThread||GetCurrentThreadId()!=engineThread||event.CalledOriginal())return false;
    const bool async=std::strcmp(name,"gml_Object_o_cursor_Other_72")==0;
    const bool alarm=std::strcmp(name,"gml_Object_o_control_Alarm_1")==0;
    if(!async&&!alarm)return false;
    const auto pins=stonks::checkpoint::NativePins(currentBuild==&builds[0]
        ?stonks::hostopening::Edition::Steam:stonks::hostopening::Edition::Gog);
    const auto code=std::get<2>(event.Arguments());
    if(!pins||!code||!code->m_Functions)return false;
    const auto entry=async?pins->asyncEntry:pins->alarm1Entry;
    const auto actual=reinterpret_cast<std::uintptr_t>(code->m_Functions->m_CodeFunction);
    if(actual!=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr))+entry)return false;
    const bool matching=async?saveEvidence->BeforeCursorOther72(std::get<0>(event.Arguments()),entry)
        :saveEvidence->BeforeControlAlarm1(std::get<0>(event.Arguments()),entry);
    if(!matching)return false;
    struct Exit {bool returned=false;~Exit(){if(!returned)saveEvidence->OriginalAborted();}} exit;
    event.Call(); // whole original exactly once, including nested native scripts
    exit.returned=true;
    if(async)saveEvidence->AfterCursorOther72();else saveEvidence->AfterControlAlarm1();
    return true;
}
bool HandleHostLoadEvent(EngineCodeEvent& event,const char* name){
    if(!nativeHostLoad||!nativeHostLoad->OwnsContinuation()||!name||event.CalledOriginal())return false;
    if(nativeHostLoad->Ready())return false;
    auto* owner=nativeHostLoad.get();auto* self=std::get<0>(event.Arguments());auto* code=std::get<2>(event.Arguments());
    if(!std::strcmp(name,"gml_Object_o_control_Step_0")){
        const auto policy=owner->BeginStep(self,code);
        if(policy==stonks::clientrejoin::OwnedStep::NotOwned)return false;
        if(policy!=stonks::clientrejoin::OwnedStep::Forward){event.Override(true);return true;}
        struct Post{stonks::hostload::NativeHostLoad* owner;CInstance* self;CCode* code;bool returned=false;
            ~Post(){owner->EndStep(self,code,returned);}}post{owner,self,code};
        event.Call();post.returned=true;return true;
    }
    if(!std::strcmp(name,"gml_Object_o_control_Other_10")){
        RValue id;if(!self||!AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,id))||!owner->OwnsController(id.ToInt64()))return false;
        if(!owner->BeginChild(self,code)){event.Override(true);return true;}
        struct Post{stonks::hostload::NativeHostLoad* owner;CInstance* self;CCode* code;bool returned=false;
            ~Post(){owner->EndChild(self,code,returned);}}post{owner,self,code};
        event.Call();post.returned=true;return true;
    }
    if(!std::strcmp(name,"gml_Object_o_control_Alarm_1")){
        if(!owner->BeginAlarm(self,code)){
            RValue id;if(self&&AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,id))&&owner->OwnsController(id.ToInt64())){event.Override(true);return true;}
            return false;
        }
        struct Post{stonks::hostload::NativeHostLoad* owner;CInstance* self;CCode* code;bool returned=false;
            ~Post(){owner->EndAlarm(self,code,returned);}}post{owner,self,code};
        if(!HandleSaveEvidenceEvent(event,name))event.Call();post.returned=true;return true;
    }
    if(std::strcmp(name,"gml_Object_o_cursor_Other_72")||!owner->Loading()||nativeHostLoadAsyncOwner)return false;
    const auto pins=stonks::checkpoint::NativePins(currentBuild==&builds[0]?stonks::hostopening::Edition::Steam:stonks::hostopening::Edition::Gog);
    if(!pins||!self||!code||!code->m_Functions||reinterpret_cast<std::uintptr_t>(code->m_Functions->m_CodeFunction)
        !=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr))+pins->asyncEntry)return false;
    const auto type=engine->CallBuiltin("asset_get_index",{RValue("o_cursor")});
    if(engine->CallBuiltin("instance_number",{type}).ToDouble()!=1)return false;
    const auto cursor=engine->CallBuiltin("instance_find",{type,RValue(0.0)});RValue id;
    if(!AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,id))||id.ToInt64()!=engine->CallBuiltin("variable_instance_get",{cursor,RValue("id")}).ToInt64())return false;
    nativeHostLoadAsyncOwner=owner;nativeHostLoadAsyncCursor=self;nativeHostLoadAsyncImmediate=0;
    struct Post{bool returned=false;~Post(){auto* owner=nativeHostLoadAsyncOwner;const auto count=nativeHostLoadAsyncImmediate;
        nativeHostLoadAsyncOwner=nullptr;nativeHostLoadAsyncCursor=nullptr;nativeHostLoadAsyncImmediate=0;
        if(owner&&(!returned||count))owner->ScriptReturned(returned&&count==1);}}post;
    if(!HandleSaveEvidenceEvent(event,name))event.Call();post.returned=true;return true;
}
bool HandleRejoinAsyncEvent(EngineCodeEvent& event,const char* name){
    if(!name||std::strcmp(name,"gml_Object_o_cursor_Other_72")||event.CalledOriginal()||nativeRejoinAsyncOwner
        ||!nativeClientRejoin||!nativeClientRejoin->OwnsLoadContinuation()
        ||nativeClientRejoin->CurrentPhase()!=stonks::clientrejoin::Phase::Loading)return false;
    const auto pins=stonks::checkpoint::NativePins(currentBuild==&builds[0]?stonks::hostopening::Edition::Steam:stonks::hostopening::Edition::Gog);
    const auto code=std::get<2>(event.Arguments());const auto self=std::get<0>(event.Arguments());
    if(!pins||!code||!code->m_Functions||reinterpret_cast<std::uintptr_t>(code->m_Functions->m_CodeFunction)
        !=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr))+pins->asyncEntry)return false;
    const auto type=engine->CallBuiltin("asset_get_index",{RValue("o_cursor")});
    if(engine->CallBuiltin("instance_number",{type}).ToDouble()!=1)return false;
    const auto cursor=engine->CallBuiltin("instance_find",{type,RValue(0)});
    const auto id=engine->CallBuiltin("variable_instance_get",{cursor,RValue("id")});RValue actualId;
    if(!self||!AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,actualId)))return false;
    const auto actual=actualId.ToInt64();if(actual<0||actual>INT32_MAX||actual!=id.ToInt64())return false;
    nativeRejoinAsyncOwner=nativeClientRejoin.get();nativeRejoinAsyncCursor=self;nativeRejoinAsyncImmediate=0;
    struct Finish {bool returned=false;~Finish(){
        auto* owner=nativeRejoinAsyncOwner;const auto count=nativeRejoinAsyncImmediate;
        nativeRejoinAsyncOwner=nullptr;nativeRejoinAsyncCursor=nullptr;nativeRejoinAsyncImmediate=0;
        if(owner&&nativeClientRejoin.get()==owner&&(!returned||count))owner->ObserveNativeLoadScriptOutcome(returned&&count==1);
    }} finish;
    // Compose with the existing save evidence wrapper; neither layer may
    // execute or schedule a second original async event.
    if(!HandleSaveEvidenceEvent(event,name))event.Call();
    finish.returned=true;return true;
}
bool HandleRejoinWarmupAlarm1(EngineCodeEvent& event,const char* name){
    if(!name||std::strcmp(name,"gml_Object_o_control_Alarm_1")||event.CalledOriginal()
        ||!nativeClientRejoin)return false;
    auto* owner=nativeClientRejoin.get();const auto self=std::get<0>(event.Arguments());const auto code=std::get<2>(event.Arguments());
    if(!owner->BeforeWarmupAlarm1(self,code))return false;
    struct Finish {stonks::clientrejoin::NativeClientRejoin* owner;bool returned=false;
        ~Finish(){if(!returned&&nativeClientRejoin.get()==owner)owner->Invalidate();}}finish{owner};
    // Compose with existing cold-save evidence; only this actual original is
    // forwarded, including all of its nested native work and normal cleanup.
    if(!HandleSaveEvidenceEvent(event,name))event.Call();
    finish.returned=true;
    if(nativeClientRejoin.get()==owner)owner->AfterWarmupAlarm1(self,code);
    return true;
}
bool HandleRejoinReconstructionStep(EngineCodeEvent& event,const char* name){
    if(!name||std::strcmp(name,"gml_Object_o_control_Step_0")||event.CalledOriginal()
        ||!nativeClientRejoin)return false;
    auto* owner=nativeClientRejoin.get();const auto self=std::get<0>(event.Arguments());const auto code=std::get<2>(event.Arguments());
    const auto policy=owner->BeginReconstructionStep(self,code);
    if(policy==stonks::clientrejoin::OwnedStep::NotOwned)return false;
    if(policy!=stonks::clientrejoin::OwnedStep::Forward){event.Override(true);return true;}
    struct Finish {stonks::clientrejoin::NativeClientRejoin* owner;CInstance* self;CCode* code;bool returned=false;
        ~Finish(){if(nativeClientRejoin.get()==owner)owner->AfterReconstructionStep(self,code,returned);}
    }finish{owner,self,code};
    // Native reconstruction owns this WHOLE original. No clock/stop/window/
    // tab overrides, market publication or manual child invocation are allowed.
    event.Call();finish.returned=true;return true;
}
bool HandleRejoinReconstructionSettlement(EngineCodeEvent& event,const char* name){
    if(!name||std::strcmp(name,"gml_Object_o_control_Other_10")||event.CalledOriginal()
        ||!nativeClientRejoin)return false;
    auto* owner=nativeClientRejoin.get();const auto self=std::get<0>(event.Arguments());const auto code=std::get<2>(event.Arguments());
    if(!owner->AllowReconstructionSettlement(self,code))return false;
    struct Finish {stonks::clientrejoin::NativeClientRejoin* owner;CInstance* self;CCode* code;bool returned=false;
        ~Finish(){if(nativeClientRejoin.get()==owner)owner->AfterReconstructionSettlement(self,code,returned);}
    }finish{owner,self,code};
    // This is the source-needed child dispatched by the original leased Step,
    // never a synthetic settlement or an independently simulated guest day.
    event.Call();finish.returned=true;return true;
}
// Only an established character with a known wallet state may continue.
// While the private channel is down no local gameplay Step may run. Keep
// rendering and pumping the same window. The host continues independently.
struct LiveRecovery {
    enum class Phase { Playing, Draining, Joining, CatchingUp, Reload };
    Phase phase=Phase::Playing;
    stonks::game::JoinBootstrap owner{};
    std::uint64_t deadline=0;
    unsigned settled=0;
    bool execution=false,checkout=false;
    std::optional<stonks::custody::Key> saving;
    std::optional<stonks::clientcharacter::LocalCharacter> saveOwner;
    std::uint64_t retryAt=0;
    unsigned retries=0;
    bool Active()const{return phase!=Phase::Playing;}
    // Pause the controller's one-shot timers along with its Step events.
    // Keep each due timer on the original instance so destruction cancels
    // it and the engine, not the reconnect code, dispatches it on resume.
    void DeferAlarm(CInstance* self,std::string_view name){
        if(!self||phase==Phase::Reload)return;
        const auto at=name.rfind("_Alarm_");
        if(at==std::string_view::npos)return;
        int index=-1;
        const auto end=name.data()+name.size();
        const auto parsed=std::from_chars(name.data()+at+7,end,index);
        if(parsed.ec!=std::errc{}||parsed.ptr!=end||index<0||index>=12)return;
        RValue due;
        if(!AurieSuccess(engine->GetBuiltin("alarm",self,index,due))
            ||!due.IsNumberConvertible()||due.ToDouble()>0)return;
        RValue next(1.0);
        if(AurieSuccess(engine->SetBuiltin("alarm",self,index,next))&&!(deferredAlarms&(1u<<index))){
            deferredAlarms|=1u<<index;
            Log("live_reconnect deferred_timer="+std::string(name));
        }
    }
    unsigned deferredAlarms=0;
    void Reload(const char* reason){
        if(phase==Phase::Reload)return;
        phase=Phase::Reload;
        Log(std::string("live_reconnect reload_required stage=")+reason);
        rejoinDays.Status("Offline - restart and load");
        nativeSession->Stop();
    }
    bool Tick(){
        using stonks::game::SavedPlayerJoin;
        const auto now=GetTickCount64();
        if(!Active()){
            if(!lastGuestWorldSnapshot||!nativeWorldBinding||!latestAuthenticatedGuestWorldSource
                ||!nativeClientDay.enabled||!nativeSession->GuestLinkInterrupted())return false;
            owner=*latestAuthenticatedGuestWorldSource;
            phase=Phase::Draining;deadline=now+30000;settled=nativeClientDay.completed;
            Log("live_reconnect link_lost day="+std::to_string(static_cast<unsigned>(lastGuestWorldSnapshot->clock.nativeDate)));
            execution=nativeClientTrades&&!nativeClientTrades->QuiescentForRetirement();
            if(nativeGuestRetirementReport.source||nativeClientDay.active||nativeClientDay.attempted
                ||nativeClientDay.faulted||rejoinDays.Active()||clientCheckpointStoreFailed
                ||(execution&&nativeClientProperties&&!nativeClientProperties->Quiescent())
                ||(execution&&!nativeClientTrades->RetainInterruptedExecution())){
                Reload("operation_pending");return true;
            }
            const bool writing=saveEvidence&&saveEvidence->ClientCheckpointBusy();
            if(pendingOpeningSave||writing){
                // CurrentLocalCharacter requires a live transport. Bind only
                // to the wallet already installed for the interrupted player.
                if(nativeClientTrades)saveOwner=nativeClientTrades->InterruptedSaveOwner(owner);
                if(!saveOwner||saveOwner->controller!=nativeClientDay.controller
                    ||(pendingOpeningSave&&!stonks::clientwallet::SameCharacter(*pendingOpeningSave,*saveOwner))){
                    Reload("save_owner");return true;
                }
            }
            if(pendingOpeningSave){
                // This request has not called the serializer. Keep it queued
                // until the fresh authenticated mirror has installed history.
                openingHistoryReady=false;
                Log("live_reconnect retained_queued_save=1");
            }
            if(writing){
                const auto ticket=saveEvidence->ClientCheckpointTicket();
                if(!clientCheckpointStoreEnabled||!ticket||!saveEvidence->ClientCheckpointEvidence().saveReturned){
                    Reload("unbound_save");return true;
                }
                saving=ticket->generation;
                Log("live_reconnect waiting_for_native_save=1");
            }
            rejoinDays.Reset();rejoinDays.Status("Reconnecting...");
        }
        if(phase==Phase::Reload)return true;
        if(now>=deadline||rejoinDays.failed||nativeClientDay.faulted){
            Reload(now>=deadline?"timeout":"settlement");return true;
        }
        if(phase==Phase::Draining){
            if(saving){
                // Let the original async handlers finish on the old binding.
                // No replacement save, gameplay step or network retry is
                // allowed until the same generation has a durable receipt.
                saveEvidence->Tick();
                TickClientCheckpointEvidence();
                if(clientCheckpointStoreFailed||saveEvidence->ClientCheckpointEvidence().failed){
                    Reload("save_failed");return true;
                }
                if(saveEvidence->ClientCheckpointBusy())return true;
                try{
                    if(!saveOwner||!NativeClientCheckpointRecord(*saveOwner,*saving)){
                        Reload("save_receipt");return true;
                    }
                }catch(...){Reload("save_receipt");return true;}
                saving.reset();
                Log("live_reconnect original_save_committed=1");
            }
            if(execution&&!nativeClientTrades->RetainInterruptedExecution()){Reload("escrow");return true;}
            if(nativeClientProperties){
                using Disconnect=stonks::clientproperties::NativeClientProperties::Disconnect;
                const auto pending=nativeClientProperties->DrainDisconnectedRequests(owner);
                if(pending==Disconnect::Waiting)return true;
                if(pending==Disconnect::Reload){Reload("property_or_checkout");return true;}
                checkout=pending==Disconnect::Checkout;
            }
            const auto result=nativeSession->ResumeInterruptedPlayer(owner);
            if(result==SavedPlayerJoin::Rejected)Reload("channel");
            if(result==SavedPlayerJoin::Started)phase=Phase::Joining;
        }else if(phase==Phase::Joining&&nativeSession->GuestLinkInterrupted()){
            // Allow a transient connect failure to recover within the same
            // deadline. Wait for Stopped before replacing the old worker.
            if(!retryAt)retryAt=now+(500ULL << (std::min)(retries,3u));
            if(now<retryAt)return true;
            const auto result=nativeSession->ResumeInterruptedPlayer(owner);
            if(result==SavedPlayerJoin::Rejected)Reload("retry_channel");
            if(result==SavedPlayerJoin::Started){
                retryAt=0;
                Log("live_reconnect retry="+std::to_string(++retries));
            }
        }else if(phase==Phase::CatchingUp&&checkout){
            if(!nativeClientProperties->ContinueCheckout(engineThread)){Reload("checkout");return true;}
            if(nativeClientProperties->Quiescent()){checkout=false;phase=Phase::Joining;}
        }else if(phase==Phase::CatchingUp&&execution){
            if(!nativeClientTrades->ContinueInterruptedExecution(engineThread)){Reload("trade");return true;}
            if(nativeClientTrades->QuiescentForRetirement()){
                execution=false;phase=Phase::Joining;
                Log("live_reconnect original_order_checkpointed=1");
            }
        }else if(phase==Phase::CatchingUp&&nativeClientTrades){
            nativeClientTrades->Tick(engineThread);
        }
        return true;
    }
    bool Validate(const stonks::game::JoinBootstrap& joined,const stonks::clientworld::Snapshot& incoming){
        if(!Active())return true;
        if(phase==Phase::Draining||phase==Phase::Reload)return false;
        if(owner!=joined||!lastGuestWorldSnapshot){Reload("identity");return false;}
        const auto& prior=*lastGuestWorldSnapshot;
        const auto gap=stonks::clientworld::detail::NativeDayDistance(prior.clock.nativeDate,incoming.clock.nativeDate);
        if(!gap||*gap<0||incoming.sequence<prior.sequence||incoming.economicRevision<prior.economicRevision){
            Reload("world_rewind");return false;
        }
        if(incoming.sequence==prior.sequence)return false;
        if(execution||checkout){
            phase=Phase::CatchingUp;
            rejoinDays.Status(checkout?"Checking transaction...":"Confirming trade...");
            return false;
        }
        if(phase==Phase::Joining){
            phase=Phase::CatchingUp;
            Log("live_reconnect authenticated gap="+std::to_string(*gap));
            if(*gap>1){
                // Unlike save reload, the original day is already installed.
                rejoinDays.first=static_cast<unsigned>(prior.clock.nativeDate);
                rejoinDays.next=rejoinDays.first+1;
            }
        }
        return true;
    }
    void Applied(){
        if(phase!=Phase::CatchingUp)return;
        Log("live_reconnect resumed settlements="+std::to_string(nativeClientDay.completed-settled)
            +" day="+std::to_string(static_cast<unsigned>(lastGuestWorldSnapshot->clock.nativeDate)));
        rejoinDays.Reset();*this={};
    }
} liveRecovery;
void OnCodeDispatch(EngineCodeEvent& event) {
    if (engineReadsDisabled) return;
    if(HandleNativeClientDayEvent(event))return;
    if (insideCallback) {
        // Native world Step can dispatch its settlement as a nested event.
        // Count that dispatch without recursively probing or advancing it.
        const auto nestedCode = std::get<2>(event.Arguments());
        const auto nestedName = nestedCode ? nestedCode->GetName() : nullptr;
        if(GetCurrentThreadId()==engineThread&&HandleHostLoadEvent(event,nestedName))return;
        if(GetCurrentThreadId()==engineThread&&HandleRejoinReconstructionStep(event,nestedName))return;
        if(GetCurrentThreadId()==engineThread&&HandleRejoinReconstructionSettlement(event,nestedName))return;
        if(HandleNativeHostStockEvent(event,nestedName))return;
        if(HandleRejoinWarmupAlarm1(event,nestedName))return;
        if(HandleSaveEvidenceEvent(event,nestedName))return;
        if(GetCurrentThreadId()==engineThread&&HandleHostCreationEvent(event,nestedName))return;
        if (nestedName && optionsClock && optionsClock->Lifecycle(event,
            std::string(nestedName,strnlen(nestedName,180)),clockProbeActive)) return;
        if(GetCurrentThreadId()==engineThread&&HandleToolbarCommandEvent(event,nestedName))return;
        if (nestedName && strcmp(nestedName, "gml_Object_o_control_Other_10") == 0) {
            if(SuppressGuestIndependentDay(std::get<0>(event.Arguments()))){event.Override(true);return;}
            ++settlementEvents;
            stonks::timing::Scope timing(transitionTiming,stonks::timing::Category::Settlement);
            stonks::timing::SettlementStages stages(dailyStages.get());
            if (!event.CalledOriginal()) {CallObservedHostSettlement(event);ObserveCapturedHostSettlement(std::get<0>(event.Arguments()),nestedCode);ObserveSoakSettlement();}
        }
        return;
    }
    insideCallback = true;
    struct Leave { ~Leave() { insideCallback = false; } } leave;
    const auto thread = GetCurrentThreadId();
    if (!engineThread) engineThread = thread;
    if (thread != engineThread) {
        engineReadsDisabled = true;
        Log("Engine callback changed threads; probe disabled");
        return;
    }
    const auto code = std::get<2>(event.Arguments());
    const char* name = code ? code->GetName() : nullptr;
    if (!name) return;
    const std::string eventName(name, strnlen(name, 180));
    // GameMaker consumes one-shot alarms even if we skip the event. A
    // question opened just before a save needs both its text setup and
    // notification filter before its first resumed Step. Keep the normal
    // News path below, but never allow input or answer alarms here.
    const bool questionSetup=eventName=="gml_Object_o_window_q_Alarm_3"
        ||eventName=="gml_Object_o_window_q_Alarm_4";
    if(liveRecovery.Active()&&questionSetup)Log("live_reconnect preserved_setup="+eventName);
    if(liveRecovery.Active()&&eventName.starts_with("gml_Object_")&&!eventName.ends_with("_Create_0")
        &&!questionSetup
        &&eventName.find("_Draw_")==std::string::npos
        &&eventName.find("_Destroy_")==std::string::npos&&eventName.find("_CleanUp_")==std::string::npos
        &&eventName!="gml_Object_o_cursor_Other_72"){
        if(!event.CalledOriginal()&&(eventName.starts_with("gml_Object_o_cursor_Alarm_")
            ||eventName.starts_with("gml_Object_o_control_Alarm_")))
            liveRecovery.DeferAlarm(std::get<0>(event.Arguments()),eventName);
        if(eventName=="gml_Object_o_cursor_Step_1"&&nativeSession){
            nativeSession->Pump();
            liveRecovery.Tick();
            // Recovery suppresses the ordinary cursor Step, including its
            // save pump. Verify the real async files and persist the receipt
            // before making the next host day eligible for delivery.
            if(saveEvidence&&liveRecovery.phase==LiveRecovery::Phase::CatchingUp){
                saveEvidence->Tick();
                TickClientCheckpointEvidence();
            }
        }
        if(!event.CalledOriginal())event.Override(true);
        return;
    }
    if(nativeGuestCompanyDelete&&!nativeGuestCompanyDeleteAttempted&&eventName=="gml_Object_o_pc_menu_Step_0"){
        nativeGuestCompanyDeleteAttempted=true;
        const bool installed=nativeGuestCompanyDelete->Install(engineThread);
        Log(std::string("native_guest_company_delete cold_install=")+(installed?"1":"0")
            +" upstream_bankruptcy_guard="+(nativeGuestCompanyDelete->Installed()?"1":"0")
            +" host_source_observer="+(installed?"1":"0")+" scope=ordered_guest_day host_disposition_delivery=0");
    }
    if(HandleHostLoadEvent(event,name))return;
    if(HandleRejoinReconstructionStep(event,name))return;
    if(HandleRejoinReconstructionSettlement(event,name))return;
    if(nativeWorkerResumeCut&&nativeWorldWorkerStartup==1&&nativeHostLoad&&nativeWorkerConfiguration&&eventName.starts_with("gml_Object_o_saveslots_Step_")){
        const auto& row=nativeWorkerResumeCut->anchor.row;
        stonks::clientcharacter::NativeLoadSelection selection;selection.slot=static_cast<unsigned>(std::stoul(row.slot.substr(9)));selection.prefix=row.prefix;selection.path=row.relativeMainPath.substr(0,row.relativeMainPath.size()-5);selection.index=row.index;selection.sequence=row.sequence;
        const auto route=nativeHostLoad->Route(engineThread,std::get<0>(event.Arguments()),selection,nativeWorkerConfiguration->port,nativeWorkerConfiguration->allInterfaces);
        if(route==stonks::clientcharacter::HostLoadRoute::Rejected){nativeWorldWorkerStartup=4;Log("native_world_worker resume_native_load_rejected=1");}
        else if(route==stonks::clientcharacter::HostLoadRoute::Started){nativeWorldWorkerStartup=2;Log("native_world_worker resume_native_load_started=1");}
        event.Override(true);return;
    }
    if(eventName=="gml_Object_o_control_Step_1"&&!event.CalledOriginal()){
        // The ordinary rejoin pump runs on cursor End Step. A repair's
        // original save additionally needs this actual controller callback.
        if(nativeClientRejoin&&nativeClientRejoin->CurrentPhase()==stonks::clientrejoin::Phase::Repairing)
            TickNativeRejoin(name,std::get<0>(event.Arguments()));
        TickHostedWorldSave(std::get<0>(event.Arguments()));
        ReportNativeCalendar(std::get<0>(event.Arguments()));
        CaptureNativeDayContext(std::get<0>(event.Arguments()));
        InspectNativeFinancialRows(std::get<0>(event.Arguments()));
        CaptureNativeActorCells(std::get<0>(event.Arguments()));
        ProbeNativeFieldContext(std::get<0>(event.Arguments()));
        ProbeNativeSelfDebt(std::get<0>(event.Arguments()));
    }
    if(HandleNativeHostStockEvent(event,name))return;
    if(saveEvidence&&!saveEvidenceAttachAttempted){
        saveEvidenceAttachAttempted=true;
        Log(std::string("save_evidence engine_attach=")+(saveEvidence->AttachEngine(engine,engineThread)?"1":"0"));
    }
    // Explicit local diagnostic only. Install before any native character or
    // load continuation, at the observed title Step. The direct lookup hook
    // remains forwarding except inside its one synchronous read-only probe.
    if(nativeGlobalAverageProbe&&!nativeGlobalAverageInstallAttempted
        &&eventName=="gml_Object_o_pc_menu_Step_0"&&!event.CalledOriginal()){
        const auto control=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        if(engine->CallBuiltin("instance_number",{control}).ToDouble()==0){
            nativeGlobalAverageInstallAttempted=true;
            nativeGlobalAverageInstalled=nativeGlobalAverageProbe->BindEngineThread(engineThread)&&nativeGlobalAverageProbe->Install();
            Log(std::string("native_global_average cold_install=")+(nativeGlobalAverageInstalled?"1":"0")+" read_only_context_only=1 world_continuation=0");
        }
    }
    if(nativeShortCostsProbe&&!nativeShortCostsInstallAttempted
        &&eventName=="gml_Object_o_pc_menu_Step_0"&&!event.CalledOriginal()){
        const auto control=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        if(engine->CallBuiltin("instance_number",{control}).ToDouble()==0){
            nativeShortCostsInstallAttempted=true;
            nativeShortCostsInstalled=nativeShortCostsProbe->BindEngineThread(engineThread)&&nativeShortCostsProbe->Install();
            Log(std::string("native_short_costs cold_install=")+(nativeShortCostsInstalled?"1":"0")+" owned_array_write_only=1 world_continuation=0");
        }
    }
    if(nativeSelfDebtProbe&&!nativeSelfDebtInstallAttempted
        &&eventName=="gml_Object_o_pc_menu_Step_0"&&!event.CalledOriginal()){
        const auto control=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        if(engine->CallBuiltin("instance_number",{control}).ToDouble()==0){
            nativeSelfDebtInstallAttempted=true;
            nativeSelfDebtInstalled=nativeSelfDebtProbe->BindEngineThread(engineThread)&&nativeSelfDebtProbe->Install();
            Log(std::string("native_self_debt cold_install=")+(nativeSelfDebtInstalled?"1":"0")+" private_self_mechanical_only=1 world_continuation=0");
        }
    }
    if(nativeFieldContext&&!nativeFieldContextInstallAttempted
        &&eventName=="gml_Object_o_pc_menu_Step_0"&&!event.CalledOriginal()){
        const auto control=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        if(engine->CallBuiltin("instance_number",{control}).ToDouble()==0){
            nativeFieldContextInstallAttempted=true;
            nativeFieldContextInstalled=nativeFieldContext->BindEngineThread(engineThread)&&nativeFieldContext->Install();
            Log(std::string("field_context cold_install=")+(nativeFieldContextInstalled?"1":"0")+" hook_count=3 whole_actor_ready=0");
        }
    }
    if(nativeFieldContextInstalled&&eventName=="gml_Object_o_pc_menu_Step_0"&&!event.CalledOriginal()){
        ProbeNativeRegistryAtTitle(std::get<0>(event.Arguments()));
        if(controllerLifecycleGate.frozen){event.Override(true);return;}
    }
    if(nativeCalendarObserver&&!nativeCalendarInstallAttempted
        &&eventName=="gml_Object_o_pc_menu_Step_0"&&!event.CalledOriginal()){
        const auto control=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        if(engine->CallBuiltin("instance_number",{control}).ToDouble()==0){
            nativeCalendarInstallAttempted=true;
            nativeCalendarInstalled=nativeCalendarObserver->BindEngineThread(engineThread)&&nativeCalendarObserver->Install();
            Log(std::string("calendar_observer cold_install=")+(nativeCalendarInstalled?"1":"0")+" hook_count=3 original_replay=0");
        }
    }
    if(HandleRejoinAsyncEvent(event,name))return;
    if(HandleRejoinWarmupAlarm1(event,name))return;
    if(HandleSaveEvidenceEvent(event,name))return;
    if(HandleHostCreationEvent(event,name))return;
    if(eventName=="gml_Object_o_saveslots_Draw_0"&&nativeMultiplayerLoadGuard
        &&nativeMultiplayerLoadGuard->NativeSaveMarkerMask()){
        // The original title is normally absent while this native picker is
        // open. Paint only a local affinity label in its native CRT/world pass.
        if(!event.CalledOriginal())event.Call();CInstance* global=nullptr;
        if(AurieSuccess(engine->GetGlobalInstance(&global))&&global){RValue result;
            engine->CallGameScriptEx(result,"gml_Script_mods_call_event",global,global,
                {RValue("mp_setup_world_draw"),RValue(global)});}
        return;
    }
    // Custom multiplayer screens own title input and draw. Keep the native
    // menu from reacting behind them, including gamepad paths, without masking
    // any gameplay/controller event. Draw setup in the native world pass so
    // its boxes and text receive the same CRT filter as the original menu.
    if (eventName=="gml_Object_o_pc_menu_Step_0" || eventName=="gml_Object_o_pc_menu_Draw_0") {
        CInstance* global=nullptr;
        if (AurieSuccess(engine->GetGlobalInstance(&global)) && global) {
            auto* custom=NumberRef(global,"stonks_mp_custom_title_open");
            if (custom && custom->ToDouble()==1) {
                const auto controller=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
                if (engine->CallBuiltin("instance_number",{controller}).ToDouble()==0) {
                    if (eventName=="gml_Object_o_pc_menu_Draw_0") {
                        RValue result;
                        engine->CallGameScriptEx(result,"gml_Script_mods_call_event",global,global,
                            {RValue("mp_setup_world_draw"),RValue(global)});
                    }
                    event.Override(true);
                    return;
                }
            }
        }
    }
    if (eventName=="gml_Object_o_pc_menu_Draw_0" && nativeTitleMenu) {
        stonks::titlemenu::MenuDrawScope menu(nativeTitleMenu.get(),std::get<0>(event.Arguments()),engineThread);
        if (!event.CalledOriginal()) event.Call();
        return;
    }
    // Options reactivates the controller for simulation only. Suppress all
    // its draw passes before topbar/dimming wrappers can call the original.
    if(optionsClock&&eventName.starts_with("gml_Object_o_control_Draw_")
        &&optionsClock->HandleControl(event,eventName,clockProbeActive,RunClockProbe))return;
    if (eventName=="gml_Object_o_control_Draw_73" && nativeTopbar
        && nativeTopbar->BeginDraw(name,std::get<0>(event.Arguments()),clockProbeActive)) {
        const auto shiftedBefore=nativeTopbar->ShiftedCalls();
        {
            struct EndTopbar { stonks::topbar::NativeTopbar* value; ~EndTopbar(){value->EndDraw();} } end{nativeTopbar.get()};
            if (!event.CalledOriginal()) event.Call();
        }
        CInstance* global=nullptr;
        if (AurieSuccess(engine->GetGlobalInstance(&global)) && global) {
            const bool shiftedPair=nativeTopbar->Ready() && nativeTopbar->ShiftedCalls()-shiftedBefore==2;
            if (shiftedPair!=topbarUiReady) {
                topbarUiReady=shiftedPair;
                engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_topbar_ready"),
                    RValue(topbarUiReady ? 1.0 : 0.0)});
            }
            RValue result;
            engine->CallGameScriptEx(result,"gml_Script_mods_call_event",global,global,
                {RValue("mp_topbar_draw"),RValue(global)});
        }
        return;
    }
    if (optionsClock && optionsClock->Lifecycle(event,eventName,clockProbeActive)) return;
    if (nativeSession && (eventName == "gml_Object_o_cursor_Draw_64"
        || eventName == "gml_Object_obj_OLDTVFilter_PresetBase_Draw_64")) {
        // The CRT filter's later GUI pass can cover earlier GUI drawing.
        // Draw after that pass when present; otherwise use the cursor GUI.
        if (!event.CalledOriginal()) event.Call();
        if (eventName == "gml_Object_o_cursor_Draw_64") {
            const auto filter = engine->CallBuiltin("asset_get_index", {RValue("obj_OLDTVFilter_PresetBase")});
            if (engine->CallBuiltin("instance_exists", {filter}).ToBoolean()) return;
        }
        const auto title = engine->CallBuiltin("asset_get_index", {RValue("o_pc_menu")});
        if (engine->CallBuiltin("instance_exists", {title}).ToBoolean()) {
            CInstance* global = nullptr;
            if (AurieSuccess(engine->GetGlobalInstance(&global)) && global) {
                RValue result;
                engine->CallGameScriptEx(result, "gml_Script_mods_call_event", global, global,
                    {RValue("mp_title_draw"), RValue(global)});
            }
        }
        return;
    }
    if (eventName == "gml_Object_o_bar_Destroy_0") activeBarId = -1;
    if (eventName == "gml_Object_o_control_Other_10") {
        if(SuppressGuestIndependentDay(std::get<0>(event.Arguments()))){
            // The full native daily event mixes world and personal effects.
            // Never run a second market and repair it after cash changed.
            // Proven personal-day extraction is a separate explicit pending step.
            event.Override(true);return;
        }
        ++settlementEvents;
        stonks::timing::Scope timing(transitionTiming,stonks::timing::Category::Settlement);
        stonks::timing::SettlementStages stages(dailyStages.get());
        if (!event.CalledOriginal()) {CallObservedHostSettlement(event);ObserveCapturedHostSettlement(std::get<0>(event.Arguments()),code);ObserveSoakSettlement();}
        return;
    }
    if (clockProbeAllowed && eventName == "gml_Object_o_cursor_Step_1") {
        // Restore the menu's captured ready controller before session adapters
        // inspect it. In particular rejoin clock ownership needs an active
        // controller; checking that first would revoke the very lease needed
        // to reactivate it and leave the native menu pausing forever.
        if(optionsClock)optionsClock->Tick(clockProbeActive);
        if(nativeHostLoad)nativeHostLoad->Tick(engineThread);
        if(nativeMultiplayerLoadGuard){
            if(!multiplayerLoadGuardAttempted){multiplayerLoadGuardAttempted=true;
                multiplayerLoadGuardReady=nativeMultiplayerLoadGuard->Install(engineThread);
                Log(std::string("native_multiplayer_load_guard installed=")+(multiplayerLoadGuardReady?"1":"0")+" stage="+nativeMultiplayerLoadGuard->Stage());
            }
            nativeMultiplayerLoadGuard->Tick(engineThread);
            engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_save_marker_mask"),RValue(static_cast<double>(nativeMultiplayerLoadGuard->NativeSaveMarkerMask()))});
            engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_host_marker_mask"),RValue(static_cast<double>(nativeMultiplayerLoadGuard->NativeHostMarkerMask()))});
            if(const auto route=nativeMultiplayerLoadGuard->TakeTitleLoadRoute()){
                nativeTitleLoadSelection=route->selection;
                const char* routeStatus=route->status;
                if(route->selection&&multiplayerProfile&&nativeSession){
                    if(const auto tag=multiplayerProfile->InspectLocalSlot(route->selection->slot)){
                        const stonks::game::SavedPlayerContext expected{tag->context.world,tag->context.player};
                        const auto local=nativeWorldSupervisor?nativeWorldSupervisor->ResumeForCharacter(expected,*route->selection):stonks::worldprocess::SavedWorldStart::NotLocal;
                        const auto resumed=local==stonks::worldprocess::SavedWorldStart::Starting?stonks::game::SavedPlayerJoin::Unavailable:
                            local==stonks::worldprocess::SavedWorldStart::Rejected?stonks::game::SavedPlayerJoin::Rejected:nativeSession->ResumeSavedPlayer(expected);
                        if(local==stonks::worldprocess::SavedWorldStart::Starting)routeStatus="Restoring your hosted world before reconnecting...";
                        if(resumed==stonks::game::SavedPlayerJoin::Started)routeStatus="Reconnecting to this character's saved host...";
                        else if(resumed==stonks::game::SavedPlayerJoin::Rejected)routeStatus="Saved connection unavailable. Use this character's original private invite.";
                    }
                }
                if(nativeTitleLoadSequence<9007199254740000ULL)++nativeTitleLoadSequence;
                engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_load_join_status"),RValue(routeStatus)});
                engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_load_join_request"),RValue(static_cast<double>(nativeTitleLoadSequence))});
                Log(std::string("native_mp_title_load join_redirect=1 tagged_row=")+(route->selection?"1":"0"));
            }
        }
        // Catspeak exposes callable builtins, but a bare `room` identifier is
        // not the runner's built-in variable. Publish a plain trusted room name
        // for HUD visibility; no reference-bit decoding or guessed room IDs.
        RValue nativeRoom;
        if (AurieSuccess(engine->GetBuiltin("room",nullptr,NULL_INDEX,nativeRoom))) {
            const auto roomName=engine->CallBuiltin("room_get_name",{nativeRoom});
            if (roomName.m_Kind==VALUE_STRING && roomName.ToString()!=uiRoomName) {
                uiRoomName=roomName.ToString();
                engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_room_name"),roomName});
            }
        }
        FlushDevelopmentLog();
        stonks::timing::nativeSaveTiming.Enable(transitionTiming.Enabled());
        if (const auto report=transitionTiming.TakeReport()) {
            std::ostringstream summary;
            summary << "day_timing interval_us=" << report->intervalUs << " rejected=" << report->rejectedSamples;
            for (std::size_t i=0;i<report->categories.size();++i) {
                const auto& stat=report->categories[i];
                summary << ' ' << stonks::timing::Name(static_cast<stonks::timing::Category>(i))
                    << "_calls=" << stat.calls << " total_us=" << stat.totalUs
                    << " max_us=" << stat.maxUs << " over10ms=" << stat.over10ms;
            }
            Log(summary.str());
            if(const auto s=stonks::timing::nativeSaveTiming.Take();s.total>=50000){
                std::ostringstream save;
                save<<"slow_save total_us="<<s.total<<" thread_cpu_us="<<s.threadCpu
                    <<" prepare_us="<<s.prepare<<" post_us="<<s.post<<" ordered="<<s.ordered;
                if(s.ordered)save<<" before_row_us="<<s.beforeRow<<" row_us="<<s.row
                    <<" build_us="<<s.build<<" submit_us="<<s.submit<<" tail_us="<<s.tail
                    <<" observers_inclusive_us="<<s.observers;
                Log(save.str());
            }
            if (nativeTopbar && nativeTopbar->Ready())
                Log("topbar shifted_calls="+std::to_string(nativeTopbar->ShiftedCalls())
                    +" ticker_ready="+std::to_string(topbarUiReady ? 1 : 0));
            if (nativeDimPolicy && nativeDimPolicy->Installed()) {
                const auto dim=nativeDimPolicy->TakeCounters();
                Log("news_dim suppressed="+std::to_string(dim.suppressed)+" preserved="+std::to_string(dim.preserved));
            }
            if (dailyStages && dailyStages->Installed()) {
                const auto stageReport=dailyStages->TakeReport();
                std::ostringstream stages;
                stages << "daily_stages completed=" << stageReport.completedSettlements
                    << " seen_mask=" << stageReport.seenMask << " rejected=" << stageReport.rejectedSamples
                    << " nested=" << stageReport.nestedSettlements << " unmatched=" << stageReport.unmatchedInsideLease;
                for (std::size_t i=0;i<stageReport.stages.size();++i) {
                    const auto& value=stageReport.stages[i];
                    stages << " s" << i << "_calls=" << value.calls << " s" << i << "_us=" << value.totalUs
                        << " s" << i << "_max=" << value.maxUs;
                }
                Log(stages.str());
                std::ostringstream fine;
                fine << "daily_fine completed=" << stageReport.completedSettlements
                    << " suppression=" << (stageReport.traceSuppressionEnabled?1:0)
                    << " console=" << (stageReport.consoleSuppressionEnabled?1:0)
                    << " console_suppressed=" << stageReport.consoleSuppressed
                    << " console_preserved=" << stageReport.consolePreserved
                    << " policy_passthrough=" << stageReport.policyPassthrough
                    << " seen_mask=" << stageReport.fineSeenMask << " markers=" << stageReport.diagnosticMarkers
                    << " unknown=" << stageReport.unknownPhaseIds
                    << " trace_suppressed=" << stageReport.diagnosticTraceSuppressed
                    << " trace_preserved=" << stageReport.diagnosticTracePreserved
                    << " company_trace_suppressed=" << stageReport.companyTraceSuppressed
                    << " company_trace_preserved=" << stageReport.companyTracePreserved
                    << " quiet_trace_suppressed=" << stageReport.quietTraceSuppressed
                    << " quiet_trace_preserved=" << stageReport.quietTracePreserved
                    << " investment_array_suppressed=" << stageReport.investmentArrayTraceSuppressed
                    << " investment_array_preserved=" << stageReport.investmentArrayTracePreserved;
                for (std::size_t i=0;i<stageReport.investmentArrayPreserveReasons.size();++i)
                    fine << " investment_array_reason" << i << '=' << stageReport.investmentArrayPreserveReasons[i];
                for (std::size_t i=0;i<stageReport.companyTraceBySite.size();++i)
                    fine << " ct" << i << '=' << stageReport.companyTraceBySite[i];
                for (std::size_t i=0;i<stageReport.fineStages.size();++i) {
                    const auto& value=stageReport.fineStages[i];
                    if (!value.calls) continue;
                    fine << " f" << i << "_calls=" << value.calls << " f" << i << "_us=" << value.totalUs
                        << " f" << i << "_max=" << value.maxUs;
                }
                Log(fine.str());
                std::ostringstream samples;
                samples << "daily_samples suppression=" << (stageReport.traceSuppressionEnabled?1:0)
                    << " console=" << (stageReport.consoleSuppressionEnabled?1:0)
                    << " count=" << report->settlementCount << " dropped=" << report->settlementDropped;
                for(std::size_t i=0;i<report->settlementCount;++i)samples<<" us"<<i<<'='<<report->settlementUs[i];
                Log(samples.str());
                ApplyDailyTracePolicy();
            }
        }
        if (nativeSession) {
            // Initialization may run on the loader thread after the engine
            // callback has bound Pump. Register only here, on that same trusted
            // engine thread, before any native snapshot can reach legacy UI.
            if(nativeClientWorld&&!nativeWorldHandlersReady){
                nativeWorldHandlersReady=nativeSession->SetNativeWorldHandlers(ProduceNativeWorld,ConsumeNativeWorld,[](std::string_view bytes)->std::optional<std::uint64_t>{const auto frame=DecodePublishedNativeWorld(bytes);if(!frame)return {};return static_cast<std::uint64_t>(std::floor(frame->clock.nativeDate));},[](std::string_view bytes)->std::optional<std::uint64_t>{const auto frame=DecodePublishedNativeWorld(bytes);if(!frame)return {};return static_cast<std::uint64_t>(std::floor(frame->clock.nativeDate));});
                if(nativeWorldHandlersReady)Log("native_world_handlers engine_thread_ready=1 thread="+std::to_string(engineThread));
                else{
                    if(!nativeWorldHandlerFailureReported){nativeWorldHandlerFailureReported=true;Log("native_world_handlers engine_thread_ready=0 session_pump_held=1");}
                    return;
                }
            }
            // Native completion already froze/minted the cohort before its mod
            // callbacks. Persist it before Pump drains their first publication.
            if (legacyWorldPreview && freshCapture && !freshPersistenceAttempted && !freshCapture->ObservedRecords().empty()) {
                freshPersistenceAttempted=true;
                if (!nativeSession->InitializeFreshActors(freshCapture->ObservedRecords()))
                    Log("Native fresh seed storage rejected; player spending remains disabled");
            }
            {
                stonks::timing::Scope timing(transitionTiming,stonks::timing::Category::SessionPump);
                nativeSession->Pump();
            }
            if(liveRecovery.Tick()){
                if(!event.CalledOriginal())event.Override(true);
                return;
            }
            if(nativeHostCreation) {
                nativeHostCreation->Tick(engineThread);
                if(nativeHostCreation->OwnsContinuation())nativeSession->AllowWorldPublication(false);
            }
            TickNativeWorldWorker();
            if(nativeCashGrantClient)nativeCashGrantClient->Tick(engineThread);
            const bool restoringNativeCharacter=TickNativeRejoin(eventName.c_str(),std::get<0>(event.Arguments()));
            if(nativeClientCharacter&&!restoringNativeCharacter)nativeClientCharacter->Tick(engineThread);
            if(nativeClientTrades)nativeClientTrades->Tick(engineThread);
            TickNativeManualSaveTest();
            if(nativeClientProperties)nativeClientProperties->Tick(engineThread);
            TickOpeningSave();
            TickNativeWorldsaveScenario();
            TickNativeGuestRetirement();
            TickNativeGuestParttimeCalendarFixture();
            if(nativeGlobalAverageProbe&&nativeGlobalAverageInstalled&&!nativeGlobalAverageAttempted&&CurrentLocalCharacter()){
                nativeGlobalAverageAttempted=true;
                const auto probe=nativeGlobalAverageProbe->Probe();
                Log(std::string("native_global_average code=")+stonks::actorcontext::Name(probe.code)
                    +" stage="+probe.stage+" original_calls="+std::to_string(probe.originalCalls)
                    +" redirected_calls="+std::to_string(probe.redirectedCalls)+" field_mask="+std::to_string(probe.redirectedFieldMask)
                    +" owned_result_matched="+std::to_string(probe.ownedResultMatched)
                    +" original_arrays_unchanged="+std::to_string(probe.originalArraysUnchanged)
                    +" dispatch_restored="+std::to_string(probe.dispatchRestored)
                    +" read_only_context_only=1 world_continuation=0 whole_actor_ready=0");
            }
            if(nativeShortCostsProbe&&nativeShortCostsInstalled&&!nativeShortCostsAttempted&&CurrentLocalCharacter()){
                nativeShortCostsAttempted=true;
                const auto probe=nativeShortCostsProbe->Probe();
                Log(std::string("native_short_costs code=")+stonks::actorcontext::shortcosts::Name(probe.code)
                    +" stage="+probe.stage+" original_calls="+std::to_string(probe.originalCalls)
                    +" read_redirects="+std::to_string(probe.readRedirects)+" write_redirects="+std::to_string(probe.writeRedirects)
                    +" read_mask="+std::to_string(probe.readMask)+" write_mask="+std::to_string(probe.writeMask)
                    +" owned_write_matched="+std::to_string(probe.ownedWriteMatched)
                    +" original_arrays_unchanged="+std::to_string(probe.originalArraysUnchanged)
                    +" scope_closed="+std::to_string(probe.scopeClosed)
                    +" owned_array_write_only=1 full_alias_isolation=0 whole_actor_ready=0 world_continuation=0");
            }
            if(hostOpening) {
                const auto ticket=nativeHostCreation?nativeHostCreation->PendingHostCharacter():std::nullopt;
                if(hostOpeningWorld&&(!ticket||ticket->worldId!=*hostOpeningWorld)) {
                    hostOpening->Invalidate();
                    if(hostOpening->Reset())hostOpeningWorld.reset();
                }
                if(ticket&&!hostOpeningWorld) {
                    hostOpeningWorld=ticket->worldId;
                    hostOpening->Arm(*ticket);
                }
                hostOpening->Tick();
            }
            if(saveEvidence){
                saveEvidence->Tick();const auto evidence=saveEvidence->Evidence();
                const auto& f=evidence.boundaries;
                const std::array<bool,13> flags{f.armed,f.gostartReturned,f.creationCallbacksReturned,f.worldJobBound,
                    f.worldCommitReturned,f.worldHandlerReturned,f.indexJobBound,f.indexFieldsAccepted,
                    f.indexHandlerReturned,f.indexQueueIdleObserved,f.alarm1Entered,f.alarm1Returned,f.indexSubmissionDeferred};
                std::uint32_t mask=0;for(std::size_t i=0;i<flags.size();++i)if(flags[i])mask|=1u<<i;
                const std::uint32_t worldMask=(evidence.worldEnabled?1u:0u)|(evidence.worldRowCaptured?2u:0u)
                    |(evidence.worldCommittedRowObserved?4u:0u)|(evidence.worldFileSetMatched?8u:0u)
                    |(static_cast<std::uint32_t>(evidence.worldCode)<<4);
                if(!lastSaveEvidenceStage||*lastSaveEvidenceStage!=evidence.stage||mask!=lastSaveEvidenceMask||worldMask!=lastWorldEvidenceMask){
                    lastSaveEvidenceStage=evidence.stage;lastSaveEvidenceMask=mask;lastWorldEvidenceMask=worldMask;
                    Log(std::string("save_evidence stage=")+stonks::saveevidence::StageName(evidence.stage)
                        +" sealed="+std::to_string(evidence.openingSealed)
                        +" file_generation="+std::to_string(evidence.fileGenerationMatched)
                        +" checkpoint=0 failure="+std::to_string(static_cast<unsigned>(evidence.boundaries.failure))
                        +" aborted="+std::to_string(evidence.originalAborted)+" boundary_mask="+std::to_string(mask)
                        +" write_code="+std::to_string(static_cast<unsigned>(evidence.writeCode))
                        +" bytes="+std::to_string(evidence.expectedBytes)
                        +" world_enabled="+std::to_string(evidence.worldEnabled)
                        +" world_row="+std::to_string(evidence.worldRowCaptured)
                        +" world_committed="+std::to_string(evidence.worldCommittedRowObserved)
                        +" world_files="+std::to_string(evidence.worldFileSetMatched)
                        +" world_code="+std::to_string(static_cast<unsigned>(evidence.worldCode))
                        +" world_members="+std::to_string(evidence.worldMembers)
                        +" main_bytes="+std::to_string(evidence.worldMainBytes)
                        +" settings_bytes="+std::to_string(evidence.worldSettingsBytes)
                        +" index_bytes="+std::to_string(evidence.worldIndexBytes));
                }
                PersistNativeGenerationEvidence();
                TickClientCheckpointEvidence();
                TickHostCheckpointEvidence();
                TickClientCheckpointCanonicalProbe();
            }
            if(nativeGameplay){
                const auto ticket=nativeHostCreation?nativeHostCreation->PendingHostCharacter():std::nullopt;
                const auto proof=saveEvidence?saveEvidence->WorldObservationForPersistence():std::nullopt;
                nativeGameplay->Tick(engineThread,ticket,proof);
            }
            TickHostedWorldSave();
            TickNativeHostRetirement();
            if(nativeWorldSupervisor)nativeWorldSupervisor->Tick(engineThread);
            TickNativeHostDayCapture();
            TickNativeHostDayJournal();
            TickRetentionSoak();
            ObserveSoakSample();
            if (legacyWorldPreview && freshCapture && freshCapture->Allowed()) {
                const auto bootstrap=nativeSession->GetHostBootstrap();
                if (!bootstrap || (freshArmAttempted && freshSession!=bootstrap->session)) {
                    if (freshArmAttempted) freshCapture->Invalidate();
                } else if (!freshArmAttempted) {
                    freshArmAttempted=true; freshSession=bootstrap->session;
                    std::array<unsigned char,16> seed{};
                    std::uint64_t nonce=0;
                    if (BCryptGenRandom(nullptr,seed.data(),static_cast<ULONG>(seed.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0
                        && BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&nonce),sizeof(nonce),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0) {
                        nonce &= 9007199254740991ULL;
                        if (nonce && freshCapture->Arm(bootstrap->session,seed,nonce,bootstrap->approvedActors))
                            Log("Native fresh actor capture armed from the host-approved roster; records remain nonspendable");
                        else Log("Native fresh actor capture unavailable; financial initialization remains disabled");
                    } else Log("Native fresh actor capture not armed: random source unavailable");
                }
            }
            const bool owningClock = (nativeClientCharacter&&nativeClientCharacter->OwnsLocalCreation())
                ||(nativeHostLoad&&nativeHostLoad->OwnsContinuation())
                ||(nativeClientRejoin&&(nativeClientRejoin->OwnsLoadContinuation()||nativeClientRejoin->Current()||nativeClientRejoin->RetainsWorldClock()))||(nativeSession->Hosting()
                &&((nativeHostCreation&&nativeHostCreation->OwnsContinuation())
                    ||legacyWorldPreview));
            if (owningClock && !nativeClockOwned) {
                if (SetDevelopmentGates(true)) {
                    nativeClockOwned = true;
                    clockProbeActive = true;
                    activeBarId = -1;
                    Log("Native host owns the normal-speed world clock");
                } else {
                    nativeSession->Stop();
                    Log("Native host stopped: world clock branch verification failed");
                }
            } else if (!owningClock && nativeClockOwned) {
                nativeClockOwned = false;
                clockProbeActive = false;
                SetDevelopmentGates(false);
            }
        }
        PublishRolloverAvailability();
        const bool down = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
        DWORD foregroundProcess = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &foregroundProcess);
        if (down && !clockProbeKeyDown && foregroundProcess == GetCurrentProcessId()) {
            if (nativeClockOwned) {
                engine->CallBuiltin("keyboard_clear", {RValue(static_cast<double>(VK_F10))});
                clockProbeKeyDown = down;
                if (optionsClock) optionsClock->Tick(clockProbeActive);
                return;
            }
            if (!SetDevelopmentGates(!clockProbeActive)) {
                Log("Native branch verification failed; clock probe state unchanged");
                clockProbeKeyDown = down;
                return;
            }
            clockProbeActive = !clockProbeActive;
            activeBarId = -1;
            // F10 is also a native menu shortcut. The experiment must not
            // open a controller-deactivating screen as it is toggled.
            engine->CallBuiltin("keyboard_clear", {RValue(static_cast<double>(VK_F10))});
            Log(std::string("Development clock probe ") + (clockProbeActive ? "enabled" : "disabled"));
        }
        clockProbeKeyDown = down;
        if (optionsClock) optionsClock->Tick(clockProbeActive);
        // First complete ready-world Step is the scheduling boundary. This
        // actual cursor Begin Step runs outside settlement/load reconstruction;
        // the probe independently revalidates its complete required context.
        if (clockProbeActive && worldSteps && quoteProbe && quoteProbe->Allowed()
            && !quoteProbe->Attempted()) quoteProbe->Probe();
    }
    if (CaptureNewsBeforeDraw(event, eventName)) return;
    if (DrawExchangeRollover(event,eventName)) return;
    if (ObserveGameWinnings(event,eventName)) return;
    if (DrawCityLabel(event,eventName)) return;
    if (DrawWithoutKnownNewsDim(event,eventName)) return;
    if (RunBarVisit(event, eventName)) return;
    if(nativeGameplay&&eventName=="gml_Object_o_control_Step_1")
        nativeGameplay->RunLocalCompanyFixture(engineThread,std::get<0>(event.Arguments()));
    if(nativeClientTrades&&eventName=="gml_Object_o_control_Step_1")
        nativeClientTrades->RunCompanyClosures(std::get<0>(event.Arguments()),engineThread);
    if (optionsClock && optionsClock->HandleControl(event,eventName,clockProbeActive,RunClockProbe)) return;
    if(HandleToolbarCommandEvent(event,name))return;
    if (RunClockProbe(event, eventName)) return;
    if (seenEvents.size() < 16 && seenEvents.insert(eventName).second) Log("engine_event " + eventName);
    if (eventName.find("_Step_") == std::string::npos || GetTickCount64() < nextProbe) return;
    nextProbe = GetTickCount64() + 5000;
    // Let native event complete once, then inspect state in that engine context.
    if (!event.CalledOriginal()) event.Call();
    try { ReadEngineState(eventName, std::get<0>(event.Arguments())); }
    catch (const std::exception& error) {
        engineReadsDisabled = true;
        Log(std::string("Engine probe disabled: ") + error.what());
    }
}

// Opt-in load diagnostics compose around the unchanged dispatch above. The SDK
// auto-calls original AFTER our callback when CalledOriginal is false, so a
// callback-only stopwatch cannot measure Create/restoration. A forwarding event
// retains dispatch overrides and times the actual original invocation instead.
// No engine members, script calls, player values or saved data are inspected.
void LoadBoundaryLog(unsigned kind,unsigned sequence,bool nested,const char* phase,
    bool qpcValid=false,std::uint64_t elapsedUs=0,bool returned=false) noexcept {
    try {
        std::ostringstream text;
        text<<"load_boundary kind="<<kind<<" sequence="<<sequence<<" nested="<<(nested?1:0)
            <<" thread="<<GetCurrentThreadId()<<" tick="<<GetTickCount64()<<" phase="<<phase
            <<" qpc_valid="<<(qpcValid?1:0)<<" elapsed_us="<<elapsedUs
            <<" original_returned="<<(returned?1:0);
        Log(text.str());
        if(kind==1&&nativeMultiplayerLoadGuard){
            const auto counts=nativeMultiplayerLoadGuard->Counts();
            Log("load_boundary_guard forwarded="+std::to_string(counts.forwarded)
                +" blocked="+std::to_string(counts.blocked)
                +" policy_failures="+std::to_string(counts.policyFailures)
                +" path_rejected="+std::to_string(counts.pathRejected)
                +" scope_rejected="+std::to_string(counts.scopeRejected));
        }
    }catch(...){} // diagnostics never change the native continuation
}
struct LoadOriginalScope {
    unsigned kind,sequence;bool nested,returned=false,startValid=false;LARGE_INTEGER start{};
    LoadOriginalScope(unsigned kind,unsigned sequence,bool nested) noexcept
        :kind(kind),sequence(sequence),nested(nested) {
        LoadBoundaryLog(kind,sequence,nested,"enter");
        startValid=QueryPerformanceCounter(&start)&&start.QuadPart>=0;
    }
    ~LoadOriginalScope() noexcept {
        LARGE_INTEGER end{};bool valid=startValid&&QueryPerformanceCounter(&end)
            &&end.QuadPart>=start.QuadPart&&loadTimingFrequency>0;
        std::uint64_t elapsed=0;
        if(valid) {
            const long double us=static_cast<long double>(end.QuadPart-start.QuadPart)
                *1000000.0L/static_cast<long double>(loadTimingFrequency);
            valid=us>=0&&us<static_cast<long double>(std::numeric_limits<std::uint64_t>::max());
            if(valid)elapsed=static_cast<std::uint64_t>(us);
        }
        LoadBoundaryLog(kind,sequence,nested,"exit",valid,elapsed,returned);
    }
};
bool ObserveDisposableMenuRules(EngineCodeEvent& event) noexcept {try{
    auto& gate=controllerLifecycleGate;
    if(!DisposableFullCreateRequested()||gate.menuRulesReturned||!engine||!engineThread
        ||GetCurrentThreadId()!=engineThread)return false;
    auto* code=std::get<2>(event.Arguments());const auto* name=code?code->GetName():nullptr;
    if(!name||std::strcmp(name,"gml_Object_o_pc_menu_Step_2")!=0)return false;
    const auto expected=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr))
        +(currentBuild==&builds[0]?0x21769e0u:0x2179030u);
    if(event.CalledOriginal()||!code->m_Functions
        ||reinterpret_cast<std::uintptr_t>(code->m_Functions->m_CodeFunction)!=expected
        ||CurrentLocalCharacter()||(nativeHostOrigin&&nativeHostOrigin->CurrentBinding()))throw 1;
    auto* self=std::get<0>(event.Arguments());RValue id;
    if(!self||!AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,id)))throw 1;
    const auto count=[&](const char* object){return engine->CallBuiltin("instance_number",{
        engine->CallBuiltin("asset_get_index",{RValue(object)})}).ToDouble();};
    if(count("o_control")!=0||count("o_startgame")!=0||count("o_pc_menu")!=1)throw 1;
    for(const char* member:{"endpc","slot_picker_shown","gamemodecomp"}){
        if(engine->CallBuiltin("variable_instance_exists",{id,RValue(member)}).ToDouble()!=1)throw 1;
        const auto value=engine->CallBuiltin("variable_instance_get",{id,RValue(member)});
        if((value.m_Kind!=VALUE_REAL&&value.m_Kind!=VALUE_INT32&&value.m_Kind!=VALUE_INT64&&value.m_Kind!=VALUE_BOOL)
            ||value.ToDouble()!=0)throw 1;
    }
    event.Call(); // real menu config copies; no synthetic cash/difficulty preset
    if(count("o_control")!=0||count("o_startgame")!=0||count("o_pc_menu")!=1)throw 1;
    gate.menuRulesReturned=true;
    Log("disposable_full_create menu_rules_returned=1 original_calls=1 native_config_inputs=1 no_player_character_initialized=1");
    return true;
}catch(...){
    controllerLifecycleGate.failed=true;controllerLifecycleGate.frozen=true;
    if(!event.CalledOriginal())event.Override(true);
    Log("disposable_full_create failed=1 stage=menu_rules_preflight process_must_dispose=1 whole_actor_ready=0");
    return true;
}}

void OnCode(EngineCodeEvent& event) {
    // Callback registration precedes component construction. Until the loader
    // publishes completion, preserve the SDK's ordinary original-only path.
    if(!bridgeInitializationComplete.load(std::memory_order_acquire))return;
    if(HandleControllerLifecycleGate(event))return;
    if(ObserveDisposableMenuRules(event))return;
    if(!loadTimingEnabled||engineReadsDisabled||!engineThread||GetCurrentThreadId()!=engineThread) {
        OnCodeDispatch(event);return;
    }
    const auto code=std::get<2>(event.Arguments());
    const auto name=code?code->GetName():nullptr;
    const unsigned kind=name&&std::strcmp(name,"gml_Object_o_control_Create_0")==0?1u
        :name&&std::strcmp(name,"gml_Object_o_cursor_Other_72")==0?2u:0u;
    // Boot emits unrelated async callbacks. Preserve their framework dispatch
    // and all eight observations for restoration after actual controller Create.
    if(kind==2&&!loadAsyncTimingArmed) {OnCodeDispatch(event);return;}
    if(!kind||loadTimingCounts[kind-1]>=8) {OnCodeDispatch(event);return;}
    const unsigned sequence=++loadTimingCounts[kind-1];const bool nested=insideCallback;
    if(event.CalledOriginal()) {
        // SDK uses the same bit for prior original calls and prior Override.
        // It cannot distinguish these safely; never manufacture a new call.
        LoadBoundaryLog(kind,sequence,nested,"ignored_already_handled");
        OnCodeDispatch(event);return;
    }
    bool forwarded=false,duplicateReported=false;
    std::optional<EngineCodeEvent> observation;
    try {observation.emplace([&](CInstance* self,CInstance* other,CCode* originalCode,RValue* result,int flags) {
        if(forwarded) {
            if(!duplicateReported)LoadBoundaryLog(kind,sequence,nested,"ignored_duplicate_call");
            duplicateReported=true;
            return event.Result();
        }
        forwarded=true;
        if(kind==1)loadAsyncTimingArmed=true;
        LoadOriginalScope timing(kind,sequence,nested);
        const bool originalResult=event.Call(self,other,originalCode,result,flags);
        timing.returned=true;return originalResult;
    },std::get<0>(event.Arguments()),std::get<1>(event.Arguments()),std::get<2>(event.Arguments()),
        std::get<3>(event.Arguments()),std::get<4>(event.Arguments()));}
    catch(...) {
        // Allocation failed before dispatch or original ran: retain the exact
        // unobserved path rather than losing/repeating a lifecycle callback.
        LoadBoundaryLog(kind,sequence,nested,"ignored_observer_unavailable");
        OnCodeDispatch(event);return;
    }
    auto& observed=*observation;
    OnCodeDispatch(observed);
    if(!observed.CalledOriginal())observed.Call(); // cover the SDK's otherwise-auto original
    if(!forwarded)LoadBoundaryLog(kind,sequence,nested,"ignored_dispatch_override");
    event.Override(observed.Result()); // also preserve a post-original result override
}
} // namespace

// Standalone read-only diagnostic; usable without starting Aurie or the game.
// 1=Steam adapter, 2=GOG adapter, 0=unsupported/unreadable. No hooks are installed.
EXPORTED int stonks_mp_probe_json_bounds(const char* json, unsigned size) {
    return json && stonks::game::BoundedWorldJson(std::string_view(json, size)) ? 1 : 0;
}

EXPORTED int stonks_mp_probe_build(const wchar_t* executable) {
    if (!executable) return 0;
    try {
        const auto match = DetectBuild(fs::path(executable));
        return match ? static_cast<int>(match - builds) + 1 : 0;
    } catch (...) { return 0; }
}

// Experimental native-save observation can only be installed during Aurie's
// actual cold pre-entrypoint phase. No runtime install or plaintext transport
// fallback is introduced. Original save files are never written by this observer.
EXPORTED AurieStatus ModulePreinitialize(AurieModule* module,const fs::path&) {
    try{
        wchar_t path[32768];const auto length=GetModuleFileNameW(nullptr,path,static_cast<DWORD>(std::size(path)));
        if(!length||length>=std::size(path))return AURIE_SUCCESS;
        const fs::path executable(std::wstring(path,length));gameDirectory=executable.parent_path();
        if(stonks::worldprocess::Worker::Requested()){
            nativeWorkerEndpoint=stonks::worldprocess::Worker::Adopt();
            if(!nativeWorkerEndpoint){nativeWorkerCapabilityInvalid=true;return AURIE_SUCCESS;}
            nativeWorkerConfiguration=nativeWorkerEndpoint->Initial();
            nativeLogName="native-worker-"+std::to_string(GetCurrentProcessId())+".log";
        }
        if(!fs::exists(gameDirectory/"native-save-evidence.enabled"))return AURIE_SUCCESS;
        const auto build=DetectBuild(executable);
        if(!build||HashData(gameDirectory/"mods"/"Aurie"/"YYToolkit.dll")!="ae7809f136f9222e5f49393d7ce7c3ad4c375c171308e2414660946d4ba0378a"
            ||HashData(gameDirectory/"mods"/"Native"/"AurieCore.dll")!="18e3a1de980f487a6b3858b673d2030e96984dd96de3a047b43a263a5ba829ae"){
            Log("save_evidence preinit_exact_build_rejected");return AURIE_SUCCESS;
        }
        saveEvidence=std::make_unique<stonks::saveevidence::NativeSaveEvidence>(module,build==&builds[0]
            ?stonks::hostopening::Edition::Steam:stonks::hostopening::Edition::Gog);
        saveEvidence->Install(true,true,fs::exists(gameDirectory/"native-world-evidence.enabled"));
        saveEvidenceLifetime=saveEvidence->Evidence().processLifetimeHooks;
        Log(std::string("save_evidence preinit=")+stonks::saveevidence::StageName(saveEvidence->Evidence().stage));
    }catch(...){try{Log("save_evidence preinit_unavailable");}catch(...){}}
    // Aurie failure-purge ignores unload vetoes. Retain forward-only integration
    // ownership even after a partial lifetime hook attempt; restart to update.
    return AURIE_SUCCESS;
}
std::optional<stonks::clientcharacter::JoinWorld> JoinedNativeWorld(){
    if(!nativeSession||!multiplayerProfile||!multiplayerProfile->Inspect().opened||!multiplayerLoadGuardReady)return std::nullopt;
    const auto joined=nativeSession->GetJoinBootstrap();if(!joined)return std::nullopt;
    const auto& p=joined->permit;stonks::clientcharacter::JoinWorld result;auto& a=result.authority;
    a.session=joined->session;a.remoteWorld=p.world;a.player=joined->player;a.remoteHost=p.host;
    a.configurationRevision=p.configurationRevision;a.creationEpoch=p.creationEpoch;a.incarnation=p.incarnation;
    a.connectionGeneration=joined->connectionGeneration;a.playerLimit=p.playerLimit;
    auto& r=result.nativeRules;r.requestId=1;r.playerName="Player";r.gameName="Multiplayer";
    r.difficulty=p.difficulty;r.cashPreset=p.cashPreset;r.companyCount=p.companyCount;
    r.dividendsOption=p.dividendsOption;r.luckOption=p.luckOption;r.playerLimit=p.playerLimit;r.clockRate=0.6;
    stonks::titlemenu::NativeHostRules nativeRules;std::string error;
    // This first local-native launcher uses the original preset. A scaled
    // late/replacement grant requires its own pre-perk application boundary.
    if(!stonks::titlemenu::BuildNativeHostRules(r,0,nativeRules,error)||nativeRules.startingCash!=static_cast<double>(p.startingCash))return std::nullopt;
    return result;
}
namespace {
// A title-screen request carries no player, slot, balance or grant. Resolve
// the failed restore again from the authenticated join and local journal.
bool BeginTitleRetirement(const stonks::clientcharacter::JoinWorld& joined){
    const auto& a=joined.authority;
    if(!nativeRejoinAttempt||*nativeRejoinAttempt!=a||nativeGuestRetirementReport.source
        ||CurrentLocalCharacter()||!nativeClientCharacter||nativeClientCharacter->OwnsLocalCreation()
        ||!nativeClientTrades||!nativeClientTrades->QuiescentForRetirement()
        ||(nativeClientProperties&&!nativeClientProperties->Quiescent())
        ||nativeClientDay.active||(saveEvidence&&saveEvidence->ClientCheckpointBusy()))return false;
    const auto count=[](const char* name){return engine->CallBuiltin("instance_number",{engine->CallBuiltin("asset_get_index",{RValue(name)})}).ToDouble();};
    if(count("o_pc_menu")!=1||count("o_control")!=0||count("o_startgame")!=0||count("o_slot_picker")!=0)return false;
    const auto slots=multiplayerProfile->MatchingSlots({a.remoteWorld,a.player},a.incarnation);
    stonks::creation::CreationStore journal(multiplayerProfile->NativeGameRoot().parent_path().parent_path()/"character-state");
    std::optional<stonks::clientcharacter::LocalCharacter> retiring;
    for(unsigned slot=0;slot<16;++slot)if(slots&(1u<<slot)){
        const auto saved=journal.LookupSlot("saveslot_"+std::to_string(slot));
        if(saved.code==stonks::creation::Code::Missing)continue;
        if(retiring||saved.code!=stonks::creation::Code::Committed||!saved.record
            ||(nativeTitleLoadSelection&&nativeTitleLoadSelection->slot!=slot)
            ||!multiplayerProfile->AllowsNativeLoad({a.remoteWorld,a.player},slot,a.incarnation)
            ||!stonks::clientrejoin::detail::EligibleTicket(*saved.record,slot,joined))return false;
        retiring.emplace();retiring->affinity=a;retiring->localCreation=*saved.record;
    }
    if(!retiring)return false;
    auto& report=nativeGuestRetirementReport;
    report.source=std::move(retiring);report.voluntary=true;report.deadline=GetTickCount64()+20000;
    Log("native_guest_retirement confirmed_at_title=1 awaiting_host=1");
    return true;
}
bool TickNativeRejoin(const char* activeNativeEvent,CInstance* actualSelf){
    if(!nativeClientRejoin||!multiplayerProfile||!nativeSession||nativeSession->Hosting())return false;
    // These runners cannot resolve CInstance* through the SDK room lookup.
    // Save only while the engine supplies the actual controller End Step;
    // BeginNativeClientCheckpoint independently checks its object and id.
    struct RepairSaveScope {
        CInstance* previous=nativeRejoinSaveControl;
        RepairSaveScope(const char* name,CInstance* self){nativeRejoinSaveControl=name&&std::strcmp(name,"gml_Object_o_control_Step_1")==0?self:nullptr;}
        ~RepairSaveScope(){nativeRejoinSaveControl=previous;}
    } repairSaveScope(activeNativeEvent,actualSelf);
    try{
        const auto joined=JoinedNativeWorld();if(!joined){
            if(nativeRejoinAttempt)nativeClientRejoin->Invalidate();
            latestAuthenticatedGuestWorld.reset();latestAuthenticatedGuestWorldSource.reset();return nativeRejoinAttempt.has_value();
        }
        auto& report=nativeGuestRetirementReport;
        if(report.voluntary&&report.source){
            const auto& old=report.source->affinity;
            const auto& now=joined->authority;
            if(now.session!=old.session||now.connectionGeneration!=old.connectionGeneration||
                now.player!=old.player||now.remoteWorld!=old.remoteWorld||now.remoteHost!=old.remoteHost){
                report={};
            }else if(report.handoffStarted)return false;
            else{
                // Do not start a second restore or creation while the host
                // advances the incarnation and the local journal catches up.
                if(GetTickCount64()>=report.deadline)
                    engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_client_character_status"),RValue("Retirement delayed. Leave and rejoin to check your character.")});
                return true;
            }
        }
        if(nativeRejoinAttempt&&nativeClientRejoin->CurrentPhase()==stonks::clientrejoin::Phase::Failed){
            const auto retry=engine->CallBuiltin("variable_global_get",{RValue("stonks_mp_client_character_request")});
            if(retry.m_Kind==VALUE_REAL||retry.m_Kind==VALUE_INT32||retry.m_Kind==VALUE_INT64){
                if(retry.ToDouble()==1)nativeRejoinAttempt.reset();
                else if(retry.ToDouble()==2){
                    engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_client_character_request"),RValue(0.0)});
                    const bool started=BeginTitleRetirement(*joined);
                    report.titleRejected=!started;
                    engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_client_character_phase"),RValue(started?"retiring":"waiting_profile")});
                    engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_client_character_status"),RValue(started?"Waiting for the host to retire your character...":"Cannot verify this character. Leave and rejoin before retiring.")});
                    return true;
                }
            }
        }
        if(nativeRejoinAttempt&&*nativeRejoinAttempt!=joined->authority){nativeClientRejoin->Invalidate();nativeRejoinAttempt.reset();}
        if(!nativeRejoinAttempt){
            if((nativeClientCharacter&&nativeClientCharacter->OwnsLocalCreation())||CurrentLocalCharacter())return false;
            report.titleRejected=false;
            const auto& a=joined->authority;auto slots=multiplayerProfile->MatchingSlots({a.remoteWorld,a.player},a.incarnation);
            if(slots){
                stonks::creation::CreationStore journal(multiplayerProfile->NativeGameRoot().parent_path().parent_path()/"character-state");
                for(unsigned slot=0;slot<16;++slot)if(slots&(1u<<slot)){
                    // Profile tagging precedes the durable creation reservation.
                    // A tag alone cannot imply a native character: assignment
                    // is fenced until Prepare commits. Keep the tag untouched;
                    // the original picker still permits only empty slots.
                    const auto saved=journal.LookupSlot("saveslot_"+std::to_string(slot));
                    if(saved.code==stonks::creation::Code::Missing)slots&=static_cast<std::uint16_t>(~(1u<<slot));
                    else if(saved.code!=stonks::creation::Code::Committed)throw 1;
                }
            }
            if(nativeTitleLoadSelection&&!(slots&(1u<<nativeTitleLoadSelection->slot))){
                const auto selected=multiplayerProfile->InspectLocalSlot(nativeTitleLoadSelection->slot);
                if(selected&&stonks::clientrejoin::detail::OlderTitleCharacter(*selected,a,slots)){
                    // The authenticated host moved this same player to a new
                    // incarnation. Preserve the retired row, discard only its
                    // load hint, and let ordinary grant-checked creation run.
                    nativeTitleLoadSelection.reset();
                    engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_rejoin_selected"),RValue(0.0)});
                    Log("native_mp_title_load retired_hint_released=1 same_world_player=1 host_incarnation_advanced=1 native_save_modified=0");
                    return false;
                }
                // A local row hint cannot create a character or substitute a
                // different authenticated player/world/incarnation.
                engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_client_character_available"),RValue(1.0)});
                engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_rejoin_selected"),RValue(1.0)});
                engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_client_character_phase"),RValue("waiting_profile")});
                engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_client_character_status"),RValue("Use the same host world and private invite identity as this saved character.")});
                return true;
            }
            if(!slots){engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_rejoin_selected"),RValue(0.0)});return false;} // Fresh profiles retain original character/perk creation.
            nativeRejoinAttempt=a;
            // Bind before launching ANY original load. The owned native Mods
            // detour emits inside its normal-return post, before warm-up; no
            // GML sequence/global poll can supply this completion witness.
            BindNativeAfterLoadObserver();
            // Existing tagged saves cannot mint another native character from
            // the same opening grant. Ambiguous tags require selection work;
            // this first exact rejoin supports one surviving no-trade slot.
            if(nativeAfterLoadObserverReady&&(slots&(slots-1))==0){unsigned slot=0;while(!(slots&(1u<<slot)))++slot;nativeClientRejoin->Begin(engineThread,slot);}
            else nativeClientRejoin->Invalidate();
        }
        engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_rejoin_selected"),RValue(1.0)});
        engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_client_character_request"),RValue(0.0)});
        // LaunchLoad destroys the native title and its DS_LISTs. Never do so
        // ahead of that same title's outstanding original engine event. A
        // cursor/controller event supplies the safe subsequent continuation.
        constexpr char titlePrefix[]="gml_Object_o_pc_menu_";
        if(activeNativeEvent&&std::strncmp(activeNativeEvent,titlePrefix,sizeof(titlePrefix)-1)!=0)
            nativeClientRejoin->Tick(engineThread);
        const auto phase=nativeClientRejoin->CurrentPhase();const auto ready=nativeClientRejoin->Current().has_value();
        const char* uiPhase=ready?"local_character":phase==stonks::clientrejoin::Phase::Loading?"opening_native":
            phase==stonks::clientrejoin::Phase::Failed?"failed":"waiting_grant";
        const bool superseded=phase==stonks::clientrejoin::Phase::Failed&&std::strcmp(nativeClientRejoin->Stage(),"checkpoint_superseded_native_save")==0;
        const char* note=report.titleRejected?"Cannot verify this character. Leave and rejoin before retiring.":superseded?"A newer multiplayer save exists. Choose the latest save in Load Game.":ready?"Your existing multiplayer character is ready.":phase==stonks::clientrejoin::Phase::Loading?"Restoring your existing multiplayer character...":
            phase==stonks::clientrejoin::Phase::Failed?"This character could not be restored. Its save has been preserved.":"Checking your existing multiplayer character...";
        for(const auto& field:std::array<std::pair<const char*,RValue>,4>{{
            {"stonks_mp_client_character_available",RValue(1.0)},
            {"stonks_mp_client_character_present",RValue(ready?1.0:0.0)},
            {"stonks_mp_client_character_phase",RValue(uiPhase)},
            {"stonks_mp_client_character_status",RValue(note)}}})engine->CallBuiltin("variable_global_set",{RValue(field.first),field.second});
        return true;
    }catch(...){nativeClientRejoin->Invalidate();return true;}
}
} // namespace
std::optional<stonks::game::NativePublicWorld> ProduceNativeWorld(){
    if(!nativeGameplay||!nativeClientWorld||GetTickCount64()<nativeWorldNextPublish)return std::nullopt;
    nativeWorldNextPublish=GetTickCount64()+100;
    stonks::clientworld::Result readResult;
    const auto frame=ReadCurrentNativeHostShared(&readResult);
    static std::string lastReadStage;
    if(!frame){const std::string diagnostic=std::string(stonks::clientworld::Name(readResult.code))+" stage="+readResult.stage;
        if(diagnostic!=lastReadStage){lastReadStage=diagnostic;Log("native_host_world pending code="+diagnostic);}return std::nullopt;}
    if(!lastReadStage.empty()){Log("native_host_world capture recovered");lastReadStage.clear();}
    auto encoded=stonks::clientworld::Encode(*frame);if(!encoded)return std::nullopt;
    const auto host=nativeGameplay->HostWorld();
    const char* captureStage="owner";
    const auto charts=host?stonks::companycharts::Read(*engine,engineThread,host->controller,*frame,nativeCompanyChartPage,captureStage):std::nullopt;
    const auto extension=charts?stonks::companycharts::Encode(*charts):std::nullopt;
    static bool chartsUnavailable=false;
    if(extension){encoded=extension;++nativeCompanyChartPage;if(chartsUnavailable)Log("company_charts host_capture_recovered=1");chartsUnavailable=false;}
    else if(!chartsUnavailable){Log(std::string("company_charts host_capture_unavailable=1 shared_world_continues=1 stage=")+captureStage);chartsUnavailable=true;}
    return stonks::game::NativePublicWorld{frame->sequence,std::move(*encoded),
        static_cast<std::uint64_t>(std::floor(frame->clock.nativeDateTime*86400.0+frame->clock.timer*864.0+0.5)),
        stonks::clientworld::detail::CivilDay(frame->clock.year,frame->clock.month,frame->clock.day)};
}
bool RejoinedIssuerBindingsMatch(const stonks::clientwallet::ResumeEpoch& epoch,
    const stonks::clientworld::Snapshot& incoming)noexcept{
    try{
        const auto& proof=epoch.Data();
        if(proof.character.affinity.remoteWorld!=incoming.world||proof.character.affinity.session!=incoming.session)return false;
        auto actual=engine->CallBuiltin("variable_global_get",{RValue("company_ac")});std::size_t count=0;
        if(actual.m_Kind!=VALUE_ARRAY||!AurieSuccess(engine->GetArraySize(actual,count))
            ||count<incoming.companies.size()||count>4096)return false;
        std::vector<std::uint64_t> expected(count);std::set<unsigned> occupied;
        for(const auto& held:proof.anchor.held){
            if(!held.quantity||held.slot>=count||!occupied.insert(held.slot).second)return false;
            const auto company=std::find_if(incoming.companies.begin(),incoming.companies.end(),[&](const auto& c){return c.slot==held.slot;});
            if(company==incoming.companies.end()||company->name.empty()||company->liquidation==1
                ||company->generation!=held.generation
                ||stonks::gameplay::FreshWorldIssuer(incoming.world,held.slot,company->generation)!=held.issuer)return false;
            expected[held.slot]=held.quantity;
        }
        // The sealed epoch carries freshly reconciled HOST quantities and
        // issuers. Match every actual native holding before initial mirroring;
        // a slot number or local save alone never verifies an issuer binding.
        for(std::size_t i=0;i<count;++i){RValue* cell=nullptr;
            if(!AurieSuccess(engine->GetArrayEntry(actual,i,cell))||!cell
                ||(cell->m_Kind!=VALUE_REAL&&cell->m_Kind!=VALUE_INT32&&cell->m_Kind!=VALUE_INT64))return false;
            const auto quantity=cell->ToDouble();
            if(!std::isfinite(quantity)||quantity<0||quantity>static_cast<double>(stonks::custody::Max)
                ||std::floor(quantity)!=quantity||static_cast<std::uint64_t>(quantity)!=expected[i])return false;
        }
        return true;
    }catch(...){return false;}
}
bool FetchRejoinDay(const stonks::game::JoinBootstrap& joined,unsigned liveDay){
    using namespace stonks;
    auto& days=rejoinDays;
    if(days.ready)return true;
    if(!days.request){
        days.request=nativeSession->SubmitNativeAction(days.reader.Next(days.next)).value_or(0);
        return false;
    }
    auto reply=nativeSession->TakeNativeActionResultFor(days.request);
    if(!reply)return false;
    days.request=0;
    const auto& source=reply->source;
    if(source.session!=joined.session||source.player!=joined.player||source.permit!=joined.permit
        ||source.connectionGeneration!=joined.connectionGeneration||reply->delivery!=game::NativeActionDelivery::Receipt){
        days.Fail("source");return false;
    }
    const auto result=days.reader.Receive(days.next,reply->json);
    if(result==dayhistory::Result::Invalid){days.Fail("invalid_page");return false;}
    // A pre-archive save can still use every retained closing market. Seek
    // only before applying a baseline. Never jump over a personal settlement
    // after replay has started or treat a malformed page as missing history.
    if(days.search.Active()||(result==dayhistory::Result::Unavailable&&days.first==days.next)){
        days.next=days.search.Active()?days.search.Observe(result!=dayhistory::Result::Unavailable)
                                      :days.search.Begin(days.first,liveDay);
        days.reader={};
        if(!days.search.Active()){
            days.unavailable=days.next-days.first;
            Log("rejoin_days available_from="+std::to_string(days.next)+" unavailable="+std::to_string(days.unavailable));
        }
        return false;
    }
    switch(result){
    case dayhistory::Result::More:return false;
    case dayhistory::Result::Complete:days.ready=true;return true;
    case dayhistory::Result::Unavailable:days.Fail("missing_day");return false;
    default:days.Fail("invalid_page");return false;
    }
}
bool ConsumeNativeWorld(const stonks::game::JoinBootstrap& joined,std::string_view bytes){
    if(!nativeClientCharacter||!nativeClientWorld)return false;
    const stonks::clientworld::Context context{joined.permit.world,joined.session,joined.connectionGeneration};
    auto charts=stonks::companycharts::Decode(bytes);
    auto frame=charts?std::optional(charts->world):stonks::clientworld::Decode(bytes);
    if(!frame||frame->world!=context.world||frame->session!=context.session)return false;
    if(!liveRecovery.Validate(joined,*frame))return false;
    // Delivery source was authenticated by NativeSessionBridge. A pending
    // no-trade native rejoin needs these typed facts before it has a controller;
    // caching a frame is not applying it or enabling a character/wallet.
    latestAuthenticatedGuestWorld=stonks::clientrejoin::WorldView{context,*frame};
    latestAuthenticatedGuestWorldSource=joined;
    const auto local=CurrentLocalCharacter();
    if(!local){
        if(charts)pendingCompanyCharts.Observe(context,*charts);
        return false;
    }
    const auto& affinity=local->affinity;
    if(affinity.session!=joined.session||affinity.remoteWorld!=joined.permit.world||affinity.player!=joined.player
        ||affinity.incarnation!=joined.permit.incarnation
        ||affinity.connectionGeneration!=joined.connectionGeneration||!nativeClientWorld->BindEngineThread(engineThread))return false;
    // Install outside native originals, after actual character completion and
    // before the first mirrored world can enable guest trading. The two native
    // basket helpers must never advance/refund the host-owned clock on clients.
    if(!nativeGuestStockTime)return false;
    if(!nativeGuestStockTimeAttempted){
        nativeGuestStockTimeAttempted=true;
        nativeGuestStockTimeReady=nativeGuestStockTime->Install(engineThread);
        Log(std::string("native_guest_stock_time ready=")+(nativeGuestStockTimeReady?"1":"0")+" stage="+nativeGuestStockTime->Stage());
    }
    if(!nativeGuestStockTimeReady||nativeGuestStockTime->Counts().scopeFailures)return false;
    if(!nativeWorldBinding||*nativeWorldBinding!=context||nativeWorldController!=local->controller){
        const auto restored=nativeClientRejoin?nativeClientRejoin->Current():std::nullopt;
        const bool returning=restored&&stonks::clientwallet::SameCharacter(*restored,*local);
        const auto epoch=returning?nativeClientRejoin->WalletEpoch(*local):std::nullopt;
        const bool verified=epoch&&RejoinedIssuerBindingsMatch(*epoch,*frame);
        if(epoch&&!verified){
            if(guestWorldDiagnostic!="RejoinIssuerBinding")Log("native_guest_world pending code=RejoinIssuerBinding");
            guestWorldDiagnostic="RejoinIssuerBinding";return false;
        }
        bool openingVerified=false;
        if(!returning&&nativeClientTrades){
            const auto initial=nativeClientTrades->PrepareOpening(*local,*frame,engineThread);
            if(initial==stonks::clienttrades::NativeClientTrades::Opening::Waiting)return false;
            openingVerified=initial==stonks::clienttrades::NativeClientTrades::Opening::Confirmed;
        }
        nativeClientWorld->Reset();if(!nativeClientWorld->BindGuest(context,local->controller,verified||openingVerified,returning))return false;
        if(verified)Log("native_guest_world rejoin_issuer_bindings verified=1 held_issuers="
            +std::to_string(epoch->Data().anchor.held.size())+" returning_character=1");
        rejoinDays.Reset();
        if(returning&&nativeClientDay.enabled){
            const auto date=engine->CallBuiltin("variable_global_get",{RValue("mydata")});
            const auto& c=frame->clock;
            const auto saved=stonks::clientworld::detail::HostSaveDay(c.nativeDate,
                stonks::clientworld::detail::CivilDay(c.year,c.month,c.day),
                stonks::clientworld::detail::CivilDay(engine->CallBuiltin("date_get_year",{date}).ToInt32(),
                    engine->CallBuiltin("date_get_month",{date}).ToInt32(),engine->CallBuiltin("date_get_day",{date}).ToInt32()));
            const auto distance=stonks::clientworld::detail::NativeDayDistance(saved,frame->clock.nativeDate);
            if(distance&&*distance>0&&saved>=1&&saved<=stonks::dayhistory::MaxDay){
                rejoinDays.first=rejoinDays.next=static_cast<unsigned>(std::floor(saved));
                Log("rejoin_days begin saved_day="+std::to_string(rejoinDays.first)+" gap="+std::to_string(*distance));
            }
        }
        if(rejoinDays.Active())nativeCompanyChartMirror.Reset();
        else nativeCompanyChartMirror.Begin(pendingCompanyCharts,context,frame->sequence);
        pendingOpeningSave.reset();
        if(!returning&&clientCheckpointStoreEnabled)pendingOpeningSave=*local;
        facilitiesSaveDeadline=0;
        openingHistoryReady=false;
        nativeCompanyChartDiagnostic.clear();
        nativeWorldBinding=context;nativeWorldController=local->controller;guestWorldReported=false;guestWorldDiagnostic.clear();
        lastGuestWorldSnapshot.reset();
        if(nativeClientDay.enabled){
            nativeClientDay.faulted=false;nativeClientDay.attempted=false;nativeClientDay.returned=false;
            nativeClientDay.completed=0;nativeClientDay.targetDate=0;nativeClientDay.diagnostic.clear();
            if(nativeClientDay.controller!=local->controller){
                nativeClientDay.observedControl=nullptr;nativeClientDay.observedStep=nullptr;nativeClientDay.controller=-1;
            }
        }
    }
    const auto liveDay=static_cast<unsigned>(std::floor(frame->clock.nativeDate));
    if(rejoinDays.clearAt&&GetTickCount64()>=rejoinDays.clearAt)rejoinDays.Reset();
    bool historical=false;
    if(rejoinDays.Active()){
        if(rejoinDays.failed)return false;
        if(rejoinDays.next>liveDay){rejoinDays.Fail("rewind");return false;}
        if(rejoinDays.next<liveDay){
            if(charts)pendingCompanyCharts.Observe(context,*charts);
            const auto done=nativeClientDay.completed-(liveRecovery.Active()?liveRecovery.settled:0);
            rejoinDays.Status(rejoinDays.search.Active()?"Checking history...":
                "Sync days "+std::to_string(done)+"/"+std::to_string(liveDay-rejoinDays.first-rejoinDays.unavailable));
            if(!FetchRejoinDay(joined,liveDay))return false;
            const auto& data=rejoinDays.reader.Bytes();
            auto past=stonks::companycharts::DecodeArchived(data);
            auto snapshot=past?std::optional(past->world):stonks::clientworld::Decode(data);
            if(!snapshot||snapshot->world!=context.world||snapshot->session!=context.session
                ||std::floor(snapshot->clock.nativeDate)!=rejoinDays.next||snapshot->sequence>=frame->sequence
                ||snapshot->economicRevision>frame->economicRevision){
                rejoinDays.Fail("historical_frame");return false;
            }
            frame=std::move(snapshot);charts=std::move(past);historical=true;
        }
    }
    if(pendingOpeningSave)openingHistoryReady=false;
    const auto projected=stonks::clientworld::GuestClock(*engine,frame->clock);
    if(!projected){
        if(guestWorldDiagnostic!="guest_clock"){
            guestWorldDiagnostic="guest_clock";
            Log("native_guest_world pending stage=guest_clock day="+std::to_string(frame->clock.nativeDate)
                +" datetime="+std::to_string(frame->clock.nativeDateTime)+" hour="+std::to_string(frame->clock.hour));
        }
        return false;
    }
    if(nativeClientTrades&&!nativeClientTrades->PrepareCompanyClosures(*frame))return false;
    ClientMonthlySave monthly(*local);
    if(!RunNativeClientDay(joined,*local,*frame,*projected)){
        if(rejoinDays.Active()&&nativeClientDay.faulted)rejoinDays.Fail("native_day");
        return false;
    }
    const auto canonical=frame->clock;
    frame->clock=*projected;
    const auto result=nativeClientWorld->ApplyHost(context,*frame);
    frame->clock=canonical;
    if(nativeClientTrades)nativeClientTrades->ObservePersonalShares("after_host_mirror");
    if(result.code!=stonks::clientworld::Code::Applied&&result.code!=stonks::clientworld::Code::Duplicate){
        const std::string diagnostic=std::string(stonks::clientworld::Name(result.code))+" stage="+result.stage;
        if(diagnostic!=guestWorldDiagnostic){Log("native_guest_world pending code="+diagnostic);guestWorldDiagnostic=diagnostic;}
        return false;
    }
    if(charts&&lastGuestWorldSnapshot){
        try{
            const auto count=stonks::gameplay::ApplyClientSplits(*engine,*lastGuestWorldSnapshot,*charts);
            if(count)Log("native_client_split applied="+std::to_string(count));
        }catch(...){
            if(!nativeClientDay.faulted)Log("native_client_split failed=1 recovery_required=1");
            nativeClientDay.faulted=true;
            return false;
        }
    }
    if(!guestWorldReported||!guestWorldDiagnostic.empty()){Log("native_guest_world applied clock_and_market private_daily_pending=1 shared_trading_pending=1");guestWorldReported=true;guestWorldDiagnostic.clear();}
    if(rejoinDays.Active()&&!historical){
        nativeCompanyChartMirror.Begin(pendingCompanyCharts,context,frame->sequence);
        Log("rejoin_days complete first="+std::to_string(rejoinDays.first)+" live="+std::to_string(liveDay)
            +" settlements="+std::to_string(nativeClientDay.completed));
        rejoinDays.Finish();
        facilitiesSaveDeadline=0;
        if(clientCheckpointStoreEnabled)pendingOpeningSave=*local;
    }
    lastGuestCommodityPrices.reset();
    std::string headlines;
    if(charts){
        const bool repaired=nativeCompanyChartMirror.BindEngineThread(engineThread)&&nativeCompanyChartMirror.Apply(*engine,local->controller,*charts,*projected);
        if(repaired&&!historical)lastGuestCommodityPrices=charts->prices;
        // Keep the Meow handoff numeric and day-scoped, including an empty
        // host day. Missing/legacy feeds leave native personal notices alone.
        if(repaired&&charts->market&&charts->market->news&&charts->market->news->ready){
            headlines="["+std::to_string(static_cast<unsigned>(std::floor(frame->clock.nativeDateTime)));
            for(const auto& item:charts->market->news->items)
                headlines+=",["+std::to_string(item.id)+","+std::to_string(item.subject)
                    +(item.factor?","+std::to_string(item.factor):"")+"]";
            headlines+="]";
        }
        if(monthly.pending||pendingOpeningSave){
            // Native settlement can reprice individual artworks locally. Let
            // the authenticated daily offers land before the monthly save.
            // A disconnected catalogue must never prevent saving the player.
            bool shopsReady=true;
            if(!historical&&nativeClientProperties){
                const auto now=GetTickCount64();
                if(monthly.pending||!facilitiesSaveDeadline)facilitiesSaveDeadline=now+1500;
                shopsReady=nativeClientProperties->FacilitiesReady(frame->world,frame->clock.nativeDate)
                    ||now>=facilitiesSaveDeadline;
            }
            monthly.historyInstalled=shopsReady&&repaired&&nativeCompanyChartMirror.HistoryInstalled(*charts);
            if(pendingOpeningSave)openingHistoryReady=monthly.historyInstalled;
        }
        const std::string stage=repaired?"complete":nativeCompanyChartMirror.Stage();
        if(stage!=nativeCompanyChartDiagnostic){Log("company_charts guest_stage="+stage+" private_finances_written=0");nativeCompanyChartDiagnostic=stage;}
    }
    const auto shift=std::lround((projected->nativeDate-canonical.nativeDate)*1440);
    if(shift!=(lastGuestWorldSnapshot?std::lround((lastGuestLocalClock.nativeDate-lastGuestWorldSnapshot->clock.nativeDate)*1440):0))
        Log("native_guest_world calendar_offset_minutes="+std::to_string(shift));
    lastGuestLocalClock=*projected;
    lastGuestWorldSnapshot=*frame;
    if(nativeClientDay.enabled&&nativeClientDay.returned&&nativeClientDay.targetDate==frame->clock.nativeDate){
        nativeClientDay.attempted=false;nativeClientDay.returned=false;
    }
    engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_market_feed"),RValue(headlines)});
    // A replay can settle multiple days before Meow's next ordinary frame.
    // Reconcile each day before advancing or writing a monthly checkpoint.
    if((historical||monthly.pending)&&!headlines.empty()){
        CInstance* global=nullptr;
        if(AurieSuccess(engine->GetGlobalInstance(&global))&&global){
            RValue result;
            engine->CallGameScriptEx(result,"gml_Script_mods_call_event",global,global,
                {RValue("mp_market_news"),RValue(global)});
        }
    }
    if(historical){
        ++rejoinDays.next;rejoinDays.ready=false;rejoinDays.reader={};
        return false;
    }
    engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_guest_world_applied"),RValue(1.0)});
    engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_guest_personal_days_pending"),RValue(static_cast<double>(nativeClientWorld->PendingPersonalDays()))});
    liveRecovery.Applied();
    return true;
}
AurieStatus InitializeBridge(AurieModule* module) {
    if(nativeWorkerCapabilityInvalid)return AURIE_MODULE_INITIALIZATION_FAILED;
    wchar_t path[32768];
    const auto length = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    if (!length || length >= std::size(path)) return AURIE_MODULE_INITIALIZATION_FAILED;
    const fs::path executable(std::wstring(path, length));
    gameDirectory = executable.parent_path();
    nativeWorldWorkerRequested=nativeWorkerConfiguration.has_value()||((gameDirectory.filename()=="smoke-steam-hostpeer"||gameDirectory.filename()=="smoke-gog-hostpeer")
        &&fs::is_regular_file(gameDirectory/"native-world-worker.enabled"));
    nativeHostStateRoot=gameDirectory/"multiplayer-host-state";
    nativeHostDayCaptureEnabled=fs::is_regular_file(gameDirectory/"native-host-day-capture.enabled");
    nativeClientDay.enabled=!nativeWorldWorkerRequested&&fs::is_regular_file(gameDirectory/"native-trusted-client-days.enabled");
    clockProbeAllowed = fs::exists(gameDirectory / "native-clock-probe.enabled");
    legacyWorldPreview=fs::exists(gameDirectory/"native-legacy-world-preview.enabled");
    generationManifestEnabled=fs::exists(gameDirectory/"native-generation-evidence.enabled");
    nativeSnapshotEnabled=generationManifestEnabled&&fs::exists(gameDirectory/"native-snapshot-stage.enabled");
    try { currentBuild = DetectBuild(executable); }
    catch (const std::exception& error) { Log(std::string("Build guard failed: ") + error.what()); }
    if (!currentBuild) {
        Log("Unsupported executable/data pair; native bridge disabled before callback registration");
        return AURIE_MODULE_INITIALIZATION_FAILED;
    }
    const auto toolkitPath = gameDirectory / "mods" / "Aurie" / "YYToolkit.dll";
    try {
        if (HashData(toolkitPath) != "ae7809f136f9222e5f49393d7ce7c3ad4c375c171308e2414660946d4ba0378a") {
            Log("Unsupported YYToolkit binary; bridge disabled");
            return AURIE_MODULE_INITIALIZATION_FAILED;
        }
    } catch (...) { Log("Cannot verify YYToolkit binary"); return AURIE_MODULE_INITIALIZATION_FAILED; }
    engine = GetInterface();
    if (!engine) { Log("YYToolkit interface missing"); return AURIE_MODULE_INITIALIZATION_FAILED; }
    short major = 0, minor = 0, patch = 0;
    engine->QueryVersion(major, minor, patch);
    if (major != 5 || minor != 0 || patch != 0) {
        Log("Unsupported YYToolkit interface version");
        return AURIE_MODULE_INITIALIZATION_FAILED;
    }
    Log(std::string("Build guard accepted ") + currentBuild->edition + " " + currentBuild->version);
    if(nativeClientDay.enabled||nativeWorldWorkerRequested){
        stonks::guestcompany::NativeGuestCompanyDelete::Callbacks callbacks;
        callbacks.guestDay=[] {return nativeClientDay.active&&nativeSession&&!nativeSession->Hosting();};
        callbacks.owner=[](CInstance* self){return GetCurrentThreadId()==engineThread&&self==nativeClientDay.observedControl
            &&LocalControllerId(self)==nativeClientDay.controller;};
        callbacks.fault=[] {nativeClientDay.faulted=true;};
        callbacks.faultDetails=[](const stonks::guestcompany::FaultDetails& d){static bool reported=false;if(reported)return;reported=true;
            Log("native_guest_company_delete fault known_caller="+std::to_string(d.knownCaller)
                +" same_other="+std::to_string(d.sameOther)+" owner="+std::to_string(d.owner)
                +" arguments="+std::to_string(d.arguments)+" count="+std::to_string(d.count)
                +" first_kind="+std::to_string(d.firstKind)+" caller_rva="+std::to_string(d.callerOffset)
                +" operation="+(d.operation==stonks::guestcompany::Operation::Bankruptcy?"bankruptcy":d.operation==stonks::guestcompany::Operation::Merger?"merger":"delete"));};
        callbacks.suppressed=[](unsigned slot){static unsigned reported=0;if(reported<4){++reported;
            Log("native_guest_company_delete speculative_delete_suppressed=1 slot="+std::to_string(slot)+" host_disposition_delivery=0");}};
        callbacks.bankruptcySuppressed=[]{static unsigned reported=0;if(reported<4){++reported;
            Log("native_guest_company_bankruptcy speculative_default_check_suppressed=1 argument_undefined=1 issuer_not_an_argument=1 host_disposition_delivery=0");}};
        callbacks.deferReverseSplit=[](CInstance* self,unsigned slot,unsigned factor){
            return nativeWorldWorkerRequested&&nativeSession&&nativeSession->Hosting()&&nativeGameplay
                &&nativeGameplay->DeferReverseSplit(self,slot,factor);
        };
        callbacks.hostDelete=[](CInstance* self,CInstance* other,int count,RValue** args,std::uint64_t caller,bool returned){
            return nativeSession&&nativeSession->Hosting()&&nativeGameplay
                &&nativeGameplay->ObserveNativeCompanyDelete(self,other,count,args,caller,returned);
        };
        callbacks.hostMerge=[](CInstance* self,CInstance* other,int count,RValue** args,std::uint64_t caller,bool returned,const RValue* result){
            return nativeSession&&nativeSession->Hosting()&&nativeGameplay
                &&nativeGameplay->ObserveNativeCompanyMerge(self,other,count,args,caller,returned,result);
        };
        nativeGuestCompanyDeleteAttempted=false;
        nativeGuestCompanyDelete=std::make_unique<stonks::guestcompany::NativeGuestCompanyDelete>(engine,module,currentBuild==&builds[0],std::move(callbacks));
    }
    if(fs::exists(gameDirectory/"native-load-timing.enabled")) {
        LARGE_INTEGER frequency{};
        loadTimingEnabled=QueryPerformanceFrequency(&frequency)&&frequency.QuadPart>0;
        if(loadTimingEnabled) {
            loadTimingFrequency=frequency.QuadPart;
            Log("load_timing ready kind1_control_create kind2_cursor_async after_create=1 max_per_kind=8");
        }else Log("load_timing unavailable qpc_frequency=0");
    }
    transitionTiming.Enable(fs::exists(gameDirectory / "native-day-timing.enabled"));
    if (clockProbeAllowed) dailyStages=std::make_unique<stonks::timing::NativeDailyStages>(engine,module,
        currentBuild==&builds[0]?stonks::timing::Edition::Steam:stonks::timing::Edition::Gog,gameDirectory,Log);
    if (clockProbeAllowed) nativeDimPolicy=std::make_unique<stonks::timing::NativeDimPolicy>(engine,module,
        currentBuild==&builds[0]?stonks::timing::DimEdition::Steam:stonks::timing::DimEdition::Gog,Log);
    if (clockProbeAllowed) nativeTitleMenu=std::make_unique<stonks::titlemenu::NativeTitleMenu>(engine,module,currentBuild==&builds[0],Log);
    if (clockProbeAllowed) nativeTopbar=std::make_unique<stonks::topbar::NativeTopbar>(engine,module,currentBuild==&builds[0],Log);
    // STONKS deliberately catches real(string) failures in realfix. YYTK's
    // optional YYError diagnostic intercepts even those expected throws and
    // performs expensive stack symbolization. Restore the game's native error
    // path; genuine errors still throw/fail exactly as they do without YYTK.
    if (AurieSuccess(Internal::MdpLookupModuleByPath(toolkitPath, toolkitModule))) {
        const bool alreadyNative = ErrorEntryMatchesNative(executable);
        if (!alreadyNative && AurieSuccess(MmHookExists(toolkitModule, "YYError"))) {
            const auto restoreStatus = MmDisableHook(toolkitModule, "YYError");
            // Aurie 2.0.2 MmpDisableHook has no success return and falls through
            // to OBJECT_NOT_FOUND even after disabling the hook. Verify the
            // actual code bytes instead of accepting that misleading status.
            toolkitErrorHookDisabled = ErrorEntryMatchesNative(executable);
            Log(std::string("Native runner error entry verified=") + (toolkitErrorHookDisabled ? "true" : "false")
                + " hook_api_status=" + AurieStatusToString(restoreStatus));
        } else if (alreadyNative) Log("Native runner error entry already matches original");
        else Log("YYError diagnostic hook owner was not found; entry left unchanged");
    }
    const auto status = engine->CreateCallback(module, EVENT_OBJECT_CALL, reinterpret_cast<void*>(OnCode), 0);
    Log(std::string("Read-only engine callback registration: ") + AurieStatusToString(status));
    if (clockProbeAllowed) Log("Development clock probe available on F10; initially disabled");
    if (clockProbeAllowed) optionsClock = std::make_unique<stonks::options::OptionsClock>(engine,module,gameDirectory,Log);
    if (clockProbeAllowed) nativeToolbarCommand=std::make_unique<stonks::toolbar::NativeToolbarCommand>(engine,module,currentBuild==&builds[0],optionsClock.get(),Log);
    if (clockProbeAllowed) {
        timelineTestMultiplier=fs::is_regular_file(gameDirectory/"native-timeline-soak.enabled")?3u:1u;
        if(timelineTestMultiplier!=1&&fs::is_regular_file(gameDirectory/"native-timeline-soak-3x-original.enabled"))timelineTestMultiplier=5;
        retentionSoakEnabled=nativeHostDayCaptureEnabled&&fs::is_regular_file(gameDirectory/"native-day-retention-soak.enabled");
        if(retentionSoakEnabled){timelineTestMultiplier=5;retentionSoakStarted=0;retentionSoakRestored=false;retentionSoakRunning=false;}
        worldClockRate=std::make_unique<stonks::clockrate::NativeClockRate>(module,currentBuild==&builds[0],Log,timelineTestMultiplier,ResolveBeforeDayRollover);
        if(retentionSoakEnabled)Log("retention_soak local_test_multiplier=5 original_speed_rate=3 target_stored_days=520 regular_rate=0.6 real_time_deadlines=unchanged");
        if(timelineTestMultiplier!=1&&!retentionSoakEnabled){
            timelineSoakPath=gameDirectory/("timeline-soak-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64())+".jsonl");
            timelineSoak=std::make_unique<stonks::soak::CalendarSoak>([](const std::string& line){
                std::ofstream output(timelineSoakPath,std::ios::binary|std::ios::app);
                if(!output||!output.write(line.data(),static_cast<std::streamsize>(line.size())))throw std::runtime_error("Local soak output unavailable");
            },[]{return worldClockRate&&worldClockRate->SetTestMultiplier(engineThread,1);});
            Log("timeline_soak local_test_multiplier="+std::to_string(timelineTestMultiplier)+" normal_rate=0.6 original_speed_rate="+std::to_string(0.6*timelineTestMultiplier)+" real_time_deadlines=unchanged");
        }
    }
    if (clockProbeAllowed) actorGuards = std::make_unique<stonks::actors::ActorGuards>(engine,module,gameDirectory,Log);
    if (clockProbeAllowed) quoteProbe = std::make_unique<stonks::quoteprobe::NativeQuoteProbe>(engine,gameDirectory,Log);
    const bool averageRequested=clockProbeAllowed&&fs::is_regular_file(gameDirectory/"native-global-average-probe.enabled");
    const bool shortCostsRequested=clockProbeAllowed&&fs::is_regular_file(gameDirectory/"native-short-costs-probe.enabled");
    const bool selfDebtRequested=clockProbeAllowed&&fs::is_regular_file(gameDirectory/"native-self-debt-probe.enabled");
    const bool fieldContextRequested=clockProbeAllowed&&fs::is_regular_file(gameDirectory/"native-field-context.enabled");
    const auto requestedProbes=unsigned(averageRequested)+unsigned(shortCostsRequested)+unsigned(selfDebtRequested)+unsigned(fieldContextRequested);
    if(requestedProbes>1)Log("native_context conflicting_local_probes_rejected no_probe_installed=1");
    if(averageRequested&&requestedProbes==1){
        stonks::actorcontext::Callbacks callbacks;
        callbacks.nativeBuildApproved=[]{return currentBuild&&!engineReadsDisabled;};
        callbacks.nativeCharacterReady=[]{return CurrentLocalCharacter().has_value();};
        nativeGlobalAverageProbe=std::make_unique<stonks::actorcontext::NativeGlobalAverageProbe>(engine,module,currentBuild==&builds[0],std::move(callbacks),true);
    }
    if(shortCostsRequested&&requestedProbes==1){
        stonks::actorcontext::shortcosts::Callbacks callbacks;
        callbacks.nativeBuildApproved=[]{return currentBuild&&!engineReadsDisabled;};
        callbacks.nativeCharacterReady=[]{return CurrentLocalCharacter().has_value();};
        callbacks.conflictingProbeConfigured=[]{return nativeGlobalAverageProbe!=nullptr||nativeSelfDebtProbe!=nullptr
            ||fs::is_regular_file(gameDirectory/"native-global-average-probe.enabled")
            ||fs::is_regular_file(gameDirectory/"native-self-debt-probe.enabled");};
        nativeShortCostsProbe=std::make_unique<stonks::actorcontext::shortcosts::NativeShortCostsProbe>(engine,module,currentBuild==&builds[0],std::move(callbacks),true);
    }
    if(selfDebtRequested&&requestedProbes==1){
        stonks::actorcontext::selfdebt::Callbacks callbacks;
        callbacks.nativeBuildApproved=[]{return currentBuild&&!engineReadsDisabled;};
        callbacks.currentSavedHost=[]{return nativeHostOrigin?nativeHostOrigin->CurrentBinding():std::nullopt;};
        callbacks.conflictingProbeConfigured=[]{return nativeGlobalAverageProbe!=nullptr||nativeShortCostsProbe!=nullptr
            ||fs::is_regular_file(gameDirectory/"native-global-average-probe.enabled")
            ||fs::is_regular_file(gameDirectory/"native-short-costs-probe.enabled");};
        nativeSelfDebtProbe=std::make_unique<stonks::actorcontext::selfdebt::NativeSelfDebtProbe>(engine,module,currentBuild==&builds[0],std::move(callbacks),true);
    }
    if(fieldContextRequested&&requestedProbes==1){
        nativeFieldContextMigrationEnabled=fs::is_regular_file(gameDirectory/"native-field-context-migration.enabled");
        nativeFieldNamespaceEnabled=nativeFieldContextMigrationEnabled&&fs::is_regular_file(gameDirectory/"native-field-namespace.enabled");
        stonks::actorcontext::fieldcontext::Callbacks callbacks;
        callbacks.nativeBuildApproved=[]{return currentBuild&&!engineReadsDisabled;};
        callbacks.nativeCharacterReady=[]{return CurrentLocalCharacter().has_value()
            ||(nativeHostOrigin&&nativeHostOrigin->CurrentBinding().has_value());};
        callbacks.currentSavedHost=[]{return nativeHostOrigin?nativeHostOrigin->CurrentBinding():std::nullopt;};
        callbacks.conflictingProbeConfigured=[]{return nativeGlobalAverageProbe!=nullptr||nativeShortCostsProbe!=nullptr||nativeSelfDebtProbe!=nullptr
            ||fs::is_regular_file(gameDirectory/"native-global-average-probe.enabled")
            ||fs::is_regular_file(gameDirectory/"native-short-costs-probe.enabled")
            ||fs::is_regular_file(gameDirectory/"native-self-debt-probe.enabled");};
        nativeFieldContext=std::make_unique<stonks::actorcontext::fieldcontext::NativeFieldContext>(engine,module,currentBuild==&builds[0],std::move(callbacks),true);
    }
    if (clockProbeAllowed && legacyWorldPreview) freshCapture = std::make_unique<stonks::initialization::NativeFreshCapture>(engine,module,
        currentBuild==&builds[0] ? stonks::initialization::Edition::Steam : stonks::initialization::Edition::Gog,gameDirectory,Log);
    if (clockProbeAllowed && fs::exists(gameDirectory / "native-session-probe.enabled")) {
        std::function<bool()> probe;
        if (actorGuards && actorGuards->Allowed()) probe = [] { return actorGuards->Install() && actorGuards->Probe(); };
        nativeSession = std::make_unique<stonks::game::NativeSessionBridge>(engine,
            static_cast<std::uint8_t>(currentBuild - builds + 1), gameDirectory, Log, std::move(probe));
        // Explicit legacy diagnostics only. A transport listener must never
        // silently convert Start Game or Load into a multiplayer world.
        nativeSession->AllowWorldPublication(legacyWorldPreview);
        if(!legacyWorldPreview){
            if(nativeWorldWorkerRequested){
                // Slot reservations belong to ONE native profile, not to the
                // shared game image. Validate that private profile before
                // deriving or opening any dedicated-world state directory.
                multiplayerProfile=std::make_unique<stonks::mpprofile::NativeMultiplayerProfile>(currentBuild==&builds[0]
                    ?stonks::hostopening::Edition::Steam:stonks::hostopening::Edition::Gog);
                multiplayerProfile->OpenCurrentProcess(true);
                if(!multiplayerProfile->Inspect().opened||multiplayerProfile->Inspect().bound)return AURIE_MODULE_INITIALIZATION_FAILED;
                nativeEvidenceProfileRoot=multiplayerProfile->NativeGameRoot();
                nativeHostStateRoot=nativeEvidenceProfileRoot.parent_path().parent_path()/"host-world-state";
            }
            nativeHostCreation=std::make_unique<stonks::titlemenu::HostCreationBinding>(engine,module,
                currentBuild==&builds[0],nativeHostStateRoot,
                []{return nativeSession?nativeSession->GetHostBootstrap():std::nullopt;},Log,
                []{if(nativeSession)nativeSession->Stop();},
                []{return multiplayerProfile&&multiplayerProfile->Inspect().requested&&!multiplayerProfile->AllowsSinglePlayerStart();});
            hostOpening=std::make_unique<stonks::hostopening::NativeHostOpening>(
                engine,module,currentBuild==&builds[0],nativeHostStateRoot,Log);
            if(saveEvidence){
                std::array<wchar_t,32768> local{};
                const auto count=GetEnvironmentVariableW(L"LOCALAPPDATA",local.data(),static_cast<DWORD>(local.size()));
                if(count&&count<local.size()){
                    nativeEvidenceProfileRoot=fs::path(local.data())/"STONKS_9800";
                    hostOpening->BindSaveEvidence(saveEvidence.get(),nativeEvidenceProfileRoot);
                }
                else Log("save_evidence trusted_profile_environment_unavailable");
            }
            if(quoteProbe&&saveEvidence&&saveEvidenceLifetime&&fs::exists(gameDirectory/"native-multiplayer-world.enabled")){
                stonks::actorcontext::calendar::Callbacks calendar;
                calendar.nativeBuildApproved=[]{return currentBuild&&!engineReadsDisabled;};
                calendar.currentHostContext=CurrentNativeCalendarContext;
                nativeCalendarObserver=std::make_unique<stonks::actorcontext::calendar::NativeCalendarObserver>(engine,module,currentBuild==&builds[0],std::move(calendar),true);
                nativeGameplay=std::make_unique<stonks::gameplay::NativeGameplay>(engine,module,nativeSession.get(),quoteProbe.get(),
                    currentBuild==&builds[0],nativeHostStateRoot,Log,nativeCalendarObserver.get(),gameDirectory);
            }
            // Loading a host must retain capture for subsequent ordinary saves.
            // Existing files are never retroactively turned into checkpoints.
            hostCheckpointEnabled=nativeGameplay&&saveEvidence
                &&(nativeWorldWorkerRequested||fs::is_regular_file(gameDirectory/"native-host-checkpoints.enabled")
                    ||fs::is_regular_file(gameDirectory/"native-host-load.enabled"));
            stopAfterHostCheckpoint=hostCheckpointEnabled&&fs::is_regular_file(gameDirectory/"native-host-checkpoint-stop.enabled");
            if(nativeGameplay&&!nativeEvidenceProfileRoot.empty()&&fs::is_regular_file(gameDirectory/"native-host-retirement.enabled")){
                const auto originRoot=gameDirectory/"saved-host-origins",retiredRoot=gameDirectory/"retired-actors";
                fs::create_directory(originRoot);fs::create_directory(retiredRoot);
                stonks::hostorigin::Callbacks origin;origin.savedHost=CurrentSavedNativeHost;
                nativeHostOrigin=std::make_unique<stonks::hostorigin::NativeHostOrigin>(originRoot,nativeEvidenceProfileRoot,std::move(origin),true);
                stonks::retirement::Callbacks retired;retired.currentSavedActor=[]{return nativeHostOrigin?nativeHostOrigin->CurrentBinding():std::nullopt;};
                nativeHostRetirement=std::make_unique<stonks::retirement::NativeRetirementCoordinator>(engine,currentBuild==&builds[0],retiredRoot,nativeEvidenceProfileRoot,std::move(retired),true);
                if(fs::is_regular_file(gameDirectory/"native-day-context-capture.enabled")){
                    stonks::actorcontext::daycontext::Callbacks context;
                    context.nativeBuildApproved=[]{return currentBuild&&!engineReadsDisabled;};
                    context.currentSavedSource=[]()->std::optional<stonks::actorcontext::daycontext::Source>{
                        const auto saved=CurrentSavedNativeHost();
                        const auto binding=nativeHostOrigin?nativeHostOrigin->CurrentBinding():std::nullopt;
                        if(!saved||!binding)return {};
                        const auto facts=stonks::hostorigin::detail::FromSaved(*saved);
                        if(!facts||facts->initial!=*binding)return {};
                        return stonks::actorcontext::daycontext::Source{*binding,facts->source};
                    };
                    const auto currentSource=context.currentSavedSource;
                    nativeDayContextFrame=std::make_unique<stonks::actorcontext::daycontext::NativeDayContextFrame>(engine,currentBuild==&builds[0],std::move(context),true);
                    nativeDayContextFamilyEnabled=fs::is_regular_file(gameDirectory/"native-day-context-family.enabled");
                    if(fs::is_regular_file(gameDirectory/"native-day-context-resources.enabled")){
                        stonks::actorcontext::resources::Callbacks snapshot;
                        snapshot.nativeBuildApproved=[]{return currentBuild&&!engineReadsDisabled;};
                        snapshot.currentSavedHost=[]{return nativeHostOrigin?nativeHostOrigin->CurrentBinding():std::nullopt;};
                        snapshot.currentSavedSource=currentSource;
                        nativeDayCurrentSnapshot=std::make_unique<stonks::actorcontext::resources::NativeContextResourceSnapshot>(engine,currentBuild==&builds[0],std::move(snapshot),true);
                        nativeFinancialRowsEnabled=fs::is_regular_file(gameDirectory/"native-financial-rows.enabled");
                        stonks::actorcontext::privateresources::Callbacks resources;
                        resources.nativeBuildApproved=[]{return currentBuild&&!engineReadsDisabled;};
                        resources.currentSavedHost=[]{return nativeHostOrigin?nativeHostOrigin->CurrentBinding():std::nullopt;};
                        resources.currentSavedSource=currentSource;
                        nativeDayCurrentResources=std::make_unique<stonks::actorcontext::privateresources::NativePrivateResourceSet>(engine,currentBuild==&builds[0],std::move(resources),true);
                    }
                }
                if(nativeFieldContext&&!nativeFieldContextMigrationEnabled&&fs::is_regular_file(gameDirectory/"native-actor-cells.enabled")){
                    stonks::actorcontext::actorcells::Callbacks cells;
                    cells.nativeBuildApproved=[]{return currentBuild&&!engineReadsDisabled;};
                    cells.currentSavedSource=[]()->std::optional<stonks::actorcontext::actorcells::Source>{
                        const auto saved=CurrentSavedNativeHost();
                        const auto binding=nativeHostOrigin?nativeHostOrigin->CurrentBinding():std::nullopt;
                        if(!saved||!binding)return {};
                        const auto facts=stonks::hostorigin::detail::FromSaved(*saved);
                        if(!facts||facts->initial!=*binding)return {};
                        return stonks::actorcontext::actorcells::Source{*binding,facts->source};
                    };
                    nativeActorCellFrame=std::make_unique<stonks::actorcontext::actorcells::NativeActorCellFrame>(engine,currentBuild==&builds[0],std::move(cells),true);
                }
                if(fs::is_regular_file(gameDirectory/"native-context-resources.enabled")){
                    stonks::actorcontext::resources::Callbacks resources;
                    resources.nativeBuildApproved=[]{return currentBuild&&!engineReadsDisabled;};
                    resources.currentSavedHost=[]{return nativeHostOrigin?nativeHostOrigin->CurrentBinding():std::nullopt;};
                    nativeContextResources=std::make_unique<stonks::actorcontext::resources::NativeContextResourceSnapshot>(engine,currentBuild==&builds[0],std::move(resources),true);
                }
                if(nativeContextResources&&fs::is_regular_file(gameDirectory/"native-private-resources.enabled")){
                    stonks::actorcontext::privateresources::Callbacks resources;
                    resources.nativeBuildApproved=[]{return currentBuild&&!engineReadsDisabled;};
                    resources.currentSavedHost=[]{return nativeHostOrigin?nativeHostOrigin->CurrentBinding():std::nullopt;};
                    nativePrivateResources=std::make_unique<stonks::actorcontext::privateresources::NativePrivateResourceSet>(engine,currentBuild==&builds[0],std::move(resources),true);
                }
                // Fixed disposable namespace AND a deliberate local flag.
                // Never expose test cash to packets, Meow or normal host forms.
                nativeBankruptcyFixtureEnabled=(gameDirectory.filename()=="smoke-steam-w13"||gameDirectory.filename()=="smoke-steam-w22"
                    ||gameDirectory.filename()=="smoke-steam-hostfront")
                    &&fs::is_regular_file(gameDirectory/"native-bankruptcy-fixture.enabled");
                nativeBankruptcyFixtureWaitGuest=fs::is_regular_file(gameDirectory/"native-bankruptcy-fixture-wait-guest.enabled");
                nativeRetiredWorldClockProbeEnabled=gameDirectory.filename()=="smoke-steam-w22"
                    &&fs::is_regular_file(gameDirectory/"native-retired-world-clock-probe.enabled");
                nativeParttimeCalendarFixtureEnabled=gameDirectory.filename()=="smoke-steam-w18"&&nativeCalendarObserver
                    &&fs::is_regular_file(gameDirectory/"native-parttime-calendar-fixture.enabled");
            }
            if(fs::is_regular_file(gameDirectory/"native-client-characters.enabled")){
                // Owned-world frontends are ordinary clients on both editions.
                // Keep this local, once-after-trade reproduction confined to
                // fixed development copies; never arm the hidden world worker.
                nativeGuestBankruptcyFixtureEnabled=nativeClientDay.enabled
                    &&(gameDirectory.filename()=="smoke-gog-w22"||gameDirectory.filename()=="smoke-gog-hostfront"
                        ||gameDirectory.filename()=="smoke-gog-hostpeer"||gameDirectory.filename()=="smoke-steam-hostpeer"
                        ||gameDirectory.filename()=="smoke-gog-ownerhide"||gameDirectory.filename()=="smoke-steam-ownerhide")
                    &&fs::is_regular_file(gameDirectory/"native-guest-bankruptcy-fixture.enabled");
                nativeWorldsaveScenarioEnabled=!nativeWorldWorkerRequested&&nativeClientDay.enabled
                    &&(gameDirectory.filename()=="smoke-steam-worldsave"||gameDirectory.filename()=="smoke-gog-worldsave"||gameDirectory.filename()=="smoke-steam-worldclient"
                        ||(gameDirectory.filename()=="smoke-gog-corpsource"
                            &&fs::is_regular_file(gameDirectory/"native-local-profile-reuse.enabled"))
                        ||((gameDirectory.filename()=="smoke-gog-estate"||gameDirectory.filename()=="smoke-steam-estate")
                            &&fs::is_regular_file(gameDirectory/"native-property-market.enabled")))
                    &&fs::is_regular_file(gameDirectory/"native-worldsave-scenarios.enabled");
                nativeClientWorld=std::make_unique<stonks::clientworld::NativeClientWorld>(engine,currentBuild==&builds[0],nativeCalendarObserver.get());
                nativeGuestStockTime=std::make_unique<stonks::gameplay::NativeStockTime>(engine,module,currentBuild==&builds[0],[]{
                    return nativeClientWorld&&nativeClientWorld->GuestBound()&&nativeWorldController>=0
                        &&nativeClientWorld->SuppressIndependentClock(nativeWorldController);
                });
                if(!multiplayerProfile)multiplayerProfile=std::make_unique<stonks::mpprofile::NativeMultiplayerProfile>(currentBuild==&builds[0]
                    ?stonks::hostopening::Edition::Steam:stonks::hostopening::Edition::Gog);
                const auto opened=multiplayerProfile->OpenCurrentProcess(true,[](const fs::path& registered){
                    // Explicit local candidate-client test only. Reuse the
                    // existing private profile beside its unchanged worker;
                    // keep profile identity/hash/lock and checkpoint gates.
                    if(!currentBuild||!fs::is_regular_file(gameDirectory/"native-local-profile-reuse.enabled"))return false;
                    fs::path expected;
                    if(gameDirectory.filename()=="smoke-gog-corpsource"&&currentBuild==&builds[1])
                        expected=gameDirectory.parent_path()/"smoke-gog-corpforce"/"STONKS-9800.exe";
                    else if(gameDirectory.filename()=="smoke-gog-stock22"&&currentBuild==&builds[1])
                        expected=gameDirectory.parent_path()/"smoke-gog-corpsource"/"STONKS-9800.exe";
                    else if(gameDirectory.filename()=="smoke-steam-worldclient"&&currentBuild==&builds[0])
                        expected=gameDirectory.parent_path()/"smoke-steam-worldsave"/"STONKS-9800.exe";
                    else return false;
                    return fs::weakly_canonical(registered)==fs::weakly_canonical(expected)&&DetectBuild(registered)==currentBuild;
                });
                Log(std::string("native_multiplayer_profile code=")+stonks::mpprofile::Name(opened));
                if(multiplayerProfile->Inspect().opened){
                    const auto connectionRoot=multiplayerProfile->NativeGameRoot().parent_path().parent_path()/"player-connections";
                    const bool configured=nativeSession->ConfigurePlayerReconnect(connectionRoot,[]()->std::optional<stonks::game::SavedPlayerContext>{
                        const auto bound=multiplayerProfile?multiplayerProfile->InspectBinding():std::nullopt;
                        if(!bound)return {};return stonks::game::SavedPlayerContext{bound->world,bound->player};
                    });
                    Log(std::string("native_player_connection configured=")+(configured?"1":"0"));
                }
                if(multiplayerProfile->Inspect().opened&&(nativeWorldWorkerRequested||fs::is_regular_file(gameDirectory/"native-host-load.enabled"))){
                    stonks::hostload::Callbacks load;
                    load.worldWorker=nativeWorldWorkerRequested;
                    load.privateRoot=nativeHostStateRoot;
                    load.nativeRoot=multiplayerProfile->NativeGameRoot();
                    load.checkpointRoot=load.nativeRoot.parent_path().parent_path()/"host-checkpoints";
                    load.buildApproved=[]{return currentBuild&&!engineReadsDisabled;};
                    load.calendar=nativeCalendarObserver.get();
                    load.recover=[]{return nativeGameplay&&nativeHostLoad&&nativeGameplay->ResumeSavedHost(engineThread,*nativeHostLoad);};
                    load.bindAfterLoad=BindNativeAfterLoadObserver;
                    load.launch=[](CInstance* self,std::string_view path,std::string_view slot){
                        return nativeMultiplayerLoadGuard&&nativeMultiplayerLoadGuard->RunTrustedLoadStart(self,path,slot);
                    };
                    load.log=Log;nativeHostLoad=std::make_unique<stonks::hostload::NativeHostLoad>(engine,currentBuild==&builds[0],*nativeSession,std::move(load));
                }
                nativeMultiplayerLoadGuard=std::make_unique<stonks::clientcharacter::NativeMultiplayerLoadGuard>(engine,module,currentBuild==&builds[0],
                    []{return multiplayerProfile&&multiplayerProfile->Inspect().requested&&!multiplayerProfile->AllowsSinglePlayerStart();},
                    [](std::string_view path){
                        if(nativeHostLoad&&nativeHostLoad->OwnsContinuation()){
                            const bool permitted=nativeHostLoad->AllowLoad(path);
                            if(permitted){nativeHostLoadgameOwner=nativeHostLoad.get();nativeHostLoadgameImmediate=0;}
                            return permitted;
                        }
                        const bool allowed=nativeClientRejoin&&nativeClientRejoin->AllowNativeLoad(path);
                        if(allowed){nativeRejoinLoadgameOwner=nativeClientRejoin.get();nativeRejoinLoadgameImmediate=0;}
                        static unsigned observed=0;
                        if(loadTimingEnabled&&observed++<8){
                            Log(std::string("load_boundary_authorization allowed=")+(allowed?"1":"0")
                                +" phase="+(nativeClientRejoin?stonks::clientrejoin::Name(nativeClientRejoin->CurrentPhase()):"absent")
                                +" stage="+(nativeClientRejoin?nativeClientRejoin->Stage():"absent"));
                        }
                        return allowed;
                    },[](std::string_view path,bool returned){
                        if(auto* host=nativeHostLoadgameOwner){
                            const auto count=nativeHostLoadgameImmediate;nativeHostLoadgameOwner=nullptr;nativeHostLoadgameImmediate=0;
                            if(nativeHostLoad.get()==host){host->LoadReturned(path,returned);if(count)host->ScriptReturned(returned&&count==1);}
                            return;
                        }
                        auto* owner=nativeRejoinLoadgameOwner;const auto count=nativeRejoinLoadgameImmediate;
                        nativeRejoinLoadgameOwner=nullptr;nativeRejoinLoadgameImmediate=0;
                        if(owner&&nativeClientRejoin.get()==owner){
                            owner->ObserveNativeLoadOutcome(path,returned);
                            if(count)owner->ObserveNativeLoadScriptOutcome(returned&&count==1);
                        }
                    });
                nativeMultiplayerLoadGuard->ConfigureTitleRouting(
                    [](unsigned slot){return multiplayerProfile&&multiplayerProfile->InspectLocalSlot(slot).has_value();},
                    [](CInstance* self,std::string_view path,std::string_view slot){
                        if(nativeHostLoad&&nativeHostLoad->OwnsContinuation())return nativeHostLoad->AllowStart(self,path,slot);
                        return nativeClientRejoin&&nativeClientRejoin->AllowNativeLoadStart(self,path,slot);
                    },[](unsigned slot){return nativeHostLoad&&nativeHostLoad->TaggedSlot(slot);},
                    [](CInstance* self,const stonks::clientcharacter::NativeLoadSelection& selected){
                        if(!nativeHostLoad)return stonks::clientcharacter::HostLoadRoute::Rejected;
                        unsigned port=49312;
                        const auto exists=engine->CallBuiltin("variable_global_exists",{RValue("stonks_mp_native_host_port")});
                        if(exists.ToDouble()==1){
                            const auto value=engine->CallBuiltin("variable_global_get",{RValue("stonks_mp_native_host_port")});
                            if(value.m_Kind!=VALUE_STRING)return stonks::clientcharacter::HostLoadRoute::Rejected;
                            const auto text=value.ToString();const auto parsed=std::from_chars(text.data(),text.data()+text.size(),port);
                            if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||!port||port>65535)return stonks::clientcharacter::HostLoadRoute::Rejected;
                        }
                        return nativeHostLoad->Route(engineThread,self,selected,static_cast<std::uint16_t>(port));
                    },[](unsigned slot){
                        if(!nativeSession||!multiplayerProfile)return false;
                        const auto tag=multiplayerProfile->InspectLocalSlot(slot);
                        return tag&&nativeSession->IsSavedWorldOwner({tag->context.world,tag->context.player});
                    });
                if(multiplayerProfile->Inspect().opened){
                    nativeCashGrantClient=std::make_unique<stonks::cashgrant::NativeCashGrantClient>(*nativeSession,Log);
                    stonks::clientcharacter::Callbacks callbacks;
                    callbacks.creationJournalRoot=multiplayerProfile->NativeGameRoot().parent_path().parent_path()/"character-state";
                    callbacks.joinedWorld=JoinedNativeWorld;callbacks.log=Log;
                    callbacks.requestCashGrant=[](const auto& joined){
                        if(!nativeCashGrantClient)return false;
                        // Cold install at this outer cursor boundary, before
                        // opening any native picker/character continuation.
                        if(!nativeClientContinuationGateAttempted){
                            nativeClientContinuationGateAttempted=true;
                            nativeClientContinuationGateReady=hostOpening&&hostOpening->BindContinuationGate(engineThread,[]{
                                return !nativeHostCreation||nativeHostCreation->AllowGostart();
                            });
                            Log(std::string("native_client_continuation_gate ready=")+(nativeClientContinuationGateReady?"1":"0"));
                        }
                        return nativeClientContinuationGateReady&&nativeCashGrantClient->Request(joined);
                    };
                    callbacks.readCashGrant=[](const auto& joined){return nativeCashGrantClient?nativeCashGrantClient->Read(joined):std::nullopt;};
                    callbacks.cashGrantFailure=[](const auto& joined)->std::optional<std::string>{
                        if(nativeClientContinuationGateAttempted&&!nativeClientContinuationGateReady)
                            return "The character startup guard could not be installed. Restart the game.";
                        return nativeCashGrantClient?nativeCashGrantClient->Failure(joined):std::optional<std::string>("The character grant service is unavailable.");
                    };
                    callbacks.bindProfile=[](const auto& a){if(!multiplayerProfile)return false;
                        const auto code=multiplayerProfile->Bind({a.remoteWorld,a.player});
                        return code==stonks::mpprofile::Code::Bound||code==stonks::mpprofile::Code::Duplicate;};
                    callbacks.reserveSlot=[](const auto& a,unsigned slot){if(!multiplayerProfile)return false;
                        const auto base=multiplayerProfile->NativeGameRoot().parent_path().parent_path()/"trade-state";
                        if(!stonks::clientwallet::PrepareCharacterJournalRoot(base,a.incarnation))return false;
                        const auto code=multiplayerProfile->ReserveSlot({a.remoteWorld,a.player},slot,a.incarnation);
                        return code==stonks::mpprofile::Code::Reserved||code==stonks::mpprofile::Code::Duplicate;};
                    nativeClientCharacter=std::make_unique<stonks::clientcharacter::NativeClientCharacter>(engine,currentBuild==&builds[0],*nativeHostCreation,std::move(callbacks));
                    stonks::clientrejoin::Callbacks rejoin;
                    rejoin.creationJournalRoot=multiplayerProfile->NativeGameRoot().parent_path().parent_path()/"character-state";
                    rejoin.tradeJournalRoot=multiplayerProfile->NativeGameRoot().parent_path().parent_path()/"trade-state";
                    fs::create_directory(rejoin.tradeJournalRoot);
                    rejoin.joinedWorld=JoinedNativeWorld;
                    rejoin.latestAuthenticatedWorld=[]{return latestAuthenticatedGuestWorld;};
                    rejoin.checkpointWorld=[]()->std::optional<stonks::nativecheckpointreconcile::AuthenticatedWorldSnapshot>{
                        if(!latestAuthenticatedGuestWorld||!latestAuthenticatedGuestWorldSource)return {};
                        return stonks::nativecheckpointreconcile::AuthenticatedWorldSnapshot{*latestAuthenticatedGuestWorldSource,latestAuthenticatedGuestWorld->snapshot};
                    };
                    rejoin.nativeBuildApproved=[]{return currentBuild&&!engineReadsDisabled;};
                    rejoin.noGuestFrameApplied=[]{return nativeClientWorld&&!nativeClientWorld->HasAppliedGuestFrame()
                        &&!nativeClientWorld->HasAttemptedGuestWrite()
                        &&!nativeClientWorld->GuestBound()&&!nativeClientWorld->Faulted();};
                    rejoin.selectedNativeLoad=[]{return nativeTitleLoadSelection;};
                    rejoin.launchNativeLoad=[](CInstance* self,std::string_view path,std::string_view slot){return nativeMultiplayerLoadGuard&&nativeMultiplayerLoadGuard->RunTrustedLoadStart(self,path,slot);};
                    rejoin.beginRepairCheckpoint=[](const auto& c){return BeginNativeClientCheckpoint(c,false,true);};
                    rejoin.repairCheckpoint=NativeClientCheckpointRecord;
                    rejoin.tradedCheckpointResumeEnabled=fs::is_regular_file(gameDirectory/"native-client-checkpoint-resume.enabled");
                    rejoin.selectedCheckpoint=[]()->std::optional<stonks::hostopening::Key>{
                        const auto selected=gameDirectory/"native-client-checkpoint-selected.receipt";
                        const auto attributes=GetFileAttributesW(selected.c_str());
                        if(attributes==INVALID_FILE_ATTRIBUTES){if(GetLastError()==ERROR_FILE_NOT_FOUND)return {};throw 1;}
                        if(attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))throw 1;
                        stonks::hostopening::Key receipt{};std::ifstream input(selected,std::ios::binary);
                        input.read(reinterpret_cast<char*>(receipt.data()),receipt.size());
                        if(input.gcount()!=static_cast<std::streamsize>(receipt.size())||input.peek()!=std::char_traits<char>::eof())throw 1;
                        return receipt;
                    };
                    rejoin.log=Log;
                    nativeClientRejoin=std::make_unique<stonks::clientrejoin::NativeClientRejoin>(engine,currentBuild==&builds[0],*multiplayerProfile,*nativeSession,std::move(rejoin));
                    if(fs::is_regular_file(gameDirectory/"native-client-trades.enabled")){
                        stonks::clienttrades::Callbacks trades;
                        trades.journalRoot=multiplayerProfile->NativeGameRoot().parent_path().parent_path()/"trade-state";
                        fs::create_directory(trades.journalRoot);
                        trades.currentCharacter=[]{
                            auto local=CurrentLocalCharacter();
                            // The transport worker can stop inside savegame,
                            // before the engine pumps the disconnect event.
                            // Only the active save verifier may read the old
                            // binding. It still checks the native controller,
                            // slot, private state and exact armed frontier.
                            if(!local&&readingCheckpointFrontier&&saveEvidence&&saveEvidence->ClientCheckpointBusy()
                                &&nativeSession&&nativeSession->GuestLinkInterrupted()
                                &&nativeClientTrades&&latestAuthenticatedGuestWorldSource)
                                return nativeClientTrades->InterruptedSaveOwner(*latestAuthenticatedGuestWorldSource);
                            return local;
                        };
                        trades.resumedEpoch=[](const auto& character){return nativeClientRejoin?nativeClientRejoin->WalletEpoch(character):std::nullopt;};
                        trades.currentWorld=[]{
                            auto current=lastGuestWorldSnapshot;
                            // Exchange cutoff and wallet readback compare against
                            // the local controller. Keep nativeDate for custody.
                            if(current)current->clock.nativeDateTime=lastGuestLocalClock.nativeDateTime;
                            return current;
                        };
                        trades.commodityPrices=[]()->std::optional<stonks::gameplay::CommodityPrices>{
                            if(!lastGuestWorldSnapshot||rejoinDays.Active()||nativeClientDay.attempted)return {};
                            return lastGuestCommodityPrices;
                        };
                        trades.guestController=[](std::int64_t id){return nativeGuestStockTimeReady&&nativeGuestStockTime
                            &&!nativeGuestStockTime->Counts().scopeFailures&&nativeClientWorld&&nativeClientWorld->SuppressIndependentClock(id);};
                        trades.log=Log;
                        clientCheckpointEnabled=saveEvidence&&fs::is_regular_file(gameDirectory/"native-client-checkpoint-evidence.enabled");
                        clientCheckpointStoreEnabled=clientCheckpointEnabled&&fs::is_regular_file(gameDirectory/"native-client-checkpoint-store.enabled");
                        clientCheckpointCanonicalProbeEnabled=clientCheckpointStoreEnabled&&fs::is_regular_file(gameDirectory/"native-client-checkpoint-canonical.enabled");
                        if(clientCheckpointEnabled)trades.checkpointBusy=[]{return !saveEvidence||clientCheckpointStoreFailed||saveEvidence->ClientCheckpointBusy();};
                        trades.beginAllocationCheckpoint=[](const auto& c){return BeginNativeClientCheckpoint(c);};
                        trades.allocationCheckpoint=NativeClientCheckpointRecord;
                        trades.allocationReady=[]{return !nativeClientProperties||nativeClientProperties->Quiescent();};
                        trades.passiveAllocationProbe=(gameDirectory.filename()=="smoke-steam-estate"||gameDirectory.filename()=="smoke-gog-corpsource")
                            &&fs::is_regular_file(gameDirectory/"native-passive-allocation-probe.enabled");
                        trades.allocationWorld=[]()->std::optional<stonks::clientworld::Snapshot>{
                            if(!latestAuthenticatedGuestWorld||!latestAuthenticatedGuestWorldSource||!nativeSession)return {};
                            const auto source=nativeSession->GetJoinBootstrap();if(!source||source->session!=latestAuthenticatedGuestWorldSource->session||source->player!=latestAuthenticatedGuestWorldSource->player
                                ||source->connectionGeneration!=latestAuthenticatedGuestWorldSource->connectionGeneration||source->permit!=latestAuthenticatedGuestWorldSource->permit)return {};
                            return latestAuthenticatedGuestWorld->snapshot;
                        };
                        nativeClientTrades=std::make_unique<stonks::clienttrades::NativeClientTrades>(engine,module,currentBuild==&builds[0],*nativeSession,std::move(trades));
                        if(fs::is_regular_file(gameDirectory/"native-property-market.enabled")){
                            stonks::clientproperties::Callbacks properties;
                            properties.journalRoot=multiplayerProfile->NativeGameRoot().parent_path().parent_path()/"property-state";
                            fs::create_directory(properties.journalRoot);
                            properties.character=CurrentLocalCharacter;
                            properties.controller=[](std::int64_t expected)->CInstance*{
                                const auto local=CurrentLocalCharacter();
                                if(!local||local->controller!=expected||nativeClientDay.controller!=expected)return nullptr;
                                return nativeClientDay.observedControl;
                            };
                            // The property catalog is live-only. During replay
                            // the mirrored world is a historical closing price.
                            properties.world=[]{return rejoinDays.Active()?std::nullopt:lastGuestWorldSnapshot;};
                            properties.quiet=[]{return !rejoinDays.Active()&&nativeClientTrades&&nativeClientTrades->QuiescentForRetirement()
                                &&!nativeClientDay.active&&(!saveEvidence||!saveEvidence->ClientCheckpointBusy());};
                            properties.verifiedRestore=[](const auto& c){return nativeClientRejoin&&nativeClientRejoin->WalletEpoch(c).has_value();};
                            properties.beginCheckpoint=[](const auto& c){return BeginNativeClientCheckpoint(c);};
                            properties.checkpointCommitted=[](const auto& c,const auto& generation){
                                if(clientCheckpointStoreFailed||!clientCheckpointDurableObservation)return false;const auto& saved=*clientCheckpointDurableObservation;const auto& context=saved.context;
                                return saved.ticket.generation==generation&&context.world==c.affinity.remoteWorld&&context.session==c.affinity.session&&context.player==c.affinity.player&&context.incarnation==c.affinity.incarnation&&context.connectionGeneration==c.affinity.connectionGeneration&&context.controller==c.controller&&context.slot==c.localCreation.context.slotKey;
                            };
                            properties.log=Log;
                            nativeClientProperties=std::make_unique<stonks::clientproperties::NativeClientProperties>(engine,module,currentBuild==&builds[0],*nativeSession,std::move(properties));
                        }
                        nativeGuestParttimeCalendarFixtureEnabled=gameDirectory.filename()=="smoke-steam-w19"
                            &&fs::is_regular_file(gameDirectory/"native-guest-parttime-calendar-fixture.enabled");
                    }
                }
                if(nativeGameplay&&fs::is_regular_file(gameDirectory/"native-client-trades.enabled")){
                    // This enables the cooperative native-client escrow
                    // protocol, not remote wallet attestation. The domain
                    // still authenticates player/world/permit/quote/custody.
                    nativeGameplay->SetCustodyExecutionGate([](const auto& context,const auto& intent){
                        return nativeSession&&nativeSession->Hosting()&&nativeGameplay&&nativeGameplay->WorldAvailable()
                            &&context.connectionGeneration&&context.requestId&&intent.incarnation;
                    });
                }
            }
        }
        if(multiplayerProfile&&multiplayerProfile->Inspect().opened&&(nativeWorkerEndpoint||fs::is_regular_file(gameDirectory/"native-host-worker.enabled"))){
            const bool parentEnabled=!nativeWorldWorkerRequested&&fs::is_regular_file(gameDirectory/"native-host-worker.enabled");
            nativeWorldSupervisor=std::make_unique<stonks::worldprocess::NativeWorldSupervisor>(engine,*nativeSession,*multiplayerProfile,
                static_cast<unsigned>(currentBuild-builds+1),parentEnabled,std::move(nativeWorkerEndpoint),[](unsigned index)->std::optional<stonks::worldprocess::Invitation>{
                    const auto ticket=nativeHostLoad&&nativeHostLoad->Ready()?nativeHostLoad->Ticket():(nativeHostCreation?nativeHostCreation->PendingHostCharacter():std::nullopt);
                    const auto origin=nativeHostOrigin?nativeHostOrigin->CurrentBinding():std::nullopt;
                    if(!ticket||!origin||!nativeGameplay||!nativeGameplay->WorldAvailable()||!nativeGameplay->OwnsWorldClock()
                        ||ticket->worldId!=origin->actor.world)return {};
                    const auto source=nativeSession?nativeSession->ReadLocalHostInvitation(index):std::nullopt;if(!source)return {};
                    stonks::worldprocess::Invitation out;out.session=source->session;out.world=ticket->worldId;
                    out.identity=source->identity;out.secret=source->secret;out.port=source->port;out.count=source->count;out.index=index;return out;
                },Log,HostedWorldSaveRequest);
        }
        Log("Native loopback session bridge enabled; waiting for explicit Host/Join");
    }
    return status;
}
EXPORTED AurieStatus ModuleInitialize(AurieModule* module,const fs::path&) {
    AurieStatus status=AURIE_MODULE_INITIALIZATION_FAILED;
    try{status=InitializeBridge(module);}catch(...){try{Log("Native bridge initialization unavailable");}catch(...){}}
    if(AurieSuccess(status))bridgeInitializationComplete.store(true,std::memory_order_release);
    if(saveEvidenceLifetime)return AURIE_SUCCESS;
    return status;
}

EXPORTED AurieStatus ModuleUnload(AurieModule* module, const fs::path&) {
    if(saveEvidence&&!saveEvidence->CanShutdown())return AURIE_UNAVAILABLE;
    if(nativeGlobalAverageProbe&&!nativeGlobalAverageProbe->CanShutdown())return AURIE_UNAVAILABLE;
    if(nativeShortCostsProbe&&!nativeShortCostsProbe->CanShutdown())return AURIE_UNAVAILABLE;
    if(nativeContextResources&&!nativeContextResources->CanShutdown())return AURIE_UNAVAILABLE;
    if(nativePrivateResources&&!nativePrivateResources->CanShutdown())return AURIE_UNAVAILABLE;
    if(nativeSelfDebtProbe&&!nativeSelfDebtProbe->CanShutdown())return AURIE_UNAVAILABLE;
    if(nativeFieldContext&&!nativeFieldContext->CanShutdown())return AURIE_UNAVAILABLE;
    if(nativeActorCellFrame&&!nativeActorCellFrame->CanShutdown())return AURIE_UNAVAILABLE;
    if(nativeDayContextFrame&&!nativeDayContextFrame->CanShutdown())return AURIE_UNAVAILABLE;
    if(nativeDayCurrentSnapshot&&!nativeDayCurrentSnapshot->CanShutdown())return AURIE_UNAVAILABLE;
    if(nativeDayCurrentResources&&!nativeDayCurrentResources->CanShutdown())return AURIE_UNAVAILABLE;
    if(nativeCalendarObserver&&!nativeCalendarObserver->CanShutdown())return AURIE_UNAVAILABLE;
    if ((engineThread && GetCurrentThreadId() != engineThread) || insideCallback)
        return AURIE_UNAVAILABLE;
    // Check all nonmutating vetoes before changing either module's ownership.
    if ((nativeGameplay && !nativeGameplay->CanShutdown())
        || (nativeHostDayCapture && !nativeHostDayCapture->CanShutdown())
        || (nativeHostOrigin && !nativeHostOrigin->CanShutdown())
        || (nativeHostRetirement && !nativeHostRetirement->CanShutdown())
        || (nativeHostLoad&&nativeHostLoad->CurrentPhase()!=stonks::hostload::Phase::Idle)
        || (nativeClientRejoin&&nativeClientRejoin->CurrentPhase()!=stonks::clientrejoin::Phase::Idle
            &&nativeClientRejoin->CurrentPhase()!=stonks::clientrejoin::Phase::Failed)
        || (nativeGuestStockTime && !nativeGuestStockTime->CanShutdown())
        || (nativeClientCharacter && !nativeClientCharacter->CanShutdown())
        || (nativeGuestCompanyDelete && !nativeGuestCompanyDelete->CanShutdown())
        || (nativeClientTrades && !nativeClientTrades->CanShutdown())
        || (nativeClientProperties && !nativeClientProperties->CanShutdown())
        || (nativeMultiplayerLoadGuard && !nativeMultiplayerLoadGuard->CanShutdown())
        || (nativeHostCreation && !nativeHostCreation->CanShutdown())
        || (nativeToolbarCommand && !nativeToolbarCommand->CanShutdown())
        || (hostOpening && !hostOpening->CanShutdown())
        || (freshCapture && !freshCapture->CanShutdown())
        || (nativeTopbar && !nativeTopbar->CanShutdown())
        || (nativeTitleMenu && !nativeTitleMenu->CanShutdown())
        || (nativeDimPolicy && !nativeDimPolicy->CanShutdown())
        || (dailyStages && !dailyStages->CanShutdown())
        || (worldClockRate && !worldClockRate->CanShutdown())
        || (optionsClock && !optionsClock->CanShutdown())
        || (actorGuards && !actorGuards->CanShutdown())) return AURIE_UNAVAILABLE;
    if (developmentGatesPatched && !SetDevelopmentGates(false)) return AURIE_UNAVAILABLE;
    if(nativeGameplay&&!nativeGameplay->Shutdown())return AURIE_UNAVAILABLE;
    if(nativeGuestStockTime&&!nativeGuestStockTime->Shutdown())return AURIE_UNAVAILABLE;
    if(nativeClientCharacter&&!nativeClientCharacter->Shutdown())return AURIE_UNAVAILABLE;
    if(nativeMultiplayerLoadGuard&&!nativeMultiplayerLoadGuard->Shutdown())return AURIE_UNAVAILABLE;
    if(nativeHostCreation&&!nativeHostCreation->Shutdown())return AURIE_UNAVAILABLE;
    if(nativeToolbarCommand&&!nativeToolbarCommand->Shutdown())return AURIE_UNAVAILABLE;
    if(hostOpening&&!hostOpening->Shutdown())return AURIE_UNAVAILABLE;
    if (freshCapture && !freshCapture->Shutdown()) return AURIE_UNAVAILABLE;
    if (nativeTopbar && !nativeTopbar->Shutdown()) return AURIE_UNAVAILABLE;
    if (nativeTitleMenu && !nativeTitleMenu->Shutdown()) return AURIE_UNAVAILABLE;
    if (nativeDimPolicy && !nativeDimPolicy->Shutdown()) return AURIE_UNAVAILABLE;
    if (dailyStages && !dailyStages->Shutdown()) return AURIE_UNAVAILABLE;
    if (worldClockRate && !worldClockRate->Shutdown()) return AURIE_UNAVAILABLE;
    if (optionsClock && !optionsClock->Shutdown()) return AURIE_UNAVAILABLE;
    if (actorGuards && !actorGuards->Shutdown()) return AURIE_UNAVAILABLE;
    if (engine && !AurieSuccess(engine->RemoveCallback(module, reinterpret_cast<void*>(OnCode))))
        return AURIE_UNAVAILABLE;
    bridgeInitializationComplete.store(false,std::memory_order_release);
    // Callback removal stops the sole producer before joining the IO worker.
    // The supervisor borrows the session/profile and installs a local handler.
    // Retire it while both references are still alive; started worlds persist.
    nativeWorldSupervisor.reset();
    nativeWorkerEndpoint.reset();nativeWorkerConfiguration.reset();
    nativeContextResources.reset();nativeContextResourcesAttempted=false;
    nativePrivateResources.reset();nativePrivateResourcesAttempted=false;
    nativeSelfDebtProbe.reset();nativeSelfDebtInstallAttempted=false;nativeSelfDebtInstalled=false;
    nativeSelfDebtAttempted=false;nativeSelfDebtDiagnostic.clear();
    nativeActorCellFrame.reset();nativeActorCellFrameAttempted=false;
    nativeDayContextFrame.reset();nativeDayContextFrameAttempted={};nativeDayContextFamilyEnabled=false;
    nativeDayCurrentResources.reset();nativeDayCurrentSnapshot.reset();
    nativeFinancialRowsEnabled=false;nativeFinancialRowsBaselineAttempted=false;nativeFinancialRowsRequest=0;nativeFinancialRowsNextPoll=0;
    nativeFieldContext.reset();nativeFieldContextInstallAttempted=false;nativeFieldContextInstalled=false;nativeFieldContextAttempted=false;
    nativeFieldContextMigrationEnabled=false;
    nativeFieldNamespaceEnabled=false;
    nativeColdRegistryAttempted=false;
    if(nativeHostRetirement)nativeHostRetirement->Shutdown();
    if(nativeHostOrigin)nativeHostOrigin->Shutdown();
    nativeHostRetirement.reset();nativeHostOrigin.reset();
    if(nativeHostDayJournal)nativeHostDayJournal->Shutdown();
    nativeHostDayJournal.reset();nativeHostDayJournalOrigin.reset();
    nativeHostDayJournalQueued=nativeHostDayJournalStored=0;nativeHostDayJournalFailed=false;
    nativeHostDayCapture.reset();nativeHostDayCaptureBound=false;activeHostCaptureStep=nullptr;hostDayCaptureDiagnostic.clear();
    nativeCompanyDayInputs.reset();
    nativeGuestCompanyDelete.reset();
    nativeGameplay.reset();
    nativeGuestStockTime.reset();nativeGuestStockTimeReady=false;nativeGuestStockTimeAttempted=false;
    if(nativeSession)nativeSession->SetNativeWorldHandlers({},{});
    nativeClientProperties.reset();nativeClientTrades.reset();lastGuestWorldSnapshot.reset();
    nativeHostLoad.reset();nativeHostLoadAsyncOwner=nullptr;nativeHostLoadAsyncCursor=nullptr;nativeHostLoadAsyncImmediate=0;nativeHostLoadgameOwner=nullptr;nativeHostLoadgameImmediate=0;
    liveRecovery={};
    nativeClientRejoin.reset();latestAuthenticatedGuestWorld.reset();latestAuthenticatedGuestWorldSource.reset();nativeRejoinAttempt.reset();nativeAfterLoadObserverAttempted=false;nativeAfterLoadObserverReady=false;
    nativeTitleLoadSelection.reset();nativeTitleLoadSequence=0;
    nativeRejoinAsyncOwner=nullptr;nativeRejoinAsyncCursor=nullptr;nativeRejoinAsyncImmediate=0;nativeRejoinLoadgameOwner=nullptr;nativeRejoinLoadgameImmediate=0;
    nativeClientCharacter.reset();nativeClientWorld.reset();multiplayerProfile.reset();nativeWorldBinding.reset();
    nativeCalendarObserver.reset();nativeCalendarInstallAttempted=false;nativeCalendarInstalled=false;nativeCalendarLoggedSequence=0;
    nativeCalendarDiagnostic.clear();
    nativeWorldHandlersReady=false;nativeWorldHandlerFailureReported=false;
    nativeCashGrantClient.reset();nativeClientContinuationGateReady=false;nativeClientContinuationGateAttempted=false;
    nativeMultiplayerLoadGuard.reset();
    quoteProbe.reset();
    nativeHostCreation.reset();
    nativeToolbarCommand.reset();
    hostOpening.reset();
    hostOpeningWorld.reset();
    freshCapture.reset();
    nativeTopbar.reset();
    nativeTitleMenu.reset();
    nativeDimPolicy.reset();
    dailyStages.reset();
    timelineSoak.reset();worldClockRate.reset();
    optionsClock.reset();
    actorGuards.reset();
    if (nativeSession) { nativeSession->Stop(); nativeSession.reset(); }
    if (toolkitErrorHookDisabled && toolkitModule) MmEnableHook(toolkitModule, "YYError");
    return AURIE_SUCCESS;
}
