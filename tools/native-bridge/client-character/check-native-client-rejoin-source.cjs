const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const root=path.resolve(__dirname,'..'),source=fs.readFileSync(path.join(__dirname,'native-client-rejoin.cpp'),'utf8'),out=path.join(root,'build/native-client-rejoin');fs.mkdirSync(out,{recursive:true});let checks=0;
function check(b,name){assert(b,name);checks++;}
function body(marker){let p=source.indexOf(marker);assert(p>=0,marker);const start=source.indexOf('{',p);let i=start+1,d=1,q='',comment='';for(;i<source.length&&d;i++){const c=source[i],n=source[i+1];if(comment==='line'){if(c==='\n')comment='';continue;}if(comment==='block'){if(c==='*'&&n==='/'){comment='';i++;}continue;}if(q){if(c==='\\'){i++;continue;}if(c===q)q='';continue;}if(c==='/'&&n==='/'){comment='line';i++;continue;}if(c==='/'&&n==='*'){comment='block';i++;continue;}if(c==='"'||c==="'"){q=c;continue;}if(c==='{')d++;if(c==='}')d--;}assert.equal(d,0);return source.slice(start,i);}
const pins=[...source.matchAll(/constexpr Pin (\w+)\{"([^"]+)",0x([a-f0-9]+),0x([a-f0-9]+),0x([a-f0-9]+),"([a-f0-9]{64})","([a-f0-9]{64})"\}/g)];assert.equal(pins.length,7);
for(const steam of [false,true]){const file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.join(root,'build/smoke-gog/STONKS-9800.exe'),b=fs.readFileSync(file),pe=b.readUInt32LE(60),head=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=head+i*40;sections.push({r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20),name:b.toString('ascii',p,p+8).replace(/\0/g,'')});}const text=sections.find(s=>s.name==='.text'),off=r=>{const s=sections.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;};
 check(crypto.createHash('sha256').update(b.subarray(text.o,text.o+text.n)).digest('hex')===(steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159'),'pinned original text identity');
 for(const p of pins){const start=parseInt(p[steam?4:3],16),size=parseInt(p[5],16);check(crypto.createHash('sha256').update(b.subarray(off(start),off(start)+size)).digest('hex')===p[steam?7:6],'exact native helper complete-body hash');}
 for(const [start,size,hash] of steam?[[0x1c36c60,0x6976,'31fff14ee9b9cdec65258b99779df54e3caec41082207950b864969d6b162663'],[0x1c50a80,0x1a9344,'baadb50a38c2e633564473352c48782774badf40329866f72cacc6a6a6e20168'],[0x1c1c940,76432,'75dab6595bb22173d19fa0b82a57697f8e2eb6db1e43cc1f93a6c343acf2de8b']]:[[0x1c03ac0,0x6976,'da1d32436704a36a1c2095bca840ecd89660b299cf1c90bf8e39256ea225955e'],[0x1c1d8e0,0x1a9b04,'85cbea458f4544e330fbe32a5ab6c2c6b80a16d2e0a883c2f75afb6cd6805fc5'],[0x1be97a0,76432,'f2dd6f20dcccd8bcab0b51f059adf0791f39026be89a24f42124adf35684a717']]){
  check(crypto.createHash('sha256').update(b.subarray(off(start),off(start)+size)).digest('hex')===hash&&source.includes(hash),'whole reconstruction event source pin');
 }
 const step=steam?0x1c36c60:0x1c03ac0;check(b.subarray(off(step+0x298f),off(step+0x298f)+2).toString('hex')==='7552','exact original city branch normalization');check(b.subarray(off(step+0x180f),off(step+0x180f)+6).toString('hex')==='0f859e020000','exact original speed branch normalization');
 const kind=steam?0xcc73d0:0xcb6300,length=steam?0xcc73e6:0xcb6316;
 check(b.subarray(off(kind),off(kind)+4).toString('hex')==='83780c02','native click helper requires ARRAY arg0');
 check(b.subarray(off(length),off(length)+4).toString('hex')==='44397124','native click helper requires exactly one selected row');
 // Both pending queues are actual global indexed writes of numeric0 in
 // control.Create, before its ORIGINAL native load branch. No save-schema or
 // unit claim is added; runtime still checks their actual arrays and zeros.
 for(const at of steam?[0x1c116ab,0x1c11706]:[0x1bde53b,0x1bde596])check(b.subarray(off(at),off(at)+2).toString('hex')==='33d2','native pending queue literal zero initializer');
 const createLoad=steam?0x1c191d4:0x1be6034;check(b[off(createLoad)]===0xe8&&createLoad+5+b.readInt32LE(off(createLoad)+1)===(steam?0x97ee00:0x971820),'original controller Create loadgame call');
 const destroy=steam?0x980f76:0x973996;
 check(b[off(destroy)]===0xe8&&destroy+5+b.readInt32LE(off(destroy)+1)===(steam?0x237e1d0:0x234dac0),'loadstart original no-argument self destruction call');
 check(b.subarray(off(destroy-14),off(destroy-14)+6).toString('hex')==='4533c94533c0','self destruction receives zero arguments');
}
check(source.includes('callbacks.launchNativeLoad(receiver,path,local->context.slotKey)')&&source.includes('GetInstanceObject(static_cast<std::int32_t>(id.ToInt64()),receiver)'),'destructive checked loadstart uses actual validated native picker receiver');
check(!source.includes('Call(Launch,')&&source.includes('bool NativeClientRejoin::AllowNativeLoadStart('),'cold launch hook uses explicit trusted rejoin admission rather than accepting patched body hash');
check(!source.includes('"company_ac2"'),'unproved native field excluded');check(!source.includes('"gml_Script_gostart"'),'no character recreation');check(!source.includes('CallGameScriptEx(result,"gml_Object_o_control_Other_10"'),'no explicit settlement replay');check(!source.includes('WriteFile(')&&!source.includes('DeleteFile('),'no native save/journal writes');
for(const text of ['callbacks.noGuestFrameApplied&&callbacks.noGuestFrameApplied()','ReconstructionBoundary(code,s.steam,ReconstructionEvent::Step)','ReconstructionBoundary(code,s.steam,ReconstructionEvent::Settlement)','ReconstructionBoundary(code,s.steam,ReconstructionEvent::Alarm)','self==s.reconstructionSelf','s.reconstruction.BeginChild(Number(s.Member(actual,"onlyload"))<0)','s.reconstruction.EndChild(returned)','s.reconstruction.EndStep(returned,complete)','Number(Member(self,"startgame2"))==0&&Number(Member(self,"newday"))==0'])check(source.includes(text),'source-closed pre-mirror reconstruction '+text);
check(!body('OwnedStep NativeClientRejoin::BeginReconstructionStep(').includes('CallGameScriptEx')&&!body('bool NativeClientRejoin::AllowReconstructionSettlement(').includes('CallGameScriptEx'),'leases never manually call native events');
check((source.match(/if\(!reconstruction.Ready\(\)\|\|!ReconstructionNativeComplete\(\*self\)\)return;/g)||[]).length===2,'both adoption branches require same native completion');
check(!body('void NativeClientRejoin::ObserveNativeLoadScriptOutcome(').includes('!s.traded'),'async normal-return fact credits actual no-trade loads too');
for(const name of ['OwnedStep NativeClientRejoin::BeginReconstructionStep(','bool NativeClientRejoin::AllowReconstructionSettlement(','void NativeClientRejoin::AfterReconstructionStep(','void NativeClientRejoin::AfterReconstructionSettlement(']){const code=body(name);check(!code.includes('variable_instance_set')&&!code.includes('variable_global_set')&&!code.includes('CallGameScriptEx'),'native reconstruction has no flag/clock/economic setter or manual replay');}
check(source.includes('!afterSaveLoad||!loadOriginalReturned||!loadScriptReturned||!Ready(*self)'),'fresh callback plus whole originals and post-warmup readiness required');
const bridge=fs.readFileSync(path.join(root,'src/bridge.cpp'),'utf8');
const tickStart=bridge.indexOf('bool TickNativeRejoin(const char* activeNativeEvent,CInstance* actualSelf){');
check(tickStart>=0,'root rejoin pump definition was found before checking load-observer ordering');
const tick=bridge.slice(tickStart,bridge.indexOf('EXPORTED AurieStatus ModuleInitialize'));
const observer=bridge.slice(bridge.indexOf('bool BindNativeAfterLoadObserver(){'),bridge.indexOf('std::optional<stonks::hostorigin::SavedHost> CurrentSavedNativeHost()'));
check(observer.includes('BindAfterSaveLoadObserver(engineThread,')&&observer.includes('auto* owner=nativeClientRejoin.get();owner->ObserveAfterSaveLoad(actual)'),'root completion comes from the shared trusted owned native normal-return observer');
check(!tick.includes('stonks_mp_native_after_save_load_seq')&&!tick.includes('stonks_mp_native_after_save_load_controller'),'GML sequence/controller globals cannot supply load completion');
check(tick.includes('BindNativeAfterLoadObserver();')&&tick.indexOf('BindNativeAfterLoadObserver();')<tick.indexOf('nativeClientRejoin->Begin(engineThread,slot)'),'observer binds before an original native load can launch');
check(tick.includes('nativeAfterLoadObserverReady&&(slots&(slots-1))==0')&&observer.includes('engine->GetBuiltin("id",actualSelf,NULL_INDEX,id)'),'missing observer denies startup and actual callback Self supplies controller id');
check(source.includes('LookupNativeRow(a.remoteWorld,a.player,a.incarnation,selected)')&&source.includes('checkpoint->observation.pendingRow.relativeMainPath==path+".save"'),'traded recovery binds the exact native catalog row and file generation');
check(source.includes('if(!self||!afterSaveLoad||!loadOriginalReturned||!loadScriptReturned||!Ready(*self))return;'),'traded adoption requires immediate witness and BOTH original load return boundaries before warmup');
check(source.includes('postWarmup->code==(ownerNativeSave?clientcheckpointload::Code::OwnerNativeWarmupMatched:clientcheckpointload::Code::PostWarmupMatched)')&&source.includes('checkpointStore->BeginResumeEpoch(sealed)'),'only verified post-warmup rejoin owner mints Store-bound resume proof');
check((source.match(/if\(!Calendar\(\*self,\*view\)\)return;/g)||[]).length===2,'traded and no-trade adoption both hold the reconstructed character for a host calendar behind its save');
check(source.includes('found.code==clientcheckpointstore::Code::Missing&&nativeSelection&&!selection')&&source.includes('owner_native_save_unchanged_journal_frontier'),'unobserved owner save requires explicit local catalog intent and unchanged full transaction inventory');
check(source.includes('input.ownerNativeSave=ownerNativeSave')&&source.includes('input.ownerNativeHeld[i]=q')&&source.includes('input.ownerNativeNoPending=true'),'owner-selected source and actual restored holdings are separately sealed; old checkpoint facts are not replaced');
console.log(`PASS ${checks} paired native/source checks`);
const fixture=String.raw`
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <optional>
#include <vector>
#include <string>
#include <map>
#include <filesystem>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <functional>
#include <array>
namespace custody{constexpr std::uint64_t Max=9007199254740991ULL;}
enum{VALUE_REAL,VALUE_INT32,VALUE_INT64,VALUE_BOOL,VALUE_ARRAY,VALUE_REF,VALUE_STRING,VALUE_OBJECT};
struct CInstance{std::int64_t id=100;};
struct RValue{int m_Kind=VALUE_REAL;double value=0;std::string text;std::vector<RValue> cells;RValue()=default;explicit RValue(int n):value(n){}explicit RValue(double n):value(n){}explicit RValue(const char* s):m_Kind(VALUE_STRING),text(s){}explicit RValue(CInstance* p):m_Kind(VALUE_REF),value(static_cast<double>(p->id)){}std::int64_t ToInt64()const{return static_cast<std::int64_t>(value);}double ToDouble()const{return value;}};
void Need(bool b){if(!b)throw 1;}bool Numeric(const RValue& v)`+body('bool Numeric(')+String.raw`
double Number(const RValue& v)`+body('double Number(')+String.raw`
bool AurieSuccess(int code){return code==0;}bool Flag(const RValue& v){Need(v.m_Kind==VALUE_REAL);return v.value==1;}
struct Engine{bool titleExists=true;RValue CallBuiltin(const char* name,std::initializer_list<RValue> args){if(std::string(name)=="instance_destroy"){Need(args.size()==1&&args.begin()->value==300);titleExists=false;return RValue(0.0);}if(std::string(name)=="instance_exists")return RValue(titleExists?1.0:0.0);if(std::string(name)=="instance_find")return RValue(300.0);if(std::string(name)=="array_create"){RValue a;a.m_Kind=VALUE_ARRAY;a.cells.resize(static_cast<std::size_t>(args.begin()->value));return a;}return RValue(152.0);}int GetArraySize(RValue& a,std::size_t& n){n=a.cells.size();return 0;}int GetArrayEntry(RValue& a,std::size_t i,RValue*& cell){if(i>=a.cells.size())return 1;cell=&a.cells[i];return 0;}};
constexpr int Target=0;
enum class Phase{Idle,WaitingHost,WaitingWorld,Loading,Ready,Failed,Reconciling,Rechecking,Repairing,VerifyingRepair};
namespace detail{bool fileOkay=true;bool NativeFilePreflight(const std::filesystem::path&,std::string_view){return fileOkay;}}
struct Profile{std::filesystem::path NativeGameRoot(){return L"C:/fixture";}};
struct Ticket{struct{std::string slotKey="saveslot_0";}context;};
struct Impl{Phase phase=Phase::Loading;bool traded=false,onThread=true,affinity=true,loadConsumed=false,afterSaveLoad=false,startupActive=true,controlPresent=true;std::optional<std::int64_t>controller,startupId,titleId=300;std::optional<Ticket>local{Ticket{}};std::string path="saveslot_0/auto_0",currentSlot="saveslot_0",loadPath=path;Engine ownerEngine;Engine*engine=&ownerEngine;Profile ownerProfile;Profile*profile=&ownerProfile;std::int64_t actualControl=200;std::map<std::string,RValue>arrays;
 // This existing fixture exercises the STRICT no-trade branch only. The
 // traded coordinator/load/epoch components have their own checks and must
 // additionally pass the real native reconnect test before release.
 bool AllowTradedNativeLoad(std::string_view){throw std::runtime_error("unexpected traded branch in strict fixture");}
 void ObserveTradedAfterSaveLoad(std::int64_t){throw std::runtime_error("unexpected traded branch in strict fixture");}
 bool Thread(){return onThread;}bool Affinity(){return affinity;}void At(const char*){}void Reject(){phase=Phase::Failed;}unsigned Count(const char* name){return std::string(name)=="o_pc_menu"?(engine->titleExists?1u:0u):1u;}RValue Member(const RValue& s,const char* name){return std::string(name)=="id"?s:RValue(152.0);}std::string Text(const RValue& v){return v.text;}RValue Global(const char* name){if(std::string(name)=="current_save_slot")return RValue(currentSlot.c_str());if(std::string(name)=="load")return RValue(loadPath.c_str());return arrays.at(name);}std::optional<RValue>Control(std::int64_t* id){if(!controlPresent)return {};*id=actualControl;return RValue(static_cast<double>(actualControl));}
 RValue Call(int,std::initializer_list<RValue> args){Need(args.size()==1);const auto& selected=*args.begin();Need(selected.m_Kind==VALUE_ARRAY&&selected.cells.size()==1&&selected.cells[0].m_Kind==VALUE_OBJECT);return RValue(selected.cells[0].text.c_str());}
 RValue ClickTarget(const RValue& row)`+body('RValue ClickTarget(')+String.raw`
 void RetireTitle()`+body('void RetireTitle()')+String.raw`
 void EmptyPortfolio()`+body('void EmptyPortfolio()')+String.raw`
};
struct Adapter{Impl state;Impl*impl_=&state;bool OwnsLoadContinuation()const noexcept`+body('bool NativeClientRejoin::OwnsLoadContinuation()')+String.raw`
 bool BeforeStartgameStep(CInstance* self)`+body('bool NativeClientRejoin::BeforeStartgameStep(')+String.raw`
 bool AllowNativeLoad(std::string_view actual)`+body('bool NativeClientRejoin::AllowNativeLoad(')+String.raw`
 void ObserveAfterSaveLoad(std::int64_t actual)noexcept`+body('void NativeClientRejoin::ObserveAfterSaveLoad(')+String.raw`
};
std::uint64_t UInt(const RValue& value){const auto n=Number(value);Need(n>=0&&std::floor(n)==n);return static_cast<std::uint64_t>(n);}
struct WorldView{struct{struct{double nativeDate=100;}clock;}snapshot;};
struct CalendarEngine{RValue CallBuiltin(const char* name,std::initializer_list<RValue>){const std::string n=name;return RValue(n=="date_get_year"?1993:n=="date_get_month"?1:25);}};
struct CalendarProbe{CalendarEngine ownedEngine;CalendarEngine* engine=&ownedEngine;double globalDate=108.29,localDate=108.29,localTimer=14;bool calendarWaiting=false;struct{std::function<void(const std::string&)>log;}callbacks;
 void At(const char*){}RValue Global(const char*){return RValue(globalDate);}RValue Member(const RValue&,const char* name){return RValue(std::string(name)=="timer"?localTimer:localDate);}
 bool Calendar(const RValue& self,const WorldView& host)`+body('bool Calendar(')+String.raw`
};
unsigned checks=0;void Check(bool b,const char* n){if(!b)throw std::runtime_error(n);++checks;std::cout<<"PASS "<<n<<'\n';}bool Throws(auto f){try{f();return false;}catch(...){return true;}}
int main(){try{
 CalendarProbe calendar;WorldView host;unsigned notices=0;calendar.callbacks.log=[&](const auto&){++notices;};
 Check(!calendar.Calendar(RValue(),host)&&calendar.calendarWaiting,"later valid autosave waits for host without changing its dates");Check(!calendar.Calendar(RValue(),host)&&notices==1&&calendar.globalDate==108.29&&calendar.localDate==108.29&&calendar.localTimer==14,"repeated wait neither rewrites the character nor floods logs");host.snapshot.clock.nativeDate=108.01;Check(calendar.Calendar(RValue(),host)&&!calendar.calendarWaiting&&notices==2,"same host day releases the calendar wait");host.snapshot.clock.nativeDate=109;Check(calendar.Calendar(RValue(),host),"host ahead also permits normal adoption");calendar.localDate=107;Check(Throws([&]{calendar.Calendar(RValue(),host);}),"inconsistent native dates still fail");calendar.localDate=108.29;calendar.localTimer=-1;Check(Throws([&]{calendar.Calendar(RValue(),host);}),"incomplete native timer still fails");calendar.localTimer=14;host.snapshot.clock.nativeDate=std::nan("");Check(Throws([&]{calendar.Calendar(RValue(),host);}),"invalid host clock cannot release wait");
 Impl menu;menu.RetireTitle();Check(!menu.engine->titleExists,"production retirement destroys only explicit captured menu after load");menu.RetireTitle();Check(!menu.engine->titleExists,"already-retired menu does not trigger other destruction");Impl replaced;replaced.titleId=301;Check(Throws([&]{replaced.RetireTitle();})&&replaced.engine->titleExists,"replacement menu identity rejected without destruction");Impl catalog;RValue row;row.m_Kind=VALUE_OBJECT;row.text="saveslot_0/auto_0";Check(Throws([&]{catalog.Call(Target,{row});}),"native shape rejects struct passed directly as selection");Check(catalog.ClickTarget(row).text==row.text,"actual production adapter wraps exact row in singleton array");CInstance startup;Adapter a;Check(a.BeforeStartgameStep(&startup)&&a.state.startupId==100,"actual leased startup Step permitted");Check(!a.AllowNativeLoad("saveslot_1/auto_0")&&!a.state.loadConsumed,"another actual load path denied without consuming owned lease");Check(a.AllowNativeLoad(a.state.path)&&a.state.loadConsumed&&a.state.controller==200,"exact original native path consumes lease once on actual controller");Check(!a.AllowNativeLoad(a.state.path),"second native load cannot reuse lease");a.ObserveAfterSaveLoad(200);Check(a.state.afterSaveLoad&&a.state.phase==Phase::Loading,"fresh matching native callback witnessed before later warmup checks");a.state.phase=Phase::Ready;Check(a.OwnsLoadContinuation()&&a.BeforeStartgameStep(&startup),"actual owned startup remains allowed for original post-load cleanup");CInstance other;other.id=101;Check(!a.BeforeStartgameStep(&other)&&a.state.phase==Phase::Failed,"replacement startup cannot steal retained cleanup lease");
 Adapter wrong;Check(wrong.AllowNativeLoad(wrong.state.path),"wrong-controller fixture owns actual load");wrong.ObserveAfterSaveLoad(201);Check(wrong.state.phase==Phase::Failed&&!wrong.state.afterSaveLoad,"wrong native callback controller fails owned load");Adapter early;early.ObserveAfterSaveLoad(200);Check(early.state.phase==Phase::Failed&&!early.state.afterSaveLoad,"callback without consumed original load cannot complete rejoin");Adapter off;off.state.onThread=false;Check(!off.AllowNativeLoad(off.state.path)&&!off.state.loadConsumed,"other thread cannot consume native path lease");Adapter alias;detail::fileOkay=false;Check(!alias.AllowNativeLoad(alias.state.path)&&alias.state.phase==Phase::Failed&&!alias.state.loadConsumed,"changed native file preflight denies original load without consuming valid proof");detail::fileOkay=true;
 Impl p;for(const auto* name:{"company_ac","company_short","company_short_borrowed","company_pending_shares","company_pending_own"}){RValue array;array.m_Kind=VALUE_ARRAY;array.cells.resize(30);p.arrays[name]=array;}Check(!Throws([&]{p.EmptyPortfolio();}),"actual bounded zero long/short/pending arrays accepted");for(const auto& [name,array]:p.arrays){auto copy=p;copy.arrays[name].cells[2]=RValue(1.0);Check(Throws([&]{copy.EmptyPortfolio();}),"any actual owned/pending native quantity blocks no-trade adoption");}auto copy=p;copy.arrays.erase("company_short");Check(Throws([&]{copy.EmptyPortfolio();}),"missing required native ownership field not fabricated as zero");copy=p;copy.arrays["company_ac"].cells[0].m_Kind=VALUE_BOOL;Check(Throws([&]{copy.EmptyPortfolio();}),"bool ownership not coerced to numeric zero");copy=p;copy.arrays["company_ac"].cells.resize(4097);Check(Throws([&]{copy.EmptyPortfolio();}),"actual native backing budget enforced");std::cout<<checks<<" actual-source rejoin lease/witness/portfolio checks passed; no native engine execution\n";return 0;}catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}catch(...){std::cerr<<"FAIL unexpected source guard\n";return 1;}}
`;
fs.writeFileSync(path.join(out,'rejoin-lease-check.cpp'),fixture);
