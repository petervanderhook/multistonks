// GameMaker external_call interface. Only the game thread calls these
// functions. SessionWorker owns the network thread and all TLS state.
#include "../transport/worker/session-worker.hpp"
#include "identity.hpp"
#include "replay.hpp"
#include "exchange.hpp"
#include "telephone.hpp"
#include "../gameplay/bar-visit.hpp"
#include "../gameplay/friend-request.hpp"
#include "../src/actor-bootstrap-protocol.hpp"
#include "../gameplay/action-json.hpp"
#include "../client-character/native-client-cash-grant.hpp"
#include <psa/crypto.h>
#include <chrono>
#include <cmath>
#include <cstring>
#include <utility>
#include <cstdio>

namespace stonks::ledger {
Digest Fingerprint(std::string_view bytes) {
    Digest digest{};
    std::size_t size=0;
    if (bytes.size()>4096 || psa_hash_compute(PSA_ALG_SHA_256,
            reinterpret_cast<const unsigned char*>(bytes.data()),bytes.size(),
            digest.data(),digest.size(),&size)!=PSA_SUCCESS || size!=digest.size())
        throw std::runtime_error("Fingerprint unavailable");
    return digest;
}
}

namespace {
using namespace stonks::transport;
std::string Hex(const auto& bytes) {
    constexpr char digits[]="0123456789abcdef";
    std::string text;
    for (auto b:bytes) {
        text+=digits[b>>4];
        text+=digits[b&15];
    }
    return text;
}

// An abandoned seat can be issued again with the same public player ID.
// Scope the local locator to this pairing without exporting the private key.
std::string SaveScope(const Credential& credential) {
    struct Input {
        char prefix[32]="MultiStonks local save v1";
        std::array<unsigned char,32> key;
        ~Input() { explicit_bzero(key.data(),key.size()); }
    } input;
    static_assert(sizeof(Input)==64);
    input.key=credential.key;
    return Hex(stonks::ledger::Fingerprint({reinterpret_cast<const char*>(&input),sizeof(input)}));
}
struct Client {
    enum class Pending { None, Bootstrap, WaitingWorld, Grant, Retire, Replacement };
    Pending pending=Pending::None;
    SessionWorker worker;
    stonks::linuxclient::IdentityStore identity;
    bool failed = false;
    bool permitted = false;
    std::string sessionText;
    std::string scope;
    std::optional<stonks::cashgrant::Context> grantContext;
    std::string market;
    std::uint64_t sequence = 0;
    std::uint64_t revision = 0, lastId = 0;
    std::uint64_t connection = 0, friendRequest = 0;
    stonks::clientworld::Clock live{};
    stonks::linuxclient::Replay replay;
    stonks::linuxclient::Exchange exchange;
    std::deque<Event> deferredMarkets;
    SessionId session{};
    Event event;
};
Client& State() {
    static Client client;
    return client;
}
}

#define GM_API extern "C" __attribute__((visibility("default")))

// The launcher locks this private profile for the lifetime of the game.
// Neither the UI nor the imported JSON can supply a filesystem path.
namespace {
using stonks::linuxclient::Descriptor;
constexpr std::size_t MaxServersBytes=32768;
int OpenProfile() {
    const auto home=getenv("HOME");
    if (!home || *home!='/') return -1;
    const int fd=open(home,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if (fd<0) return -1;
    struct stat s{};
    if (fstat(fd,&s)==0 && s.st_uid==geteuid() && !(s.st_mode&0077)) return fd;
    close(fd);
    return -1;
}
}

GM_API const char* mp_read_servers(double importing) noexcept {
    static char data[MaxServersBytes+1];
    Descriptor dir(OpenProfile());
    if (dir.get()<0) return "null";
    const char* path=importing ? "host.json" : "servers.json";
    Descriptor file(openat(dir.get(),path,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK));
    if (file.get()<0) return !importing && errno==ENOENT ? "[]" : "null";
    struct stat s{};
    if (fstat(file.get(),&s) || !S_ISREG(s.st_mode) || s.st_uid!=geteuid() ||
        s.st_nlink!=1 || s.st_size<=0 || s.st_size>static_cast<off_t>(MaxServersBytes)) return "null";
    auto size=read(file.get(),data,sizeof(data));
    if (size!=s.st_size || memchr(data,0,size)) return "null";
    data[size]=0;
    return data;
}

GM_API double mp_store_servers(const char* json) noexcept {
    if (!json || *json!='[') return 0;
    const auto size=strnlen(json,MaxServersBytes+1);
    if (size>MaxServersBytes || json[size-1]!=']') return 0;
    Descriptor dir(OpenProfile());
    if (dir.get()<0) return 0;
    const int root=dir.get();
    constexpr auto temp=".servers.json.tmp";
    if (unlinkat(root,temp,0) && errno!=ENOENT) return 0;
    Descriptor file(openat(root,temp,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600));
    if (file.get()<0) return 0;
    if (write(file.get(),json,size)!=static_cast<ssize_t>(size) || fsync(file.get()) ||
        renameat(root,temp,root,"servers.json")) {
        unlinkat(root,temp,0);
        return 0;
    }
    return fsync(root)==0;
}

GM_API const char* mp_profile_name() noexcept {
    const auto profile=stonks::linuxclient::IdentityStore::ProfileName();
    return profile && std::strcmp(profile,"default")!=0 ? profile : "";
}

GM_API const char* mp_save_root_path() noexcept try {
    static const std::string directory=[]() -> std::string {
        const auto config=getenv("XDG_CONFIG_HOME");
        if (config && *config=='/') return std::string(config)+"/STONKS_9800/";
        const auto home=getenv("HOME");
        if (!home || *home!='/') return {};
        return std::string(home)+"/.config/STONKS_9800/";
    }();
    return directory.c_str();
} catch (...) { return ""; }

// Only the profile store and TLS worker ever see the key.
static double JoinClient(const char* address, double port, bool resume) noexcept try {
    if (!address || strnlen(address,16)==16 || !std::isfinite(port) ||
        port<1 || port>65535 || std::floor(port)!=port) return 0;
    auto& c=State();
    if (!c.worker.IsStopped()) return 0;
    // A timeout can race the last receipt or ActionFailed. Join refuses
    // undrained actions. Only resume from the durable intent after the old
    // worker is stopped, so a late receipt cannot also reach the wallet.
    if (resume) while (!c.worker.Poll().empty()) {}
    if (!c.identity.Open(address,static_cast<std::uint16_t>(port))) {
        c.identity.Clear();
        return 0;
    }
    JoinOptions join;
    join.adapter=Adapter::Steam;
    join.hostAddress=address;
    join.port=static_cast<std::uint16_t>(port);
    join.newPlayer=!c.identity.credential;
    if (resume && join.newPlayer) {
        c.identity.Clear();
        return 0;
    }
    join.waitForSavedHost=resume;
    // The worker can replace intraday quotes during a blocked game frame,
    // but must preserve a snapshot for every distinct trading or closed day.
    join.worldDay=[](std::string_view bytes)->std::optional<std::uint64_t> {
        const auto frame=stonks::companycharts::Decode(bytes);
        if (!frame || !frame->market || frame->world.schema!=stonks::clientworld::Schema) return {};
        const auto& date=frame->world.clock;
        return date.year*10000ULL+date.month*100ULL+date.day;
    };
    if (!join.newPlayer) join.credential=*c.identity.credential;
    c.failed=c.permitted=false;
    c.pending=Client::Pending::None;
    c.sessionText.clear();
    c.scope.clear();
    c.grantContext.reset();
    c.market.clear();
    c.sequence=0;
    c.lastId=c.revision=0;
    c.connection=c.friendRequest=0;
    c.replay={};
    c.exchange={};
    c.deferredMarkets.clear();
    c.event={};
    c.session={};
    if (c.worker.Join(std::move(join))) return 1;
    c.identity.Clear();
    return 0;
} catch (...) { return 0; }

GM_API double mp_join(const char* address, double port) noexcept {
    return JoinClient(address,port,false);
}

GM_API double mp_reconnect(const char* address, double port) noexcept {
    return JoinClient(address,port,true);
}

GM_API double mp_stop() noexcept try {
    auto& c=State();
    stonks::linuxclient::MutePhone();
    c.worker.Stop();
    c.exchange={};
    c.deferredMarkets.clear();
    return 1;
} catch (...) { return 0; }

GM_API double mp_history_begin(double date) noexcept try {
    auto& c=State();
    if (!c.permitted || c.failed || !c.sequence || !std::isfinite(date) ||
        date<10000101 || date>99991231 || date!=std::floor(date)) return -1;
    return c.replay.Begin(static_cast<unsigned>(date),c.live);
} catch (...) { return -1; }

GM_API const char* mp_history_take() noexcept try {
    auto& c=State();
    return c.permitted && !c.failed && c.worker.GetStatus().ready ? c.replay.Take() : "";
} catch (...) { return ""; }

static bool Whole(double value,double maximum) {
    return value>=0 && value<=maximum && value==std::floor(value);
}

GM_API double mp_phone(double intent) noexcept try {
    auto& c=State();
    if (!c.permitted || c.failed || !intent || !Whole(std::abs(intent),MaxExactRequestId)) {
        stonks::linuxclient::MutePhone();
        return 0;
    }
    return stonks::linuxclient::UpdatePhone(c.worker.GuestVoice(),
        static_cast<stonks::voice::Id>(std::abs(intent)),intent<0);
} catch (...) {
    stonks::linuxclient::MutePhone();
    return 3;
}

namespace {
// Only the game thread touches this visit. The network worker never waits
// for a bar decision and a reconnect doesn't restart the player's round.
struct {
    stonks::BarVisit visit;
    std::uint64_t clearSince=0;
    int frame=0;
    double seconds=0;
} bar;
}

GM_API const char* mp_bar_step(double first,double command,double pending,double blocked,double frame) noexcept {
    using Phase=stonks::BarVisit::Phase;
    if (!Whole(command,3) || !Whole(frame,1000000)) return "Invalid";
    const auto now=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
    if (first) {
        bar.visit.Start(now);
        bar.clearSince=now;
    }
    if (blocked) bar.clearSince=now;
    const auto phase=bar.visit.Step(now,static_cast<int>(command),pending!=0);
    bar.seconds=static_cast<double>(bar.visit.Seconds(now));
    if (phase==Phase::Leaving) return now-bar.clearSince>=750 ? "Leave" : "Hold";
    if (phase==Phase::Bartender) return "Ask";
    if (phase==Phase::Offer) return "Hold";
    bar.frame=static_cast<int>(frame);
    return bar.visit.SceneStep(now,bar.frame) ? "Play" : "Hold";
}

GM_API double mp_bar_seconds() noexcept { return bar.seconds; }
GM_API double mp_bar_frame() noexcept { return bar.frame; }

// The native runner rerolls personal spending even for the same saved seed.
// Keep one bounded ring per character. This records only the cost of a
// plain day, never a balance to overwrite a later purchase or loan with.
GM_API double mp_day_expense(double day,double revision,double cash,double expenses,
                             double income,double debt,double cost) noexcept try {
    const auto& c=State();
    if (!c.permitted || c.failed || !c.grantContext || c.scope.size()!=64 ||
        !Whole(day,4000000) || day==0 || !Whole(revision,MaxExactRequestId) ||
        !(cost>0 && cash>cost)) return -1;
    using Values=std::array<double,7>;
    const Values values{day,revision,cash,expenses,income,debt,cost};
    for (auto v:values) if (!std::isfinite(v) || std::abs(v)>1e15) return -1;
    struct Entry { Values values; stonks::ledger::Digest checksum; };
    static_assert(sizeof(Entry)==sizeof(Values)+32);
    constexpr auto slots=stonks::dayhistory::MaxDays+1;
    const auto name=c.scope+"-"+std::to_string(c.grantContext->incarnation)+".expenses-v1";
    auto checksum=[&](const Values& v) {
        return stonks::ledger::Fingerprint(name+std::string(reinterpret_cast<const char*>(v.data()),sizeof(v)));
    };
    const int dir=c.identity.ProfileDirectory();
    Descriptor fd(openat(dir,name.c_str(),O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK,0600));
    struct stat info{};
    if (fd.get()<0 || fstat(fd.get(),&info) || !S_ISREG(info.st_mode) ||
        info.st_uid!=geteuid() || (info.st_mode&0077) || info.st_nlink!=1 ||
        info.st_size>static_cast<off_t>(slots*sizeof(Entry))) return -1;
    const off_t offset=(static_cast<unsigned>(day)%slots)*sizeof(Entry);
    Entry old{};
    const auto size=pread(fd.get(),&old,sizeof(old),offset);
    if (size<0) return -1;
    if (size==sizeof(old) && old.values[0]!=0) {
        if (old.checksum!=checksum(old.values) || old.values[0]>day) return -1;
        if (old.values[0]==day) {
            if (old.values[1]!=revision) return -1;
            for (unsigned i=2;i<6;++i)
                if (!(std::abs(values[i]-old.values[i])<0.0001)) return -1;
            const auto original=old.values.back();
            return original>0 && original<cash ? original : -1;
        }
    }
    const Entry entry{values,checksum(values)};
    if (pwrite(fd.get(),&entry,sizeof(entry),offset)!=sizeof(entry) || fdatasync(fd.get()) ||
        (!info.st_size && fsync(dir))) return -1;
    return cost;
} catch (...) { return -1; }

GM_API double mp_stock_day(double revision,double day,double start) noexcept try {
    auto& c=State();
    if (!c.permitted || c.failed || !c.grantContext || c.replay.Active() ||
        !Whole(revision,MaxExactRequestId) || !Whole(day,4000000) || !day) return -1;
    if (start==1) return c.exchange.Start(*c.grantContext,c.identity.ProfileDirectory(),c.scope,revision,day) ? 1 : -1;
    if (start==2) return c.exchange.Check() ? 1 : -1;
    return c.exchange.Advance(day,start==3) ? 1 : 0;
} catch (...) { return -1; }

GM_API double mp_stock_inspect(double slot,double gen,double held) noexcept try {
    auto& c=State();
    if (!c.permitted || c.failed || !Whole(slot,stonks::custody::MaxIssuers) ||
        !Whole(gen,MaxExactRequestId) || !Whole(held,MaxExactRequestId)) return 0;
    return c.exchange.Inspect(slot,gen,held) ? 1 : 0;
} catch (...) { return 0; }

GM_API double mp_stock_order(double slot,double gen,double delta,double held,double cash,double retained) noexcept try {
    auto& c=State();
    if (!c.permitted || c.failed || c.replay.Active() || !Whole(slot,29) ||
        !Whole(gen,MaxExactRequestId) || !gen || !Whole(std::abs(delta),1000000000) ||
        !Whole(held,MaxExactRequestId)) return 0;
    return c.exchange.Order(slot,gen,delta,held,cash,retained) ? 1 : 0;
} catch (...) { return 0; }

// Keep a separate slot for the directory, chat and phone controls. A slow
// list poll must not hold up a stock order or a new daily settlement.
GM_API double mp_friends(const char* data) noexcept try {
    auto& c=State();
    if (!c.permitted || c.failed || !c.connection || c.friendRequest ||
        c.pending!=Client::Pending::None || c.exchange.Busy() || c.replay.Active()) return 0;
    if (!data || c.lastId>=MaxExactRequestId) return -1;
    const std::string_view payload(data,strnlen(data,stonks::friends::RequestBytes+1));
    if (!stonks::friends::Parse(payload)) return -1;
    const auto result=c.worker.SubmitGuestAction(c.session,c.lastId+1,std::string(payload));
    if (result==ActionResult::Queued) {
        c.friendRequest=++c.lastId;
        return 1;
    }
    return result==ActionResult::QueueFull || result==ActionResult::RateLimited ? 0 : -1;
} catch (...) { return -1; }

// Character actions share the worker's monotonically increasing request
// sequence with market history. A failed restore may already have used it.
static ActionResult CharacterAction(Client& c,Client::Pending kind,std::string_view payload) {
    if (c.pending!=Client::Pending::None || c.failed || c.replay.Active() || c.exchange.Busy())
        return ActionResult::NotConnected;
    const auto result=c.worker.SubmitGuestAction(c.session,c.lastId+1,std::string(payload));
    if (result==ActionResult::Queued) { ++c.lastId; c.pending=kind; }
    return result;
}

static bool RetirementConfirmed(std::string_view json,std::uint64_t incarnation) {
    namespace aj=stonks::gameplay::actionjson;
    const auto r=aj::Parse(json);
    if (!r || !aj::ExactKeys(*r,{"kind","schema","incarnation","nextIncarnation",
        "custodyWorldRevision","grantRetired","replacementRequired","estateSettled"})) return false;
    const auto kind=aj::String(*r,"kind");
    return kind && *kind=="native_character_retired" && aj::Integer(*r,"schema")==1 &&
        aj::Integer(*r,"incarnation")==incarnation && aj::Integer(*r,"nextIncarnation")==incarnation+1 &&
        aj::Integer(*r,"custodyWorldRevision").value_or(0)>0 && aj::Integer(*r,"grantRetired")==1 &&
        aj::Integer(*r,"replacementRequired")==1 && aj::Integer(*r,"estateSettled")==0;
}

// Read one event atomically. Its fields remain valid until the next poll.
// Remote strings are always returned as data, never as an event name.
GM_API const char* mp_poll() noexcept try {
    auto& c=State();
    if (c.replay.Active() && c.permitted && !c.failed) {
        if (auto result=c.replay.Pump(c.worker,c.session,c.lastId,c.live)) return result;
    }
    if (c.exchange.Busy()) {
        if (auto result=c.exchange.Pump(c.worker,c.lastId)) return result;
    }
    if (!c.exchange.Busy() && !c.deferredMarkets.empty()) {
        c.event=std::move(c.deferredMarkets.front());
        c.deferredMarkets.pop_front();
    } else {
        auto events=c.worker.Poll(1);
        if (events.empty()) return "";
        c.event=std::move(events.front());
    }
    if (c.event.type==EventType::Stopped) {
        c.identity.Clear();
        c.permitted=false;
        return "Stopped";
    }
    if (c.failed) return "";
    auto fail=[&c](const char* why) {
        c.worker.Stop();
        c.failed=true;
        c.event={};
        return why;
    };
    if (c.event.type==EventType::Connected) {
        c.session=c.event.sessionId;
        c.connection=c.event.connectionGeneration;
        if (auto paired=c.worker.TakePairedCredential()) {
            if (c.identity.credential) return fail("IdentityMismatch");
            c.identity.credential=*paired;
            c.identity.session=c.session;
            if (!c.identity.Save()) return fail("IdentityStorageFailed");
        }
        if (!c.identity.credential || c.identity.session!=c.session) return fail("IdentityMismatch");
        c.sessionText=Hex(c.session);
    } else if (c.friendRequest && c.event.requestId==c.friendRequest &&
               (c.event.type==EventType::ActionReceipt || c.event.type==EventType::ActionFailed)) {
        if (c.event.sessionId!=c.session || c.event.connectionGeneration!=c.connection)
            return fail("UnexpectedReceipt");
        c.friendRequest=0;
        if (c.event.type!=EventType::ActionReceipt ||
            !stonks::game::actorprotocol::BoundedObject(c.event.actionJson)) return "FriendsUnavailable";
        return "Friends";
    } else if (c.event.type==EventType::ActionFailed && c.exchange.Busy()) {
        return "StockInterrupted";
    } else if (c.event.type==EventType::ActionReceipt && c.exchange.Busy()) {
        return c.exchange.Receive(c.event);
    } else if (c.event.type==EventType::ActionReceipt && c.replay.Active()) {
        return c.replay.Receive(c.event,c.identity.world,c.session,c.sequence,c.revision);
    } else if (c.event.type==EventType::ActionReceipt && (c.event.requestId!=c.lastId ||
               c.event.sessionId!=c.session || c.pending==Client::Pending::None ||
               c.pending==Client::Pending::WaitingWorld)) {
        return fail("UnexpectedReceipt");
    } else if (c.event.type==EventType::ActionReceipt && c.pending==Client::Pending::Retire) {
        if (!c.grantContext || !RetirementConfirmed(c.event.actionJson,c.grantContext->incarnation))
            return fail("RetirementUnconfirmed");
        c.permitted=false;
        c.pending=Client::Pending::None;
        if (CharacterAction(c,Client::Pending::Replacement,R"({"kind":"actor_bootstrap"})")!=ActionResult::Queued)
            return fail("RetirementUnconfirmed");
        return "RetirementConfirmed";
    } else if (c.event.type==EventType::ActionReceipt && c.pending!=Client::Pending::Grant) {
        const bool replacement=c.pending==Client::Pending::Replacement;
        auto permit=stonks::game::DecodeNativeClientPermit(c.event.actionJson);
        if (!permit && c.pending==Client::Pending::Bootstrap && c.identity.credential) {
            // A rehost can authenticate peers before the saved market is loaded.
            // Only the exact pending response for this player allows a refresh.
            stonks::game::ActorBootstrap waiting;
            waiting.phase=stonks::game::ActorBootstrapPhase::WaitingWorld;
            const auto expected=stonks::game::actorprotocol::Encode(
                {c.session,c.identity.credential->identity,c.lastId,c.connection},waiting);
            if (expected && *expected==c.event.actionJson) {
                c.pending=Client::Pending::WaitingWorld;
                return "WaitingForPermit";
            }
        }
        if (!permit || !c.identity.Bind(*permit))
            return fail("PermitRejected");
        if (replacement && (!c.grantContext || permit->incarnation!=c.grantContext->incarnation+1 ||
            permit->configurationRevision!=c.grantContext->configurationRevision ||
            permit->creationEpoch!=c.grantContext->creationEpoch || permit->startingCash!=c.grantContext->presetCash))
            return fail("RetirementUnconfirmed");
        if (replacement) {
            // The connection and its request sequence survive bankruptcy.
            // Its old character's stock journal and buffered dates do not.
            c.exchange={};
            c.replay={};
            c.deferredMarkets.clear();
        }
        c.pending=Client::Pending::None;
        c.scope=SaveScope(*c.identity.credential);
        c.grantContext=stonks::cashgrant::Context{c.session,permit->world,permit->player,
            permit->configurationRevision,permit->creationEpoch,permit->incarnation,permit->startingCash};
        c.permitted=true;
        if (replacement) return "ReplacementPermit";
    } else if (c.event.type==EventType::ActionReceipt) {
        c.pending=Client::Pending::None;
        const auto grant=stonks::cashgrant::Decode(c.event.actionJson);
        if (!c.permitted || !c.grantContext || c.event.sessionId!=c.session ||
            !grant || !stonks::cashgrant::Matches(*grant,*c.grantContext))
            return fail("GrantRejected");
        c.event.actionJson=std::to_string(grant->startingCash);
        return "StartingCash";
    } else if (c.event.type==EventType::WorldSnapshot) {
        if (c.pending==Client::Pending::WaitingWorld && c.event.sessionId==c.session) {
            c.pending=Client::Pending::None;
            if (CharacterAction(c,Client::Pending::Bootstrap,stonks::game::actorprotocol::BootstrapRequest)
                !=ActionResult::Queued) return fail("PermitRejected");
        }
        // Never present an unbound frame to the script, including on reconnect.
        if (!c.permitted) return "WaitingForPermit";
        auto frame=stonks::companycharts::Decode(c.event.worldJson);
        if (!frame || !frame->market || frame->world.schema!=stonks::clientworld::Schema ||
            frame->world.world!=c.identity.world || frame->world.session!=c.session || c.event.sessionId!=c.session)
            return fail("InvalidWorld");
        if (frame->world.sequence<=c.sequence) return "OldSnapshot";
        // Let the outstanding receipt reach the game before the next day
        // settles. Preserve one close per date while waiting for that reply.
        if (c.exchange.Busy()) {
            auto& queue=c.deferredMarkets;
            if (!queue.empty()) {
                auto previous=stonks::companycharts::Decode(queue.back().worldJson);
                if (!previous || previous->world.sequence>=frame->world.sequence) return fail("InvalidWorld");
                if (previous->world.clock.nativeDate==frame->world.clock.nativeDate) queue.pop_back();
            }
            if (queue.size()>=16) return fail("InvalidWorld");
            queue.push_back(std::move(c.event));
            return "StockWait";
        }
        c.market=stonks::linuxclient::MarketData(*frame);
        c.sequence=frame->world.sequence;
        c.revision=frame->world.economicRevision;
        c.live=frame->world.clock;
    }
    return EventName(c.event.type);
} catch (...) { return "Error"; }

GM_API const char* mp_save_scope() noexcept try {
    const auto& c=State();
    return c.permitted && !c.failed ? c.scope.c_str() : "";
} catch (...) { return ""; }

GM_API const char* mp_session() noexcept try {
    const auto& c=State();
    return c.permitted && !c.failed ? c.sessionText.c_str() : "";
} catch (...) { return ""; }

GM_API const char* mp_data() noexcept try {
    const auto& c=State();
    const auto& e=c.event;
    if (e.type==EventType::WorldSnapshot) return c.permitted && !c.failed ? c.market.c_str() : "";
    if (e.type==EventType::ActionReceipt) return e.actionJson.c_str();
    return ReasonName(e.reason);
} catch (...) { return ""; }

GM_API double mp_event_id() noexcept try {
    const auto& e=State().event;
    return static_cast<double>(e.type==EventType::WorldSnapshot ? e.revision : e.requestId);
} catch (...) { return 0; }

GM_API const char* mp_character_action(double kind,double incarnation) noexcept try {
    auto& c=State();
    if (kind==1 && !c.permitted && !c.lastId)
        return ActionResultName(CharacterAction(c,Client::Pending::Bootstrap,stonks::game::actorprotocol::BootstrapRequest));
    if (!c.permitted || !c.grantContext || (kind!=2 && kind!=3) || incarnation!=c.grantContext->incarnation)
        return "NotReady";
    const auto& a=*c.grantContext;
    const std::string name=kind==2 ? "native_cash_grant" : "native_character_retire";
    const auto request="{\"kind\":\""+name+"\",\"configurationRevision\":"+std::to_string(a.configurationRevision)+
        ",\"creationEpoch\":"+std::to_string(a.creationEpoch)+",\"incarnation\":"+std::to_string(a.incarnation)+"}";
    return ActionResultName(CharacterAction(c,kind==2 ? Client::Pending::Grant : Client::Pending::Retire,request));
} catch (...) { return "Stopped"; }
