#include "session-worker.cpp"
#include <iostream>
using namespace stonks::transport;
using namespace std::chrono_literals;
template<class Test> bool Until(Test test){
    for(int i=0;i<1000;++i){if(test())return true;Sleep(10);}
    return false;
}
int main(int argc,char** argv){
    SessionWorker w;
    if(argc==1){
        HostOptions h;h.guests.resize(2);
        for(auto& c:h.guests)if(!GenerateCredential(c))return 1;
        h.openSlots[1]=true; // zero belongs to the host
        if(!w.StartHost(h)||!Until([&]{return w.GetStatus().ready;}))return 2;
        std::cout<<w.GetStatus().port<<std::endl;
        int seen=0;
        for(int i=0;i<1800&&seen<2;++i){
            for(auto& e:w.Poll())if(e.type==EventType::PeerJoined){
                if(e.peer!=h.guests[1].identity)return 5;
                if(++seen==1&&w.PublishWorld(1,"42",42)!=PublishResult::Queued)return 3;
            }
            Sleep(10);
        }
        if(seen!=2)return 6;
        Sleep(300);return 0;
    }
    JoinOptions j;j.port=static_cast<unsigned short>(std::stoi(argv[1]));
    // Only a validated dated feed expects ongoing clock updates. Simulate
    // a stalled host while the TLS socket is still connected.
    j.worldDay=+[](std::string_view bytes)->std::optional<std::uint64_t>{
        if(bytes=="42")return 42;
        return {};
    };
    j.sendTimeout=750ms;
    Credential saved;
    auto connect=[&](bool first,bool expected){
        j.credential=first?Credential{}:saved;
        j.newPlayer=first;
        if(!w.Join(j))return false;
        bool connected=false;
        if(!Until([&]{connected=w.GetStatus().ready;return connected||w.IsStopped();}))return false;
        if(expected!=connected)return false;
        if(auto credential=w.TakePairedCredential()){
            if(!connected||!first||w.TakePairedCredential())return false;
            saved=*credential;
            // Poll as the game does. Disconnect discards undelivered worlds.
            bool gotDay=false,timedOut=false;
            if(!Until([&]{
                for(const auto& e:w.Poll()){
                    if(e.type==EventType::WorldSnapshot&&e.worldDay==42)gotDay=true;
                    if(e.type==EventType::Disconnected&&e.reason==Reason::Timeout)timedOut=true;
                }
                return timedOut||w.IsStopped();
            })||!gotDay||!timedOut)return false;
        }else if(connected&&first)return false;
        w.Stop();if(!w.WaitStopped(2s))return false;w.Poll();Sleep(100);return true;
    };
    if(!connect(true,true))return 7;
    if(!connect(true,false))return 8;
    if(!connect(false,true))return 9;
    return 0;
}
