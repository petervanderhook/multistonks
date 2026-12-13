// Executes the actual production completion predicate with detached DATA only.
// No YYTK RValue construction, native calls, files or character creation.
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const source=fs.readFileSync(path.join(__dirname,'native-client-character.cpp'),'utf8');
const out=path.join(__dirname,'../build/native-client-character-completion');fs.mkdirSync(out,{recursive:true});
function body(marker){const p=source.indexOf(marker);assert(p>=0,marker);const start=source.indexOf('{',p);let d=1,i=start+1;for(;d&&i<source.length;i++){if(source[i]==='{')d++;if(source[i]==='}')d--;}assert.equal(d,0);return source.slice(start,i);}
const complete=body('bool OpeningComplete('),ready=body('bool Ready('),tick=body('void Tick(DWORD t)'),current=body('std::optional<LocalCharacter> NativeClientCharacter::Current()');
assert(!ready.includes('startgame2')&&!ready.includes('newday'),'selecting readiness unchanged');
assert(!current.includes('OpeningComplete'),'running character does not gain new startup gates');
assert(tick.indexOf('OpeningComplete(*control)')>tick.indexOf('State(Phase::WaitingNativeSave'),'completion check only after native forms finish');
assert(tick.includes('if(OpeningComplete(*control)&&GetTickCount64()>=nextSaveCheck&&saveChecks<40)'),'waiting startup does not consume save-query budget');
assert(tick.includes('listed.ToDouble()==1&&OpeningComplete(*control)'),'completion reread before final handoff');
assert(!complete.includes('Set(')&&!complete.includes('CallGameScriptEx'),'completion observes native state without mutation/replay');
fs.writeFileSync(path.join(out,'completion-check.cpp'),String.raw`
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <iostream>
#include <limits>
#include <stdexcept>
enum{VALUE_REAL=0,VALUE_STRING=1,VALUE_INT32=7,VALUE_INT64=10,VALUE_BOOL=13};
struct RValue{int m_Kind=VALUE_REAL;double number=0;double ToDouble()const{return number;}};
bool Numeric(const RValue& v)`+body('bool Numeric(')+String.raw`
struct Owner{std::map<std::string,RValue> fields;void At(const char*,const RValue* =nullptr){}
 std::optional<RValue>Member(const RValue&,const char* name){const auto i=fields.find(name);return i==fields.end()?std::nullopt:std::optional<RValue>(i->second);}
 bool OpeningComplete(const RValue& self)`+complete+String.raw`
};
unsigned checks=0;void Check(bool b){if(!b)throw std::runtime_error("completion check "+std::to_string(checks+1));++checks;}
int main(){try{RValue self;Owner o;Check(!o.OpeningComplete(self));o.fields["startgame2"]={VALUE_REAL,0};Check(!o.OpeningComplete(self));o.fields["newday"]={VALUE_REAL,0};Check(o.OpeningComplete(self));
 for(const auto* name:{"startgame2","newday"}){for(double v:{1.0,-1.0,1e-12,-1e-12,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}){o.fields[name]={VALUE_REAL,v};Check(!o.OpeningComplete(self));}for(int kind:{VALUE_BOOL,VALUE_STRING}){o.fields[name]={kind,0};Check(!o.OpeningComplete(self));}for(int kind:{VALUE_REAL,VALUE_INT32,VALUE_INT64}){o.fields[name]={kind,0};Check(o.OpeningComplete(self));}o.fields[name]={VALUE_REAL,0};}
 // Native first-main completion is observed in stages; a save-listed fact
 // alone never makes the partial first day ready.
 o.fields["startgame2"]={VALUE_REAL,1};o.fields["newday"]={VALUE_REAL,1};Check(!o.OpeningComplete(self));o.fields["startgame2"]={VALUE_REAL,0};Check(!o.OpeningComplete(self));o.fields["newday"]={VALUE_REAL,0};Check(o.OpeningComplete(self));
 std::cout<<checks<<" actual-source fresh completion DATA checks passed; no native execution\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
`);
console.log('PASS 6 fresh handoff source/order guards; actual predicate DATA fixture generated');
