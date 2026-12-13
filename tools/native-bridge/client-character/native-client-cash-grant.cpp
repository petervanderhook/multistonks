#include "native-client-cash-grant.hpp"
#include "../ledger/shared-stock-custody.hpp"
#include "../gameplay/action-json.hpp"
#include <algorithm>
#include <stdexcept>

namespace stonks::cashgrant {
namespace {
namespace j=gameplay::actionjson;
constexpr auto Max=ledger::MaxExactId;
void Need(bool b){if(!b)throw 1;}
template<class T>bool Nonzero(const T& k){return std::any_of(k.begin(),k.end(),[](auto b){return b!=0;});}
bool Positive(std::uint64_t n){return n&&n<=Max;}
bool Preset(std::uint64_t n){return n==250000||n==500000||n==750000||n==1000000;}
bool Valid(const Context& c){return Nonzero(c.session)&&Nonzero(c.world)&&Nonzero(c.player)&&Positive(c.configurationRevision)&&Positive(c.creationEpoch)&&Positive(c.incarnation)&&Preset(c.presetCash)
    &&c.BaseCash()>=250000&&c.BaseCash()<=1000000000;}
template<class T>std::string Hex(const T& k){constexpr char h[]="0123456789abcdef";std::string s;for(auto n:k){s+=h[n>>4];s+=h[n&15];}return s;}
template<class T>T Unhex(const std::string* s){T k{};Need(s&&s->size()==k.size()*2);auto digit=[](char c)->unsigned{if(c>='0'&&c<='9')return static_cast<unsigned>(c-'0');Need(c>='a'&&c<='f');return static_cast<unsigned>(c-'a'+10);};for(std::size_t i=0;i<k.size();++i)k[i]=static_cast<unsigned char>(digit((*s)[i*2])*16+digit((*s)[i*2+1]));return k;}
std::uint64_t UInt(const j::Object& o,const char* k){auto n=j::Integer(o,k);Need(n.has_value());return *n;}
void Kind(const j::Object& o,const char* k){const auto* n=j::String(o,"kind");Need(n&&*n==k&&UInt(o,"schema")==1);}
std::string Frame(const Fact& f){return "{\"kind\":\"native_cash_grant\",\"schema\":1,\"world\":\""+Hex(f.world)+"\",\"player\":\""+Hex(f.player)+"\",\"configurationRevision\":"+std::to_string(f.configurationRevision)+",\"creationEpoch\":"+std::to_string(f.creationEpoch)+",\"incarnation\":"+std::to_string(f.incarnation)+",\"presetCash\":"+std::to_string(f.presetCash)+",\"startingCash\":"+std::to_string(f.startingCash)+",\"grantRequestId\":"+std::to_string(f.grantRequestId)+",\"actorRevision\":"+std::to_string(f.actorRevision)+",\"worldRevision\":"+std::to_string(f.worldRevision)+",\"marketRevision\":"+std::to_string(f.marketRevision)+",\"scaled\":"+(f.scaled?"1":"0")+",\"financialReady\":0";}
bool Valid(const Fact& f){return Nonzero(f.world)&&Nonzero(f.player)&&Positive(f.configurationRevision)&&Positive(f.creationEpoch)&&Positive(f.incarnation)&&Preset(f.presetCash)&&f.startingCash<=Max&&Positive(f.grantRequestId)&&Positive(f.actorRevision)&&Positive(f.worldRevision)&&f.marketRevision<=Max;}
std::string Selection(const Context& c){return "{\"kind\":\"native_cash_selection\",\"schema\":1,\"world\":\""+Hex(c.world)+"\",\"player\":\""+Hex(c.player)+"\",\"configurationRevision\":"+std::to_string(c.configurationRevision)+",\"creationEpoch\":"+std::to_string(c.creationEpoch)+",\"incarnation\":"+std::to_string(c.incarnation)+",\"presetCash\":"+std::to_string(c.presetCash)+"}";}
std::uint64_t RequestId(const Context& c){const auto hash=ledger::Fingerprint("STONKS-NATIVE-CASH-GRANT-v1"+Selection(c));std::uint64_t n=0;for(unsigned i=0;i<7;++i)n=(n<<8)|hash[i];n&=Max;return n?n:1;}
struct Evidence {Context context;std::uint64_t previous=0,expectedActor=0,cash=0;};
std::string EncodeEvidence(const Evidence& e){const auto& c=e.context;return "{\"kind\":\"NCG1\",\"schema\":1,\"world\":\""+Hex(c.world)+"\",\"player\":\""+Hex(c.player)+"\",\"configurationRevision\":"+std::to_string(c.configurationRevision)+",\"creationEpoch\":"+std::to_string(c.creationEpoch)+",\"incarnation\":"+std::to_string(c.incarnation)+",\"presetCash\":"+std::to_string(c.presetCash)+",\"previousIncarnation\":"+std::to_string(e.previous)+",\"expectedActorRevision\":"+std::to_string(e.expectedActor)+",\"cash\":"+std::to_string(e.cash)+"}";}
Evidence DecodeEvidence(std::string_view text,const Context& context){const auto o=j::Parse(text);Need(o&&j::ExactKeys(*o,{"kind","schema","world","player","configurationRevision","creationEpoch","incarnation","presetCash","previousIncarnation","expectedActorRevision","cash"}));Kind(*o,"NCG1");Evidence e;e.context=context;
 Need(Unhex<ledger::Key>(j::String(*o,"world"))==context.world&&Unhex<ledger::Key>(j::String(*o,"player"))==context.player&&UInt(*o,"configurationRevision")==context.configurationRevision&&UInt(*o,"creationEpoch")==context.creationEpoch&&UInt(*o,"incarnation")==context.incarnation&&UInt(*o,"presetCash")==context.presetCash);
 e.previous=UInt(*o,"previousIncarnation");e.expectedActor=UInt(*o,"expectedActorRevision");e.cash=UInt(*o,"cash");Need(e.previous<Max&&e.previous+1==context.incarnation&&EncodeEvidence(e)==text);return e;}
ledger::CharacterRequest Request(const Evidence& e){const auto& c=e.context;ledger::CharacterRequest r;r.session=c.session;r.world=c.world;r.player=c.player;r.id=RequestId(c);r.previousIncarnation=e.previous;r.expectedActorRevision=e.expectedActor;r.canonicalSelection=Selection(c);r.selectionFingerprint=ledger::Fingerprint(r.canonicalSelection);return r;}
Fact ReceiptFact(const Context& c,const Evidence& e,const ledger::Receipt& receipt){
 // ReceiptStore schema4 has one fixed boolean, unlike the intentionally
 // scalar-only action parser. Normalize ONLY its exact generated token, then
 // require full canonical reconstruction of the original receipt bytes.
 auto normalized=receipt.bytes;const std::string yes=",\"scaled\":true",no=",\"scaled\":false";auto at=normalized.find(yes);bool scaled=at!=normalized.npos;
 if(scaled)normalized.replace(at,yes.size(),",\"scaled\":1");else{at=normalized.find(no);Need(at!=normalized.npos);normalized.replace(at,no.size(),",\"scaled\":0");}
 const auto o=j::Parse(normalized);Need(o&&j::ExactKeys(*o,{"kind","incarnation","cash","scaled","ruleRevision","marketRevision"}));const auto* kind=j::String(*o,"kind");Need(kind&&*kind=="character_created"&&UInt(*o,"incarnation")==c.incarnation&&UInt(*o,"cash")==e.cash&&UInt(*o,"scaled")==static_cast<unsigned>(scaled)&&UInt(*o,"ruleRevision")==onboarding::RuleRevision);
 const auto market=UInt(*o,"marketRevision");const auto canonical="{\"kind\":\"character_created\",\"incarnation\":"+std::to_string(c.incarnation)+",\"cash\":"+std::to_string(e.cash)+",\"scaled\":"+(scaled?"true":"false")+",\"ruleRevision\":1,\"marketRevision\":"+std::to_string(market)+"}";Need(canonical==receipt.bytes);
 Fact f{c.world,c.player,c.configurationRevision,c.creationEpoch,c.incarnation,c.presetCash,e.cash,RequestId(c),receipt.actorRevision,receipt.worldRevision,market,scaled,{}};Need(Valid(f));f.grantFingerprint=ledger::Fingerprint(Frame(f));return f;
}
}
std::optional<std::string> Encode(const Fact& f)noexcept{try{if(!Valid(f)||f.grantFingerprint!=ledger::Fingerprint(Frame(f)))return {};auto out=Frame(f)+",\"grantFingerprint\":\""+Hex(f.grantFingerprint)+"\"}";if(out.size()>j::MaxBytes)return {};return out;}catch(...){return {};}}
std::optional<Fact> Decode(std::string_view text)noexcept{try{const auto o=j::Parse(text);if(!o||!j::ExactKeys(*o,{"kind","schema","world","player","configurationRevision","creationEpoch","incarnation","presetCash","startingCash","grantRequestId","actorRevision","worldRevision","marketRevision","scaled","financialReady","grantFingerprint"}))return {};Kind(*o,"native_cash_grant");Need(UInt(*o,"financialReady")==0&&UInt(*o,"scaled")<=1);Fact f;f.world=Unhex<ledger::Key>(j::String(*o,"world"));f.player=Unhex<ledger::Key>(j::String(*o,"player"));f.configurationRevision=UInt(*o,"configurationRevision");f.creationEpoch=UInt(*o,"creationEpoch");f.incarnation=UInt(*o,"incarnation");f.presetCash=UInt(*o,"presetCash");f.startingCash=UInt(*o,"startingCash");f.grantRequestId=UInt(*o,"grantRequestId");f.actorRevision=UInt(*o,"actorRevision");f.worldRevision=UInt(*o,"worldRevision");f.marketRevision=UInt(*o,"marketRevision");f.scaled=UInt(*o,"scaled")==1;f.grantFingerprint=Unhex<ledger::Digest>(j::String(*o,"grantFingerprint"));const auto canonical=Encode(f);Need(canonical&&*canonical==text);return f;}catch(...){return {};}}
bool Matches(const Fact& f,const Context& c)noexcept{try{return Valid(c)&&Valid(f)&&f.world==c.world&&f.player==c.player&&f.configurationRevision==c.configurationRevision&&f.creationEpoch==c.creationEpoch&&f.incarnation==c.incarnation&&f.presetCash==c.presetCash&&f.grantRequestId==RequestId(c)&&Encode(f).has_value();}catch(...){return false;}}
Result Acquire(ledger::ReceiptStore& db,const Context& c,bool registered)noexcept{try{
 if(!Valid(c)||db.CurrentSession()!=c.session)return {};if(registered)return {Code::Returning,{}};
 const auto policy=db.ReadOnboarding();if(!policy||policy->config.world!=c.world||policy->config.baseCash!=c.BaseCash())return {};
 const auto actor=db.ReadActor(c.player);if(!actor)return {};const auto prior=db.ReadCharacter(c.player);Evidence evidence{c};
 if(prior&&!prior->retired){if(prior->incarnation!=c.incarnation)return {Code::Conflict,{}};evidence=DecodeEvidence(actor->bytes,c);if(evidence.cash!=prior->openingCash)return {Code::Conflict,{}};
 }else{evidence.previous=prior?prior->incarnation:0;evidence.expectedActor=actor->revision;if(evidence.previous>=Max||evidence.previous+1!=c.incarnation)return {Code::Conflict,{}};}
 const bool existing=prior&&!prior->retired;const auto request=Request(evidence);std::optional<Evidence> created;
 const auto outcome=db.InitializeCharacter(request,[&](std::uint64_t cash){Need(!existing);auto value=evidence;value.cash=cash;created=value;return EncodeEvidence(value);});
 if((outcome.code!=ledger::ResultCode::Committed&&outcome.code!=ledger::ResultCode::Duplicate)||!outcome.receipt)return {outcome.code==ledger::ResultCode::StorageFailure?Code::StorageFailure:Code::Conflict,{}};
 const auto current=db.ReadActor(c.player);Need(current.has_value());
 if(created)evidence=*created;else if(!existing)evidence=DecodeEvidence(current->bytes,c);
 Need(current->bytes==EncodeEvidence(evidence));auto fact=ReceiptFact(c,evidence,*outcome.receipt);return {outcome.code==ledger::ResultCode::Duplicate?Code::Existing:Code::Granted,fact};
 }catch(...){return {Code::Unavailable,{}};}}
ledger::ResultCode ObserveDaily(ledger::ReceiptStore& db,const ledger::Key& session,const ledger::Key& world,onboarding::Market market)noexcept{try{
 const auto policy=db.ReadOnboarding();if(!policy||policy->config.world!=world||db.CurrentSession()!=session)return ledger::ResultCode::InvalidInput;
 if(policy->latest){if(market.date==policy->latest->date)return ledger::ResultCode::Duplicate;if(market.date<policy->latest->date)return ledger::ResultCode::Conflict;}
 const auto revision=db.WorldRevision();if(revision>=Max)return ledger::ResultCode::Capacity;market.revision=revision+1;return db.RecordSettledMarket(session,revision,market);
 }catch(...){return ledger::ResultCode::StorageFailure;}}
RetirementResult RetireOwnedCharacter(ledger::ReceiptStore& db,custody::Store& shared,const Context& c)noexcept{try{
 if(!Valid(c)||c.incarnation>=Max||db.CurrentSession()!=c.session)return {};
 const auto policy=db.ReadOnboarding();const auto world=shared.ReadWorld();
 if(!policy||policy->config.world!=c.world||policy->config.baseCash!=c.BaseCash()||!world||world->world!=c.world||world->host==c.player)return {};
 auto disposition=shared.ReadRetirement(c.world,c.player,c.incarnation);
 if(disposition){
  const auto state="NCR1|"+Selection(c)+"|custodyWorldRevision="+std::to_string(disposition->worldRevision);
  if(const auto old=db.ReadRetirement(c.player,c.incarnation))return old->bytes==state
      ?RetirementResult{RetirementCode::Duplicate,true,true,disposition->worldRevision}:RetirementResult{RetirementCode::Conflict,true,false,disposition->worldRevision};
 }
 const auto grant=db.ReadCharacter(c.player);const auto actor=db.ReadActor(c.player);const auto player=shared.ReadPlayer(c.world,c.player);
 if(!grant||grant->retired||grant->incarnation!=c.incarnation||!actor||!player||player->incarnation!=c.incarnation)return {RetirementCode::Conflict,disposition.has_value(),false,disposition?disposition->worldRevision:0};
 const auto evidence=DecodeEvidence(actor->bytes,c);if(evidence.cash!=grant->openingCash)return {RetirementCode::Conflict,false,false,0};
 const auto released=shared.RetirePlayer(c.world,c.player,c.incarnation);
 if(released!=custody::Code::Committed&&released!=custody::Code::Duplicate)return {};
 disposition=shared.ReadRetirement(c.world,c.player,c.incarnation);if(!disposition)return {RetirementCode::Pending,true,false,0};
 const auto state="NCR1|"+Selection(c)+"|custodyWorldRevision="+std::to_string(disposition->worldRevision);
 const auto fingerprint=ledger::Fingerprint("STONKS-NATIVE-OWNER-RETIRE-v1|"+state);std::uint64_t requestId=0;
 for(unsigned i=0;i<7;++i)requestId=(requestId<<8)|fingerprint[i];requestId&=Max;if(!requestId)requestId=1;
 const ledger::Request request{c.session,c.player,requestId,fingerprint};
 const auto retired=db.RetireCharacter(request,c.incarnation,actor->revision,state);
 if(retired.code!=ledger::ResultCode::Committed&&retired.code!=ledger::ResultCode::Duplicate)
  return {RetirementCode::Pending,true,false,disposition->worldRevision};
 const auto saved=db.ReadRetirement(c.player,c.incarnation);const auto after=db.ReadCharacter(c.player);
 if(!saved||saved->bytes!=state||!after||!after->retired||after->incarnation!=c.incarnation)return {RetirementCode::Pending,true,false,disposition->worldRevision};
 return {RetirementCode::Retired,true,true,disposition->worldRevision};
 }catch(...){return {RetirementCode::Pending,false,false,0};}}
const char* Name(Code c)noexcept{switch(c){case Code::Granted:return "granted";case Code::Existing:return "existing";case Code::Returning:return "returning";case Code::Unavailable:return "unavailable";case Code::Conflict:return "conflict";case Code::StorageFailure:return "storage_failure";}return "unavailable";}
}
