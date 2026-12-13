#include "native-private-resources-data.hpp"
#include <bcrypt.h>
#include <bit>
#include <iostream>
#include <limits>
#include <stdexcept>
namespace r=stonks::actorcontext::privateresources;namespace d=r::detail;namespace h=stonks::hostopening;namespace t=stonks::retirement;
namespace {unsigned checks=0;void Check(bool b,const char* label){++checks;if(!b)throw std::runtime_error(label);}h::Key Key(unsigned n){h::Key k{};k[0]=static_cast<unsigned char>(n);return k;}
struct Fixture {h::Record source;t::Binding binding;};
void Seal(Fixture& f){const auto encoded=h::Encode(f.source.opening);Check(encoded.code==h::CodecCode::Accepted,"fixture HOP encode");Check(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(encoded.bytes.data())),static_cast<ULONG>(encoded.bytes.size()),f.source.fingerprint.data(),32)>=0,"fixture genuine canonical SHA");f.binding.actor.localCreationFingerprint=f.source.fingerprint;}
Fixture Input(){
 Fixture f;auto& p=f.source.opening.provenance;p.world=Key(1);p.session=Key(2);p.host=Key(3);p.selectionFingerprint[0]=1;p.requestId=1;p.creationEpoch=2;p.controllerId=123;p.edition=h::Edition::Gog;p.gostartEntryRva=0x869330;p.afterCreationReturnRva=0x86d5e8;p.nativeSaveCallRva=0x86d687;
 f.source.receiptId=Key(4);f.binding={{p.world,p.host,p.host,f.source.receiptId,{},1,1,2},p.session,p.creationEpoch,0,p.controllerId,p.edition};
 h::Value::Object globals;
 globals.emplace_back("houses",h::Value{h::Value::Array{h::Value{std::string("exact_native_encoded_house")}}});
 globals.emplace_back("cars",h::Value{h::Value::Array{}});
 h::Value::Object inventory;
 inventory.emplace_back("schema",h::Value{std::int32_t(1)});
 inventory.emplace_back("coverage",h::Value{std::string("Partial")});
 inventory.emplace_back("boundary",h::Value{std::string("after_callbacks_before_native_save")});
 inventory.emplace_back("complete",h::Value{false});inventory.emplace_back("ready",h::Value{false});inventory.emplace_back("stableCatalogIdentityProved",h::Value{false});
 h::Value::Object pair;pair.emplace_back("key",h::Value{std::string("owned_item_key")});pair.emplace_back("count",h::Value{std::int64_t(7)});
 inventory.emplace_back("entries",h::Value{h::Value::Array{h::Value{std::move(pair)}}});
 inventory.emplace_back("unavailable",h::Value{h::Value::Array{}});
 f.source.opening.fields.emplace_back("globals",h::Value{std::move(globals)});
 f.source.opening.fields.emplace_back("inventoryObservations",h::Value{std::move(inventory)});
 Seal(f);return f;
}
h::Value& Field(h::Value::Object& o,const char* name){for(auto& [key,v]:o)if(key==name)return v;throw std::runtime_error("fixture field");}h::Value::Object& Obs(Fixture& f){return std::get<h::Value::Object>(Field(f.source.opening.fields,"inventoryObservations").data);}h::Value::Array& Entries(Fixture& f){return std::get<h::Value::Array>(Field(Obs(f),"entries").data);}
template<class F>void Reject(F change,r::Code code){auto f=Input();change(f);try{d::FromSource(f.source,f.binding,false);Check(false,"invalid source unexpectedly accepted");}catch(const d::Failure& error){Check(error.code==code,"precise source refusal before native allocation");}}
}
int main(){try{auto f=Input();auto data=d::FromSource(f.source,f.binding,false);Check(data&&data->houses.size()==1&&data->cars.empty()&&data->inventory.size()==1,"single actual HOP boundary supplies all three roots");Check(std::holds_alternative<std::int64_t>(data->inventory[0].count.data),"inventory count kind retained");
 Reject([](auto& x){x.binding.actor.world=Key(8);},r::Code::WrongSource);Reject([](auto& x){x.binding.actor.localCreation=Key(8);},r::Code::WrongSource);Reject([](auto& x){x.binding.session=Key(8);},r::Code::WrongSource);Reject([](auto& x){x.binding.controller++;},r::Code::WrongSource);Reject([](auto& x){x.binding.creationEpoch++;},r::Code::WrongSource);Reject([](auto& x){x.binding.actor.player=Key(8);},r::Code::WrongSource);Reject([](auto& x){x.source.fingerprint[0]^=1;},r::Code::WrongSource);
 Reject([](auto& x){Field(Obs(x),"unavailable")=h::Value{h::Value::Array{h::Value{std::string("player_inventory")}}};Seal(x);},r::Code::MissingCapture);Reject([](auto& x){auto& o=Obs(x);o.erase(o.begin());Seal(x);},r::Code::UnsupportedData);Reject([](auto& x){Field(Obs(x),"ready")=h::Value{true};Seal(x);},r::Code::UnsupportedData);Reject([](auto& x){auto& o=std::get<h::Value::Object>(Entries(x)[0].data);Field(o,"count")=h::Value{true};Seal(x);},r::Code::UnsupportedData);Reject([](auto& x){Entries(x).push_back(Entries(x)[0]);Seal(x);},r::Code::UnsupportedData);
 auto empty=Input();Entries(empty).clear();Seal(empty);Check(d::FromSource(empty.source,empty.binding,false)->inventory.empty(),"explicit available empty inventory accepted, absence never guessed empty");
 for(const h::Value value:{h::Value{std::int32_t(1)},h::Value{std::int64_t(1)},h::Value{1.0},h::Value{-0.0},h::Value{std::int64_t(INT64_MIN)},h::Value{std::string("1")}}){auto token=d::ScalarToken(value);Check(!token.empty(),"supported typed DATA has exact canonical token");}Check(d::ScalarToken(h::Value{std::int32_t(1)})!=d::ScalarToken(h::Value{std::int64_t(1)})&&d::ScalarToken(h::Value{1.0})!=d::ScalarToken(h::Value{std::string("1")}),"key types never conflated");Check(d::ScalarToken(h::Value{-0.0})!=d::ScalarToken(h::Value{0.0}),"negative zero retained in DATA equality");
 auto changed=*data;changed.inventory[0].count=h::Value{std::int32_t(7)};Check(!d::Same(*data,changed),"same numeric value wrong kind fails typed equality");changed=*data;changed.houses.push_back("owned_only_marker");Check(!d::Same(*data,changed),"observational lease can detect an owned mutation");auto summaries=d::Summaries(*data,f.source.opening.provenance);Check(summaries[0].entries==1&&summaries[1].entries==0&&summaries[2].entries==1,"typed owned summary counts");Check(summaries[0].fingerprint!=summaries[1].fingerprint,"resource role hashes distinct");
 d::Ownership owned;std::vector<unsigned> destroyed;for(unsigned i=0;i<3;++i)owned.Acquire(i,[]{});Check(owned.Complete()&&!owned.Empty()&&!owned.Uncertain(),"all actual successful creations owned");Check(owned.Close([&](unsigned i){destroyed.push_back(i);return true;}),"explicit cleanup succeeds");Check(destroyed==std::vector<unsigned>({2,1,0}),"only owned resources destroyed, reverse creation order");Check(owned.Close([&](unsigned){Check(false,"no duplicate destroy");return true;}),"second close never destroys reused IDs");
 for(unsigned failure=0;failure<3;++failure){d::Ownership partial;unsigned creates=0,closes=0;for(unsigned i=0;i<3;++i){try{partial.Acquire(i,[&]{++creates;if(i==failure)throw 1;});}catch(...){break;}}Check(partial.Uncertain()&&creates==failure+1,"ambiguous creation fenced");Check(!partial.Close([&](unsigned){++closes;return true;})&&closes==failure,"known prior allocations cleaned, never guess failed creation handle");auto count=closes;partial.Close([&](unsigned){++closes;return true;});Check(closes==count,"uncertain creation never retried or deleted");}
 for(unsigned failure=0;failure<3;++failure){d::Ownership uncertain;for(unsigned i=0;i<3;++i)uncertain.Acquire(i,[]{});std::array<unsigned,3> calls{};Check(!uncertain.Close([&](unsigned i){++calls[i];if(i==failure)throw 1;return true;})&&uncertain.Uncertain(),"destroy exception fenced but other owned resources cleaned");uncertain.Close([&](unsigned i){++calls[i];return true;});Check(calls==std::array<unsigned,3>{1,1,1},"never retry ambiguous destroy against a possibly reused ID");}
 r::Result result;Check(!result.resourceOwnershipComplete&&!result.wholeActorReady&&!result.worldContinuation&&!result.savePermission&&!result.transportAuthority,"three-resource clone grants no larger authority");std::cout<<checks<<" private resource source/type/ownership DATA guards PASS; no native calls\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}catch(const d::Failure& e){std::cerr<<"FAIL fixed_stage="<<e.stage<<'\n';return 1;}}
