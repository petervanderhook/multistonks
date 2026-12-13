// Generate DATA-only fixtures from exact existing production serialization.
const fs=require('fs'),path=require('path'),assert=require('assert/strict');
require('../actor-initialization/check-client-checkpoint-store-source.cjs');
require('./check-native-trade-journal.cjs');
const root=path.resolve(__dirname,'..'),out=path.join(root,'build/native-checkpoint-reconcile');fs.mkdirSync(out,{recursive:true});
const old=fs.readFileSync(path.join(root,'build/native-trade-journal/native-trade-journal-check.cpp'),'utf8'),stop=old.indexOf('int main(){try{');assert(stop>0);
fs.writeFileSync(path.join(out,'writer-fixture.hpp'),old.slice(0,stop));
const market=fs.readFileSync(path.join(root,'gameplay/native-market.cpp'),'utf8'),start=market.indexOf('trade::Key FreshWorldIssuer('),end=market.indexOf('onboarding::Market SettledMarket(',start);assert(start>0&&end>start);
fs.writeFileSync(path.join(out,'issuer-fixture.cpp'),'#include "'+path.join(root,'gameplay/native-market.hpp').replaceAll('\\','/')+'"\n#include <algorithm>\n#include <bcrypt.h>\n#include <stdexcept>\nnamespace stonks::gameplay {namespace {constexpr unsigned Slots=30;bool Key(const trade::Key& key){return std::any_of(key.begin(),key.end(),[](auto n){return n!=0;});}}\n'+market.slice(start,end)+'\n}\n');
const core=fs.readFileSync(path.join(__dirname,'native-checkpoint-reconcile.cpp'),'utf8'),session=fs.readFileSync(path.join(__dirname,'native-checkpoint-reconcile-session.cpp'),'utf8');let checks=0;
function check(b,s){assert(b,s);++checks;}
for(const bad of ['ExecuteRequest','QuoteRequest','RegisterRequest','CallBuiltin','CallGameScript','CreateFile','WriteFile','CopyJournalInventory('])check(!core.includes(bad)&&!session.includes(bad),'read-only coordinator excludes '+bad);
for(const required of ['clientcustody::RecoverRequest','clientcustody::StatusRequest','gameplay::FreshWorldIssuer(world.world,c.slot,c.generation)','clientreconcile::Compare','history.frontier.epoch','Code::OutcomeUnknown','Same(response->source,*s.bootstrap)','after.snapshot.world==source.snapshot.world'])check(core.includes(required),'actual fixed coordinator path '+required);
check(session.includes('session.SubmitNativeAction(readonlyRequest)'),'production submits actual native action');check(session.includes('session.TakeNativeActionResultFor(expected)'),'production consumes only expectedID');check((session.match(/session.GetJoinBootstrap\(\)/g)||[]).length===2,'actual fresh bootstrap brackets root callbacks');
console.log('PASS',checks,'native checkpoint coordinator source guards; generated actual NCWE1 and issuer DATA fixtures');

