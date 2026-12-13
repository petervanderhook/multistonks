const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const root=path.resolve(__dirname,'..'),source=fs.readFileSync(path.join(root,'src/bridge.cpp'),'utf8');
function block(marker){const at=source.indexOf(marker);assert(at>=0,marker);const start=source.indexOf('{',at);let i=start+1,depth=1,quote='',comment='';for(;i<source.length&&depth;i++){const a=source[i],b=source[i+1];if(comment==='line'){if(a==='\n')comment='';continue;}if(comment==='block'){if(a==='*'&&b==='/'){comment='';i++;}continue;}if(quote){if(a==='\\')i++;else if(a===quote)quote='';continue;}if(a==='/'&&b==='/'){comment='line';i++;continue;}if(a==='/'&&b==='*'){comment='block';i++;continue;}if(a==='"'||a==="'"){quote=a;continue;}if(a==='{')depth++;if(a==='}')depth--;}assert.equal(depth,0);return source.slice(at,i);}
const state=block('struct HostCaptureStep {')+';',scope=block('class HostDayCaptureStepScope {')+';',arm=block('void ArmHostDayCaptureBeforeRollover()'),observe=block('void ObserveCapturedHostSettlement(');
let checks=0;function check(value,label){assert(value,label);checks++;}
const clock=block('bool RunClockProbe('),resolver=block('void ResolveBeforeDayRollover()');
check(clock.indexOf('HostDayCaptureStepScope hostCaptureStep(event)')<clock.indexOf('event.Call()'),'actual original Step owns capture scope');
check(clock.indexOf('hostCaptureStep.Returned()')>clock.indexOf('event.Call()'),'After follows whole original Step');
check(resolver.indexOf('ArmHostDayCaptureBeforeRollover()')>resolver.indexOf('Rollover resolver changed calendar'),'arm only after existing checked before-rollover resolver');
check((source.match(/event\.Call\(\);ObserveCapturedHostSettlement\(/g)||[]).length===2,'both nested and outer normal Other10 returns observed');
check(!/event\.Call|CallBuiltin|variable_global_set|variable_instance_set/.test(scope+arm+observe),'observer scopes never run or alter simulation');
check(block('std::optional<stonks::game::NativePublicWorld> ProduceNativeWorld(){').includes('ReadCurrentNativeHostShared(&readResult)'),'publication shares monotonic native reader');
check(source.includes('callbacks.readShared=[]{return ReadCurrentNativeHostShared();}'),'capture uses direct same host reader, not cached packets');
check(source.includes('nativeHostDayCapture && !nativeHostDayCapture->CanShutdown()'),'active observer veto included before unload mutations');
const build=fs.readFileSync(path.join(root,'build.ps1'),'utf8');check(build.includes('day-transition\\native-host-day-capture.cpp'),'production observer linked');
const out=path.join(__dirname,'build/host-day-integration');fs.mkdirSync(out,{recursive:true});
fs.writeFileSync(path.join(out,'integration-check.cpp'),String.raw`
#include <cstdint>
#include <memory>
#include <tuple>
#include <stdexcept>
#include <iostream>
struct CInstance{};struct Functions{void* m_CodeFunction=nullptr;};struct CCode{Functions* m_Functions=nullptr;};
struct Build{};Build builds[2];Build* currentBuild=&builds[0];
void* GetModuleHandleW(void*){return reinterpret_cast<void*>(0x10000000u);}
namespace stonks::hostday{enum class Code{Begun,Faulted};struct Result{Code code=Code::Begun;};}
struct EngineCodeEvent{CInstance* self;CInstance* other;CCode* code;auto Arguments(){return std::tuple(self,other,code);}};
struct Capture{int before=0,after=0,aborted=0;std::uint64_t count=0;bool reject=false;
 stonks::hostday::Result Before(CInstance*,CInstance*,CCode*){++before;return {reject?stonks::hostday::Code::Faulted:stonks::hostday::Code::Begun};}
 stonks::hostday::Result After(CInstance*,CInstance*,CCode*,std::uint64_t n){++after;count=n;return {};}
 void OriginalAborted(){++aborted;}
};
std::unique_ptr<Capture> nativeHostDayCapture;bool nativeHostDayCaptureBound=true;
struct Session{bool Hosting(){return true;}} session;Session* nativeSession=&session;
void ReportHostDayCapture(const stonks::hostday::Result&)noexcept{}
`+state+String.raw`
HostCaptureStep* activeHostCaptureStep=nullptr;
`+arm+observe+scope+String.raw`
int checks=0;void Check(bool value,const char* name){if(!value)throw std::runtime_error(name);++checks;}
void Reset(){Check(activeHostCaptureStep==nullptr,"prior scope released");nativeHostDayCapture=std::make_unique<Capture>();nativeHostDayCaptureBound=true;}
int main(){try{
 CInstance self,other,wrong;Functions stepFunction,dailyFunction;CCode stepCode{&stepFunction},dailyCode{&dailyFunction};
 dailyFunction.m_CodeFunction=reinterpret_cast<void*>(0x10000000u+0x1c50a80u);EngineCodeEvent event{&self,&other,&stepCode};
 Reset();ArmHostDayCaptureBeforeRollover();Check(nativeHostDayCapture->before==0,"callback outside owned Step cannot arm");
 {HostDayCaptureStepScope scope(event);ArmHostDayCaptureBeforeRollover();ObserveCapturedHostSettlement(&self,&dailyCode);scope.Returned();}
 Check(nativeHostDayCapture->before==1&&nativeHostDayCapture->after==1&&nativeHostDayCapture->count==1&&nativeHostDayCapture->aborted==0,"exact normal one-day observation");
 Reset();try{HostDayCaptureStepScope scope(event);ArmHostDayCaptureBeforeRollover();throw 1;}catch(int){}
 Check(nativeHostDayCapture->after==0&&nativeHostDayCapture->aborted==1,"original exception aborts without append");
 Reset();{HostDayCaptureStepScope scope(event);scope.Returned();}Check(nativeHostDayCapture->before==0&&nativeHostDayCapture->after==0,"ordinary nonrollover Step has no snapshot work");
 Reset();{HostDayCaptureStepScope scope(event);ArmHostDayCaptureBeforeRollover();scope.Returned();}Check(nativeHostDayCapture->count==0&&nativeHostDayCapture->after==1,"zero settlement passed as zero for rejection");
 Reset();{HostDayCaptureStepScope scope(event);ArmHostDayCaptureBeforeRollover();ObserveCapturedHostSettlement(&self,&dailyCode);ObserveCapturedHostSettlement(&self,&dailyCode);scope.Returned();}Check(nativeHostDayCapture->count==2,"multiple settlements cannot appear as one");
 Reset();{HostDayCaptureStepScope scope(event);ArmHostDayCaptureBeforeRollover();ObserveCapturedHostSettlement(&wrong,&dailyCode);scope.Returned();}Check(nativeHostDayCapture->count==UINT64_MAX,"wrong controller poisons day witness");
 Reset();{HostDayCaptureStepScope scope(event);ArmHostDayCaptureBeforeRollover();ObserveCapturedHostSettlement(&self,&stepCode);scope.Returned();}Check(nativeHostDayCapture->count==UINT64_MAX,"wrong native body poisons day witness");
 Reset();{HostDayCaptureStepScope outer(event);ArmHostDayCaptureBeforeRollover();{HostDayCaptureStepScope nested(event);nested.Returned();}ObserveCapturedHostSettlement(&self,&dailyCode);outer.Returned();}Check(nativeHostDayCapture->before==1&&nativeHostDayCapture->after==1&&nativeHostDayCapture->count==UINT64_MAX,"nested Step cannot steal or repair outer witness");
 Reset();nativeHostDayCapture->reject=true;{HostDayCaptureStepScope scope(event);ArmHostDayCaptureBeforeRollover();scope.Returned();}Check(nativeHostDayCapture->before==1&&nativeHostDayCapture->after==0&&nativeHostDayCapture->aborted==0,"unarmed rejected capture leaves original flow alone");
 Reset();nativeHostDayCaptureBound=false;{HostDayCaptureStepScope scope(event);ArmHostDayCaptureBeforeRollover();scope.Returned();}Check(nativeHostDayCapture->before==0&&nativeHostDayCapture->after==0,"disabled observer performs no work");
 std::cout<<checks<<" actual-root capture scope/unwind/witness checks passed; no native engine execution\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
`);
console.log(`PASS ${checks} integration source checks; generated actual root scope fixture`);
