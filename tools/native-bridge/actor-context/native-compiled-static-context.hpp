// Pure native compiled-static metadata preparation and source witnesses.
// Existing owner supplies actual title-thread aliases and managed roots only.
#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <Windows.h>
#include <bcrypt.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
namespace stonks::actorcontext::fieldcontext::compiledstatics {
using Object=YYTK::YYObjectBase;
struct PointerWitness {void* volatile* address=nullptr;void* source=nullptr;int* guard=nullptr;int guardBefore=0;std::string label;};
struct ByteWitness {unsigned char* address=nullptr;unsigned char source=0;bool actorOwned=false;std::string label;};
struct Bindings {
 YYTK::YYTKInterface* engine=nullptr;unsigned char* image=nullptr;bool steam=false;DWORD thread=0;
 void* volatile* primary=nullptr;void* volatile* exposed=nullptr;Object* realGlobal=nullptr;
 std::function<bool(const void*,std::size_t)> readable,writable;
 std::function<void(Object*)> anchor;
};
namespace detail {
struct CodeSpan {unsigned rva,length;const char* sha256;};
struct CacheSpec {unsigned cache,meta,name,guard,sharedRole;};
struct FlagSpec {unsigned rva;bool actorOwned;};
#include "native-compiled-static-catalog.inc"
}
class Prepared {
 struct Cache {const detail::CacheSpec* spec=nullptr;int scriptId=0;void* volatile* owner=nullptr;void* initial=nullptr;int initialGuard=0;};
 Bindings b_;std::vector<Cache> caches_;std::vector<PointerWitness> pointers_;std::vector<ByteWitness> flags_;
 bool attempted_=false,prepared_=false;unsigned initialized_=0,shared_=0;BCRYPT_ALG_HANDLE sourceSha_=nullptr;
 [[noreturn]] void Fail(const char* stage){throw std::runtime_error(stage);}
 void Need(bool value,const char* stage){if(!value)Fail(stage);}
 template<class T>T Read(const void* p){T value{};Need(p&&b_.readable(p,sizeof(T)),"compiled_static_readable");std::memcpy(&value,p,sizeof(T));return value;}
 void World(){Need(GetCurrentThreadId()==b_.thread&&b_.primary&&b_.exposed&&b_.realGlobal&&*b_.primary==b_.realGlobal&&*b_.exposed==b_.realGlobal,"compiled_static_real_world_thread");}
 static unsigned Nibble(char c){return c>='0'&&c<='9'?static_cast<unsigned>(c-'0'):static_cast<unsigned>(c-'a'+10);}
 void Span(const detail::CodeSpan& span){auto* p=b_.image+span.rva;std::array<unsigned char,32> digest{};
  Need(sourceSha_&&span.length&&std::strlen(span.sha256)==64&&b_.readable(p,span.length),"compiled_static_source_span_readable");
  Need(BCryptHash(sourceSha_,nullptr,0,p,span.length,digest.data(),static_cast<ULONG>(digest.size()))>=0,"compiled_static_source_span_hash");
  for(std::size_t i=0;i<digest.size();++i)Need(digest[i]==static_cast<unsigned char>((Nibble(span.sha256[2*i])<<4)|Nibble(span.sha256[2*i+1])),"compiled_static_source_span_exact");}
 std::string Name(const char* p){std::string result;Need(p,"compiled_static_name_present");
  for(unsigned i=0;i<512;++i){const auto c=Read<unsigned char>(p+i);if(!c)return result;Need(c>=32&&c<=126,"compiled_static_name_ascii");result+=static_cast<char>(c);}Fail("compiled_static_name_bounded");}
 static std::string Encoded(std::string name){std::string result;for(char c:name)if(c=='@')result+="_40_";else result+=c;return result;}
 void* volatile* Owner(int scriptId,const detail::CacheSpec& spec){
  Need(scriptId>=100000,"compiled_static_script_id_range");const auto index=scriptId-100000;
  const int count=Read<int>(b_.image+(b_.steam?0x35a7310u:0x3563290u));
  auto* table=Read<void**>(b_.image+(b_.steam?0x35a7330u:0x35632b0u));
  Need(count>0&&count<=65536&&table&&b_.readable(table,static_cast<std::size_t>(count)*8),"compiled_static_script_registry");
  auto* actual=index<count?Read<void*>(table+index):nullptr;YYTK::CScript* script=nullptr;const auto status=b_.engine->GetScriptData(index,script);
  Need(actual?(Aurie::AurieSuccess(status)&&script==actual):!script,"compiled_static_script_api_identity");
  if(actual){Need(b_.readable(script,sizeof(*script)),"compiled_static_script_metadata_readable");
   const auto expected=Name(reinterpret_cast<const char*>(b_.image+spec.name));
   Need(Encoded(Name(script->m_Name))==expected,"compiled_static_script_name_identity");
   Need(script->m_Functions&&b_.readable(script->m_Functions,sizeof(YYTK::YYGMLFuncs))
     &&Encoded(Name(script->m_Functions->m_Name))==expected,"compiled_static_function_name_identity");
   auto* slot=reinterpret_cast<void* volatile*>(reinterpret_cast<unsigned char*>(script)+0x18);
   Need(b_.writable(const_cast<void**>(slot),8),"compiled_static_script_owner_writable");return slot;
  }
  // Full native getter uses the first matching CCode only when CScript is absent.
  void* code=Read<void*>(b_.image+(b_.steam?0x3593550u:0x354f4d0u));std::set<void*> seen;
  for(;code;code=Read<void*>(static_cast<unsigned char*>(code)+8)){
   Need(seen.size()<65536&&seen.insert(code).second&&b_.readable(code,0xb8),"compiled_static_code_chain");
   if(Read<int>(static_cast<unsigned char*>(code)+0x88)==index){auto* slot=reinterpret_cast<void* volatile*>(static_cast<unsigned char*>(code)+0xb0);
    Need(b_.writable(const_cast<void**>(slot),8),"compiled_static_code_owner_writable");return slot;}
  }
  Fail("compiled_static_canonical_owner_missing");
 }
 void Genuine(void* object){Need(object&&b_.readable(object,0x80)&&Read<unsigned>(static_cast<unsigned char*>(object)+0x74)==0
    &&Read<void*>(object)==Read<void*>(b_.realGlobal),"compiled_static_genuine_struct");}
 void FlagsUnchanged(){for(const auto& flag:flags_)Need(Read<unsigned char>(flag.address)==flag.source,"compiled_static_prewarm_gml_flag_unchanged");}
public:
 explicit Prepared(Bindings bindings):b_(std::move(bindings)){}
 ~Prepared(){if(sourceSha_)BCryptCloseAlgorithmProvider(sourceSha_,0);}
 Prepared(const Prepared&)=delete;Prepared& operator=(const Prepared&)=delete;
 void Prewarm(){
  Need(!attempted_&&b_.engine&&b_.image&&b_.readable&&b_.writable&&b_.anchor,"compiled_static_trusted_bindings");attempted_=true;World();
  Need(BCryptOpenAlgorithmProvider(&sourceSha_,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0,"compiled_static_source_hash_provider");
  const auto checkSpans=[&](const auto& spans){for(const auto& span:spans)Span(span);};
  if(b_.steam)checkSpans(detail::SteamSpans);else checkSpans(detail::GogSpans);
  auto sourceSha=sourceSha_;sourceSha_=nullptr;
  Need(BCryptCloseAlgorithmProvider(sourceSha,0)>=0,"compiled_static_source_hash_provider_closed");
  const auto flags=[&](const auto& specs){for(const auto& spec:specs){auto* address=b_.image+spec.rva;Need(b_.writable(address,1),"compiled_static_flag_writable");
   const auto value=Read<unsigned char>(address);Need(value<=1,"compiled_static_flag_boolean");flags_.push_back({address,value,spec.actorOwned,"<compiled GML flag rva="+std::to_string(spec.rva)+">"});}};
  if(b_.steam)flags(detail::SteamFlags);else flags(detail::GogFlags);
  const auto cacheSpecs=[&](const auto& specs){for(const auto& spec:specs){
   auto* cell=reinterpret_cast<void* volatile*>(b_.image+spec.cache);Need(b_.writable(const_cast<void**>(cell),8),"compiled_static_cache_writable");
   Need(Read<void*>(b_.image+spec.meta-8)==b_.image+spec.name,"compiled_static_source_name_pointer");
   const auto id=Read<int>(b_.image+spec.meta);auto* owner=Owner(id,spec);void* current=*cell;int guard=0;
   if(spec.guard){auto* address=reinterpret_cast<int*>(b_.image+spec.guard);Need(b_.writable(address,4),"compiled_static_crt_guard_writable");guard=Read<int>(address);
    Need((guard==0&&!current)||(guard< -1&&current),"compiled_static_crt_cache_coherent");
   }else{const auto name=Name(reinterpret_cast<const char*>(b_.image+spec.name));
    Need((spec.sharedRole==1&&name=="gml_Script_Logger")||(spec.sharedRole==2&&name=="gml_Script_AsyncWrapper"),"compiled_static_unguarded_exact_role");}
   if(current){Genuine(current);Need(current==*owner,"compiled_static_existing_canonical_identity");}
   caches_.push_back({&spec,id,owner,current,guard});
  }};
  if(b_.steam)cacheSpecs(detail::SteamCaches);else cacheSpecs(detail::GogCaches);
  // All descriptor/code/metadata/guard validation precedes the first mutation.
  using Once=void(*)(int*);using GetStatic=Object*(*)(int);
  const auto header=reinterpret_cast<Once>(b_.image+(b_.steam?0x272f460u:0x26fed50u));
  const auto footer=reinterpret_cast<Once>(b_.image+(b_.steam?0x272f400u:0x26fecf0u));
  const auto abort=reinterpret_cast<Once>(b_.image+(b_.steam?0x272f3d0u:0x26fecc0u));
  const auto getter=reinterpret_cast<GetStatic>(b_.image+(b_.steam?0x23081f0u:0x22d7ae0u));
  for(auto& cache:caches_){World();const auto& spec=*cache.spec;auto* cell=reinterpret_cast<void* volatile*>(b_.image+spec.cache);
   auto* guard=spec.guard?reinterpret_cast<int*>(b_.image+spec.guard):nullptr;
   Need(*cell==cache.initial&&(!guard||Read<int>(guard)==cache.initialGuard)
      &&Read<int>(b_.image+spec.meta)==cache.scriptId,"compiled_static_prewarm_baseline");
   bool ownsInitialization=false,wrote=false;
   try{
    if(!cache.initial){
     if(guard){header(guard);ownsInitialization=Read<int>(guard)==-1;Need(ownsInitialization,"compiled_static_native_header_owned");}
     auto* object=getter(cache.scriptId);Genuine(object);Need(object==*cache.owner,"compiled_static_getter_canonical_identity");
     b_.anchor(object);World();InterlockedExchangePointer(cell,object);wrote=true;
     if(guard){footer(guard);ownsInitialization=false;Need(Read<int>(guard)< -1,"compiled_static_native_footer_initialized");++initialized_;}else ++shared_;
    }
   }catch(...){if(ownsInitialization){if(wrote)InterlockedExchangePointer(cell,cache.initial);abort(guard);}throw;}
   Need(*cell&&*cell==*cache.owner,"compiled_static_prepared_pointer_identity");
   pointers_.push_back({cell,*cell,guard,guard?Read<int>(guard):0,"<compiled static:"+Name(reinterpret_cast<const char*>(b_.image+spec.name))+">"});
  }
  World();FlagsUnchanged();prepared_=true;
 }
 const std::vector<PointerWitness>& SourcePointers()const{if(!prepared_)throw std::runtime_error("compiled_static_not_prepared");return pointers_;}
 const std::vector<ByteWitness>& SourceFlags()const{if(!prepared_)throw std::runtime_error("compiled_static_not_prepared");return flags_;}
 std::string Summary()const{return ";compiled_cache{cells="+std::to_string(pointers_.size())+",crt_prewarmed="+std::to_string(initialized_)+",shared_prewarmed="+std::to_string(shared_)+",gml_flags="+std::to_string(flags_.size())+"}";}
};
}
