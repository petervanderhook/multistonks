#include <YYToolkit/YYTK_Shared.hpp>
#include "native-session-bridge.hpp"
#include "../transport/worker/session-worker.hpp"
#include "../ledger/receipt-store.hpp"
#include "../actor-initialization/opening-codec.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <deque>
#include <stdexcept>
#include <string_view>

namespace stonks::game {
using namespace YYTK;
using namespace Aurie;
namespace net = stonks::transport;
namespace ledger = stonks::ledger;
namespace {
constexpr std::uint64_t MaxExactRevision = 9007199254740991ULL;
std::string Hex(const unsigned char* data, std::size_t size) {
    constexpr char digits[] = "0123456789abcdef";
    std::string output; output.reserve(size * 2);
    for (std::size_t i = 0; i < size; ++i) {
        output += digits[data[i] >> 4]; output += digits[data[i] & 15];
    }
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
    case net::Reason::AuthenticationFailed: return "Invite was not accepted.";
    case net::Reason::ProtocolMismatch: return "Incompatible multiplayer protocol.";
    case net::Reason::DuplicateIdentity: return "That invite is already connected.";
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
    net::SessionWorker worker;
    std::filesystem::path directory;
    std::unique_ptr<ledger::ReceiptStore> receipts;
    net::SessionId receiptSession{};
    std::optional<HostBootstrap> actorRoster;
    std::uint64_t localPendingAction = 0;
    net::SessionId localPendingSession{};
    struct PendingReply {
        net::SessionId session{}; net::Identity player{};
        std::uint64_t connection = 0, request = 0; std::string json;
    };
    std::deque<PendingReply> replies;
    std::vector<net::Credential> invites;
    CInstance* global = nullptr;
    std::string role, state = "idle", note = "Direct IP market preview.", previousStatus;
    bool ready = false, closing = false;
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
    std::string Take(const char* name, std::size_t maximum) {
        const auto value = Read(name);
        if (value.m_Kind != VALUE_STRING) return {};
        auto text = value.ToString();
        if (!text.empty()) Set(name, RValue(""));
        if (text.size() > maximum || text.find('\0') != std::string::npos) {
            note = "Local connection data was too large."; return {};
        }
        return text;
    }
    void Failure(net::Reason reason) {
        state = "error"; ready = false; note = Note(reason);
        log(std::string("native_session error=") + net::ReasonName(reason));
    }
    void InitializeReceipts() {
        const auto status = worker.GetStatus();
        receipts.reset(); receiptSession = {}; actorRoster.reset(); replies.clear();
        if (role != "host" || !status.ready) return;
        try {
            const auto folder = directory / "multiplayer-development";
            std::filesystem::create_directories(folder);
            auto store = std::make_unique<ledger::ReceiptStore>(folder /
                (Hex(status.sessionId.data(),status.sessionId.size()) + ".sqlite"));
            if (store->BeginSession(status.sessionId) != ledger::ResultCode::Committed)
                throw std::runtime_error("Action session initialization failed");
            // Reserve the host actor as well as the seven independently
            // approved invite identities. No opening financial state is guessed.
            net::Credential hostIdentity;
            if (!net::GenerateCredential(hostIdentity)
                || store->AddActor(hostIdentity.identity,"{\"state\":\"uninitialized\"}") != ledger::ResultCode::Committed)
                throw std::runtime_error("Host actor initialization failed");
            HostBootstrap roster;
            roster.session=status.sessionId; roster.hostIdentity=hostIdentity.identity;
            roster.approvedActors.push_back(hostIdentity.identity);
            for (const auto& invite : invites) {
                if (store->AddActor(invite.identity,"{\"state\":\"uninitialized\"}") != ledger::ResultCode::Committed)
                    throw std::runtime_error("Guest actor initialization failed");
                roster.approvedActors.push_back(invite.identity);
            }
            receiptSession = status.sessionId; receipts = std::move(store);
            actorRoster=std::move(roster);
            log("native_action durable development receipt store ready; financial actions disabled");
        } catch (...) {
            receipts.reset(); actorRoster.reset(); note = "Action storage is unavailable.";
            log("native_action receipt storage initialization failed");
        }
    }
    void FlushReplies() {
        const auto attempts = std::min<std::size_t>(4,replies.size());
        for (std::size_t i = 0; i < attempts; ++i) {
            auto reply = std::move(replies.front()); replies.pop_front();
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
    void DeliverAction(const net::Event& event) {
        if (event.type == net::EventType::ActionReceipt) {
            if (!BoundedWorldJson(event.actionJson) || event.actionJson.size() > net::MaxActionBytes) {
                log("native_action invalid receipt rejected"); return;
            }
            Set("stonks_mp_native_action_result",RValue("{\"request\":" + std::to_string(event.requestId)
                + ",\"session\":\"" + Hex(event.sessionId.data(),event.sessionId.size())
                + "\",\"result\":" + event.actionJson + "}"));
            log("native_action receipt received id=" + std::to_string(event.requestId)
                + " bytes=" + std::to_string(event.actionJson.size()));
        } else if (event.messageType == net::MessageType::ActionRequest) {
            Set("stonks_mp_native_action_result",RValue("{\"request\":" + std::to_string(event.requestId)
                + ",\"session\":\"" + Hex(event.sessionId.data(),event.sessionId.size())
                + "\",\"failure\":\"outcome_unknown\"}"));
            log("native_action result unknown id=" + std::to_string(event.requestId));
        } else {
            log("native_action response delivery failed id=" + std::to_string(event.requestId));
        }
        if (event.requestId == localPendingAction && event.sessionId == localPendingSession) {
            localPendingAction = 0; localPendingSession = {};
        }
    }
    void Command(std::string& command) {
        const auto fields = Fields(command);
        if (fields.empty()) { note = "Invalid local connection command."; return; }
        if (fields[0] == "stop" && fields.size() == 1) {
            worker.Stop(); invites.clear(); ready = false; closing = true;
            state = "closing"; note = "Closing session...";
            Set("stonks_mp_native_invite", RValue(""));
            Set("stonks_mp_native_world", RValue(""));
            Set("stonks_mp_native_public_world", RValue(""));
            Set("stonks_mp_native_action_payload", RValue(""));
            localPendingAction = 0; localPendingSession = {};
            actorRoster.reset();
            return;
        }
        if (fields[0] == "invite" && fields.size() == 2) {
            unsigned index = 7;
            const auto result = std::from_chars(fields[1].data(), fields[1].data() + fields[1].size(), index);
            if (role == "host" && ready && result.ec == std::errc{}
                && result.ptr == fields[1].data() + fields[1].size() && index < invites.size()) {
                const auto& credential = invites[index];
                auto encoded = Hex(credential.identity.data(), credential.identity.size())
                    + Hex(credential.key.data(), credential.key.size());
                Set("stonks_mp_native_invite", RValue(encoded));
                SecureZeroMemory(encoded.data(), encoded.size());
            }
            return;
        }
        if (!worker.IsStopped()) { note = "Leave the current session first."; return; }
        closing = false;
        std::uint16_t requestedPort = 0;
        net::Reason reason = net::Reason::InvalidConfiguration;
        if (fields[0] == "host" && fields.size() == 2 && Port(fields[1], requestedPort)) {
            net::HostOptions options;
            options.adapter = adapter; options.port = requestedPort;
            // This explicit development bridge is loopback-only. A public
            // listener is a later, separately verified Host UI capability.
            options.bindAddress = "127.0.0.1";
            invites.clear();
            for (unsigned i = 0; i < 7; ++i) {
                net::Credential credential;
                if (!net::GenerateCredential(credential)) { Failure(net::Reason::CryptoFailure); return; }
                invites.push_back(credential);
            }
            options.guests = invites;
            if (worker.StartHost(std::move(options), &reason)) {
                role = "host"; state = "starting"; ready = false; port = requestedPort;
                note = "Starting local native host...";
                receipts.reset(); receiptSession = {}; actorRoster.reset(); replies.clear();
            } else { invites.clear(); Failure(reason); }
        } else if (fields[0] == "join" && fields.size() == 4
            && Port(fields[2], requestedPort) && fields[3].size() == 96) {
            net::JoinOptions options;
            options.adapter = adapter; options.hostAddress = std::string(fields[1]); options.port = requestedPort;
            if (!Unhex(fields[3].substr(0, 32), options.credential.identity.data(), 16)
                || !Unhex(fields[3].substr(32), options.credential.key.data(), 32)) { Failure(reason); return; }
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
            note = "Hosting. Start or load a save."; InitializeReceipts(); break;
        case net::EventType::Connected:
            ready = true; state = "connected"; note = "Connected; waiting for host market."; break;
        case net::EventType::WorldSnapshot:
            // A terminal event can precede the coalesced last snapshot. Do
            // not revive a closed session or relabel its clean disconnect.
            if (role != "guest" || !ready) return;
            if (event.revision > MaxExactRevision || !BoundedWorldJson(event.worldJson)
                || event.worldJson.find('\0') != std::string::npos) {
                worker.Stop(); Failure(net::Reason::MalformedFrame); break;
            }
            Set("stonks_mp_native_world", RValue(event.worldJson));
            Set("stonks_mp_native_world_revision", RValue(static_cast<double>(event.revision)));
            note = "Connected to the host market.";
            log("native_session world_received revision=" + std::to_string(event.revision)
                + " bytes=" + std::to_string(event.worldJson.size()));
            return;
        case net::EventType::PeerJoined: note = "Player connected."; break;
        case net::EventType::Disconnected:
            note = Note(event.reason);
            if (role == "guest") {
                ready = false; state = "disconnected";
                Set("stonks_mp_native_world", RValue(""));
            } break;
        case net::EventType::Rejected: note = Note(event.reason); break;
        case net::EventType::QueueOverflow:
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
        case net::EventType::Error: Failure(event.reason); break;
        case net::EventType::Stopped:
            ready = false; role.clear(); invites.clear(); closing = false;
            receipts.reset(); receiptSession = {}; actorRoster.reset(); replies.clear(); localPendingAction = 0; localPendingSession = {};
            if (state != "error" && state != "disconnected") { state = "idle"; note = "Session closed."; }
            break;
        }
        log(std::string("native_session event=") + net::EventName(event.type)
            + " reason=" + net::ReasonName(event.reason));
    }
    void Pump() {
        if (!AurieSuccess(engine->GetGlobalInstance(&global)) || !global) return;
        Set("stonks_mp_native_available", RValue(1.0));
        Set("stonks_mp_native_api_version", RValue(3.0));
        auto command = Take("stonks_mp_native_command", 512);
        if (!command.empty()) {
            const auto request = Read("stonks_mp_native_request_id");
            if (request.IsNumberConvertible()) {
                const double value = request.ToDouble();
                if (value >= 1 && value <= static_cast<double>(MaxExactRevision) && std::floor(value) == value)
                    acknowledgedRequest = static_cast<std::uint64_t>(value);
            }
            previousStatus.clear();
            Command(command);
            SecureZeroMemory(command.data(), command.size());
        }
        FlushReplies();
        // Bound disk-backed action work and preserve reply queue capacity.
        const auto pollBudget = std::min<std::size_t>(4,net::MaxPendingReceipts-replies.size());
        if (pollBudget) for (auto& event : worker.Poll(pollBudget)) Event(event);
        FlushReplies();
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
            else if (!localPendingAction) result = worker.SubmitGuestAction(requestedSession,requestId,std::move(action));
            if (result == net::ActionResult::Queued) {
                localPendingAction = requestId; localPendingSession = requestedSession;
            }
            else Set("stonks_mp_native_action_result",RValue("{\"request\":" + std::to_string(requestId)
                + ",\"session\":\"" + (sessionValid ? Hex(requestedSession.data(),requestedSession.size()) : "")
                + "\",\"failure\":\"not_submitted\"}"));
        }
        auto world = Take("stonks_mp_native_public_world", net::MaxWorldBytes);
        if (!world.empty()) {
            const auto revision = Read("stonks_mp_native_public_revision");
            if (ready && role == "host" && revision.IsNumberConvertible()) {
                const double number = revision.ToDouble();
                if (number >= 1 && number <= static_cast<double>(MaxExactRevision) && std::floor(number) == number
                    && BoundedWorldJson(world)) {
                    const auto result = worker.PublishWorld(static_cast<std::uint64_t>(number), std::move(world));
                    if (result != net::PublishResult::Queued && result != net::PublishResult::StaleRevision)
                        note = "Could not publish host market.";
                    if (receipts && result == net::PublishResult::Queued) {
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
        const auto count = status.running ? 1 + status.peers.size() : 0;
        // Every string here is a fixed internal label, never packet data or a credential.
        const std::string serialized = "{\"request\":" + std::to_string(acknowledgedRequest)
            + ",\"api\":3,\"protocol\":" + std::to_string(net::ProtocolVersion)
            + ",\"session\":\"" + Hex(status.sessionId.data(),status.sessionId.size()) + "\""
            + ",\"state\":\"" + state + "\",\"role\":\"" + role
            + "\",\"ready\":" + (ready ? "true" : "false") + ",\"running\":"
            + (status.running ? "true" : "false") + ",\"size\":" + std::to_string(count)
            + ",\"port\":" + std::to_string(port) + ",\"note\":\"" + note + "\"}";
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
std::optional<HostBootstrap> NativeSessionBridge::GetHostBootstrap() const {
    if (!Hosting() || impl_->closing || !impl_->receipts || !impl_->actorRoster
        || impl_->actorRoster->session != impl_->worker.GetStatus().sessionId) return std::nullopt;
    return impl_->actorRoster;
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
void NativeSessionBridge::Stop() {
    impl_->closing = true; impl_->ready = false; impl_->actorRoster.reset(); impl_->worker.Stop();
}
}
