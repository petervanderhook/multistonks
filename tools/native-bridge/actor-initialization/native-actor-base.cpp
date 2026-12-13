#include "native-actor-base.hpp"
#include "native-actor-partition.hpp"
#include <algorithm>
#include <bit>
#include <bcrypt.h>
#include <cmath>
#include <cstring>
#include <set>

namespace stonks::actorbase {
namespace h=hostopening;using namespace YYTK;using namespace Aurie;
namespace {
constexpr Encoding D=Encoding::Data,L=Encoding::OwnedEncodedDsRows;
constexpr Role P=Role::PrivateObservation,S=Role::SelectionInput;
constexpr Descriptor fields[]{
 {"alcoholic",D,P},{"trade_zab_days",D,P},{"fca_predupr",D,P},{"perhseporushennya",D,P},{"fca_points",D,P},
 {"birthday_month",D,S},{"birthday_day",D,S},{"laywer_hired",D,P},{"days_with_bad_carma",D,P},{"turma",D,P},
 {"short_dolg",D,P},{"myname",D,S},{"deposit",D,P},{"repa",D,P},{"karma",D,P},{"depositdays",D,P},
 {"depositprocent",D,P},{"deposit_rate",D,P},{"happy",D,P},{"cozy",D,P},{"stress",D,P},{"pidozra",D,P},
 {"dolg",D,P},{"money",D,P},{"bankprocentvzyal",D,P},{"loan_accr_day",D,P},{"loan_close_key",D,P},
 {"loan_mpaid",D,P},{"loan_mint",D,P},{"illegal",D,P},{"hospital",D,P},{"hospital_days",D,P},
 {"bonds",D,P},{"loans",D,P},{"portfolio_history",D,P},{"traits",D,S},{"company_limit_kil_perk",D,P},
 {"human_talking_today",D,P},{"human_talking",D,P},{"company_ac_bought_number",D,P},{"company_ac_average",D,P},
 {"human_friend",D,P},{"char",D,P},{"human_known_relations",D,P},{"houses",L,P},{"cars",L,P}
};
constexpr bool PrivateFields(){for(std::size_t i=0;i<44;++i){bool found=false;for(const auto& f:actorpartition::NativeFields)if(f.name==fields[i].name&&f.scope==actorpartition::Scope::Private&&f.rows==actorpartition::RowPolicy::WholeValue)found=true;if(!found)return false;}return true;}
static_assert(std::size(fields)==46&&PrivateFields());
struct Failure {Availability availability;};
void Need(bool yes,Availability why=Availability::Unsupported){if(!yes)throw Failure{why};}
bool Utf8(std::string_view s){for(std::size_t i=0;i<s.size();){auto c=static_cast<unsigned char>(s[i++]);if(c<128){if(!c)return false;continue;}unsigned n=0;std::uint32_t v=0,min=0;
 if(c>=194&&c<=223){n=1;v=c&31;min=128;}else if(c>=224&&c<=239){n=2;v=c&15;min=2048;}else if(c>=240&&c<=244){n=3;v=c&7;min=65536;}else return false;
 if(n>s.size()-i)return false;while(n--){c=static_cast<unsigned char>(s[i++]);if((c&192)!=128)return false;v=(v<<6)|(c&63);}if(v<min||v>0x10ffff||(v>=0xd800&&v<=0xdfff))return false;}return true;}
struct Writer {
 std::string bytes;std::size_t nodes=0;
 void Raw(std::string_view s){Need(s.size()<=MaxBytes-bytes.size(),Availability::Limit);bytes+=s;}
 void N(std::uint64_t n){char b[8];for(unsigned i=0;i<8;++i)b[i]=static_cast<char>((n>>(i*8))&255);Raw({b,8});}
 void Text(std::string_view s,std::size_t max=h::MaxStringBytes){Need(s.size()<=max,Availability::Limit);Need(Utf8(s));N(s.size());Raw(s);}
 void Value(const h::Value& v,unsigned depth=0){Need(depth<=MaxDepth&&++nodes<=MaxNodes,Availability::Limit);Need(!v.data.valueless_by_exception());N(v.data.index());
  std::visit([&](const auto& x){using T=std::decay_t<decltype(x)>;
   if constexpr(std::is_same_v<T,std::monostate>){}
   else if constexpr(std::is_same_v<T,bool>)N(x?1:0);
   else if constexpr(std::is_same_v<T,std::int32_t>||std::is_same_v<T,std::int64_t>)N(static_cast<std::uint64_t>(x));
   else if constexpr(std::is_same_v<T,double>){Need(std::isfinite(x));N(std::bit_cast<std::uint64_t>(x));}
   else if constexpr(std::is_same_v<T,std::string>)Text(x);
   else if constexpr(std::is_same_v<T,h::Value::Array>){Need(x.size()<=MaxItems,Availability::Limit);N(x.size());for(const auto& item:x)Value(item,depth+1);}
   else {Need(x.size()<=MaxItems,Availability::Limit);std::vector<const std::pair<std::string,h::Value>*> sorted;for(const auto& item:x)sorted.push_back(&item);
    std::sort(sorted.begin(),sorted.end(),[](auto a,auto b){return std::lexicographical_compare(a->first.begin(),a->first.end(),b->first.begin(),b->first.end(),[](unsigned char x,unsigned char y){return x<y;});});N(sorted.size());std::string previous;bool first=true;
    for(auto item:sorted){Need(!item->first.empty()&&(first||previous!=item->first));first=false;previous=item->first;Text(item->first,h::MaxFieldNameBytes);Value(item->second,depth+1);}}
  },v.data);
 }
};
bool Slot(std::string_view key){if(key.size()<10||key.size()>11||key.rfind("saveslot_",0)!=0)return false;unsigned slot=0;for(std::size_t i=9;i<key.size();++i){auto c=key[i];if(c<'0'||c>'9')return false;slot=slot*10+static_cast<unsigned>(c-'0');}return slot<=15&&key=="saveslot_"+std::to_string(slot);}
h::Encoded ProvenanceBytes(const h::Provenance& p){return h::Encode(h::Opening{p,{{"actorBaseProvenance",h::Value{}}}});}
bool Context(const creation::Record& t,const h::Provenance& p)noexcept{try{
 if(t.phase!=creation::Phase::CharacterSelecting||!t.nativeAssigned||t.context.mappingRevision!=2||t.worldId!=p.world||t.context.session!=p.session||t.context.host!=p.host||t.context.requestId!=p.requestId)return false;
 if(!Slot(t.context.slotKey))return false;
 return ProvenanceBytes(p).code==h::CodecCode::Accepted;
 }catch(...){return false;}
}
h::Digest Hash(std::string_view bytes){h::Digest d{};Need(bytes.size()<=MaxBytes,Availability::Limit);Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),d.data(),static_cast<ULONG>(d.size()))>=0);return d;}
std::string Canonical(const Record& r){Need(r.schema==1&&r.partitionSha256==actorpartition::SourceSha256&&!r.wholeActorReady&&!r.spendable&&!r.constructorDefaultsProven);const auto provenance=ProvenanceBytes(r.provenance);Need(provenance.code==h::CodecCode::Accepted);
 Writer w;w.Raw("NBAS1");w.Text(actorpartition::SourceSha256,96);w.N(provenance.bytes.size());w.Raw(provenance.bytes);Need(Slot(r.slotKey));w.Text(r.slotKey,32);Need(r.fields.size()==std::size(fields));w.N(r.fields.size());
 for(std::size_t i=0;i<r.fields.size();++i){const auto& f=r.fields[i];Need(f.index==i);w.N(i);w.Text(fields[i].name,96);w.N(static_cast<unsigned>(fields[i].encoding));w.N(static_cast<unsigned>(fields[i].role));w.N(static_cast<unsigned>(f.availability));
  Need(f.availability>=Availability::Observed&&f.availability<=Availability::Limit);Need((f.availability==Availability::Observed)==f.value.has_value());
  if(f.value){if(fields[i].encoding==L){const auto* a=std::get_if<h::Value::Array>(&f.value->data);Need(a!=nullptr);for(const auto& row:*a)Need(std::holds_alternative<std::string>(row.data));}w.Value(*f.value);}}
 return w.bytes;
}
bool Memory(const void* p,std::size_t n){if(!p)return false;const auto start=reinterpret_cast<std::uintptr_t>(p);if(n>UINTPTR_MAX-start)return false;auto at=start;while(at<start+n){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
 const auto access=m.Protect&255;switch(access){case PAGE_READONLY:case PAGE_READWRITE:case PAGE_WRITECOPY:case PAGE_EXECUTE_READ:case PAGE_EXECUTE_READWRITE:case PAGE_EXECUTE_WRITECOPY:break;default:return false;}
 const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>at||m.RegionSize>UINTPTR_MAX-base)return false;auto next=base+m.RegionSize;if(next<=at)return false;at=next;}return true;}
double Number(const RValue& v){Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);const double n=v.ToDouble();Need(std::isfinite(n));return n;}
std::size_t Count(const RValue& v,std::size_t max=MaxItems){const auto n=Number(v);Need(n>=0&&n<=static_cast<double>(max)&&std::floor(n)==n,Availability::Limit);return static_cast<std::size_t>(n);}
bool Flag(const RValue& v){if(v.m_Kind==VALUE_BOOL){const auto n=v.ToDouble();Need(n==0||n==1);return n==1;}const auto n=Number(v);Need(n==0||n==1);return n==1;}
struct Reader {
 YYTKInterface* e;Diagnostic& diagnostic;std::size_t nodes=0,bytes=0;std::set<const void*> active;
 std::size_t Size(RValue& v){Need(v.m_Kind==VALUE_ARRAY);std::size_t n=0;Need(AurieSuccess(e->GetArraySize(v,n)));Need(n<=MaxItems,Availability::Limit);return n;}
 RValue At(RValue& a,std::size_t i){RValue* v=nullptr;Need(AurieSuccess(e->GetArrayEntry(a,i,v))&&Memory(v,sizeof(*v)));return *v;}
 std::string Text(const RValue& v,std::size_t max=h::MaxStringBytes){diagnostic.nativeKind=static_cast<int>(v.m_Kind);Need(v.m_Kind==VALUE_STRING);const auto n=Count(e->CallBuiltin("string_byte_length",{v}),max);const char* p=v.ToCString();Need(Memory(p,n+1)&&p[n]==0&&!std::memchr(p,0,n));Need(n<=MaxBytes-bytes,Availability::Limit);bytes+=n;std::string out(p,n);Need(Utf8(out));return out;}
 h::Value Copy(RValue v,unsigned depth=0){diagnostic.nativeKind=static_cast<int>(v.m_Kind);Need(depth<=MaxDepth&&++nodes<=MaxNodes,Availability::Limit);h::Value out;
  switch(v.m_Kind){case VALUE_NULL:return out;case VALUE_BOOL:out.data=Flag(v);return out;case VALUE_REAL:Need(std::isfinite(v.m_Real));out.data=v.m_Real;return out;case VALUE_INT32:out.data=v.m_i32;return out;case VALUE_INT64:out.data=v.m_i64;return out;case VALUE_STRING:out.data=Text(v);return out;case VALUE_ARRAY:case VALUE_OBJECT:break;default:throw Failure{Availability::Unsupported};}
  Need(v.m_Pointer&&active.insert(v.m_Pointer).second);struct Leave{std::set<const void*>& s;const void* p;~Leave(){s.erase(p);}}leave{active,v.m_Pointer};
  if(v.m_Kind==VALUE_ARRAY){h::Value::Array a;const auto n=Size(v);a.reserve(n);for(std::size_t i=0;i<n;++i)a.push_back(Copy(At(v,i),depth+1));out.data=std::move(a);return out;}
  Need(Flag(e->CallBuiltin("is_struct",{v})));auto names=e->CallBuiltin("variable_struct_get_names",{v});const auto n=Size(names);h::Value::Object object;std::set<std::string> keys;
  for(std::size_t i=0;i<n;++i){auto name=At(names,i);auto key=Text(name,h::MaxFieldNameBytes);Need(!key.empty()&&keys.insert(key).second);object.emplace_back(std::move(key),Copy(e->CallBuiltin("variable_struct_get",{v,name}),depth+1));}out.data=std::move(object);return out;
 }
 h::Value Rows(RValue list){diagnostic.stage=Stage::DsHandle;diagnostic.nativeKind=static_cast<int>(list.m_Kind);
  // Same opaque DS operand contract as NativeHostOpening::DurableList. Modern
  // runner typed references go ONLY to DS builtins, never numeric conversion
  // or detached DATA. ds_exists verifies this exact native operand is a list.
  Need(list.m_Kind==VALUE_REF||list.m_Kind==VALUE_REAL||list.m_Kind==VALUE_INT32||list.m_Kind==VALUE_INT64);
  diagnostic.stage=Stage::DsExists;auto exists=e->CallBuiltin("ds_exists",{list,RValue(2.0)});diagnostic.nativeKind=static_cast<int>(exists.m_Kind);Need(Flag(exists));
  diagnostic.stage=Stage::DsCount;auto size=e->CallBuiltin("ds_list_size",{list});diagnostic.nativeKind=static_cast<int>(size.m_Kind);const auto n=Count(size);h::Value::Array a;a.reserve(n);
  for(std::size_t i=0;i<n;++i){diagnostic.stage=Stage::DsRow;auto row=e->CallBuiltin("ds_list_find_value",{list,RValue(static_cast<double>(i))});h::Value value;value.data=Text(row);a.push_back(std::move(value));Need(++nodes<=MaxNodes,Availability::Limit);}h::Value out;out.data=std::move(a);return out;
 }
};
}
std::span<const Descriptor> Allowlist()noexcept{return fields;}
Result SealDetached(const creation::Record& ticket,const h::Provenance& provenance,std::vector<Field> values){Result out;out.diagnostic.stage=Stage::Context;
 try{if(!Context(ticket,provenance))return out;Record r;r.partitionSha256=actorpartition::SourceSha256;r.provenance=provenance;r.slotKey=ticket.context.slotKey;r.fields=std::move(values);out.diagnostic.stage=Stage::Seal;r.fingerprint=Hash(Canonical(r));out.record=std::move(r);out.code=Code::Captured;out.diagnostic.stage=Stage::Complete;}
 catch(const Failure& f){out.code=f.availability==Availability::Limit?Code::Limit:Code::InvalidInput;}catch(...){out.code=Code::Unavailable;}return out;
}
bool Validate(const Record& r)noexcept{try{return r.fingerprint==Hash(Canonical(r));}catch(...){return false;}}
Encoded EncodeDetached(const Record& r)noexcept{try{auto bytes=Canonical(r);if(Hash(bytes)!=r.fingerprint)return {};return {Code::Captured,std::move(bytes)};}catch(const Failure& f){return {f.availability==Availability::Limit?Code::Limit:Code::InvalidInput,{}};}catch(...){return {Code::Unavailable,{}};}}
NativeActorBase::NativeActorBase(YYTKInterface* engine,bool steam):engine_(engine),steam_(steam){}
bool NativeActorBase::BindEngineThread(DWORD thread)noexcept{if(!engine_||!thread||thread!=GetCurrentThreadId()||running_||(thread_&&thread_!=thread))return false;thread_=thread;return true;}
Result NativeActorBase::CaptureBeforeGostart(const creation::Record& ticket,const h::Provenance& provenance)noexcept{Result out;out.diagnostic.stage=Stage::Context;
 if(!Context(ticket,provenance)||provenance.edition!=(steam_?h::Edition::Steam:h::Edition::Gog))return out;
 if(!thread_||thread_!=GetCurrentThreadId()){out.code=Code::WrongThread;return out;}if(attempted_||running_){out.code=Code::AlreadyAttempted;return out;}attempted_=running_=true;struct Leave{bool& b;~Leave(){b=false;}}leave{running_};
 try{out.diagnostic.stage=Stage::Controller;auto object=engine_->CallBuiltin("asset_get_index",{RValue("o_control")});Need(Count(engine_->CallBuiltin("instance_number",{object}),h::MaxExactId)==1);auto control=engine_->CallBuiltin("instance_find",{object,RValue(0)});Need(Flag(engine_->CallBuiltin("instance_exists",{control})));
  auto id=engine_->CallBuiltin("variable_instance_get",{control,RValue("id")});std::int64_t actual=-1;if(id.m_Kind==VALUE_REF)actual=id.ToInt64();else{const auto n=Number(id);Need(n>=0&&n<=static_cast<double>(h::MaxExactId)&&std::floor(n)==n);actual=static_cast<std::int64_t>(n);}if(actual!=provenance.controllerId){out.code=Code::ControllerMismatch;return out;}
  Reader reader{engine_,out.diagnostic};std::vector<Field> captured;captured.reserve(std::size(fields));std::vector<Diagnostic> unavailable;unavailable.reserve(std::size(fields));
  for(std::size_t i=0;i<std::size(fields);++i){out.diagnostic={Stage::Presence,static_cast<unsigned>(i),-1};Field f;f.index=static_cast<std::uint16_t>(i);auto beforeNodes=reader.nodes,beforeBytes=reader.bytes;
   try{const auto name=RValue(fields[i].name.data());if(!Flag(engine_->CallBuiltin("variable_global_exists",{name}))){unavailable.push_back(out.diagnostic);captured.push_back(std::move(f));continue;}
    out.diagnostic.stage=Stage::Read;auto value=engine_->CallBuiltin("variable_global_get",{name});out.diagnostic.nativeKind=static_cast<int>(value.m_Kind);
    if(value.m_Kind==VALUE_UNDEFINED){f.availability=Availability::Undefined;unavailable.push_back(out.diagnostic);captured.push_back(std::move(f));continue;}
    out.diagnostic.stage=fields[i].encoding==L?Stage::DsRows:Stage::Copy;f.value=fields[i].encoding==L?reader.Rows(value):reader.Copy(value);f.availability=Availability::Observed;
   }catch(const Failure& failure){unavailable.push_back(out.diagnostic);f.value.reset();f.availability=failure.availability;reader.nodes=beforeNodes;reader.bytes=beforeBytes;}
   captured.push_back(std::move(f));
  }
  // Still the same actual controller after all reads; no native aliases survive.
  Need(Flag(engine_->CallBuiltin("instance_exists",{control})));auto again=engine_->CallBuiltin("variable_instance_get",{control,RValue("id")});Need(again.m_Kind==VALUE_REF?again.ToInt64()==actual:Number(again)==static_cast<double>(actual));
  out=SealDetached(ticket,provenance,std::move(captured));out.unavailable=std::move(unavailable);return out;
 }catch(...){out.code=out.diagnostic.stage==Stage::Controller?Code::ControllerMismatch:Code::Unavailable;out.record.reset();return out;}
}
const char* Name(Code c)noexcept{switch(c){
#define C(n) case Code::n:return #n
 C(Captured);C(InvalidInput);C(WrongThread);C(AlreadyAttempted);C(ControllerMismatch);C(Unavailable);C(Limit);
#undef C
}return "Unavailable";}
const char* Name(Stage s)noexcept{switch(s){
#define C(n) case Stage::n:return #n
 C(None);C(Context);C(Controller);C(Presence);C(Read);C(Copy);C(DsRows);C(Seal);C(Complete);C(DsHandle);C(DsExists);C(DsCount);C(DsRow);
#undef C
}return "None";}
}
