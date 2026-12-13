const fs=require('fs'),path=require('path'),crypto=require('crypto'),assert=require('assert/strict');
const dir=__dirname,root=path.resolve(dir,'..'),adapter=fs.readFileSync(path.join(dir,'native-save-evidence.cpp'),'utf8');let checks=0;const check=(v,n)=>{assert(v,n);++checks;};
for(const steam of [false,true]){
 const file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.join(root,'build/smoke-gog/STONKS-9800.exe'),b=fs.readFileSync(file),pe=b.readUInt32LE(60),h=pe+24+b.readUInt16LE(pe+20),ss=[];for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=h+i*40;ss.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20)});}const off=r=>{const s=ss.find(x=>r>=x.r&&r<x.r+x.n);assert(s);return s.o+r-s.r;},str=r=>{const o=off(r),n=b.indexOf(0,o);assert(n>=o&&n-o<200);return b.toString('ascii',o,n);},text=ss.find(s=>s.name==='.text');
 check(crypto.createHash('sha256').update(b.subarray(text.o,text.o+text.n)).digest('hex')===(steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159'),'pinned native text identity');
 const delta=steam?0x110d0:0,mods=steam?0x9dc770:0x9ce220,add=steam?0xcba9c0:0xca98f0,buffer=steam?0x43e910:0x43c3a0,group=steam?0xcae4d0:0xc9d400;
 const target=r=>{assert.equal(b[off(r)],0xe8);return r+5+b.readInt32LE(off(r)+1);};
 // The worker may defer only the native auto call inside this newday span.
 const monthly=steam?0x1c7316d:0x1c3fe16, save=steam?0xcdd430:0xccc360;
 const begin=steam?0x1c72afd:0x1c3f7a6, end=steam?0x1c73259:0x1c3ff02;
 const pools=fs.readFileSync(path.join(root,'day-transition/native-phase-tags.generated.hpp'),'utf8')
     .match(new RegExp((steam?'Steam':'Gog')+'PhasePools\\{([^}]+)\\}'))[1].split(',').map(Number);
 check(begin+7+b.readInt32LE(off(begin)+3)===pools[8]&&end+7+b.readInt32LE(off(end)+3)===pools[9],
     'monthly save bounded by autosave and assets markers');
 const saves=[];
 for(let r=begin;r<end-4;r++)if(b[off(r)]===0xe8&&target(r)===save)saves.push(r+5);
 check(saves.length===1&&saves[0]===monthly&&adapter.includes('0x'+monthly.toString(16)+'u'),
     'worker pins only the sole monthly savegame return');
 check(b.subarray(off(monthly)-35,off(monthly)-29).toString('hex')==='41b903000000',
     'monthly save supplies three arguments');
 for(const [call,event]of [[0xccd112,0xccd086],[0xccd235,0xccd1a2]]){
  check(target(call+delta)===mods,'actual complete before-save mod event call');const r=event+delta,o=off(r);check(b.subarray(o,o+3).toString('hex')==='488d15','native event argument is copied static STRING');const cache=r+7+b.readInt32LE(o+3);let found=false;
  for(let p=text.o+7;p<text.o+text.n-7;p++)if(b[p]===0x48&&b[p+1]===0x8d&&b[p+2]===0x0d){const at=text.r+p-text.o;if(at+7+b.readInt32LE(p+3)!==cache||!(b[p-7]===0x48&&b[p-6]===0x8d&&b[p-5]===0x15))continue;const literal=at+b.readInt32LE(p-4);if(str(literal)==='before_game_save')found=true;}
  check(found,'static native event key is exactly before_game_save');
 }
 check(target(0xccdc15+delta)===add,'actual savedb_slot_add_save call before serialization');check(target(0xcd5c68+delta)===buffer,'actual main-buffer builder follows row allocation');check(target(0xcd6704+delta)===group,'actual WORLD async-group return after buffers');
 let callbacks=0;for(let r=0xccdc1a+delta;r<0xcd6709+delta-5;r++){const p=off(r);if(b[p]===0xe8&&r+5+b.readInt32LE(p+1)===mods)callbacks++;}check(callbacks===0,'no further direct mods_call_event between row return and WORLD submission');
}
check(adapter.includes('caller!=s.pins.creationSaveReturn||!s.sealed||!s.gostart||!ControllerMatches(s)'),'creation save admission remains unchanged');
check(adapter.includes('s.privateReadback=ClientPrivate(s)')&&adapter.includes('ClientPrivate(s)!=*s.privateReadback'),'actual fixed private data captured and checked at real serialization boundaries');
check(adapter.includes('original(path,bytes,length,job,option)')&&adapter.includes('original(out,capacity,input)'),'original worker and normalizer receive unchanged arguments once');
const persistence=adapter.slice(adapter.indexOf('NativeSaveEvidence::ClientCheckpointObservationForPersistence()'));
check(persistence.includes('!client->observation')&&persistence.includes('!client->observer.CanRelease()')&&persistence.includes('client->observer.Evidence().failed')&&persistence.includes('client->captureEnabled.load()')&&persistence.includes('client->workerFailure.load()'),'checkpoint getter requires complete, successful, closed native observation');
const ticket=adapter.slice(adapter.indexOf('NativeSaveEvidence::ClientCheckpointTicket()'),adapter.indexOf('NativeSaveEvidence::ClientCheckpointFailureStage()'));
check(ticket.includes('!s.EngineThread()||Impl::active.load()')&&ticket.includes('client->hostSource')&&ticket.includes('client->observer.Evidence().failed')&&ticket.includes('return client->ticket')&&!ticket.includes('CallGameScript'),'armed client ticket is read-only, thread-bound and separate from completed observation');
const ordinary=fs.readFileSync(path.join(dir,'native-client-checkpoint.cpp'),'utf8');check(!ordinary.includes('.BeforeGostart(')&&!ordinary.includes('AfterCreationCallbacks(')&&!ordinary.includes('AfterAlarm1('),'ordinary checkpoint observer never fabricates creation lifecycle');
check(adapter.includes('const bool clientEnteredScope=clientOnThread&&!clientHadScope&&client->ScriptActive(Which);'),'normal-return cleanup owns only a newly entered engine-thread script scope');
check(adapter.includes('if(clientEnteredScope&&client->observer.Evidence().failed)current->AfterFailedClientScript(Which,*client,current->Rva(caller));'),'a nested evidence rejection still reaches matched outer normal-return cleanup');
const cleanup=ordinary.slice(ordinary.indexOf('bool Observer::FailedScriptReturned('),ordinary.indexOf('NativeClientCheckpointWitness::NativeClientCheckpointWitness('));
check(cleanup.includes('caller==facts_.saveCallerReturnRva')&&cleanup.includes('caller==pins_.indexFromCommitReturn')&&cleanup.includes('caller==pins_.worldCommitReturn')&&cleanup.includes('entry!=pins_.asyncEntry'),'failed scope cleanup retains exact native entry/caller and child-scope checks');
check(!/facts_\.[A-Za-z_]+\s*=/.test(cleanup)&&!cleanup.includes('CallGameScript')&&!cleanup.includes('GetTickCount'),'failed cleanup neither fabricates successful checkpoint facts nor releases on a timeout');
console.log(`${checks} paired serialization-boundary and routing source checks passed; no game execution`);
