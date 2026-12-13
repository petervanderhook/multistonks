// Sealed engine-thread static lease. Owns no preparation graph or native cache
// allocator. Stable callbacks and a managed replacement-root owner are required.
#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <Windows.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <exception>
#include <functional>
#include <memory>
#include <map>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>
namespace stonks::actorcontext::fieldcontext::coldstatics {class Context;}
namespace stonks::actorcontext::fieldcontext::runtimestatics {
using Object=YYTK::YYObjectBase;
struct Bindings {
 DWORD thread=0;
 std::function<bool(const void*,std::size_t)> readable,writable;
 std::function<bool()> validate; // persistent owner's build/keeper/controller checks
 // Replace ONE bounded managed root array. Caller also retains controller and
 // any source-template roots outside this lease; never append preparation roots.
 std::function<void(const std::vector<Object*>&)> refreshRoots;
};
struct MetadataSlot {void* volatile* address=nullptr;void* actor=nullptr;};
struct GmlFlag {unsigned char* address=nullptr;unsigned char actor=0;bool actorOwned=false;};
struct CrtGuard {int* address=nullptr;int expected=0;};
struct Snapshot {Object* global=nullptr;void* volatile* cacheSlot=nullptr;void* actorCache=nullptr;
 std::vector<MetadataSlot> metadata;std::vector<GmlFlag> flags;std::vector<CrtGuard> guards;};
class RuntimeContext {
 struct PointerSlot {void* volatile* address=nullptr;void* actor=nullptr;void* ambient=nullptr;};
 struct ByteSlot {unsigned char* address=nullptr;unsigned char actor=0,ambient=0;bool actorOwned=false;};
 struct PageRange {std::uintptr_t address=0;std::size_t size=0;bool writable=false;};
 struct State {
  Bindings bindings;Object* global=nullptr;void* volatile* cacheSlot=nullptr;
  void* actorCache=nullptr;void* ambientCache=nullptr; // opaque native cache; never dereference/free
  std::vector<PointerSlot> slots;std::vector<ByteSlot> flags;std::vector<CrtGuard> guards;std::vector<PageRange> pages;
  bool active=false,failed=false,cacheExchanged=false;std::size_t pointersExchanged=0,flagsExchanged=0;
 };
 std::unique_ptr<State> state_;
 inline static thread_local State* executing_=nullptr;
 static constexpr std::size_t MaxSlots=65536,MaxFlags=4096,MaxRoots=262144;
 static void Need(bool condition,const char* stage){if(!condition)throw std::runtime_error(stage);}
 static void Restore(State& s)noexcept{
  if(!s.active)return;
  if(s.cacheExchanged){s.actorCache=*s.cacheSlot;InterlockedExchangePointer(s.cacheSlot,s.ambientCache);s.cacheExchanged=false;}
  for(std::size_t i=s.flagsExchanged;i>0;--i){auto& flag=s.flags[i-1];if(flag.actorOwned)flag.actor=*flag.address;*flag.address=flag.ambient;}
  s.flagsExchanged=0;
  for(std::size_t i=s.pointersExchanged;i>0;--i){auto& slot=s.slots[i-1];slot.actor=*slot.address;InterlockedExchangePointer(slot.address,slot.ambient);}
  s.pointersExchanged=0;s.active=false;
 }
 template<class T>static T Raw(const void* address){T value{};std::memcpy(&value,address,sizeof(T));return value;}
 static void BuildPages(State& s){SYSTEM_INFO system{};GetSystemInfo(&system);const auto pageSize=static_cast<std::uintptr_t>(system.dwPageSize);
  Need(pageSize>0,"runtime_static_system_page_size");std::map<std::uintptr_t,bool> pages;
  const auto add=[&](const void* address,std::size_t size,bool writable){const auto at=reinterpret_cast<std::uintptr_t>(address);
   Need(at&&size&&size<=std::numeric_limits<std::uintptr_t>::max()-at,"runtime_static_page_extent");const auto end=at+size;
   for(auto page=at-at%pageSize;page<end;){pages[page]=pages[page]||writable;
    Need(pageSize<=std::numeric_limits<std::uintptr_t>::max()-page,"runtime_static_page_overflow");page+=pageSize;}
  };
  add(const_cast<void**>(s.cacheSlot),8,true);for(const auto& slot:s.slots)add(const_cast<void**>(slot.address),8,true);
  for(const auto& flag:s.flags)add(flag.address,1,true);for(const auto& guard:s.guards)add(guard.address,4,false);
  for(const auto& [address,writable]:pages){if(!s.pages.empty()&&s.pages.back().writable==writable
     &&s.pages.back().address+s.pages.back().size==address)s.pages.back().size+=pageSize;
   else s.pages.push_back({address,static_cast<std::size_t>(pageSize),writable});}
 }
 static void ValidatePages(State& s){for(const auto& range:s.pages){const auto* address=reinterpret_cast<const void*>(range.address);
  Need(s.bindings.readable(address,range.size)&&(!range.writable||s.bindings.writable(address,range.size)),"runtime_static_current_metadata_pages");}}

 // Source-qualified GetStatic/cacheInsertRehash layout (both supported runners).
 // Raw native header/buckets are NOT GameMaker objects. Only occupied (>0)
 // bucket values are managed object targets; occupied NULL values are legal.
 static void CacheRoots(State& s,void* cache,void* vtable,std::set<Object*>& roots,std::set<Object*>& checked){if(!cache)return;
  auto* header=static_cast<unsigned char*>(cache);Need(s.bindings.readable(header,40),"runtime_static_cache_header");
  const auto capacity=Raw<std::uint32_t>(header),count=Raw<std::uint32_t>(header+4),mask=Raw<std::uint32_t>(header+8);
  auto* buckets=Raw<unsigned char*>(header+16);const auto callback=Raw<void*>(header+24);const auto probe=Raw<int>(header+32);
  Need(capacity>=8&&capacity<=262144&&(capacity&(capacity-1))==0&&mask==capacity-1&&count<=capacity
    &&probe>=0&&static_cast<unsigned>(probe)<=capacity&&!callback&&buckets&&buckets!=header
    &&s.bindings.readable(buckets,static_cast<std::size_t>(capacity)*16),"runtime_static_cache_layout");
  // Header and complete bucket storage were just checked. This raw-copy loop
  // invokes no engine/builtin/root callback; OS permission checks for each
  // distinct target precede its complete fixed-header read.
  unsigned occupied=0;
  for(unsigned i=0;i<capacity;++i){auto* entry=buckets+static_cast<std::size_t>(i)*16;const auto hash=Raw<int>(entry+12);if(hash<=0)continue;
   ++occupied;Need(Raw<int>(entry+8)>=0,"runtime_static_cache_script_index");auto* value=Raw<Object*>(entry);if(!value)continue;
   if(checked.insert(value).second)Need(s.bindings.readable(value,0x80)&&Raw<void*>(value)==vtable
     &&Raw<unsigned>(reinterpret_cast<unsigned char*>(value)+0x74)==0,"runtime_static_cache_genuine_target");roots.insert(value);
  }
  Need(occupied==count,"runtime_static_cache_occupied_count");
 }
 static std::vector<Object*> Roots(State& s,bool current,bool ambient){
  ValidatePages(s);std::set<Object*> unique,checked;unique.insert(s.global);
  for(const auto& slot:s.slots){auto* actor=current?*slot.address:slot.actor;if(actor)unique.insert(static_cast<Object*>(actor));
   if(ambient&&slot.ambient)unique.insert(static_cast<Object*>(slot.ambient));}
  Need(s.bindings.readable(s.global,0x80),"runtime_static_global_header");const auto vtable=Raw<void*>(s.global);
  auto* actorCache=current?*s.cacheSlot:s.actorCache;CacheRoots(s,actorCache,vtable,unique,checked);
  if(ambient&&s.ambientCache!=actorCache)CacheRoots(s,s.ambientCache,vtable,unique,checked);
  Need(unique.size()<=MaxRoots,"runtime_static_bounded_roots");return {unique.begin(),unique.end()};
 }
 // Caller must freshly ValidatePages after every engine/root/owner callback.
 static void ValidateGuards(State& s){for(const auto& guard:s.guards)
  Need(*guard.address==guard.expected,"runtime_static_crt_guard_unchanged");}
 static void ValidateOwner(State& s){Need(GetCurrentThreadId()==s.bindings.thread&&s.bindings.validate(),"runtime_static_live_owner_thread_build");}
 explicit RuntimeContext(Bindings bindings,Snapshot snapshot):state_(std::make_unique<State>()){
  auto& s=*state_;s.bindings=std::move(bindings);s.global=snapshot.global;s.cacheSlot=snapshot.cacheSlot;s.actorCache=snapshot.actorCache;
  Need(s.bindings.thread&&s.bindings.readable&&s.bindings.writable&&s.bindings.validate&&s.bindings.refreshRoots
    &&s.global&&s.cacheSlot&&snapshot.metadata.size()<=MaxSlots&&snapshot.flags.size()<=MaxFlags,"runtime_static_seal_bindings");
  ValidateOwner(s);Need(!executing_,"runtime_static_seal_idle");
  Need(s.bindings.readable(const_cast<void**>(s.cacheSlot),8)&&s.bindings.writable(const_cast<void**>(s.cacheSlot),8),"runtime_static_cache_slot");
  std::set<void* volatile*> addresses;addresses.insert(s.cacheSlot);
  for(const auto& slot:snapshot.metadata){Need(slot.address&&addresses.insert(slot.address).second
    &&s.bindings.readable(const_cast<void**>(slot.address),8)&&s.bindings.writable(const_cast<void**>(slot.address),8),"runtime_static_unique_metadata_slot");
   s.slots.push_back({slot.address,slot.actor,nullptr});}
  std::set<unsigned char*> flagAddresses;
  for(const auto& flag:snapshot.flags){Need(flag.address&&flag.actor<=1&&flagAddresses.insert(flag.address).second
    &&s.bindings.readable(flag.address,1)&&s.bindings.writable(flag.address,1),"runtime_static_unique_gml_byte");
   s.flags.push_back({flag.address,flag.actor,0,flag.actorOwned});}
  std::set<int*> guardAddresses;
  for(const auto& guard:snapshot.guards){Need(guard.address&&guard.expected< -1&&guardAddresses.insert(guard.address).second
    &&s.bindings.readable(guard.address,4)&&s.bindings.writable(guard.address,4),"runtime_static_unique_crt_guard");s.guards.push_back(guard);}
  BuildPages(s);ValidatePages(s);ValidateGuards(s);
  // This is the first managed root boundary. The caller may release the
  // preparation bundle/weak-target roots only after this succeeds.
  executing_=&s;try{s.bindings.refreshRoots(Roots(s,false,false));ValidateOwner(s);ValidatePages(s);ValidateGuards(s);executing_=nullptr;}
  catch(...){s.failed=true;executing_=nullptr;throw;}
 }
 friend class ::stonks::actorcontext::fieldcontext::coldstatics::Context;
#ifdef STONKS_RUNTIME_STATIC_POLICY_TEST
public:
 static RuntimeContext ForPolicyTest(Bindings bindings,Snapshot snapshot){return RuntimeContext(std::move(bindings),std::move(snapshot));}
#endif
public:
 RuntimeContext(const RuntimeContext&)=delete;RuntimeContext& operator=(const RuntimeContext&)=delete;
 RuntimeContext(RuntimeContext&&)noexcept=default;
 RuntimeContext& operator=(RuntimeContext&& other)noexcept{
  if(this!=&other){if(state_){Restore(*state_);if(executing_==state_.get())executing_=nullptr;}state_=std::move(other.state_);}return *this;}
 ~RuntimeContext(){if(state_){Restore(*state_);if(executing_==state_.get())executing_=nullptr;}}
 bool Healthy()const noexcept{return state_&&!state_->failed;}
 bool Failed()const noexcept{return !Healthy();}
 bool Active()const noexcept{return state_&&(state_->active||executing_==state_.get());}
 Object* OwnedGlobal()const noexcept{return state_?state_->global:nullptr;}
 template<class Body>void Execute(Body&& body){
  Need(state_&&Healthy(),"runtime_static_healthy_context");auto& s=*state_;
  Need(!s.active&&!executing_,"runtime_static_no_reentry");
  std::exception_ptr primary;bool ambientCaptured=false;executing_=&s;
  try{
   ValidateOwner(s);ValidatePages(s);ValidateGuards(s);
   // All exact metadata pages are fresh; no engine/builtin/root callback occurs
   // while every current ambient value is copied.
   s.ambientCache=*s.cacheSlot;
   for(auto& slot:s.slots)slot.ambient=*slot.address;
   for(auto& flag:s.flags){Need(*flag.address<=1,"runtime_static_current_gml_byte");flag.ambient=*flag.address;}
   ambientCaptured=true;
   // Protect BOTH actor and current world/other-actor targets during exchange.
   s.bindings.refreshRoots(Roots(s,false,true));
   ValidatePages(s);ValidateGuards(s);
   Need(*s.cacheSlot==s.ambientCache,"runtime_static_root_callback_cache_unchanged");
   for(const auto& slot:s.slots)Need(*slot.address==slot.ambient,"runtime_static_root_callback_metadata_unchanged");
   for(const auto& flag:s.flags)Need(*flag.address==flag.ambient,"runtime_static_root_callback_gml_unchanged");
   s.active=true;s.pointersExchanged=0;s.flagsExchanged=0;s.cacheExchanged=false;
   for(auto& slot:s.slots){InterlockedExchangePointer(slot.address,slot.actor);++s.pointersExchanged;}
   for(auto& flag:s.flags){if(flag.actorOwned)*flag.address=flag.actor;++s.flagsExchanged;}
   InterlockedExchangePointer(s.cacheSlot,s.actorCache);s.cacheExchanged=true;
   std::forward<Body>(body)();
  }catch(...){primary=std::current_exception();s.failed=true;}
  if(s.active){
   try{ValidatePages(s);ValidateGuards(s);for(const auto& flag:s.flags)Need((flag.actorOwned||*flag.address==flag.ambient)
      &&*flag.address<=1,"runtime_static_readonly_gml_byte_unchanged");
   }catch(...){if(!primary)primary=std::current_exception();s.failed=true;}
   // Attempt to root every final target even after body/readonly validation
   // failure; restoration is mandatory even if this replacement also fails.
   try{s.bindings.refreshRoots(Roots(s,true,true));ValidatePages(s);ValidateGuards(s);}
   catch(...){if(!primary)primary=std::current_exception();s.failed=true;}
   Restore(s); // mandatory even if body, validation or managed-root refresh failed
  }
  try{
   if(ambientCaptured){ValidateOwner(s);ValidatePages(s);ValidateGuards(s);
   for(const auto& slot:s.slots)Need(*slot.address==slot.ambient,"runtime_static_current_ambient_metadata_restored");
   for(const auto& flag:s.flags)Need(*flag.address==flag.ambient,"runtime_static_current_ambient_gml_restored");
   Need(*s.cacheSlot==s.ambientCache,"runtime_static_current_ambient_cache_restored");
   if(!s.failed){s.bindings.refreshRoots(Roots(s,false,false));ValidatePages(s);ValidateGuards(s);}}
  }catch(...){if(!primary)primary=std::current_exception();s.failed=true;}
  executing_=nullptr;if(primary)std::rethrow_exception(primary);
 }
};
}
