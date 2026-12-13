#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#include <mbedtls/ssl.h>
#include <mbedtls/net_sockets.h>
#include <psa/crypto.h>
#include "session-worker.hpp"
#include "wire.hpp"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <thread>

namespace stonks::transport {
namespace {
using Clock = std::chrono::steady_clock;
std::atomic<bool> processWorker{false};
// Public protocol identifier, deliberately NOT a secret. New players use
// TLS 1.3 ephemeral DH without peer authentication on the first connection.
// Only the private slot key received inside that channel works for a rejoin.
constexpr std::string_view OpenId="MultiStonks-open-v1";
constexpr std::string_view OpenLabel="MultiStonks anonymous join TLS v1";
struct Failure { Reason reason; };
bool Nonzero(std::span<const unsigned char> bytes) {
    unsigned result=0;for(auto b:bytes)result|=b;return result!=0;
}
bool EqualKey(const Credential& a,const Credential& b) {
    unsigned difference=0;for(std::size_t i=0;i<a.key.size();++i)difference|=a.key[i]^b.key[i];return difference==0;
}
bool ValidCredential(const Credential& c) { return Nonzero(c.identity)&&Nonzero(c.key); }
bool ValidAddress(const std::string& address) { IN_ADDR a{};return InetPtonA(AF_INET,address.c_str(),&a)==1; }
bool ValidTimeout(std::chrono::milliseconds t) { return t.count()>=100&&t.count()<=30000; }
bool Again(int result) { return result==MBEDTLS_ERR_SSL_WANT_READ||result==MBEDTLS_ERR_SSL_WANT_WRITE; }
struct Socket {
    SOCKET value=INVALID_SOCKET;
    Socket()=default;Socket(const Socket&)=delete;Socket& operator=(const Socket&)=delete;
    ~Socket(){if(value!=INVALID_SOCKET)closesocket(value);}
};
void Nonblock(SOCKET s) {
    u_long yes=1;if(ioctlsocket(s,FIONBIO,&yes))throw Failure{Reason::SocketFailure};
    int enabled=1;setsockopt(s,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<char*>(&enabled),sizeof(enabled));
}
sockaddr_in Address(const std::string& ip,std::uint16_t port) {
    sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(port);
    if(InetPtonA(AF_INET,ip.c_str(),&a.sin_addr)!=1)throw Failure{Reason::InvalidConfiguration};return a;
}
int Send(void* context,const unsigned char* data,std::size_t size) {
    auto s=*static_cast<SOCKET*>(context);
    int count=send(s,reinterpret_cast<const char*>(data),static_cast<int>(size),0);
    if(count>=0)return count;
    int error=WSAGetLastError();
    return error==WSAEWOULDBLOCK ? MBEDTLS_ERR_SSL_WANT_WRITE : MBEDTLS_ERR_NET_SEND_FAILED;
}
int Receive(void* context,unsigned char* data,std::size_t size) {
    auto s=*static_cast<SOCKET*>(context);
    int count=recv(s,reinterpret_cast<char*>(data),static_cast<int>(size),0);
    if(count>=0)return count;
    int error=WSAGetLastError();
    return error==WSAEWOULDBLOCK ? MBEDTLS_ERR_SSL_WANT_READ : MBEDTLS_ERR_NET_RECV_FAILED;
}
}
Credential::~Credential(){SecureZeroMemory(key.data(),key.size());}
bool GenerateCredential(Credential& c) noexcept {
    if(BCryptGenRandom(nullptr,c.identity.data(),static_cast<ULONG>(c.identity.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0 ||
       BCryptGenRandom(nullptr,c.key.data(),static_cast<ULONG>(c.key.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0){
        SecureZeroMemory(c.key.data(),c.key.size());c.identity.fill(0);return false;
    }
    return ValidCredential(c);
}

struct SessionWorker::Impl {
    struct World { std::uint64_t revision;std::string json;std::optional<std::uint64_t> day; };
    struct Outbound { std::vector<unsigned char> bytes;std::size_t offset=0;MessageType type;std::uint64_t requestId=0;std::optional<std::uint64_t> day{}; };
    struct QueuedEvent { std::uint64_t sequence;Event event; };
    struct Command { MessageType type;Identity peer;std::uint64_t requestId;std::string json;std::uint64_t generation=0; };
    using RequestKey=std::pair<Identity,std::uint64_t>;
    struct PendingRequest { std::uint64_t generation;bool queued=false; };
    struct Peer {
        Impl* owner;
        Socket socket;
        mbedtls_ssl_config config{};
        mbedtls_ssl_context ssl{};
        Identity identity{};
        std::uint64_t generation;
        Adapter adapter=Adapter::Steam;
        bool enrolling=false,backlogFull=false;
        Clock::time_point lastWorld{};
        bool identitySelected=false,connecting=false,authenticated=false,ready=false;
        Clock::time_point started=Clock::now(),lastWrite=Clock::now(),frameStarted=Clock::now();
        Clock::time_point retryAt{},retryUntil=started+std::chrono::seconds(12);
        std::deque<Outbound> output;
        std::array<unsigned char,4> prefix{};
        std::size_t prefixUsed=0,bodyUsed=0;
        std::vector<unsigned char> body;
        std::uint64_t receivedRevision=0;
        std::optional<std::uint64_t> receivedWorldDay;
        std::uint64_t receivedRequest=0;
        Clock::time_point actionWindow=Clock::now();
        unsigned actionCount=0;
        voice::Id call=0,partner=0;
        Clock::time_point voiceWindow{};
        unsigned voiceCount=0;
        void SendAudio(voice::Id id,std::string_view bytes){
            // Never let audio backlog occupy the reliable gameplay queue.
            if(ready&&id&&id==call&&output.size()<3&&
               std::none_of(output.begin(),output.end(),[](const auto& frame){return frame.type==MessageType::Voice;}))
                Queue(MessageType::Voice,id,bytes);
        }
        Reason HandleVoice(const wire::Header& h,std::string_view payload){
            if(!ready||!authenticated||h.role==owner->role||
               (h.role!=Role::Host&&h.role!=Role::Guest)||h.adapter!=adapter)return Reason::RoleViolation;
            if(h.type==MessageType::VoiceGrant){
                if(owner->role!=Role::Guest)return Reason::RoleViolation;
                if(!payload.empty()||h.revision>MaxExactRequestId)return Reason::MalformedFrame;
                call=h.revision;
                owner->channel->Grant(call);
                return Reason::None;
            }
            if(payload.size()!=voice::Frame{}.size()||!h.revision)return Reason::MalformedFrame;
            const auto now=Clock::now();
            if(now-voiceWindow>=std::chrono::seconds(1)){voiceWindow=now;voiceCount=0;}
            if(++voiceCount>80)return Reason::RateLimited;
            if(h.revision!=call)return Reason::None; // stale/in-flight after hang-up
            if(owner->role==Role::Host){
                for(auto& p:owner->peers)if(p->generation==partner&&p->partner==generation){
                    p->SendAudio(call,payload);
                    break;
                }
            }else{
                voice::Frame data;
                std::memcpy(data.data(),payload.data(),data.size());
                owner->channel->Receive(call,data);
            }
            return Reason::None;
        }
        explicit Peer(Impl* o):owner(o),generation(++o->nextGeneration){if(!generation)throw Failure{Reason::Capacity};mbedtls_ssl_config_init(&config);mbedtls_ssl_init(&ssl);}
        ~Peer(){mbedtls_ssl_free(&ssl);mbedtls_ssl_config_free(&config);}
        static int SelectPsk(void* context,mbedtls_ssl_context* ssl,const unsigned char* id,std::size_t size){
            auto& peer=*static_cast<Peer*>(context);
            if(size==OpenId.size()&&std::equal(OpenId.begin(),OpenId.end(),id)){
                const auto& slots=peer.owner->host.openSlots;
                if(std::find(slots.begin(),slots.end(),true)==slots.end())return -1;
                peer.enrolling=true;peer.identitySelected=true;
                return mbedtls_ssl_set_hs_psk(ssl,reinterpret_cast<const unsigned char*>(OpenLabel.data()),OpenLabel.size());
            }
            if(size!=peer.identity.size())return -1;
            for(const auto& credential:peer.owner->host.guests){
                if(std::equal(credential.identity.begin(),credential.identity.end(),id)){
                    peer.enrolling=false;
                    peer.identity=credential.identity;peer.identitySelected=true;
                    return mbedtls_ssl_set_hs_psk(ssl,credential.key.data(),credential.key.size());
                }
            }
            return -1;
        }
        void Configure(){
            bool server=owner->role==Role::Host;
            if(mbedtls_ssl_config_defaults(&config,server?MBEDTLS_SSL_IS_SERVER:MBEDTLS_SSL_IS_CLIENT,
                    MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT)!=0)throw Failure{Reason::CryptoFailure};
            mbedtls_ssl_conf_min_tls_version(&config,MBEDTLS_SSL_VERSION_TLS1_3);
            mbedtls_ssl_conf_max_tls_version(&config,MBEDTLS_SSL_VERSION_TLS1_3);
            mbedtls_ssl_conf_tls13_key_exchange_modes(&config,MBEDTLS_SSL_TLS1_3_KEY_EXCHANGE_MODE_PSK_EPHEMERAL);
            // Certificate authentication is not used: only returning players authenticate with private keys.
            mbedtls_ssl_conf_authmode(&config,MBEDTLS_SSL_VERIFY_NONE);
#if defined(MBEDTLS_SSL_EARLY_DATA)
            mbedtls_ssl_conf_early_data(&config,MBEDTLS_SSL_EARLY_DATA_DISABLED);
#endif
            if(server){
                mbedtls_ssl_conf_psk_cb(&config,SelectPsk,this);
#if defined(MBEDTLS_SSL_SESSION_TICKETS)
                mbedtls_ssl_conf_new_session_tickets(&config,0);
#endif
            }else{
                const auto& credential=owner->join.credential;
                enrolling=owner->join.newPlayer;
                identity=credential.identity;identitySelected=true;
                const auto openKey=reinterpret_cast<const unsigned char*>(OpenLabel.data());
                const auto openId=reinterpret_cast<const unsigned char*>(OpenId.data());
                if(mbedtls_ssl_conf_psk(&config,enrolling?openKey:credential.key.data(),enrolling?OpenLabel.size():credential.key.size(),
                    enrolling?openId:identity.data(),enrolling?OpenId.size():identity.size())!=0)
                    throw Failure{Reason::CryptoFailure};
#if defined(MBEDTLS_SSL_SESSION_TICKETS)
                mbedtls_ssl_conf_session_tickets(&config,MBEDTLS_SSL_SESSION_TICKETS_DISABLED);
#endif
            }
            if(mbedtls_ssl_setup(&ssl,&config)!=0)throw Failure{Reason::CryptoFailure};
            mbedtls_ssl_set_bio(&ssl,&socket.value,Send,Receive,nullptr);
        }
        void Queue(MessageType type,std::uint64_t revision=0,std::string_view payload={},std::optional<std::uint64_t> day={}){
            auto bytes=wire::Encode({type,owner->role,owner->LocalAdapter(),revision},payload);
            // Never replace the front buffer: WANT_WRITE must retry identical bytes/length.
            if(type==MessageType::World){
                auto queued=std::find_if(output.rbegin(),output.rend(),[&](const Outbound& item){return &item!=&output.front()&&item.type==MessageType::World;});
                // Preserve the last snapshot of every distinct day. Only this
                // connection may be dropped if its bounded queue fills up.
                if(queued!=output.rend()&&queued->day==day){*queued={std::move(bytes),0,type,0,day};return;}
                if(output.size()>=20){backlogFull=true;return;}
            }
            if(output.size()>=20)throw Failure{Reason::SlowPeer};
            if(output.empty())lastWrite=Clock::now();
            output.push_back({std::move(bytes),0,type,
                type==MessageType::ActionRequest||type==MessageType::ActionReceipt?revision:0,day});
        }
        bool CanQueueAction()const{
            return std::count_if(output.begin(),output.end(),[](const Outbound& item){
                return item.type==MessageType::ActionRequest||item.type==MessageType::ActionReceipt;
            })<static_cast<std::ptrdiff_t>(MaxPendingActions) && output.size()<19;
        }
        Reason HandleAction(const wire::Header& h,std::string_view payload){
            if(!ready || h.adapter!=adapter)return Reason::MalformedFrame;
            if(!h.revision || h.revision>MaxExactRequestId)return Reason::InvalidRequestId;
            if(payload.size()<owner->session.size())return Reason::InvalidSession;
            if(!std::equal(owner->session.begin(),owner->session.end(),reinterpret_cast<const unsigned char*>(payload.data())))return Reason::InvalidSession;
            auto json=payload.substr(owner->session.size());
            if(json.empty() || json.size()>MaxActionBytes)return Reason::OversizedFrame;
            if(!wire::ValidUtf8(json))return Reason::MalformedFrame;
            if(owner->role==Role::Host){
                if(h.revision<=receivedRequest)return Reason::StaleRequestId;
                auto now=Clock::now();
                if(now-actionWindow>=std::chrono::seconds(1)){actionWindow=now;actionCount=0;}
                // Wire allowance covers two locally admitted 8-action batches
                // crossing differently aligned one-second windows.
                if(actionCount>=16)return Reason::RateLimited;
                auto reason=owner->AcceptRequest(*this,h.revision,json);
                if(reason==Reason::None){++actionCount;receivedRequest=h.revision;}
                return reason;
            }
            return owner->AcceptReceipt(*this,h.revision,json);
        }
        Reason HandleFrame(){
            wire::Header h{};auto error=wire::Decode(body,h);if(error!=Reason::None)return error;
            auto payload=std::string_view(reinterpret_cast<const char*>(body.data()+wire::HeaderBytes),body.size()-wire::HeaderBytes);
            if(h.type==MessageType::VoiceGrant||h.type==MessageType::Voice)return HandleVoice(h,payload);
            if(owner->role==Role::Host){
                if(h.role!=Role::Guest || (h.type!=MessageType::Hello&&h.type!=MessageType::ActionRequest))return Reason::RoleViolation;
                if(h.type==MessageType::ActionRequest)return HandleAction(h,payload);
                if(ready||h.type!=MessageType::Hello||h.revision||!payload.empty())return Reason::MalformedFrame;
                std::array<unsigned char,64> welcome{};
                std::copy(owner->session.begin(),owner->session.end(),welcome.begin());
                if(enrolling){
                    // This worker processes Hellos serially. Claim at most once,
                    // even when multiple clients completed TLS at the same time.
                    auto& slots=owner->host.openSlots;
                    const auto slot=std::find(slots.begin(),slots.end(),true);
                    if(slot==slots.end())return Reason::Capacity;
                    const auto& guest=owner->host.guests[slot-slots.begin()];
                    *slot=false;identity=guest.identity;
                    std::copy(identity.begin(),identity.end(),welcome.begin()+16);
                    std::copy(guest.key.begin(),guest.key.end(),welcome.begin()+32);
                }
                for(const auto& peer:owner->peers)
                    if(peer.get()!=this && peer->authenticated && peer->ready && peer->identity==identity)return Reason::DuplicateIdentity;
                adapter=h.adapter;ready=true;
                Queue(MessageType::Welcome,0,std::string_view(reinterpret_cast<const char*>(welcome.data()),enrolling?welcome.size():owner->session.size()));
                SecureZeroMemory(welcome.data(),welcome.size());
                if(owner->latest)Queue(MessageType::World,owner->latest->revision,owner->latest->json,owner->latest->day);
                owner->UpdateStatus();Event event{EventType::PeerJoined,Reason::None,identity,adapter};event.connectionGeneration=generation;owner->Emit(std::move(event));
            }else{
                if(h.role!=Role::Host)return Reason::RoleViolation;
                if(!ready){
                    if(h.type!=MessageType::Welcome||h.revision||payload.size()!=(enrolling?64:owner->session.size()))return Reason::MalformedFrame;
                    std::copy_n(payload.begin(),owner->session.size(),owner->session.begin());
                    if(enrolling){
                        Credential guest;
                        std::copy_n(payload.begin()+16,16,guest.identity.begin());
                        std::copy_n(payload.begin()+32,32,guest.key.begin());
                        if(!ValidCredential(guest))return Reason::AuthenticationFailed;
                        identity=guest.identity;
                        std::lock_guard lock(owner->mutex);owner->paired=guest;
                    }
                    if(!Nonzero(owner->session))return Reason::InvalidSession;
                    adapter=h.adapter;ready=true;
                    owner->UpdateStatus();Event connected{EventType::Connected,Reason::None,{},adapter};
                    connected.sessionId=owner->session;connected.connectionGeneration=generation;owner->Emit(std::move(connected));
                }else{
                    if(h.type==MessageType::ActionReceipt)return HandleAction(h,payload);
                    if(h.type==MessageType::ActionRequest||h.type==MessageType::Hello||h.type==MessageType::Welcome)return Reason::RoleViolation;
                    if(h.type!=MessageType::World||h.adapter!=adapter||!h.revision||h.revision<=receivedRevision||payload.empty())return Reason::MalformedFrame;
                    if(!wire::ValidUtf8(payload))return Reason::MalformedFrame;
                    Event event{EventType::WorldSnapshot,Reason::None,{},adapter};
                    if(owner->join.worldDay){
                        try{event.worldDay=owner->join.worldDay(payload);}catch(...){return Reason::MalformedFrame;}
                        if(!event.worldDay||(receivedWorldDay&&*event.worldDay<*receivedWorldDay))return Reason::MalformedFrame;
                    }
                    receivedRevision=h.revision;receivedWorldDay=event.worldDay;lastWorld=Clock::now();
                    event.revision=h.revision;event.worldJson=payload;event.sessionId=owner->session;
                    event.connectionGeneration=generation;owner->Emit(std::move(event));
                }
            }
            return Reason::None;
        }
        // A refused TCP connection has exchanged no TLS or game data. Retry
        // only this case and only for the same saved endpoint. The regular
        // worker loop stays responsive to Stop throughout the delay.
        Reason ConnectError(int error){
            const auto next=Clock::now()+std::chrono::milliseconds(750);
            if(error!=WSAECONNREFUSED||!owner->join.waitForSavedHost||next>retryUntil)
                return Reason::SocketFailure;
            closesocket(socket.value);socket.value=INVALID_SOCKET;
            connecting=false;retryAt=next;
            return Reason::None;
        }
        Reason ConnectGuest(){
            retryAt={};started=Clock::now();
            socket.value=::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
            if(socket.value==INVALID_SOCKET)return Reason::SocketFailure;
            Nonblock(socket.value);
            auto address=Address(owner->join.hostAddress,owner->join.port);
            if(connect(socket.value,reinterpret_cast<sockaddr*>(&address),sizeof(address))){
                const int error=WSAGetLastError();
                if(error!=WSAEWOULDBLOCK&&error!=WSAEINPROGRESS)return ConnectError(error);
                connecting=true;
            }
            return Reason::None;
        }
        Reason Advance(){
            auto now=Clock::now();
            if(retryAt!=Clock::time_point{})return now<retryAt?Reason::None:ConnectGuest();
            if(!ready && now-started>owner->HandshakeTimeout())return Reason::Timeout;
            if(backlogFull)return Reason::SlowPeer;
            if(prefixUsed && now-frameStarted>(ready?owner->SendTimeout():owner->HandshakeTimeout()))return Reason::Timeout;
            if(connecting){
                WSAPOLLFD check{socket.value,POLLOUT,0};
                int result=WSAPoll(&check,1,0);
                if(result<0)return Reason::SocketFailure;
                if(!result)return Reason::None;
                int error=0,size=sizeof(error);
                if(getsockopt(socket.value,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&error),&size))return Reason::SocketFailure;
                if(error)return ConnectError(error);
                connecting=false;
            }
            if(!authenticated){
                int result=mbedtls_ssl_handshake(&ssl);
                if(Again(result))return Reason::None;
                if(result!=0 || !identitySelected || std::strcmp(mbedtls_ssl_get_version(&ssl),"TLSv1.3")!=0)return Reason::AuthenticationFailed;
                authenticated=true;
                if(owner->role==Role::Guest)Queue(MessageType::Hello);
            }
            // Bounded work per peer per tick; WANT_WRITE retains the exact same buffer/length.
            for(int budget=0;budget<8 && !output.empty() && !owner->stop.load();++budget){
                auto& frame=output.front();auto count=std::min<std::size_t>(4096,frame.bytes.size()-frame.offset);
                int result=mbedtls_ssl_write(&ssl,frame.bytes.data()+frame.offset,count);
                if(Again(result))break;
                if(result<=0)return Reason::PeerClosed;
                frame.offset+=result;lastWrite=now;
                if(frame.offset==frame.bytes.size()){
                    if(frame.type==MessageType::ActionReceipt)owner->CompleteReceipt(identity,generation,frame.requestId);
                    if(enrolling&&frame.type==MessageType::Welcome)SecureZeroMemory(frame.bytes.data(),frame.bytes.size());
                    output.pop_front();
                }
            }
            if(!output.empty() && now-lastWrite>owner->SendTimeout())return Reason::SlowPeer;
            for(int budget=0;budget<20 && !owner->stop.load();++budget){
                unsigned char* destination;std::size_t remaining;
                if(prefixUsed<4){destination=prefix.data()+prefixUsed;remaining=4-prefixUsed;}
                else{destination=body.data()+bodyUsed;remaining=body.size()-bodyUsed;}
                int result=mbedtls_ssl_read(&ssl,destination,std::min<std::size_t>(4096,remaining));
                if(Again(result))break;
                if(result<=0)return Reason::PeerClosed;
                if(prefixUsed<4){
                    if(!prefixUsed)frameStarted=Clock::now();
                    prefixUsed+=result;
                    if(prefixUsed==4){
                        auto length=wire::Read32(prefix.data());
                        if(length>MaxFrameBytes)return Reason::OversizedFrame;
                        if(length<wire::HeaderBytes)return Reason::MalformedFrame;
                        body.assign(length,0);bodyUsed=0;
                    }
                }else{
                    bodyUsed+=result;
                    if(bodyUsed==body.size()){
                        auto error=HandleFrame();if(error!=Reason::None)return error;
                        if(enrolling&&owner->role==Role::Guest){SecureZeroMemory(body.data(),body.size());enrolling=false;}
                        prefixUsed=0;bodyUsed=0;body.clear();
                    }
                }
            }
            // A silent TCP link may have no pending writes or partial frame.
            // Only watch a continuous game feed after its first dated snapshot,
            // and always drain available input before deciding it went quiet.
            if(receivedWorldDay&&now-lastWorld>owner->SendTimeout())return Reason::Timeout;
            return Reason::None;
        }
    };

    std::atomic<bool> stop{false},running{false};
#if defined(STONKS_TRANSPORT_TESTING)
    std::atomic<bool> testPauseIo{false},testIoPaused{false};
    std::atomic<bool> testHoldCommands{false};
#endif
    std::thread thread;
    mutable std::mutex mutex;
    mutable std::condition_variable wake;
    std::deque<QueuedEvent> events,actionEvents,failureEvents;
    std::uint64_t eventSequence=0,nextGeneration=0;
    std::deque<QueuedEvent> worldEvents;std::size_t worldEventBytes=0;
    std::deque<std::shared_ptr<const World>> pending;
    std::shared_ptr<const World> latest;
    std::uint64_t submittedRevision=0;
    SessionId session{};
    std::deque<Command> commands;
    std::set<std::uint64_t> guestOutstanding;
    std::map<RequestKey,PendingRequest> hostPending; // connection lifetime + receipt admission
    std::uint64_t submittedRequest=0;
    Clock::time_point submitWindow=Clock::now();
    unsigned submitCount=0;
    bool overflow=false;
    bool hostListening=false;
    Status status;
    Role role=Role::Guest;
    HostOptions host;
    JoinOptions join;
    std::optional<Credential> paired;
    std::vector<std::unique_ptr<Peer>> peers;
    std::shared_ptr<voice::Channel> channel=std::make_shared<voice::Channel>();
    voice::Routes voiceRoutes{};

    void PumpVoice(){
        if(role==Role::Guest){
            if(peers.empty()||!peers.front()->call)return;
            auto& p=*peers.front();
            if(auto frame=channel->Send(p.call))
                p.SendAudio(p.call,{reinterpret_cast<const char*>(frame->data()),frame->size()});
            return;
        }
        voice::Routes routes;
        {std::lock_guard lock(mutex);routes=voiceRoutes;}
        for(auto& p:peers){
            if(!p->ready)continue;
            voice::Id partner=0,id=0;
            for(const auto& r:routes){
                if(!r.call)continue;
                const auto other=p->generation==r.first?r.second:p->generation==r.second?r.first:0;
                if(other&&std::any_of(peers.begin(),peers.end(),[&](auto& q){return q->ready&&q->generation==other;})){
                    partner=other;id=r.call;break;
                }
            }
            if(p->call==id&&p->partner==partner)continue;
            // Immediately cut routing on revocation. Retry the grant frame
            // after queued gameplay messages drain, even on a slow link.
            if(p->output.size()>=18){p->partner=0;continue;}
            p->call=id;p->partner=partner;
            p->Queue(MessageType::VoiceGrant,id);
        }
    }

    Adapter LocalAdapter()const{return role==Role::Host?host.adapter:join.adapter;}
    auto HandshakeTimeout()const{return role==Role::Host?host.handshakeTimeout:join.handshakeTimeout;}
    auto SendTimeout()const{return role==Role::Host?host.sendTimeout:join.sendTimeout;}
    void Emit(Event event){
        std::lock_guard lock(mutex);
        event.sessionId=session;
        if(role==Role::Guest && (event.type==EventType::Disconnected ||
            event.type==EventType::Error || event.type==EventType::Stopped)){worldEvents.clear();worldEventBytes=0;}
        if(event.type==EventType::WorldSnapshot){
            // Loading can block the engine for longer than512 intraday ticks.
            // Only a validated SAME-day tail may be superseded. Retain every
            // distinct day and keep the original count/byte limits. Assign a
            // new arrival sequence so queued action receipts keep their order.
            const bool replace=event.worldDay&&!worldEvents.empty()&&worldEvents.back().event.worldDay==event.worldDay
                &&worldEvents.back().event.sessionId==event.sessionId&&worldEvents.back().event.connectionGeneration==event.connectionGeneration;
            const auto previous=replace?worldEvents.back().event.worldJson.size():0;
            if((!replace&&worldEvents.size()>=512)||event.worldJson.size()>8*1024*1024-(worldEventBytes-previous)){overflow=true;return;}
            if(replace){worldEventBytes-=previous;worldEvents.pop_back();}
            worldEventBytes+=event.worldJson.size();worldEvents.push_back({++eventSequence,std::move(event)});return;
        }
        if(event.type==EventType::Rejected){
            if(std::any_of(events.begin(),events.end(),[&](const QueuedEvent& e){return e.event.type==event.type&&e.event.reason==event.reason;}))return;
        }
        if(events.size()==MaxPlayerConnections*4){events.pop_front();overflow=true;}
        events.push_back({++eventSequence,std::move(event)});
    }
    void FailureLocked(MessageType type,const Identity& peer,std::uint64_t id,Reason reason,std::uint64_t generation){
        Event event{EventType::ActionFailed,reason,peer};event.sessionId=session;
        event.requestId=id;event.messageType=type;event.connectionGeneration=generation;
        // API admission reserves one failure slot for every queued outbound action.
        failureEvents.push_back({++eventSequence,std::move(event)});
    }
    Reason AcceptRequest(Peer& peer,std::uint64_t id,std::string_view json){
        std::lock_guard lock(mutex);
        const auto count=std::count_if(hostPending.begin(),hostPending.end(),[&](const auto& item){return item.first.first==peer.identity;});
        if(count>=static_cast<std::ptrdiff_t>(MaxPendingActions)||hostPending.size()>=MaxPlayerConnections*4||actionEvents.size()>=MaxPlayerConnections*4)return Reason::QueuePressure;
        Event event{EventType::ActionRequest,Reason::None,peer.identity,peer.adapter};
        event.sessionId=session;event.requestId=id;event.connectionGeneration=peer.generation;event.messageType=MessageType::ActionRequest;event.actionJson=json;
        actionEvents.push_back({++eventSequence,std::move(event)});
        hostPending.emplace(RequestKey{peer.identity,id},PendingRequest{peer.generation,false});return Reason::None;
    }
    Reason AcceptReceipt(Peer& peer,std::uint64_t id,std::string_view json){
        std::lock_guard lock(mutex);
        if(!guestOutstanding.contains(id))return Reason::InvalidRequestId;
        if(actionEvents.size()>=64)return Reason::QueuePressure;
        Event event{EventType::ActionReceipt,Reason::None,peer.identity,peer.adapter};
        event.sessionId=session;event.requestId=id;event.connectionGeneration=peer.generation;event.messageType=MessageType::ActionReceipt;event.actionJson=json;
        actionEvents.push_back({++eventSequence,std::move(event)});guestOutstanding.erase(id);return Reason::None;
    }
    void CompleteReceipt(const Identity& peer,std::uint64_t generation,std::uint64_t id){
        std::lock_guard lock(mutex);auto it=hostPending.find(RequestKey{peer,id});
        if(it!=hostPending.end()&&it->second.generation==generation)hostPending.erase(it);
    }
    void FailPeer(Peer& peer,Reason reason){
        std::lock_guard lock(mutex);
        if(role==Role::Guest){
            for(auto id:guestOutstanding)FailureLocked(MessageType::ActionRequest,peer.identity,id,reason,peer.generation);
            guestOutstanding.clear();commands.clear();
        }else{
            // An unauthenticated or duplicate connection must not cancel the real
            // connection's actions merely by presenting its public PSK identity.
            if(!peer.ready)return;
            for(auto it=hostPending.begin();it!=hostPending.end();){
                if(it->first.first!=peer.identity||it->second.generation!=peer.generation){++it;continue;}
                if(it->second.queued)FailureLocked(MessageType::ActionReceipt,peer.identity,it->first.second,reason,peer.generation);
                it=hostPending.erase(it);
            }
            std::erase_if(commands,[&](const Command& c){return c.peer==peer.identity&&c.generation==peer.generation;});
        }
    }
    void DrainCommands(){
        std::lock_guard lock(mutex);
        for(auto it=commands.begin();it!=commands.end();){
            auto peer=std::find_if(peers.begin(),peers.end(),[&](const auto& p){return p->ready&&(role==Role::Guest||(p->identity==it->peer&&p->generation==it->generation));});
            if(peer==peers.end()){++it;continue;}
            if(!(*peer)->CanQueueAction()){++it;continue;}
            std::string body(reinterpret_cast<const char*>(session.data()),session.size());body+=it->json;
            (*peer)->Queue(it->type,it->requestId,body);it=commands.erase(it);
        }
    }
    void UpdateStatus(){
        std::lock_guard lock(mutex);status.peers.clear();
        for(const auto& p:peers)if(p->ready)status.peers.push_back({p->identity,p->adapter,p->generation});
        status.ready=role==Role::Host?hostListening:!status.peers.empty();status.sessionId=session;
    }
    void Run(){
        bool winsock=false;
        try{
            WSADATA data{};if(WSAStartup(MAKEWORD(2,2),&data))throw Failure{Reason::SocketFailure};winsock=true;
            if(psa_crypto_init()!=PSA_SUCCESS)throw Failure{Reason::CryptoFailure};
            Socket listener;
            if(role==Role::Host){
                if(host.savedSession)session=*host.savedSession;
                else if(BCryptGenRandom(nullptr,session.data(),static_cast<ULONG>(session.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0||!Nonzero(session))throw Failure{Reason::CryptoFailure};
                listener.value=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
                if(listener.value==INVALID_SOCKET)throw Failure{Reason::SocketFailure};
                int exclusive=1;setsockopt(listener.value,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<char*>(&exclusive),sizeof(exclusive));
                auto address=Address(ListenAddress(host.listenScope),host.port);
                if(bind(listener.value,reinterpret_cast<sockaddr*>(&address),sizeof(address))||listen(listener.value,static_cast<int>(MaxPlayerConnections)))throw Failure{Reason::SocketFailure};
                Nonblock(listener.value);int size=sizeof(address);
                if(getsockname(listener.value,reinterpret_cast<sockaddr*>(&address),&size))throw Failure{Reason::SocketFailure};
                {std::lock_guard lock(mutex);status.port=ntohs(address.sin_port);}
                hostListening=true;UpdateStatus();Event event{EventType::Listening};event.port=ntohs(address.sin_port);Emit(std::move(event));
            }else{
                auto peer=std::make_unique<Peer>(this);
                if(auto reason=peer->ConnectGuest();reason!=Reason::None)throw Failure{reason};
                peer->Configure();peers.push_back(std::move(peer));
            }
            while(!stop.load()){
#if defined(STONKS_TRANSPORT_TESTING)
                if(testPauseIo.load()){
                    testIoPaused.store(true);
                    std::unique_lock lock(mutex);wake.wait_for(lock,std::chrono::milliseconds(5));continue;
                }
                testIoPaused.store(false);
#endif
                std::shared_ptr<const World> publication;
                {std::lock_guard lock(mutex);
                    if(!pending.empty()){publication=std::move(pending.front());pending.pop_front();}}
                if(publication){
                    latest=std::move(publication);
                    for(auto& peer:peers)if(peer->ready)peer->Queue(MessageType::World,latest->revision,latest->json,latest->day);
                }
#if defined(STONKS_TRANSPORT_TESTING)
                if(!testHoldCommands.load())
#endif
                DrainCommands();
                PumpVoice();
                if(role==Role::Host){
                    for(int i=0;i<2&&!stop.load();++i){
                        SOCKET accepted=accept(listener.value,nullptr,nullptr);
                        if(accepted==INVALID_SOCKET){if(WSAGetLastError()!=WSAEWOULDBLOCK)throw Failure{Reason::SocketFailure};break;}
                        if(peers.size()>=MaxPlayerConnections){closesocket(accepted);Emit({EventType::Rejected,Reason::Capacity});continue;}
                        auto peer=std::make_unique<Peer>(this);peer->socket.value=accepted;Nonblock(accepted);peer->Configure();peers.push_back(std::move(peer));
                    }
                }
                for(auto it=peers.begin();it!=peers.end()&&!stop.load();){
                    auto reason=(*it)->Advance();
                    if(reason==Reason::None){++it;continue;}
                    auto& p=**it;
                    FailPeer(p,reason);
                    Event event{p.ready?EventType::Disconnected:(role==Role::Host?EventType::Rejected:EventType::Error),reason,p.authenticated?p.identity:Identity{},p.adapter};
                    event.connectionGeneration=p.generation;Emit(std::move(event));
                    it=peers.erase(it);UpdateStatus();
                    if(role==Role::Guest)stop.store(true);
                }
                std::unique_lock lock(mutex);
                wake.wait_for(lock,std::chrono::milliseconds(5),[&]{return stop.load()||!pending.empty();});
            }
            for(auto& p:peers){
                FailPeer(*p,Reason::LocalStop);
                if(p->authenticated)mbedtls_ssl_close_notify(&p->ssl); // single best-effort nonblocking notification
                shutdown(p->socket.value,SD_BOTH);
            }
            peers.clear();UpdateStatus();
        }catch(const Failure& failure){for(auto& p:peers)FailPeer(*p,failure.reason);Emit({EventType::Error,failure.reason});peers.clear();hostListening=false;UpdateStatus();}
        catch(...){for(auto& p:peers)FailPeer(*p,Reason::QueuePressure);Emit({EventType::Error,Reason::QueuePressure});peers.clear();hostListening=false;UpdateStatus();}
        channel->Grant(0);
        // Peer TLS contexts are gone before wiping their configured PSKs.
        // Do not retain credentials in a stopped worker until its next Start/destruction.
        for(auto& credential:host.guests)SecureZeroMemory(credential.key.data(),credential.key.size());
        host.guests.clear();
        SecureZeroMemory(join.credential.key.data(),join.credential.key.size());
        if(winsock)WSACleanup();
        {std::lock_guard lock(mutex);pending.clear();latest.reset();paired.reset();commands.clear();status.ready=false;status.sessionId.fill(0);status.running=false;processWorker.store(false);running.store(false);}
        Emit({EventType::Stopped,Reason::LocalStop});
        wake.notify_all();
    }
};

SessionWorker::SessionWorker():impl_(std::make_shared<Impl>()){}
SessionWorker::~SessionWorker(){Stop();if(impl_->thread.joinable())impl_->thread.join();}
namespace {
bool HostValid(const HostOptions& o){
    if(o.savedSession&&!Nonzero(*o.savedSession))return false;
    if(!ListenAddress(o.listenScope)||!wire::ValidAdapter(o.adapter)||o.guests.empty()||o.guests.size()>MaxPlayerConnections||!ValidTimeout(o.handshakeTimeout)||!ValidTimeout(o.sendTimeout))return false;
    if(std::any_of(o.openSlots.begin()+o.guests.size(),o.openSlots.end(),[](bool open){return open;}))return false;
    for(std::size_t i=0;i<o.guests.size();++i){
        if(!ValidCredential(o.guests[i]))return false;
        for(std::size_t j=0;j<i;++j)if(o.guests[i].identity==o.guests[j].identity||EqualKey(o.guests[i],o.guests[j]))return false;
    }
    return true;
}
}
bool SessionWorker::StartHost(HostOptions options,Reason* failure){
    if(failure)*failure=Reason::None;
    if(impl_->running.load()){if(failure)*failure=Reason::ProcessWorkerBusy;return false;}
    if(!HostValid(options)){if(failure)*failure=Reason::InvalidConfiguration;return false;}
    {std::lock_guard lock(impl_->mutex);if(!impl_->actionEvents.empty()||!impl_->failureEvents.empty()){if(failure)*failure=Reason::QueuePressure;return false;}}
    bool expected=false;if(!processWorker.compare_exchange_strong(expected,true)){if(failure)*failure=Reason::ProcessWorkerBusy;return false;}
    if(impl_->thread.joinable())impl_->thread.join();
    try{
        impl_=std::make_shared<Impl>();impl_->role=Role::Host;impl_->host=std::move(options);impl_->status.role=Role::Host;impl_->status.running=true;impl_->running.store(true);
        impl_->thread=std::thread([state=impl_]{state->Run();});
    }catch(...){impl_->host.guests.clear();SecureZeroMemory(impl_->join.credential.key.data(),impl_->join.credential.key.size());impl_->running=false;processWorker=false;if(failure)*failure=Reason::QueuePressure;return false;}return true;
}
std::optional<Credential> SessionWorker::TakePairedCredential(){
    std::lock_guard lock(impl_->mutex);
    auto result=impl_->paired;impl_->paired.reset();return result;
}
bool SessionWorker::Join(JoinOptions options,Reason* failure){
    if(failure)*failure=Reason::None;
    if(impl_->running.load()){if(failure)*failure=Reason::ProcessWorkerBusy;return false;}
    if(!ValidAddress(options.hostAddress)||!options.port||!wire::ValidAdapter(options.adapter)||(options.newPlayer?(options.waitForSavedHost||Nonzero(options.credential.identity)||Nonzero(options.credential.key)):!ValidCredential(options.credential))||!ValidTimeout(options.handshakeTimeout)||!ValidTimeout(options.sendTimeout)){
        if(failure)*failure=Reason::InvalidConfiguration;return false;
    }
    {std::lock_guard lock(impl_->mutex);if(!impl_->actionEvents.empty()||!impl_->failureEvents.empty()){if(failure)*failure=Reason::QueuePressure;return false;}}
    bool expected=false;if(!processWorker.compare_exchange_strong(expected,true)){if(failure)*failure=Reason::ProcessWorkerBusy;return false;}
    if(impl_->thread.joinable())impl_->thread.join();
    try{
        impl_=std::make_shared<Impl>();impl_->role=Role::Guest;impl_->join=std::move(options);impl_->status.role=Role::Guest;impl_->status.running=true;impl_->running.store(true);
        impl_->thread=std::thread([state=impl_]{state->Run();});
    }catch(...){impl_->host.guests.clear();SecureZeroMemory(impl_->join.credential.key.data(),impl_->join.credential.key.size());impl_->running=false;processWorker=false;if(failure)*failure=Reason::QueuePressure;return false;}return true;
}
void SessionWorker::SetVoiceRoutes(const SessionId& session,const voice::Routes& routes){
    std::lock_guard lock(impl_->mutex);
    if(impl_->role==Role::Host&&impl_->status.ready&&impl_->status.sessionId==session)
        impl_->voiceRoutes=routes;
}
std::shared_ptr<voice::Channel> SessionWorker::GuestVoice()const{
    return impl_->role==Role::Guest?impl_->channel:nullptr;
}
PublishResult SessionWorker::PublishWorld(std::uint64_t revision,std::string json,std::optional<std::uint64_t> day){
    if(!impl_->running.load()||impl_->stop.load())return PublishResult::Stopped;
    if(impl_->role!=Role::Host)return PublishResult::NotHost;
    if(!revision||json.empty()||json.size()>MaxWorldBytes||!wire::ValidUtf8(json))return PublishResult::InvalidPayload;
    std::lock_guard lock(impl_->mutex);
    if(revision<=impl_->submittedRevision)return PublishResult::StaleRevision;
    auto publication=std::make_shared<Impl::World>(Impl::World{revision,std::move(json),day});
    auto& backlog=impl_->pending;
    if(!backlog.empty()&&backlog.back()->day==day)backlog.back()=std::move(publication);
    else{
        if(backlog.size()>=20)return PublishResult::QueueFull;
        backlog.push_back(std::move(publication));
    }
    impl_->submittedRevision=revision;impl_->wake.notify_all();return PublishResult::Queued;
}
ActionResult SessionWorker::SubmitGuestAction(const SessionId& session,std::uint64_t id,std::string json){
    if(!impl_->running.load()||impl_->stop.load())return ActionResult::Stopped;
    if(impl_->role!=Role::Guest)return ActionResult::NotGuest;
    if(!id||id>MaxExactRequestId)return ActionResult::InvalidRequestId;
    if(json.empty()||json.size()>MaxActionBytes||!wire::ValidUtf8(json))return ActionResult::InvalidPayload;
    std::lock_guard lock(impl_->mutex);
    if(!impl_->status.ready)return ActionResult::NotConnected;
    if(session!=impl_->status.sessionId)return ActionResult::InvalidSession;
    if(id<=impl_->submittedRequest)return ActionResult::StaleRequestId;
    if(impl_->guestOutstanding.size()+impl_->actionEvents.size()+impl_->failureEvents.size()>=MaxPendingActions)return ActionResult::QueueFull;
    auto now=Clock::now();
    if(now-impl_->submitWindow>=std::chrono::seconds(1)){impl_->submitWindow=now;impl_->submitCount=0;}
    if(impl_->submitCount>=8)return ActionResult::RateLimited;
    impl_->commands.push_back({MessageType::ActionRequest,{},id,std::move(json)});
    impl_->guestOutstanding.insert(id);impl_->submittedRequest=id;++impl_->submitCount;
    impl_->wake.notify_all();return ActionResult::Queued;
}
ActionResult SessionWorker::SendActionReceipt(const SessionId& session,const Identity& target,std::uint64_t generation,std::uint64_t id,std::string json){
    if(!impl_->running.load()||impl_->stop.load())return ActionResult::Stopped;
    if(impl_->role!=Role::Host)return ActionResult::NotHost;
    if(!id||id>MaxExactRequestId)return ActionResult::InvalidRequestId;
    if(json.empty()||json.size()>MaxActionBytes||!wire::ValidUtf8(json))return ActionResult::InvalidPayload;
    std::lock_guard lock(impl_->mutex);
    if(!impl_->status.ready)return ActionResult::NotConnected;
    if(session!=impl_->status.sessionId)return ActionResult::InvalidSession;
    if(std::none_of(impl_->status.peers.begin(),impl_->status.peers.end(),[&](const PeerStatus& p){return p.identity==target;}))return ActionResult::NotConnected;
    if(!generation||std::none_of(impl_->status.peers.begin(),impl_->status.peers.end(),[&](const PeerStatus& p){return p.identity==target&&p.connectionGeneration==generation;}))return ActionResult::StaleConnection;
    auto pending=impl_->hostPending.find(Impl::RequestKey{target,id});
    if(pending==impl_->hostPending.end()||pending->second.generation!=generation||pending->second.queued)return ActionResult::UnknownRequest;
    auto queued=std::count_if(impl_->hostPending.begin(),impl_->hostPending.end(),[](const auto& p){return p.second.queued;});
    if(queued>=static_cast<std::ptrdiff_t>(MaxPendingReceipts)||impl_->failureEvents.size()+queued>=MaxPlayerConnections*4)return ActionResult::QueueFull;
    impl_->commands.push_back({MessageType::ActionReceipt,target,id,std::move(json),generation});pending->second.queued=true;
    impl_->wake.notify_all();return ActionResult::Queued;
}
std::vector<Event> SessionWorker::Poll(std::size_t maximum){
    maximum=std::min<std::size_t>(maximum,64);std::vector<Event> result;if(!maximum)return result;
    std::lock_guard lock(impl_->mutex);
    if(impl_->overflow){result.push_back({EventType::QueueOverflow,Reason::QueuePressure});impl_->overflow=false;}
    while(result.size()<maximum){
        std::deque<Impl::QueuedEvent>* selected=nullptr;
        for(auto* queue:{&impl_->events,&impl_->actionEvents,&impl_->failureEvents,&impl_->worldEvents})
            if(!queue->empty()&&(!selected||queue->front().sequence<selected->front().sequence))selected=queue;
        if(!selected)break;
        if(selected==&impl_->worldEvents)impl_->worldEventBytes-=selected->front().event.worldJson.size();
        result.push_back(std::move(selected->front().event));selected->pop_front();
    }

    return result;
}
Status SessionWorker::GetStatus()const{std::lock_guard lock(impl_->mutex);return impl_->status;}
void SessionWorker::Stop()noexcept{impl_->stop.store(true);impl_->wake.notify_all();}
bool SessionWorker::IsStopped()const noexcept{return !impl_->running.load();}
bool SessionWorker::WaitStopped(std::chrono::milliseconds timeout)const{
    std::unique_lock lock(impl_->mutex);return impl_->wake.wait_for(lock,timeout,[&]{return !impl_->running.load();});
}
const char* EventName(EventType t)noexcept{
    switch(t){
#define E(x) case EventType::x:return #x;
    E(Listening) E(Connected) E(PeerJoined) E(WorldSnapshot) E(Disconnected) E(Rejected) E(QueueOverflow) E(Error) E(Stopped) E(ActionRequest) E(ActionReceipt) E(ActionFailed)
#undef E
    }return "Unknown";
}
const char* ReasonName(Reason r)noexcept{
    switch(r){
#define R(x) case Reason::x:return #x;
    R(None) R(InvalidConfiguration) R(ProcessWorkerBusy) R(SocketFailure) R(CryptoFailure) R(AuthenticationFailed) R(Timeout) R(ProtocolMismatch) R(MalformedFrame) R(OversizedFrame) R(RoleViolation) R(DuplicateIdentity) R(Capacity) R(SlowPeer) R(PeerClosed) R(LocalStop) R(QueuePressure) R(InvalidSession) R(InvalidRequestId) R(StaleRequestId) R(RateLimited)
#undef R
    }return "Unknown";
}
const char* ActionResultName(ActionResult result)noexcept{
    switch(result){
#define A(x) case ActionResult::x:return #x;
    A(Queued) A(NotGuest) A(NotHost) A(Stopped) A(NotConnected) A(InvalidSession) A(InvalidRequestId) A(InvalidPayload) A(StaleRequestId) A(UnknownRequest) A(QueueFull) A(RateLimited) A(StaleConnection)
#undef A
    }return "Unknown";
}
}
