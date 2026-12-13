const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const root=path.resolve(__dirname,'..'),bridge=fs.readFileSync(path.join(__dirname,'bridge.cpp'),'utf8'),session=fs.readFileSync(path.join(__dirname,'native-session-bridge.cpp'),'utf8');
const setter=/bool NativeSessionBridge::SetNativeWorldHandlers\(NativeWorldProducer producer,NativeWorldConsumer consumer,NativeWorldOrder order,NativeWireWorldDay wireDay\)\{[^}]+\}/.exec(session)?.[0];assert(setter,'actual setter body');
const cursor=bridge.slice(bridge.indexOf('if (nativeSession) {'),bridge.indexOf('if(nativeHostCreation) {',bridge.indexOf('if (nativeSession) {')));
assert(cursor.indexOf('SetNativeWorldHandlers(')>=0&&cursor.indexOf('SetNativeWorldHandlers(')<cursor.indexOf('nativeSession->Pump()'),'engine-thread handler registration precedes Pump');
assert(cursor.includes('if(nativeClientWorld&&!nativeWorldHandlersReady)')&&cursor.includes('nativeWorldHandlersReady=nativeSession->SetNativeWorldHandlers('),'registration result is checked');
assert(cursor.includes('session_pump_held=1')&&cursor.includes('return;'),'failed registration cannot fall through to legacy packet export');
const init=bridge.slice(bridge.indexOf('AurieStatus InitializeBridge('),bridge.indexOf('EXPORTED AurieStatus ModuleInitialize('));assert(!init.includes('SetNativeWorldHandlers('),'loader thread does not register world handlers');
assert(bridge.includes('bridgeInitializationComplete.load(std::memory_order_acquire)')&&bridge.includes('if(AurieSuccess(status))bridgeInitializationComplete.store(true,std::memory_order_release)'),'callbacks wait for successfully constructed components');
assert(session.includes('if(!worldConsumer)Set("stonks_mp_native_world", RValue(event.worldJson))'),'typed native packets remain separate from legacy parser');
const out=path.join(root,'build/world-handler-routing');fs.mkdirSync(out,{recursive:true});
fs.writeFileSync(path.join(out,'routing-check.cpp'),String.raw`
#include <functional>
#include <memory>
#include <stdexcept>
#include <iostream>
using NativeWorldProducer=std::function<int()>;using NativeWorldConsumer=std::function<int()>;using NativeWorldOrder=std::function<int()>;using NativeWireWorldDay=int(*)();
unsigned currentThread=11;unsigned GetCurrentThreadId(){return currentThread;}
class NativeSessionBridge{public:struct Impl{unsigned pumpThread=0;NativeWorldProducer worldProducer;NativeWorldConsumer worldConsumer;NativeWorldOrder worldOrder;NativeWireWorldDay wireWorldDay=nullptr;};std::unique_ptr<Impl> impl_=std::make_unique<Impl>();bool SetNativeWorldHandlers(NativeWorldProducer,NativeWorldConsumer,NativeWorldOrder = {},NativeWireWorldDay = nullptr);};
`+setter+String.raw`
int main(){try{int checks=0;const auto check=[&](bool b){if(!b)throw std::runtime_error("routing regression");++checks;};NativeSessionBridge session;
 session.impl_->pumpThread=22;
 check(!session.SetNativeWorldHandlers([]{return 1;},[]{return 2;}));
 check(!session.impl_->worldProducer&&!session.impl_->worldConsumer); // actual original silent-failure scenario
 currentThread=22;
 check(session.SetNativeWorldHandlers([]{return 1;},[]{return 2;}));
 check(session.impl_->worldProducer&&session.impl_->worldConsumer&&session.impl_->worldProducer()==1&&session.impl_->worldConsumer()==2);
 currentThread=11;check(!session.SetNativeWorldHandlers({},{}));check(static_cast<bool>(session.impl_->worldConsumer));
 currentThread=22;check(session.SetNativeWorldHandlers({},{}));check(!session.impl_->worldProducer&&!session.impl_->worldConsumer);
 std::cout<<checks<<" actual native handler thread-routing checks passed; no native engine execution\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
`);console.log('PASS 6 production world-handler registration/legacy separation checks; actual setter fixture generated');
