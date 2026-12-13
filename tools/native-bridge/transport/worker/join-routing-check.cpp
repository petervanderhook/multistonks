// Exercises the production frame/event handlers in-process. No socket, TLS
// handshake, engine call, native profile or game process is started by this test.
#define STONKS_TRANSPORT_TESTING
#include "session-worker.cpp"
#include "../../src/telephone-codec.hpp"
#include <iostream>
#include <charconv>
#include <stdexcept>

namespace stonks::transport {
struct WorkerActionInspector {
    static unsigned Run() {
        unsigned checks=0;
        const auto check=[&](bool ok,const char* label) {
            ++checks;if(!ok)throw std::runtime_error(label);
        };
        SessionWorker worker;
        auto& state=*worker.impl_;
        state.role=Role::Guest;state.status.role=Role::Guest;
        state.running=true;state.status.running=true;
        state.join.credential.identity[0]=7;
        auto peer=std::make_unique<SessionWorker::Impl::Peer>(&state);
        peer->identity=state.join.credential.identity;
        peer->identitySelected=true;peer->authenticated=true;
        auto* guest=peer.get();state.peers.push_back(std::move(peer));
        SessionId session{};session[0]=11;
        const auto frame=[&](wire::Header header,std::string_view payload) {
            const auto bytes=wire::Encode(header,payload);
            guest->body.assign(bytes.begin()+4,bytes.end());
            return guest->HandleFrame();
        };
        const auto sessionBytes=[&](const SessionId& value) {
            return std::string(reinterpret_cast<const char*>(value.data()),value.size());
        };
        check(frame({MessageType::Welcome,Role::Host,Adapter::Steam,0},sessionBytes(session))==Reason::None,"welcome accepted");
        auto events=worker.Poll();
        check(events.size()==1&&events[0].type==EventType::Connected,"one connected event");
        check(events[0].sessionId==session,"connected actual welcome session");
        check(events[0].connectionGeneration==guest->generation&&guest->generation!=0,"connected actual generation");
        const auto status=worker.GetStatus();
        check(status.ready&&status.sessionId==session&&status.peers.size()==1,"connected status bound");
        check(status.peers[0].identity==state.join.credential.identity,"connected invite identity");
        check(status.peers[0].connectionGeneration==guest->generation,"connected status generation");
        check(frame({MessageType::Welcome,Role::Host,Adapter::Steam,0},sessionBytes(session))==Reason::RoleViolation,"second welcome rejected");
        check(frame({MessageType::World,Role::Guest,Adapter::Steam,1},"{}") ==Reason::RoleViolation,"guest-origin world rejected");
        check(frame({MessageType::World,Role::Host,Adapter::Gog,1},"{}") ==Reason::MalformedFrame,"adapter change rejected");
        check(frame({MessageType::World,Role::Host,Adapter::Steam,0},"{}") ==Reason::MalformedFrame,"zero revision rejected");
        check(frame({MessageType::World,Role::Host,Adapter::Steam,1},"{}") ==Reason::None,"first snapshot accepted");
        check(frame({MessageType::World,Role::Host,Adapter::Steam,2},"{\"sequence\":2}") ==Reason::None,"newest snapshot accepted");
        events=worker.Poll();
        check(events.size()==2&&events[0].type==EventType::WorldSnapshot&&events[0].revision==1
            &&events[1].type==EventType::WorldSnapshot&&events[1].revision==2,"worker retains ordered snapshots for native day delivery");
        check(events[0].sessionId==session&&events[0].connectionGeneration==guest->generation,"snapshot actual context");
        check(frame({MessageType::World,Role::Host,Adapter::Steam,2},"{}") ==Reason::MalformedFrame,"duplicate revision rejected");
        check(frame({MessageType::World,Role::Host,Adapter::Steam,1},"{}") ==Reason::MalformedFrame,"older revision rejected");
        check(frame({MessageType::World,Role::Host,Adapter::Steam,3},std::string("x\0y",3))==Reason::MalformedFrame,"snapshot nul rejected");
        check(guest->receivedRevision==2,"invalid snapshot does not advance watermark");
        check(worker.SubmitGuestAction(session,1,"{\"kind\":\"actor_bootstrap\"}")==ActionResult::Queued,"bootstrap request admitted");
        auto otherSession=session;otherSession[1]=1;
        check(frame({MessageType::ActionReceipt,Role::Host,Adapter::Steam,1},sessionBytes(otherSession)+"{}") ==Reason::InvalidSession,"wrong receipt session rejected");
        check(state.guestOutstanding.contains(1),"wrong session retains outstanding request");
        check(frame({MessageType::ActionReceipt,Role::Host,Adapter::Steam,2},sessionBytes(session)+"{}") ==Reason::InvalidRequestId,"unsolicited receipt rejected");
        check(frame({MessageType::ActionReceipt,Role::Host,Adapter::Steam,1},sessionBytes(session)+"{}") ==Reason::None,"requested receipt accepted");
        events=worker.Poll();
        check(events.size()==1&&events[0].type==EventType::ActionReceipt,"receipt delivered once");
        check(events[0].peer==state.join.credential.identity&&events[0].requestId==1,"receipt local authenticated invite identity");
        check(events[0].sessionId==session&&events[0].connectionGeneration==guest->generation,"receipt exact connection context");
        check(frame({MessageType::ActionReceipt,Role::Host,Adapter::Steam,1},sessionBytes(session)+"{}") ==Reason::InvalidRequestId,"replayed receipt rejected");
        check(worker.Poll().empty(),"replay emitted no event");
        check(frame({MessageType::World,Role::Host,Adapter::Steam,3},"{}") ==Reason::None,"snapshot before disconnect accepted");
        check(frame({MessageType::VoiceGrant,Role::Host,Adapter::Steam,83},{})==Reason::None,"authenticated grant");
        check(frame({MessageType::Voice,Role::Host,Adapter::Steam,83},std::string(160,'x'))==Reason::None,"guest gets phone data");
        check(!state.channel->Play(83),"first packet buffered");
        check(frame({MessageType::Voice,Role::Host,Adapter::Steam,83},std::string(160,'y'))==Reason::None,"guest gets second frame");
        auto firstAudio=state.channel->Play(83);
        check(firstAudio&&(*firstAudio)[0]=='x',"play current audio in order");
        state.channel->Record(83,{});
        check(frame({MessageType::VoiceGrant,Role::Host,Adapter::Steam,0},{})==Reason::None,"end grant");
        check(!state.channel->Live(83)&&!state.channel->Send(83)&&!state.channel->Play(83),"hangup scrubs outgoing queue");
        Event disconnected{EventType::Disconnected,Reason::PeerClosed};
        disconnected.connectionGeneration=guest->generation;state.Emit(disconnected);
        events=worker.Poll();
        check(events.size()==1&&events[0].type==EventType::Disconnected,"disconnect discards coalesced snapshot");
        check(events[0].sessionId==session&&events[0].connectionGeneration==guest->generation,"disconnect exact context");
        check(worker.SubmitGuestAction(session,2,"{}")==ActionResult::Queued,"second action admitted");
        state.FailPeer(*guest,Reason::PeerClosed);
        events=worker.Poll();
        check(events.size()==1&&events[0].type==EventType::ActionFailed&&events[0].requestId==2,"disconnect fails outstanding action");
        check(events[0].sessionId==session&&events[0].connectionGeneration==guest->generation,"failure exact context");
        check(state.guestOutstanding.empty()&&state.commands.empty(),"disconnect clears old action work");
        state.peers.clear();state.UpdateStatus();
        check(!worker.GetStatus().ready&&worker.GetStatus().peers.empty(),"removed connection not ready");
        check(worker.SubmitGuestAction(session,3,"{}")==ActionResult::NotConnected,"cannot submit after disconnect");
        state.running=false;state.status.running=false;

        // Actual decoder/Emit/Poll path: a long native load can receive many
        // ticks, but only its newest tick per day needs application. Receipts
        // retain arrival order, and distinct days/byte bounds are preserved.
        SessionWorker buffered;auto& b=*buffered.impl_;b.role=Role::Guest;b.session=session;
        b.join.worldDay=+[](std::string_view text)->std::optional<std::uint64_t>{
            std::uint64_t day=0;const auto result=std::from_chars(text.data(),text.data()+text.size(),day);
            if(result.ec!=std::errc{}||result.ptr!=text.data()+text.size())return {};return day;
        };
        auto bp=std::make_unique<SessionWorker::Impl::Peer>(&b);bp->ready=true;bp->authenticated=true;bp->adapter=Adapter::Steam;
        auto* bg=bp.get();b.peers.push_back(std::move(bp));
        const auto tick=[&](std::uint64_t revision,std::string_view payload){const auto bytes=wire::Encode({MessageType::World,Role::Host,Adapter::Steam,revision},payload);bg->body.assign(bytes.begin()+4,bytes.end());return bg->HandleFrame();};
        for(std::uint64_t i=1;i<=700;++i)check(tick(i,"100")==Reason::None,"validated intraday tick accepted");
        check(b.worldEvents.size()==1&&!b.overflow,"700 ticks do not overflow while engine cannot poll");
        b.guestOutstanding.insert(77);check(b.AcceptReceipt(*bg,77,"{}")==Reason::None,"receipt admitted while engine cannot poll");
        check(tick(701,"100")==Reason::None&&tick(702,"101")==Reason::None,"same-day tail and next boundary accepted");
        events=buffered.Poll();check(events.size()==3&&events[0].type==EventType::ActionReceipt&&events[0].requestId==77&&events[1].revision==701&&events[2].revision==702,"coalesced tick keeps receipt arrival ordering and next day");
        check(tick(703,"100")==Reason::MalformedFrame,"day regression denied before watermark advance");
        check(tick(703,"bad")==Reason::MalformedFrame&&bg->receivedRevision==702,"invalid day never replaces valid queued data");
        for(std::uint64_t i=0;i<512;++i)check(tick(703+i,std::to_string(102+i))==Reason::None,"distinct queued day retained");
        check(b.worldEvents.size()==512&&!b.overflow,"512 distinct day capacity retained");
        check(tick(1215,"613")==Reason::None&&b.worldEvents.size()==512&&!b.overflow,"full queue may replace only its same-day tail");
        check(tick(1216,"614")==Reason::None&&b.overflow,"distinct day overflow still fails closed");
        events=buffered.Poll();check(!events.empty()&&events[0].type==EventType::QueueOverflow,"bounded overflow remains observable");

        // A stalled socket may span several midnight boundaries. Keep its
        // in-flight TLS buffer intact and the final tick of each queued day.
        {
            SessionWorker sender;auto& server=*sender.impl_;
            server.role=Role::Host;server.running=true;
            for(unsigned i=1;i<=120;++i)
                check(sender.PublishWorld(i,"{}",1+(i-1)/40)==PublishResult::Queued,"publish dated tick");
            check(server.pending.size()==3&&server.pending.front()->revision==40
                &&server.pending.back()->revision==120,"host mailbox retains distinct days");
            SessionWorker::Impl::Peer slow(&server),healthy(&server);
            slow.Queue(MessageType::World,1,"first",1);
            slow.output.front().offset=3;
            const auto original=slow.output.front().bytes;
            for(const auto& w:server.pending)
                slow.Queue(MessageType::World,w->revision,w->json,w->day);
            slow.Queue(MessageType::World,121,"last",3);
            check(slow.output.size()==4&&slow.output[0].offset==3&&slow.output.front().bytes==original,
                "TLS retry frame survives coalescing");
            check(slow.output[1].day==1&&slow.output[2].day==2&&slow.output[3].day==3
                &&slow.output[3].bytes.back()=='t',"last tick of each day stays in order");
            for(unsigned i=4;i<=20;++i)slow.Queue(MessageType::World,121+i,"{}",i);
            healthy.Queue(MessageType::World,142,"{}",21);
            check(slow.output.size()==20&&slow.Advance()==Reason::SlowPeer&&!healthy.backlogFull&&healthy.output.size()==1,
                "only the stalled connection reaches the queue limit");
            server.running=false;
        }
        // Host-side delivery must not route a previous TCP lifetime's pending
        // receipt to another connection that presents the same invite identity.
        SessionWorker host;
        auto& h=*host.impl_;h.role=Role::Host;h.status.role=Role::Host;
        h.running=true;h.status.running=true;h.session=session;h.hostListening=true;
        auto first=std::make_unique<SessionWorker::Impl::Peer>(&h);
        first->ready=true;first->authenticated=true;first->identity[0]=19;
        const auto identity=first->identity;const auto oldGeneration=first->generation;
        h.peers.push_back(std::move(first));h.UpdateStatus();
        check(h.AcceptRequest(*h.peers[0],1,"{}")==Reason::None,"host request pending");
        host.Poll();
        check(host.SendActionReceipt(session,identity,oldGeneration+1,1,"{}")==ActionResult::StaleConnection,"host rejects wrong lifetime receipt");
        check(host.SendActionReceipt(otherSession,identity,oldGeneration,1,"{}")==ActionResult::InvalidSession,"host rejects wrong session receipt");
        auto otherIdentity=identity;otherIdentity[1]=1;
        check(host.SendActionReceipt(session,otherIdentity,oldGeneration,1,"{}")==ActionResult::NotConnected,"host rejects wrong invite receipt");
        check(host.SendActionReceipt(session,identity,oldGeneration,1,"{}")==ActionResult::Queued,"host queues exact receipt");
        h.FailPeer(*h.peers[0],Reason::PeerClosed);h.peers.clear();
        auto replacement=std::make_unique<SessionWorker::Impl::Peer>(&h);
        replacement->ready=true;replacement->authenticated=true;replacement->identity=identity;
        const auto newGeneration=replacement->generation;
        h.peers.push_back(std::move(replacement));h.UpdateStatus();
        check(newGeneration!=oldGeneration,"same worker reconnect changes generation");
        check(host.SendActionReceipt(session,identity,oldGeneration,1,"{}")==ActionResult::StaleConnection,"old receipt cannot target replacement");
        check(host.SendActionReceipt(session,identity,newGeneration,1,"{}")==ActionResult::UnknownRequest,"replacement cannot inherit old pending request");
        check(h.hostPending.empty()&&h.commands.empty(),"old host work removed");
        events=host.Poll();
        check(events.size()==1&&events[0].type==EventType::ActionFailed&&events[0].connectionGeneration==oldGeneration,"old failure retains old generation");
        // Real wire headers and connection generations with no microphone.
        for(unsigned char id:std::array<unsigned char,2>{20,21}){
            auto p=std::make_unique<SessionWorker::Impl::Peer>(&h);
            p->identity[0]=id;p->ready=p->authenticated=true;
            h.peers.push_back(std::move(p));
        }
        auto& caller=*h.peers[0];auto& callee=*h.peers[1];auto& stranger=*h.peers[2];
        h.UpdateStatus();
        voice::Routes calls{};
        calls[0]={caller.generation,callee.generation,83};
        host.SetVoiceRoutes(otherSession,calls);h.PumpVoice();
        check(!caller.call&&!callee.call,"wrong session cannot grant audio");
        host.SetVoiceRoutes(session,calls);h.PumpVoice();
        check(caller.call==83&&callee.call==83&&!stranger.call&&stranger.output.empty(),"grant pair only");
        check(caller.output.size()==1&&callee.output.size()==1,"one grant per endpoint");
        caller.output.clear();callee.output.clear();
        auto audio=[&](auto& p,MessageType type,unsigned call,unsigned size){
            auto bytes=wire::Encode({type,Role::Guest,p.adapter,call},std::string(size,'a'));
            p.body.assign(bytes.begin()+4,bytes.end());return p.HandleFrame();
        };
        check(audio(stranger,MessageType::VoiceGrant,83,4)==Reason::RoleViolation,"no guest grants");
        check(audio(stranger,MessageType::Voice,83,160)==Reason::None&&callee.output.empty(),"guessed call ignored");
        check(audio(caller,MessageType::Voice,83,159)==Reason::MalformedFrame,"wrong block size rejected");
        check(audio(caller,MessageType::Voice,82,160)==Reason::None&&callee.output.empty(),"old call dropped");
        check(audio(caller,MessageType::Voice,83,160)==Reason::None&&callee.output.size()==1&&stranger.output.empty(),"routes only to callee");
        check(audio(caller,MessageType::Voice,83,160)==Reason::None&&callee.output.size()==1,"audio backlog bounded");
        check(caller.actionCount==0&&h.actionEvents.empty(),"no gameplay action budget consumed");
        caller.voiceCount=80;caller.voiceWindow=Clock::now();
        check(audio(caller,MessageType::Voice,83,160)==Reason::RateLimited,"audio flood rejected");
        h.peers.erase(h.peers.begin()+1);h.PumpVoice();
        check(!caller.call&&!stranger.call,"disconnect closes audio");
        check(voice::Encode(0)==255&&voice::Decode(0xff)==0&&voice::Decode(0)==-32124,"mu-law boundaries");
        auto power=[](double hz){
            voice::TelephoneCodec codec;
            voice::Pcm signal{};
            for(size_t i=0;i<signal.size();++i)signal[i]=static_cast<short>(4000*std::sin(i*hz*6.283185307/8000));
            codec.Compress(signal);
            double sum=0;
            for(auto v:codec.Expand(codec.Compress(signal)))sum+=double(v)*v;
            return sum;
        };
        check(power(1000)>1e8&&power(1000)>20*power(100)&&power(1000)>20*power(3900),"telephone band attenuates extremes");
        check(power(1600)>1.5*power(700)&&power(1600)>16*power(300)&&power(1600)>12*power(3200),"handset midrange emphasis");
        voice::TelephoneCodec codec;
        voice::Pcm silence{},loud{};
        check(codec.Expand(codec.Compress(silence))==silence,"silent handset");
        for(size_t i=0;i<loud.size();++i)loud[i]=static_cast<short>(32767*std::sin(i*1600*6.283185307/8000));
        int peak=0;
        for(auto v:codec.Expand(codec.Compress(loud)))peak=(std::max)(peak,std::abs(int(v)));
        check(peak>6000&&peak<12000,"handset overload stays bounded");
        h.running=false;h.status.running=false;
        return checks;
    }
};
}
int main(){try{const auto checks=stonks::transport::WorkerActionInspector::Run();std::cout<<"join-routing checks PASS "<<checks<<" (no sockets or engine)\n";return 0;}catch(const std::exception& e){std::cerr<<"join-routing check failed: "<<e.what()<<'\n';return 1;}}
