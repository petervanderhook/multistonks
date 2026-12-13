const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const root=path.resolve(__dirname,'..'),source=fs.readFileSync(path.join(root,'src/bridge.cpp'),'utf8');
function block(marker){const at=source.indexOf(marker);assert(at>=0,marker);let i=source.indexOf('{',at)+1,depth=1,quote='',comment='';for(;i<source.length&&depth;i++){const a=source[i],b=source[i+1];if(comment==='line'){if(a==='\n')comment='';continue;}if(comment==='block'){if(a==='*'&&b==='/'){comment='';i++;}continue;}if(quote){if(a==='\\')i++;else if(a===quote)quote='';continue;}if(a==='/'&&b==='/'){comment='line';i++;continue;}if(a==='/'&&b==='*'){comment='block';i++;continue;}if(a==='"'||a==="'"){quote=a;continue;}if(a==='{')depth++;if(a==='}')depth--;}assert.equal(depth,0);return source.slice(at,i);}
const fail=block('void FailNativeHostDayJournal('),pump=block('void TickNativeHostDayJournal()'),soak=block('void TickRetentionSoak()');let checks=0;
function check(v,s){assert(v,s);checks++;}
check(source.includes('TickNativeHostDayCapture();\n            TickNativeHostDayJournal();'),'cursor exports after host capture tick');
check(!/TickNativeHostDayJournal|nativeHostDayJournal->/.test(block('bool RunClockProbe(')),'native Step never submits journal IO');
check(!/CreateFile|FlushFileBuffers|ReadFile|WriteFile|create_directories|CallBuiltin|event\.Call/.test(pump),'pump only uses bounded copied DATA/worker interface');
const unload=block('EXPORTED AurieStatus ModuleUnload(');
check(unload.indexOf('RemoveCallback')<unload.indexOf('nativeHostDayJournal->Shutdown()'),'worker joined after producer callback removed');
check(unload.indexOf('nativeHostDayJournal.reset()')<unload.indexOf('nativeHostDayCapture.reset()'),'copy source outlives worker');
check(fs.readFileSync(path.join(root,'build.ps1'),'utf8').includes('day-transition\\native-host-day-journal.cpp'),'journal production linked');
check(source.includes('retentionSoakEnabled=nativeHostDayCaptureEnabled&&fs::is_regular_file'),'test acceleration requires explicit local capture/soak flags');
check(!/CallBuiltin|event\.Call|variable_.*set/.test(soak),'soak completion neither pauses nor reexecutes native simulation');
const out=path.join(__dirname,'build/host-day-journal-integration');fs.mkdirSync(out,{recursive:true});
fs.writeFileSync(path.join(out,'pump-check.cpp'),String.raw`
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <stdexcept>
#include <iostream>
namespace stonks::hostday {enum class Code{Acknowledged,Conflict};struct Result{Code code=Code::Acknowledged;std::uint64_t sequence=0;};struct Binding{int id=1;bool operator==(const Binding&)const=default;};struct Observation{Binding binding;std::uint64_t sequence=1;int fingerprint=10;};}
namespace stonks::hostdayjournal {
using stonks::hostday::Binding;using stonks::hostday::Observation;
struct Origin{Binding binding;};bool originOkay=true;
std::optional<Origin> OriginFromFirst(const Observation& o){return originOkay?std::optional<Origin>(Origin{o.binding}):std::nullopt;}
enum class Code{Queued,Stored,Duplicate,Busy,Corrupt};
struct Result{Code code=Code::Stored;std::uint64_t sequence=1;int fingerprint=10;const char* stage="fixed";bool durable=true,guestSettlementAuthorized=false,nativeSaveCoupled=false;};
struct Counts{bool ready=true,failed=false,stopped=false;const char* stage="fixed";};
struct NativeHostDayJournal{Counts status;std::vector<Result> results;int calls=0;Code next=Code::Queued;bool queueDurable=false;
 NativeHostDayJournal(const std::filesystem::path&,const std::filesystem::path&,const Origin&){}
 std::vector<Result> Poll(){auto out=results;results.clear();return out;}
 Counts Statistics(){return status;}
 Result Queue(const Observation& o){++calls;return {next,o.sequence,o.fingerprint,"fixed",queueDurable};}
};}
struct Capture{int acknowledgments=0;bool rejectAck=false,faulted=false;struct Counts{bool faulted=false;};Counts Statistics(){return {faulted};}std::vector<stonks::hostday::Observation> observations;std::optional<stonks::hostday::Observation> Lookup(std::uint64_t n){for(const auto& o:observations)if(o.sequence==n)return o;return {};}
 stonks::hostday::Result AcknowledgeDurable(const stonks::hostday::Binding&,std::uint64_t n,int){++acknowledgments;return {rejectAck?stonks::hostday::Code::Conflict:stonks::hostday::Code::Acknowledged,n};}};
struct Profile{std::filesystem::path root="C:/profile/l/STONKS_9800";std::filesystem::path NativeGameRoot(){return root;}};
std::unique_ptr<Profile> multiplayerProfile;
std::unique_ptr<Capture> nativeHostDayCapture;
bool nativeHostDayCaptureBound=true,nativeHostDayJournalFailed=false;
std::unique_ptr<stonks::hostdayjournal::NativeHostDayJournal> nativeHostDayJournal;
std::optional<stonks::hostdayjournal::Origin> nativeHostDayJournalOrigin;
std::uint64_t nativeHostDayJournalQueued=0,nativeHostDayJournalStored=0;
std::optional<stonks::hostday::Binding> fixtureHostBinding{{}};
auto CurrentNativeHostDayBinding(){return fixtureHostBinding;}
int logs=0;void Log(const std::string&){++logs;}
struct Clock{int calls=0;bool allowed=true;bool SetTestMultiplier(unsigned thread,unsigned rate){++calls;if(thread!=77||rate!=1)throw std::runtime_error("only regular rate restoration allowed");return allowed;}};
std::unique_ptr<Clock> worldClockRate;unsigned engineThread=77;
bool retentionSoakEnabled=false,retentionSoakRestored=false,retentionSoakRunning=true;std::uint64_t retentionSoakStarted=0,now=0,worldSteps=1;
auto GetTickCount64(){return now;}
`+fail+pump+soak+String.raw`
int checks=0;void Check(bool v,const char* s){if(!v)throw std::runtime_error(s);++checks;}
void Reset(){nativeHostDayJournal.reset();nativeHostDayJournalOrigin.reset();nativeHostDayJournalQueued=nativeHostDayJournalStored=0;nativeHostDayJournalFailed=false;nativeHostDayCaptureBound=true;fixtureHostBinding=stonks::hostday::Binding{};multiplayerProfile=std::make_unique<Profile>();nativeHostDayCapture=std::make_unique<Capture>();nativeHostDayCapture->observations={{*fixtureHostBinding,1,10},{*fixtureHostBinding,2,20}};stonks::hostdayjournal::originOkay=true;logs=0;}
using C=stonks::hostdayjournal::Code;using R=stonks::hostdayjournal::Result;
int main(){try{
 Reset();nativeHostDayCapture->observations.clear();TickNativeHostDayJournal();Check(!nativeHostDayJournal&&!nativeHostDayJournalFailed,"no actual first capture means no adopted journal");
 Reset();nativeHostDayCaptureBound=false;TickNativeHostDayJournal();Check(!nativeHostDayJournal,"unbound observer cannot export");
 Reset();fixtureHostBinding.reset();TickNativeHostDayJournal();Check(!nativeHostDayJournal,"no host binding cannot export");
 Reset();stonks::hostdayjournal::originOkay=false;TickNativeHostDayJournal();Check(nativeHostDayJournalFailed&&!nativeHostDayJournal,"invalid first origin fails closed");
 Reset();multiplayerProfile->root.clear();TickNativeHostDayJournal();Check(nativeHostDayJournalFailed&&!nativeHostDayJournal,"missing native profile fails closed");
 Reset();TickNativeHostDayJournal();Check(nativeHostDayJournalQueued==1&&nativeHostDayJournalStored==0&&nativeHostDayJournal->calls==1&&nativeHostDayCapture->acknowledgments==0,"one queued copy is not a durable ack");
 nativeHostDayJournal->results={{C::Stored,1,10}};TickNativeHostDayJournal();Check(nativeHostDayJournalStored==1&&nativeHostDayJournalQueued==2&&nativeHostDayJournal->calls==2&&nativeHostDayCapture->acknowledgments==1,"matching durable ordered ack and one next copy");
 nativeHostDayJournal->results={{C::Duplicate,2,20}};TickNativeHostDayJournal();Check(nativeHostDayJournalStored==2&&!nativeHostDayJournalFailed,"verified immutable duplicate acknowledged");
 Reset();TickNativeHostDayJournal();nativeHostDayJournal->next=C::Busy;TickNativeHostDayJournal();Check(nativeHostDayJournalQueued==1&&!nativeHostDayJournalFailed,"Busy never advances source watermark");nativeHostDayJournal->next=C::Queued;TickNativeHostDayJournal();Check(nativeHostDayJournalQueued==2,"same retained next capture retried after Busy");
 Reset();TickNativeHostDayJournal();nativeHostDayJournal->status.ready=false;TickNativeHostDayJournal();Check(nativeHostDayJournal->calls==1,"unready worker does not take next copy");
 for(int variant=0;variant<7;variant++){Reset();TickNativeHostDayJournal();R r{C::Stored,1,10};if(variant==0)r.durable=false;if(variant==1)r.sequence=2;if(variant==2)r.fingerprint=99;if(variant==3)r.guestSettlementAuthorized=true;if(variant==4)r.nativeSaveCoupled=true;if(variant==5)r.code=C::Corrupt;if(variant==6)nativeHostDayCapture->observations[0].binding.id=9;nativeHostDayJournal->results={r};TickNativeHostDayJournal();Check(nativeHostDayJournalFailed&&nativeHostDayJournalStored==0&&nativeHostDayJournal->calls==1,"invalid completion cannot acknowledge or continue");const int old=logs;TickNativeHostDayJournal();Check(logs==old,"failure latches without repeated diagnostics");}
 Reset();TickNativeHostDayJournal();fixtureHostBinding->id=2;TickNativeHostDayJournal();Check(nativeHostDayJournalFailed&&nativeHostDayJournal->calls==1,"changed host cannot reuse worker");
 Reset();TickNativeHostDayJournal();nativeHostDayJournal->status.failed=true;TickNativeHostDayJournal();Check(nativeHostDayJournalFailed&&nativeHostDayJournal->calls==1,"worker IO failure stops export only");
 Reset();TickNativeHostDayJournal();nativeHostDayJournal->queueDurable=true;TickNativeHostDayJournal();Check(nativeHostDayJournalFailed&&nativeHostDayJournalQueued==1,"queue acceptance cannot masquerade as durability");
 Reset();TickNativeHostDayJournal();nativeHostDayCapture->rejectAck=true;nativeHostDayJournal->results={{C::Stored,1,10}};TickNativeHostDayJournal();Check(nativeHostDayJournalFailed&&nativeHostDayJournalStored==0&&nativeHostDayJournal->calls==1&&nativeHostDayCapture->acknowledgments==1,"capture refusal cannot advance durable watermark or queue next");
 Reset();worldClockRate=std::make_unique<Clock>();retentionSoakEnabled=false;retentionSoakRestored=false;retentionSoakStarted=now=0;nativeHostDayJournalStored=520;TickRetentionSoak();Check(worldClockRate->calls==0,"default production path never changes test rate");
 retentionSoakEnabled=true;nativeHostDayJournalStored=519;TickRetentionSoak();Check(worldClockRate->calls==0&&!retentionSoakRestored,"test cannot finish before 520 stored acknowledgments");nativeHostDayJournalStored=520;TickRetentionSoak();Check(worldClockRate->calls==1&&retentionSoakRestored,"verified prefix restores required regular rate");TickRetentionSoak();Check(worldClockRate->calls==1,"rate restoration idempotent");
 for(unsigned reason=0;reason<3;reason++){Reset();worldClockRate=std::make_unique<Clock>();retentionSoakEnabled=true;retentionSoakRestored=false;retentionSoakStarted=now=0;if(reason==0)nativeHostDayJournalFailed=true;if(reason==1)nativeHostDayCapture->faulted=true;if(reason==2)now=30*60*1000;TickRetentionSoak();Check(retentionSoakRestored&&worldClockRate->calls==1,"fault or real-time deadline ends accelerated test safely");}
 Reset();worldClockRate=std::make_unique<Clock>();worldClockRate->allowed=false;retentionSoakEnabled=true;retentionSoakRestored=false;nativeHostDayJournalStored=520;TickRetentionSoak();Check(!retentionSoakRestored,"failed rate restore never reported successful");worldClockRate->allowed=true;TickRetentionSoak();Check(retentionSoakRestored,"restore retried outside native scopes");
 retentionSoakRunning=false;retentionSoakRestored=false;nativeHostDayJournalStored=0;nativeHostDayJournalFailed=false;nativeHostDayCapture->faulted=false;worldSteps=0;now=40*60*1000;const auto oldCalls=worldClockRate->calls;TickRetentionSoak();Check(!retentionSoakRunning&&worldClockRate->calls==oldCalls,"menu/loading time never starts retention deadline");worldSteps=1;TickRetentionSoak();Check(retentionSoakRunning&&retentionSoakStarted==now&&!retentionSoakRestored,"deadline begins at actual running world");
 std::cout<<checks<<" actual root journal pump checks passed; no native engine execution\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
`);
console.log(checks+' journal integration source guards passed');
