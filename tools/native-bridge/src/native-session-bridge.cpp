#include "../session-limits.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
#include "native-session-bridge.hpp"
#include "native-world-queue.hpp"
#include "native-day-history.hpp"
#include "host-session-store.hpp"
#include "player-connection-store.hpp"
#include "server-preferences.hpp"
#include "actor-bootstrap-protocol.hpp"
#include "world-owner-control.hpp"
#include "player-friends.hpp"
#include "telephone.hpp"
#include "../transport/worker/session-worker.hpp"
#include "../ledger/receipt-store.hpp"
#include "../actor-initialization/opening-codec.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <deque>
#include <map>
#include <stdexcept>
#include <string_view>

namespace stonks::game {
using namespace YYTK;
using namespace Aurie;
namespace net = stonks::transport;
namespace ledger = stonks::ledger;
namespace {
constexpr std::uint64_t MaxExactRevision = 9007199254740991ULL;
// Best-effort cleanup of this component's owned native string buffer, including
// exceptions. GameMaker/clipboard copies are outside this buffer's ownership.
struct StringWipe {
    std::string& value;
    explicit StringWipe(std::string& text) noexcept : value(text) {}
    ~StringWipe() { if (!value.empty()) SecureZeroMemory(value.data(),value.size()); }
    StringWipe(const StringWipe&) = delete;
    StringWipe& operator=(const StringWipe&) = delete;
};
void AppendHex(std::string& output,const unsigned char* data,std::size_t size) {
    constexpr char digits[] = "0123456789abcdef";
    for (std::size_t i=0;i<size;++i) {
        output += digits[data[i] >> 4]; output += digits[data[i] & 15];
    }
}
std::string Hex(const unsigned char* data, std::size_t size) {
    std::string output; output.reserve(size * 2);
    AppendHex(output,data,size);
    return output;
}
bool Unhex(std::string_view input, unsigned char* output, std::size_t size) {
    if (input.size() != size * 2) return false;
    auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0'
        : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    for (std::size_t i = 0; i < size; ++i) {
        const int high = digit(input[i * 2]), low = digit(input[i * 2 + 1]);
        if (high < 0 || low < 0) return false;
        output[i] = static_cast<unsigned char>((high << 4) | low);
    }
    return true;
}
bool Port(std::string_view text, std::uint16_t& port) {
    unsigned value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || text.size() > 5 || result.ec != std::errc{}
        || result.ptr != text.data() + text.size() || value == 0 || value > 65535) return false;
    port = static_cast<std::uint16_t>(value); return true;
}
std::vector<std::string_view> Fields(const std::string& text) {
    std::vector<std::string_view> fields;
    std::size_t start = 0;
    while (fields.size() < 5) {
        const auto end = text.find('|', start);
        fields.emplace_back(text.data() + start, (end == std::string::npos ? text.size() : end) - start);
        if (end == std::string::npos) return fields;
        start = end + 1;
    }
    return {};
}
// Preflight before exposing network JSON to the game's parser. The game still
// validates full syntax/schema; this bounds nesting/allocation and rejects
// nonfinite numeric tokens before any GameMaker deserialization.
bool SafeWorldJson(std::string_view text) {
    bool quoted = false, escaped = false;
    unsigned depth = 0, containers = 0, strings = 0, tokens = 0;
    std::size_t stringBytes = 0, tokenStart = std::string_view::npos;
    auto whitespace = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    const auto first = text.find_first_not_of(" \t\r\n"), last = text.find_last_not_of(" \t\r\n");
    if (first == std::string_view::npos || text[first] != '{' || text[last] != '}') return false;
    auto finishToken = [&](std::size_t end) {
        if (tokenStart == std::string_view::npos) return true;
        const auto token = text.substr(tokenStart, end - tokenStart);
        tokenStart = std::string_view::npos;
        if (++tokens > 4096 || token.size() > 64) return false;
        if (token == "true" || token == "false" || token == "null") return true;
        double number = 0;
        const auto result = std::from_chars(token.data(), token.data() + token.size(), number);
        return result.ec == std::errc{} && result.ptr == token.data() + token.size() && std::isfinite(number);
    };
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (quoted) {
            if (++stringBytes > 4096 || c < 0x20) return false;
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') quoted = false;
            continue;
        }
        if (c == '"') {
            if (!finishToken(i) || ++strings > 512) return false;
            quoted = true; stringBytes = 0;
        } else if (c == '{' || c == '[') {
            if (!finishToken(i) || ++depth > 8 || ++containers > 128) return false;
        } else if (c == '}' || c == ']') {
            if (!finishToken(i) || depth == 0) return false;
            --depth;
        } else if (c == ':' || c == ',' || whitespace(c)) {
            if (!finishToken(i)) return false;
        } else {
            if (c < 0x20 || c > 0x7f) return false;
            if (tokenStart == std::string_view::npos) tokenStart = i;
        }
    }
    return !quoted && depth == 0 && finishToken(text.size());
}
const char* Note(net::Reason reason) {
    switch (reason) {
    case net::Reason::AuthenticationFailed: return "No free slot or connection rejected. Use Load Game to return.";
    case net::Reason::ProtocolMismatch: return "Incompatible multiplayer protocol.";
    case net::Reason::DuplicateIdentity: return "That player is already connected.";
    case net::Reason::Capacity: return "The session is full.";
    case net::Reason::Timeout: return "The connection timed out.";
    case net::Reason::SocketFailure: return "Could not open address or port.";
    case net::Reason::InvalidConfiguration: return "Check address, port and invite.";
    case net::Reason::ProcessWorkerBusy: return "A connection is already running.";
    case net::Reason::PeerClosed: return "The other player disconnected.";
    case net::Reason::LocalStop: return "Session closed.";
    default: return "The connection could not continue.";
    }
}
}

bool BoundedWorldJson(std::string_view text) {
    return !text.empty() && text.size() <= net::MaxWorldBytes && SafeWorldJson(text);
}

struct NativeSessionBridge::Impl {
    YYTKInterface* engine;
    net::Adapter adapter;
    std::function<void(const std::string&)> log;
    std::function<bool()> actorProbe;
    ActorBootstrapProvider bootstrapProvider;
    NativeActionHandler applicationAction;
    NativeWorldProducer worldProducer;
    NativeWorldConsumer worldConsumer;NativeWorldOrder worldOrder;
    NativeWireWorldDay wireWorldDay=nullptr;
    detail::NativeWorldQueue<net::Event> orderedNativeWorlds;
    dayhistory::Archive publicDays;
    struct HistoryView {std::uint64_t connection=0;dayhistory::Archive archive;};
    std::map<net::Identity,HistoryView> historyViews;
    std::uint64_t pendingPageRequest=0,pendingStockRequest=0;
    net::Identity joinIdentity{};
    std::optional<JoinBootstrap> joinBootstrap;
    struct Interruption { JoinBootstrap owner; std::uint64_t lastAction; bool drained=false; };
    std::optional<Interruption> interrupted;
    std::optional<JoinBootstrap> continuing;
    std::filesystem::path playerConnectionRoot;
    std::function<std::optional<SavedPlayerContext>()> playerConnectionContext;
    std::optional<net::JoinOptions> pendingJoinCredential;
    std::optional<playerconnection::Record> reconnectPin;
    bool connectionRememberAttempted=false;
    std::optional<net::Event> pendingNativeWorld;
    std::uint64_t deliveredNativeWorld=0,publishedNativeWorld=0,hostGameSeconds=0;
    int hostCivilDay=0;
    std::uint64_t replacementBaselineIncarnation=0;
    bool firstNativeWorldReported=false;
    bool profileNamePublished=false;
    ServerPreferences savedServers;
    bool pickingFile = false;
    // Declared before worker so its destructor joins before the lease releases.
    std::optional<hostsession::Record> hostSession;
    std::unique_ptr<hostsession::Lease> hostSessionLease;
    net::SessionWorker worker;
    voice::Telephone phone;
    int phoneStatus=0;
    std::filesystem::path directory;
    std::unique_ptr<ledger::ReceiptStore> receipts;
    net::SessionId receiptSession{};
    std::optional<HostBootstrap> actorRoster;
    std::optional<friends::Roster> friendRoster;
    std::uint64_t friendRequest=0,friendGeneration=0;
    net::SessionId friendSession{};
    bool resumingHost=false;
    std::uint64_t localPendingAction = 0;
    std::uint64_t localPendingGeneration=0;
    std::uint64_t lastSubmittedAction=0,bootstrapPendingAction=0;
    std::uint64_t nativePendingAction=0;
    std::optional<JoinBootstrap> nativePendingSource;
    std::optional<NativeActionResult> nativeActionResult;
    bool bootstrapRefreshRequested=false,bootstrapWaitingForWorld=true,bootstrapClearPending=false;
    net::SessionId localPendingSession{};
    struct PendingReply {
        net::SessionId session{}; net::Identity player{};
        std::uint64_t connection = 0, request = 0; std::string json;
        std::uint64_t requiredChange = 0;
    };
    std::uint64_t requiredChange = 0, savedChanges = 0;
    std::deque<PendingReply> replies;
    std::vector<net::Credential> invites;
    CInstance* global = nullptr;
    std::string role, state = "idle", note, previousStatus;
    bool ready = false, closing = false,worldPublicationAllowed=false;
    bool inviteExportClearPending = false;
    DWORD pumpThread = 0;
    unsigned maximumPlayers=8;
    std::function<bool(unsigned)> localOwnerInvitation;
    bool ownedWorldControl=false;
    bool openMarket=false;
    std::function<std::string(bool)> ownedWorldSave;
    std::optional<AuthenticatedActionContext> lastOwnedSaveRequest;
    std::uint64_t acknowledgedRequest = 0;
    std::uint16_t port = 0;

    RValue Read(const char* name) {
        // These globals are created dynamically by the mod. Resolve them
        // through the runner rather than the SDK's instance-member lookup.
        if (engine->CallBuiltin("variable_global_exists", {RValue(name)}).ToBoolean())
            return engine->CallBuiltin("variable_global_get", {RValue(name)});
        return {};
    }
    void Set(const char* name, const RValue& value) {
        engine->CallBuiltin("variable_global_set", {RValue(name), value});
    }
    void ClearInviteExport() {
        // Called only by Pump/its synchronous command/event handlers. Leave the
        // command mailbox alone: it may contain Stop or a newer Host/Join.
        inviteExportClearPending = true;
        Set("stonks_mp_native_invite",RValue(""));
        inviteExportClearPending = false;
    }
    std::string Take(const char* name, std::size_t maximum) {
        const auto value = Read(name);
        if (value.m_Kind != VALUE_STRING) return {};
        auto text = value.ToString();
        StringWipe wipe(text);
        if (!text.empty()) Set(name, RValue(""));
        if (text.size() > maximum || text.find('\0') != std::string::npos) {
            note = "Local connection data was too large."; return {};
        }
        // Explicit move avoids NRVO: wipe must target the moved-from local,
        // not erase the caller's returned buffer before it is consumed.
        return std::move(text);
    }
    void Failure(net::Reason reason) {
        state = "error"; ready = false; note = Note(reason);
        if(reconnectPin&&(reason==net::Reason::AuthenticationFailed||reason==net::Reason::InvalidSession))
            note=continuing?"Reconnect rejected. Check the original host."
                :"Save rejected. Check host or choose New profile in launcher.";
        interrupted.reset();continuing.reset();
        invites.clear();
        ClearInviteExport();
        ResetBootstrap();
        log(std::string("native_session error=") + net::ReasonName(reason));
    }
    void ResetBootstrap(){
        if(nativePendingAction&&nativePendingSource&&!nativeActionResult)
            nativeActionResult=NativeActionResult{*nativePendingSource,nativePendingAction,NativeActionDelivery::OutcomeUnknown,{}};
        nativePendingAction=0;nativePendingSource.reset();
        // Retire the entire delivery tuple as ownership is reset. A late
        // native receipt must not become an unsolicited legacy UI response.
        localPendingAction=0;localPendingSession={};localPendingGeneration=0;
        friendRequest=friendGeneration=0;friendSession={};friendRoster.reset();
        Set("stonks_mp_friends_reply",RValue(""));Set("stonks_mp_friends_request",RValue(""));
        joinBootstrap.reset();pendingNativeWorld.reset();orderedNativeWorlds.Clear();deliveredNativeWorld=0;publishedNativeWorld=0;hostGameSeconds=0;hostCivilDay=0;
        publicDays.Clear();historyViews.clear();pendingPageRequest=pendingStockRequest=0;
        pendingJoinCredential.reset();reconnectPin.reset();connectionRememberAttempted=false;
        replacementBaselineIncarnation=0;
        firstNativeWorldReported=false;
        lastSubmittedAction=0;bootstrapPendingAction=0;bootstrapRefreshRequested=false;bootstrapWaitingForWorld=true;
        Set("stonks_mp_native_actor_bootstrap",RValue(""));Set("stonks_mp_native_actor_refresh",RValue(0.0));
        Set("stonks_mp_native_action_next_id",RValue(1.0));bootstrapClearPending=false;
    }
    void RequestBootstrap(){
        if(role!="guest"||!ready||closing||localPendingAction||!bootstrapRefreshRequested||lastSubmittedAction>=net::MaxExactRequestId)return;
        const auto status=worker.GetStatus();if(status.peers.size()!=1||!status.peers[0].connectionGeneration)return;
        const auto session=status.sessionId;const auto id=lastSubmittedAction+1;
        const auto result=worker.SubmitGuestAction(session,id,std::string(actorprotocol::BootstrapRequest));
        if(result==net::ActionResult::Queued){localPendingAction=id;localPendingSession=session;localPendingGeneration=status.peers[0].connectionGeneration;bootstrapPendingAction=id;
            lastSubmittedAction=id;bootstrapRefreshRequested=false;}
        else if(result!=net::ActionResult::QueueFull&&result!=net::ActionResult::RateLimited)bootstrapRefreshRequested=false;
    }
    void InitializeReceipts() {
        friendRoster.reset();
        const auto status = worker.GetStatus();
        receipts.reset(); receiptSession = {}; actorRoster.reset(); replies.clear();
        if (role != "host" || !status.ready) return;
        try {
            if(!hostSession||hostSession->session!=status.sessionId||!hostsession::Valid(*hostSession))
                throw std::runtime_error("Host identity unavailable");
            const auto folder = directory / "multiplayer-development";
            std::filesystem::create_directories(folder);
            const auto database=folder/(Hex(status.sessionId.data(),status.sessionId.size())+".sqlite");
            if(resumingHost&&!std::filesystem::is_regular_file(database))
                throw std::runtime_error("Saved receipt database unavailable");
            auto store = std::make_unique<ledger::ReceiptStore>(database);
            if(resumingHost?store->CurrentSession()!=status.sessionId:
                store->BeginSession(status.sessionId)!=ledger::ResultCode::Committed)
                throw std::runtime_error("Action session initialization failed");
            HostBootstrap roster;
            roster.session=status.sessionId; roster.hostIdentity=hostSession->host;
            // The worker still owns the world and signs its checkpoints. Its
            // creator plays through invite zero. Leave legacy worker rows
            // untouched and never count them as additional playable actors.
            if(!ownedWorldControl){
                if(resumingHost?!store->ReadActor(hostSession->host):
                    store->AddActor(hostSession->host,"{\"state\":\"uninitialized\"}")!=ledger::ResultCode::Committed)
                    throw std::runtime_error("Host actor initialization failed");
                roster.approvedActors.push_back(hostSession->host);
            }
            for (const auto& invite : invites) {
                if(resumingHost?!store->ReadActor(invite.identity):
                    store->AddActor(invite.identity,"{\"state\":\"uninitialized\"}")!=ledger::ResultCode::Committed)
                    throw std::runtime_error("Guest actor initialization failed");
                roster.approvedActors.push_back(invite.identity);
            }
            receiptSession = status.sessionId; receipts = std::move(store);
            actorRoster=std::move(roster);
            log(resumingHost?"native_action existing host receipt roster reopened; native world restore pending":
                "native_action durable development receipt store ready; financial actions disabled");
        } catch (...) {
            receipts.reset(); actorRoster.reset(); note = "Action storage is unavailable.";
            ready=false;worldPublicationAllowed=false;worker.Stop();
            log("native_action receipt storage initialization failed");
        }
    }
    void FlushReplies() {
        const auto attempts = std::min<std::size_t>(4,replies.size());
        for (std::size_t i = 0; i < attempts; ++i) {
            auto reply = std::move(replies.front()); replies.pop_front();
            if(reply.requiredChange > savedChanges){
                replies.push_back(std::move(reply));
                continue;
            }
            StringWipe wipe(reply.json);
            const auto result = worker.SendActionReceipt(reply.session,reply.player,reply.connection,reply.request,reply.json);
            if (result == net::ActionResult::QueueFull || result == net::ActionResult::RateLimited) {
                replies.push_back(std::move(reply));
            } else if (result != net::ActionResult::Queued) {
                // A durable receipt survives an unavailable connection. Never
                // reexecute the request to recover a failed response delivery.
                log("native_action receipt not queued id=" + std::to_string(reply.request)
                    + " reason=" + net::ActionResultName(result));
            }
        }
    }
    void HandleAction(net::Event& event) {
        if (role != "host" || !ready || closing || replies.size() >= net::MaxPendingReceipts) return;
        if (event.sessionId != worker.GetStatus().sessionId) return;
        const AuthenticatedActionContext context{event.sessionId,event.peer,event.requestId,event.connectionGeneration};
        if(!actorprotocol::Nonzero(context.player)||!context.requestId||context.requestId>net::MaxExactRequestId||!context.connectionGeneration)return;
        if(!actorprotocol::BoundedObject(event.actionJson)){
            replies.push_back({event.sessionId,event.peer,event.connectionGeneration,event.requestId,
                "{\"ok\":false,\"code\":\"invalid_action_object\"}"});return;
        }
        if(auto request=friends::Parse(event.actionJson)){
            std::string response(friends::Unavailable);
            const auto status=worker.GetStatus();
            if(ownedWorldControl&&receipts&&actorRoster&&status.ready&&status.sessionId==receiptSession
                &&context.session==receiptSession&&actorRoster->session==receiptSession){
                try{
                    if(!friendRoster){
                        friends::Roster roster;
                        roster.Open(*receipts,receiptSession,actorRoster->approvedActors,openMarket);
                        friendRoster=std::move(roster);
                    }
                    friendRoster->SetGameSeconds(hostGameSeconds,hostCivilDay);
                    response=friendRoster->Reply(*receipts,context.session,context.player,
                        context.connectionGeneration,status.peers,*request,GetTickCount64());
                    worker.SetVoiceRoutes(context.session,friendRoster->VoiceRoutes());
                }catch(...){log("player list storage unavailable");}
            }
            replies.push_back({event.sessionId,event.peer,event.connectionGeneration,event.requestId,std::move(response)});
            return;
        }
        // Read-only public history is scoped to the authenticated session.
        // It must never advance the transaction or save revision.
        if(event.actionJson.starts_with(dayhistory::Prefix)){
            // Transport authenticates the peer against the bounded invite
            // roster. A new connection never inherits an old pinned range.
            auto& view=historyViews[event.peer];
            if(view.connection!=event.connectionGeneration){
                view.archive.Clear();view.connection=event.connectionGeneration;
            }
            auto page=publicDays.Reply(event.actionJson,&view.archive);
            replies.push_back({event.sessionId,event.peer,event.connectionGeneration,event.requestId,std::move(*page)});
            return;
        }
        // Only a private world worker reserves invite zero for its creator.
        // The authenticated peer/session come from transport, never JSON.
        // These read-only secret replies bypass durable financial receipts
        // and world broadcasts; reopening a player needs no new credentials.
        if(const auto request=worldcontrol::Decode(event.actionJson)){
            const auto creator=invites.empty()?net::Identity{}:invites.front().identity;
            const bool owner=worldcontrol::Owns(ownedWorldControl,receiptSession,event.sessionId,
                creator,event.peer,event.connectionGeneration,static_cast<unsigned>(invites.size()));
            std::string response;
            if(request->kind==worldcontrol::Kind::Status){
                response="{\"kind\":\"world_owner_status\",\"schema\":1,\"owner\":"+std::to_string(owner?1:0)
                    +",\"invitations\":"+std::to_string(owner?invites.size()-1:0)+"}";
            }else if(owner&&ownedWorldSave&&(request->kind==worldcontrol::Kind::Save||request->kind==worldcontrol::Kind::SaveStatus)){
                const bool duplicate=lastOwnedSaveRequest&&lastOwnedSaveRequest->session==context.session
                    &&lastOwnedSaveRequest->player==context.player&&lastOwnedSaveRequest->connectionGeneration==context.connectionGeneration
                    &&lastOwnedSaveRequest->requestId==context.requestId;
                const bool start=request->kind==worldcontrol::Kind::Save&&!duplicate;
                try{response=ownedWorldSave(start);if(start)lastOwnedSaveRequest=context;}
                catch(...){response="{\"kind\":\"world_owner_error\",\"schema\":1,\"code\":\"save_unavailable\"}";}
                if(!actorprotocol::BoundedObject(response))response="{\"kind\":\"world_owner_error\",\"schema\":1,\"code\":\"save_unavailable\"}";
            }else response="{\"kind\":\"world_owner_error\",\"schema\":1,\"code\":\"not_authorized\"}";
            replies.push_back({event.sessionId,event.peer,event.connectionGeneration,event.requestId,std::move(response)});return;
        }
        // A read-only bootstrap is resolved from the host's current durable
        // player mapping, never from another actor's opening or a wire identity.
        if(actorprotocol::IsBootstrapRequest(event.actionJson)){
            ActorBootstrap snapshot;
            try{if(bootstrapProvider)snapshot=bootstrapProvider(context);}catch(...){log("native_actor bootstrap provider unavailable");}
            auto encoded=actorprotocol::Encode(context,snapshot);
            if(!encoded)encoded=actorprotocol::Encode(context,ActorBootstrap{});
            if(encoded)replies.push_back({event.sessionId,event.peer,event.connectionGeneration,event.requestId,std::move(*encoded)});
            return;
        }
        // Domain mutation handlers own atomic state+receipt/dedup. Never put a
        // second independent generic receipt commit around a financial action.
        if(applicationAction){
            requiredChange=0;
            try{auto receipt=applicationAction(context,event.actionJson);if(receipt){
                if(!actorprotocol::BoundedObject(*receipt))*receipt="{\"ok\":false,\"code\":\"application_outcome_unknown\"}";
                replies.push_back({event.sessionId,event.peer,event.connectionGeneration,event.requestId,std::move(*receipt),requiredChange});return;}}
            catch(...){replies.push_back({event.sessionId,event.peer,event.connectionGeneration,event.requestId,
                "{\"ok\":false,\"code\":\"application_outcome_unknown\"}"});log("native_actor application outcome unavailable");return;}
        }
        std::string response;
        ledger::Result outcome;
        try {
            if (!receipts || event.sessionId != receiptSession) throw std::runtime_error("Action store unavailable");
            ledger::Request request{event.sessionId,event.peer,event.requestId,ledger::Fingerprint(event.actionJson)};
            outcome = receipts->Lookup(request);
            if (outcome.code == ledger::ResultCode::Missing) {
                std::string canonical; canonical.reserve(event.actionJson.size());
                bool quoted = false, escaped = false;
                for (const char c : event.actionJson) {
                    if (quoted || (c != ' ' && c != '\r' && c != '\n' && c != '\t')) canonical += c;
                    if (quoted && escaped) escaped = false;
                    else if (quoted && c == '\\') escaped = true;
                    else if (c == '"') quoted = !quoted;
                }
                // The only enabled action is a nonmutating integration probe.
                // No client-supplied state, quote, handler name or script runs.
                const bool probe = canonical == "{\"kind\":\"probe\"}";
                const bool guarded = probe && actorProbe;
                const bool scopePassed = !guarded || actorProbe();
                response = std::string("{\"ok\":") + (probe && scopePassed ? "true" : "false")
                    + ",\"code\":\"" + (!probe ? "unsupported_action" : scopePassed ? "connection_confirmed" : "scope_verification_failed")
                    + "\",\"request\":" + std::to_string(event.requestId)
                    + (guarded ? std::string(",\"guest_scope\":") + (scopePassed ? "true" : "false") : "") + "}";
                outcome = receipts->Record(request,response);
            }
            if (outcome.receipt) response = outcome.receipt->bytes;
            else response = "{\"ok\":false,\"code\":\"action_not_committed\"}";
            log("native_action outcome id=" + std::to_string(event.requestId)
                + " result=" + ledger::ResultName(outcome.code)
                + " receipt_bytes=" + std::to_string(response.size()));
        } catch (...) {
            response = "{\"ok\":false,\"code\":\"storage_unavailable\"}";
            log("native_action request not executed: receipt storage unavailable");
        }
        replies.push_back({event.sessionId,event.peer,event.connectionGeneration,event.requestId,std::move(response)});
    }
    void PumpTelephone(){
        if(role!="guest"||!ready||closing||!joinBootstrap){phone.Mute();return;}
        // Consume local intent once per input update. No network action
        // accepts this field. The audio worker independently checks focus,
        // the physical button, the authenticated grant and both timeouts.
        const auto intent=Read("stonks_mp_local_phone");
        if(intent.m_Kind!=VALUE_REAL&&intent.m_Kind!=VALUE_INT32&&intent.m_Kind!=VALUE_INT64)return;
        const double value=intent.ToDouble();
        Set("stonks_mp_local_phone",RValue(""));
        int stateBits=0;
        if(value!=0&&std::isfinite(value)&&std::abs(value)<=net::MaxExactRequestId&&value==std::trunc(value))
            stateBits=phone.Update(worker.GuestVoice(),static_cast<voice::Id>(std::abs(value)),value<0);
        else phone.Mute();
        if(stateBits!=phoneStatus){phoneStatus=stateBits;Set("stonks_mp_phone_status",RValue(double(stateBits)));}
    }
    // A roster read must never occupy the single native trade/save mailbox.
    // It shares the authenticated transport's monotonic request counter.
    void SendFriendRequest(){
        if(friendRequest||role!="guest"||!ready||closing||!joinBootstrap||bootstrapRefreshRequested
            ||localPendingAction||lastSubmittedAction>=net::MaxExactRequestId)return;
        auto payload=Take("stonks_mp_friends_request",friends::RequestBytes);
        if(payload.empty())return;
        const auto& source=*joinBootstrap;
        const auto id=lastSubmittedAction+1;
        if(friends::Parse(payload)&&worker.SubmitGuestAction(source.session,id,std::move(payload))==net::ActionResult::Queued){
            friendSession=source.session;friendGeneration=source.connectionGeneration;
            friendRequest=lastSubmittedAction=id;
        }else Set("stonks_mp_friends_reply",RValue(std::string(friends::Unavailable)));
    }
    void DeliverAction(const net::Event& event) {
        if(friendRequest&&event.requestId==friendRequest&&friendSession==event.sessionId
            &&friendGeneration==event.connectionGeneration){
            friendRequest=friendGeneration=0;friendSession={};
            const bool valid=event.type==net::EventType::ActionReceipt
                &&actorprotocol::BoundedObject(event.actionJson,net::MaxActionBytes);
            Set("stonks_mp_friends_reply",RValue(valid?event.actionJson:std::string(friends::Unavailable)));
            return;
        }
        if(!localPendingAction||event.requestId!=localPendingAction||event.sessionId!=localPendingSession
            ||!localPendingGeneration||event.connectionGeneration!=localPendingGeneration){
            log("native_action stale response discarded");return;
        }
        const bool bootstrapReply=event.requestId==bootstrapPendingAction&&event.sessionId==localPendingSession;
        const bool nativeReply=nativePendingSource&&event.requestId==nativePendingAction
            &&event.sessionId==nativePendingSource->session&&event.connectionGeneration==nativePendingSource->connectionGeneration;
        const bool pageReply=nativeReply&&pendingPageRequest==event.requestId;
        if (event.type == net::EventType::ActionReceipt) {
            if (!BoundedWorldJson(event.actionJson)||!actorprotocol::BoundedObject(event.actionJson)) {
                log("native_action invalid receipt rejected");worker.Stop();Failure(net::Reason::MalformedFrame);
                localPendingAction=0;localPendingSession={};return;
            }
            if(!bootstrapReply&&!nativeReply)Set("stonks_mp_native_action_result",RValue("{\"request\":" + std::to_string(event.requestId)
                + ",\"session\":\"" + Hex(event.sessionId.data(),event.sessionId.size())
                + "\",\"result\":" + event.actionJson + "}"));
            if(bootstrapReply){
                if(auto permit=DecodeNativeClientPermit(event.actionJson)){
                    const auto status=worker.GetStatus();
                    // A synchronous native save can hold the game thread until
                    // the worker has queued both a permit refresh and EOF.
                    // Consume an exact repeat without publishing it. Disconnected
                    // still needs the original owner to drain that save, and
                    // only its reason can authorize a new pinned connection.
                    if(role=="guest"&&ready&&!closing&&status.peers.empty()
                        &&joinBootstrap&&*joinBootstrap==JoinBootstrap{event.sessionId,joinIdentity,event.connectionGeneration,*permit}){
                        bootstrapPendingAction=localPendingAction=localPendingGeneration=0;
                        localPendingSession={};
                        log("native_character offline_duplicate_permit_discarded=1");
                        return;
                    }
                    if(role!="guest"||!ready||closing||permit->player!=joinIdentity||event.sessionId!=status.sessionId
                        ||status.peers.size()!=1||!event.connectionGeneration
                        ||status.peers[0].connectionGeneration!=event.connectionGeneration){
                        worker.Stop();Failure(net::Reason::InvalidSession);return;
                    }
                    if(reconnectPin&&!playerconnection::SameAuthority(*reconnectPin,permit->world,status.sessionId,permit->host,permit->player)){
                        worker.Stop();Failure(net::Reason::InvalidSession);return;
                    }
                    const JoinBootstrap candidate{status.sessionId,joinIdentity,event.connectionGeneration,*permit};
                    if(continuing&&candidate!=*continuing){
                        worker.Stop();Failure(net::Reason::InvalidSession);return;
                    }
                    joinBootstrap=candidate;
                    continuing.reset();
                    log("native_character authenticated local creation permit received");
                }else joinBootstrap.reset();
                Set("stonks_mp_native_actor_bootstrap",RValue(event.actionJson));
                bootstrapWaitingForWorld=event.actionJson.starts_with("{\"kind\":\"actor_bootstrap\",\"schema\":1,\"phase\":\"waiting_world\"");
                if(!bootstrapWaitingForWorld)bootstrapRefreshRequested=false;
                bootstrapPendingAction=0;
            }
            if(!pageReply)log("native_action receipt received id=" + std::to_string(event.requestId)
                + " bytes=" + std::to_string(event.actionJson.size()));
        } else if (!nativeReply&&event.messageType == net::MessageType::ActionRequest) {
            Set("stonks_mp_native_action_result",RValue("{\"request\":" + std::to_string(event.requestId)
                + ",\"session\":\"" + Hex(event.sessionId.data(),event.sessionId.size())
                + "\",\"failure\":\"outcome_unknown\"}"));
            log("native_action result unknown id=" + std::to_string(event.requestId));
        } else {
            log("native_action response delivery failed id=" + std::to_string(event.requestId));
        }
        if(nativeReply){
            nativeActionResult=NativeActionResult{*nativePendingSource,event.requestId,
                event.type==net::EventType::ActionReceipt?NativeActionDelivery::Receipt:NativeActionDelivery::OutcomeUnknown,
                event.type==net::EventType::ActionReceipt?event.actionJson:std::string{}};
            nativePendingAction=0;nativePendingSource.reset();
        }
        if (event.requestId == localPendingAction && event.sessionId == localPendingSession) {
            // Stock registration confirms the current incarnation. A successful
            // order changes holdings, never the character or the world rules.
            const bool stockReply=nativeReply&&pendingStockRequest==event.requestId;
            const bool stockSuccess=stockReply&&(
                event.actionJson.starts_with(R"({"ok":true,"kind":"client_local_character",)")
                ||event.actionJson.starts_with(R"({"ok":true,"kind":"custody_status",)")
                ||event.actionJson.starts_with(R"({"ok":true,"kind":"custody_quote",)")
                ||(event.actionJson.starts_with(R"({"kind":"stock_custody_receipt",)")
                    &&event.actionJson.find(R"("custodyCommitted":true,)")!=std::string::npos));
            if(stockReply)pendingStockRequest=0;
            // Keep any independent refresh pending, including across a page error.
            if(event.type==net::EventType::ActionReceipt&&!bootstrapReply&&!pageReply&&!stockSuccess&&role=="guest")bootstrapRefreshRequested=true;
            if(pageReply)pendingPageRequest=0;
            localPendingAction = 0; localPendingSession = {};localPendingGeneration=0;
            if(event.requestId==bootstrapPendingAction)bootstrapPendingAction=0;
        }
    }
    void Command(std::string& command,bool savedPlayer=false) {
        const auto fields = Fields(command);
        if (fields.empty()) { note = "Invalid local connection command."; return; }
        if (fields[0] == "stop" && fields.size() == 1) {
            interrupted.reset();continuing.reset();
            worker.Stop(); invites.clear(); ready = false; closing = true;
            state = "closing"; note = "Closing session...";
            ClearInviteExport();
            Set("stonks_mp_native_world", RValue(""));
            Set("stonks_mp_native_public_world", RValue(""));
            Set("stonks_mp_native_action_payload", RValue(""));
            localPendingAction = 0; localPendingSession = {};
            actorRoster.reset();
            ResetBootstrap();
            return;
        }
        if (!worker.IsStopped()) { note = "Leave the current session first."; return; }
        interrupted.reset();continuing.reset();
        closing = false;
        ClearInviteExport();
        ResetBootstrap();
        std::uint16_t requestedPort = 0;
        net::Reason reason = net::Reason::InvalidConfiguration;
        if (fields[0] == "host" && (fields.size() >= 2 && fields.size() <= 4) && Port(fields[1], requestedPort)) {
            unsigned limit=8;
            if(fields.size()>=3) {
                const auto parsed=std::from_chars(fields[2].data(),fields[2].data()+fields[2].size(),limit);
                if(parsed.ec!=std::errc{}||parsed.ptr!=fields[2].data()+fields[2].size()||limit<2||limit>stonks::PlayerCapacity){Failure(reason);return;}
            }
            net::HostOptions options;
            options.adapter = adapter; options.port = requestedPort;
            // Explicit local fixed-enum setting; legacy local commands remain loopback.
            if(fields.size()==4){const auto scope=net::ParseListenScope(fields[3]);if(!scope){Failure(reason);return;}options.listenScope=*scope;}
            invites.clear();hostSession.reset();hostSessionLease.reset();resumingHost=false;
            bool launched = false;
            struct InviteRollback {
                std::vector<net::Credential>& values; bool& launched;
                ~InviteRollback() { if (!launched) values.clear(); }
            } rollback{invites,launched};
            auto generated=hostsession::Generate(limit,ownedWorldControl);
            if(!generated){Failure(net::Reason::CryptoFailure);return;}
            try{const auto root=directory/"multiplayer-development"/"host-sessions";
                std::filesystem::create_directories(root);
                if(hostsession::Store(root,*generated).code!=hostsession::Code::Stored){note="Private host identity could not be saved.";return;}
                hostSessionLease=hostsession::Lease::Acquire(root,generated->session);
                if(!hostSessionLease){note="Private host identity could not be locked.";return;}
            }catch(...){note="Private host identity could not be saved.";return;}
            hostSession=std::move(generated);invites=hostSession->guests;
            options.savedSession=hostSession->session;
            options.guests = invites;
            for(std::size_t i=ownedWorldControl?1:0;i<invites.size();++i)options.openSlots[i]=true;
            if (worker.StartHost(std::move(options), &reason)) {
                launched = true;
                role = "host"; state = "starting"; ready = false; port = requestedPort;
                maximumPlayers=limit;
                note = "Starting native host...";
                receipts.reset(); receiptSession = {}; actorRoster.reset(); replies.clear();
            } else { invites.clear();hostSession.reset();hostSessionLease.reset(); Failure(reason); }
        } else if (fields[0] == "join" && fields.size() == 4
            && Port(fields[2], requestedPort) && (fields[3].size() == 96 || fields[3] == "new")) {
            net::JoinOptions options;
            options.adapter = adapter; options.hostAddress = std::string(fields[1]); options.port = requestedPort;
            options.worldDay=wireWorldDay;
            options.waitForSavedHost=savedPlayer;
            if(fields[3]=="new"){
                if(savedPlayer){Failure(reason);return;}
                // A profile is bound before the native picker opens. A player
                // who quit at that picker has no Load Game row yet. Reuse the
                // pinned identity on Join rather than claiming another seat.
                const auto bound=playerConnectionContext?playerConnectionContext():std::nullopt;
                if(bound){
                    auto saved=playerconnection::Load(playerConnectionRoot,bound->world,bound->player);
                    if(saved.code!=playerconnection::Code::Loaded||!saved.record||
                       !playerconnection::MatchesJoin(*saved.record,bound->world,bound->player,options.hostAddress,requestedPort)){
                        state="error";role.clear();ready=false;
                        note="Check saved server. For a new game, use New profile.";
                        log("native_player_connection profile_mismatch=1 enrollment_skipped=1");
                        return;
                    }
                    options.credential=saved.record->player;
                    reconnectPin=std::move(saved.record);
                    log("native_player_connection join_retry=1 authority_pin_required=1");
                }else options.newPlayer=true;
            }else if (!Unhex(fields[3].substr(0, 32), options.credential.identity.data(), 16)
                || !Unhex(fields[3].substr(32), options.credential.key.data(), 32)) { Failure(reason); return; }
            joinIdentity=options.credential.identity;
            if(playerConnectionContext)pendingJoinCredential=options;
            if (worker.Join(std::move(options), &reason)) {
                role = "guest"; state = "joining"; ready = false; port = requestedPort;
                note = "Joining native host...";
                localPendingAction = 0; localPendingSession = {};
                Set("stonks_mp_native_action_result",RValue(""));
            } else Failure(reason);
        } else Failure(reason);
    }
    void Event(net::Event& event) {
        if (closing && (event.type == net::EventType::Listening || event.type == net::EventType::Connected
            || event.type == net::EventType::PeerJoined || event.type == net::EventType::WorldSnapshot
            || event.type == net::EventType::Disconnected)) return;
        switch (event.type) {
        case net::EventType::Listening:
            ready = true; state = "hosting"; port = event.port;
            note = "Hosting. Waiting for multiplayer world creation."; InitializeReceipts(); break;
        case net::EventType::Connected:
            if(auto paired=worker.TakePairedCredential()){
                joinIdentity=paired->identity;
                if(pendingJoinCredential){
                    pendingJoinCredential->credential=*paired;
                    pendingJoinCredential->newPlayer=false;
                }
            }
            if(reconnectPin&&event.sessionId!=reconnectPin->session){worker.Stop();Failure(net::Reason::InvalidSession);break;}
            ready = true; state = "connected"; note = "Connected; waiting for host market.";bootstrapRefreshRequested=true;break;
        case net::EventType::WorldSnapshot:
            // A terminal event can precede the coalesced last snapshot. Do
            // not revive a closed session or relabel its clean disconnect.
            if (role != "guest" || !ready) return;
            if (event.revision > MaxExactRevision || !BoundedWorldJson(event.worldJson)
                || event.worldJson.find('\0') != std::string::npos) {
                worker.Stop(); Failure(net::Reason::MalformedFrame); break;
            }
            if(worldConsumer){
                const auto status=worker.GetStatus();
                if(event.sessionId!=status.sessionId||!event.connectionGeneration||status.peers.size()!=1
                    ||status.peers[0].connectionGeneration!=event.connectionGeneration){
                    worker.Stop();Failure(net::Reason::InvalidSession);break;
                }
                if(event.revision<=deliveredNativeWorld)return;
                if(worldOrder){
                    const auto day=worldOrder(event.worldJson);
                    if(!day||!orderedNativeWorlds.Push(event,*day)){worker.Stop();Failure(net::Reason::QueuePressure);break;}
                }else pendingNativeWorld=event;
            }
            // The native schema belongs only to the typed native consumer.
            // Never feed its initial pre-permit packet to the legacy Meow
            // market parser; that UI path would reject it and disconnect.
            if(!worldConsumer)Set("stonks_mp_native_world", RValue(event.worldJson));
            Set("stonks_mp_native_world_revision", RValue(static_cast<double>(event.revision)));
            if(bootstrapWaitingForWorld)bootstrapRefreshRequested=true;
            note = "Connected to the host market.";
            // High-frequency clock snapshots must not perform synchronous file
            // logging every packet. First delivery is enough for diagnostics.
            if(!firstNativeWorldReported){firstNativeWorldReported=true;log("native_session first world received bytes="+std::to_string(event.worldJson.size()));}
            return;
        case net::EventType::PeerJoined: note = "Player connected."; break;
        case net::EventType::Disconnected:
            note = Note(event.reason);
            if(auto it=historyViews.find(event.peer);it!=historyViews.end()&&it->second.connection==event.connectionGeneration)
                historyViews.erase(it);
            if (role == "guest") {
                if(joinBootstrap&&playerConnectionContext&&worldConsumer
                    &&event.connectionGeneration==joinBootstrap->connectionGeneration
                    &&(event.reason==net::Reason::PeerClosed||event.reason==net::Reason::Timeout
                        ||event.reason==net::Reason::SlowPeer||event.reason==net::Reason::SocketFailure))
                    interrupted=Interruption{*joinBootstrap,lastSubmittedAction};
                ready = false; state = "disconnected";
                Set("stonks_mp_native_world", RValue(""));
                ResetBootstrap();
            } break;
        case net::EventType::Rejected: note = Note(event.reason); break;
        case net::EventType::QueueOverflow:
            if(worldOrder&&role=="guest"){worker.Stop();Failure(net::Reason::QueuePressure);break;}
            // Only coalesced/control history overflowed; reliable action and
            // failure events are retained by the worker. Rebuild current state.
            {
                const auto current = worker.GetStatus();
                ready = current.running && current.ready;
                if (ready) state = role == "host" ? "hosting" : "connected";
                else if (!current.running) { state = "disconnected"; Set("stonks_mp_native_world",RValue("")); }
                note = "Connection status refreshed.";
            }
            break;
        case net::EventType::ActionRequest: HandleAction(event); return;
        case net::EventType::ActionReceipt:
        case net::EventType::ActionFailed: DeliverAction(event); return;
        case net::EventType::Error: {
            // A connect attempt can time out before the original reconnect
            // deadline. Keep only the existing owner and request sequence.
            // Authentication and protocol errors must remain terminal.
            std::optional<Interruption> retry;
            if(continuing&&reconnectPin&&!closing&&role=="guest"&&state=="joining"&&!ready&&!joinBootstrap
                &&(event.reason==net::Reason::SocketFailure||event.reason==net::Reason::Timeout))
                retry=Interruption{*continuing,lastSubmittedAction};
            Failure(event.reason);
            interrupted=retry;
            break;
        }
        case net::EventType::Stopped:
            if(interrupted)interrupted->drained=true;
            ready = false; role.clear(); invites.clear(); closing = false;
            hostSession.reset();hostSessionLease.reset();resumingHost=false;
            receipts.reset(); receiptSession = {}; actorRoster.reset(); replies.clear(); localPendingAction = 0; localPendingSession = {};
            if (state != "error" && state != "disconnected") { state = "idle"; note = "Session closed."; }
            ClearInviteExport();
            ResetBootstrap();
            break;
        }
        log(std::string("native_session event=") + net::EventName(event.type)
            + " reason=" + net::ReasonName(event.reason) + " connection=" + std::to_string(event.connectionGeneration));
    }
    void RememberPlayer() noexcept {try{
        if(connectionRememberAttempted||!playerConnectionContext||!pendingJoinCredential||!joinBootstrap||!ready||closing)return;
        const auto bound=playerConnectionContext();const auto& source=*joinBootstrap;
        if(!bound||bound->world!=source.permit.world||bound->player!=source.player)return;
        connectionRememberAttempted=true;
        playerconnection::Record record;record.world=bound->world;record.player=pendingJoinCredential->credential;
        record.session=source.session;record.host=source.permit.host;record.address=pendingJoinCredential->hostAddress;record.port=pendingJoinCredential->port;
        std::error_code error;std::filesystem::create_directory(playerConnectionRoot,error);
        const auto stored=error?playerconnection::Result{}:playerconnection::Store(playerConnectionRoot,record);
        pendingJoinCredential.reset();
        const bool ok=stored.code==playerconnection::Code::Stored||stored.code==playerconnection::Code::Duplicate;
        log(std::string("native_player_connection remembered=")+(ok?"1":"0")+" authenticated_profile_binding=1");
        if(!ok)note="Connected; private reconnect identity could not be saved.";
    }catch(...){connectionRememberAttempted=true;pendingJoinCredential.reset();try{log("native_player_connection remembered=0 local_storage_unavailable=1");}catch(...) {}}}
    void Pump() {
        // The bridge establishes this at its first trusted engine callback;
        // transport workers and trusted Stop never call GameMaker routines.
        const auto currentThread=GetCurrentThreadId();
        if (pickingFile) return;
        if (!pumpThread) pumpThread=currentThread;
        if (currentThread!=pumpThread) return;
        if (!AurieSuccess(engine->GetGlobalInstance(&global)) || !global) return;
        if(bootstrapClearPending)ResetBootstrap();
        if (inviteExportClearPending) {
            if (closing) invites.clear();
            ClearInviteExport();
        }
        if(!profileNamePublished){
            // The launcher passes only the selected display label to this process.
            // Never derive a public name from the Windows account or save path.
            wchar_t label[65]{};
            const DWORD size=GetEnvironmentVariableW(L"MULTISTONKS_PROFILE_NAME",label,65);
            if(size>0&&size<65){
                char utf8[257]{};
                if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,label,static_cast<int>(size),utf8,256,nullptr,nullptr)>0)
                    Set("stonks_mp_profile_name",RValue(utf8));
            }
            profileNamePublished=true;
            if (!playerConnectionRoot.empty()) {
                const auto profile = playerConnectionRoot.parent_path();
                Set("stonks_mp_servers", RValue(savedServers.Load(profile).c_str()));
                Set("stonks_mp_preferences_write", RValue(""));
            }
        }
        if (!playerConnectionRoot.empty() && !ready) {
            auto data = Take("stonks_mp_preferences_write", ServerPreferences::Limit);
            if (!data.empty()) {
                int result = -1;
                try {
                    if (data.front() == '[') {
                        if (savedServers.Save(data)) {
                            Set("stonks_mp_servers", RValue(data.c_str()));
                            result = 1;
                        }
                    } else if (data == "import" || data.front() == '{') {
                        const bool exporting = data.front() == '{';
                        pickingFile = true;
                        result = ServerPreferences::Share(exporting, data);
                        if (!exporting && result == 1) Set("stonks_mp_imported_server", RValue(data.c_str()));
                    }
                } catch (...) { result = -1; }
                pickingFile = false;
                Set("stonks_mp_preferences_result", RValue(static_cast<double>(result)));
            }
        }
        Set("stonks_mp_native_available", RValue(1.0));
        Set("stonks_mp_native_api_version", RValue(3.0));
        auto command = Take("stonks_mp_native_command", 512);
        StringWipe wipeCommand(command);
        if (!command.empty()) {
            const auto request = Read("stonks_mp_native_request_id");
            if (request.IsNumberConvertible()) {
                const double value = request.ToDouble();
                if (value >= 1 && value <= static_cast<double>(MaxExactRevision) && std::floor(value) == value)
                    acknowledgedRequest = static_cast<std::uint64_t>(value);
            }
            previousStatus.clear();
            Command(command);
        }
        FlushReplies();
        // Bound disk-backed action work and preserve reply queue capacity.
        const auto pollBudget = std::min<std::size_t>(16,net::MaxPendingReceipts-replies.size());
        if (pollBudget) for (auto& event : worker.Poll(pollBudget)) Event(event);
        FlushReplies();
        const auto refresh=Read("stonks_mp_native_actor_refresh");
        if((refresh.m_Kind==VALUE_REAL&&refresh.m_Real==1)||(refresh.m_Kind==VALUE_INT32&&refresh.m_i32==1)){
            Set("stonks_mp_native_actor_refresh",RValue(0.0));bootstrapRefreshRequested=true;
        }
        RequestBootstrap();
        RememberPlayer();
        PumpTelephone();
        const auto* pendingWorld=worldOrder?orderedNativeWorlds.Front():(pendingNativeWorld?&*pendingNativeWorld:nullptr);
        if(worldConsumer&&joinBootstrap&&pendingWorld&&pendingWorld->revision>deliveredNativeWorld){
            const auto status=worker.GetStatus();const auto& source=*joinBootstrap;const auto& event=*pendingWorld;
            if(ready&&!closing&&source.session==status.sessionId&&event.sessionId==source.session
                &&event.connectionGeneration==source.connectionGeneration&&status.peers.size()==1
                &&status.peers[0].connectionGeneration==source.connectionGeneration){
                bool accepted=false;try{accepted=worldConsumer(source,event.worldJson);}catch(...){log("native_world application unavailable");}
                if(accepted){deliveredNativeWorld=event.revision;if(worldOrder)orderedNativeWorlds.AcceptFront();else pendingNativeWorld.reset();}
            }
        }
        auto action = Take("stonks_mp_native_action_payload",net::MaxActionBytes);
        if (!action.empty()) {
            const auto id = Read("stonks_mp_native_action_id");
            std::uint64_t requestId = 0;
            if (id.IsNumberConvertible()) {
                const auto number = id.ToDouble();
                if (number >= 1 && number <= static_cast<double>(net::MaxExactRequestId) && std::floor(number) == number)
                    requestId = static_cast<std::uint64_t>(number);
            }
            auto result = net::ActionResult::QueueFull;
            net::SessionId requestedSession{};
            const auto session = Read("stonks_mp_native_action_session");
            const bool sessionValid = session.m_Kind == VALUE_STRING
                && Unhex(session.ToString(),requestedSession.data(),requestedSession.size());
            if (!sessionValid) result = net::ActionResult::InvalidSession;
            const auto submissionStatus=worker.GetStatus();
            if(sessionValid&&!localPendingAction)result = worker.SubmitGuestAction(requestedSession,requestId,std::move(action));
            if (result == net::ActionResult::Queued) {
                localPendingAction = requestId; localPendingSession = requestedSession;
                localPendingGeneration=submissionStatus.peers.size()==1?submissionStatus.peers[0].connectionGeneration:0;
                lastSubmittedAction=requestId;
            }
            else Set("stonks_mp_native_action_result",RValue("{\"request\":" + std::to_string(requestId)
                + ",\"session\":\"" + (sessionValid ? Hex(requestedSession.data(),requestedSession.size()) : "")
                + "\",\"failure\":\"not_submitted\"}"));
        }
        SendFriendRequest();
        Set("stonks_mp_native_action_next_id",RValue(lastSubmittedAction<net::MaxExactRequestId?static_cast<double>(lastSubmittedAction+1):0.0));
        Set("stonks_mp_native_action_pending",RValue(localPendingAction?1.0:0.0));
        auto world = Take("stonks_mp_native_public_world", net::MaxWorldBytes);
        if(worldProducer&&worldPublicationAllowed&&ready&&role=="host"&&!closing){
            try{if(auto native=worldProducer();native&&native->revision>publishedNativeWorld&&native->revision<=MaxExactRevision
                    &&BoundedWorldJson(native->json)){
                const auto day=worldOrder?worldOrder(native->json):std::nullopt;
                if(day&&*day<=dayhistory::MaxDay)
                    publicDays.Observe(static_cast<unsigned>(*day),native->json);
                const auto result=worker.PublishWorld(native->revision,std::move(native->json),day);
                if(result==net::PublishResult::Queued){
                    publishedNativeWorld=native->revision;hostGameSeconds=native->gameSeconds;hostCivilDay=native->civilDay;
                }
                else if(result!=net::PublishResult::StaleRevision)note="Could not publish host world.";
            }}catch(...){log("native_world publication unavailable");}
        }
        if (!worldProducer&&!world.empty()) {
            const auto revision = Read("stonks_mp_native_public_revision");
            if (worldPublicationAllowed && ready && role == "host" && revision.IsNumberConvertible()) {
                const double number = revision.ToDouble();
                if (number >= 1 && number <= static_cast<double>(MaxExactRevision) && std::floor(number) == number
                    && BoundedWorldJson(world)) {
                    const auto result = worker.PublishWorld(static_cast<std::uint64_t>(number), std::move(world));
                    if (result != net::PublishResult::Queued && result != net::PublishResult::StaleRevision)
                        note = "Could not publish host market.";
                    // With application handlers the domain owns economic world
                    // revisions. This public frame counter is marketRevision;
                    // it must never overwrite a trade/selection ledger revision.
                    if (receipts && result == net::PublishResult::Queued&&!bootstrapProvider&&!applicationAction) {
                        try {
                            const auto previous = receipts->WorldRevision();
                            if (static_cast<std::uint64_t>(number) > previous
                                && receipts->AdvanceWorld(previous,static_cast<std::uint64_t>(number)) != ledger::ResultCode::Committed)
                                log("native_action world marker update unavailable");
                        } catch (...) { log("native_action world marker update unavailable"); }
                    }
                }
            }
        }
        const auto status = worker.GetStatus();
        const auto count = status.running ? status.peers.size() + (ownedWorldControl?0:1) : 0;
        // Every string here is a fixed internal label, never packet data or a credential.
        const std::string serialized = "{\"request\":" + std::to_string(acknowledgedRequest)
            + ",\"api\":3,\"protocol\":" + std::to_string(net::ProtocolVersion)
            + ",\"session\":\"" + Hex(status.sessionId.data(),status.sessionId.size()) + "\""
            + ",\"state\":\"" + state + "\",\"role\":\"" + role
            + "\",\"ready\":" + (ready ? "true" : "false") + ",\"running\":"
            + (status.running ? "true" : "false") + ",\"size\":" + std::to_string(count)
            + ",\"port\":" + std::to_string(port) + ",\"maxPlayers\":"+std::to_string(maximumPlayers)
            + ",\"note\":\"" + note + "\"}";
        if (serialized != previousStatus) {
            previousStatus = serialized;
            Set("stonks_mp_native_status", RValue(serialized));
        }
    }
};
NativeSessionBridge::NativeSessionBridge(YYTKInterface* engine, std::uint8_t adapter, const std::filesystem::path& directory,
    std::function<void(const std::string&)> logger, std::function<bool()> actorProbe)
    : impl_(std::make_unique<Impl>()) {
    impl_->engine = engine; impl_->adapter = static_cast<net::Adapter>(adapter); impl_->directory = directory; impl_->log = std::move(logger);
    impl_->actorProbe = std::move(actorProbe);
}
NativeSessionBridge::~NativeSessionBridge() = default;
void NativeSessionBridge::Pump() { impl_->Pump(); }
bool NativeSessionBridge::Hosting() const { return impl_->role == "host" && impl_->ready; }
bool NativeSessionBridge::StartFreshHost(std::uint16_t port,unsigned limit,bool allInterfaces){
    auto& s=*impl_;
    if(!s.pumpThread||GetCurrentThreadId()!=s.pumpThread||!port||limit<2||limit>stonks::PlayerCapacity
        ||!s.worker.IsStopped()||s.ready||s.closing||s.localPendingAction||s.nativePendingAction||s.nativeActionResult)return false;
    auto command=std::string("host|")+std::to_string(port)+"|"+std::to_string(limit)+(allInterfaces?"|all":"|loopback");
    s.previousStatus.clear();s.Command(command);
    return s.role=="host"&&s.state=="starting"&&!s.worker.IsStopped();
}
std::optional<LocalHostInvitation> NativeSessionBridge::ReadLocalHostInvitation(unsigned index)const{auto& s=*impl_;
    if(!s.pumpThread||GetCurrentThreadId()!=s.pumpThread||!GetHostBootstrap()||s.closing||!s.hostSession
        ||index>=s.invites.size()||s.hostSession->session!=s.receiptSession)return {};
    const auto& c=s.invites[index];return LocalHostInvitation{s.receiptSession,c.identity,c.key,s.port,static_cast<unsigned>(s.invites.size())};
}
bool NativeSessionBridge::JoinOwnedLoopback(const LocalHostInvitation& invitation){auto& s=*impl_;
    const auto nonzero=[](const auto& k){return std::any_of(k.begin(),k.end(),[](auto b){return b!=0;});};
    if(!s.pumpThread||GetCurrentThreadId()!=s.pumpThread||!s.worker.IsStopped()||s.ready||s.closing
        ||!invitation.port||!nonzero(invitation.session)||!nonzero(invitation.identity)||!nonzero(invitation.secret)
        ||!invitation.count||invitation.count>net::MaxPlayerConnections)return false;
    auto command=std::string("join|127.0.0.1|")+std::to_string(invitation.port)+"|";StringWipe wipe(command);
    AppendHex(command,invitation.identity.data(),invitation.identity.size());AppendHex(command,invitation.secret.data(),invitation.secret.size());
    s.previousStatus.clear();s.Command(command);s.maximumPlayers=invitation.count;
    return s.role=="guest"&&s.state=="joining"&&!s.worker.IsStopped();
}
bool NativeSessionBridge::SetLocalOwnerInvitationHandler(std::function<bool(unsigned)> handler){auto& s=*impl_;
    if(s.pumpThread&&GetCurrentThreadId()!=s.pumpThread)return false;s.localOwnerInvitation=std::move(handler);return true;
}
bool NativeSessionBridge::IsWorldWorker() const noexcept{return impl_->ownedWorldControl;}
void NativeSessionBridge::RequireStockCheckpoint(std::uint64_t change) noexcept{
    if(impl_->ownedWorldControl)impl_->requiredChange=change;
}
void NativeSessionBridge::WorldCheckpointCommitted(std::uint64_t through) noexcept{
    if(impl_->ownedWorldControl)impl_->savedChanges=through;
}
bool NativeSessionBridge::EnableOwnedWorldControl(bool openMarket){auto& s=*impl_;
    if(s.pumpThread||s.ownedWorldControl)return false;
    s.ownedWorldControl=true;s.openMarket=openMarket;return true;
}
bool NativeSessionBridge::SnapshotHostIdentity(const std::filesystem::path& root)const{
    auto& s=*impl_;if(!s.pumpThread||GetCurrentThreadId()!=s.pumpThread||!s.ownedWorldControl||!GetHostBootstrap()||!s.hostSession||s.closing)return false;
    return hostsession::Store(root,*s.hostSession).code==hostsession::Code::Stored;
}
bool NativeSessionBridge::SetOwnedWorldSaveHandler(std::function<std::string(bool)> handler){auto& s=*impl_;
    if(!s.ownedWorldControl||s.pumpThread||!handler||s.ownedWorldSave)return false;
    s.ownedWorldSave=std::move(handler);return true;
}
bool NativeSessionBridge::ConfigurePlayerReconnect(const std::filesystem::path& root,std::function<std::optional<SavedPlayerContext>()> context){
    auto& s=*impl_;if(s.pumpThread||s.playerConnectionContext||!context||!root.is_absolute()||root.lexically_normal()!=root)return false;
    s.playerConnectionRoot=root;s.playerConnectionContext=std::move(context);return true;
}
bool NativeSessionBridge::IsSavedWorldOwner(const SavedPlayerContext& expected)const noexcept{
    try{
        const auto& s=*impl_;
        if(!s.playerConnectionContext||s.playerConnectionRoot.empty())return false;
        const auto saved=playerconnection::Load(s.playerConnectionRoot,expected.world,expected.player);
        if(saved.code!=playerconnection::Code::Loaded||!saved.record)return false;
        // The worker reserves its first player credential for the owner. Even
        // a guest joining on loopback must not receive a crown.
        const auto& connection=*saved.record;
        const auto identity=hostsession::Load(s.directory/"multiplayer-development"/"host-sessions",connection.session);
        if(identity.code!=hostsession::Code::Loaded||!identity.record||identity.record->guests.empty())return false;
        const auto& owner=identity.record->guests.front();
        return identity.record->host==connection.host&&identity.record->session==connection.session
            &&owner.identity==expected.player&&owner.key==connection.player.key;
    }catch(...){return false;}
}
SavedPlayerJoin NativeSessionBridge::ResumeSavedPlayer(const SavedPlayerContext& expected)noexcept{try{auto& s=*impl_;
    if(!s.pumpThread||GetCurrentThreadId()!=s.pumpThread||!s.playerConnectionContext||!s.worker.IsStopped()||s.ready||s.closing)return SavedPlayerJoin::Unavailable;
    const auto bound=s.playerConnectionContext();if(!bound||bound->world!=expected.world||bound->player!=expected.player)return SavedPlayerJoin::Rejected;
    if(!std::filesystem::exists(s.playerConnectionRoot))return SavedPlayerJoin::Unavailable;
    auto saved=playerconnection::Load(s.playerConnectionRoot,expected.world,expected.player);
    if(saved.code==playerconnection::Code::Missing)return SavedPlayerJoin::Unavailable;
    if(saved.code!=playerconnection::Code::Loaded||!saved.record)return SavedPlayerJoin::Rejected;
    auto command=std::string("join|")+saved.record->address+"|"+std::to_string(saved.record->port)+"|";StringWipe wipe(command);
    AppendHex(command,saved.record->player.identity.data(),saved.record->player.identity.size());
    AppendHex(command,saved.record->player.key.data(),saved.record->player.key.size());
    s.previousStatus.clear();s.Command(command,true);
    if(s.role!="guest"||s.state!="joining"||s.worker.IsStopped())return SavedPlayerJoin::Rejected;
    s.reconnectPin=std::move(saved.record);
    s.log("native_player_connection saved_join_started=1 authority_pin_required=1");
    return SavedPlayerJoin::Started;
}catch(...){return SavedPlayerJoin::Rejected;}}
bool NativeSessionBridge::GuestLinkInterrupted()const{
    const auto& s=*impl_;
    return s.interrupted.has_value()||(s.joinBootstrap&&!s.closing&&!GetJoinBootstrap());
}
SavedPlayerJoin NativeSessionBridge::ResumeInterruptedPlayer(const JoinBootstrap& expected)noexcept{try{
    auto& s=*impl_;
    if(!s.pumpThread||GetCurrentThreadId()!=s.pumpThread||s.closing)return SavedPlayerJoin::Rejected;
    if(!s.interrupted)return s.joinBootstrap?SavedPlayerJoin::Unavailable:SavedPlayerJoin::Rejected;
    if(!s.interrupted->drained)return SavedPlayerJoin::Unavailable;
    if(s.interrupted->owner!=expected||s.nativeActionResult||s.nativePendingAction||s.localPendingAction)
        return SavedPlayerJoin::Rejected;
    // A new worker owns a fresh TLS channel and fresh queues. Keep the
    // application request counter monotonic across that boundary.
    const auto last=s.interrupted->lastAction;
    if(ResumeSavedPlayer({expected.permit.world,expected.player})!=SavedPlayerJoin::Started)
        return SavedPlayerJoin::Rejected;
    s.lastSubmittedAction=last;
    s.continuing=expected;
    return SavedPlayerJoin::Started;
}catch(...){return SavedPlayerJoin::Rejected;}}
bool NativeSessionBridge::StartSavedHost(const SessionApplicationKey& session,std::uint16_t port,bool allInterfaces){
    auto& s=*impl_;
    if(!s.pumpThread||GetCurrentThreadId()!=s.pumpThread||!port||!s.worker.IsStopped()
        ||s.ready||s.closing||s.localPendingAction||s.nativePendingAction||s.nativeActionResult)return false;
    const auto saved=hostsession::Load(s.directory/"multiplayer-development"/"host-sessions",session);
    if(saved.code!=hostsession::Code::Loaded||!saved.record
        ||(!s.ownedWorldControl&&saved.record->guests.size()>=net::MaxPlayerConnections))return false;
    auto lease=hostsession::Lease::Acquire(s.directory/"multiplayer-development"/"host-sessions",session);
    if(!lease)return false;
    // No bootstrap or snapshot from the previous connection survives restart.
    s.ResetBootstrap();s.ClearInviteExport();s.worldPublicationAllowed=false;
    net::HostOptions options;options.adapter=s.adapter;options.port=port;
    options.listenScope=allInterfaces?net::ListenScope::AllInterfaces:net::ListenScope::Loopback;
    options.savedSession=saved.record->session;options.guests=saved.record->guests;
    try{
        const auto database=s.directory/"multiplayer-development"/(Hex(session.data(),session.size())+".sqlite");
        if(!std::filesystem::is_regular_file(database))return false;
        ledger::ReceiptStore store(database);
        if(store.CurrentSession()!=session)return false;
        // Slot zero is always the local creator on a dedicated world worker.
        for(std::size_t i=s.ownedWorldControl?1:0;i<options.guests.size();++i){
            auto& guest=options.guests[i];
            auto slot=store.RestoreGuestSlot(guest.identity);
            options.openSlots[i]=slot.available;
            if(slot.salt){
                auto master=guest;
                if(BCryptHash(BCRYPT_HMAC_SHA256_ALG_HANDLE,master.key.data(),32,slot.salt->data(),16,guest.key.data(),32)<0)return false;
            }
        }
    }catch(...){return false;}
    s.hostSession=saved.record;s.hostSessionLease=std::move(lease);s.invites=saved.record->guests;s.resumingHost=true;
    net::Reason reason;
    if(!s.worker.StartHost(std::move(options),&reason)){
        s.invites.clear();s.hostSession.reset();s.hostSessionLease.reset();s.resumingHost=false;return false;
    }
    s.role="host";s.state="starting";s.ready=false;s.port=port;
    s.maximumPlayers=static_cast<unsigned>(s.invites.size())+(s.ownedWorldControl?0:1);
    s.note="Restoring saved host session; native world pending.";
    s.receipts.reset();s.receiptSession={};s.actorRoster.reset();s.replies.clear();return true;
}
void NativeSessionBridge::AllowWorldPublication(bool allowed) { impl_->worldPublicationAllowed=allowed; }
std::optional<HostBootstrap> NativeSessionBridge::GetHostBootstrap() const {
    if (!Hosting() || impl_->closing || !impl_->receipts || !impl_->actorRoster
        || impl_->actorRoster->session != impl_->worker.GetStatus().sessionId) return std::nullopt;
    return impl_->actorRoster;
}
std::optional<JoinBootstrap> NativeSessionBridge::GetJoinBootstrap()const{
    if(!impl_->pumpThread||GetCurrentThreadId()!=impl_->pumpThread||impl_->role!="guest"||!impl_->ready||impl_->closing||!impl_->joinBootstrap)return std::nullopt;
    const auto status=impl_->worker.GetStatus();const auto& value=*impl_->joinBootstrap;
    if(!status.running||!status.ready||status.sessionId!=value.session||status.peers.size()!=1
        ||status.peers[0].connectionGeneration!=value.connectionGeneration||value.player!=impl_->joinIdentity)return std::nullopt;
    return value;
}
bool NativeSessionBridge::BeginReplacementWorldBaseline(const JoinBootstrap& source,std::uint64_t retired)noexcept{try{
    const auto current=GetJoinBootstrap();auto& s=*impl_;
    if(!current||!retired||retired>=net::MaxExactRequestId||!s.worldOrder||!s.worldConsumer||s.orderedNativeWorlds.Faulted()
        ||current->session!=source.session||current->player!=source.player||current->connectionGeneration!=source.connectionGeneration
        ||current->permit!=source.permit||source.permit.incarnation!=retired+1)return false;
    if(s.replacementBaselineIncarnation==source.permit.incarnation)return true;
    if(s.replacementBaselineIncarnation>source.permit.incarnation||!s.orderedNativeWorlds.BeginFreshCharacterBaseline())return false;
    s.replacementBaselineIncarnation=source.permit.incarnation;return true;
}catch(...){return false;}}
bool NativeSessionBridge::SetNativeWorldHandlers(NativeWorldProducer producer,NativeWorldConsumer consumer,NativeWorldOrder order,NativeWireWorldDay wireDay){
    if(impl_->pumpThread&&GetCurrentThreadId()!=impl_->pumpThread)return false;
    impl_->worldProducer=std::move(producer);impl_->worldConsumer=std::move(consumer);impl_->worldOrder=std::move(order);impl_->wireWorldDay=wireDay;return true;
}
dayhistory::Archive& NativeSessionBridge::HostDays(){return impl_->publicDays;}
std::optional<std::uint64_t> NativeSessionBridge::SubmitNativeAction(std::string_view action){
    const auto source=GetJoinBootstrap();
    if(!source||impl_->localPendingAction||impl_->nativePendingAction||impl_->nativeActionResult
        ||impl_->lastSubmittedAction>=net::MaxExactRequestId||!actorprotocol::BoundedObject(action))return std::nullopt;
    const auto id=impl_->lastSubmittedAction+1;
    if(impl_->worker.SubmitGuestAction(source->session,id,std::string(action))!=net::ActionResult::Queued)return std::nullopt;
    impl_->localPendingAction=id;impl_->localPendingSession=source->session;impl_->lastSubmittedAction=id;
    impl_->localPendingGeneration=source->connectionGeneration;
    const bool page=action.starts_with(dayhistory::Prefix)
        ||action.starts_with(R"({"kind":"stock_swap",)")
        ||action.starts_with(R"({"kind":"property_catalog",)")
        ||action.starts_with(R"({"kind":"facility_catalog",)");
    impl_->pendingPageRequest=page?id:0;
    const bool stock=action.starts_with(R"({"kind":"client_local_character",)")
        ||action.starts_with(R"({"kind":"custody_status",)")
        ||action.starts_with(R"({"kind":"custody_quote",)")
        ||action.starts_with(R"({"kind":"custody_execute",)")
        ||action.starts_with(R"({"kind":"custody_recover",)");
    impl_->pendingStockRequest=stock?id:0;
    impl_->nativePendingAction=id;impl_->nativePendingSource=*source;return id;
}
std::optional<NativeActionResult> NativeSessionBridge::TakeNativeActionResult(){
    if(!impl_->pumpThread||GetCurrentThreadId()!=impl_->pumpThread||!impl_->nativeActionResult)return std::nullopt;
    auto result=std::move(impl_->nativeActionResult);impl_->nativeActionResult.reset();return result;
}
std::optional<NativeActionResult> NativeSessionBridge::TakeNativeActionResultFor(std::uint64_t expectedRequestId){
    if(!impl_->pumpThread||GetCurrentThreadId()!=impl_->pumpThread||!expectedRequestId
        ||!impl_->nativeActionResult||impl_->nativeActionResult->requestId!=expectedRequestId)return std::nullopt;
    return TakeNativeActionResult();
}
bool NativeSessionBridge::InitializeFreshActors(std::span<const initialization::ActorRecord> records) {
    const auto approved=GetHostBootstrap();
    if (!approved || records.empty() || records.size()!=approved->approvedActors.size()) return false;
    std::vector<ledger::OpeningActor> opening;
    opening.reserve(records.size());
    for (const auto& record:records) {
        if (record.session!=approved->session || record.seedId!=records[0].seedId
            || record.creationNonce!=records[0].creationNonce || record.capturedHostTick!=records[0].capturedHostTick
            || !(record.opening==records[0].opening) || !record.approved || !record.initialized
            || record.spendable || record.revision!=0
            || std::find(approved->approvedActors.begin(),approved->approvedActors.end(),record.identity)==approved->approvedActors.end()
            || std::any_of(opening.begin(),opening.end(),[&](const auto& previous){return previous.player==record.identity;})) return false;
        const auto encoded=initialization::EncodeOpening(record);
        if (!encoded) return false;
        opening.push_back({record.identity,*encoded});
    }
    const auto result=impl_->receipts->InitializeSeed(approved->session,records[0].seedId,opening);
    impl_->log(std::string("native_fresh_seed outcome=")+ledger::ResultName(result)
        +" actors="+std::to_string(opening.size())+" spendable=0");
    return result==ledger::ResultCode::Committed || result==ledger::ResultCode::Duplicate;
}
bool NativeSessionBridge::SetApplicationHandlers(ActorBootstrapProvider provider,NativeActionHandler handler){
    if(impl_->pumpThread&&GetCurrentThreadId()!=impl_->pumpThread)return false;
    impl_->bootstrapProvider=std::move(provider);impl_->applicationAction=std::move(handler);return true;
}
ledger::ReceiptStore* NativeSessionBridge::HostReceiptStore() const {
    if(!impl_->pumpThread||GetCurrentThreadId()!=impl_->pumpThread||impl_->closing||!Hosting()||!impl_->receipts)return nullptr;
    const auto current=impl_->worker.GetStatus();
    if(!current.running||!current.ready||current.role!=net::Role::Host||current.sessionId!=impl_->receiptSession)return nullptr;
    return impl_->receipts.get();
}
void NativeSessionBridge::Stop() {
    // No engine/GML calls here. The next trusted Pump clears only the exported
    // invite, never a queued Stop or replacement Host/Join command.
    impl_->inviteExportClearPending = true;
    impl_->bootstrapClearPending=true;
    impl_->closing = true; impl_->ready = false; impl_->actorRoster.reset(); impl_->worker.Stop();
}
}
