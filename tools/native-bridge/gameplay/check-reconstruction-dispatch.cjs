// Actual bridge wrappers + actual ApplyHost commit/rollback/Reset source.
// Pure in-memory engine stand-ins; no runner, files, native UI or network.
const fs=require('fs'),path=require('path'),assert=require('assert/strict');
const root=path.resolve(__dirname,'..'),out=path.join(root,'build/reconstruction-dispatch');fs.mkdirSync(out,{recursive:true});
const bridge=fs.readFileSync(path.join(root,'src/bridge.cpp'),'utf8'),world=fs.readFileSync(path.join(__dirname,'native-client-world.cpp'),'utf8');
function body(s,marker){const p=s.indexOf(marker);assert(p>=0,marker);const a=s.indexOf('{',p);let i=a+1,d=1,q='',comment='';for(;i<s.length&&d;++i){const c=s[i],n=s[i+1];if(comment==='line'){if(c==='\n')comment='';continue;}if(comment==='block'){if(c==='*'&&n==='/'){comment='';++i;}continue;}if(q){if(c==='\\')++i;else if(c===q)q='';continue;}if(c==='/'&&n==='/'){comment='line';++i;continue;}if(c==='/'&&n==='*'){comment='block';++i;continue;}if(c==='"'||c==="'"){q=c;continue;}if(c==='{')++d;if(c==='}')--d;}assert.equal(d,0);return s.slice(a,i);}
let checks=0;function check(v,label){assert(v,label);++checks;}
const step=body(bridge,'bool HandleRejoinReconstructionStep('),child=body(bridge,'bool HandleRejoinReconstructionSettlement('),suppress=body(bridge,'bool SuppressGuestIndependentDay('),apply=body(world,'Result NativeClientWorld::ApplyHost('),reset=body(world,'void NativeClientWorld::Reset('),dispatch=body(bridge,'void OnCodeDispatch(');
check(step.match(/event\.Call\(\)/g)?.length===1&&child.match(/event\.Call\(\)/g)?.length===1,'wrappers forward original once');
for(const name of ['RunClockProbe','ScopedNumber','worldClockRate->','ObserveSoakSettlement','CallObservedHostSettlement'])check(!step.includes(name)&&!child.includes(name),'reconstruction has no world policy override '+name);
check(dispatch.indexOf('HandleRejoinReconstructionStep(event,nestedName)')<dispatch.indexOf('optionsClock->Lifecycle'),'nested lease before options control');
check(dispatch.indexOf('HandleRejoinReconstructionStep(event,name)')<dispatch.indexOf('RunClockProbe(event, eventName)'),'outer lease before forced clock');
check(dispatch.indexOf('HandleRejoinReconstructionSettlement(event,nestedName)')<dispatch.indexOf('if(SuppressGuestIndependentDay('),'nested child admitted before fence');
check(dispatch.indexOf('HandleRejoinReconstructionSettlement(event,name)')<dispatch.lastIndexOf('if(SuppressGuestIndependentDay('),'outer child admitted before fence');
check(suppress.includes('OwnsRestoredController(id)')&&!suppress.includes('HoldsRestoredController'),'fence does not reread live onlyload');
const async=body(bridge,'bool HandleRejoinAsyncEvent(');check(!async.includes('traded')&&async.includes('ObserveNativeLoadScriptOutcome(returned&&count==1)'),'real async outcome delivered for both paths');
check((world.match(/hasAppliedGuestFrame_=true/g)||[]).length===1&&(world.match(/hasAttemptedGuestWrite_=true/g)||[]).length===1,'only one monotonic setter per witness');
check(!reset.includes('hasAppliedGuestFrame_')&&!reset.includes('hasAttemptedGuestWrite_'),'Reset cannot erase either witness');
check(apply.indexOf('hasAttemptedGuestWrite_=true;Set(')>apply.indexOf('guest_target_preflight'),'write taint begins after preflight before actual setter');
check(apply.indexOf('hasAppliedGuestFrame_=true')>apply.indexOf('out.stage="guest_private_unchanged"'),'success witness follows complete native/private readback');
const proof=body(bridge,'rejoin.noGuestFrameApplied=');for(const name of ['HasAppliedGuestFrame','HasAttemptedGuestWrite','GuestBound','Faulted'])check(proof.includes('!nativeClientWorld->'+name+'()'),'missing/tainted mirror proof denied '+name);
const tail=apply.slice(apply.indexOf('out.stage="guest_commit"'));
const cpp=String.raw`
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <array>
#include <optional>
#include <memory>
#include <vector>
#include <tuple>
#include <string>
#include <string_view>
#include <cstring>
#include <functional>
#include <iostream>
#include <stdexcept>
struct CInstance{std::int64_t id=100;};struct CCode{int id=1;};
struct EngineCodeEvent{CInstance*self;CCode*code;bool called=false,overridden=false;unsigned originals=0;std::function<void()>original;bool CalledOriginal()const{return called;}auto Arguments(){return std::tuple(self,self,code);}void Override(bool b){overridden=b;}void Call(){if(called)throw std::runtime_error("double original");called=true;++originals;if(original)original();}};
namespace stonks::clientrejoin {enum class OwnedStep{NotOwned,Forward,Hold};class NativeClientRejoin{public:OwnedStep policy=OwnedStep::Forward;bool owned=true,active=false,childNeeded=true;unsigned stepPosts=0,childPosts=0,children=0;bool stepReturned=false,childReturned=false;OwnedStep BeginReconstructionStep(CInstance*,CCode*){if(policy==OwnedStep::Forward){active=true;children=0;}return policy;}bool AllowReconstructionSettlement(CInstance*s,CCode*c){return active&&childNeeded&&s&&s->id==100&&c&&c->id==2&&children++==0;}void AfterReconstructionStep(CInstance*,CCode*,bool returned){active=false;++stepPosts;stepReturned=returned;}void AfterReconstructionSettlement(CInstance*,CCode*,bool returned){++childPosts;childReturned=returned;}bool OwnsRestoredController(std::int64_t id){return owned&&id==100;}};}
std::unique_ptr<stonks::clientrejoin::NativeClientRejoin>nativeClientRejoin;
enum class Code{Applied,ApplyFailure,Faulted,Unavailable,ControllerUnavailable,NativeShape};struct Failure{Code code;};void Need(bool b,Code c=Code::NativeShape){if(!b)throw Failure{c};}
struct Result{Code code=Code::Unavailable;const char*stage="";unsigned fieldsWritten=0;bool rolledBack=false;};struct Clock{std::int64_t day=1;};struct Snapshot{Clock clock;};struct Write{unsigned index;int before,after;bool target=false;};
struct Engine{std::array<int,2>values{0,0};bool throwSet=false,badReadback=false,badPrivate=false,rollbackBad=false;unsigned writes=0;};
void Set(Engine&e,int,const Write&w,bool restore){if(restore){if(e.rollbackBad)throw 9;e.values[w.index]=w.before;e.badReadback=false;return;}e.values[w.index]=w.after;++e.writes;if(e.throwSet){e.throwSet=false;throw 9;}}
int Get(Engine&e,int,const Write&w){return e.values[w.index]+(e.badReadback?1:0);}bool Equal(Engine&,int a,int b){return a==b;}int Global(Engine&e,const char*){return e.badPrivate?1:0;}int Control(Engine&,std::int64_t){return 100;}std::optional<int>Exchange(Engine&){return {};}std::int64_t ExchangeId(Engine&,int){return -1;}std::int64_t Day(const Clock&c){return c.day;}
class NativeClientWorld{public:Engine owned;Engine*engine_=&owned;bool bound_=true,guest_=true,faulted_=false,existingIssuerBindingsVerified_=false,returningCharacter_=false,running_=false,hasAppliedGuestFrame_=false,hasAttemptedGuestWrite_=false;DWORD thread_=GetCurrentThreadId();std::int64_t controller_=100,exchangeDayId_=-1,exchangeDay_=0;struct Context{}context_;std::optional<Snapshot>last_;std::uint64_t pendingPersonalDays_=0;
 bool HasAppliedGuestFrame()const noexcept`+body(world,'bool NativeClientWorld::HasAppliedGuestFrame(')+String.raw`
 bool HasAttemptedGuestWrite()const noexcept`+body(world,'bool NativeClientWorld::HasAttemptedGuestWrite(')+String.raw`
 bool GuestBound()const noexcept`+body(world,'bool NativeClientWorld::GuestBound(')+String.raw`
 bool Faulted()const noexcept`+body(world,'bool NativeClientWorld::Faulted(')+String.raw`
 bool SuppressIndependentSettlement(std::int64_t id)const{return bound_&&guest_&&id==controller_;}
 void Reset()noexcept`+reset+String.raw`
 Result Commit(){Result out;std::size_t attempted=0;std::optional<int>control{100},exchange;std::vector<Write>plan{{0,0,10},{1,0,20}};const int money=0,debt=0,held=0;const std::int64_t observedExchangeId=-1;Snapshot s,next;Clock previous;try{
 `+tail+String.raw`
};
std::unique_ptr<NativeClientWorld>nativeClientWorld;
bool NoFrameProof()`+proof+String.raw`
struct NativeSession{bool Hosting()const{return false;}};std::unique_ptr<NativeSession>nativeSession;struct Local{std::int64_t controller=100;};std::optional<Local>CurrentLocalCharacter(){return {};}
std::int64_t LocalControllerId(CInstance*self){return self?self->id:-1;}
bool SuppressGuestIndependentDay(CInstance*self)`+suppress+String.raw`
bool HandleRejoinReconstructionStep(EngineCodeEvent&event,const char*name)`+step+String.raw`
bool HandleRejoinReconstructionSettlement(EngineCodeEvent&event,const char*name)`+child+String.raw`
unsigned checks=0;void Check(bool b){if(!b)throw std::runtime_error("fixture "+std::to_string(checks));++checks;}
void DispatchChild(EngineCodeEvent&e){if(!HandleRejoinReconstructionSettlement(e,"gml_Object_o_control_Other_10")){if(SuppressGuestIndependentDay(e.self))e.Override(true);else e.Call();}}
int main(){try{CInstance self;CCode stepCode{1},childCode{2};EngineCodeEvent absent{&self,&stepCode};Check(!HandleRejoinReconstructionStep(absent,"gml_Object_o_control_Step_0")&&!absent.called);
 nativeClientRejoin=std::make_unique<stonks::clientrejoin::NativeClientRejoin>();auto&owner=*nativeClientRejoin;owner.policy=stonks::clientrejoin::OwnedStep::NotOwned;EngineCodeEvent sp{&self,&stepCode};Check(!HandleRejoinReconstructionStep(sp,"gml_Object_o_control_Step_0")&&!sp.called&&!sp.overridden);
 owner.policy=stonks::clientrejoin::OwnedStep::Hold;EngineCodeEvent hold{&self,&stepCode};Check(HandleRejoinReconstructionStep(hold,"gml_Object_o_control_Step_0")&&hold.overridden&&hold.originals==0);EngineCodeEvent ui{&self,&stepCode};Check(!HandleRejoinReconstructionStep(ui,"gml_Object_o_window_Draw_0")&&!ui.overridden);
 owner.policy=stonks::clientrejoin::OwnedStep::Forward;EngineCodeEvent first{&self,&childCode},extra{&self,&childCode},whole{&self,&stepCode};whole.original=[&]{DispatchChild(first);DispatchChild(extra);};Check(HandleRejoinReconstructionStep(whole,"gml_Object_o_control_Step_0"));Check(whole.originals==1&&first.originals==1&&extra.originals==0&&extra.overridden&&owner.stepPosts==1&&owner.childPosts==1&&owner.stepReturned&&owner.childReturned&&!owner.active);
 EngineCodeEvent outOfLease{&self,&childCode};DispatchChild(outOfLease);Check(!outOfLease.called&&outOfLease.overridden);CInstance foreign{101};EngineCodeEvent other{&foreign,&childCode};DispatchChild(other);Check(other.called&&!other.overridden);
 EngineCodeEvent badChild{&self,&childCode},badStep{&self,&stepCode};badChild.original=[] {throw 99;};badStep.original=[&]{DispatchChild(badChild);};try{HandleRejoinReconstructionStep(badStep,"gml_Object_o_control_Step_0");Check(false);}catch(int e){Check(e==99&&owner.stepPosts==2&&owner.childPosts==2&&!owner.stepReturned&&!owner.childReturned&&!owner.active);}
 EngineCodeEvent already{&self,&stepCode};already.called=true;Check(!HandleRejoinReconstructionStep(already,"gml_Object_o_control_Step_0")&&already.originals==0);
 Check(!NoFrameProof());for(unsigned scenario=0;scenario<5;++scenario){nativeClientWorld=std::make_unique<NativeClientWorld>();auto&w=*nativeClientWorld;w.bound_=w.guest_=false;Check(NoFrameProof());w.Reset();Check(NoFrameProof()&&!w.HasAppliedGuestFrame()&&!w.HasAttemptedGuestWrite());w.bound_=w.guest_=true;Check(!NoFrameProof());w.owned.throwSet=scenario==1;w.owned.badReadback=scenario==2;w.owned.badPrivate=scenario==3;w.owned.rollbackBad=scenario==4;w.owned.throwSet=scenario==1||scenario==4;const auto result=w.Commit();Check(w.HasAttemptedGuestWrite());Check(w.HasAppliedGuestFrame()==(scenario==0));Check((result.code==Code::Applied)==(scenario==0));if(scenario)Check(w.faulted_&&result.rolledBack==(scenario!=4));w.Reset();Check(w.HasAttemptedGuestWrite()&&w.HasAppliedGuestFrame()==(scenario==0)&&!NoFrameProof());}
 std::cout<<checks<<" actual dispatch/commit/rollback/monotonic-Reset checks PASS; no runner\n";return 0;}catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}catch(...){std::cerr<<"FAIL unexpected fixture\n";return 1;}}
`;
fs.writeFileSync(path.join(out,'reconstruction-dispatch-check.cpp'),cpp);console.log(`${checks} reconstruction source/ordering guards PASS; actual-method fixture generated`);
