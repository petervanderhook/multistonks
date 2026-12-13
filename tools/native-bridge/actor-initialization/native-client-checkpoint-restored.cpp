#include "native-client-checkpoint-restored.hpp"
#include "client-checkpoint-store.hpp"
#include <algorithm>
#include <bit>
#include <bcrypt.h>
#include <cmath>
#include <cstring>
#include <limits>

namespace stonks::clientcheckpointrestored {
namespace {
using namespace YYTK;using namespace Aurie;
struct Failure{Code code;};void Need(bool value,Code code=Code::InvalidInput){if(!value)throw Failure{code};}
constexpr unsigned Average=9,Bought=10,Expense=11;
double Value(const cc::Number& v){return std::bit_cast<double>(v.bits);}
bool Real(const cc::Number& v){return v.kind==0&&std::isfinite(Value(v))&&std::abs(Value(v))<=static_cast<double>(hostopening::MaxExactId);}
std::optional<cc::Number> RealDivide(const cc::Number& a,const cc::Number& b){if(!Real(a)||!Real(b))return {};volatile double lhs=Value(a),rhs=Value(b);const double quotient=lhs/rhs;return cc::Number{0,std::bit_cast<std::uint64_t>(std::isfinite(quotient)?quotient:0.0)};}
bool Canonical(const clientcheckpointcanonical::Result& c){const auto hash=clientcheckpointcanonical::detail::SerializedFingerprint(c.serializedExpected);return c.code==clientcheckpointcanonical::Code::PreparedSerializedSubset&&hash&&*hash==c.serializedFingerprint&&c.iniCells==158&&c.jsonArrays==6&&c.financialSubsetOnly&&!c.all21ExpectedAvailable&&!c.nativeSaveCorrespondence&&!c.crashRecoveryComplete&&!c.serverWalletValidated&&!c.wholeActorReady&&c.transientZeroOnly.size()==2;}
cc::Digest Hash(std::string_view bytes){cc::Digest out{};Need(bytes.size()<=65536&&BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),out.data(),static_cast<ULONG>(out.size()))>=0,Code::Unavailable);return out;}
bool Memory(const void* pointer,std::size_t size,bool code=false){auto p=reinterpret_cast<std::uintptr_t>(pointer);if(!p||size>UINTPTR_MAX-p)return false;const auto end=p+size;
 while(p<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(p),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;const auto access=m.Protect&255;const bool executable=access==PAGE_EXECUTE_READ||access==PAGE_EXECUTE_READWRITE||access==PAGE_EXECUTE_WRITECOPY;
  if(code?(!executable||m.Type!=MEM_IMAGE||m.AllocationBase!=GetModuleHandleW(nullptr)):(!executable&&access!=PAGE_READONLY&&access!=PAGE_READWRITE&&access!=PAGE_WRITECOPY))return false;
  const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>p||m.RegionSize>UINTPTR_MAX-base||base+m.RegionSize<=p)return false;p=std::min(end,base+m.RegionSize);}return true;}
void Pin(unsigned rva,unsigned size,const char* expected){const auto* code=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr))+rva;Need(Memory(code,size,true),Code::NativePinRejected);cc::Digest hash{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<PUCHAR>(code),size,hash.data(),32)>=0,Code::NativePinRejected);constexpr char hex[]="0123456789abcdef";for(unsigned i=0;i<32;++i)Need(expected[2*i]==hex[hash[i]>>4]&&expected[2*i+1]==hex[hash[i]&15],Code::NativePinRejected);}
void Script(YYTKInterface& e,const char* full,unsigned rva){void* raw=nullptr;Need(AurieSuccess(e.GetNamedRoutinePointer(full,&raw))&&Memory(raw,sizeof(CScript)),Code::NativePinRejected);const auto* script=static_cast<const CScript*>(raw);const auto n=std::strlen(full)+1;
 Need(Memory(script->m_Functions,sizeof(YYGMLFuncs))&&Memory(script->m_Name,n)&&!std::memcmp(script->m_Name,full,n)&&Memory(script->m_Functions->m_Name,n)&&!std::memcmp(script->m_Functions->m_Name,full,n)&&reinterpret_cast<const unsigned char*>(script->m_Functions->m_ScriptFunction)==reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr))+rva,Code::NativePinRejected);}
void Pins(YYTKInterface& e,bool steam){
 Pin(steam?0x9928f2:0x9850c2,0x16f,steam?"8a066b7d7a1e7251468715b628da617288be9e0ff0d96c3283cffd33097c4700":"fc30d9f575bbfde300d647adbc3e5715cd13d6fac96d4539ccf1520c9f71a97c");
 Pin(steam?0x3cd2d0:0x3cad60,1204,steam?"6054c7f7a853285908ff0409091bb770e4e68d01770c18f839254e879dc359bd":"f300e8aecf090a0fd33931a1e6c81a24285aab70e828ff8d7e33d4941bb12687");
 Pin(steam?0x24b100:0x248570,433,steam?"090109a0530b922e3eb8e4247b9712087c95ddd394fe3fcf02745519903ecb26":"286150b2e2cae9ce3e11cee71f13a65660c67acf118f25d479fc23b595aac68b");
 Pin(steam?0x24ba00:0x248e70,93,steam?"7fb1a32f109d16aa041b0043f5df4180715e4635cf7fac57f8c639a07a001c51":"f9fbd9f332e0a6c8215893e983587efd055d488f239c677be6b737d6915889ae");
 Pin(steam?0x99d200:0x98f8d0,2804,steam?"f9a15e9d87d6900369c0dc1297354b39aca284c08ee8a66fbded7f11e97ef3f9":"a948d7d364b41347ea8e8488260d04f5e673cf4f515185d8cf5654cc9cb59f5e");
 Script(e,"gml_Script_average_ac_price",steam?0x3cd2d0:0x3cad60);Script(e,"gml_Script_loadgame_array_accept",steam?0x99d200:0x98f8d0);
}
RValue Owned(const cc::Number& n){const auto v=Value(n);Need(std::isfinite(v)&&std::abs(v)<=static_cast<double>(hostopening::MaxExactId),Code::UnsupportedShape);RValue out(0.0);if(n.kind==0)out.m_Real=v;else if(n.kind==7){Need(std::floor(v)==v&&v>=INT32_MIN&&v<=INT32_MAX,Code::UnsupportedShape);out.m_Kind=VALUE_INT32;out.m_i32=static_cast<std::int32_t>(v);}else if(n.kind==10){Need(std::floor(v)==v,Code::UnsupportedShape);out.m_Kind=VALUE_INT64;out.m_i64=static_cast<std::int64_t>(v);}else Need(false,Code::UnsupportedShape);return out;}
}
namespace detail {
std::optional<cc::Digest> RestoredFingerprint(const std::vector<cc::Field>& fields)noexcept{try{const auto canonical=clientcheckpointcanonical::detail::SerializedFingerprint(fields);if(!canonical)return {};std::string bytes="NCRX1";bytes.append(reinterpret_cast<const char*>(canonical->data()),canonical->size());return Hash(bytes);}catch(...){return {};}}
Result Project(const clientcheckpointcanonical::Result& input,const Math& math)noexcept{Result out;out.serializedSource=input;try{out.stage="serialized_source";Need(Canonical(input)&&math.nativeZero&&math.nativeRealDivide);out.restoredExpected=input.serializedExpected;
 const auto& averages=input.serializedExpected[Average].values;Need(averages.size()==30,Code::UnsupportedShape);
 for(unsigned i=0;i<30;++i){out.slot=i;out.stage="native_zero_predicate";const auto zero=math.nativeZero(averages[i]);Need(zero.has_value(),Code::NativeMathFailed);++out.comparedSlots;
  // Do not approximate the runner's epsilon comparison for tiny nonzero cells.
  Need(*zero==(Value(averages[i])==0.0),Code::UnsupportedComparison);if(!*zero)continue;
  out.stage="owned_real_average";const auto& expenses=input.serializedExpected[Expense].values;const auto& bought=input.serializedExpected[Bought].values;
  Need(expenses.size()==30&&bought.size()==30&&Real(averages[i])&&Real(expenses[i])&&Real(bought[i]),Code::UnsupportedShape);
  const auto result=math.nativeRealDivide(expenses[i],bought[i]),expected=RealDivide(expenses[i],bought[i]);Need(result&&expected&&*result==*expected,Code::NativeMathFailed);
  Need(Real(*result),Code::UnsupportedShape);out.healed[i]=true;++out.healedSlots;if(*result!=averages[i])++out.changedSlots;out.restoredExpected[Average].values[i]=*result;
 }
 const auto hash=RestoredFingerprint(out.restoredExpected);Need(hash.has_value());out.restoredFingerprint=*hash;out.code=Code::PreparedRestoredSubset;out.stage="complete";
 }catch(const Failure& f){out.code=f.code;out.restoredExpected.clear();out.restoredFingerprint={};out.healed={};}catch(...){out.code=Code::Unavailable;out.restoredExpected.clear();out.restoredFingerprint={};out.healed={};}return out;}
bool Matches(const cc::Observation& source,const Result& value)noexcept{try{const auto& c=value.serializedSource;Need(clientcheckpointstore::ValidateObservation(source)&&Canonical(c)&&c.sourceContext==source.context&&c.sourcePrivateRawFingerprint==source.privateReadback.fingerprint);
 Need(value.code==Code::PreparedRestoredSubset&&value.financialSubsetOnly&&!value.nativeSaveCorrespondence&&!value.crashRecoveryComplete&&!value.serverWalletValidated&&!value.wholeActorReady);
 for(unsigned i=0;i<2;++i){const auto& f=source.privateReadback.fields[19+i];const auto& t=c.transientZeroOnly[i];Need(t.name==f.name&&t.storedLength==f.values.size()&&!t.serialized&&!t.expectedAvailable&&std::all_of(f.values.begin(),f.values.end(),[](const auto& n){return Value(n)==0;}));}
 Math math;math.nativeZero=[](const cc::Number& n){return std::optional<bool>{Value(n)==0};};math.nativeRealDivide=RealDivide;const auto check=Project(c,math);
 Need(check.code==Code::PreparedRestoredSubset&&check.restoredExpected==value.restoredExpected&&check.restoredFingerprint==value.restoredFingerprint&&check.healed==value.healed&&check.comparedSlots==value.comparedSlots&&check.healedSlots==value.healedSlots&&check.changedSlots==value.changedSlots);return true;
 }catch(...){return false;}}
}
NativeClientCheckpointRestored::NativeClientCheckpointRestored(YYTKInterface* engine,bool steam,Callbacks callbacks):engine_(engine),steam_(steam),callbacks_(std::move(callbacks)){}
bool NativeClientCheckpointRestored::BindEngineThread(DWORD thread)noexcept{if(!engine_||!callbacks_.nativeBuildApproved||!thread||thread!=GetCurrentThreadId()||running_||(thread_&&thread_!=thread))return false;thread_=thread;return true;}
Result NativeClientCheckpointRestored::PrepareExpected(const cc::Observation& source,const clientcheckpointcanonical::Result& canonical)noexcept{Result out;out.serializedSource=canonical;
 if(!engine_||!thread_||thread_!=GetCurrentThreadId()){out.code=Code::WrongThread;return out;}if(running_){out.code=Code::Reentrant;return out;}running_=true;struct Leave{bool& value;~Leave(){value=false;}}leave{running_};
 try{out.stage="immutable_source";Need(source.context.edition==(steam_?hostopening::Edition::Steam:hostopening::Edition::Gog)&&clientcheckpointstore::ValidateObservation(source)&&Canonical(canonical)&&canonical.sourceContext==source.context&&canonical.sourcePrivateRawFingerprint==source.privateReadback.fingerprint);
  out.stage="build_gate";Need(callbacks_.nativeBuildApproved(),Code::NativeBuildRejected);out.stage="native_load_recipe_pins";Pins(*engine_,steam_);const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
  using Zero=bool(*)(RValue*,std::int32_t);using Divide=RValue*(*)(RValue*,const RValue*);const auto zero=reinterpret_cast<Zero>(const_cast<unsigned char*>(base)+(steam_?0x24ba00:0x248e70));const auto divide=reinterpret_cast<Divide>(const_cast<unsigned char*>(base)+(steam_?0x24b100:0x248570));
  detail::Math math;math.nativeZero=[&](const cc::Number& n)->std::optional<bool>{auto value=Owned(n);return zero(&value,0);};
  math.nativeRealDivide=[&](const cc::Number& a,const cc::Number& b)->std::optional<cc::Number>{Need(Real(a)&&Real(b),Code::UnsupportedShape);auto lhs=Owned(a),rhs=Owned(b);Need(divide(&lhs,&rhs)==&lhs&&lhs.m_Kind==VALUE_REAL,Code::NativeMathFailed);const auto value=std::isfinite(lhs.m_Real)?lhs.m_Real:0.0;return cc::Number{0,std::bit_cast<std::uint64_t>(value)};};
  out=detail::Project(canonical,math);Need(callbacks_.nativeBuildApproved(),Code::NativeBuildRejected);if(out.code==Code::PreparedRestoredSubset)Need(detail::Matches(source,out));
 }catch(const Failure& f){out.code=f.code;out.restoredExpected.clear();out.restoredFingerprint={};}catch(...){out.code=Code::Unavailable;out.restoredExpected.clear();out.restoredFingerprint={};}return out;
}
const char* Name(Code code)noexcept{switch(code){
#define C(n) case Code::n:return #n
 C(PreparedRestoredSubset);C(InvalidInput);C(UnsupportedShape);C(UnsupportedComparison);C(WrongThread);C(Reentrant);C(NativeBuildRejected);C(NativePinRejected);C(NativeMathFailed);C(Unavailable);
#undef C
 }return "Unavailable";}
}
