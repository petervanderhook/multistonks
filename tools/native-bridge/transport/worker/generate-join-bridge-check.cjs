// Compile the actual getter and delivery block against value-only fixtures.
// This supplements the actual worker tests; it is not an engine/TLS test.
const fs=require('node:fs');
const path=require('node:path');
const root=path.resolve(__dirname,'../..');
const source=fs.readFileSync(path.join(root,'src/native-session-bridge.cpp'),'utf8');
const getterStart=source.indexOf('std::optional<JoinBootstrap> NativeSessionBridge::GetJoinBootstrap()const{');
const getterEnd=source.indexOf('\nbool NativeSessionBridge::BeginReplacementWorldBaseline',getterStart);
const deliveryStart=source.indexOf('        const auto* pendingWorld=worldOrder?orderedNativeWorlds.Front()');
const deliveryEnd=source.indexOf('\n        auto action = Take(',deliveryStart);
if([getterStart,getterEnd,deliveryStart,deliveryEnd].some(n=>n<0))throw Error('Production routing markers changed; review the fixture extraction');
const getter=source.slice(getterStart,getterEnd);
const delivery=source.slice(deliveryStart,deliveryEnd);
const output=String.raw`
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "native-session-bridge.hpp"
#include "session-worker.hpp"
#include "native-world-queue.hpp"
#include <iostream>
#include <stdexcept>
namespace stonks::game {
struct FakeWorker {transport::Status status;transport::Status GetStatus()const{return status;}};
struct Fixture {
 DWORD pumpThread=GetCurrentThreadId();std::string role="guest";bool ready=true,closing=false;
 SessionApplicationKey joinIdentity{};std::optional<JoinBootstrap> joinBootstrap;
 FakeWorker worker;NativeWorldConsumer worldConsumer;NativeWorldOrder worldOrder;
 detail::NativeWorldQueue<transport::Event> orderedNativeWorlds;
 std::optional<transport::Event> pendingNativeWorld;std::uint64_t deliveredNativeWorld=0;
 std::function<void(const std::string&)> log=[](auto&){};
};
Fixture* fixture=nullptr;
struct NativeSessionBridge::Impl:Fixture{void Deliver(){
${delivery}
}};
NativeSessionBridge::NativeSessionBridge(YYTK::YYTKInterface*,std::uint8_t,const std::filesystem::path&,std::function<void(const std::string&)>,std::function<bool()>) :impl_(std::make_unique<Impl>()){fixture=impl_.get();}
NativeSessionBridge::~NativeSessionBridge()=default;
void NativeSessionBridge::Pump(){impl_->Deliver();}
${getter}
}
int main(){using namespace stonks::game;using namespace stonks::transport;
 unsigned checks=0;const auto check=[&](bool v,const char* label){++checks;if(!v)throw std::runtime_error(label);};
 try{
 NativeSessionBridge bridge(nullptr,1,{},[](auto&){});auto& f=*fixture;
 JoinBootstrap binding;binding.session[0]=1;binding.player[0]=2;binding.connectionGeneration=7;
 binding.permit.world[0]=3;binding.permit.player=binding.player;
 f.joinIdentity=binding.player;f.joinBootstrap=binding;
 auto& status=f.worker.status;status.running=status.ready=true;status.sessionId=binding.session;
 status.peers.push_back({binding.player,Adapter::Steam,7});
 check(bridge.GetJoinBootstrap().has_value(),"current bootstrap returned");
 f.ready=false;check(!bridge.GetJoinBootstrap(),"bridge not ready");f.ready=true;
 f.closing=true;check(!bridge.GetJoinBootstrap(),"closing rejects bootstrap");f.closing=false;
 f.role="host";check(!bridge.GetJoinBootstrap(),"host rejects guest bootstrap");f.role="guest";
 f.pumpThread=0;check(!bridge.GetJoinBootstrap(),"unbound thread rejected");f.pumpThread=GetCurrentThreadId();
 f.pumpThread+=1;check(!bridge.GetJoinBootstrap(),"other thread rejected");f.pumpThread=GetCurrentThreadId();
 status.running=false;check(!bridge.GetJoinBootstrap(),"stopped worker rejected");status.running=true;
 status.ready=false;check(!bridge.GetJoinBootstrap(),"disconnected worker rejected");status.ready=true;
 status.sessionId[1]=1;check(!bridge.GetJoinBootstrap(),"changed session rejected");status.sessionId=binding.session;
 status.peers.clear();check(!bridge.GetJoinBootstrap(),"missing peer rejected");status.peers.push_back({binding.player,Adapter::Steam,7});
 status.peers.push_back(status.peers[0]);check(!bridge.GetJoinBootstrap(),"ambiguous peer rejected");status.peers.resize(1);
 status.peers[0].connectionGeneration=8;check(!bridge.GetJoinBootstrap(),"replacement connection rejected");status.peers[0].connectionGeneration=7;
 f.joinIdentity[1]=1;check(!bridge.GetJoinBootstrap(),"changed invite identity rejected");f.joinIdentity=binding.player;
 unsigned calls=0;std::string last;bool characterReady=false;
 f.worldConsumer=[&](const JoinBootstrap& source,std::string_view bytes){check(source.session==binding.session&&source.connectionGeneration==7,"consumer exact source");++calls;last=bytes;return characterReady;};
 Event event;event.type=EventType::WorldSnapshot;event.sessionId=binding.session;event.connectionGeneration=7;event.revision=1;event.worldJson="first";
 f.pendingNativeWorld=event;bridge.Pump();check(calls==1&&f.pendingNativeWorld&&f.deliveredNativeWorld==0,"not ready retains snapshot");
 event.revision=2;event.worldJson="latest";f.pendingNativeWorld=event;
 characterReady=true;bridge.Pump();check(calls==2&&last=="latest"&&f.deliveredNativeWorld==2&&!f.pendingNativeWorld,"character readiness delivers latest only");
 bridge.Pump();check(calls==2,"delivered snapshot not replayed");
 event.revision=2;f.pendingNativeWorld=event;bridge.Pump();check(calls==2,"equal transport revision not replayed");
 event.revision=1;f.pendingNativeWorld=event;bridge.Pump();check(calls==2,"older transport revision not delivered");
 event.revision=3;event.connectionGeneration=6;f.pendingNativeWorld=event;bridge.Pump();check(calls==2,"old pending connection not delivered");
 event.connectionGeneration=7;event.sessionId[1]=1;f.pendingNativeWorld=event;bridge.Pump();check(calls==2,"old pending session not delivered");
 event.sessionId=binding.session;f.pendingNativeWorld=event;status.peers[0].connectionGeneration=8;bridge.Pump();check(calls==2,"current worker replacement rejects pending");status.peers[0].connectionGeneration=7;
 f.closing=true;bridge.Pump();check(calls==2,"closing suppresses delivery");f.closing=false;
 f.ready=false;bridge.Pump();check(calls==2,"disconnected bridge suppresses delivery");f.ready=true;
 f.joinBootstrap.reset();bridge.Pump();check(calls==2,"missing permit suppresses delivery");f.joinBootstrap=binding;
 f.worldConsumer=[](const auto&,auto)->bool{throw std::runtime_error("fixture");};bridge.Pump();check(f.pendingNativeWorld&&f.deliveredNativeWorld==2,"exception retains snapshot without acknowledgment");
 f.worldConsumer=[&](const auto&,auto){++calls;return true;};bridge.Pump();check(calls==3&&!f.pendingNativeWorld&&f.deliveredNativeWorld==3,"retry succeeds after transient failure");
 f.worldOrder=[](auto)->std::optional<std::uint64_t>{return 1;};
 event.revision=4;event.worldJson="baseline";check(f.orderedNativeWorlds.Push(event,10),"ordered baseline queued");bridge.Pump();
 check(calls==4&&f.deliveredNativeWorld==4&&f.orderedNativeWorlds.Size()==0,"actual delivery consumes ordered baseline");
 event.revision=5;event.worldJson="day11";check(f.orderedNativeWorlds.Push(event,11),"next native day queued");
 event.revision=6;event.worldJson="day12";check(f.orderedNativeWorlds.Push(event,12),"following native day retained");
 f.worldConsumer=[&](const auto&,auto bytes){++calls;last=bytes;return false;};bridge.Pump();
 check(last=="day11"&&f.deliveredNativeWorld==4&&f.orderedNativeWorlds.Size()==2,"busy native day retains front and following day");
 f.worldConsumer=[&](const auto&,auto bytes){++calls;last=bytes;return true;};bridge.Pump();
 check(last=="day11"&&f.deliveredNativeWorld==5&&f.orderedNativeWorlds.Size()==1,"ready native day acknowledges first only");bridge.Pump();
 check(last=="day12"&&f.deliveredNativeWorld==6&&f.orderedNativeWorlds.Size()==0,"following day delivered in order");
 std::cout<<"join bridge checks PASS "<<checks<<" (production getter/delivery, value fixtures)\n";return 0;
 }catch(const std::exception& e){std::cerr<<"join bridge failed: "<<e.what()<<'\n';return 1;}
}
`;
const build=path.join(root,'build/join-routing-check');fs.mkdirSync(build,{recursive:true});
fs.writeFileSync(path.join(build,'join-bridge-check.cpp'),output);
console.log('Generated value-only fixture from production bootstrap getter and pending-delivery block');
