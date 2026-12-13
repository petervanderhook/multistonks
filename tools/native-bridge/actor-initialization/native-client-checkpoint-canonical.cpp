#include "native-client-checkpoint-canonical.hpp"
#include "client-checkpoint-store.hpp"
#include <algorithm>
#include <bit>
#include <bcrypt.h>
#include <cmath>
#include <cstring>
#include <limits>

namespace stonks::clientcheckpointcanonical {
namespace detail {bool ScriptMetadataMatches(const YYTK::CScript*,std::string_view)noexcept;}
namespace {
using namespace YYTK;using namespace Aurie;
struct Failure{Code code;};void Need(bool b,Code c=Code::NativeShape){if(!b)throw Failure{c};}
constexpr std::size_t SerializedFields=19,MaxText=65536;
const char* FieldName(unsigned i){return i<8?cc::ScalarNames[i]:cc::ArrayNames[i-8];}
bool Valid(const cc::Number& v){const auto n=std::bit_cast<double>(v.bits);return (v.kind==0||v.kind==7||v.kind==10)&&std::isfinite(n)&&std::abs(n)<=static_cast<double>(hostopening::MaxExactId)&&(v.kind==0||std::floor(n)==n)&&(v.kind!=7||(n>=INT32_MIN&&n<=INT32_MAX));}
void U(std::string& s,std::uint64_t n){for(unsigned i=0;i<8;++i)s+=static_cast<char>(n>>(8*i));}
cc::Digest Hash(std::string_view s){cc::Digest hash{};Need(s.size()<=MaxText&&BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(s.data())),static_cast<ULONG>(s.size()),hash.data(),static_cast<ULONG>(hash.size()))>=0,Code::Unavailable);return hash;}
bool Memory(const void* ptr,std::size_t size){auto p=reinterpret_cast<std::uintptr_t>(ptr);if(!p||size>std::numeric_limits<std::uintptr_t>::max()-p)return false;const auto end=p+size;
 while(p<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(p),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;const auto prot=m.Protect&255;
  if(prot!=PAGE_READONLY&&prot!=PAGE_READWRITE&&prot!=PAGE_WRITECOPY&&prot!=PAGE_EXECUTE_READ&&prot!=PAGE_EXECUTE_READWRITE&&prot!=PAGE_EXECUTE_WRITECOPY)return false;
  const auto start=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(m.RegionSize>std::numeric_limits<std::uintptr_t>::max()-start)return false;const auto next=start+m.RegionSize;if(next<=p)return false;p=next;}return true;}
double Numeric(const RValue& v){Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);if(v.m_Kind==VALUE_INT64)Need(v.m_i64>=-static_cast<std::int64_t>(hostopening::MaxExactId)&&v.m_i64<=static_cast<std::int64_t>(hostopening::MaxExactId));const auto n=v.ToDouble();Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(hostopening::MaxExactId));return n;}
cc::Number Detached(const RValue& v){return {static_cast<std::uint64_t>(v.m_Kind),std::bit_cast<std::uint64_t>(Numeric(v))};}
RValue Owned(const cc::Number& v){Need(Valid(v),Code::InvalidInput);const auto n=std::bit_cast<double>(v.bits);RValue out(0.0);if(v.kind==0)out.m_Real=n;else if(v.kind==7){out.m_Kind=VALUE_INT32;out.m_i32=static_cast<std::int32_t>(n);}else{out.m_Kind=VALUE_INT64;out.m_i64=static_cast<std::int64_t>(n);}return out;}
void Text(YYTKInterface& e,const RValue& v){Need(v.m_Kind==VALUE_STRING);const auto len=Numeric(e.CallBuiltin("string_byte_length",{v}));Need(len>0&&len<=MaxText&&std::floor(len)==len);const auto n=static_cast<std::size_t>(len);const auto* p=v.ToCString();Need(Memory(p,n+1)&&p[n]==0&&!std::memchr(p,0,n));}
void CodePin(const void* pointer,std::uint64_t rva,std::size_t size,const char* digest){const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));const auto* code=static_cast<const unsigned char*>(pointer);Need(base&&code==base+rva&&Memory(code,size?size:1),Code::NativePinRejected);MEMORY_BASIC_INFORMATION m{};Need(VirtualQuery(code,&m,sizeof(m))&&m.Type==MEM_IMAGE&&m.AllocationBase==base,Code::NativePinRejected);
 if(digest){const auto actual=Hash({reinterpret_cast<const char*>(code),size});constexpr char hex[]="0123456789abcdef";for(std::size_t i=0;i<actual.size();++i)Need(digest[i*2]==hex[actual[i]>>4]&&digest[i*2+1]==hex[actual[i]&15],Code::NativePinRejected);}}
void ScriptPin(YYTKInterface& e,const char* name,std::uint64_t rva,std::size_t size,const char* hash){void* ptr=nullptr;Need(AurieSuccess(e.GetNamedRoutinePointer(name,&ptr))&&detail::ScriptMetadataMatches(static_cast<const CScript*>(ptr),name),Code::NativePinRejected);const auto* script=static_cast<const CScript*>(ptr);CodePin(reinterpret_cast<const void*>(script->m_Functions->m_ScriptFunction),rva,size,hash);}
void BuiltinPin(YYTKInterface& e,const char* name,std::uint64_t rva,std::size_t size=0,const char* hash=nullptr){void* p=nullptr;Need(AurieSuccess(e.GetNamedRoutinePointer(name,&p)),Code::NativePinRejected);CodePin(p,rva,size,hash);}
void Pins(YYTKInterface& e,bool steam){const auto d=steam?0x2650u:0u;
 ScriptPin(e,"gml_Script_file_ini_std_Std_stringify",steam?0x77ad10:0x77b630,0x1a19,steam?"7bc06c19a66677c5a535d07d254894bbc1f685e017164ea6fdab829543fb9926":"d1bb1ae41dabea6b85bd3ac955a90e3c591a80ffa643f14081f1e0419be0a425");
 ScriptPin(e,"gml_Script_file_ini_std_Std_parseFloat",steam?0x77c730:0x77d050,0x13a4,steam?"11452720a80a3cf52692e0b5c76b381b4ee325046186a7b4c1d2d05865785507":"65604eacccf385bde8bebd779d50ce63e298d604ec0b1d77c7d024d28d2f6895");
 BuiltinPin(e,"real",0x23b0fe0-d,0x3b,"2277179a22b0a6813bcb6b66855abc612101681530dab82f4f4bb7ed5236792c");
 BuiltinPin(e,"is_real",0x23af910-d,0x21,"aa8217704555566b1ed6df5a7b56c422ff256741819035f674f1fbb7ce1ecfbe");
 BuiltinPin(e,"string_format",0x23b2780-d,0x109,steam?"4f6cdd5ce048b8e57a5f21e95ef70d5e901c79ca25ef744d24835eff389d5158":"19641924d627813ed76c9334d330c4da91d0e9f8a2cd0d6c0e2b531b786d89a7");
 BuiltinPin(e,"json_parse",0x23f4890-d,0x2b4,steam?"d2cf0007dd446d7413be1b0ebb2f8c2b3a9ce96c8c661934ef48d9629fe69bed":"992246b3fcbac38cca44d5bdad50f62538e3f30cf453bb22dddfed737361a857");
 // Full wrapper (including its final tail jump), not a truncated prefix.
 BuiltinPin(e,"json_stringify",0x23f4b50-d,0xc3,steam?"64a3cf2a2604af2268422398449b5dd29affcc082a7eb7f267b1cc8d5c36d2c6":"c9573a2c1380e52009e69dc9d5b4184cddcb1c5bed3bc9aea09f6b7553ec5a83");
 BuiltinPin(e,"string",0x23b11e0-d);BuiltinPin(e,"string_byte_length",0x23b1270-d);BuiltinPin(e,"array_create",0x23a9b10-d);
}
cc::Number Ini(YYTKInterface& e,CInstance* global,const cc::Number& number){const auto owned=Owned(number);RValue text;Need(AurieSuccess(e.CallGameScriptEx(text,"gml_Script_file_ini_std_Std_stringify",global,global,{owned})),Code::NativeConversionFailed);Text(e,text);
 RValue parsed;Need(AurieSuccess(e.CallGameScriptEx(parsed,"gml_Script_file_ini_std_Std_parseFloat",global,global,{text})),Code::NativeConversionFailed);Need(parsed.m_Kind==VALUE_REAL,Code::NativeConversionFailed);return Detached(parsed);}
std::vector<cc::Number> Json(YYTKInterface& e,const std::vector<cc::Number>& values){auto owned=e.CallBuiltin("array_create",{RValue(static_cast<double>(values.size()))});std::size_t size=0;Need(owned.m_Kind==VALUE_ARRAY&&AurieSuccess(e.GetArraySize(owned,size))&&size==values.size());
 for(std::size_t i=0;i<size;++i){RValue* cell=nullptr;Need(AurieSuccess(e.GetArrayEntry(owned,i,cell))&&Memory(cell,sizeof(*cell)));*cell=Owned(values[i]);}
 const auto text=e.CallBuiltin("json_stringify",{owned});Text(e,text);auto decoded=e.CallBuiltin("json_parse",{text});std::size_t count=0;Need(decoded.m_Kind==VALUE_ARRAY&&AurieSuccess(e.GetArraySize(decoded,count))&&count==size);std::vector<cc::Number> result;result.reserve(count);
 for(std::size_t i=0;i<count;++i){RValue* cell=nullptr;Need(AurieSuccess(e.GetArrayEntry(decoded,i,cell))&&Memory(cell,sizeof(*cell)));result.push_back(Detached(*cell));}return result;
}
}
namespace detail {
bool ScriptMetadataMatches(const CScript* script,std::string_view name)noexcept{
 if(name!="gml_Script_file_ini_std_Std_stringify"&&name!="gml_Script_file_ini_std_Std_parseFloat")return false;
 const auto exact=[&](const char* actual){return Memory(actual,name.size()+1)&&actual[name.size()]==0&&std::memcmp(actual,name.data(),name.size())==0;};
 return Memory(script,sizeof(*script))&&Memory(script->m_Functions,sizeof(YYGMLFuncs))&&exact(script->m_Name)&&exact(script->m_Functions->m_Name);
}
Route FieldRoute(unsigned i)noexcept{if(i>=19)return Route::TransientZeroOnly;return i<8||i==8||i==11||i==12||i==17||i==18?Route::IniReal:Route::JsonArray;}
std::optional<cc::Digest> SerializedFingerprint(const std::vector<cc::Field>& fields)noexcept{try{Need(fields.size()==SerializedFields,Code::InvalidInput);std::string b="NCSX1";
 for(unsigned i=0;i<fields.size();++i){const auto& f=fields[i];Need(f.name==FieldName(i)&&f.array==(i>=8)&&f.values.size()>0&&f.values.size()<=(f.array?256u:1u),Code::InvalidInput);if(f.array&&FieldRoute(i)==Route::IniReal)Need(f.values.size()==30,Code::UnsupportedArrayLength);U(b,i);U(b,static_cast<std::uint64_t>(FieldRoute(i)));U(b,f.values.size());for(const auto& n:f.values){Need(Valid(n),Code::InvalidInput);if(FieldRoute(i)==Route::IniReal)Need(n.kind==0,Code::NativeShape);U(b,n.kind);U(b,n.bits);}}return Hash(b);
 }catch(...){return {};}}
Result Project(const cc::PrivateReadback& input,const Conversions& convert)noexcept{Result out;out.sourcePrivateRawFingerprint=input.fingerprint;try{out.stage="preflight";const auto fingerprint=cc::Fingerprint(input.fields);Need(fingerprint&&*fingerprint==input.fingerprint&&convert.ini&&convert.json,Code::InvalidInput);
 // Entire fixed route/length/transient preflight precedes ANY native call.
 for(unsigned i=0;i<input.fields.size();++i){out.field=i;const auto& f=input.fields[i];if(i>=SerializedFields){Need(std::all_of(f.values.begin(),f.values.end(),[](const auto& n){return std::bit_cast<double>(n.bits)==0;}),Code::TransientNonzero);out.transientZeroOnly.push_back({f.name,f.values.size()});}else if(f.array&&FieldRoute(i)==Route::IniReal)Need(f.values.size()==30,Code::UnsupportedArrayLength);}
 for(unsigned i=0;i<SerializedFields;++i){out.field=i;const auto& f=input.fields[i];cc::Field next{f.name,f.array,{}};if(FieldRoute(i)==Route::IniReal){out.stage=f.array?"ini_array":"ini_scalar";for(const auto& n:f.values){const auto v=convert.ini(n);Need(v&&Valid(*v)&&v->kind==0,Code::NativeConversionFailed);next.values.push_back(*v);++out.iniCells;}}
  else{out.stage="json_array";const auto array=convert.json(f.values);Need(array&&array->size()==f.values.size()&&std::all_of(array->begin(),array->end(),Valid),Code::NativeConversionFailed);next.values=*array;++out.jsonArrays;}out.serializedExpected.push_back(std::move(next));}
 const auto hash=SerializedFingerprint(out.serializedExpected);Need(hash.has_value(),Code::NativeConversionFailed);out.serializedFingerprint=*hash;out.code=Code::PreparedSerializedSubset;out.stage="complete";
 }catch(const Failure& failure){out.code=failure.code;out.serializedExpected.clear();out.serializedFingerprint={};}catch(...){out.code=Code::Unavailable;out.serializedExpected.clear();out.serializedFingerprint={};}return out;
}
}
NativeClientCheckpointCanonical::NativeClientCheckpointCanonical(YYTKInterface* e,bool steam,Callbacks callbacks):engine_(e),steam_(steam),callbacks_(std::move(callbacks)){}
bool NativeClientCheckpointCanonical::BindEngineThread(DWORD thread)noexcept{if(!engine_||!callbacks_.nativeBuildApproved||!thread||thread!=GetCurrentThreadId()||running_||(thread_&&thread_!=thread))return false;thread_=thread;return true;}
Result NativeClientCheckpointCanonical::PrepareExpected(const cc::Observation& source)noexcept{Result out;out.sourcePrivateRawFingerprint=source.privateReadback.fingerprint;
 if(!engine_||!thread_||thread_!=GetCurrentThreadId()){out.code=Code::WrongThread;return out;}if(running_){out.code=Code::Reentrant;return out;}running_=true;struct Done{bool& b;~Done(){b=false;}}done{running_};
 try{out.stage="historical_observation";Need(source.context.edition==(steam_?hostopening::Edition::Steam:hostopening::Edition::Gog)&&clientcheckpointstore::ValidateObservation(source),Code::InvalidInput);out.sourceContext=source.context;out.stage="build_gate";Need(callbacks_.nativeBuildApproved&&callbacks_.nativeBuildApproved(),Code::NativeBuildRejected);out.stage="native_pins";Pins(*engine_,steam_);
  CInstance* global=nullptr;Need(AurieSuccess(engine_->GetGlobalInstance(&global))&&Memory(global,sizeof(void*)));detail::Conversions conversions;
  conversions.ini=[&](const cc::Number& n)->std::optional<cc::Number>{return Ini(*engine_,global,n);};conversions.json=[&](const auto& values)->std::optional<std::vector<cc::Number>>{return Json(*engine_,values);};
  out=detail::Project(source.privateReadback,conversions);out.sourceContext=source.context;Need(callbacks_.nativeBuildApproved(),Code::NativeBuildRejected);
 }catch(const Failure& failure){out.code=failure.code;out.serializedExpected.clear();out.serializedFingerprint={};}catch(...){out.code=Code::Unavailable;out.serializedExpected.clear();out.serializedFingerprint={};}return out;
}
const char* Name(Code c)noexcept{switch(c){
#define C(n) case Code::n:return #n
 C(PreparedSerializedSubset);C(InvalidInput);C(UnsupportedArrayLength);C(TransientNonzero);C(WrongThread);C(Reentrant);C(NativeBuildRejected);C(NativePinRejected);C(NativeShape);C(NativeConversionFailed);C(Unavailable);
#undef C
 }return "Unavailable";}
}

