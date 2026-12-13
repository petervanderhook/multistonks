#include "private-contacts-opening.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <cmath>
#include <set>

namespace stonks::contactopening {
namespace {
struct Failure {Code code;};void Need(bool value,Code code=Code::InvalidInput){if(!value)throw Failure{code};}
template<class T>bool Nonzero(const T& x){return std::any_of(x.begin(),x.end(),[](auto n){return n!=0;});}
bool Positive(std::uint64_t n){return n&&n<=hostopening::MaxExactId;}
bool Valid(const Context& c){return Nonzero(c.world)&&Nonzero(c.session)&&Nonzero(c.actor)&&Nonzero(c.canonicalSelectionFingerprint)
 &&Positive(c.requestId)&&Positive(c.incarnation)&&Positive(c.creationEpoch)&&Positive(c.configurationRevision);}
bool Valid(const Person& p){return Nonzero(p.id)&&Positive(p.ordinal)&&p.ordinal<=MaxPeople&&Positive(p.incarnation);}
struct Writer {
 std::string bytes;
 void N(std::uint64_t n){Need(bytes.size()<=actorbase::MaxBytes-8,Code::Limit);for(unsigned i=0;i<8;++i)bytes+=static_cast<char>((n>>(8*i))&255);}
 template<class T>void Fixed(const T& x){Need(x.size()<=actorbase::MaxBytes-bytes.size(),Code::Limit);bytes.append(reinterpret_cast<const char*>(x.data()),x.size());}
 void Text(std::string_view x){Need(x.size()<=characterselection::MaxIdBytes,Code::Limit);N(x.size());bytes+=x;}
 void PersonValue(const Person& p){Fixed(p.id);N(p.ordinal);N(p.incarnation);}
 void ContextValue(const Context& c){Fixed(c.world);Fixed(c.session);Fixed(c.actor);N(c.requestId);N(c.incarnation);N(c.creationEpoch);N(c.configurationRevision);Fixed(c.canonicalSelectionFingerprint);}
 Digest Hash(){Digest d{};Need(bytes.size()<=actorbase::MaxBytes,Code::Limit);Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(bytes.data()),static_cast<ULONG>(bytes.size()),d.data(),static_cast<ULONG>(d.size()))>=0);return d;}
};
void Selection(std::span<const std::string> ids){Need(ids.size()>=characterselection::MinSelected&&ids.size()<=characterselection::MaxSelected);std::string_view previous;
 for(const auto& id:ids){Need(characterselection::KnownNativePerk(id)&&(previous.empty()||previous<id));previous=id;}}
bool Has(std::span<const std::string> ids,std::string_view id){return std::find(ids.begin(),ids.end(),id)!=ids.end();}
std::size_t Total(const Registry& r){Need(Nonzero(r.world)&&Positive(r.generation)&&Positive(r.revision),Code::RegistryUnavailable);
 Need(r.humanKol&&r.humanKol<=MaxPeople&&r.humanKol2==3&&r.humanKol<=MaxPeople-r.humanKol2,Code::RegistryUnavailable);
 const auto total=static_cast<std::size_t>(r.humanKol+r.humanKol2);Need(r.people.size()==total,Code::RegistryUnavailable);std::set<Key> identities;
 for(std::size_t i=0;i<total;++i){const auto& npc=r.people[i];Need(Valid(npc.person)&&npc.person.ordinal==i+1&&identities.insert(npc.person.id).second,Code::RegistryUnavailable);
  Need(!npc.firstWork||npc.employmentListExists,Code::RegistryUnavailable);if(npc.firstWork&&npc.firstWork->valid)Need(npc.firstWork->action>=0&&npc.firstWork->action<=INT32_MAX&&npc.firstWork->company>=0&&npc.firstWork->company<=INT32_MAX,Code::RegistryUnavailable);}
 return total;
}
const Npc& Bound(const Registry& r,const Person& p){Need(Valid(p)&&p.ordinal<=r.people.size(),Code::RegistryMismatch);const auto& actual=r.people[static_cast<std::size_t>(p.ordinal-1)];Need(actual.person==p,Code::RegistryMismatch);return actual;}
const Person* FirstCompany(const Registry& r,unsigned company){for(const auto& npc:r.people){if(!npc.employmentListExists||!npc.firstWork||!npc.firstWork->valid)continue;
  // find_people normalizes native action3 to2, then tests action/arg0 and
  // company/arg1. Its traversal is native ordinal1 through total inclusive.
  const auto& w=*npc.firstWork;if((w.action==2||w.action==3)&&w.company==static_cast<std::int64_t>(company))return &npc.person;}return nullptr;}
double Number(const Value& v){if(const auto* n=std::get_if<double>(&v.data)){Need(std::isfinite(*n)&&std::abs(*n)<=static_cast<double>(hostopening::MaxExactId),Code::UnsupportedBase);return *n;}
 if(const auto* n=std::get_if<std::int32_t>(&v.data))return *n;if(const auto* n=std::get_if<std::int64_t>(&v.data)){Need(*n>=-static_cast<std::int64_t>(hostopening::MaxExactId)&&*n<=static_cast<std::int64_t>(hostopening::MaxExactId),Code::UnsupportedBase);return static_cast<double>(*n);}throw Failure{Code::UnsupportedBase};}
Value Real(double n){Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(hostopening::MaxExactId),Code::Limit);Value v;v.data=n;return v;}
Value::Array Baseline(const actorbase::Record& base,std::string_view name,std::size_t total){const auto descriptors=actorbase::Allowlist();auto found=std::find_if(descriptors.begin(),descriptors.end(),[&](const auto& d){return d.name==name;});Need(found!=descriptors.end(),Code::BaseUnavailable);
 const auto index=static_cast<std::size_t>(found-descriptors.begin());Need(index<base.fields.size(),Code::BaseUnavailable);const auto& f=base.fields[index];Need(f.availability==actorbase::Availability::Observed&&f.value,Code::BaseUnavailable);const auto* values=std::get_if<Value::Array>(&f.value->data);
 Need(values&&values->size()>total&&values->size()<=actorbase::MaxItems,Code::BaseUnavailable);
 // This source-specific fresh constructor recipe does not import an existing
 // host's personal friendships, conversations or knowledge. Require the actual
 // detached pre-Gostart zero baseline, including inactive backing entries.
 for(const auto& value:*values)Need(Number(value)==0,Code::UnsupportedBase);return *values;
}
Digest RegistryHash(const Registry& r){Total(r);Writer w;w.bytes="NPCO1";w.Fixed(r.world);w.N(r.generation);w.N(r.revision);w.N(r.humanKol);w.N(r.humanKol2);w.N(r.people.size());
 for(const auto& n:r.people){w.PersonValue(n.person);w.N(n.employmentListExists?1:0);w.N(n.firstWork?1:0);if(n.firstWork){w.N(n.firstWork->valid?1:0);w.N(static_cast<std::uint64_t>(n.firstWork->action));w.N(static_cast<std::uint64_t>(n.firstWork->company));}}return w.Hash();}
Digest RandomHash(const PreparedRandom& p){Need(Valid(p.context)&&Nonzero(p.receipt)&&Nonzero(p.baseFingerprint)&&Nonzero(p.registryFingerprint));Selection(p.selectedPerks);Writer w;w.bytes="NPCR1";w.ContextValue(p.context);w.Fixed(p.receipt);w.Fixed(p.baseFingerprint);w.Fixed(p.registryFingerprint);w.N(p.selectedPerks.size());for(const auto& s:p.selectedPerks)w.Text(s);
 w.N(p.corporate?1:0);if(p.corporate)for(const auto& c:*p.corporate){w.N(c.company);w.N(c.firstMatch?1:0);if(c.firstMatch){Need(Valid(*c.firstMatch));w.PersonValue(*c.firstMatch);}w.N(c.increase?1:0);if(c.increase)w.N(*c.increase);}
 w.N(p.social?1:0);if(p.social)for(const auto& c:*p.social){Need(Valid(c.person));w.PersonValue(c.person);w.N(c.friendship);}w.N(p.socialUnusedContact?1:0);if(p.socialUnusedContact){Need(Valid(*p.socialUnusedContact));w.PersonValue(*p.socialUnusedContact);}return w.Hash();}
}
std::optional<Digest> Fingerprint(const Registry& r)noexcept{try{return RegistryHash(r);}catch(...){return {};}}
std::optional<Digest> Fingerprint(const PreparedRandom& p)noexcept{try{return RandomHash(p);}catch(...){return {};}}
Result Apply(const actorbase::Record& base,std::span<const std::string> ids,const Dependencies& d)noexcept{try{
 Need(Valid(d.context));Selection(ids);Need(!Has(ids,"ceo"),Code::UnsupportedPerk);
 Need(actorbase::Validate(base),Code::BaseMismatch);Need(Nonzero(d.expectedBaseFingerprint)&&base.fingerprint==d.expectedBaseFingerprint&&base.provenance.world==d.context.world&&base.provenance.session==d.context.session,Code::BaseMismatch);
 const auto total=Total(d.registry);Need(d.registry.world==d.context.world,Code::RegistryMismatch);const auto registryFp=RegistryHash(d.registry);Need(Nonzero(d.expectedRegistryFingerprint)&&registryFp==d.expectedRegistryFingerprint,Code::RegistryMismatch);
 auto friends=Baseline(base,"human_friend",total),talking=Baseline(base,"human_talking",total),today=Baseline(base,"human_talking_today",total),known=Baseline(base,"human_known_relations",total);
 const bool corporate=Has(ids,"corporate_insider"),social=Has(ids,"social_butterfly"),loyal=Has(ids,"loyal_bro");Digest randomFp{};Key randomReceipt{};
 if(corporate||social){Need(d.random.has_value(),Code::MissingRandom);const auto& p=*d.random;Need(p.context==d.context&&p.baseFingerprint==base.fingerprint&&p.registryFingerprint==registryFp&&std::equal(ids.begin(),ids.end(),p.selectedPerks.begin(),p.selectedPerks.end()),Code::RandomMismatch);
  randomFp=RandomHash(p);Need(Nonzero(d.expectedRandomFingerprint)&&randomFp==d.expectedRandomFingerprint,Code::RandomMismatch);randomReceipt=p.receipt;Need(p.corporate.has_value()==corporate&&p.social.has_value()==social&&p.socialUnusedContact.has_value()==social,Code::RandomMismatch);
 }else Need(!d.random&& !Nonzero(d.expectedRandomFingerprint),Code::RandomMismatch);
 std::set<std::uint64_t> changed;
 if(corporate){const auto& choices=*d.random->corporate;for(std::size_t i=0;i<2;++i){const auto& c=choices[i];Need(c.company>=(i?5u:3u)&&c.company<=(i?6u:4u),Code::RandomMismatch);const auto* expected=FirstCompany(d.registry,c.company);
   Need(c.firstMatch.has_value()==(expected!=nullptr)&&c.increase.has_value()==(expected!=nullptr),Code::RandomMismatch);if(!expected)continue;Need(c.firstMatch==*expected&&*c.increase>=(i?26u:25u)&&*c.increase<=35u,Code::RandomMismatch);Bound(d.registry,*c.firstMatch);
   const auto at=static_cast<std::size_t>(expected->ordinal);friends[at]=Real(Number(friends[at])+*c.increase);changed.insert(at);
  }}
 if(social){constexpr std::array<unsigned,3> low{290,334,399},high{333,388,444},scoreLow{11,12,12},scoreHigh{12,13,13};const auto& choices=*d.random->social;
  for(std::size_t i=0;i<3;++i){const auto& c=choices[i];Bound(d.registry,c.person);Need(c.person.ordinal>=low[i]&&c.person.ordinal<=high[i]&&c.friendship>=scoreLow[i]&&c.friendship<=scoreHigh[i],Code::RandomMismatch);
   const auto at=static_cast<std::size_t>(c.person.ordinal);friends[at]=Real(c.friendship);changed.insert(at);}
  std::vector<Person> contacts;for(const auto& npc:d.registry.people)if(npc.employmentListExists&&Number(friends[static_cast<std::size_t>(npc.person.ordinal)])>0)contacts.push_back(npc.person);
  Need(!contacts.empty()&&std::find(contacts.begin(),contacts.end(),*d.random->socialUnusedContact)!=contacts.end(),Code::RandomMismatch);Bound(d.registry,*d.random->socialUnusedContact);
  // find_contacts(0) has already filtered actual DS-list existence, active
  // ordinal and private score>0. Original's unused random contact does not
  // change this loop: EVERY returned relationship receives +22.
  for(const auto& p:contacts){const auto at=static_cast<std::size_t>(p.ordinal);friends[at]=Real(Number(friends[at])+22);changed.insert(at);}
 }
 if(loyal){const auto at=d.registry.humanKol+2;Need(at<=total,Code::RegistryUnavailable);friends[static_cast<std::size_t>(at)]=Real(90);changed.insert(at);}
 // relations_mark_starting_contacts_known walks1..actual total, guarded by
 // available friendship length; numeric positive friendships become REAL1.
 for(std::size_t at=1;at<=total;++at)if(Number(friends[at])>0){known[at]=Real(1);changed.insert(at);}
 Opening out;out.context=d.context;out.baseFingerprint=base.fingerprint;out.registryFingerprint=registryFp;out.randomFingerprint=randomFp;out.randomReceipt=randomReceipt;out.registryGeneration=d.registry.generation;out.registryRevision=d.registry.revision;
 for(const auto at:changed)out.affectedPeople.push_back(d.registry.people[static_cast<std::size_t>(at-1)].person);
 auto field=[&](const char* name,Value::Array values){Value v;v.data=std::move(values);out.fields.emplace_back(name,std::move(v));};
 field("human_friend",std::move(friends));field("human_known_relations",std::move(known));field("human_talking",std::move(talking));field("human_talking_today",std::move(today));
 return {Code::Prepared,std::move(out)};
 }catch(const Failure& f){return {f.code,{}};}catch(...){return {Code::InvalidInput,{}};}}
const char* Name(Code c)noexcept{switch(c){case Code::Prepared:return "Prepared";case Code::InvalidInput:return "InvalidInput";case Code::BaseUnavailable:return "BaseUnavailable";case Code::BaseMismatch:return "BaseMismatch";case Code::UnsupportedBase:return "UnsupportedBase";case Code::RegistryUnavailable:return "RegistryUnavailable";case Code::RegistryMismatch:return "RegistryMismatch";case Code::MissingRandom:return "MissingRandom";case Code::RandomMismatch:return "RandomMismatch";case Code::UnsupportedPerk:return "UnsupportedPerk";case Code::Limit:return "Limit";}return "Unknown";}
}
