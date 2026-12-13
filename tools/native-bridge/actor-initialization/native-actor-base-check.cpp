#include "native-actor-base.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
#include <fstream>
#include <bit>
namespace b=stonks::actorbase;namespace h=stonks::hostopening;namespace c=stonks::creation;
namespace {unsigned checks=0;void Check(bool x,const char* label){++checks;if(!x)throw std::runtime_error(label);}
h::Value N(double x){h::Value v;v.data=x;return v;}
struct Fixture {c::Record ticket;h::Provenance provenance;std::vector<b::Field> fields;};
Fixture Input(){Fixture f;f.provenance.world[0]=1;f.provenance.session[0]=2;f.provenance.host[0]=3;f.provenance.selectionFingerprint[0]=4;f.provenance.requestId=5;f.provenance.creationEpoch=6;f.provenance.controllerId=100001;
 f.provenance.edition=h::Edition::Steam;f.provenance.gostartEntryRva=0x876910;f.provenance.afterCreationReturnRva=0x87abc8;f.provenance.nativeSaveCallRva=0x87ac67;
 f.ticket.worldId=f.provenance.world;f.ticket.context.session=f.provenance.session;f.ticket.context.host=f.provenance.host;f.ticket.context.requestId=5;f.ticket.context.slotKey="saveslot_0";f.ticket.phase=c::Phase::CharacterSelecting;f.ticket.nativeAssigned=true;
 for(std::size_t i=0;i<b::Allowlist().size();++i)f.fields.push_back({static_cast<std::uint16_t>(i),b::Availability::Missing,{}});return f;}
std::size_t Index(std::string_view name){for(std::size_t i=0;i<b::Allowlist().size();++i)if(b::Allowlist()[i].name==name)return i;throw 1;}
void Set(Fixture& f,std::string_view key,h::Value value){auto& field=f.fields[Index(key)];field.availability=b::Availability::Observed;field.value=std::move(value);}
template<class Mutate>void Reject(const char* label,Mutate mutate){auto f=Input();mutate(f);Check(b::SealDetached(f.ticket,f.provenance,std::move(f.fields)).code!=b::Code::Captured,label);}
void NumberAt(std::string& bytes,std::size_t at,std::uint64_t n){for(unsigned i=0;i<8;++i)bytes.at(at+i)=static_cast<char>((n>>(8*i))&255);}
std::uint64_t ReadNumber(const std::string& bytes,std::size_t& at){std::uint64_t n=0;for(unsigned i=0;i<8;++i)n|=static_cast<std::uint64_t>(static_cast<unsigned char>(bytes.at(at++)))<<(8*i);return n;}
void SkipText(const std::string& bytes,std::size_t& at){const auto n=ReadNumber(bytes,at);at+=static_cast<std::size_t>(n);}
void DecodeChecks(){auto f=Input();h::Value all;h::Value null,boolean,i32,i64,real,text,array;
 boolean.data=true;i32.data=std::numeric_limits<std::int32_t>::min();i64.data=std::numeric_limits<std::int64_t>::min();real.data=-0.0;text.data=std::string("detached \xc3\xa9");array.data=h::Value::Array{null,boolean,i32,i64,real,text};
 all.data=h::Value::Object{{"nested",array}};Set(f,"loans",all);h::Value row;row.data=std::string("exact encoded asset row");h::Value rows;rows.data=h::Value::Array{row};Set(f,"houses",rows);Set(f,"cars",rows);
 auto sealed=b::SealDetached(f.ticket,f.provenance,f.fields);auto bytes=b::EncodeDetached(*sealed.record).bytes;
 auto decode=[&](std::string_view input){return b::DecodeDetached(input,f.ticket,f.provenance);};
 auto good=decode(bytes);Check(good.code==b::Code::Captured&&good.record&&good.record->fingerprint==sealed.record->fingerprint,"all canonical native scalar types and nested asset rows decode exactly");
 Check(b::EncodeDetached(*good.record).bytes==bytes&&!good.record->wholeActorReady&&!good.record->spendable,"decoded partial observation preserves exact bytes without grant");
 const auto preserved=b::EncodeDetached(*good.record).bytes;bytes[0]='X';Check(b::EncodeDetached(*good.record).bytes==preserved,"decoded DATA owns its bytes independently of input lifetime");bytes=preserved;
 const auto bad=[&](std::string input,const char* label){Check(decode(input).code!=b::Code::Captured,label);};
 for(const auto cut:{std::size_t(0),std::size_t(4),std::size_t(5),std::size_t(12),bytes.size()/2,bytes.size()-1})bad(bytes.substr(0,cut),"truncation at framing and nested DATA boundaries rejected");
 bad(bytes+"x","trailing bytes rejected");auto malformed=bytes;malformed[4]='2';bad(malformed,"unknown framing version rejected");
 malformed=bytes;malformed[13]^=1;bad(malformed,"source partition hash mismatch rejected");
 malformed=bytes;NumberAt(malformed,5,std::numeric_limits<std::uint64_t>::max());bad(malformed,"unbounded source string length rejected before allocation");
 Check(decode(std::string(b::MaxBytes+1,'x')).code==b::Code::Limit,"whole payload size bounded before parsing");
 for(unsigned i=0;i<9;++i){auto ticket=f.ticket;auto p=f.provenance;
  if(i==0){ticket.worldId[0]^=1;p.world=ticket.worldId;}if(i==1){ticket.context.session[0]^=1;p.session=ticket.context.session;}if(i==2){ticket.context.host[0]^=1;p.host=ticket.context.host;}
  if(i==3){++ticket.context.requestId;p.requestId=ticket.context.requestId;}if(i==4)++p.creationEpoch;if(i==5)++p.controllerId;if(i==6)p.selectionFingerprint[0]^=1;if(i==7)ticket.context.slotKey="saveslot_1";if(i==8)ticket.nativeAssigned=false;
  Check(b::DecodeDetached(bytes,ticket,p).code!=b::Code::Captured,"canonical bytes cannot bind another trusted world/session/host/request/epoch/controller/selection/slot");}
 // A single observed field permits precise adversarial DATA encodings without
 // sharing the production parser. Rest of the record stays valid and fixed.
 auto single=Input();Set(single,"alcoholic",N(1));const auto original=b::EncodeDetached(*b::SealDetached(single.ticket,single.provenance,single.fields).record).bytes;
 std::size_t at=5;SkipText(original,at);SkipText(original,at);SkipText(original,at);const auto countAt=at;ReadNumber(original,at);const auto fieldAt=at;ReadNumber(original,at);SkipText(original,at);const auto encodingAt=at;ReadNumber(original,at);const auto roleAt=at;ReadNumber(original,at);const auto stateAt=at;ReadNumber(original,at);const auto valueAt=at;
 auto rejectSingle=[&](std::string input,const char* label){Check(b::DecodeDetached(input,single.ticket,single.provenance).code!=b::Code::Captured,label);};
 for(const auto [position,value]:{std::pair{countAt,45ULL},std::pair{fieldAt,1ULL},std::pair{encodingAt,1ULL},std::pair{roleAt,1ULL},std::pair{stateAt,5ULL},std::pair{valueAt,8ULL}}){malformed=original;NumberAt(malformed,position,value);rejectSingle(malformed,"fixed field coverage/index/encoding/role/state/type cannot be forged");}
 const auto replaceValue=[&](std::string raw){auto input=original;input.replace(valueAt,16,raw);return input;};
 auto raw=[](std::initializer_list<std::uint64_t> values){std::string result(values.size()*8,'\0');std::size_t p=0;for(auto n:values){NumberAt(result,p,n);p+=8;}return result;};
 rejectSingle(replaceValue(raw({1,2})),"noncanonical bool rejected");rejectSingle(replaceValue(raw({2,0xffffffffULL})),"int32 negative must have canonical sign extension");
 rejectSingle(replaceValue(raw({4,std::bit_cast<std::uint64_t>(std::numeric_limits<double>::infinity())})),"nonfinite real rejected");
 rejectSingle(replaceValue(raw({6,b::MaxItems+1})),"container item limit enforced before reserve");
 auto invalidText=raw({5,2});invalidText.append("\xc0\xaf",2);rejectSingle(replaceValue(invalidText),"malformed UTF8 rejected");
 auto duplicate=raw({7,2,1});duplicate+='a';duplicate+=raw({0,1});duplicate+='a';duplicate+=raw({0});rejectSingle(replaceValue(duplicate),"duplicate object keys rejected");
 auto unordered=raw({7,2,1});unordered+='b';unordered+=raw({0,1});unordered+='a';unordered+=raw({0});rejectSingle(replaceValue(unordered),"noncanonical object key order rejected");
 std::string deep;for(unsigned i=0;i<b::MaxDepth+1;++i)deep+=raw({6,1});deep+=raw({0});rejectSingle(replaceValue(deep),"nested DATA depth bounded");
 auto many=raw({6,17});for(unsigned i=0;i<17;++i){many+=raw({6,b::MaxItems});for(unsigned j=0;j<b::MaxItems;++j)many+=raw({0});}rejectSingle(replaceValue(many),"aggregate node count bounded across nested containers");
 auto nonRow=Input();Set(nonRow,"houses",rows);auto assetBytes=b::EncodeDetached(*b::SealDetached(nonRow.ticket,nonRow.provenance,nonRow.fields).record).bytes;const auto rowText=assetBytes.find("exact encoded asset row");Check(rowText!=std::string::npos,"synthetic asset text located");assetBytes.replace(rowText-16,16+std::string_view("exact encoded asset row").size(),raw({3,7}));rejectSingle(assetBytes,"owned asset row must stay STRING after parse");
}
}
int main(int argc,char** argv){try{Check(b::Allowlist().size()==46,"fixed private allowlist");auto f=Input();auto r=b::SealDetached(f.ticket,f.provenance,f.fields);Check(r.code==b::Code::Captured&&r.record&&b::Validate(*r.record),"explicit unavailable observation seals without fabricating values");
 DecodeChecks();
 Check(!r.record->wholeActorReady&&!r.record->spendable&&!r.record->constructorDefaultsProven,"partial observation grants no defaults/readiness");
 for(const auto& field:r.record->fields)Check(!field.value&&field.availability==b::Availability::Missing,"missing is explicit absence");
 h::Value contacts;contacts.data=h::Value::Array(292,N(0));Set(f,"human_friend",contacts);h::Value rows;h::Value row;row.data=std::string("synthetic_encoded_native_row");rows.data=h::Value::Array{row};Set(f,"cars",rows);Set(f,"houses",rows);
 auto observed=b::SealDetached(f.ticket,f.provenance,f.fields);Check(observed.code==b::Code::Captured&&b::Validate(*observed.record),"contacts beyond HOP256 and detached owned asset rows preserved");
 std::get<h::Value::Array>(f.fields[Index("human_friend")].value->data)[0]=N(999);Check(std::get<double>(std::get<h::Value::Array>(observed.record->fields[Index("human_friend")].value->data)[0].data)==0,"no shallow DATA alias to caller");
 auto changed=b::SealDetached(f.ticket,f.provenance,f.fields);Check(changed.record->fingerprint!=observed.record->fingerprint,"actual field change changes fingerprint");
 auto tampered=*observed.record;tampered.fields[Index("cars")].value->data=h::Value::Array{};Check(!b::Validate(tampered),"detached byte change rejects fingerprint");tampered=*observed.record;tampered.wholeActorReady=true;Check(!b::Validate(tampered),"no Ready promotion");
 tampered=*observed.record;tampered.partitionSha256[0]^=1;Check(!b::Validate(tampered),"scope source hash is pinned");tampered=*observed.record;tampered.schema=2;Check(!b::Validate(tampered),"unsupported schema rejected");
 auto again=b::SealDetached(f.ticket,f.provenance,f.fields);Check(again.record->fingerprint==changed.record->fingerprint,"same exact provenance and DATA canonical idempotence");
 for(unsigned i=0;i<8;++i)Reject("trusted creation provenance mismatch",[&](auto& x){if(i==0)x.ticket.worldId[0]^=1;if(i==1)x.ticket.context.host[0]^=1;if(i==2)x.ticket.context.session[0]^=1;if(i==3)++x.ticket.context.requestId;if(i==4)x.ticket.nativeAssigned=false;if(i==5)x.ticket.phase=c::Phase::NativeAssigned;if(i==6)x.provenance.selectionFingerprint={};if(i==7)x.provenance.gostartEntryRva++;});
 for(const char* key:{"saveslot_00","saveslot_16","../saveslot_0","saveslot_0/","saveslot_x"})Reject("noncanonical native slot rejected",[&](auto& x){x.ticket.context.slotKey=key;});
 Reject("missing field coverage rejected",[](auto& x){x.fields.pop_back();});Reject("duplicate/foreign field index rejected",[](auto& x){x.fields[1].index=0;});
 Reject("unavailable cannot carry DATA",[](auto& x){x.fields[0].value=N(0);});Reject("observed cannot omit DATA",[](auto& x){x.fields[0].availability=b::Availability::Observed;});
 Reject("asset DS handle cannot masquerade as rows",[](auto& x){Set(x,"cars",N(10));});Reject("asset row must remain exact string",[](auto& x){h::Value v;v.data=h::Value::Array{N(1)};Set(x,"cars",v);});
 Reject("nonfinite DATA rejected",[](auto& x){Set(x,"money",N(std::numeric_limits<double>::infinity()));});Reject("invalid UTF8 rejected",[](auto& x){h::Value v;v.data=std::string("\xc0\xaf",2);Set(x,"myname",v);});
 Reject("oversized contacts never truncate",[](auto& x){h::Value v;v.data=h::Value::Array(b::MaxItems+1,N(0));Set(x,"human_friend",v);});
 Reject("duplicate struct member rejected",[](auto& x){h::Value v;v.data=h::Value::Object{{"value",N(1)},{"value",N(2)}};Set(x,"loans",v);});
 Reject("deep DATA graph fails bounded capture",[](auto& x){h::Value v=N(0);for(unsigned i=0;i<10;++i){h::Value next;next.data=h::Value::Array{v};v=std::move(next);}Set(x,"loans",v);});
 Reject("aggregate nodes bounded across fields",[](auto& x){h::Value v;v.data=h::Value::Array(b::MaxItems,N(0));for(unsigned i=0;i<17;++i){x.fields[i].availability=b::Availability::Observed;x.fields[i].value=v;}});
 auto a=Input(),other=Input();h::Value object;object.data=h::Value::Object{{"b",N(2)},{"a",N(1)}};Set(a,"loans",object);object.data=h::Value::Object{{"a",N(1)},{"b",N(2)}};Set(other,"loans",object);
 Check(b::SealDetached(a.ticket,a.provenance,a.fields).record->fingerprint==b::SealDetached(other.ticket,other.provenance,other.fields).record->fingerprint,"native struct enumeration order does not alter fingerprint");
 b::NativeActorBase noEngine(nullptr,true);Check(!noEngine.BindEngineThread(GetCurrentThreadId()),"no engine bind unavailable");Check(noEngine.CaptureBeforeGostart(a.ticket,a.provenance).code==b::Code::WrongThread,"capture fails before any engine call");
 auto encoded=b::EncodeDetached(*observed.record);Check(encoded.code==b::Code::Captured&&encoded.bytes.starts_with("NBAS1")&&encoded.bytes.size()<=b::MaxBytes,"bounded exact canonical payload exposed");Check(b::EncodeDetached(tampered).code==b::Code::InvalidInput,"tampered record cannot produce accepted bytes");
 if(argc==2){const auto root=std::filesystem::absolute(argv[1]);Check(std::filesystem::is_empty(root),"fresh ignored private fixture required");
  auto stored=b::PersistDetached(*observed.record,root);if(stored.code!=b::StoreCode::Stored)std::cerr<<"first PersistDetached="<<b::Name(stored.code)<<" stage="<<stored.stage<<" error="<<stored.error<<'\n';Check(stored.code==b::StoreCode::Stored&&stored.fingerprint==observed.record->fingerprint&&stored.bytes==encoded.bytes.size(),"private CREATE_NEW write flushed and verified");
  Check(b::PersistDetached(*observed.record,root).code==b::StoreCode::Duplicate,"reopened exact private receipt duplicate");Check(b::PersistDetached(*changed.record,root).code==b::StoreCode::Conflict,"same world changed capture cannot overwrite");
  auto path=std::filesystem::directory_iterator(root)->path();std::ifstream in(path,std::ios::binary);std::string bytes((std::istreambuf_iterator<char>(in)),{});in.close();Check(bytes==encoded.bytes,"stored file is exact sealed canonical payload");
  Check(b::PersistDetached(tampered,root).code==b::StoreCode::InvalidInput,"invalid schema refused before file open");
  {std::ofstream corrupt(path,std::ios::binary|std::ios::trunc);corrupt<<"synthetic incomplete crash file";}
  Check(b::PersistDetached(*observed.record,root).code==b::StoreCode::Conflict,"incomplete crash file preserved and quarantined");Check(std::filesystem::file_size(path)==std::string_view("synthetic incomplete crash file").size(),"conflicting bytes never repaired");
  auto foreign=f;foreign.ticket.worldId[0]=foreign.provenance.world[0]=99;auto next=b::SealDetached(foreign.ticket,foreign.provenance,foreign.fields);Check(b::PersistDetached(*next.record,root).code==b::StoreCode::Stored,"another world stores distinct immutable receipt");
  {std::ofstream fixture(path,std::ios::binary|std::ios::trunc);fixture.write(encoded.bytes.data(),static_cast<std::streamsize>(encoded.bytes.size()));} // synthetic fixture reset only
  auto link=root/"synthetic-link";Check(CreateHardLinkW(link.c_str(),path.c_str(),nullptr)!=FALSE,"synthetic hardlink fixture");Check(b::PersistDetached(*observed.record,root).code==b::StoreCode::Conflict,"otherwise exact hardlinked receipt fails closed");
  Check(b::PersistDetached(*observed.record,std::filesystem::path("relative-root")).code==b::StoreCode::Unavailable,"relative private root never written");
 }
 std::cout<<"PASS "<<checks<<" detached native actor-base checks; no engine calls\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
