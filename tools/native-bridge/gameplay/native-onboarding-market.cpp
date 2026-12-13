#include "native-onboarding-market.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
namespace stonks::gameplay {
namespace {
using namespace YYTK;using namespace Aurie;
void Need(bool b){if(!b)throw 1;}
bool Memory(const void* p,std::size_t size){auto at=reinterpret_cast<std::uintptr_t>(p);if(!at||size>std::numeric_limits<std::uintptr_t>::max()-at)return false;const auto end=at+size;
 while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<const void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;const auto start=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(start>at||m.RegionSize>std::numeric_limits<std::uintptr_t>::max()-start)return false;const auto next=start+m.RegionSize;if(next<=at)return false;at=std::min(next,end);}return true;}
bool ScriptName(const char* p){constexpr char shortName[]="price_stock",fullName[]="gml_Script_price_stock";return (Memory(p,sizeof(shortName))&&!std::memcmp(p,shortName,sizeof(shortName)))||(Memory(p,sizeof(fullName))&&!std::memcmp(p,fullName,sizeof(fullName)));}
void CheckScript(CScript* script,bool steam){Need(Memory(script,sizeof(*script))&&ScriptName(script->m_Name)&&Memory(script->m_Functions,sizeof(YYGMLFuncs))&&ScriptName(script->m_Functions->m_Name));
 auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));auto* body=reinterpret_cast<unsigned char*>(script->m_Functions->m_ScriptFunction);constexpr std::size_t size=0x55b;MEMORY_BASIC_INFORMATION m{};
 Need(base&&body==base+(steam?0xc148d0:0xc14c50)&&Memory(body,size)&&VirtualQuery(body,&m,sizeof(m))&&m.Type==MEM_IMAGE&&m.AllocationBase==base);
 const auto protect=m.Protect&255;Need(protect==PAGE_EXECUTE_READ||protect==PAGE_EXECUTE_READWRITE||protect==PAGE_EXECUTE_WRITECOPY);
 trade::Digest digest{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,body,static_cast<ULONG>(size),digest.data(),static_cast<ULONG>(digest.size()))>=0);
 const auto* expected=steam?"0023fbbad6e27f4a4494e983bb7e725ad8cfa974bd225fba47cdf6b2e8b14f13":"4ccdafa3116c22ac4e6a0d35c2b38d96772edc954fb5a4ff8a55c2dad6f02106";
 constexpr char h[]="0123456789abcdef";for(std::size_t i=0;i<digest.size();++i)Need(expected[i*2]==h[digest[i]>>4]&&expected[i*2+1]==h[digest[i]&15]);
}
double Price(const RValue& value){Need(value.m_Kind==VALUE_REAL||value.m_Kind==VALUE_INT32||value.m_Kind==VALUE_INT64);const auto n=value.ToDouble();Need(std::isfinite(n)&&n>0&&n<=static_cast<double>(trade::Max));return n;}
}
std::optional<onboarding::Market> ReadNativeOnboardingMarket(YYTKInterface& engine,bool steam,DWORD thread,const trade::Key& world,const NativeMarketFrame& expected,const char** fixedFailureStage,actorcontext::calendar::NativeCalendarObserver* calendar)noexcept{
 const auto stage=[&](const char* s){if(fixedFailureStage)*fixedFailureStage=s;};try{
 stage("onboarding_market_thread");Need(thread&&thread==GetCurrentThreadId()&&std::any_of(world.begin(),world.end(),[](auto n){return n!=0;}));
 stage("onboarding_market_before");const auto before=ReadNativeMarket(engine,thread,nullptr,calendar);Need(before&&*before==expected);
 stage("onboarding_price_stock_pin");void* raw=nullptr;Need(AurieSuccess(engine.GetNamedRoutinePointer("gml_Script_price_stock",&raw)));CheckScript(static_cast<CScript*>(raw),steam);
 stage("onboarding_price_stock_context");CInstance* global=nullptr;Need(AurieSuccess(engine.GetGlobalInstance(&global))&&Memory(global,sizeof(CInstance)));
 onboarding::Market result;result.revision=1;result.date=expected.date;
 for(const auto& issuer:expected.issuers)if(issuer.active){stage("onboarding_price_stock_call");Need(issuer.slot<30&&issuer.generation&&issuer.issued);RValue price;
  Need(AurieSuccess(engine.CallGameScriptEx(price,"gml_Script_price_stock",global,global,{RValue(static_cast<double>(issuer.slot))})));
  stage("onboarding_price_stock_result");result.companies.push_back({FreshWorldIssuer(world,issuer.slot,issuer.generation),Price(price)});
 }
 stage("onboarding_market_after");const auto after=ReadNativeMarket(engine,thread,nullptr,calendar);Need(after&&*after==*before&&!result.companies.empty()&&result.companies.size()<=30);
 if(fixedFailureStage)*fixedFailureStage=nullptr;return result;
 }catch(...){return {};}
}
}
