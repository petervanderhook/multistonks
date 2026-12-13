// Synthetic policy coverage only: no game, engine calls or readiness proof.
#define STONKS_RUNTIME_STATIC_POLICY_TEST
#include "native-runtime-static-context.hpp"
#include <array>
#include <cstdio>
#include <type_traits>
namespace r=stonks::actorcontext::fieldcontext::runtimestatics;
namespace {
void Check(bool condition,const char* text){if(!condition)throw std::runtime_error(text);}
struct ObjectFixture {std::array<unsigned char,128> data{};explicit ObjectFixture(void* vtable){std::memcpy(data.data(),&vtable,8);}r::Object* Get(){return reinterpret_cast<r::Object*>(data.data());}};
struct CacheFixture {std::array<unsigned char,40> header{};std::array<unsigned char,128> buckets{};
 template<class T>void Put(unsigned offset,T value){std::memcpy(header.data()+offset,&value,sizeof(value));}
 explicit CacheFixture(r::Object* target){Put(0,8u);Put(4,2u);Put(8,7u);Put(16,buckets.data());std::memcpy(buckets.data(),&target,8);
  int index=4,hash=5;std::memcpy(buckets.data()+8,&index,4);std::memcpy(buckets.data()+12,&hash,4);
  index=7;hash=8;std::memcpy(buckets.data()+24,&index,4);std::memcpy(buckets.data()+28,&hash,4); // live NULL is legal
 }
 void* Get(){return header.data();}
};
bool Contains(const std::vector<r::Object*>& roots,r::Object* p){return std::find(roots.begin(),roots.end(),p)!=roots.end();}
}
int main(){try{
 static_assert(!std::is_copy_constructible_v<r::RuntimeContext>&&std::is_move_constructible_v<r::RuntimeContext>);
 int vtable=0;ObjectFixture global(&vtable),a(&vtable),b(&vtable),actor(&vtable),late(&vtable),cacheActor(&vtable),cacheWorld(&vtable),cacheLate(&vtable);
 CacheFixture ca(cacheActor.Get()),cb(cacheWorld.Get()),cc(cacheLate.Get());
 void* volatile slot=a.Get();void* volatile cache=cb.Get();unsigned char flag=0,readonly=0;int guard=-42;
 std::vector<r::Object*> managed;unsigned replacements=0;bool finalRootBeforeRestore=false,failRoot=false;
 r::Bindings bindings;bindings.thread=GetCurrentThreadId();bindings.readable=[](const void* p,std::size_t){return p!=nullptr;};bindings.writable=bindings.readable;bindings.validate=[](){return true;};
 bindings.refreshRoots=[&](const std::vector<r::Object*>& roots){if(failRoot&&slot==late.Get())throw std::runtime_error("root failure");
  if(slot==late.Get()&&cache==cc.Get()&&Contains(roots,cacheLate.Get()))finalRootBeforeRestore=true;managed=roots;++replacements;};
 const auto snapshot=[&](){r::Snapshot s;s.global=global.Get();s.cacheSlot=&cache;s.actorCache=ca.Get();s.metadata.push_back({&slot,actor.Get()});s.flags={{&flag,1,true},{&readonly,0,false}};s.guards.push_back({&guard,-42});return s;};
 auto context=r::RuntimeContext::ForPolicyTest(bindings,snapshot());
 Check(Contains(managed,global.Get())&&Contains(managed,actor.Get())&&Contains(managed,cacheActor.Get()),"seal roots global, metadata and stale cache-only target");
 context.Execute([&]{Check(slot==actor.Get()&&cache==ca.Get()&&flag==1,"actor state installed");Check(Contains(managed,a.Get())&&Contains(managed,cacheWorld.Get()),"ambient metadata/cache rooted during body");slot=late.Get();cache=cc.Get();flag=0;});
 Check(context.Healthy()&&!context.Active()&&slot==a.Get()&&cache==cb.Get()&&flag==0,"normal ambient restored");
 Check(finalRootBeforeRestore&&Contains(managed,late.Get())&&Contains(managed,cacheLate.Get())&&!Contains(managed,a.Get()),"final roots replace preparation/ambient roots with bounded actor set");
 const auto bounded=managed.size();slot=b.Get();flag=1;
 context.Execute([&]{Check(slot==late.Get()&&cache==cc.Get()&&flag==0,"final actor state reused");});
 Check(slot==b.Get()&&flag==1&&managed.size()==bounded&&replacements==7,"current ambient restored and roots replaced rather than appended");
 bool bodyThrown=false;try{context.Execute([&]{slot=actor.Get();flag=0;throw std::runtime_error("body failure");});}catch(const std::runtime_error& e){bodyThrown=std::string(e.what())=="body failure";}
 Check(bodyThrown&&context.Failed()&&slot==b.Get()&&cache==cb.Get()&&flag==1,"body failure preserves primary and restores current ambient");
 auto readonlyContext=r::RuntimeContext::ForPolicyTest(bindings,snapshot());bool rejected=false;
 try{readonlyContext.Execute([&]{readonly=1;});}catch(const std::runtime_error&){rejected=true;}
 Check(rejected&&readonlyContext.Failed()&&readonly==0&&slot==b.Get()&&flag==1,"unknown readonly mutation restores ambient then poisons actor");
 auto rootFailure=r::RuntimeContext::ForPolicyTest(bindings,snapshot());failRoot=true;rejected=false;
 try{rootFailure.Execute([&]{slot=late.Get();});}catch(const std::runtime_error& e){rejected=std::string(e.what())=="root failure";}
 Check(rejected&&rootFailure.Failed()&&slot==b.Get()&&cache==cb.Get()&&flag==1,"root replacement failure still restores ambient");
 failRoot=false;auto reentrant=r::RuntimeContext::ForPolicyTest(bindings,snapshot());rejected=false;
 try{reentrant.Execute([&]{reentrant.Execute([]{});});}catch(const std::runtime_error&){rejected=true;}
 Check(rejected&&reentrant.Failed()&&slot==b.Get()&&cache==cb.Get(),"reentry denied with ambient restoration");
 // Thousands of adjacent cells must use fresh page checks, not a VM query
 // for every cell. Denial is tested by overlapping page range, not exact p.
 std::array<void*,4096> dense{};dense.fill(a.Get());void* volatile denseCache=cb.Get();unsigned char denseFlag=0;int denseGuard=-71;
 SYSTEM_INFO system{};GetSystemInfo(&system);const auto pageSize=static_cast<std::uintptr_t>(system.dwPageSize);
 const auto deniedPage=reinterpret_cast<std::uintptr_t>(dense.data())/pageSize*pageSize;
 bool denyPage=false,denyOnRoot=false;unsigned reads=0,writes=0,densePublications=0;
 const auto allowed=[&](const void* p,std::size_t n){const auto start=reinterpret_cast<std::uintptr_t>(p);
  return p&&(!denyPage||start+n<=deniedPage||start>=deniedPage+pageSize);};
 r::Bindings grouped=bindings;grouped.readable=[&](const void* p,std::size_t n){++reads;return allowed(p,n);};
 grouped.writable=[&](const void* p,std::size_t n){++writes;return allowed(p,n);};
 grouped.refreshRoots=[&](const std::vector<r::Object*>& roots){managed=roots;++densePublications;if(denyOnRoot)denyPage=true;};
 const auto denseSnapshot=[&](){r::Snapshot data;data.global=global.Get();data.cacheSlot=&denseCache;data.actorCache=ca.Get();
  for(auto& cell:dense)data.metadata.push_back({reinterpret_cast<void* volatile*>(&cell),actor.Get()});
  data.flags.push_back({&denseFlag,1,true});data.guards.push_back({&denseGuard,-71});return data;};
 auto batched=r::RuntimeContext::ForPolicyTest(grouped,denseSnapshot());reads=0;writes=0;const auto beforePublications=densePublications;
 batched.Execute([&]{Check(std::all_of(dense.begin(),dense.end(),[&](void* value){return value==actor.Get();}),"every adjacent actor cell installed");});
 Check(std::all_of(dense.begin(),dense.end(),[&](void* value){return value==a.Get();})&&denseFlag==0&&denseCache==cb.Get(),"every adjacent ambient cell restored");
 Check(reads<256&&writes<64&&densePublications-beforePublications==3,"grouped checks retain all three publications without per-cell queries");
 auto denied=r::RuntimeContext::ForPolicyTest(grouped,denseSnapshot());denyPage=true;bool entered=false;rejected=false;
 try{denied.Execute([&]{entered=true;});}catch(const std::runtime_error&){rejected=true;}
 Check(rejected&&!entered&&denied.Failed()&&dense[0]==a.Get()&&denseCache==cb.Get(),"denied entry page prevents actor mutation");denyPage=false;
 auto deniedCallback=r::RuntimeContext::ForPolicyTest(grouped,denseSnapshot());denyOnRoot=true;entered=false;rejected=false;
 try{deniedCallback.Execute([&]{entered=true;});}catch(const std::runtime_error&){rejected=true;}
 Check(rejected&&!entered&&deniedCallback.Failed()&&dense[0]==a.Get(),"permissions rechecked after root callback before swapping");denyPage=false;denyOnRoot=false;
 auto deniedBody=r::RuntimeContext::ForPolicyTest(grouped,denseSnapshot());rejected=false;
 try{deniedBody.Execute([&]{dense[0]=late.Get();denseFlag=0;denyPage=true;throw std::runtime_error("primary body failure");});}
 catch(const std::runtime_error& e){rejected=std::string(e.what())=="primary body failure";}
 Check(rejected&&deniedBody.Failed()&&dense[0]==a.Get()&&denseFlag==0&&denseCache==cb.Get(),"post-body denial preserves primary failure and mandatory ambient restore");denyPage=false;
 std::puts("PASS runtime static lease policy: current ambient, normal/exception restore, bounded/cache roots, readonly/root failures, batched permissions and denied-page restore; no native execution");return 0;
}catch(const std::exception& error){std::fprintf(stderr,"FAIL %s\n",error.what());return 1;}}
