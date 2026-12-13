// Compile the ACTUAL host recovery prefix and identity/intent helpers against
// a real custody Store. Only engine/roster ownership and later native actions
// are stubs; no recovered/missing branch is rewritten in the fixture.
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict'),crypto=require('node:crypto');
const root=path.resolve(__dirname,'..'),out=path.join(root,'build/custody-recover');fs.mkdirSync(out,{recursive:true});
const source=fs.readFileSync(path.join(__dirname,'native-gameplay.cpp'),'utf8');
function fn(marker){const at=source.indexOf(marker);assert(at>=0,marker);const start=source.indexOf('{',at);let depth=1,i=start+1,quote='',comment='';for(;depth&&i<source.length;i++){const c=source[i],next=source[i+1];if(comment==='line'){if(c==='\n')comment='';continue;}if(comment==='block'){if(c==='*'&&next==='/'){comment='';i++;}continue;}if(quote){if(c==='\\'){i++;continue;}if(c===quote)quote='';continue;}if(c==='/'&&next==='/'){comment='line';i++;continue;}if(c==='/'&&next==='*'){comment='block';i++;continue;}if(c==='"'||c==="'"){quote=c;continue;}if(c==='{')depth++;if(c==='}')depth--;}assert.equal(depth,0,marker);return source.slice(at,i);}
const helpers=['void Need(','bool Nonzero(','Key ReadKey(','std::string Json(','std::string Error(','std::uint64_t UInt(','const std::string& Str(','custody::Intent CustodyIntent('].map(fn).join('\n');
const identity=fn('bool CustodyIdentity('),context=fn('bool CustodyContext('),action=fn('std::string CustodyAction(');
const boundary=action.indexOf('Need(ticket&&custodyStore);');assert(boundary>0);
// The separate company-closure query uses native merger facts. Compile the
// stock order path from its first statement through the fresh execution gate.
const start=action.indexOf('std::optional<custody::Intent> executeIntent;');
assert(start>0&&start<boundary);
const prefix=action.slice(0,action.indexOf('{')+1)+action.slice(start,boundary);
assert(prefix.includes('executeIntent=CustodyIntent(o);'));
const missing=prefix.indexOf('if(kind=="custody_recover")return Error("custody_receipt_missing");');
assert(missing>=0&&missing<prefix.indexOf('if(!CustodyContext(c)||!Sync())'));
assert(prefix.includes('custodyStore->LookupExecuted(context,*executeIntent)'));assert(!prefix.includes('custodyStore->Execute('));assert(!prefix.includes('PublishQuote('));assert(!prefix.includes('GetTickCount'));
assert(identity.includes('std::find(roster->approvedActors.begin()'));assert(identity.includes('db->ReadActor(c.player).has_value()'));
const header=String.raw`#pragma once
#include "`+path.join(root,'ledger/shared-stock-custody.hpp').replaceAll('\\','/')+String.raw`"
#include "`+path.join(root,'gameplay/action-json.hpp').replaceAll('\\','/')+String.raw`"
#include "`+path.join(root,'src/session-application.hpp').replaceAll('\\','/')+String.raw`"
#include <algorithm>
#include <memory>
#include <stdexcept>
namespace stonks::recoverfixture {
namespace aj=gameplay::actionjson;using Key=custody::Key;
`+helpers+String.raw`
struct FakeActorDb {std::vector<Key> actors;std::optional<int> ReadActor(const Key& p){return std::find(actors.begin(),actors.end(),p)!=actors.end()?std::optional<int>(1):std::nullopt;}};
struct FakeRoster {Key session{},hostIdentity{};std::vector<Key> approvedActors;};
struct FakeSession {
 std::optional<FakeRoster> roster;
 std::optional<FakeRoster> GetHostBootstrap(){return roster;}
 std::uint64_t requiredChange=0;
 void RequireStockCheckpoint(std::uint64_t change){requiredChange=change;}
};
struct FakeTicket {struct {Key session{},host{};}context;Key worldId{};};
struct Harness {
 std::uint64_t playerChangeSerial=17;
 bool nativeClientOwnedAllowed=true,configured=true,failed=true;std::optional<FakeTicket> ticket;std::optional<int> source=1;
 custody::Store* custodyStore=nullptr;FakeSession* session=nullptr;FakeActorDb* actors=nullptr;
 unsigned storeFetches=0,ownedChecks=0,syncCalls=0,postEligibility=0;bool worldLive=false;
 FakeActorDb* Store(){++storeFetches;return actors;}
 bool OwnedWorld(){++ownedChecks;return worldLive;}
 bool Sync(){++syncCalls;return true;}
`+identity+'\n'+context+'\n'+prefix+String.raw`
 ++postEligibility;return Error("fixture_post_eligibility");}
 std::string Dispatch(const game::AuthenticatedActionContext& c,std::string_view wire){try{auto o=aj::Parse(wire);if(!o)return Error("fixture_malformed");const auto* kind=aj::String(*o,"kind");if(!kind)return Error("fixture_malformed");return CustodyAction(c,*o,*kind);}catch(...){return Error("fixture_rejected");}}
};
}
`;
fs.writeFileSync(path.join(out,'actual-recovery-prefix.hpp'),header);
const report={sourceSha256:crypto.createHash('sha256').update(source).digest('hex'),prefixSha256:crypto.createHash('sha256').update(prefix).digest('hex'),identitySha256:crypto.createHash('sha256').update(identity).digest('hex'),helpersSha256:crypto.createHash('sha256').update(helpers).digest('hex'),actualRecoveryPrefix:true,actualIdentity:true,actualIntentParser:true,laterNativeBodyStubbed:true};
fs.writeFileSync(path.join(out,'source-proof.json'),JSON.stringify(report,null,2));console.log('Actual custody recovery branch/helper extraction and ordering guards PASS');
