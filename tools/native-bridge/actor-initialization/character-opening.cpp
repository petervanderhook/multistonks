#include "character-opening.hpp"
#include "native-actor-partition.hpp"
#include <algorithm>
#include <bit>
#include <bcrypt.h>
#include <cmath>
#include <chrono>
#include <set>

namespace stonks::characteropening {
namespace {
struct Failure {Code code;};void Need(bool yes,Code code=Code::InvalidRequest){if(!yes)throw Failure{code};}
template<class T>bool Nonzero(const T& v){return std::any_of(v.begin(),v.end(),[](auto x){return x!=0;});}
bool Utf8(std::string_view s){for(std::size_t i=0;i<s.size();){auto c=static_cast<unsigned char>(s[i++]);if(c<128){if(!c)return false;continue;}unsigned n=0;std::uint32_t v=0,min=0;
 if(c>=194&&c<=223){n=1;v=c&31;min=128;}else if(c>=224&&c<=239){n=2;v=c&15;min=2048;}else if(c>=240&&c<=244){n=3;v=c&7;min=65536;}else return false;
 if(n>s.size()-i)return false;while(n--){c=static_cast<unsigned char>(s[i++]);if((c&192)!=128)return false;v=(v<<6)|(c&63);}if(v<min||v>0x10ffff||(v>=0xd800&&v<=0xdfff))return false;}return true;}
h::Digest Hash(std::string_view bytes){h::Digest d{};Need(bytes.size()<=MaxEncodedBytes,Code::Limit);Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),d.data(),static_cast<ULONG>(d.size()))>=0,Code::Unavailable);return d;}
bool Exact(double n){return std::isfinite(n)&&std::abs(n)<=static_cast<double>(h::MaxExactId);}
double Real(const h::Value& v){const auto* n=std::get_if<double>(&v.data);Need(n&&Exact(*n),Code::UnsupportedNumericType);return *n;}
h::Value Number(double n){Need(Exact(n),Code::Limit);h::Value v;v.data=n;return v;}
const h::Value* Find(const h::Value::Object& fields,std::string_view name){const h::Value* found=nullptr;for(const auto& [key,v]:fields)if(key==name){Need(!found);found=&v;}return found;}
void Put(h::Value::Object& fields,std::string name,h::Value v){for(auto& [key,value]:fields)if(key==name){value=std::move(v);return;}fields.emplace_back(std::move(name),std::move(v));}
bool Selected(const std::vector<std::string>& ids,std::string_view id){return std::find(ids.begin(),ids.end(),id)!=ids.end();}
constexpr std::array<std::string_view,4> contactFields{"human_friend","human_talking","human_talking_today","human_known_relations"};
bool ContactField(std::string_view name){return std::find(contactFields.begin(),contactFields.end(),name)!=contactFields.end();}
void PendingOnce(Projection& p,Pending pending){if(std::find(p.pending.begin(),p.pending.end(),pending)==p.pending.end())p.pending.push_back(pending);}
bool CalendarValid(const LoanCalendar& c,const Request& r){
 if(c.context!=r.context||c.incarnation!=r.incarnation||c.configurationRevision!=r.configurationRevision||c.year<1||c.year>9999||c.month<1||c.month>12||c.day<1||c.day>31)return false;
 const std::chrono::year_month_day civil{std::chrono::year{c.year},std::chrono::month{c.month},std::chrono::day{c.day}};
 if(!civil.ok()||!Exact(c.nativeDay)||!Exact(c.nativeMonthKey))return false;
 // bonds_days_from_civil uses the Gregorian 400-year decomposition and
 // subtracts 719468: day zero is 1970-01-01, not the GameMaker date epoch.
 const auto day=std::chrono::sys_days{civil}.time_since_epoch().count();
 return c.nativeDay>0&&c.nativeDay==static_cast<double>(day)&&c.nativeMonthKey==static_cast<double>(c.year*12+static_cast<int>(c.month)-1);
}
std::optional<double> ObservedReal(const h::Value::Object& fields,std::string_view name){const auto* v=Find(fields,name);if(!v)return {};const auto* n=std::get_if<double>(&v->data);if(!n||!Exact(*n))return {};return *n;}
bool FreshLoanBase(const h::Value::Object& fields){const auto* loans=Find(fields,"loans");const auto* rows=loans?std::get_if<h::Value::Array>(&loans->data):nullptr;
 const auto debt=ObservedReal(fields,"dolg");if(!rows||!rows->empty()||!debt||*debt!=0)return false;
 for(const auto name:{"bankprocentvzyal","loan_accr_day","loan_close_key","loan_mpaid","loan_mint"})if(!ObservedReal(fields,name))return false;
 return true;
}
h::Value LoanRow(double principal,double day){h::Value row;row.data=h::Value::Object{{"p0",Number(principal)},{"p",Number(principal)},{"r",Number(0.03)},
 {"n",Number(36)},{"left",Number(36)},{"inst",Number(std::ceil(principal/36.0))},{"ppaid",Number(0)},{"acc",Number(0)},
 {"iss",Number(day)},{"bills",Number(0)},{"od",Number(0)}};return row;}
void ValidateLoan(const Projection& p){if(!p.loanWitness)return;const auto& w=*p.loanWitness;
 Need(p.loanIntent&&CalendarValid(w.calendar,p.request)&&Exact(w.previousAccrualDay)&&Exact(w.previousCloseKey));
 Need(std::find(p.pending.begin(),p.pending.end(),Pending::LoanSchedule)==p.pending.end());
 const auto* rowsValue=Find(p.fields,"loans");const auto* rows=rowsValue?std::get_if<h::Value::Array>(&rowsValue->data):nullptr;Need(rows&&rows->size()==1);
 const auto* row=std::get_if<h::Value::Object>(&rows->front().data);const auto expected=LoanRow(p.loanIntent->principal,w.calendar.nativeDay);const auto& expectedRow=std::get<h::Value::Object>(expected.data);Need(row&&row->size()==expectedRow.size());
 for(const auto& [name,value]:expectedRow){const auto* found=Find(*row,name);Need(found&&std::bit_cast<std::uint64_t>(Real(*found))==std::bit_cast<std::uint64_t>(Real(value)));}
 for(const auto& [name,value]:h::Value::Object{{"dolg",Number(p.loanIntent->principal)},{"bankprocentvzyal",Number(0.03)},
  {"loan_accr_day",Number(std::floor(w.previousAccrualDay)<=0?w.calendar.nativeDay:w.previousAccrualDay)},
  {"loan_close_key",Number(std::floor(w.previousAccrualDay)<=0?w.calendar.nativeMonthKey:w.previousCloseKey)}}){const auto* found=Find(p.fields,name);Need(found&&std::bit_cast<std::uint64_t>(Real(*found))==std::bit_cast<std::uint64_t>(Real(value)));}
 Need(ObservedReal(p.fields,"loan_mpaid").has_value()&&ObservedReal(p.fields,"loan_mint").has_value());
}
struct Writer {
 std::string bytes;std::size_t nodes=0;
 void Raw(std::string_view s){Need(s.size()<=MaxEncodedBytes-bytes.size(),Code::Limit);bytes+=s;}
 void N(std::uint64_t n){char b[8];for(unsigned i=0;i<8;++i)b[i]=static_cast<char>((n>>(8*i))&255);Raw({b,8});}
 void Text(std::string_view s,std::size_t max=h::MaxStringBytes){Need(s.size()<=max,Code::Limit);Need(Utf8(s));N(s.size());Raw(s);}
 template<class T>void Key(const T& key){Raw({reinterpret_cast<const char*>(key.data()),key.size()});}
 void Value(const h::Value& v,unsigned depth=0){Need(depth<=actorbase::MaxDepth&&++nodes<=actorbase::MaxNodes+256,Code::Limit);Need(!v.data.valueless_by_exception());N(v.data.index());
  std::visit([&](const auto& x){using T=std::decay_t<decltype(x)>;
   if constexpr(std::is_same_v<T,std::monostate>){}
   else if constexpr(std::is_same_v<T,bool>)N(x?1:0);
   else if constexpr(std::is_same_v<T,std::int32_t>||std::is_same_v<T,std::int64_t>)N(static_cast<std::uint64_t>(x));
   else if constexpr(std::is_same_v<T,double>){Need(std::isfinite(x));N(std::bit_cast<std::uint64_t>(x));}
   else if constexpr(std::is_same_v<T,std::string>)Text(x);
   else if constexpr(std::is_same_v<T,h::Value::Array>){Need(x.size()<=actorbase::MaxItems,Code::Limit);N(x.size());for(const auto& item:x)Value(item,depth+1);}
   else {Need(x.size()<=actorbase::MaxItems,Code::Limit);std::vector<const std::pair<std::string,h::Value>*> sorted;for(const auto& item:x)sorted.push_back(&item);
    std::sort(sorted.begin(),sorted.end(),[](auto a,auto b){return std::lexicographical_compare(a->first.begin(),a->first.end(),b->first.begin(),b->first.end(),[](unsigned char x,unsigned char y){return x<y;});});N(sorted.size());std::string previous;bool first=true;
    for(auto item:sorted){Need(!item->first.empty()&&(first||previous!=item->first));first=false;previous=item->first;Text(item->first,h::MaxFieldNameBytes);Value(item->second,depth+1);}}
  },v.data);
 }
};
bool RequestValid(const Request& r){return perkdraft::ValidContext(r.context)&&r.incarnation&&r.incarnation<=h::MaxExactId&&r.configurationRevision&&r.configurationRevision<=h::MaxExactId
 &&r.canonicalSelection.size()<=characterselection::MaxCanonicalBytes&&Hash(r.canonicalSelection)==r.context.selectionFingerprint;}
std::string Canonical(const Projection& p){Need(p.schema==Schema&&RequestValid(p.request)&&!p.wholeActorReady&&!p.spendable&&!p.financialEnabled);
 Need(p.sourcePartitionSha256==actorpartition::SourceSha256&&Nonzero(p.sourceBaseFingerprint)&&Nonzero(p.nativeDraftFingerprint)&&Nonzero(p.catalogFingerprint));
 Need(p.sourceProvenance.world==p.request.context.world);const auto provenance=h::Encode(h::Opening{p.sourceProvenance,{{"characterOpeningSource",h::Value{}}}});Need(provenance.code==h::CodecCode::Accepted);
 const auto selected=characterselection::DecodeCanonical(p.request.canonicalSelection);Need(selected&&selected->world==p.request.context.world&&selected->configurationRevision==p.request.configurationRevision&&selected->catalogFingerprint==p.catalogFingerprint);
 const auto* name=Find(p.fields,"myname");Need(name&&std::get_if<std::string>(&name->data)&&std::get<std::string>(name->data)==selected->selection.name);
 const bool birthdayPending=std::find(p.pending.begin(),p.pending.end(),Pending::BirthdaySelection)!=p.pending.end();
 if(selected->selection.birthday){const auto birthday=*selected->selection.birthday;Need(characterselection::ValidBirthday(birthday)&&!birthdayPending);
  const auto* month=Find(p.fields,"birthday_month");const auto* day=Find(p.fields,"birthday_day");const auto* claimed=Find(p.fields,"birthday_gift_claimed");
  Need(month&&day&&claimed&&Real(*month)==birthday.month&&Real(*day)==birthday.day&&std::bit_cast<std::uint64_t>(Real(*claimed))==0);
 }else Need(birthdayPending&&!Find(p.fields,"birthday_month")&&!Find(p.fields,"birthday_day")&&!Find(p.fields,"birthday_gift_claimed"));
 const auto* traitsValue=Find(p.fields,"traits");const auto* traits=traitsValue?std::get_if<h::Value::Object>(&traitsValue->data):nullptr;Need(traits&&traits->size()==selected->selection.selectedPerks.size());
 for(const auto& id:selected->selection.selectedPerks){const auto* value=Find(*traits,id);Need(value&&std::get_if<bool>(&value->data)&&std::get<bool>(value->data));}
 const auto* money=Find(p.fields,"money");Need(money!=nullptr);Real(*money);
 Need(Exact(p.hostStartingCash)&&p.hostStartingCash>=0&&p.fields.size()<=64&&p.pending.size()<=static_cast<unsigned>(Pending::NegativeOpeningCash)+1);
 for(const auto required:{Pending::FullPrivateActorSchema,Pending::ConstructorDefaultsProof,Pending::NativeDerivedCaches,Pending::OpeningHistoryAndMods})Need(std::find(p.pending.begin(),p.pending.end(),required)!=p.pending.end());
 Need(std::is_sorted(p.pending.begin(),p.pending.end())&&std::adjacent_find(p.pending.begin(),p.pending.end())==p.pending.end());
 Writer w;w.Raw("PCOP1");w.Key(p.request.context.world);w.Key(p.request.context.session);w.Key(p.request.context.player);w.N(p.request.context.requestId);w.N(p.request.context.creationEpoch);w.N(p.request.incarnation);w.N(p.request.configurationRevision);w.Key(p.request.context.selectionFingerprint);
 w.N(p.request.canonicalSelection.size());w.Raw(p.request.canonicalSelection);w.N(provenance.bytes.size());w.Raw(provenance.bytes);w.Key(p.sourceBaseFingerprint);w.Key(p.nativeDraftFingerprint);w.Key(p.catalogFingerprint);w.Text(p.sourcePartitionSha256,96);w.N(std::bit_cast<std::uint64_t>(p.hostStartingCash));
 h::Value fields;fields.data=p.fields;w.Value(fields);w.N(p.pending.size());for(auto pending:p.pending){Need(pending<=Pending::NegativeOpeningCash);w.N(static_cast<unsigned>(pending));}
 w.N(p.assetRecipeCode.has_value());if(p.assetRecipeCode){Need(*p.assetRecipeCode<=assetopening::Code::Limit);w.N(static_cast<unsigned>(*p.assetRecipeCode));}w.N(p.contactRecipeCode.has_value());if(p.contactRecipeCode){Need(*p.contactRecipeCode<=contactopening::Code::Limit);w.N(static_cast<unsigned>(*p.contactRecipeCode));}
 for(const auto* origins:{&p.houseOrigins,&p.carOrigins}){const auto* value=Find(p.fields,origins==&p.houseOrigins?"houses":"cars");const auto* rows=value?std::get_if<h::Value::Array>(&value->data):nullptr;Need(value?(rows&&rows->size()==origins->size()):origins->empty());if(rows)for(const auto& row:*rows)Need(std::holds_alternative<std::string>(row.data));Need(origins->size()<=assetopening::MaxRows,Code::Limit);w.N(origins->size());for(const auto& origin:*origins){Need(origin.baseOrdinal.has_value()!=origin.driverAdded);w.N(origin.baseOrdinal.has_value());w.N(origin.baseOrdinal.value_or(0));w.N(origin.driverAdded);}}
 w.N(p.loanIntent.has_value());if(p.loanIntent){Need(Exact(p.loanIntent->principal)&&p.loanIntent->principal>0&&p.loanIntent->nativeRate==0.03);w.N(std::bit_cast<std::uint64_t>(p.loanIntent->principal));w.N(std::bit_cast<std::uint64_t>(p.loanIntent->nativeRate));}
 w.N(p.contacts.has_value());if(p.contacts){const auto& c=*p.contacts;Need(Nonzero(c.registryFingerprint)&&c.registryGeneration&&c.registryRevision&&c.affectedPeople.size()<=contactopening::MaxPeople);w.Key(c.registryFingerprint);w.Key(c.randomFingerprint);w.Key(c.randomReceipt);w.N(c.registryGeneration);w.N(c.registryRevision);w.N(c.affectedPeople.size());for(const auto& person:c.affectedPeople){Need(Nonzero(person.id)&&person.ordinal&&person.incarnation);w.Key(person.id);w.N(person.ordinal);w.N(person.incarnation);}}
 // No suffix for legacy/pending projections: their PCOP1 bytes are unchanged.
 if(p.loanWitness){ValidateLoan(p);const auto& loan=*p.loanWitness;w.Raw("LONS1");w.N(static_cast<unsigned>(loan.calendar.year));w.N(loan.calendar.month);w.N(loan.calendar.day);
  for(double value:{loan.calendar.nativeDay,loan.calendar.nativeMonthKey,loan.previousAccrualDay,loan.previousCloseKey})w.N(std::bit_cast<std::uint64_t>(value));}
 return w.bytes;
}
}
Result Project(const Request& request,const characterselection::Catalog& catalog,const creation::Record& creation,const actorbase::Record& base,const h::Digest& expectedBase,const perkdraft::Draft& draft,const Dependencies& dependencies)noexcept{
 Result result;
 try{
  Need(RequestValid(request));result.stage=Stage::Selection;const auto stored=characterselection::DecodeCanonical(request.canonicalSelection);Need(stored.has_value(),Code::InvalidSelection);
  const auto canonical=characterselection::CanonicalSelection(catalog,stored->selection);Need(canonical&&*canonical==request.canonicalSelection&&stored->world==request.context.world&&stored->configurationRevision==request.configurationRevision,Code::InvalidSelection);
  result.stage=Stage::Base;Need(Nonzero(expectedBase)&&base.fingerprint==expectedBase&&actorbase::Validate(base)&&base.provenance.world==request.context.world,Code::InvalidBase);
  const auto sealed=actorbase::SealDetached(creation,base.provenance,base.fields);Need(sealed.code==actorbase::Code::Captured&&sealed.record&&sealed.record->fingerprint==expectedBase,Code::InvalidBase);
  result.stage=Stage::Rules;constexpr double cash[]{250000,500000,750000,1000000};const auto& rules=creation.context;
  Need(rules.mappingRevision==2&&rules.cashPreset<4&&rules.startingCash==cash[rules.cashPreset]&&rules.nativeRules[4]==rules.cashPreset&&rules.clockRate==0.6,Code::InvalidRules);
  result.stage=Stage::Draft;Need(draft.context==request.context&&draft.edition==base.provenance.edition&&draft.selectedPerks==stored->selection.selectedPerks&&Nonzero(draft.definitionFingerprint)&&draft.nativeActorInitializationPending&&!draft.wholeActorReady,Code::InvalidDraft);
  Need(Exact(draft.moneyPlus)&&Exact(draft.moneyDebt)&&draft.moneyDebt>=0,Code::InvalidDraft);for(auto n:draft.reputationChanges)Need(Exact(n),Code::InvalidDraft);
  const bool gambler=Selected(draft.selectedPerks,"gambler"),businessman=Selected(draft.selectedPerks,"true_businessman");
  Need(draft.gamblerInputSubstituted==gambler&&draft.trueBusinessmanMetadataApplied==businessman,Code::InvalidDraft);
  Need(gambler?(Nonzero(draft.hostRandomReceipt)&&Nonzero(draft.hostRandomFingerprint)):(!Nonzero(draft.hostRandomReceipt)&&!Nonzero(draft.hostRandomFingerprint)),Code::InvalidDraft);
  Projection p;p.request=request;p.sourceProvenance=base.provenance;p.sourceBaseFingerprint=expectedBase;p.nativeDraftFingerprint=draft.definitionFingerprint;p.catalogFingerprint=catalog.fingerprint;p.sourcePartitionSha256=base.partitionSha256;p.hostStartingCash=rules.startingCash;
  for(auto pending:{Pending::FullPrivateActorSchema,Pending::ConstructorDefaultsProof,Pending::NativeDerivedCaches,Pending::OpeningHistoryAndMods})PendingOnce(p,pending);
  if(!stored->selection.birthday)PendingOnce(p,Pending::BirthdaySelection);
  result.stage=Stage::Scalars;const auto allow=actorbase::Allowlist();const h::Value *baseChar=nullptr,*baseMoney=nullptr,*houses=nullptr,*cars=nullptr;
  for(const auto& f:base.fields){const auto& field=allow[f.index];if(f.availability!=actorbase::Availability::Observed||!f.value){PendingOnce(p,Pending::IncompleteBase);continue;}
   if(field.name=="char")baseChar=&*f.value;if(field.name=="money")baseMoney=&*f.value;if(field.name=="houses")houses=&*f.value;if(field.name=="cars")cars=&*f.value;
   if(field.role==actorbase::Role::SelectionInput||field.encoding==actorbase::Encoding::OwnedEncodedDsRows||ContactField(field.name))continue;
   p.fields.emplace_back(std::string(field.name),*f.value);
  }
  Need(baseChar&&baseMoney,Code::InvalidBase);Need(Real(*baseMoney)==rules.startingCash,Code::InvalidRules);const auto* stats=std::get_if<h::Value::Array>(&baseChar->data);Need(stats&&stats->size()>=7,Code::InvalidBase);auto updated=*stats;
  for(unsigned i=0;i<7;++i)updated[i]=Number(Real(updated[i])+draft.reputationChanges[i]);h::Value value;value.data=std::move(updated);Put(p.fields,"char",std::move(value));
  value.data=stored->selection.name;Put(p.fields,"myname",std::move(value));h::Value::Object traits;for(const auto& id:draft.selectedPerks){h::Value yes;yes.data=true;traits.emplace_back(id,std::move(yes));}value.data=std::move(traits);Put(p.fields,"traits",std::move(value));
  if(stored->selection.birthday){const auto birthday=*stored->selection.birthday;Put(p.fields,"birthday_month",Number(birthday.month));Put(p.fields,"birthday_day",Number(birthday.day));
   // Native control.Create initializes this PRIVATE claim flag to REAL0.
   // No birthyear/age or UI-only lastdaym cache is invented from world date.
   Put(p.fields,"birthday_gift_claimed",Number(0));}
  const auto wallet=businessman?100000.0:rules.startingCash+draft.moneyPlus;Put(p.fields,"money",Number(wallet));if(wallet<0)PendingOnce(p,Pending::NegativeOpeningCash);
  if(Selected(draft.selectedPerks,"heavy_drinker"))Put(p.fields,"alcoholic",Number(10));if(Selected(draft.selectedPerks,"yakuza_ties"))Put(p.fields,"yakuza_rep",Number(33));if(gambler)Put(p.fields,"poker_open",Number(1));
  if(draft.moneyDebt>0){p.loanIntent=LoanIntent{draft.moneyDebt,0.03};
   if(dependencies.loanCalendar)Need(CalendarValid(*dependencies.loanCalendar,request));
   if(dependencies.loanCalendar&&FreshLoanBase(p.fields)){
    const auto& calendar=*dependencies.loanCalendar;const auto previousAccrual=*ObservedReal(p.fields,"loan_accr_day"),previousClose=*ObservedReal(p.fields,"loan_close_key");
    p.loanWitness=LoanWitness{calendar,previousAccrual,previousClose};h::Value loans;loans.data=h::Value::Array{LoanRow(draft.moneyDebt,calendar.nativeDay)};Put(p.fields,"loans",std::move(loans));
    Put(p.fields,"dolg",Number(draft.moneyDebt));Put(p.fields,"bankprocentvzyal",Number(0.03));
    if(std::floor(previousAccrual)<=0){Put(p.fields,"loan_accr_day",Number(calendar.nativeDay));Put(p.fields,"loan_close_key",Number(calendar.nativeMonthKey));}
   }else{PendingOnce(p,Pending::LoanSchedule);std::erase_if(p.fields,[](const auto& f){return f.first=="dolg"||f.first=="loans"||f.first.starts_with("loan_")||f.first=="bankprocentvzyal";});}}
  if(businessman){PendingOnce(p,Pending::InitialIssuerAllocation);std::erase_if(p.fields,[](const auto& f){return f.first=="company_ac_bought_number"||f.first=="company_ac_average"||f.first=="portfolio_history";});}
  if(Selected(draft.selectedPerks,"ceo"))PendingOnce(p,Pending::SharedCompanyStart);
  result.stage=Stage::Assets;const auto* houseRows=houses?std::get_if<h::Value::Array>(&houses->data):nullptr;const auto* carRows=cars?std::get_if<h::Value::Array>(&cars->data):nullptr;
  if(houseRows&&carRows){assetopening::Input input{*houseRows,*carRows,dependencies.richParentsHouseValue};const auto assets=assetopening::Apply(input,draft.selectedPerks);
   p.assetRecipeCode=assets.code;
   if(assets.code==assetopening::Code::Applied&&assets.draft&&!assets.draft->wholeActorReady&&!assets.draft->spendable){value.data=assets.draft->houses;Put(p.fields,"houses",std::move(value));value.data=assets.draft->cars;Put(p.fields,"cars",std::move(value));p.houseOrigins=assets.draft->houseOrigins;p.carOrigins=assets.draft->carOrigins;PendingOnce(p,Pending::DurableAssetIdentities);}
   else PendingOnce(p,Pending::AssetRecipe);
  }else PendingOnce(p,Pending::AssetRecipe);
  result.stage=Stage::Contacts;if(dependencies.contacts){const auto& deps=*dependencies.contacts;const auto& c=deps.context;
   Need(c.world==request.context.world&&c.session==request.context.session&&c.actor==request.context.player&&c.requestId==request.context.requestId&&c.incarnation==request.incarnation&&c.creationEpoch==request.context.creationEpoch&&c.configurationRevision==request.configurationRevision&&c.canonicalSelectionFingerprint==request.context.selectionFingerprint&&deps.expectedBaseFingerprint==expectedBase,Code::InvalidRequest);
   const auto contacts=contactopening::Apply(base,draft.selectedPerks,deps);
   p.contactRecipeCode=contacts.code;
   if(contacts.code==contactopening::Code::Prepared&&contacts.opening){const auto& o=*contacts.opening;Need(!o.sharedNpcWrites&&!o.wholeActorReady&&!o.spendable&&o.fields.size()==4);for(const auto& [name,v]:o.fields){Need(ContactField(name));Put(p.fields,name,v);}for(auto name:contactFields)Need(Find(p.fields,name)!=nullptr);
    p.contacts=ContactWitness{o.registryFingerprint,o.randomFingerprint,o.randomReceipt,o.registryGeneration,o.registryRevision,o.affectedPeople};
   }else{PendingOnce(p,Pending::ContactRecipe);PendingOnce(p,Pending::StableNpcBindings);}
  }else{PendingOnce(p,Pending::ContactRecipe);PendingOnce(p,Pending::StableNpcBindings);}
  result.stage=Stage::Canonical;std::sort(p.pending.begin(),p.pending.end());p.fingerprint=Hash(Canonical(p));result.projection=std::move(p);result.code=Code::PartialProjected;result.stage=Stage::Complete;
 }catch(const Failure& failure){result.code=failure.code;}catch(...){result.code=Code::Unavailable;}return result;
}
Encoded Encode(const Projection& p)noexcept{try{auto bytes=Canonical(p);Need(Hash(bytes)==p.fingerprint);return {Code::PartialProjected,std::move(bytes)};}catch(const Failure& f){return {f.code,{}};}catch(...){return {Code::Unavailable,{}};}}
bool Validate(const Projection& p)noexcept{return Encode(p).code==Code::PartialProjected;}
const char* Name(Code c)noexcept{switch(c){
#define C(n) case Code::n:return #n
 C(PartialProjected);C(InvalidRequest);C(InvalidSelection);C(InvalidBase);C(InvalidRules);C(InvalidDraft);C(UnsupportedNumericType);C(Limit);C(Unavailable);
#undef C
}return "Unavailable";}
const char* Name(Pending p)noexcept{switch(p){
#define C(n) case Pending::n:return #n
 C(FullPrivateActorSchema);C(ConstructorDefaultsProof);C(BirthdaySelection);C(NativeDerivedCaches);C(OpeningHistoryAndMods);C(IncompleteBase);C(AssetRecipe);C(DurableAssetIdentities);C(ContactRecipe);C(StableNpcBindings);C(LoanSchedule);C(InitialIssuerAllocation);C(SharedCompanyStart);C(NegativeOpeningCash);
#undef C
}return "FullPrivateActorSchema";}
const char* Name(Stage s)noexcept{switch(s){
#define C(n) case Stage::n:return #n
 C(Request);C(Selection);C(Base);C(Rules);C(Draft);C(Scalars);C(Assets);C(Contacts);C(Canonical);C(Complete);
#undef C
}return "Request";}
}
