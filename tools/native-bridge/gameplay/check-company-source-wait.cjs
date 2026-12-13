// Exercise the actual source-wait gate and reconcile wrapper. This is a
// detached regression check, not native corporate-action/recovery proof.
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),assert=require('node:assert/strict');
const source=fs.readFileSync(path.join(__dirname,'native-gameplay.cpp'),'utf8').replace(/\r\n/g,'\n');
const bridge=fs.readFileSync(path.join(__dirname,'../src/bridge.cpp'),'utf8').replace(/\r\n/g,'\n');
const waiting=source.match(/bool CompanySourceWaiting\(\)const noexcept\{([^}]+)\}/)?.[1];assert(waiting);
const begin=source.indexOf('stage="sync_company_source_failed";'),end=source.indexOf('stage="sync_native_market";',begin);assert(begin>0&&end>begin);
const gate=source.slice(begin,end).replace(/\/\/[^\n]*/g,'').replaceAll('session->AllowWorldPublication','publish');
const reconcile=source.match(/bool NativeGameplay::ReconcileNativeHostStock\(\)\{([^\n]+)\}/)?.[1];assert(reconcile);
const context=vm.createContext({});
vm.runInContext(`let companyCaptureFailed=false,companyRetentionFailed=false,companyCollecting,companyMerger,companySources=[],stage='',suspended=0,reads=0,publication=[];
function Need(value){if(!value)throw Error('invalid source');}
function WaitForNative(label){stage=label;}
function publish(value){publication.push(value);}
function Suspend(){suspended++;publish(false);}
function CompanySourceWaiting(){${waiting}}
function Sync(){try{${gate}reads++;return true;}catch(error){Suspend();return false;}}
const impl={Sync,CompanySourceWaiting,Suspend};
function Reconcile(){${reconcile.replaceAll('impl_->','impl.').replace('catch(...)','catch(error)')}}
function reset(capture=false,retention=false,collecting=false,merger=false,queued=0){companyCaptureFailed=capture;companyRetentionFailed=retention;companyCollecting={has_value:()=>collecting};companyMerger={has_value:()=>merger};companySources={empty:()=>queued===0};suspended=reads=0;publication=[];stage='';}
function state(){return {suspended,reads,publication,stage};}`,context);
const run=code=>vm.runInContext(code,context),state=()=>JSON.parse(JSON.stringify(run('state()')));
for(const pending of ['reset(false,false,true,false,0)','reset(false,false,false,true,0)','reset(false,false,false,false,1)','reset(false,false,false,false,32)']){
 run(pending);assert.equal(run('Reconcile()'),false);let s=state();assert.equal(s.suspended,0);assert.equal(s.reads,0);assert.deepEqual(s.publication,[false]);assert.equal(s.stage,'company_source_retention_pending');
 // A completed original drains on the outer Tick. The next request can
 // synchronize normally; no native delete or personal effect was replayed.
 run('companyCollecting={has_value:()=>false};companyMerger={has_value:()=>false};companySources={empty:()=>true}');
 assert.equal(run('Reconcile()'),true);s=state();assert.equal(s.suspended,0);assert.equal(s.reads,1);
}
for(const flags of ['reset(true,false,false,false,0)','reset(false,true,false,false,0)','reset(true,true,true,true,1)']){
 run(flags);assert.equal(run('Reconcile()'),false);const s=state();assert(s.suspended>0);assert.equal(s.reads,0);assert(s.publication.every(x=>x===false));
}
assert(source.includes('!s.companyPublicationPending&&!s.CompanySourceWaiting()'),'Outer Tick must not republish a pending source');
assert(source.includes('!s.Sync()&&!s.CompanySourceWaiting()&&!s.ControllerInactiveDuringOwnedUi()'),'Outer Tick preserves temporary wait');
const stock=bridge.slice(bridge.indexOf('if(!nativeGameplay||!name||std::strcmp(name,stonks::gameplay::HostStockEventName)'),bridge.indexOf('bool HandleSaveEvidenceEvent'));
assert(stock.includes('if(!nativeGameplay->ReconcileNativeHostStock()){event.Override(true);return true;}'),'Pre-original host trade still rejects while waiting');
assert(stock.includes('event.Call();finish.returned=true;')&&stock.includes('nativeGameplay->ReconcileNativeHostStock();'),'Post-original uses the same reconciliation owner');
assert(!stock.includes('if(!nativeGameplay->ReconcileNativeHostStock())nativeGameplay->Suspend()'),'Caller must not turn a pending source into a fault');
console.log(JSON.stringify({status:'PASS',scope:'Actual source gate/reconcile behavior for request-before-drain, bounded pending queues and real failure flags; publication/stock caller contracts',nativeGameCalled:false}));
