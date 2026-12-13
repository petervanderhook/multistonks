#include "native-perk-draft.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <set>

namespace stonks::perkdraft {
using namespace YYTK;using namespace Aurie;namespace ho=hostopening;
namespace {
struct Failure {Code code;};void Need(bool yes,Code code=Code::UnsupportedDescriptor){if(!yes)throw Failure{code};}
void Trace(Result& out,Stage stage,Field field=Field::None,int kind=-1){out.diagnostic={stage,field,kind};}
void Kind(Result& out,const RValue& value){out.diagnostic.nativeKind=static_cast<int>(value.m_Kind);}
template<class T>bool Nonzero(const T& v){return std::any_of(v.begin(),v.end(),[](auto n){return n!=0;});}
bool Known(std::string_view s){return std::find(characterselection::NativePerkIds.begin(),characterselection::NativePerkIds.end(),s)!=characterselection::NativePerkIds.end();}
bool Ids(const std::vector<std::string>& ids){if(ids.empty()||ids.size()>3)return false;std::set<std::string> seen;for(const auto& id:ids)if(!Known(id)||!seen.insert(id).second)return false;return true;}
bool Memory(const void* p,std::size_t n){auto at=reinterpret_cast<std::uintptr_t>(p);if(!at||n>std::numeric_limits<std::uintptr_t>::max()-at)return false;const auto end=at+n;
    while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;const auto next=reinterpret_cast<std::uintptr_t>(m.BaseAddress)+m.RegionSize;if(next<=at)return false;at=next;}return true;}
double Num(const RValue& v){Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);if(v.m_Kind==VALUE_INT64)Need(v.m_i64>=-static_cast<std::int64_t>(ho::MaxExactId)&&v.m_i64<=static_cast<std::int64_t>(ho::MaxExactId));const auto n=v.ToDouble();Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(ho::MaxExactId));return n;}
std::uint64_t UInt(const RValue& v){const auto n=Num(v);Need(n>=0&&std::floor(n)==n);return static_cast<std::uint64_t>(n);}
bool Pred(const RValue& v){if(v.m_Kind==VALUE_BOOL){const auto n=v.ToDouble();Need(n==0||n==1);return n==1;}const auto n=UInt(v);Need(n<=1);return n==1;}
bool Struct(YYTKInterface* e,const RValue& v){return v.m_Kind==VALUE_OBJECT&&Pred(e->CallBuiltin("is_struct",{v}));}
RValue Get(YYTKInterface* e,const RValue& o,const char* key){Need(Struct(e,o));Need(Pred(e->CallBuiltin("variable_struct_exists",{o,RValue(key)})));return e->CallBuiltin("variable_struct_get",{o,RValue(key)});}
RValue GetTracked(YYTKInterface* e,const RValue& o,const char* key,Result& out,Stage stage){Trace(out,stage,detail::FieldOf(key));auto value=Get(e,o,key);Kind(out,value);return value;}
void Set(YYTKInterface* e,const RValue& o,const char* key,const RValue& value){e->CallBuiltin("variable_struct_set",{o,RValue(key),value});}
std::size_t Size(YYTKInterface* e,RValue& a,std::size_t max=64){std::size_t n=0;Need(a.m_Kind==VALUE_ARRAY&&AurieSuccess(e->GetArraySize(a,n))&&n<=max);return n;}
RValue Entry(YYTKInterface* e,RValue& a,std::size_t i){RValue* v=nullptr;Need(AurieSuccess(e->GetArrayEntry(a,i,v))&&Memory(v,sizeof(*v)));return *v;}
std::string Text(YYTKInterface* e,const RValue& v,std::size_t max=96){Need(v.m_Kind==VALUE_STRING);const auto n=UInt(e->CallBuiltin("string_byte_length",{v}));Need(n<=max);auto s=v.ToString();Need(s.size()==n&&s.find('\0')==s.npos);return s;}
RValue NewStruct(YYTKInterface* e){RValue out;const auto& runner=e->GetRunnerInterface();Need(runner.StructCreate!=nullptr,Code::MethodBindingUnavailable);runner.StructCreate(&out);Need(Struct(e,out),Code::MethodBindingUnavailable);return out;}
ho::Value Data(YYTKInterface* e,RValue v,Result& trace,unsigned depth=0){trace.diagnostic.stage=Stage::EffectData;Kind(trace,v);Need(depth<=4);ho::Value out;
    switch(v.m_Kind){case VALUE_REAL:out.data=Num(v);break;case VALUE_INT32:out.data=v.m_i32;break;case VALUE_INT64:Num(v);Need(v.m_i64>=-static_cast<std::int64_t>(ho::MaxExactId)&&v.m_i64<=static_cast<std::int64_t>(ho::MaxExactId));out.data=v.m_i64;break;
    case VALUE_ARRAY:{const auto n=Size(e,v,16);ho::Value::Array a;for(std::size_t i=0;i<n;++i)a.push_back(Data(e,Entry(e,v,i),trace,depth+1));out.data=std::move(a);break;}
    default:throw Failure{Code::UnsupportedDescriptor};}return out;
}
RValue NativeData(YYTKInterface* e,const ho::Value& v){return std::visit([&](const auto& x)->RValue{using T=std::decay_t<decltype(x)>;
    if constexpr(std::is_same_v<T,double>||std::is_same_v<T,std::int32_t>||std::is_same_v<T,std::int64_t>)return RValue(x);
    else if constexpr(std::is_same_v<T,ho::Value::Array>){Need(x.size()<=16);auto a=e->CallBuiltin("array_create",{RValue(static_cast<double>(x.size())),RValue(0.0)});Need(Size(e,a)==x.size());for(std::size_t i=0;i<x.size();++i){RValue* dst=nullptr;Need(AurieSuccess(e->GetArrayEntry(a,i,dst))&&dst);*dst=NativeData(e,x[i]);}return a;}
    else throw Failure{Code::UnsupportedDescriptor};},v.data);}
void PackNumber(std::string& b,std::uint64_t v){for(unsigned i=0;i<8;++i)b+=static_cast<char>((v>>(8*i))&255);}
void PackData(std::string& b,const ho::Value& v){Need(b.size()<8192);std::visit([&](const auto& x){using T=std::decay_t<decltype(x)>;
    if constexpr(std::is_same_v<T,double>){b+='d';PackNumber(b,std::bit_cast<std::uint64_t>(x));}
    else if constexpr(std::is_same_v<T,std::int32_t>){b+='i';PackNumber(b,static_cast<std::uint64_t>(static_cast<std::int64_t>(x)));}
    else if constexpr(std::is_same_v<T,std::int64_t>){b+='l';PackNumber(b,static_cast<std::uint64_t>(x));}
    else if constexpr(std::is_same_v<T,ho::Value::Array>){b+='a';PackNumber(b,x.size());for(const auto& n:x)PackData(b,n);}
    else throw Failure{Code::UnsupportedDescriptor};},v.data);}
Digest Hash(std::string_view b){Need(b.size()<=16384);Digest out{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(b.data())),static_cast<ULONG>(b.size()),out.data(),static_cast<ULONG>(out.size()))>=0,Code::NativePinRejected);return out;}
struct Pin {unsigned rva,size;const char* hash;};
Pin Evaluator(bool steam){return steam?Pin{0x847650,0x1911,"733bb8c0ddd38686aca4fd9a9191c9c40f97e438d2cfae74655da6d5e1dd952c"}:Pin{0x83a070,0x1911,"2f905425d9f136cf5e987b0cd3e955f719dea34ddd564f399faacac68f0c2566"};}
Pin Apply(bool steam){return steam?Pin{0x84d690,0xc3,"50c97955838a82ead1eeea30d67fd0f017df68e47badb184a644d207712d13c7"}:Pin{0x8400b0,0xc3,"797e8f581acd92ecd32efea456328bbffe2e61e255062ab96624d34436add625"};}
Pin Gambler(bool steam){return steam?Pin{0x84cac0,0xbe,"4221f3793fc731b6a3cb63ff22127183a6564110953382867d85cbaece955de2"}:Pin{0x83f4e0,0xbe,"9cf953c5010ad585c61972ade3daf49646c0d690053d9645d65d26cdbdb3234e"};}
void CheckScript(CScript* script,Pin pin){Need(Memory(script,sizeof(*script))&&Memory(script->m_Functions,sizeof(YYGMLFuncs)),Code::NativePinRejected);auto* p=reinterpret_cast<unsigned char*>(script->m_Functions->m_ScriptFunction);auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));MEMORY_BASIC_INFORMATION m{};
    Need(base&&p==base+pin.rva&&Memory(p,pin.size)&&VirtualQuery(p,&m,sizeof(m))&&m.Type==MEM_IMAGE&&m.AllocationBase==base
        &&((m.Protect&255)==PAGE_EXECUTE_READ||(m.Protect&255)==PAGE_EXECUTE_READWRITE||(m.Protect&255)==PAGE_EXECUTE_WRITECOPY),Code::NativePinRejected);
    const auto digest=Hash({reinterpret_cast<char*>(p),pin.size});constexpr char h[]="0123456789abcdef";for(std::size_t i=0;i<digest.size();++i)Need(pin.hash[i*2]==h[digest[i]>>4]&&pin.hash[i*2+1]==h[digest[i]&15],Code::NativePinRejected);
}
int MethodIndex(YYTKInterface* e,const RValue& method,Pin pin,Result& trace){
    trace.diagnostic.stage=Stage::BindIsMethod;auto isMethod=e->CallBuiltin("is_method",{method});Kind(trace,isMethod);Need(Pred(isMethod),Code::MethodBindingUnavailable);
    trace.diagnostic.stage=Stage::BindIndex;auto index=e->CallBuiltin("method_get_index",{method});Kind(trace,index);std::uint64_t raw=0;std::memcpy(&raw,&index,sizeof(raw));
    const auto id=detail::BoundScriptIndex(static_cast<unsigned>(index.m_Kind),raw);Need(id.has_value(),Code::MethodBindingUnavailable);
    CScript* script=nullptr;Need(AurieSuccess(e->GetScriptData(*id-100000,script)),Code::MethodBindingUnavailable);CheckScript(script,pin);return *id;
}
RValue Bind(YYTKInterface* e,const RValue& receiver,int index,Pin pin,Result& trace){trace.diagnostic.stage=Stage::BindCreate;auto method=e->CallBuiltin("method",{receiver,RValue(index)});Kind(trace,method);Need(MethodIndex(e,method,pin,trace)==index,Code::MethodBindingUnavailable);
    trace.diagnostic.stage=Stage::BindSelf;auto actual=e->CallBuiltin("method_get_self",{method});Kind(trace,actual);Need(Struct(e,actual)&&actual.m_Pointer==receiver.m_Pointer,Code::MethodBindingUnavailable);return method;
}
struct NativeDescriptor {Descriptor data;RValue effects;std::optional<int> applyIndex;};
std::vector<NativeDescriptor> Read(YYTKInterface* e,bool steam,const std::vector<std::string>& ids,Result& trace){
    Trace(trace,Stage::RegistryPresence);
    Need(Pred(e->CallBuiltin("variable_global_exists",{RValue("trait_definitions")})),Code::RegistryUnavailable);
    auto definitions=e->CallBuiltin("variable_global_get",{RValue("trait_definitions")});Trace(trace,Stage::RegistryArray);Kind(trace,definitions);Need(Size(e,definitions,32)==19,Code::RegistryUnavailable);
    std::set<std::string> seen;std::vector<NativeDescriptor> out;
    for(std::size_t i=0;i<19;++i){Trace(trace,Stage::Definition);auto definition=Entry(e,definitions,i);Kind(trace,definition);const auto id=Text(e,GetTracked(e,definition,"id",trace,Stage::DefinitionId));Need(Known(id)&&seen.insert(id).second,Code::RegistryUnavailable);
        if(std::find(ids.begin(),ids.end(),id)==ids.end())continue;
        Need(!Pred(GetTracked(e,definition,"hidden",trace,Stage::Hidden)),Code::InvalidInput);
        auto incompatible=GetTracked(e,definition,"incompatible_with",trace,Stage::Compatibility);const auto incompatibleCount=Size(e,incompatible,18);std::set<std::string> incompatibleSeen;
        for(std::size_t j=0;j<incompatibleCount;++j){auto otherValue=Entry(e,incompatible,j);Kind(trace,otherValue);const auto other=Text(e,otherValue);Need(Known(other)&&other!=id&&incompatibleSeen.insert(other).second);
            Need(std::find(ids.begin(),ids.end(),other)==ids.end(),Code::InvalidInput);}
        auto effects=GetTracked(e,definition,"effects",trace,Stage::Effects);Need(Struct(e,effects));NativeDescriptor item{{id,{},false,false},effects,{}};
        Trace(trace,Stage::EffectNames);auto names=e->CallBuiltin("variable_struct_get_names",{effects});Kind(trace,names);const auto count=Size(e,names,16);
        for(std::size_t j=0;j<count;++j){Trace(trace,Stage::EffectName);auto nameValue=Entry(e,names,j);Kind(trace,nameValue);const auto name=Text(e,nameValue);trace.diagnostic.field=detail::FieldOf(name);
            Need(name=="money_plus"||name=="money_debt"||name=="rep_changes"||name=="apply"||name=="bonus_lines"||name=="bonus_vars"||(id=="true_businessman"&&name=="money_amount"));
            if(name=="bonus_lines"||name=="bonus_vars"||name=="money_amount")continue; // presentation never authoritative
            auto value=GetTracked(e,effects,name.c_str(),trace,Stage::EffectValue);
            if(name=="apply"){Need(id=="true_businessman");item.applyIndex=MethodIndex(e,value,Apply(steam),trace);item.data.trueBusinessmanMetadataApply=true;continue;}
            if(Pred(e->CallBuiltin("is_method",{value}))){Need(id=="gambler"&&name=="money_plus");MethodIndex(e,value,Gambler(steam),trace);item.data.requiresGamblerInput=true;continue;}
            item.data.economicFields.emplace_back(name,Data(e,value,trace));
        }
        Trace(trace,Stage::DescriptorValidation);Need(ValidDescriptor(item.data));
        std::sort(item.data.economicFields.begin(),item.data.economicFields.end(),[](const auto& a,const auto& b){return a.first<b.first;});out.push_back(std::move(item));
    }
    Need(out.size()==ids.size());return out; // actual registry order for native accumulation
}
Digest Fingerprint(const Context& c,bool steam,const std::vector<NativeDescriptor>& descriptors,const std::optional<TrustedGamblerInput>& random){std::string bytes="STONKS-NATIVE-PERK-DRAFT-v1";bytes+=steam?'s':'g';bytes+=Evaluator(steam).hash;bytes+=Apply(steam).hash;bytes+=Gambler(steam).hash;
    for(const auto* key:{&c.world,&c.session,&c.player})bytes.append(reinterpret_cast<const char*>(key->data()),key->size());PackNumber(bytes,c.requestId);PackNumber(bytes,c.creationEpoch);bytes.append(reinterpret_cast<const char*>(c.selectionFingerprint.data()),c.selectionFingerprint.size());
    for(const auto& d:descriptors){bytes+=d.data.id;bytes+='\0';bytes+=static_cast<char>(d.data.requiresGamblerInput);bytes+=static_cast<char>(d.data.trueBusinessmanMetadataApply);for(const auto& [key,value]:d.data.economicFields){bytes+=key;bytes+='\0';PackData(bytes,value);}}
    if(random){bytes.append(reinterpret_cast<const char*>(random->receiptId.data()),random->receiptId.size());bytes.append(reinterpret_cast<const char*>(random->fingerprint.data()),random->fingerprint.size());PackNumber(bytes,static_cast<std::uint64_t>(random->moneyDelta));}return Hash(bytes);
}
double DataNumber(const ho::Value& v){return std::visit([](const auto& n)->double{using T=std::decay_t<decltype(n)>;if constexpr(std::is_same_v<T,double>||std::is_same_v<T,std::int32_t>||std::is_same_v<T,std::int64_t>){if constexpr(std::is_same_v<T,std::int64_t>)Need(n>=-static_cast<std::int64_t>(ho::MaxExactId)&&n<=static_cast<std::int64_t>(ho::MaxExactId));auto x=static_cast<double>(n);Need(std::isfinite(x)&&std::abs(x)<=static_cast<double>(ho::MaxExactId));return x;}else throw Failure{Code::SelectionMismatch};},v.data);}
const ho::Value& ValueField(const ho::Value::Object& o,std::string_view key){const ho::Value* value=nullptr;for(const auto& [k,v]:o)if(k==key){Need(!value,Code::SelectionMismatch);value=&v;}Need(value,Code::SelectionMismatch);return *value;}
}
Field detail::FieldOf(std::string_view key)noexcept{
    if(key=="id")return Field::Id;if(key=="hidden")return Field::Hidden;if(key=="incompatible_with")return Field::IncompatibleWith;
    if(key=="effects")return Field::Effects;if(key=="money_plus")return Field::MoneyPlus;if(key=="money_debt")return Field::MoneyDebt;
    if(key=="rep_changes")return Field::RepChanges;if(key=="apply")return Field::Apply;if(key=="bonus_lines")return Field::BonusLines;
    if(key=="bonus_vars")return Field::BonusVars;if(key=="money_amount")return Field::MoneyAmount;return Field::Unknown;
}
std::optional<int> detail::BoundScriptIndex(unsigned kind,std::uint64_t raw)noexcept{
    if(kind!=static_cast<unsigned>(VALUE_REF)||(raw&0xffffffff00000000ULL)!=0x0100000500000000ULL)return {};
    const auto id=raw&0xffffffffULL;if(id<100000||id>INT_MAX)return {};return static_cast<int>(id);
}
bool ValidContext(const Context& c)noexcept{return Nonzero(c.world)&&Nonzero(c.session)&&Nonzero(c.player)&&Nonzero(c.selectionFingerprint)&&c.requestId&&c.requestId<=ho::MaxExactId&&c.creationEpoch&&c.creationEpoch<=ho::MaxExactId;}
bool ValidDescriptor(const Descriptor& d)noexcept{try{
    if(!Known(d.id)||d.economicFields.size()>3||d.requiresGamblerInput!=(d.id=="gambler")||d.trueBusinessmanMetadataApply!=(d.id=="true_businessman"))return false;
    std::set<std::string> names;for(const auto& [key,value]:d.economicFields){if(!names.insert(key).second)return false;
        if(key=="money_plus"){if(d.requiresGamblerInput)return false;DataNumber(value);}
        else if(key=="money_debt"){if(DataNumber(value)<0)return false;}
        else if(key=="rep_changes"){const auto* a=std::get_if<ho::Value::Array>(&value.data);if(!a||a->size()>7)return false;for(const auto& n:*a)DataNumber(n);}
        else return false;
    }return true;
}catch(...){return false;}}
bool ValidRequest(const Context& c,const std::vector<std::string>& ids,const std::optional<TrustedGamblerInput>& random)noexcept{try{
    if(!ValidContext(c)||!Ids(ids))return false;const bool gambler=std::find(ids.begin(),ids.end(),"gambler")!=ids.end();
    if(!gambler)return !random;
    return random&&random->context==c&&Nonzero(random->receiptId)&&Nonzero(random->fingerprint)&&random->moneyDelta>=-150000&&random->moneyDelta<=300000;
}catch(...){return false;}}
NativePerkDraft::NativePerkDraft(YYTKInterface* e,bool steam,HostWitness w):engine_(e),steam_(steam),witness_(std::move(w)){}
bool NativePerkDraft::BindEngineThread(DWORD thread)noexcept{if(!engine_||!thread||GetCurrentThreadId()!=thread||running_||(thread_&&thread_!=thread))return false;thread_=thread;return true;}
Result NativePerkDraft::ReadDescriptors(const Context& c,const std::vector<std::string>& ids){Result out;
    if(!ValidContext(c)||!Ids(ids))return out;if(!thread_||GetCurrentThreadId()!=thread_){out.code=Code::WrongThread;return out;}if(running_){out.code=Code::Reentrant;return out;}
    running_=true;struct Leave{bool& b;~Leave(){b=false;}}leave{running_};
    try{for(auto& d:Read(engine_,steam_,ids,out))out.descriptors.push_back(std::move(d.data));out.code=Code::DescriptorsRead;Trace(out,Stage::Complete);}
    catch(const Failure& f){out.code=f.code;}catch(...){out.code=Code::RegistryUnavailable;}return out;
}
Result NativePerkDraft::Evaluate(const Context& c,const std::vector<std::string>& ids,const std::optional<TrustedGamblerInput>& random){Result out;
    if(!ValidRequest(c,ids,random)){out.code=std::find(ids.begin(),ids.end(),"gambler")!=ids.end()&&!random?Code::MissingGamblerInput:Code::InvalidInput;return out;}
    if(!thread_||GetCurrentThreadId()!=thread_){out.code=Code::WrongThread;return out;}if(running_){out.code=Code::Reentrant;return out;}running_=true;struct Leave{bool& b;~Leave(){b=false;}}leave{running_};
    bool observed=false;std::optional<Digest> before;
    try{if(witness_){Trace(out,Stage::HostWitnessBefore);before=witness_();Need(before.has_value(),Code::HostChanged);}auto descriptors=Read(engine_,steam_,ids,out);
        Trace(out,Stage::ScriptLookup);
        int scriptId=0;void* raw=nullptr;Need(AurieSuccess(engine_->GetNamedRoutineIndex("gml_Script_trait_apply_effects",&scriptId))&&scriptId>=100000
            &&AurieSuccess(engine_->GetNamedRoutinePointer("gml_Script_trait_apply_effects",&raw)),Code::NativePinRejected);CheckScript(static_cast<CScript*>(raw),Evaluator(steam_));
        CScript* indexed=nullptr;Need(AurieSuccess(engine_->GetScriptData(scriptId-100000,indexed))&&indexed==raw,Code::MethodBindingUnavailable);
        Trace(out,Stage::DraftCreate);auto draft=NewStruct(engine_);Set(engine_,draft,"money_plus",RValue(0.0));Set(engine_,draft,"money_debt",RValue(0.0));Set(engine_,draft,"t_bonus",RValue(""));
        auto reps=engine_->CallBuiltin("array_create",{RValue(7),RValue(0.0)});Need(Size(engine_,reps)==7);Set(engine_,draft,"t_bonus_rep",reps);
        Trace(out,Stage::DraftBinding);auto method=Bind(engine_,draft,scriptId,Evaluator(steam_),out);Draft output;output.context=c;output.edition=steam_?ho::Edition::Steam:ho::Edition::Gog;output.definitionFingerprint=Fingerprint(c,steam_,descriptors,random);
        for(const auto& descriptor:descriptors){Trace(out,Stage::Clone);auto clone=NewStruct(engine_);for(const auto& [key,value]:descriptor.data.economicFields){out.diagnostic.field=detail::FieldOf(key);Set(engine_,clone,key.c_str(),NativeData(engine_,value));}
            if(descriptor.data.requiresGamblerInput){Need(random.has_value(),Code::MissingGamblerInput);Set(engine_,clone,"money_plus",RValue(random->moneyDelta));output.gamblerInputSubstituted=true;output.hostRandomReceipt=random->receiptId;output.hostRandomFingerprint=random->fingerprint;}
            if(descriptor.applyIndex){out.diagnostic.field=Field::Apply;auto apply=Bind(engine_,clone,*descriptor.applyIndex,Apply(steam_),out);Set(engine_,clone,"apply",apply);}
            auto definition=NewStruct(engine_);Set(engine_,definition,"effects",clone);
            auto args=engine_->CallBuiltin("array_create",{RValue(1),RValue(0.0)});RValue* entry=nullptr;Need(AurieSuccess(engine_->GetArrayEntry(args,0,entry))&&entry);*entry=definition;
            Trace(out,Stage::NativeCall);observed=true;auto result=detail::InvokeDraft(out,[&]{return engine_->CallBuiltin("method_call",{method,args});});Kind(out,result);Need(result.m_Kind==VALUE_UNDEFINED,Code::NativeEvaluationFailed);
            if(descriptor.applyIndex){Need(Num(Get(engine_,clone,"money_amount"))==100000,Code::NativeEvaluationFailed);output.trueBusinessmanMetadataApplied=true;}
            output.selectedPerks.push_back(descriptor.data.id);out.descriptors.push_back(descriptor.data);
        }
        output.moneyPlus=Num(GetTracked(engine_,draft,"money_plus",out,Stage::ReadResult));output.moneyDebt=Num(GetTracked(engine_,draft,"money_debt",out,Stage::ReadResult));Need(output.moneyDebt>=0,Code::NativeEvaluationFailed);
        auto changes=Get(engine_,draft,"t_bonus_rep");Need(Size(engine_,changes)==7,Code::NativeEvaluationFailed);for(unsigned i=0;i<7;++i)output.reputationChanges[i]=Num(Entry(engine_,changes,i));
        std::sort(output.selectedPerks.begin(),output.selectedPerks.end());
        if(witness_){Trace(out,Stage::HostWitnessAfter);const auto after=witness_();Need(after&&after==before,Code::HostChanged);}out.draft=std::move(output);out.code=Code::DraftEvaluated;Trace(out,Stage::Complete);return out;
    }catch(const Failure& f){out.code=f.code;}catch(...){out.code=Code::NativeEvaluationFailed;}
    if(observed&&witness_){try{const auto after=witness_();if(!after||after!=before)out.code=Code::HostChanged;}catch(...){out.code=Code::HostChanged;}}out.draft.reset();return out;
}
Code CompareCapturedSelection(const Draft& d,const ho::Record& r)noexcept{try{
    Need(ValidContext(d.context)&&Ids(d.selectedPerks)&&std::is_sorted(d.selectedPerks.begin(),d.selectedPerks.end())&&Nonzero(d.definitionFingerprint)
        &&Nonzero(r.receiptId)&&Nonzero(r.fingerprint)&&d.nativeActorInitializationPending&&!d.wholeActorReady,Code::SelectionMismatch);
    const auto& p=r.opening.provenance;Need(d.context.world==p.world&&d.context.session==p.session&&d.context.player==p.host&&d.context.requestId==p.requestId
        &&d.context.creationEpoch==p.creationEpoch&&d.context.selectionFingerprint==p.selectionFingerprint&&d.edition==p.edition,Code::SelectionMismatch);
    const auto& selected=std::get<ho::Value::Object>(ValueField(r.opening.fields,"selectionBeforeGostart").data);
    Need(DataNumber(ValueField(selected,"money_plus"))==d.moneyPlus&&DataNumber(ValueField(selected,"money_debt"))==d.moneyDebt,Code::SelectionMismatch);
    const auto& reps=std::get<ho::Value::Array>(ValueField(selected,"t_bonus_rep").data);Need(reps.size()==7,Code::SelectionMismatch);for(unsigned i=0;i<7;++i)Need(DataNumber(reps[i])==d.reputationChanges[i],Code::SelectionMismatch);
    const auto& traits=std::get<ho::Value::Object>(ValueField(selected,"traits").data);std::vector<std::string> ids;
    for(const auto& [id,value]:traits){const auto n=std::holds_alternative<bool>(value.data)?(std::get<bool>(value.data)?1.0:0.0):DataNumber(value);Need(n==0||n==1,Code::SelectionMismatch);if(n==1){Need(Known(id),Code::SelectionMismatch);ids.push_back(id);}}
    std::sort(ids.begin(),ids.end());Need(ids==d.selectedPerks,Code::SelectionMismatch);return Code::SelectionMatched;
}catch(...){return Code::SelectionMismatch;}}
const char* Name(Code c)noexcept{switch(c){
#define C(n) case Code::n:return #n
    C(DescriptorsRead);C(DraftEvaluated);C(SelectionMatched);C(InvalidInput);C(WrongThread);C(Reentrant);C(RegistryUnavailable);C(UnsupportedDescriptor);C(MissingGamblerInput);C(NativePinRejected);C(MethodBindingUnavailable);C(NativeEvaluationFailed);C(HostChanged);C(SelectionMismatch);
#undef C
}return "InvalidInput";}
const char* Name(Stage s)noexcept{switch(s){
#define C(n) case Stage::n:return #n
    C(None);C(HostWitnessBefore);C(RegistryPresence);C(RegistryArray);C(Definition);C(DefinitionId);C(Hidden);C(Compatibility);C(Effects);C(EffectNames);C(EffectName);C(EffectValue);C(EffectData);C(DescriptorValidation);C(ScriptLookup);C(DraftCreate);C(DraftBinding);C(Clone);C(NativeCall);C(ReadResult);C(HostWitnessAfter);C(Complete);C(BindCreate);C(BindIsMethod);C(BindIndex);C(BindSelf);
#undef C
}return "None";}
const char* Name(Field f)noexcept{switch(f){
#define C(n) case Field::n:return #n
    C(None);C(Id);C(Hidden);C(IncompatibleWith);C(Effects);C(MoneyPlus);C(MoneyDebt);C(RepChanges);C(Apply);C(BonusLines);C(BonusVars);C(MoneyAmount);C(Unknown);
#undef C
}return "Unknown";}
}
