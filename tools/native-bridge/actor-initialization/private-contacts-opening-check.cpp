#include "private-contacts-opening.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
namespace o=stonks::contactopening;namespace b=stonks::actorbase;namespace h=stonks::hostopening;namespace c=stonks::creation;
namespace {
unsigned checks=0;void Check(bool v,const char* label){++checks;if(!v)throw std::runtime_error(label);}
h::Value N(double n){h::Value v;v.data=n;return v;}
std::size_t Index(std::string_view n){for(std::size_t i=0;i<b::Allowlist().size();++i)if(b::Allowlist()[i].name==n)return i;throw 1;}
struct Fixture {
 c::Record ticket;h::Provenance p;std::vector<b::Field> fields;b::Record base;o::Dependencies d;std::vector<std::string> ids;
 void Seal(){auto r=b::SealDetached(ticket,p,fields);Check(r.code==b::Code::Captured&&r.record.has_value(),"synthetic original base seals");base=*r.record;d.expectedBaseFingerprint=base.fingerprint;}
 void Catalog(){auto fp=o::Fingerprint(d.registry);Check(fp.has_value(),"synthetic host registry fingerprints");d.expectedRegistryFingerprint=*fp;}
 void Random(){o::PreparedRandom r;r.context=d.context;r.receipt[0]=91;r.baseFingerprint=base.fingerprint;r.registryFingerprint=d.expectedRegistryFingerprint;r.selectedPerks=ids;
  if(std::find(ids.begin(),ids.end(),"corporate_insider")!=ids.end())r.corporate=std::array<o::CorporateChoice,2>{{{3,d.registry.people[4].person,25},{5,d.registry.people[5].person,26}}};
  if(std::find(ids.begin(),ids.end(),"social_butterfly")!=ids.end()){r.social=std::array<o::SocialChoice,3>{{{d.registry.people[299].person,11},{d.registry.people[349].person,12},{d.registry.people[409].person,13}}};r.socialUnusedContact=d.registry.people[299].person;}
  d.random=r;RehashRandom();
 }
 void RehashRandom(){auto fp=o::Fingerprint(*d.random);Check(fp.has_value(),"synthetic host prepared receipt fingerprints");d.expectedRandomFingerprint=*fp;}
};
Fixture Make(std::vector<std::string> ids={"corporate_insider","loyal_bro","social_butterfly"},unsigned kol=800){Fixture f;f.ids=std::move(ids);f.p.world[0]=1;f.p.session[0]=2;f.p.host[0]=3;f.p.selectionFingerprint[0]=4;f.p.requestId=5;f.p.creationEpoch=6;f.p.controllerId=100001;f.p.edition=h::Edition::Steam;f.p.gostartEntryRva=0x876910;f.p.afterCreationReturnRva=0x87abc8;f.p.nativeSaveCallRva=0x87ac67;
 f.ticket.worldId=f.p.world;f.ticket.context.session=f.p.session;f.ticket.context.host=f.p.host;f.ticket.context.requestId=5;f.ticket.context.slotKey="saveslot_0";f.ticket.phase=c::Phase::CharacterSelecting;f.ticket.nativeAssigned=true;
 for(std::size_t i=0;i<b::Allowlist().size();++i)f.fields.push_back({static_cast<std::uint16_t>(i),b::Availability::Missing,{}});
 for(const auto* n:{"human_friend","human_talking","human_talking_today","human_known_relations"}){h::Value v;v.data=h::Value::Array(kol+4+(std::string_view(n)=="human_known_relations"?0:6),N(0));f.fields[Index(n)]={static_cast<std::uint16_t>(Index(n)),b::Availability::Observed,v};}
 // Distinct native numeric zero kinds survive unchanged. Native additions
 // and integer assignments both produce REAL in the proved runner helpers.
 std::get<h::Value::Array>(f.fields[Index("human_friend")].value->data)[8].data=std::int32_t(0);
 std::get<h::Value::Array>(f.fields[Index("human_talking")].value->data)[9].data=std::int64_t(0);
 f.d.context.world=f.p.world;f.d.context.session=f.p.session;f.d.context.actor[0]=77;f.d.context.requestId=50;f.d.context.incarnation=2;f.d.context.creationEpoch=6;f.d.context.configurationRevision=9;f.d.context.canonicalSelectionFingerprint[0]=55;
 auto& r=f.d.registry;r.world=f.p.world;r.generation=3;r.revision=11;r.humanKol=kol;r.humanKol2=3;
 for(unsigned i=1;i<=kol+3;++i){o::Npc n;n.person.id[0]=static_cast<unsigned char>(i);n.person.id[1]=static_cast<unsigned char>(i>>8);n.person.id[15]=1;n.person.ordinal=i;n.person.incarnation=1;n.employmentListExists=true;r.people.push_back(n);}
 r.people[4].firstWork=o::FirstWork{true,3,3};r.people[5].firstWork=o::FirstWork{true,2,5};r.people[6].firstWork=o::FirstWork{true,2,3};f.Seal();f.Catalog();
 if(std::find(f.ids.begin(),f.ids.end(),"corporate_insider")!=f.ids.end()||std::find(f.ids.begin(),f.ids.end(),"social_butterfly")!=f.ids.end())f.Random();return f;
}
o::Result Apply(const Fixture& f){return o::Apply(f.base,f.ids,f.d);}
const h::Value::Array& Array(const o::Opening& p,std::string_view name){for(const auto& [key,value]:p.fields)if(key==name)return std::get<h::Value::Array>(value.data);throw 1;}
double Num(const h::Value& v){if(auto* n=std::get_if<double>(&v.data))return *n;if(auto* n=std::get_if<std::int32_t>(&v.data))return *n;return static_cast<double>(std::get<std::int64_t>(v.data));}
template<class F>void Reject(const Fixture& input,const char* label,F mutate){auto f=input;mutate(f);auto out=Apply(f);Check(out.code!=o::Code::Prepared&&!out.opening,label);}
}
int main(){try{
 auto f=Make();const auto baseBytes=b::EncodeDetached(f.base).bytes;auto out=Apply(f);Check(out.code==o::Code::Prepared&&out.opening,"three contact perks prepare owned replacement");auto& p=*out.opening;
 Check(p.fields.size()==4&&!p.wholeActorReady&&!p.spendable&&!p.sharedNpcWrites,"exact contact scope grants no actor/shared authority");
 const auto& friends=Array(p,"human_friend");const auto& known=Array(p,"human_known_relations");
 Check(friends.size()==810&&known.size()==804,"independent actual backing lengths preserved");
 Check(Num(friends[5])==47&&Num(friends[6])==48&&Num(friends[7])==0,"corporate first matches receive increments then all-contact boost");
 Check(Num(friends[300])==33&&Num(friends[350])==34&&Num(friends[410])==35,"three social rolls then twenty-two for ALL eligible contacts");
 Check(Num(friends[802])==90,"loyal uses current native humanKol plus two");
 Check(Num(known[5])==1&&Num(known[6])==1&&Num(known[300])==1&&Num(known[802])==1&&Num(known[0])==0,"known perspective marks positive active NPCs without player-row promotion");
 Check(std::holds_alternative<std::int32_t>(friends[8].data)&&std::holds_alternative<std::int64_t>(Array(p,"human_talking")[9].data),"unchanged numeric native kinds preserved");
 Check(std::holds_alternative<double>(friends[5].data)&&std::holds_alternative<double>(friends[802].data),"proved native arithmetic and assignment produce real");
 Check(p.affectedPeople.size()==6&&p.affectedPeople.front().ordinal==5&&p.affectedPeople.back().ordinal==802,"affected identities canonical native order");
 Check(b::EncodeDetached(f.base).bytes==baseBytes,"immutable base not mutated");auto again=Apply(f);Check(again.opening->fields==p.fields&&again.opening->randomFingerprint==p.randomFingerprint,"same durable inputs do not reroll or accumulate on retry");
 std::get<h::Value::Array>(out.opening->fields[0].second.data)[5]=N(999);Check(Num(Array(*again.opening,"human_friend")[5])==47,"independent owned output trees");
 auto single=Make({"loyal_bro"});auto loyal=Apply(single);Check(loyal.opening&&Num(Array(*loyal.opening,"human_friend")[802])==90&&!o::Fingerprint(o::PreparedRandom{}),"nonrandom perk needs no synthetic random receipt");
 auto none=Make({"driver"});auto unchanged=Apply(none);Check(unchanged.opening&&unchanged.opening->affectedPeople.empty()&&unchanged.opening->fields.size()==4,"unrelated perk leaves zero contact perspective explicit");
 auto noMatch=Make({"corporate_insider"});for(auto& c:*noMatch.d.random->corporate){c.company=c.company==3?4:6;c.firstMatch.reset();c.increase.reset();}noMatch.RehashRandom();auto noTargets=Apply(noMatch);Check(noTargets.opening&&noTargets.opening->affectedPeople.empty(),"no matching company is explicit and consumes no increment draw");
 auto collision=Make({"corporate_insider","social_butterfly"});collision.d.registry.people[4].firstWork.reset();collision.d.registry.people[6].firstWork.reset();collision.d.registry.people[299].firstWork=o::FirstWork{true,2,3};collision.Catalog();collision.Random();(*collision.d.random->corporate)[0].firstMatch=collision.d.registry.people[299].person;collision.RehashRandom();auto overlapped=Apply(collision);Check(overlapped.opening&&Num(Array(*overlapped.opening,"human_friend")[300])==33,"social assignment overwrites earlier corporate bonus before twenty-two");
 auto roleCollision=Make({"loyal_bro","social_butterfly"},441);(*roleCollision.d.random->social)[2].person=roleCollision.d.registry.people[442].person;roleCollision.RehashRandom();auto role=Apply(roleCollision);Check(role.opening&&Num(Array(*role.opening,"human_friend")[443])==90,"loyal ninety is after social and overrides its result");
 auto badList=Make({"social_butterfly"});badList.d.registry.people[299].employmentListExists=false;badList.Catalog();badList.Random();badList.d.random->socialUnusedContact=badList.d.registry.people[349].person;badList.RehashRandom();auto skipped=Apply(badList);Check(skipped.opening&&Num(Array(*skipped.opening,"human_friend")[300])==11&&Num(Array(*skipped.opening,"human_known_relations")[300])==1,"invalid shared DS list excludes contact boost but not positive knowledge");
 Reject(f,"foreign base fingerprint",[](auto& x){x.d.expectedBaseFingerprint[0]^=1;});
 Reject(f,"modified base never accepted by hash field alone",[](auto& x){x.base.fields[Index("human_friend")].value->data=h::Value::Array{};});
 Reject(f,"crossed world",[](auto& x){x.d.context.world[0]^=1;});Reject(f,"crossed source session",[](auto& x){x.d.context.session[0]^=1;});
 Reject(f,"random actor binding",[](auto& x){x.d.random->context.actor[0]^=1;});Reject(f,"random request binding",[](auto& x){++x.d.random->context.requestId;});Reject(f,"random incarnation binding",[](auto& x){++x.d.random->context.incarnation;});Reject(f,"random selection binding",[](auto& x){x.d.random->context.canonicalSelectionFingerprint[0]^=1;});
 Reject(f,"registry generation fingerprint",[](auto& x){++x.d.registry.generation;});Reject(f,"registry revision fingerprint",[](auto& x){++x.d.registry.revision;});Reject(f,"crossed registry world",[](auto& x){x.d.registry.world[0]^=1;});
 Reject(f,"missing registry row",[](auto& x){x.d.registry.people.pop_back();});Reject(f,"registry order not silently sorted",[](auto& x){std::swap(x.d.registry.people[0],x.d.registry.people[1]);});Reject(f,"duplicate durable NPC ID",[](auto& x){x.d.registry.people[0].person.id=x.d.registry.people[1].person.id;});
 Reject(f,"random NPC incarnation stale",[](auto& x){++(*x.d.random->social)[0].person.incarnation;x.RehashRandom();});Reject(f,"same ordinal different NPC ID",[](auto& x){(*x.d.random->social)[0].person.id[3]=9;x.RehashRandom();});
 Reject(f,"corporate must take first actual eligible match",[](auto& x){(*x.d.random->corporate)[0].firstMatch=x.d.registry.people[6].person;x.RehashRandom();});Reject(f,"corporate company roll range",[](auto& x){(*x.d.random->corporate)[0].company=5;x.RehashRandom();});Reject(f,"corporate increase range",[](auto& x){(*x.d.random->corporate)[0].increase=24;x.RehashRandom();});Reject(f,"false missing company match",[](auto& x){(*x.d.random->corporate)[0].firstMatch.reset();(*x.d.random->corporate)[0].increase.reset();x.RehashRandom();});
 Reject(f,"social ordinal range",[](auto& x){(*x.d.random->social)[0].person=x.d.registry.people[200].person;x.RehashRandom();});Reject(f,"social score range",[](auto& x){(*x.d.random->social)[2].friendship=14;x.RehashRandom();});Reject(f,"unused draw still bound to eligible private contact",[](auto& x){x.d.random->socialUnusedContact=x.d.registry.people[100].person;x.RehashRandom();});
 Reject(f,"missing durable random",[](auto& x){x.d.random.reset();});Reject(f,"random receipt tamper",[](auto& x){x.d.random->receipt[0]^=1;});Reject(f,"extra random profile cannot hide behind selection hash",[](auto& x){x.d.random->selectedPerks={"driver"};x.RehashRandom();});
 Reject(single,"no unexpected random for static contact perk",[](auto& x){x.d.random=o::PreparedRandom{};});Reject(f,"CEO company contact side effects explicit unsupported",[](auto& x){x.ids={"ceo"};});Reject(f,"unknown native perk rejected",[](auto& x){x.ids={"other"};});Reject(f,"duplicate IDs",[](auto& x){x.ids={"loyal_bro","loyal_bro"};});
 for(const auto* field:{"human_friend","human_talking","human_talking_today","human_known_relations"}){
  Reject(f,"missing private baseline not empty default",[&](auto& x){x.fields[Index(field)].availability=b::Availability::Missing;x.fields[Index(field)].value.reset();x.Seal();});
  Reject(f,"host post-perk relationship data not imported",[&](auto& x){std::get<h::Value::Array>(x.fields[Index(field)].value->data)[3]=N(50);x.Seal();});
  Reject(f,"bool not financial/relationship numeric DATA",[&](auto& x){std::get<h::Value::Array>(x.fields[Index(field)].value->data)[3].data=false;x.Seal();});
 }
 std::cout<<"PASS "<<checks<<" pure private contacts-opening checks; no game/RNG/native writes/grants\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
