// Reuses the existing separate-process TLS/anonymous-pipe test harness.
// No game/engine or native-world load is exercised by this test.
#define main ListenScopeFixtureMain
#include "listen-scope-check.cpp"
#undef main
#include "../../src/host-session-store.hpp"
namespace hs=stonks::hostsession;

int main(int argc,char** argv){try{
    if(argc==2&&std::strcmp(argv[1],"--guest")==0)return Guest();
    Check(argc==2,"fresh fixture root required");const auto root=std::filesystem::absolute(argv[1]).lexically_normal();Check(std::filesystem::create_directory(root),"new private fixture root");
    auto generated=hs::Generate(4);Check(generated.has_value(),"four-player private roster generated");
    const auto session=generated->session;const auto host=generated->host;
    Check(hs::Store(root,*generated).code==hs::Code::Stored,"private roster durably encrypted before listener");generated.reset();
    for(unsigned cycle=0;cycle<2;++cycle){
        const auto loaded=hs::Load(root,session);Check(loaded.code==hs::Code::Loaded&&loaded.record&&loaded.record->host==host,"same stored host identity reopened");
        auto lease=hs::Lease::Acquire(root,session);Check(static_cast<bool>(lease),"exclusive host lease");
        n::SessionWorker worker;n::HostOptions options;options.savedSession=loaded.record->session;options.guests=loaded.record->guests;
        Check(worker.StartHost(std::move(options)),"production worker starts persisted session");
        std::uint16_t port=0;const auto deadline=Clock::now()+std::chrono::seconds(5);
        while(!port&&Clock::now()<deadline){for(const auto& e:worker.Poll()){if(e.type==n::EventType::Listening)port=e.port;if(e.type==n::EventType::Error)throw std::runtime_error(n::ReasonName(e.reason));}std::this_thread::sleep_for(std::chrono::milliseconds(5));}
        Check(port&&worker.GetStatus().sessionId==session,"actual listener retains saved session identity");
        Check(Listener(port,"127.0.0.1"),"loopback-only OS listener");
        Check(worker.PublishWorld(1,"{\"listenScopeTest\":true}")==n::PublishResult::Queued,"typed test world queued");
        Observed observed;Child(worker,observed,loaded.record->guests[0],"127.0.0.1",port,true,session);
        Check(observed.joined==0&&observed.rejected>=1,"wrong credential rejected after restart");
        Child(worker,observed,loaded.record->guests[0],"127.0.0.1",port,false,session);
        Check(observed.joined==1,"same persisted invite authenticates separate guest process");
        Check(!hs::Lease::Acquire(root,session),"second local host refused while listener lives");
        worker.Stop();Check(worker.WaitStopped(std::chrono::seconds(3)),"old listener quiescent before lease release");
        if(cycle==1){
            // Reproduce Load Game on a guest while the world is still
            // starting. The guest has the previously authenticated endpoint.
            n::SessionWorker late;
            Observed resumed;
            Child(late,resumed,loaded.record->guests[0],"127.0.0.1",port,false,session,[&]{
                std::this_thread::sleep_for(std::chrono::milliseconds(3800));
                n::HostOptions reopen;reopen.savedSession=session;reopen.port=port;reopen.guests=loaded.record->guests;
                Check(late.StartHost(std::move(reopen)),"delayed saved host starts on the same port");
                const auto limit=Clock::now()+std::chrono::seconds(2);
                while(!late.GetStatus().ready&&Clock::now()<limit)std::this_thread::sleep_for(std::chrono::milliseconds(5));
                Check(late.PublishWorld(1,"{\"listenScopeTest\":true}")==n::PublishResult::Queued,"delayed host publishes");
            });
            Check(resumed.joined==1,"early guest retries refused TCP then authenticates once");
            late.Stop();Check(late.WaitStopped(std::chrono::seconds(3)),"delayed host stopped");
        }
    }
    n::SessionWorker invalid;n::HostOptions zero;zero.guests=hs::Generate(2)->guests;zero.savedSession=n::SessionId{};n::Reason reason{};
    Check(!invalid.StartHost(std::move(zero),&reason)&&reason==n::Reason::InvalidConfiguration,"zero saved session rejected before listener");
    std::cout<<checks<<" persisted-host restart checks PASS: real Windows DPAPI and separate-process TCP/TLS twice; native world resume still pending\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
