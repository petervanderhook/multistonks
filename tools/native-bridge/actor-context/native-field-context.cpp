#include "native-field-context.hpp"
#include "native-cold-static-context.hpp"
#include "native-runtime-static-context.hpp"
#include "native-field-context-policy.hpp"
#include "native-global-binding-policy.hpp"
#include "../actor-initialization/native-host-opening.hpp"
#include "../clock-rate/native-clock-rate.hpp"
#include "../gameplay/native-client-world.hpp"
#include "../day-transition/native-character-loan-day.hpp"
#include <array>
#include <algorithm>
#include <atomic>
#include <bcrypt.h>
#include <cmath>
#include <cstring>
#include <chrono>
#include <exception>
#include <intrin.h>
#include <limits>
#include <unordered_set>
#include <unordered_map>
#include <vector>

namespace stonks::actorcontext::fieldcontext {
namespace {
using namespace YYTK;using namespace Aurie;
#include "native-field-context-pins.inc"
#include "native-rng-scope-pins.inc"
#include "native-global-binding-pins.inc"
#include "native-root-array-pins.inc"
#include "native-retained-event-pins.inc"
#include "native-full-create-pins.inc"
#include "native-cold-static-pins.inc"
#include "native-cold-pool-pins.inc"
constexpr const char* HookNames[]{"StonksMP.FieldContext.Get","StonksMP.FieldContext.GetL","StonksMP.FieldContext.Find"};
constexpr const char* AverageHookName="StonksMP.DetachedAverage.DirectMap";

std::atomic<void*> Owner{nullptr};
struct Failure{Code code;};void Need(bool value,Code code=Code::Unsupported){if(!value)throw Failure{code};}
bool Memory(const void* ptr,std::size_t size,bool code=false)noexcept{auto at=reinterpret_cast<std::uintptr_t>(ptr);if(!at||size>UINTPTR_MAX-at)return false;const auto end=at+size;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;const auto a=m.Protect&255;const bool x=a==PAGE_EXECUTE_READ||a==PAGE_EXECUTE_READWRITE||a==PAGE_EXECUTE_WRITECOPY;if(code?!x:!(x||a==PAGE_READONLY||a==PAGE_READWRITE||a==PAGE_WRITECOPY))return false;const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>at||m.RegionSize>UINTPTR_MAX-base||base+m.RegionSize<=at)return false;at=base+m.RegionSize;}return true;}
unsigned Rva(const Pin& p,bool steam){return steam?p.steam:p.gog;}
bool Hash(const unsigned char* base,const Pin& p,bool steam){auto* at=base+Rva(p,steam);MEMORY_BASIC_INFORMATION m{};if(!Memory(at,p.length,true)||!VirtualQuery(at,&m,sizeof(m))||m.Type!=MEM_IMAGE||m.AllocationBase!=base)return false;std::array<unsigned char,32> out{};if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<unsigned char*>(at),p.length,out.data(),32)<0)return false;const auto* expected=steam?p.sh:p.gh;constexpr char hex[]="0123456789abcdef";for(unsigned i=0;i<32;++i)if(expected[2*i]!=hex[out[i]>>4]||expected[2*i+1]!=hex[out[i]&15])return false;return true;}
bool ExactName(const char* text,const char* expected){const auto n=std::strlen(expected);return Memory(text,n+1)&&text[n]==0&&!std::memcmp(text,expected,n);}
bool Numeric(const RValue& v){if(v.m_Kind!=VALUE_REAL&&v.m_Kind!=VALUE_INT32&&v.m_Kind!=VALUE_INT64)return false;if(v.m_Kind==VALUE_INT64&&(v.m_i64<-(1LL<<53)||v.m_i64>(1LL<<53)))return false;return std::isfinite(v.ToDouble());}
bool Flag(const RValue& v){Need(v.m_Kind==VALUE_BOOL||Numeric(v));const auto n=v.ToDouble();Need(n==0||n==1);return n==1;}
struct Cell {std::uint64_t bits=0;RValueType kind=VALUE_UNDEFINED;unsigned flags=0;bool operator==(const Cell&)const=default;};
Cell Image(const RValue& value){Cell out;out.kind=value.m_Kind;out.flags=value.m_Flags;std::memcpy(&out.bits,&value,8);return out;}
struct ArrayImage {void* identity=nullptr;std::vector<Cell> cells;bool operator==(const ArrayImage&)const=default;};
ArrayImage Array(YYTKInterface& engine,RValue& value){std::size_t n=0;Need(value.m_Kind==VALUE_ARRAY&&AurieSuccess(engine.GetArraySize(value,n))&&n<=256);ArrayImage out;out.identity=value.m_Pointer;for(std::size_t i=0;i<n;++i){RValue* cell=nullptr;Need(AurieSuccess(engine.GetArrayEntry(value,i,cell))&&Memory(cell,sizeof(*cell)));out.cells.push_back(Image(*cell));}return out;}
bool Writable(const void* pointer,std::size_t size)noexcept{if(!Memory(pointer,size))return false;auto at=reinterpret_cast<std::uintptr_t>(pointer);const auto end=at+size;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m)))return false;const auto p=m.Protect&255;if(p!=PAGE_READWRITE&&p!=PAGE_WRITECOPY&&p!=PAGE_EXECUTE_READWRITE&&p!=PAGE_EXECUTE_WRITECOPY)return false;at=reinterpret_cast<std::uintptr_t>(m.BaseAddress)+m.RegionSize;}return true;}
void NumericArray(YYTKInterface& engine,RValue& value,bool realOnly){const auto image=Array(engine,value);Need(image.identity&&image.cells.size()==30);for(unsigned i=0;i<30;++i){RValue* cell=nullptr;Need(AurieSuccess(engine.GetArrayEntry(value,i,cell))&&Numeric(*cell)&&(!realOnly||cell->m_Kind==VALUE_REAL));}}
std::span<const SourceRoute> Routes(Family family){switch(family){case Family::AverageRead:return AverageRoutes;case Family::ShortCostsReset:return ShortRoutes;case Family::DebtDisplay:return DebtRoutes;}throw Failure{Code::Unsupported};}
const Pin& Entry(Family family){const char* name=nullptr;switch(family){case Family::AverageRead:name="gml_Script_average_ac_price";break;case Family::ShortCostsReset:name="gml_Script_short_costs_reset";break;case Family::DebtDisplay:name="gml_Script_dolg_get";break;default:throw Failure{Code::Unsupported};}for(const auto& p:Scripts)if(!std::strcmp(p.name,name))return p;throw Failure{Code::WrongBuild};}
struct FieldImage {bool present=false;void* identity=nullptr;Cell value;bool operator==(const FieldImage&)const=default;};
std::int64_t Identity(const RValue& value){Need(value.m_Kind==VALUE_REF||Numeric(value));const auto n=value.m_Kind==VALUE_REF?static_cast<double>(value.ToInt64()):value.ToDouble();Need(n>=0&&n<=INT32_MAX&&std::floor(n)==n);return static_cast<std::int64_t>(n);}
RValue Object(CInstance* actual){RValue value(actual);value.m_Flags=0;return value;}
// Mutable cold DATA copied inside the existing constructor observation. OBJECT
// interiors and untyped numeric resource references are deliberately not inferred.
// DS allocations are process-contained: original Create may destroy/reuse IDs,
// so a later ds_exists is never used to manufacture a destruction receipt.
struct ColdCopies {
 using Call=std::function<RValue(const char*,std::vector<RValue>)>;
 struct ArrayNode {RValue source,owned;std::vector<RValue> children;};
 struct DsItem {RValue key,value;unsigned marker=0;};
 struct DsNode {unsigned type=0;RValue source,owned;std::vector<DsItem> items;bool active=false;};
 YYTKInterface& engine;Call call;FullCreateProbeResult& result;
 std::vector<ArrayNode> arrays;std::vector<DsNode> containers;
 std::unordered_map<void*,std::size_t> arrayMemo;
 std::unordered_map<std::uint64_t,std::size_t> dsMemo;
 struct TypedDs {RValue source,owned;};std::unordered_map<std::uint64_t,TypedDs> typedDs;
 std::unordered_set<void*> ownedBackings;std::unordered_set<std::uint64_t> ownedHandles;
 unsigned edges=0;bool deferData=false;
 std::function<RValue(const RValue&)> mappedGraph;
 ColdCopies(YYTKInterface& e,Call c,FullCreateProbeResult& r):engine(e),call(std::move(c)),result(r){}
 std::size_t Count(const RValue& n,std::size_t limit){Need(Numeric(n));const auto d=n.ToDouble();Need(d>=0&&d<=static_cast<double>(limit)&&std::floor(d)==d);return static_cast<std::size_t>(d);}
 std::size_t ArraySize(RValue value){std::size_t n=0;Need(value.m_Kind==VALUE_ARRAY&&AurieSuccess(engine.GetArraySize(value,n))&&n<=262144);return n;}
 RValue At(RValue value,std::size_t i){RValue* item=nullptr;Need(AurieSuccess(engine.GetArrayEntry(value,i,item))&&Memory(item,sizeof(*item)));return *item;}
 // Used only for named, source-qualified DS roots/marked child edges and
 // actual ds_*_create results. Supported runners return typed REF handles.
 std::uint32_t Handle(const RValue& value){return static_cast<std::uint32_t>(Identity(value));}
 std::uint64_t Key(unsigned type,const RValue& value){return(static_cast<std::uint64_t>(type)<<32)|Handle(value);}
 RValue HandleLike(const RValue& source,const RValue& created){const auto id=Handle(created);RValue value=source;
  if(value.m_Kind==VALUE_REF){
   Need(created.m_Kind==VALUE_REF&&created.m_Flags==source.m_Flags);
   std::uint64_t a=0,b=0;std::memcpy(&a,&source,8);std::memcpy(&b,&created,8);
   Need((a>>32)==(b>>32));return created;
  }
  if(value.m_Kind==VALUE_REAL)value.m_Real=static_cast<double>(id);
  else if(value.m_Kind==VALUE_INT32)value.m_i32=static_cast<std::int32_t>(id);
  else if(value.m_Kind==VALUE_INT64)value.m_i64=id;else throw Failure{Code::Unsupported};return value;}
 RValue RememberTyped(const RValue& source,const RValue& created){auto owned=HandleLike(source,created);
  if(source.m_Kind==VALUE_REF){std::uint64_t bits=0;std::memcpy(&bits,&source,8);const auto found=typedDs.find(bits);
   if(found==typedDs.end())typedDs.emplace(bits,TypedDs{source,owned});
   else Need(Image(found->second.source)==Image(source)&&Image(found->second.owned)==Image(owned));}
  return owned;
 }
 unsigned Marker(unsigned type,const RValue& handle,const RValue& key){
  const bool list=Flag(call(type==2?"ds_list_is_list":"ds_map_is_list",{handle,key}));
  const bool map=Flag(call(type==2?"ds_list_is_map":"ds_map_is_map",{handle,key}));Need(!(list&&map));return list?2u:map?1u:0u;
 }
 RValue Data(const RValue& source,unsigned depth=0){Need(depth<=64&&++edges<=1048576);
  if(deferData)return source;
  if(source.m_Kind!=VALUE_ARRAY){result.borrowedNestedObjects+=source.m_Kind==VALUE_OBJECT;return source;}
  const auto old=arrayMemo.find(source.m_Pointer);if(old!=arrayMemo.end()){++result.arrayAliases;RValue alias=arrays[old->second].owned;alias.m_Flags=source.m_Flags;return alias;}
  Need(source.m_Pointer&&arrays.size()<262144);const auto n=ArraySize(source);result.stage="cold_array_allocate";
  auto owned=call("array_create",{RValue(static_cast<std::int64_t>(n)),RValue(0.0)});
  Need(owned.m_Kind==VALUE_ARRAY&&owned.m_Pointer&&owned.m_Pointer!=source.m_Pointer&&ownedBackings.insert(owned.m_Pointer).second);
  owned.m_Flags=source.m_Flags;const auto index=arrays.size();arrayMemo.emplace(source.m_Pointer,index);arrays.push_back({source,owned,{}});++result.ownedArrays;
  for(std::size_t i=0;i<n;++i){const auto child=At(source,i);arrays[index].children.push_back(child);auto copy=Data(child,depth+1);RValue* target=nullptr;
   Need(AurieSuccess(engine.GetArrayEntry(owned,i,target))&&Memory(target,sizeof(*target)));*target=copy;}
  return owned;
 }
 RValue Ds(const RValue& source,unsigned type,unsigned depth=0){Need((type==1||type==2)&&depth<=64&&++edges<=1048576);
  Need(Flag(call("ds_exists",{source,RValue(type)})));const auto key=Key(type,source);const auto old=dsMemo.find(key);
  if(old!=dsMemo.end()){Need(deferData||!containers[old->second].active);++result.dsAliases;return RememberTyped(source,containers[old->second].owned);}
  Need(containers.size()<16384);result.stage="cold_ds_allocate";
  auto created=call(type==2?"ds_list_create":"ds_map_create",{});Need(Flag(call("ds_exists",{created,RValue(type)})));
  Need(Key(type,created)!=key&&ownedHandles.insert(Key(type,created)).second);const auto index=containers.size();
  containers.push_back({type,source,created,{},true});dsMemo.emplace(key,index);RememberTyped(source,created);if(type==2)++result.ownedDsLists;else ++result.ownedDsMaps;
  auto keys=type==1?call("ds_map_keys_to_array",{source}):RValue();
  const auto n=Count(call(type==2?"ds_list_size":"ds_map_size",{source}),16384);if(type==1)Need(ArraySize(keys)==n);
  for(std::size_t i=0;i<n;++i){result.stage="cold_ds_item";auto itemKey=type==2?RValue(static_cast<std::int64_t>(i)):At(keys,i);
   // Deferred construction maps mutable keys through the SAME graph before
   // first insertion; no marked child is deleted or recreated to change keys.
   if(type==1&&!deferData)Need(itemKey.m_Kind!=VALUE_ARRAY&&itemKey.m_Kind!=VALUE_OBJECT);
   auto item=call(type==2?"ds_list_find_value":"ds_map_find_value",{source,itemKey});const auto marker=Marker(type,source,itemKey);
   containers[index].items.push_back({itemKey,item,marker});auto ownedItem=marker?Ds(item,marker,depth+1):Data(item,depth+1);
   if(!deferData){if(type==2){call("ds_list_add",{created,ownedItem});if(marker)call(marker==2?"ds_list_mark_as_list":"ds_list_mark_as_map",{created,RValue(static_cast<std::int64_t>(i))});}
    else call(marker==2?"ds_map_add_list":marker==1?"ds_map_add_map":"ds_map_add",{created,itemKey,ownedItem});}
  }
  containers[index].active=false;return RememberTyped(source,created);
 }
 bool CopiedValue(const RValue& source,const RValue& actual,unsigned marker=0){
  if(marker){const auto found=dsMemo.find(Key(marker,source));if(found==dsMemo.end())return false;return Image(actual)==Image(HandleLike(source,containers[found->second].owned));}
  if(mappedGraph&&(source.m_Kind==VALUE_ARRAY||source.m_Kind==VALUE_OBJECT))return Image(actual)==Image(mappedGraph(source));
  if(source.m_Kind==VALUE_ARRAY){const auto found=arrayMemo.find(source.m_Pointer);return found!=arrayMemo.end()&&actual.m_Kind==VALUE_ARRAY&&actual.m_Pointer==arrays[found->second].owned.m_Pointer&&actual.m_Flags==source.m_Flags;}
  return Image(TypedResource(source))==Image(actual);
 }
 RValue TypedResource(const RValue& source){
  // Only exact tagged aliases of role-enrolled DS resources qualify.
  if(source.m_Kind!=VALUE_REF)return source;std::uint64_t bits=0;std::memcpy(&bits,&source,8);const auto found=typedDs.find(bits);
  return found!=typedDs.end()&&Image(found->second.source)==Image(source)?found->second.owned:source;
 }
 RValue MappedData(const RValue& source){
  return source.m_Kind==VALUE_ARRAY||source.m_Kind==VALUE_OBJECT?mappedGraph(source):TypedResource(source);
 }
 void RelinkData(){Need(mappedGraph!=nullptr);
  for(const auto& node:containers){Need(deferData&&Count(call(node.type==2?"ds_list_size":"ds_map_size",{node.owned}),16384)==0);
   for(const auto& item:node.items){auto value=item.marker?HandleLike(item.value,containers.at(dsMemo.at(Key(item.marker,item.value))).owned):MappedData(item.value);
    auto key=MappedData(item.key);
    if(node.type==2){call("ds_list_add",{node.owned,value});if(item.marker)call(item.marker==2?"ds_list_mark_as_list":"ds_list_mark_as_map",{node.owned,key});}
    else call(item.marker==2?"ds_map_add_list":item.marker==1?"ds_map_add_map":"ds_map_add",{node.owned,key,value});
   }
  }
 }

 void VerifyOwned(){result.stage="cold_copy_readback";
  for(const auto& node:arrays){Need(!arrayMemo.contains(node.owned.m_Pointer)&&ArraySize(node.owned)==node.children.size());
   for(std::size_t i=0;i<node.children.size();++i)Need(CopiedValue(node.children[i],At(node.owned,i)));}
  for(const auto& node:containers){Need(!dsMemo.contains(Key(node.type,node.owned))&&Flag(call("ds_exists",{node.owned,RValue(node.type)})));
   Need(Count(call(node.type==2?"ds_list_size":"ds_map_size",{node.owned}),16384)==node.items.size());
   for(const auto& item:node.items){const auto key=MappedData(item.key);Need(Marker(node.type,node.owned,key)==item.marker);
    Need(CopiedValue(item.value,call(node.type==2?"ds_list_find_value":"ds_map_find_value",{node.owned,key}),item.marker));}}
  result.coldCopiesDisjoint=true;result.coldCopiesMatched=true;
 }
 void VerifySources(){result.stage="cold_source_postflight";
  for(const auto& node:arrays){Need(ArraySize(node.source)==node.children.size(),Code::PrivateChanged);
   for(std::size_t i=0;i<node.children.size();++i)Need(Image(At(node.source,i))==Image(node.children[i]),Code::PrivateChanged);}
  for(const auto& node:containers){Need(Flag(call("ds_exists",{node.source,RValue(node.type)})),Code::PrivateChanged);
   Need(Count(call(node.type==2?"ds_list_size":"ds_map_size",{node.source}),16384)==node.items.size(),Code::PrivateChanged);
   for(const auto& item:node.items){Need(Marker(node.type,node.source,item.key)==item.marker,Code::PrivateChanged);
    Need(Image(call(node.type==2?"ds_list_find_value":"ds_map_find_value",{node.source,item.key}))==Image(item.value),Code::PrivateChanged);}}
 }
};
struct ColdResourcePolicy {const char* name;unsigned type;bool coldInput;};
// The fourteen Global entries from the existing resource catalogue are audited
// at this cold phase, not assumed live merely because a numeric ID exists.
// The catalogue's companies_list/cars_list are Self roots and are not Global
// seed inputs. humans' known allocation ends during normal Create. Only the
// two source-proved existing cold inputs are copied as DS allocations here.
constexpr ColdResourcePolicy ColdResources[]{
 {"player_inventory",1,false},{"saveglobalvars",2,false},{"savelocalvars",2,false},
 {"savearrayvars",2,false},{"window_message_reserve",2,false},{"logs",2,false},
 {"notific",2,false},{"notific2",2,false},{"houses",2,false},{"cars",2,false},
 {"art_collection",2,false},{"humans",2,false},{"news",2,false},
 {"saveglobalvars_defaults",1,false},{"achiv_queue",2,true},{"chart_global_config",1,true}
};
}
struct NativeFieldContext::Impl {
 using Lookup=RValue*(*)(YYObjectBase*,int);
 YYTKInterface* engine=nullptr;AurieModule* module=nullptr;bool steam=false,opted=false,attempted=false,enabled=false,invoking=false,failed=false;DWORD thread=0;Callbacks callbacks;
 std::atomic<DWORD> installer{0};std::atomic<unsigned> calls{0};std::atomic<bool> retained{false},active{false};
 std::array<std::atomic<Lookup>,3> originals{};HANDLE ready=nullptr;detail::Lifetime lifetime;
 std::array<std::array<unsigned char,16>,3> leaves{};std::array<std::array<unsigned char,32>,3> trampolines{};
 detail::Scope scope;std::array<RValue*,9> owned{};std::array<unsigned,3> counts{};unsigned fieldMask=0;bool scopeFault=false;const char* stage="disabled";
 YYObjectBase* registry=nullptr;std::array<RValue*,9> registryCells{};
 // Engine-thread runtime ownership. The preparation Context and its captured
 // stack services never escape ProbeCreateAtTitle. Keepers are genuine native
 // instances quarantined by the existing root lifecycle owner.
 struct RetainedActor {
  using State=std::array<std::uint32_t,18>;using StateCopy=void(*)(void*);
  Impl* owner=nullptr;CInstance* keeper=nullptr;CInstance* controller=nullptr;
  YYObjectBase* global=nullptr;std::int64_t keeperId=-1,id=-1;
  void* volatile* primary=nullptr;void* volatile* exposed=nullptr;
  StateCopy copy=nullptr,restore=nullptr;State rng{};unsigned char* coefficient=nullptr;std::uint32_t factor=0;
  RValue*(*wrap)(RValue*,YYObjectBase*)=nullptr;
  RValue*(*arrayEntry)(void*,int)=nullptr;
  std::unique_ptr<runtimestatics::RuntimeContext> statics;
  hostopening::RetainedOpeningSpec specification;
  hostopening::NativeHostOpening* opening=nullptr;
  std::array<RValue,5> fields;double carCount=0;bool sealed=false,faulted=false;
  bool constructed=false,finalized=false;
  int registryCount=0;void* registryTable=nullptr;void* registryCodeHead=nullptr;
  std::string rootKey;
  struct Timing {LONGLONG visit=0,roots=0,body=0,reads=0,writes=0;
   std::uint64_t readCalls=0,writeCalls=0;unsigned publications=0;} timing;
  bool measuring=false;
  static LONGLONG Tick()noexcept{LARGE_INTEGER value{};QueryPerformanceCounter(&value);return value.QuadPart;}
  static double Milliseconds(LONGLONG ticks)noexcept{LARGE_INTEGER frequency{};QueryPerformanceFrequency(&frequency);
   return frequency.QuadPart>0?static_cast<double>(ticks)*1000.0/static_cast<double>(frequency.QuadPart):0;}
  struct Timer {LONGLONG& total;LONGLONG start;bool enabled;
   Timer(LONGLONG& counter,bool on):total(counter),start(on?Tick():0),enabled(on){}
   ~Timer(){if(enabled)total+=Tick()-start;}};
  bool Readable(const void* p,std::size_t n){if(!measuring)return Memory(p,n);
   Timer elapsed(timing.reads,true);++timing.readCalls;return Memory(p,n);}
  bool Writeable(const void* p,std::size_t n){if(!measuring)return Writable(p,n);
   Timer elapsed(timing.writes,true);++timing.writeCalls;return Writable(p,n);}
  RValue Call(const char* name,std::vector<RValue> args){
   Need(owner&&keeper&&GetCurrentThreadId()==owner->thread,Code::WrongThread);RValue result;
   Need(AurieSuccess(owner->engine->CallBuiltinEx(result,name,keeper,keeper,std::move(args))),Code::NativeCallFailed);return result;
  }
  bool Validate(){
   if(!owner||faulted||!owner->Approved()||!owner->Owns()||GetCurrentThreadId()!=owner->thread
     ||!keeper||!controller||!global||owner->ObservedId(keeper)!=keeperId||owner->ObservedId(controller)!=id)return false;
   const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
   int count=0;void* table=nullptr;void* head=nullptr;
   std::memcpy(&count,base+(owner->steam?0x35a7310u:0x3563290u),4);
   std::memcpy(&table,base+(owner->steam?0x35a7330u:0x35632b0u),8);
   std::memcpy(&head,base+(owner->steam?0x3593550u:0x354f4d0u),8);
   return registryCount>0&&count==registryCount&&table==registryTable&&head==registryCodeHead;
  }
  void RecordRegistry(){const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
   std::memcpy(&registryCount,base+(owner->steam?0x35a7310u:0x3563290u),4);
   std::memcpy(&registryTable,base+(owner->steam?0x35a7330u:0x35632b0u),8);
   std::memcpy(&registryCodeHead,base+(owner->steam?0x3593550u:0x354f4d0u),8);
  }
  void RefreshRoots(const std::vector<YYObjectBase*>& targets){
   Timer elapsed(timing.roots,measuring);if(measuring)++timing.publications;
   Need(Validate()&&wrap&&arrayEntry&&targets.size()<131072,Code::BindingChanged);
   const auto length=targets.size()+1;auto roots=Call("array_create",{RValue(static_cast<double>(length)),RValue(0.0)});
   std::size_t actualLength=0;RValue *first=nullptr,*last=nullptr;
   Need(roots.m_Kind==VALUE_ARRAY&&roots.m_Pointer&&Memory(roots.m_Pointer,16));
   void* const freshBacking=roots.m_Pointer;
   Need(AurieSuccess(owner->engine->GetArraySize(roots,actualLength))&&actualLength==length);
   // Complete all SDK/builtin calls BEFORE acquiring the final backing span.
   // GetArrayEntry itself repeats a length query; never call it per cell.
   Need(AurieSuccess(owner->engine->GetArrayEntry(roots,0,first))
     &&AurieSuccess(owner->engine->GetArrayEntry(roots,length-1,last)));
   Need(roots.m_Kind==VALUE_ARRAY&&roots.m_Pointer==freshBacking&&Memory(freshBacking,16));
   Need(arrayEntry(freshBacking,0)==first&&arrayEntry(freshBacking,static_cast<int>(length-1))==last);
   void* elements=nullptr;std::memcpy(&elements,static_cast<unsigned char*>(freshBacking)+8,8);Need(elements==first);
   const auto start=reinterpret_cast<std::uintptr_t>(first),end=reinterpret_cast<std::uintptr_t>(last);
   Need(start&&length<=SIZE_MAX/sizeof(RValue)&&start<=UINTPTR_MAX-length*sizeof(RValue)
     &&end==start+(length-1)*sizeof(RValue)&&Writable(first,length*sizeof(RValue)));
   for(std::size_t i=0;i<length;++i){std::array<std::uint64_t,2> bits{};std::memcpy(bits.data(),first+i,sizeof(RValue));
    Need(bits[0]==0&&bits[1]==0);if(i<targets.size())Need(targets[i]);}
   // Preserve the original SDK COPY_RValue object path and its native GC
   // write barrier. The object_value leaf alone does not perform that barrier.
   // OBJECT copies cannot COW/resize this fresh array's backing. No array-size,
   // array-entry or game builtin calls occur while the span is being filled.
   for(std::size_t i=0;i<length;++i){RValue value;
    wrap(&value,i==targets.size()?reinterpret_cast<YYObjectBase*>(controller):targets[i]);first[i]=value;}
   for(std::size_t i=0;i<length;++i)Need(first[i].m_Kind==VALUE_OBJECT&&first[i].m_Flags==0
     &&first[i].m_Pointer==(i==targets.size()?reinterpret_cast<YYObjectBase*>(controller):targets[i]));
   std::memcpy(&elements,static_cast<unsigned char*>(freshBacking)+8,8);Need(elements==first&&roots.m_Pointer==freshBacking);
   Call("variable_instance_set",{RValue(keeperId),RValue(rootKey),roots});
   int slot=-1;Need(AurieSuccess(owner->engine->GetVariableSlot(Object(keeper),rootKey.c_str(),slot))&&slot>=0);
   auto* cell=owner->originals[2].load(std::memory_order_acquire)(reinterpret_cast<YYObjectBase*>(keeper),slot);
   Need(Memory(cell,sizeof(*cell))&&cell->m_Kind==VALUE_ARRAY&&cell->m_Pointer==roots.m_Pointer);
  }
  RValue GlobalField(const char* name){return Call("variable_global_get",{RValue(name)});}
  void RecordFields(){unsigned i=0;for(const char* name:{"myname","birthday_month","birthday_day","money","dolg"})fields[i++]=GlobalField(name);
   carCount=Call("ds_list_size",{GlobalField("cars")}).ToDouble();}
  bool MatchFields(){unsigned i=0;for(const char* name:{"myname","birthday_month","birthday_day","money","dolg"}){
    const auto actual=GlobalField(name);const auto& expected=fields[i++];
    if(actual.m_Kind==VALUE_STRING){if(expected.m_Kind!=VALUE_STRING||actual.ToString()!=expected.ToString())return false;}
    else if(Image(actual)!=Image(expected))return false;}
   return Call("ds_list_size",{GlobalField("cars")}).ToDouble()==carCount;}
  template<class Body>void InScope(Body&& body){
   timing=Timing{};measuring=true;Timer elapsed(timing.visit,true);
   struct EndTiming{bool& active;~EndTiming(){active=false;}}endTiming{measuring};
   Need(sealed&&statics&&Validate()&&copy&&restore&&coefficient,Code::BindingChanged);
   State ambient{},after{};copy(ambient.data());Need(ambient[16]<16);std::uint32_t ambientFactor=0;std::memcpy(&ambientFactor,coefficient,4);
   void* world=*primary;Need(world&&*exposed==world&&world!=global,Code::BindingChanged);
   try{statics->Execute([&]{
     const auto exchange=[](void* volatile* slot,void* value)noexcept{return InterlockedExchangePointer(slot,value);};
     detail::GlobalAliasLease aliases(exchange,primary,exposed,world,global);
     std::memcpy(coefficient,&factor,4);restore(rng.data());
     try{{Timer bodyTime(timing.body,true);body();}copy(rng.data());std::memcpy(&factor,coefficient,4);}
     catch(...){copy(rng.data());restore(ambient.data());std::memcpy(coefficient,&ambientFactor,4);throw;}
     restore(ambient.data());std::memcpy(coefficient,&ambientFactor,4);
    });
   }catch(...){restore(ambient.data());std::memcpy(coefficient,&ambientFactor,4);faulted=true;throw;}
   copy(after.data());Need(after==ambient&&*primary==world&&*exposed==world,Code::ScopeFault);
   std::uint32_t afterFactor=0;std::memcpy(&afterFactor,coefficient,4);Need(afterFactor==ambientFactor,Code::ScopeFault);
  }
  bool Visit(){bool matched=false;InScope([&]{matched=MatchFields();});return matched;}
 };
 std::vector<std::unique_ptr<RetainedActor>> retainedActors;
 bool retainedPreparation=false;unsigned retainedVisits=0;
 bool continuation=false;std::int64_t cursorId=-1;RValue cursorType;unsigned finalizerAlarmBaseline=0;
 unsigned activeActor=0;clientworld::Context retainedWorldContext;
 std::array<double,5> retainedHostPhase{};bool birthClockAttempted=false,birthClockBound=false;
 unsigned guestViewInitialSteps=0;
 std::optional<clientworld::Snapshot> retainedHostWorld;
 std::unique_ptr<clientworld::NativeClientWorld> retainedGuestMirror;
 std::unique_ptr<characterloanday::NativeCharacterLoanDay> retainedLoanDay;
 std::optional<characterloanday::HostDay> retainedLoanBaseline;
 std::optional<characterloanday::State> retainedHostLoanBefore;
 bool trustedClientExperiment=false,clientDayRunning=false,clientDayCompleted=false;
 RetainedAdvanceResult retainedGuestAdvance;
 static characterloanday::HostDay LoanDay(const clientworld::Snapshot& frame){
  characterloanday::HostDay day;day.world=frame.world;day.sequence=frame.sequence;day.economicRevision=frame.economicRevision;
  day.nativeDate=frame.clock.nativeDate;day.year=static_cast<int>(frame.clock.year);day.month=frame.clock.month;day.day=frame.clock.day;
  const auto civil=std::chrono::year(day.year)/std::chrono::month(day.month)/std::chrono::day(day.day);Need(civil.ok());
  day.unixDay=std::chrono::sys_days(civil).time_since_epoch().count();return day;
 }
 static std::string LoanFailure(const characterloanday::Result& result){
  return std::string(characterloanday::Name(result.code))+":"+result.stage+":field="+result.fieldName
   +":kind="+std::to_string(result.nativeKind)+":row="+std::to_string(result.rowIndex);
 }
 struct OpeningData {
  enum class Kind {Scalar,Array,Object};Kind kind=Kind::Scalar;
  RValueType native=VALUE_UNDEFINED;std::uint64_t bits=0;std::string text;
  std::vector<OpeningData> items;std::vector<std::pair<std::string,OpeningData>> fields;
  bool operator==(const OpeningData&)const=default;
 };
 std::vector<std::pair<std::string,OpeningData>> retainedOpeningWorld;
 static constexpr const char* OpeningNames[]{"chart_pre_events","mikkei_members","mikkei_prev","mikkei_divisor","mikkei_level","bankprocent","bank_rate_base","bonds_mkt_ema"};
 std::size_t DataSize(RValue& value,std::size_t max){std::size_t n=0;
  Need(value.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(value,n))&&n<=max,Code::BindingChanged);return n;}
 RValue DataEntry(RValue& value,std::size_t i){RValue* entry=nullptr;
  Need(AurieSuccess(engine->GetArrayEntry(value,i,entry))&&Memory(entry,sizeof(*entry)),Code::BindingChanged);return *entry;}
 OpeningData DataScalar(RetainedActor& actor,const RValue& value,bool text){OpeningData data;data.native=value.m_Kind;
  if(text){Need(value.m_Kind==VALUE_STRING);data.text=value.ToString();Need(data.text.size()<=16384&&data.text.find('\0')==std::string::npos);
   Need(actor.Call("string_byte_length",{value}).ToDouble()==static_cast<double>(data.text.size()));}
  else{Need(Numeric(value));std::memcpy(&data.bits,&value,8);if(value.m_Kind==VALUE_INT32)data.bits&=0xffffffffULL;}return data;}
 std::vector<std::string> DataFields(RetainedActor& actor,const RValue& value){
  Need(value.m_Kind==VALUE_OBJECT&&Flag(actor.Call("is_struct",{value})));auto names=actor.Call("variable_struct_get_names",{value});
  const auto n=DataSize(names,8);std::vector<std::string> result;for(std::size_t i=0;i<n;++i){auto name=DataEntry(names,i);
   Need(name.m_Kind==VALUE_STRING);result.push_back(name.ToString());}std::sort(result.begin(),result.end());return result;
 }
 OpeningData CaptureOpeningField(RetainedActor& actor,const char* name,const RValue& value){
  if(std::strcmp(name,"mikkei_members")==0)return DataScalar(actor,value,true);
  if(std::strcmp(name,"mikkei_divisor")==0||std::strcmp(name,"mikkei_level")==0
   ||std::strcmp(name,"bankprocent")==0||std::strcmp(name,"bank_rate_base")==0||std::strcmp(name,"bonds_mkt_ema")==0){auto result=DataScalar(actor,value,false);
   if(std::strcmp(name,"mikkei_divisor")==0)Need(value.ToDouble()>0);return result;}
  OpeningData result;
  if(std::strcmp(name,"mikkei_prev")==0){result.kind=OpeningData::Kind::Object;
   Need(DataFields(actor,value)==std::vector<std::string>({"names","prices","slots"}));std::size_t length=31;
   for(const char* key:{"slots","names","prices"}){auto list=actor.Call("variable_struct_get",{value,RValue(key)});const auto n=DataSize(list,30);
    if(length==31)length=n;else Need(length==n);OpeningData row;row.kind=OpeningData::Kind::Array;
    for(std::size_t i=0;i<n;++i){const auto entry=DataEntry(list,i);row.items.push_back(DataScalar(actor,entry,std::strcmp(key,"names")==0));
     if(std::strcmp(key,"slots")==0)Need(entry.ToDouble()>=0&&entry.ToDouble()<30&&std::floor(entry.ToDouble())==entry.ToDouble());
     if(std::strcmp(key,"prices")==0)Need(entry.ToDouble()>=0);}
    result.fields.emplace_back(key,std::move(row));}return result;
  }
  Need(std::strcmp(name,"chart_pre_events")==0);result.kind=OpeningData::Kind::Array;auto outer=value;const auto n=DataSize(outer,30);std::size_t total=0;
  for(std::size_t slot=0;slot<n;++slot){auto events=DataEntry(outer,slot);const auto count=DataSize(events,512);Need((total+=count)<=8192);
   OpeningData row;row.kind=OpeningData::Kind::Array;
   for(std::size_t i=0;i<count;++i){const auto event=DataEntry(events,i);
    Need(DataFields(actor,event)==std::vector<std::string>({"days","depth","kind","points","start"}));OpeningData item;item.kind=OpeningData::Kind::Object;
    for(const char* key:{"kind","start","depth","days","points"}){const auto field=actor.Call("variable_struct_get",{event,RValue(key)});
     auto scalar=DataScalar(actor,field,std::strcmp(key,"kind")==0);
     if(std::strcmp(key,"kind")==0)Need(scalar.text=="loss"||scalar.text=="luck"||scalar.text=="hot");item.fields.emplace_back(key,std::move(scalar));}
    row.items.push_back(std::move(item));}result.items.push_back(std::move(row));}return result;
 }
 void CaptureRetainedOpeningWorld(RetainedActor& actor){retainedOpeningWorld.clear();
  for(const auto* name:OpeningNames)retainedOpeningWorld.emplace_back(name,CaptureOpeningField(actor,name,actor.GlobalField(name)));
  Need(retainedHostWorld&&retainedOpeningWorld[0].second.items.size()>=retainedHostWorld->companies.size());
 }
 void BuildOpeningData(RetainedActor& actor,const OpeningData& data,const std::function<void(const RValue&)>& assign){
  if(data.kind==OpeningData::Kind::Scalar){RValue value;
   if(data.native==VALUE_STRING)value=RValue(data.text);else{value=RValue(0.0);std::memcpy(&value,&data.bits,8);value.m_Kind=data.native;}
   assign(value);return;}
  auto value=data.kind==OpeningData::Kind::Array?actor.Call("array_create",{RValue(static_cast<double>(data.items.size())),RValue(0.0)})
   :actor.Call("json_parse",{RValue("{}")});
  // Publish the native parent edge before allocating descendants. SDK
  // assignments preserve the original native object/array GC barriers.
  assign(value);
  if(data.kind==OpeningData::Kind::Array){Need(DataSize(value,8192)==data.items.size());
   for(std::size_t i=0;i<data.items.size();++i)BuildOpeningData(actor,data.items[i],[&](const RValue& child){RValue* cell=nullptr;
    Need(AurieSuccess(engine->GetArrayEntry(value,i,cell))&&Memory(cell,sizeof(*cell)));*cell=child;});
  }else{Need(value.m_Kind==VALUE_OBJECT&&Flag(actor.Call("is_struct",{value})));
   for(const auto& [key,child]:data.fields)BuildOpeningData(actor,child,[&](const RValue& built){actor.Call("variable_struct_set",{value,RValue(key),built});});}
 }
 void ApplyRetainedOpeningWorld(RetainedActor& actor){
  const auto count=retainedOpeningWorld.size();Need(count==std::size(OpeningNames));
  auto roots=actor.Call("array_create",{RValue(static_cast<double>(count*2)),RValue(0.0)});
  constexpr const char* anchor="__stonksmp_opening_world_import";
  actor.Call("variable_instance_set",{RValue(actor.keeperId),RValue(anchor),roots});
  const auto store=[&](std::size_t i,const RValue& value){RValue* cell=nullptr;Need(AurieSuccess(engine->GetArrayEntry(roots,i,cell))&&Memory(cell,sizeof(*cell)));*cell=value;};
  std::vector<RValue> before;for(std::size_t i=0;i<count;++i){before.push_back(actor.GlobalField(retainedOpeningWorld[i].first.c_str()));store(count+i,before.back());
   BuildOpeningData(actor,retainedOpeningWorld[i].second,[&](const RValue& value){store(i,value);});}
  std::size_t writesAttempted=0;
  try{for(std::size_t i=0;i<count;++i)Need(Image(actor.GlobalField(retainedOpeningWorld[i].first.c_str()))==Image(before[i]),Code::PrivateChanged);
   for(std::size_t i=0;i<count;++i){++writesAttempted;actor.Call("variable_global_set",{RValue(retainedOpeningWorld[i].first),DataEntry(roots,i)});}
   for(const auto& [name,data]:retainedOpeningWorld)Need(CaptureOpeningField(actor,name.c_str(),actor.GlobalField(name.c_str()))==data,Code::PrivateChanged);
  }catch(...){for(std::size_t i=writesAttempted;i>0;--i)actor.Call("variable_global_set",{RValue(retainedOpeningWorld[i-1].first),before[i-1]});
   for(std::size_t i=0;i<writesAttempted;++i)Need(Image(actor.GlobalField(retainedOpeningWorld[i].first.c_str()))==Image(before[i]),Code::ScopeFault);throw;}
  actor.Call("variable_instance_set",{RValue(actor.keeperId),RValue(anchor),RValue()});
 }
 RetainedAdvanceResult advancement;
 RetainedAdvanceResult retainedHostAdvance;
 std::vector<Cell> initialMarket;
 std::vector<Cell> ReadRetainedMarket(RetainedActor& actor){std::vector<Cell> values;
  for(const char* name:{"rynochek","trend","cpi_rate"}){auto value=actor.GlobalField(name);Need(Numeric(value));values.push_back(Image(value));}
  const auto countValue=actor.GlobalField("numberofcompany");Need(Numeric(countValue));const auto count=countValue.ToDouble();Need(count>=1&&count<=30&&std::floor(count)==count);
  auto prices=actor.GlobalField("company_stockprice");std::size_t n=0;Need(AurieSuccess(engine->GetArraySize(prices,n))&&n>=count&&n<=30);
  for(std::size_t i=0;i<static_cast<std::size_t>(count);++i){RValue* entry=nullptr;Need(AurieSuccess(engine->GetArrayEntry(prices,i,entry))&&Memory(entry,sizeof(*entry))&&Numeric(*entry));values.push_back(Image(*entry));}return values;
 }
 bool Approved(){return callbacks.nativeBuildApproved&&callbacks.nativeBuildApproved();}
 bool Character(){return callbacks.nativeCharacterReady&&callbacks.nativeCharacterReady();}
 std::optional<retirement::Binding> Saved(){return callbacks.currentSavedHost?callbacks.currentSavedHost():std::nullopt;}
 bool Conflict(){return !callbacks.conflictingProbeConfigured||callbacks.conflictingProbeConfigured()||MmHookExists(module,AverageHookName)!=AURIE_OBJECT_NOT_FOUND||MmHookExists(module,"StonksMP.DetachedShortCosts.Get")!=AURIE_OBJECT_NOT_FOUND||MmHookExists(module,"StonksMP.DetachedShortCosts.Find")!=AURIE_OBJECT_NOT_FOUND||MmHookExists(module,"StonksMP.DetachedSelfDebt.Get")!=AURIE_OBJECT_NOT_FOUND||MmHookExists(module,"StonksMP.DetachedSelfDebt.GetL")!=AURIE_OBJECT_NOT_FOUND;}
 const Pin& HookPin(unsigned i)const{return Hooks[i];}
 bool Owns(){if(!lifetime.CanInvoke())return false;auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));for(unsigned i=0;i<3;++i){const auto fn=originals[i].load(std::memory_order_acquire);const auto* entry=base+Rva(HookPin(i),steam);if(MmHookExists(module,HookNames[i])!=AURIE_SUCCESS||reinterpret_cast<void*>(fn)!=MmGetHookTrampoline(module,HookNames[i])||!Memory(entry,leaves[i].size(),true)||!Memory(reinterpret_cast<void*>(fn),trampolines[i].size(),true)||std::memcmp(entry,leaves[i].data(),leaves[i].size())||std::memcmp(reinterpret_cast<void*>(fn),trampolines[i].data(),trampolines[i].size()))return false;}return true;}
 static RValue* Dispatch(unsigned hook,YYObjectBase* actual,int field,void* actualCaller){auto* s=static_cast<Impl*>(Owner.load(std::memory_order_acquire));if(!s||hook>=3)std::terminate();struct Call{Impl& s;explicit Call(Impl& p):s(p){++s.calls;}~Call(){--s.calls;}}call{*s};auto original=s->originals[hook].load(std::memory_order_acquire);
  if(!original){if(GetCurrentThreadId()==s->installer.load()||WaitForSingleObject(s->ready,INFINITE)!=WAIT_OBJECT_0)std::terminate();original=s->originals[hook].load(std::memory_order_acquire);if(!original)std::terminate();}
  const auto caller=reinterpret_cast<std::uintptr_t>(actualCaller);const auto kind=static_cast<detail::Lookup>(hook);
  const bool scoped=GetCurrentThreadId()==s->thread&&s->active.load(std::memory_order_acquire);const auto selected=scoped?detail::Select(s->scope,kind,reinterpret_cast<std::uintptr_t>(actual),caller,GetCurrentThreadId(),field):-1;
  if(scoped&&selected<0&&detail::ExpectedCaller(s->scope,kind,caller))s->scopeFault=true;
  return detail::RouteValue(selected,[&]{return original(actual,field);},[&](unsigned i){auto* result=s->owned[i];if(!result)std::terminate();++s->counts[hook];s->fieldMask|=1u<<i;
   if(s->registry){
    // The same pinned native lookup executes on an engine-owned struct.
    // Preparation verified this exact member address for all three lookups.
    // A mismatch faults this read-only experiment; return only owned storage.
    if(reinterpret_cast<std::uintptr_t>(actual)!=s->scope.global||!s->registryCells[i])std::terminate();
    auto* resolved=original(s->registry,field);if(resolved!=s->registryCells[i])s->scopeFault=true;
    return s->registryCells[i];
   }return result;});
 }
 __declspec(noinline) static RValue* Get(YYObjectBase* self,int field){return Dispatch(0,self,field,_ReturnAddress());}
 __declspec(noinline) static RValue* GetL(YYObjectBase* self,int field){return Dispatch(1,self,field,_ReturnAddress());}
 __declspec(noinline) static RValue* Find(YYObjectBase* self,int field){return Dispatch(2,self,field,_ReturnAddress());}
 void Pins(bool originalHooks){auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));Need(base,Code::WrongBuild);if(originalHooks){Need(Hash(base,Hooks[0],steam)&&Hash(base,Hooks[1],steam)&&Hash(base,Hooks[2],steam),Code::WrongBuild);}for(const auto& p:Scripts){Need(Hash(base,p,steam),Code::WrongBuild);void* raw=nullptr;Need(AurieSuccess(engine->GetNamedRoutinePointer(p.name,&raw)),Code::WrongBuild);const auto* script=static_cast<const CScript*>(raw);Need(Memory(script,sizeof(*script))&&ExactName(script->m_Name,p.name)&&Memory(script->m_Functions,sizeof(YYGMLFuncs))&&ExactName(script->m_Functions->m_Name,p.name)&&reinterpret_cast<const void*>(script->m_Functions->m_ScriptFunction)==base+Rva(p,steam),Code::WrongBuild);}
  for(const auto& p:Runtime)Need(Hash(base,p,steam),Code::WrongBuild);for(const auto& p:Builtins){Need(Hash(base,p,steam),Code::WrongBuild);void* actual=nullptr;Need(AurieSuccess(engine->GetNamedRoutinePointer(p.name,&actual))&&actual==base+Rva(p,steam),Code::WrongBuild);}}
 CInstance* Global(){CInstance* global=nullptr;Need(AurieSuccess(engine->GetGlobalInstance(&global))&&Memory(global,sizeof(void*)));const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));const auto* location=base+(steam?0x359e980:0x355a900);Need(Memory(location,sizeof(void*)));void* expected=nullptr;std::memcpy(&expected,location,sizeof(expected));Need(expected==global);void** table=nullptr;std::memcpy(&table,global,sizeof(table));Need(Memory(table,3*sizeof(*table))&&Memory(table[0],1,true)&&table[0]!=table[1]&&table[0]!=table[2]);Need(table[1]==base+Rva(Hooks[0],steam)&&table[2]==base+Rva(Hooks[1],steam),Code::WrongBuild);return global;}
 RValue Member(const RValue& key,const char* name){Need(Flag(engine->CallBuiltin("variable_instance_exists",{key,RValue(name)})));return engine->CallBuiltin("variable_instance_get",{key,RValue(name)});}
 std::int64_t ObservedId(CInstance* actual){Need(actual&&Memory(actual,sizeof(void*)));void** table=nullptr;std::memcpy(&table,actual,sizeof(table));auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));Need(reinterpret_cast<const void*>(table)==base+(steam?0x2be3c50:0x2bab510)&&Memory(table,3*sizeof(void*))&&table[1]==base+Rva(Hooks[0],steam)&&table[2]==base+Rva(Hooks[1],steam),Code::WrongBuild);RValue id;Need(AurieSuccess(engine->GetBuiltin("id",actual,NULL_INDEX,id)));return Identity(id);}
 CInstance* Control(std::int64_t expected,CInstance* observed){RValue key(expected);Need(Flag(engine->CallBuiltin("instance_exists",{key}))&&Identity(Member(key,"id"))==expected);auto type=engine->CallBuiltin("asset_get_index",{RValue("o_control")});auto count=engine->CallBuiltin("instance_number",{type});Need(Numeric(count)&&count.ToDouble()==1);auto found=engine->CallBuiltin("instance_find",{type,RValue(0.0)});Need(Identity(Member(found,"id"))==expected&&Identity(Member(key,"object_index"))==Identity(type));auto onlyload=Member(key,"onlyload");Need(Numeric(onlyload)&&onlyload.ToDouble()<0);Need(ObservedId(observed)==expected);return observed;}
 CInstance* Title(std::int64_t expected,CInstance* observed){
  Need(!Character()&&!Saved());auto actor=engine->CallBuiltin("asset_get_index",{RValue("o_control")});auto count=engine->CallBuiltin("instance_number",{actor});Need(Numeric(count)&&count.ToDouble()==0);
  RValue key(expected);Need(Flag(engine->CallBuiltin("instance_exists",{key}))&&ObservedId(observed)==expected&&Identity(Member(key,"id"))==expected);
  auto type=engine->CallBuiltin("asset_get_index",{RValue("o_pc_menu")});auto menus=engine->CallBuiltin("instance_number",{type});Need(Numeric(menus)&&menus.ToDouble()==1&&Identity(Member(key,"object_index"))==Identity(type));
  auto found=engine->CallBuiltin("instance_find",{type,RValue(0.0)});Need(Identity(Member(found,"id"))==expected);return observed;
 }
 FieldImage Field(CInstance* owner,const RValue& key,const char* name,bool global){FieldImage out;out.present=Flag(global?engine->CallBuiltin("variable_global_exists",{RValue(name)}):engine->CallBuiltin("variable_instance_exists",{key,RValue(name)}));if(!out.present)return out;auto object=Object(owner);RValue* cell=nullptr;Need(AurieSuccess(engine->GetInstanceMember(object,name,cell))&&Memory(cell,sizeof(*cell)));out.identity=cell;out.value=Image(*cell);return out;}
 void Publish(unsigned i,void* trampoline){const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));const auto replacement=i==0?reinterpret_cast<void*>(Get):i==1?reinterpret_cast<void*>(GetL):reinterpret_cast<void*>(Find);if(Memory(trampoline,1,true)&&trampoline!=base+Rva(HookPin(i),steam)&&trampoline!=replacement){originals[i].store(reinterpret_cast<Lookup>(trampoline),std::memory_order_release);lifetime.published|=1u<<i;}}
};
NativeFieldContext::NativeFieldContext(YYTKInterface* e,AurieModule* m,bool steam,Callbacks callbacks,bool opted):impl_(std::make_unique<Impl>()){impl_->engine=e;impl_->module=m;impl_->steam=steam;impl_->callbacks=std::move(callbacks);impl_->opted=opted;}
NativeFieldContext::~NativeFieldContext(){if(impl_&&impl_->lifetime.patchAttempted){impl_->active.store(false);impl_.release();}else if(impl_&&impl_->ready)CloseHandle(impl_->ready);}
bool NativeFieldContext::BindEngineThread(DWORD thread)noexcept{auto& s=*impl_;if(!s.engine||!thread||GetCurrentThreadId()!=thread||s.attempted||(s.thread&&s.thread!=thread))return false;s.thread=thread;return true;}
bool NativeFieldContext::Install()noexcept{auto& s=*impl_;if(!s.opted)return false;if(s.enabled)return s.thread==GetCurrentThreadId();if(s.attempted||!s.thread||s.thread!=GetCurrentThreadId()||!s.engine||!s.module||s.calls.load())return false;s.attempted=true;
 try{s.stage="cold_install_preflight";Need(s.Approved(),Code::WrongBuild);Need(!s.Character());Need(!s.Saved());Need(!s.Conflict(),Code::Conflict);s.Pins(true);s.Global();for(const auto* name:HookNames)Need(MmHookExists(s.module,name)==AURIE_OBJECT_NOT_FOUND,Code::Conflict);s.ready=CreateEventW(nullptr,TRUE,FALSE,nullptr);Need(s.ready);void* expected=nullptr;Need(Owner.compare_exchange_strong(expected,&s),Code::Conflict);s.installer.store(s.thread);s.retained.store(true);s.lifetime.patchAttempted=true;
  // From here, Aurie/kernel/crypto ONLY: no GameMaker call before all three
  // forwarding trampolines are published. Root's unload veto already holds.
  auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));for(unsigned i=0;i<3;++i){void* trampoline=nullptr;const auto replacement=i==0?reinterpret_cast<void*>(Impl::Get):i==1?reinterpret_cast<void*>(Impl::GetL):reinterpret_cast<void*>(Impl::Find);const auto status=MmCreateHook(s.module,HookNames[i],base+Rva(s.HookPin(i),s.steam),replacement,&trampoline);if(!trampoline)trampoline=MmGetHookTrampoline(s.module,HookNames[i]);s.Publish(i,trampoline);if(AurieSuccess(MmHookExists(s.module,HookNames[i])))s.lifetime.installed|=1u<<i;Need(AurieSuccess(status)&&(s.lifetime.installed&(1u<<i))&&(s.lifetime.published&(1u<<i))&&trampoline==MmGetHookTrampoline(s.module,HookNames[i]));Need(!Hash(base,s.HookPin(i),s.steam),Code::WrongBuild);Need(Memory(base+Rva(s.HookPin(i),s.steam),s.leaves[i].size(),true)&&Memory(trampoline,s.trampolines[i].size(),true));std::memcpy(s.leaves[i].data(),base+Rva(s.HookPin(i),s.steam),s.leaves[i].size());std::memcpy(s.trampolines[i].data(),trampoline,s.trampolines[i].size());}
  Need(s.Owns(),Code::WrongBuild);s.enabled=true;SetEvent(s.ready);s.installer.store(0);s.stage="installed_forward_only";return true;
 }catch(...){s.enabled=false;if(s.lifetime.patchAttempted){for(unsigned i=0;i<3;++i)if(!s.originals[i].load())s.Publish(i,MmGetHookTrampoline(s.module,HookNames[i]));SetEvent(s.ready);s.installer.store(0);s.stage="partial_install_restart_required";}else{void* own=&s;Owner.compare_exchange_strong(own,nullptr);s.stage="install_rejected";}return false;}}
Result NativeFieldContext::Invoke(Family family,CInstance* observed,std::span<const CellBinding> bindings,RValue& output,Routing routing)noexcept {
 Result out;auto& s=*impl_;out.stage=s.stage;if(!s.opted)return out;out.code=Code::Pending;
 if(!s.thread||s.thread!=GetCurrentThreadId()){out.code=Code::WrongThread;return out;}
 if(s.active.load()||s.invoking){out.code=Code::Reentrant;return out;}
 if(s.failed||!s.enabled||!s.lifetime.CanInvoke()){out.code=Code::Unsupported;return out;}
 const bool coldTitle=routing==Routing::OwnedRegistryAtTitle;
 if(routing!=Routing::OwnedCells&&((routing!=Routing::OwnedRegistry&&!coldTitle)||family!=Family::AverageRead)){out.code=Code::Unsupported;return out;}
 s.invoking=true;struct EndInvocation{bool& invoking;~EndInvocation(){invoking=false;}}endInvocation{s.invoking};s.counts={};s.fieldMask=0;s.scopeFault=false;
 try {
  out.stage="current_context";Need(s.Approved(),Code::WrongBuild);Need(!s.Conflict(),Code::Conflict);Need(s.Owns(),Code::WrongBuild);s.Pins(false);Need(s.calls.load()==0,Code::Reentrant);
  const auto& entry=Entry(family);const auto routes=Routes(family);Need(bindings.size()==detail::RequiredCount(family));
  std::optional<retirement::Binding> saved;
  if(family==Family::DebtDisplay){saved=s.Saved();if(!saved)return out;Need(retirement::detail::ValidBinding(*saved)&&saved->actor.host==saved->actor.player&&saved->connectionGeneration==0&&saved->edition==(s.steam?hostopening::Edition::Steam:hostopening::Edition::Gog));}
  else if(coldTitle)Need(!s.Character()&&!s.Saved());else Need(s.Character());
  if(!observed){out.stage="pending_observed_native_controller";return out;}
  const auto expected=saved?saved->controller:s.ObservedId(observed);auto* control=coldTitle?s.Title(expected,observed):s.Control(expected,observed);auto* global=s.Global();Need(global!=control);RValue key(expected);auto& engine=*s.engine;
  FieldImage dateBefore;if(!coldTitle){dateBefore=s.Field(control,key,"mydatetime",false);Need(dateBefore.present&&Numeric(*static_cast<RValue*>(dateBefore.identity)));}
  Need(Writable(&output,sizeof(output))&&output.m_Kind==VALUE_UNDEFINED);
  std::array<RValue*,9> owned{};std::array<FieldImage,9> before{};std::array<std::optional<ArrayImage>,9> realArrays{},ownedArrays{};std::array<Cell,9> ownedImages{};std::array<int,9> ids{};ids.fill(-1);
  out.stage="external_owned_cells";
  for(const auto& binding:bindings){const auto i=static_cast<unsigned>(binding.field);Need(i<9&&detail::Required(family,i)&&!owned[i]&&binding.ownedCell&&binding.ownedCell!=&output&&Writable(binding.ownedCell,sizeof(RValue)));owned[i]=binding.ownedCell;for(unsigned j=0;j<9;++j)if(j!=i)Need(owned[j]!=owned[i]);}
  const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
  out.stage="real_field_presence_and_metadata";
  for(unsigned i=0;i<9;++i)if(detail::Required(family,i)) {
   Need(owned[i]);const auto metadata=s.steam?Fields[i].steam:Fields[i].gog;Need(Memory(base+metadata,sizeof(int)));std::memcpy(&ids[i],base+metadata,sizeof(int));Need(ids[i]>=0);for(unsigned j=0;j<i;++j)if(ids[j]>=0)Need(ids[i]!=ids[j]);
   before[i]=s.Field(detail::Self(i)?control:global,key,Fields[i].name,!detail::Self(i));if(!detail::Self(i)&&!coldTitle)Need(before[i].present);
   if(before[i].present){auto object=Object(detail::Self(i)?control:global);int slot=-1;Need(AurieSuccess(engine.GetVariableSlot(object,Fields[i].name,slot))&&slot==ids[i]);auto* real=static_cast<RValue*>(before[i].identity);for(auto* cell:owned)if(cell)Need(cell!=real);Need(&output!=real);
    if(i<4){if(coldTitle&&real->m_Kind!=VALUE_ARRAY)Need(Numeric(*real)||real->m_Kind==VALUE_UNDEFINED);else{NumericArray(engine,*real,false);realArrays[i]=Array(engine,*real);}}else if(i==5)realArrays[i]=Array(engine,*real);else Need(Numeric(*real)||real->m_Kind==VALUE_UNDEFINED);
   }
   if(i<4){NumericArray(engine,*owned[i],family==Family::ShortCostsReset);ownedArrays[i]=Array(engine,*owned[i]);}
   else if(i==5){ownedArrays[i]=Array(engine,*owned[i]);Need(ownedArrays[i]->identity&&ownedArrays[i]->cells.empty());}
   else {Need((owned[i]->m_Kind==VALUE_REAL&&Numeric(*owned[i]))||(i>=6&&owned[i]->m_Kind==VALUE_UNDEFINED));if(i==4)Need(owned[i]->m_Real>=0.0);ownedImages[i]=Image(*owned[i]);}
  }
  out.stage="array_backing_and_cell_aliases";
  for(unsigned i=0;i<9;++i)if(ownedArrays[i]) {
   for(unsigned j=0;j<9;++j){if(realArrays[j])Need(ownedArrays[i]->identity!=realArrays[j]->identity);if(i!=j&&ownedArrays[j])Need(ownedArrays[i]->identity!=ownedArrays[j]->identity);}
   for(unsigned n=0;n<ownedArrays[i]->cells.size();++n){RValue* cell=nullptr;Need(AurieSuccess(engine.GetArrayEntry(*owned[i],n,cell)));Need(cell!=&output);for(auto* top:owned)if(top)Need(cell!=top);}
  }
  for(unsigned i=0;i<9;++i)if(realArrays[i])for(unsigned n=0;n<realArrays[i]->cells.size();++n){RValue* cell=nullptr;Need(AurieSuccess(engine.GetArrayEntry(*static_cast<RValue*>(before[i].identity),n,cell)));Need(cell!=&output);for(auto* top:owned)if(top)Need(cell!=top);}
  RValue registryValue;YYObjectBase* registry=nullptr;std::array<RValue*,9> registryCells{};
  if(routing==Routing::OwnedRegistry||coldTitle){
   out.stage="owned_registry_create";const auto& runner=engine.GetRunnerInterface();Need(runner.StructCreate!=nullptr);
   runner.StructCreate(&registryValue);Need(registryValue.m_Kind==VALUE_OBJECT&&registryValue.m_Pointer&&Flag(engine.CallBuiltin("is_struct",{registryValue})));
   registry=static_cast<YYObjectBase*>(registryValue.m_Pointer);Need(registry!=reinterpret_cast<YYObjectBase*>(global)&&registry!=reinterpret_cast<YYObjectBase*>(control)&&Memory(registry,sizeof(void*)));
   for(unsigned i=0;i<2;++i){
    out.stage="owned_registry_member";engine.CallBuiltin("variable_struct_set",{registryValue,RValue(Fields[i].name),*owned[i]});
    out.stage="owned_registry_slot";int slot=-1;const auto slotStatus=engine.GetVariableSlot(registryValue,Fields[i].name,slot);out.registryExpectedSlot=ids[i];out.registryActualSlot=slot;Need(AurieSuccess(slotStatus)&&slot==ids[i]);
    out.stage="owned_registry_cell";
    Need(AurieSuccess(engine.GetInstanceMember(registryValue,Fields[i].name,registryCells[i]))&&Memory(registryCells[i],sizeof(RValue)));
    Need(registryCells[i]!=owned[i]&&registryCells[i]!=before[i].identity&&registryCells[i]!=&output&&Array(engine,*registryCells[i])==*ownedArrays[i]);
    out.stage="owned_registry_native_lookup";
    for(unsigned hook=0;hook<3;++hook){const auto lookup=s.originals[hook].load(std::memory_order_acquire);Need(lookup&&lookup(registry,ids[i])==registryCells[i]);}
   }
   out.ownedRegistryChecked=true;
  }
  s.scope={};s.scope.global=reinterpret_cast<std::uintptr_t>(global);s.scope.self=reinterpret_cast<std::uintptr_t>(control);s.scope.thread=s.thread;s.scope.depth=1;s.scope.active=true;s.scope.fields=ids;s.scope.routeCount=static_cast<unsigned>(routes.size());
  for(unsigned i=0;i<routes.size();++i){const auto& r=routes[i];s.scope.routes[i]={r.hook,r.field,reinterpret_cast<std::uintptr_t>(base+(s.steam?r.steam:r.gog))};}
  Need(detail::Valid(s.scope),Code::ScopeFault);s.owned=owned;s.counts={};s.fieldMask=0;s.scopeFault=false;s.registry=registry;s.registryCells=registryCells;
  {struct Lease{Impl& s;explicit Lease(Impl& state):s(state){s.active.store(true,std::memory_order_release);}~Lease(){s.active.store(false,std::memory_order_release);s.scope.active=false;s.scope.depth=0;s.owned.fill(nullptr);s.registry=nullptr;s.registryCells.fill(nullptr);}}lease{s};
   out.stage="enrolled_original";++out.originalCalls;out.ownedRegistryUsed=registry!=nullptr;
   const auto status=family==Family::DebtDisplay?engine.CallGameScriptEx(output,entry.name,control,control,{}):engine.CallGameScriptEx(output,entry.name,global,global,{RValue(0.0)});
   Need(AurieSuccess(status),Code::NativeCallFailed);
  }
  out.stage="owned_result_and_routes";
  const std::array<unsigned,3> expectedCounts=family==Family::AverageRead?std::array<unsigned,3>{0,0,2}:family==Family::ShortCostsReset?std::array<unsigned,3>{2,0,1}:std::array<unsigned,3>{detail::EmptyLoansDebt(owned[4]->m_Real).getCount,3,0};
  const unsigned expectedMask=family==Family::AverageRead?3u:family==Family::ShortCostsReset?12u:496u;
  Need(!s.scopeFault&&s.counts==expectedCounts&&s.fieldMask==expectedMask,Code::ScopeFault);
  if(family==Family::AverageRead){Need(output.m_Kind==VALUE_REAL&&Numeric(output),Code::ScopeFault);for(unsigned i=0;i<2;++i)Need(Array(engine,*owned[i])==*ownedArrays[i],Code::ScopeFault);}
  else if(family==Family::ShortCostsReset){Need(output.m_Kind==VALUE_UNDEFINED,Code::ScopeFault);auto after=Array(engine,*owned[2]);auto expectedArray=*ownedArrays[2];expectedArray.identity=after.identity;Need(after.cells.size()==30);expectedArray.cells[0]={0,VALUE_REAL,after.cells[0].flags};Need(after==expectedArray&&Array(engine,*owned[3])==*ownedArrays[3],Code::ScopeFault);for(const auto& real:realArrays)if(real)Need(after.identity!=real->identity);Need(after.identity!=owned[3]->m_Pointer);}
  else {Need(output.m_Kind==VALUE_UNDEFINED&&Image(*owned[4])==ownedImages[4]&&Array(engine,*owned[5])==*ownedArrays[5],Code::ScopeFault);Need(owned[6]->m_Kind==VALUE_REAL&&owned[6]->m_Real==owned[4]->m_Real&&owned[7]->m_Kind==VALUE_REAL&&owned[7]->m_Real==0.0&&owned[8]->m_Kind==VALUE_REAL&&owned[8]->m_Real==(detail::EmptyLoansDebt(owned[4]->m_Real).flag?1.0:0.0),Code::ScopeFault);}
  out.stage="current_context_and_real_parity";
  Need((coldTitle?s.Title(expected,observed):s.Control(expected,observed))==control&&s.Global()==global,Code::BindingChanged);
  if(saved)Need(s.Saved()==saved,Code::BindingChanged);else if(coldTitle)Need(!s.Character()&&!s.Saved(),Code::BindingChanged);else Need(s.Character(),Code::BindingChanged);
  for(unsigned i=0;i<9;++i)if(detail::Required(family,i)){Need(s.Field(detail::Self(i)?control:global,key,Fields[i].name,!detail::Self(i))==before[i],Code::PrivateChanged);if(realArrays[i])Need(Array(engine,*static_cast<RValue*>(before[i].identity))==*realArrays[i],Code::PrivateChanged);}
  if(!coldTitle)Need(s.Field(control,key,"mydatetime",false)==dateBefore,Code::PrivateChanged);out.realFieldsUnchanged=true;Need(s.Approved()&&!s.Conflict()&&s.Owns(),Code::BindingChanged);out.currentBindingUnchanged=true;out.code=Code::Completed;out.stage="complete";
 }catch(const Failure& failure){out.code=failure.code;}catch(...){out.code=Code::NativeCallFailed;}
 if(!s.active.load()){s.scope.active=false;s.scope.depth=0;s.owned.fill(nullptr);s.registry=nullptr;s.registryCells.fill(nullptr);}out.scopeClosed=!s.active.load()&&!s.scope.active&&!s.scope.depth&&!s.registry;for(const auto* cell:s.owned)out.scopeClosed=out.scopeClosed&&!cell;for(const auto* cell:s.registryCells)out.scopeClosed=out.scopeClosed&&!cell;
 out.getCalls=s.counts[0];out.getLCalls=s.counts[1];out.findCalls=s.counts[2];out.redirectedFieldMask=s.fieldMask;
 if(out.originalCalls&&out.code!=Code::Completed)s.failed=true;return out;
}
RngProbeResult NativeFieldContext::ProbeRngAtTitle(CInstance* observed)noexcept {
 RngProbeResult out;auto& s=*impl_;if(!s.opted)return out;
 if(!s.thread||s.thread!=GetCurrentThreadId()){out.code=Code::WrongThread;return out;}
 if(s.active.load()||s.invoking){out.code=Code::Reentrant;return out;}
 if(s.failed||!s.enabled||!s.lifetime.CanInvoke()){out.code=Code::Unsupported;return out;}
 s.invoking=true;struct End{bool& value;~End(){value=false;}}end{s.invoking};
 using State=std::array<std::uint32_t,18>;static_assert(sizeof(State)==72);
 using Copy=void(*)(void*);using Seed=std::uint32_t(*)(std::uint32_t);
 using Integer=double(*)(std::int64_t);using IntegerRange=double(*)(std::int64_t,std::int64_t);
 using RealRange=double(*)(double,double);
 State world{};Copy copy=nullptr,restore=nullptr;bool captured=false;
 try {
  out.code=Code::Pending;out.stage="rng_title_preflight";
  Need(s.Approved()&&!s.Conflict()&&s.Owns()&&s.calls.load()==0,Code::WrongBuild);s.Pins(false);
  auto* title=s.Title(s.ObservedId(observed),observed);auto* global=s.Global();
  const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
  for(const auto& pin:RngPins)Need(Hash(base,pin,s.steam),Code::WrongBuild);
  const auto address=[&](const char* name){for(const auto& pin:RngPins)if(!std::strcmp(pin.name,name))return base+Rva(pin,s.steam);throw Failure{Code::WrongBuild};};
  const auto coefficient=[&](){const auto* at=base+(s.steam?0x3415ec8:0x33d2ec8);Need(Memory(at,4));std::uint32_t value=0;std::memcpy(&value,at,4);return value;};
  const auto constant=[&](unsigned rva,double expected){double value=0;Need(Memory(base+rva,8));std::memcpy(&value,base+rva,8);Need(value==expected,Code::WrongBuild);};
  Need(coefficient()==0xda442d24u,Code::WrongBuild);
  constant(s.steam?0x2fac680:0x2f70148,1.0);constant(s.steam?0x2c781a0:0x2c3fa60,0x1p-32);
  copy=reinterpret_cast<Copy>(const_cast<unsigned char*>(address("state_copy")));
  restore=reinterpret_cast<Copy>(const_cast<unsigned char*>(address("state_restore")));
  const auto seed=reinterpret_cast<Seed>(const_cast<unsigned char*>(address("seed_current")));
  const auto integer=reinterpret_cast<Integer>(const_cast<unsigned char*>(address("irandom")));
  const auto range=reinterpret_cast<IntegerRange>(const_cast<unsigned char*>(address("irandom_range")));
  const auto real=reinterpret_cast<RealRange>(const_cast<unsigned char*>(address("random_range")));
  copy(world.data());Need(world[16]<16);captured=true;
  // No engine calls, allocation, event pumping or callbacks inside this lease.
  // Its destructor restores all72 native state bytes on ordinary C++ exits.
  struct Lease {Copy restore;State& world;~Lease(){restore(world.data());}};
  out.stage="rng_owned_streams";
  {
   Lease lease{restore,world};
   const auto draws=[&](){std::array<double,4> values{integer(29),range(2078,2083),real(0.93,1.01),range(-4,0)};out.nativeDrawCalls+=4;
    Need(std::isfinite(values[0])&&values[0]>=0&&values[0]<=29&&std::floor(values[0])==values[0]);
    Need(values[1]>=2078&&values[1]<=2083&&std::floor(values[1])==values[1]);
    Need(values[2]>=0.93&&values[2]<1.01&&std::isfinite(values[2]));
    Need(values[3]>=-4&&values[3]<=0&&std::floor(values[3])==values[3]);return values;};
   seed(1234567);State a{};copy(a.data());const auto a1=draws();copy(a.data());const auto a2=draws();State aEnd{};copy(aEnd.data());
   seed(7654321);const auto b1=draws();State b{};copy(b.data());const auto b2=draws();State bEnd{};copy(bEnd.data());
   restore(a.data());const auto a2Interleaved=draws();State aActual{};copy(aActual.data());
   restore(b.data());const auto b2Interleaved=draws();State bActual{};copy(bActual.data());
   Need(a1!=b1&&a2==a2Interleaved&&b2==b2Interleaved&&aEnd==aActual&&bEnd==bActual);
   out.independentStreams=true;Need(coefficient()==0xda442d24u,Code::PrivateChanged);
  }
  State after{};copy(after.data());Need(after==world,Code::PrivateChanged);
  out.stage="rng_early_exit";
  try{Lease lease{restore,world};seed(9876543);(void)integer(29);++out.nativeDrawCalls;throw 17;}catch(int marker){Need(marker==17);}
  copy(after.data());Need(after==world,Code::PrivateChanged);out.earlyExitRestored=true;
  Need(coefficient()==0xda442d24u,Code::PrivateChanged);out.coefficientUnchanged=true;
  out.worldRestored=true;out.scopeClosed=true;captured=false;
  // Engine context is checked only AFTER the original world stream is restored.
  out.stage="rng_title_parity";Need(s.Title(s.ObservedId(observed),observed)==title&&s.Global()==global&&s.Approved()&&s.Owns(),Code::BindingChanged);
  out.code=Code::Completed;out.stage="complete";
 }catch(const Failure& failure){out.code=failure.code;}catch(...){out.code=Code::NativeCallFailed;}
 if(captured){restore(world.data());State after{};copy(after.data());out.worldRestored=after==world;out.scopeClosed=out.worldRestored;}
 if(out.nativeDrawCalls&&out.code!=Code::Completed)s.failed=true;return out;
}
GlobalBindingProbeResult NativeFieldContext::ProbeGlobalBindingAtTitle(
 CInstance* title,std::span<CInstance* const,2> controllers)noexcept {
 GlobalBindingProbeResult out;auto& s=*impl_;if(!s.opted)return out;
 if(!s.thread||s.thread!=GetCurrentThreadId()){out.code=Code::WrongThread;return out;}
 if(s.active.load()||s.invoking){out.code=Code::Reentrant;return out;}
 if(s.failed||!s.enabled||!s.lifetime.CanInvoke()){out.code=Code::Unsupported;return out;}
 s.invoking=true;struct End{bool& value;~End(){value=false;}}end{s.invoking};
 using State=std::array<std::uint32_t,18>;using StateCopy=void(*)(void*);
 using Allocate=YYObjectBase*(*)(int,int,int,int);
 using ObjectValue=RValue*(*)(RValue*,YYObjectBase*);
 void* volatile* primary=nullptr;void* volatile* exposed=nullptr;void* real=nullptr;
 StateCopy copy=nullptr,restore=nullptr;State rngBefore{};bool capturedRng=false,allocationAttempted=false;
 std::array<FieldImage,2> before{};std::int64_t titleId=-1;
 try {
  out.code=Code::Pending;out.stage="global_binding_preflight";
  Need(s.Approved()&&!s.Conflict()&&s.Owns()&&s.calls.load()==0,Code::WrongBuild);
  Need(!s.Character()&&!s.Saved());s.Pins(false);
  auto& engine=*s.engine;auto* global=s.Global();real=global;
  auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
  for(const auto& pin:GlobalBindingPins)Need(Hash(base,pin,s.steam),Code::WrongBuild);
  for(const auto& pin:RngPins)Need(Hash(base,pin,s.steam),Code::WrongBuild);
  const auto address=[&](const char* name){for(const auto& pin:GlobalBindingPins)
   if(!std::strcmp(pin.name,name))return base+Rva(pin,s.steam);throw Failure{Code::WrongBuild};};
  for(const char* name:{"@@GlobalScope@@","variable_global_set"}){void* actual=nullptr;
   Need(AurieSuccess(engine.GetNamedRoutinePointer(name,&actual))&&actual==address(name),Code::WrongBuild);}
  primary=reinterpret_cast<void* volatile*>(base+(s.steam?0x359e980:0x355a900));
  exposed=reinterpret_cast<void* volatile*>(base+(s.steam?0x359e870:0x355a7f0));
  Need(Writable(const_cast<void**>(primary),sizeof(void*))&&Writable(const_cast<void**>(exposed),sizeof(void*))&&*primary==real&&*exposed==real);
  Need(title&&controllers[0]&&controllers[1]&&controllers[0]!=controllers[1]);
  titleId=s.ObservedId(title);RValue titleKey(titleId);
  auto titleType=engine.CallBuiltin("asset_get_index",{RValue("o_pc_menu")});
  Need(Flag(engine.CallBuiltin("instance_exists",{titleKey}))
       &&Identity(s.Member(titleKey,"object_index"))==Identity(titleType)
       &&engine.CallBuiltin("instance_number",{titleType}).ToDouble()==1);
  auto controlType=engine.CallBuiltin("asset_get_index",{RValue("o_control")});
  Need(engine.CallBuiltin("instance_number",{controlType}).ToDouble()==2);
  std::array<std::int64_t,2> ids{};
  for(unsigned i=0;i<2;++i){ids[i]=s.ObservedId(controllers[i]);RValue key(ids[i]);
   Need(Flag(engine.CallBuiltin("instance_exists",{key}))
        &&Identity(s.Member(key,"object_index"))==Identity(controlType));}
  Need(ids[0]!=ids[1]);
  for(unsigned i=0;i<2;++i){const auto id=Identity(engine.CallBuiltin("instance_find",{controlType,RValue(i)}));
   Need(id==ids[0]||id==ids[1]);}
  for(unsigned i=0;i<2;++i){before[i]=s.Field(global,titleKey,Fields[i].name,true);
   if(before[i].present){auto* cell=static_cast<RValue*>(before[i].identity);
    Need(Numeric(*cell)||cell->m_Kind==VALUE_UNDEFINED);}}
  int capacity=0,kind=0,initial=0;YYObjectBase* prototype=nullptr;
  Need(Memory(global,0x80));std::memcpy(&capacity,reinterpret_cast<unsigned char*>(global)+0x54,4);
  std::memcpy(&kind,reinterpret_cast<unsigned char*>(global)+0x74,4);
  std::memcpy(&initial,reinterpret_cast<unsigned char*>(global)+0x78,4);
  std::memcpy(&prototype,reinterpret_cast<unsigned char*>(global)+0x20,sizeof(prototype));
  Need(capacity>=0&&capacity<=1048576&&kind==0&&initial==0xffffff&&prototype&&Memory(prototype,0x80));
  for(const auto& pin:RngPins){if(!std::strcmp(pin.name,"state_copy"))copy=reinterpret_cast<StateCopy>(base+Rva(pin,s.steam));
   if(!std::strcmp(pin.name,"state_restore"))restore=reinterpret_cast<StateCopy>(base+Rva(pin,s.steam));}
  Need(copy&&restore);copy(rngBefore.data());capturedRng=true;
  out.stage="native_global_allocate";
  allocationAttempted=true;
  auto* owned=reinterpret_cast<Allocate>(address("global_allocator"))(capacity,0xffffff,0,0);
  Need(owned&&owned!=reinterpret_cast<YYObjectBase*>(global)&&Writable(owned,0x80));
  void* expectedVtable=nullptr;void* actualVtable=nullptr;
  std::memcpy(&expectedVtable,global,sizeof(void*));std::memcpy(&actualVtable,owned,sizeof(void*));
  int ownedKind=-1,ownedInitial=0;std::memcpy(&ownedKind,reinterpret_cast<unsigned char*>(owned)+0x74,4);
  std::memcpy(&ownedInitial,reinterpret_cast<unsigned char*>(owned)+0x78,4);
  Need(actualVtable==expectedVtable&&ownedKind==kind&&ownedInitial==initial);
  // Match the original bootstrap on this new genuine object only. This fixed
  // gate does not claim that the shared runtime prototype is actor-independent.
  std::memcpy(reinterpret_cast<unsigned char*>(owned)+0x20,&prototype,sizeof(prototype));
  RValue ownedValue;reinterpret_cast<ObjectValue>(address("object_value"))(&ownedValue,owned);
  Need(ownedValue.m_Kind==VALUE_OBJECT&&ownedValue.m_Pointer==owned);out.nativeGlobalAllocated=true;
  engine.CallBuiltin("variable_instance_set",{RValue(ids[0]),RValue("__stonksmp_native_global_owned"),ownedValue});
  const auto held=engine.CallBuiltin("variable_instance_get",{RValue(ids[0]),RValue("__stonksmp_native_global_owned")});
  Need(held.m_Kind==VALUE_OBJECT&&held.m_Pointer==owned);
  // Keep BOTH namespaces reachable from a genuine engine-managed instance
  // while the real namespace is temporarily absent from its singleton roots.
  auto roots=engine.CallBuiltin("array_create",{RValue(2),RValue(0)});
  for(unsigned i=0;i<2;++i){RValue* cell=nullptr;Need(AurieSuccess(engine.GetArrayEntry(roots,i,cell))&&cell);
   if(i==0)*cell=Object(global);else *cell=ownedValue;}
  engine.CallBuiltin("variable_instance_set",{RValue(ids[0]),RValue("__stonksmp_native_global_roots"),roots});
  const auto attached=engine.CallBuiltin("variable_instance_get",{RValue(ids[0]),RValue("__stonksmp_native_global_roots")});
  Need(attached.m_Kind==VALUE_ARRAY&&attached.m_Pointer==roots.m_Pointer);out.managedRootsAttached=true;
  const auto array=[&](double first){auto result=engine.CallBuiltin("array_create",{RValue(30),RValue(0)});
   RValue* cell=nullptr;Need(AurieSuccess(engine.GetArrayEntry(result,0,cell))&&cell);*cell=RValue(first);return result;};
  std::array<RValue,2> inputs{array(126),array(3)};
  for(unsigned i=0;i<2;++i){engine.CallBuiltin("variable_struct_set",{ownedValue,RValue(Fields[i].name),inputs[i]});
   int id=-1;Need(AurieSuccess(engine.GetVariableSlot(ownedValue,Fields[i].name,id)));
   int expected=-1;std::memcpy(&expected,base+(s.steam?Fields[i].steam:Fields[i].gog),4);Need(id==expected);}
  out.stage="bound_global_queries";
  Need(*primary==real&&*exposed==real,Code::BindingChanged);
  {
   const auto exchange=[](void* volatile* slot,void* value)noexcept{return InterlockedExchangePointer(slot,value);};
   detail::GlobalAliasLease lease(exchange,primary,exposed,real,owned);
   auto actual=engine.CallBuiltin("@@GlobalScope@@",{});CInstance* viaSdk=nullptr;
   Need(actual.m_Kind==VALUE_OBJECT&&actual.m_Pointer==owned
        &&AurieSuccess(engine.GetGlobalInstance(&viaSdk))&&reinterpret_cast<void*>(viaSdk)==owned);
   out.scopeAliasMatched=true;
   for(unsigned i=0;i<2;++i){Need(Flag(engine.CallBuiltin("variable_global_exists",{RValue(Fields[i].name)})));
    auto read=engine.CallBuiltin("variable_global_get",{RValue(Fields[i].name)});Need(Array(engine,read)==Array(engine,inputs[i]));}
   out.dynamicReadsMatched=true;
   RValue result,slot(0.0);RValue* args[]{&slot};
   reinterpret_cast<PFUNC_YYGMLScript>(base+Rva(Entry(Family::AverageRead),s.steam))(title,title,result,1,args);
   Need(result.m_Kind==VALUE_REAL&&result.m_Real==42.0);out.averageMatched=true;
   std::array<RValue,2> replacements{array(252),array(6)};
   for(unsigned i=0;i<2;++i){engine.CallBuiltin("variable_global_set",{RValue(Fields[i].name),replacements[i]});
    auto read=engine.CallBuiltin("variable_global_get",{RValue(Fields[i].name)});Need(Array(engine,read)==Array(engine,replacements[i]));}
   out.dynamicWritesMatched=true;
   Need(*primary==owned&&*exposed==owned);throw 17;
  }
 }catch(int marker){if(marker==17&&out.dynamicWritesMatched&&out.averageMatched)out.earlyExitRestored=true;
  else{out.code=Code::NativeCallFailed;}}
 catch(const Failure& failure){out.code=failure.code;}catch(...){out.code=Code::NativeCallFailed;}
 if(primary&&exposed&&real){out.aliasesRestored=*primary==real&&*exposed==real;out.scopeClosed=out.aliasesRestored;}
 if(capturedRng){State after{};copy(after.data());out.rngUnchanged=after==rngBefore;restore(rngBefore.data());}
 if(out.earlyExitRestored&&out.aliasesRestored){
  try{Need(s.Global()==real&&s.Approved()&&s.Owns()&&!s.Character()&&!s.Saved(),Code::BindingChanged);
   for(unsigned i=0;i<2;++i)Need(s.Field(static_cast<CInstance*>(real),RValue(titleId),Fields[i].name,true)==before[i],Code::PrivateChanged);
   out.realFieldsUnchanged=true;Need(out.rngUnchanged,Code::PrivateChanged);out.code=Code::Completed;out.stage="complete";
  }catch(const Failure& failure){out.code=failure.code;}catch(...){out.code=Code::NativeCallFailed;}
 }
 if(allocationAttempted&&out.code!=Code::Completed)s.failed=true;
 return out;
}
FullCreateProbeResult NativeFieldContext::ProbeCreateAtTitle(
 CInstance* title,std::span<CInstance* const,2> roots,CCode* observedCreate,
 hostopening::NativeHostOpening* fixedDisposableOpening,
 const hostopening::RetainedOpeningSpec* retainedOpening)noexcept {
 FullCreateProbeResult out;auto& s=*impl_;if(!s.opted)return out;
 if(!s.thread||s.thread!=GetCurrentThreadId()){out.code=Code::WrongThread;return out;}
 if(s.active.load()||s.invoking){out.code=Code::Reentrant;return out;}
 if(s.failed||!s.enabled||!s.lifetime.CanInvoke()){out.code=Code::Unsupported;return out;}
 s.invoking=true;struct End{bool& flag;~End(){flag=false;}}end{s.invoking};
 using State=std::array<std::uint32_t,18>;using StateCopy=void(*)(void*);
 using Allocate=YYObjectBase*(*)(int,int,int,int);using ObjectValue=RValue*(*)(RValue*,YYObjectBase*);
 static_assert(sizeof(State)==72);
 State rngBefore{};StateCopy copy=nullptr,restore=nullptr;bool rngCaptured=false,activationTouched=false,allocated=false;
 std::uint32_t coefficientBefore=0;unsigned char* coefficient=nullptr;
 void* volatile* primary=nullptr;void* volatile* exposed=nullptr;CInstance* real=nullptr;
 std::unique_ptr<coldstatics::Context> staticContext;
 std::unique_ptr<compiledstatics::Prepared> compiledStatics;bool compiledAttempted=false;
 std::array<std::int64_t,2> ids{-1,-1};RValue controlType;std::int64_t titleId=-1;
 std::unique_ptr<Impl::RetainedActor> retaining;
 const auto call=[&](const char* name,std::vector<RValue> args){RValue result;
  Need(AurieSuccess(s.engine->CallBuiltinEx(result,name,title,title,std::move(args))),Code::NativeCallFailed);return result;};
 const auto count=[&](){auto n=call("instance_number",{controlType});Need(Numeric(n));return n.ToDouble();};
 const auto marked=[&](std::int64_t id,const char* field){RValue key(id);
  if(!Flag(call("variable_instance_exists",{key,RValue(field)})))return false;
  const auto value=call("variable_instance_get",{key,RValue(field)});return Numeric(value)&&value.ToDouble()==1;};
 try {
  if(retainedOpening){
   Need(fixedDisposableOpening&&s.retainedActors.size()<2&&!s.retainedPreparation);
   Need(hostopening::detail::CreationCustody::Valid(retainedOpening->identity));
   for(const auto& old:s.retainedActors)Need(old->specification.identity!=retainedOpening->identity);
   retaining=std::make_unique<Impl::RetainedActor>();retaining->owner=&s;retaining->specification=*retainedOpening;
   retaining->rootKey="__stonksmp_retained_runtime_"+std::to_string(s.retainedActors.size());
   s.retainedPreparation=true;
  }else Need(s.retainedActors.empty());
  out.code=Code::Pending;out.stage="full_create_preflight";
  Need(s.Approved()&&!s.Conflict()&&s.Owns()&&s.calls.load()==0,Code::WrongBuild);
  Need(!s.Character()&&!s.Saved());s.Pins(false);auto& engine=*s.engine;real=s.Global();
  auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
  for(const auto& pin:GlobalBindingPins)Need(Hash(base,pin,s.steam),Code::WrongBuild);
  for(const auto& pin:RngPins)Need(Hash(base,pin,s.steam),Code::WrongBuild);
  const auto& constructor=s.steam?FullCreateSteam:FullCreateGog;
  if(retainedOpening){for(const auto& pin:RootArrayPins)Need(Hash(base,pin,s.steam),Code::WrongBuild);
   void* create=nullptr;Need(AurieSuccess(engine.GetNamedRoutinePointer("array_create",&create))
    &&create==base+Rva(RootArrayPins[1],s.steam),Code::WrongBuild);}
  Need(Hash(base,constructor,s.steam),Code::WrongBuild);
  Need(Hash(base,FullPreCreate,s.steam),Code::WrongBuild);
  for(const auto& pin:FullCreateObjectBootstrapPins)Need(Hash(base,pin,s.steam),Code::WrongBuild);
  for(const auto& pin:ColdObjectPins)Need(Hash(base,pin,s.steam),Code::WrongBuild);
  for(const auto& pin:ColdStaticPins)Need(Hash(base,pin,s.steam),Code::WrongBuild);
  for(const auto& pin:ColdPoolPins)Need(Hash(base,pin,s.steam),Code::WrongBuild);
  Need(Memory(observedCreate,sizeof(*observedCreate))&&ExactName(observedCreate->GetName(),constructor.name)
       &&Memory(observedCreate->m_Functions,sizeof(YYGMLFuncs))
       &&ExactName(observedCreate->m_Functions->m_Name,constructor.name)
       &&reinterpret_cast<void*>(observedCreate->m_Functions->m_CodeFunction)==base+Rva(constructor,s.steam),Code::WrongBuild);
  primary=reinterpret_cast<void* volatile*>(base+(s.steam?0x359e980:0x355a900));
  exposed=reinterpret_cast<void* volatile*>(base+(s.steam?0x359e870:0x355a7f0));
  Need(Writable(const_cast<void**>(primary),sizeof(void*))&&Writable(const_cast<void**>(exposed),sizeof(void*))
       &&*primary==real&&*exposed==real);
  Need(title&&roots[0]&&roots[1]&&roots[0]!=roots[1]);titleId=s.ObservedId(title);
  auto titleType=call("asset_get_index",{RValue("o_pc_menu")});
  Need(Flag(call("instance_exists",{RValue(titleId)}))
       &&Identity(s.Member(RValue(titleId),"object_index"))==Identity(titleType)
       &&call("instance_number",{titleType}).ToDouble()==1);
  controlType=call("asset_get_index",{RValue("o_control")});Need(count()==2);
  for(unsigned i=0;i<2;++i){ids[i]=s.ObservedId(roots[i]);Need(ids[i]>=100000
    &&Flag(call("instance_exists",{RValue(ids[i])}))
    &&Identity(s.Member(RValue(ids[i]),"object_index"))==Identity(controlType));}
  Need(ids[0]!=ids[1]);
  for(unsigned i=0;i<2;++i){const auto id=Identity(call("instance_find",{controlType,RValue(i)}));Need(id==ids[0]||id==ids[1]);}
  // Require the previous gate's actual managed roots before allocating again.
  auto oldOwned=s.Member(RValue(ids[0]),"__stonksmp_native_global_owned");
  auto managed=s.Member(RValue(ids[0]),"__stonksmp_native_global_roots");std::size_t managedSize=0;
  Need(oldOwned.m_Kind==VALUE_OBJECT&&oldOwned.m_Pointer&&oldOwned.m_Pointer!=real
       &&managed.m_Kind==VALUE_ARRAY&&AurieSuccess(engine.GetArraySize(managed,managedSize))&&managedSize==2);
  for(unsigned i=0;i<2;++i){RValue* item=nullptr;Need(AurieSuccess(engine.GetArrayEntry(managed,i,item))&&Memory(item,sizeof(*item))
    &&item->m_Kind==VALUE_OBJECT&&item->m_Pointer==(i?oldOwned.m_Pointer:real));}
  out.stage="cold_input_preflight";
  for(const char* name:{"money","numberofcompany","diff_stress","diff_limit_stonks","diff_profit"}){
   out.fieldName=name;out.nativeKind=-1;out.stage="cold_input_exists";
   Need(Flag(call("variable_global_exists",{RValue(name)})));out.stage="cold_input_read";
   auto value=call("variable_global_get",{RValue(name)});out.nativeKind=static_cast<int>(value.m_Kind);out.stage="cold_input_numeric";Need(Numeric(value));
   if(!std::strcmp(name,"numberofcompany")){out.stage="cold_company_range";const auto n=value.ToDouble();Need(n>=1&&n<=30&&std::floor(n)==n);}}
  // Materialize compiler metadata in the canonical title namespace before
  // taking ANY cold-state/RNG witness. No game function body is invoked.
  out.stage="compiled_static_prewarm";
  compiledstatics::Bindings compiledBindings;compiledBindings.engine=&engine;compiledBindings.image=base;
  compiledBindings.steam=s.steam;compiledBindings.thread=s.thread;compiledBindings.primary=primary;
  compiledBindings.exposed=exposed;compiledBindings.realGlobal=reinterpret_cast<YYObjectBase*>(real);
  compiledBindings.readable=[](const void* p,std::size_t n){return Memory(p,n);};
  compiledBindings.writable=[](const void* p,std::size_t n){return Writable(p,n);};
  ObjectValue compiledWrap=nullptr;for(const auto& pin:GlobalBindingPins)
   if(!std::strcmp(pin.name,"object_value"))compiledWrap=reinterpret_cast<ObjectValue>(base+Rva(pin,s.steam));
  Need(compiledWrap,Code::WrongBuild);unsigned compiledAnchors=0;
  compiledBindings.anchor=[&,compiledWrap](YYObjectBase* actual){
   RValue value;compiledWrap(&value,actual);Need(value.m_Kind==VALUE_OBJECT&&value.m_Pointer==actual);
   const auto key="__stonksmp_compiled_source_root_"+std::to_string(compiledAnchors++);
   call("variable_instance_set",{RValue(ids[0]),RValue(key),value});
   int slot=-1;Need(AurieSuccess(engine.GetVariableSlot(Object(roots[0]),key.c_str(),slot))&&slot>=0);
   const auto find=s.originals[2].load(std::memory_order_acquire);Need(find);
   auto* stored=find(reinterpret_cast<YYObjectBase*>(roots[0]),slot);
   Need(Memory(stored,sizeof(*stored))&&stored->m_Kind==VALUE_OBJECT&&stored->m_Pointer==actual);
  };
  compiledStatics=std::make_unique<compiledstatics::Prepared>(std::move(compiledBindings));compiledAttempted=true;
  compiledStatics->Prewarm();
  out.staticContext.rootResourceSummary=compiledStatics->Summary();
  for(const auto& pin:RngPins){if(!std::strcmp(pin.name,"state_copy"))copy=reinterpret_cast<StateCopy>(base+Rva(pin,s.steam));
   if(!std::strcmp(pin.name,"state_restore"))restore=reinterpret_cast<StateCopy>(base+Rva(pin,s.steam));}
  Need(copy&&restore);coefficient=base+(s.steam?0x3415ec8:0x33d2ec8);Need(Writable(coefficient,4));
  std::memcpy(&coefficientBefore,coefficient,4);Need(coefficientBefore==0xda442d24u,Code::WrongBuild);
  copy(rngBefore.data());Need(rngBefore[16]<16);rngCaptured=true;
  const auto address=[&](const char* name){for(const auto& pin:GlobalBindingPins)if(!std::strcmp(pin.name,name))return base+Rva(pin,s.steam);throw Failure{Code::WrongBuild};};
  int capacity=0,kind=-1,initial=0;YYObjectBase* prototype=nullptr;Need(Memory(real,0x80));
  std::memcpy(&capacity,reinterpret_cast<unsigned char*>(real)+0x54,4);
  std::memcpy(&kind,reinterpret_cast<unsigned char*>(real)+0x74,4);
  std::memcpy(&initial,reinterpret_cast<unsigned char*>(real)+0x78,4);
  std::memcpy(&prototype,reinterpret_cast<unsigned char*>(real)+0x20,sizeof(prototype));
  Need(capacity>=0&&capacity<=1048576&&kind==0&&initial==0xffffff&&prototype&&Memory(prototype,0x80));
  out.stage="fresh_global_allocate";allocated=true;
  auto* owned=reinterpret_cast<Allocate>(address("global_allocator"))(capacity,0xffffff,0,0);
  Need(owned&&owned!=reinterpret_cast<YYObjectBase*>(real)&&owned!=oldOwned.m_Pointer&&Writable(owned,0x80));
  void* expectedVtable=nullptr;void* actualVtable=nullptr;std::memcpy(&expectedVtable,real,sizeof(void*));std::memcpy(&actualVtable,owned,sizeof(void*));
  int ownedKind=-1,ownedInitial=0;std::memcpy(&ownedKind,reinterpret_cast<unsigned char*>(owned)+0x74,4);
  std::memcpy(&ownedInitial,reinterpret_cast<unsigned char*>(owned)+0x78,4);
  Need(actualVtable==expectedVtable&&ownedKind==kind&&ownedInitial==initial);
  int ownedCapacity=-1,ownedMaxCapacity=-1;void* ownedSlots=nullptr;
  std::memcpy(&ownedCapacity,reinterpret_cast<unsigned char*>(owned)+0x54,4);
  std::memcpy(&ownedMaxCapacity,reinterpret_cast<unsigned char*>(owned)+0x5c,4);
  std::memcpy(&ownedSlots,reinterpret_cast<unsigned char*>(owned)+0x18,sizeof(ownedSlots));
  Need(ownedCapacity==capacity&&ownedMaxCapacity>=capacity&&!ownedSlots);
  std::memcpy(reinterpret_cast<unsigned char*>(owned)+0x20,&prototype,sizeof(prototype));
  RValue ownedValue;reinterpret_cast<ObjectValue>(address("object_value"))(&ownedValue,owned);Need(ownedValue.m_Kind==VALUE_OBJECT&&ownedValue.m_Pointer==owned);
  call("variable_instance_set",{RValue(ids[0]),RValue("__stonksmp_native_global_owned"),ownedValue});
  auto held=call("variable_instance_get",{RValue(ids[0]),RValue("__stonksmp_native_global_owned")});Need(held.m_Kind==VALUE_OBJECT&&held.m_Pointer==owned);
  RValue* ownedRoot=nullptr;Need(AurieSuccess(engine.GetArrayEntry(managed,1,ownedRoot))&&Memory(ownedRoot,sizeof(*ownedRoot)));*ownedRoot=ownedValue;
  call("variable_instance_set",{RValue(ids[0]),RValue("__stonksmp_native_global_roots"),managed});
  auto attached=call("variable_instance_get",{RValue(ids[0]),RValue("__stonksmp_native_global_roots")});Need(attached.m_Kind==VALUE_ARRAY&&attached.m_Pointer==managed.m_Pointer);
  const auto names=[&](const RValue& object){auto result=call("variable_struct_get_names",{object});out.nativeKind=static_cast<int>(result.m_Kind);std::size_t n=0;
   Need(result.m_Kind==VALUE_ARRAY&&AurieSuccess(engine.GetArraySize(result,n))&&n<=8192);return std::pair<RValue,std::size_t>{std::move(result),n};};
  out.stage="cold_resource_apis";
  for(const char* name:{"ds_exists","ds_list_size","ds_list_find_value","ds_list_is_list","ds_list_is_map",
      "ds_map_size","ds_map_keys_to_array","ds_map_find_value","ds_map_is_list","ds_map_is_map",
      "ds_list_create","ds_list_add","ds_list_mark_as_list","ds_list_mark_as_map",
      "ds_map_create","ds_map_add","ds_map_add_list","ds_map_add_map","ds_list_set","ds_map_replace","variable_clone"}){
   void* routine=nullptr;MEMORY_BASIC_INFORMATION image{};Need(AurieSuccess(engine.GetNamedRoutinePointer(name,&routine))&&Memory(routine,1,true)
     &&VirtualQuery(routine,&image,sizeof(image))&&image.Type==MEM_IMAGE&&image.AllocationBase==base,Code::WrongBuild);}
  void* cloneRoutine=nullptr;Need(AurieSuccess(engine.GetNamedRoutinePointer("variable_clone",&cloneRoutine)),Code::WrongBuild);
  const Pin* clonePin=nullptr;for(const auto& pin:ColdStaticPins)if(!std::strcmp(pin.name,"variableClone"))clonePin=&pin;
  Need(clonePin&&cloneRoutine==base+Rva(*clonePin,s.steam),Code::WrongBuild);
  ColdCopies copies(engine,call,out);copies.deferData=true;std::vector<std::pair<int,Cell>> sourceRoots;
  struct DsRoot {std::string name;RValue owned;};std::vector<DsRoot> dsRoots;
  out.stage="snapshot_cold_title_own_fields";
  out.fieldName.clear();out.nativeKind=-1;out.sourceCellKind=-1;out.fieldIndex=0;out.stage="cold_fields_names";
  auto [sourceNames,sourceCount]=names(Object(real));Need(sourceCount>0);std::unordered_set<std::string> unique;
  coldobjects::Census coldBefore(&engine,real,owned,[](const void* p,std::size_t n){return Memory(p,n);});
  void* staticIndexCacheBefore=nullptr;
  const auto* staticIndexCacheSlot=base+(s.steam?0x3599d78:0x3555cf8);
  Need(Memory(staticIndexCacheSlot,sizeof(void*)));
  std::memcpy(&staticIndexCacheBefore,staticIndexCacheSlot,sizeof(void*));
  for(std::size_t i=0;i<sourceCount;++i){out.fieldIndex=static_cast<unsigned>(i);out.fieldName.clear();out.nativeKind=-1;out.sourceCellKind=-1;out.stage="cold_fields_entry";
   RValue* entry=nullptr;Need(AurieSuccess(engine.GetArrayEntry(sourceNames,i,entry))&&Memory(entry,sizeof(*entry)));out.nativeKind=static_cast<int>(entry->m_Kind);Need(entry->m_Kind==VALUE_STRING);
   out.stage="cold_fields_name";const auto name=entry->ToString();out.fieldName=name.substr(0,256);
   Need(!name.empty()&&name.size()<=256&&name.find('\0')==std::string::npos&&unique.insert(name).second);
   out.stage="cold_fields_native_slot";int slot=-1;Need(AurieSuccess(engine.GetVariableSlot(Object(real),name.c_str(),slot))&&slot>=0);
   out.stage="cold_fields_native_cell";const auto find=s.originals[2].load(std::memory_order_acquire);Need(find);
   auto* sourceCell=find(reinterpret_cast<YYObjectBase*>(real),slot);Need(Memory(sourceCell,sizeof(*sourceCell)));
   out.sourceCellKind=static_cast<int>(sourceCell->m_Kind);
   coldBefore.Observe(*sourceCell);
   out.stage="cold_fields_read";out.nativeKind=-1;auto value=*sourceCell;out.nativeKind=static_cast<int>(value.m_Kind);
   RValue prepared=value;const ColdResourcePolicy* resource=nullptr;unsigned resourceIndex=0;
   for(unsigned r=0;r<std::size(ColdResources);++r)if(name==ColdResources[r].name){resource=&ColdResources[r];resourceIndex=r;break;}
   if(value.m_Kind==VALUE_ARRAY)sourceRoots.emplace_back(slot,Image(*sourceCell));
   if(resource){++out.candidateResourceRoots;sourceRoots.emplace_back(slot,Image(*sourceCell));
    if(resource->coldInput){out.stage="cold_ds_input";
     if(Numeric(value)||value.m_Kind==VALUE_REF){
      if(Flag(call("ds_exists",{value,RValue(resource->type)})))prepared=copies.Ds(value,resource->type);
      else{++out.inactiveDsRoots;Need(resource->type==1);}}
     else Need(value.m_Kind==VALUE_UNDEFINED);
    }else if(Numeric(value)||value.m_Kind==VALUE_REF){++out.unresolvedResourceRoots;out.unresolvedResourceMask|=1u<<resourceIndex;}}
   if(resource&&resource->coldInput&&Image(prepared)!=Image(value))dsRoots.push_back({name,prepared});
   ++out.copiedFields;
  }
  out.stage="cold_static_context_prepare";
  YYObjectBase* container=nullptr;const auto* singleton=base+(s.steam?0x359e988:0x355a908);
  Need(Memory(singleton,sizeof(container)));std::memcpy(&container,singleton,sizeof(container));Need(container&&Memory(container,0x88));
  const auto native=[&](const char* name){for(const auto& pin:ColdStaticPins)if(!std::strcmp(pin.name,name))return base+Rva(pin,s.steam);for(const auto& pin:ColdPoolPins)if(!std::strcmp(pin.name,name))return base+Rva(pin,s.steam);throw Failure{Code::WrongBuild};};
  const auto readPointer=[&](const void* at){void* value=nullptr;Need(Memory(at,sizeof(value)));std::memcpy(&value,at,sizeof(value));return value;};
  const auto rip=[&](const unsigned char* instruction){Need(Memory(instruction,7,true));std::int32_t displacement=0;std::memcpy(&displacement,instruction+3,4);return const_cast<unsigned char*>(instruction)+7+displacement;};
  // The pinned native Global bootstrap and struct factory name these exact
  // process prototypes. No arbitrary nativekind29 object is made shareable.
  auto* structPrototype=readPointer(rip(base+(s.steam?0x2321d78:0x22f1668)));
  auto* functionPrototype=readPointer(rip(native("structPrototypeFactory")+0xbf));
  auto* scriptPrototype=readPointer(rip(native("functionPrototypeGetter")+4));
  // WeakRef's pinned native initializer installs this exact engine Object
  // prototype. It is not a blanket permission for other class29 objects.
  const auto* weakPrototypeSlot=rip(native("cloneObjectInitialize")+0x42);
  auto* weakPrototype=readPointer(weakPrototypeSlot);Need(weakPrototype&&Memory(weakPrototype,0x80));
  const auto* weakPrototypeName=rip(native("cloneObjectInitialize")+0x5d);
  std::array<void*,6> weakPrototypeHeader{};unsigned weakHeaderIndex=0;
  for(const auto offset:{0u,0x20u,0x28u,0x30u,0x38u,0x40u})weakPrototypeHeader[weakHeaderIndex++]=readPointer(static_cast<unsigned char*>(weakPrototype)+offset);
  unsigned weakPrototypeKind=0,weakPrototypeDefault=0;std::memcpy(&weakPrototypeKind,static_cast<unsigned char*>(weakPrototype)+0x74,4);std::memcpy(&weakPrototypeDefault,static_cast<unsigned char*>(weakPrototype)+0x78,4);
  Need(weakPrototypeHeader[0]==expectedVtable&&weakPrototypeHeader[1]==nullptr&&weakPrototypeKind==29
    &&weakPrototypeHeader[2]==weakPrototypeName&&ExactName(static_cast<const char*>(weakPrototypeHeader[2]),"___struct___")
    &&weakPrototypeHeader[3]==native("getOwnProperty"),Code::WrongBuild);
  Need(structPrototype==prototype&&Memory(structPrototype,0x80));
  unsigned prototypeKind=0;std::memcpy(&prototypeKind,static_cast<unsigned char*>(structPrototype)+0x74,4);Need(prototypeKind==29);
  if(functionPrototype){Need(Memory(functionPrototype,0x80));std::memcpy(&prototypeKind,static_cast<unsigned char*>(functionPrototype)+0x74,4);Need(prototypeKind==29);}
  Need(scriptPrototype&&Memory(scriptPrototype,0x80));std::memcpy(&prototypeKind,static_cast<unsigned char*>(scriptPrototype)+0x74,4);Need(prototypeKind==29);
  const Pin* addPin=nullptr;for(const auto& pin:FullCreateObjectBootstrapPins)if(!std::strcmp(pin.name,"object_add"))addPin=&pin;Need(addPin,Code::WrongBuild);
  unsigned anchors=0;
  coldstatics::Bindings bindings;bindings.engine=&engine;bindings.image=base;bindings.steam=s.steam;bindings.thread=s.thread;
  bindings.compiledPointers=compiledStatics->SourcePointers();bindings.compiledFlags=compiledStatics->SourceFlags();
  bindings.readable=[](const void* p,std::size_t n){return Memory(p,n);};bindings.writable=[](const void* p,std::size_t n){return Writable(p,n);};bindings.call=call;
  bool anchorDiagnostic=false;
  bindings.anchor=[&](const RValue& value){
   const auto key="__stonksmp_native_static_anchor_"+std::to_string(anchors++);
   const auto* priorStage=staticContext?staticContext->stats.stage:out.stage;
   if(staticContext)staticContext->stats.stage="managed_anchor_set";
   call("variable_instance_set",{RValue(ids[0]),RValue(key),value});
   // Public instance_get evaluates a stored native PROPERTY accessor. Inspect
   // the actual managed cell instead, through the qualified raw own lookup.
   if(staticContext)staticContext->stats.stage="managed_anchor_raw_lookup";
   int anchorSlot=-1;Need(AurieSuccess(engine.GetVariableSlot(Object(roots[0]),key.c_str(),anchorSlot))&&anchorSlot>=0);
   const auto rawFind=s.originals[2].load(std::memory_order_acquire);Need(rawFind);
   auto* stored=rawFind(reinterpret_cast<YYObjectBase*>(roots[0]),anchorSlot);Need(Memory(stored,sizeof(*stored)));
   const auto actual=*stored;
   const bool pointerValue=value.m_Kind==VALUE_OBJECT||value.m_Kind==VALUE_ARRAY;
   const bool sameKind=actual.m_Kind==value.m_Kind,samePointer=pointerValue&&sameKind&&actual.m_Pointer==value.m_Pointer;
   const auto anchorClass=[](const RValue& candidate){int nativeClass=-1;if(candidate.m_Kind==VALUE_OBJECT&&Memory(candidate.m_Pointer,0x78))std::memcpy(&nativeClass,static_cast<unsigned char*>(candidate.m_Pointer)+0x74,4);return nativeClass;};
   const auto expectedClass=anchorClass(value),actualClass=anchorClass(actual);
   // Native getter/reference flags are not GC-root identity. A managed root
   // must retain the exact genuine object/array pointer; no COW substitute.
   const bool retained=pointerValue?samePointer&&value.m_Pointer!=nullptr:Image(actual)==Image(value);
   if((!retained||actual.m_Flags!=value.m_Flags)&&!anchorDiagnostic){anchorDiagnostic=true;
    std::size_t expectedSize=0,actualSize=0;auto expectedCopy=value,actualCopy=actual;
    const bool expectedArray=value.m_Kind==VALUE_ARRAY&&AurieSuccess(engine.GetArraySize(expectedCopy,expectedSize));
    const bool actualArray=actual.m_Kind==VALUE_ARRAY&&AurieSuccess(engine.GetArraySize(actualCopy,actualSize));
    auto& summary=staticContext?staticContext->stats.rootResourceSummary:out.staticContext.rootResourceSummary;
    const auto note=std::string(";anchor{stage=")+priorStage+",expected_kind="+std::to_string(static_cast<int>(value.m_Kind))
     +",actual_kind="+std::to_string(static_cast<int>(actual.m_Kind))+",expected_nativeclass="+std::to_string(expectedClass)+",actual_nativeclass="+std::to_string(actualClass)+",raw_pointer_equal="+(samePointer?"true":"false")
     +",expected_flags="+std::to_string(value.m_Flags)+",actual_flags="+std::to_string(actual.m_Flags)
     +",expected_size="+(expectedArray?std::to_string(expectedSize):"na")+",actual_size="+(actualArray?std::to_string(actualSize):"na")+",retained="+(retained?"true":"false")+"}";
    if(summary.size()+note.size()>8192)summary.resize(8192-note.size());summary+=note;
   }
   if(staticContext)staticContext->stats.stage=retained?priorStage:"managed_anchor_identity_mismatch";
   Need(retained);
  };
  bindings.sharedPrototype=[=](void* p){return p==structPrototype||p==scriptPrototype||p==weakPrototype||(functionPrototype&&p==functionPrototype);};
  // Exact CRT Create/Alarm texture roles; all are borrowed process-renderer
  // leaves. Native named-asset queries requalify them without PTR traversal.
  struct RenderRole {const char* field;const char* asset;unsigned index;};
  constexpr RenderRole roles[]{
   {"noise_pattern","sprNoise1",544},{"static_pattern","sprStatic1",553},
   {"dirt_pattern","sprNoise1",544},{"chromatic_pattern","sprChromatic2",501},
   {"chromatic_pattern","sprChromatic1",500},{"scanline_pattern","sprScanline3118",551},
   {"scanline_pattern","sprScanline3",550},{"tube_mask","sprMaskWide2",543}};
  struct RenderAsset {const char* field;const char* name;RValue asset;};std::vector<RenderAsset> renderAssets;
  for(const auto& role:roles){auto asset=call("asset_get_index",{RValue(role.asset)});std::uint64_t bits=0;std::memcpy(&bits,&asset,8);
   Need(asset.m_Kind==VALUE_REF&&bits==(0x0100000100000000ULL|role.index),Code::WrongBuild);
   renderAssets.push_back({role.field,role.asset,asset});}
  void* textureRoutine=nullptr;Need(AurieSuccess(engine.GetNamedRoutinePointer("sprite_get_texture",&textureRoutine))
    &&textureRoutine==native("spriteGetTexture"),Code::WrongBuild);
  bindings.sharedProcessLeaf=[&,renderAssets](const std::string& field,const RValue& value){
   if(value.m_Kind!=VALUE_PTR||!value.m_Pointer)return false;
   for(const auto& role:renderAssets)if(field==role.field){
    const auto nativeAsset=call("asset_get_index",{RValue(role.name)});if(Image(nativeAsset)!=Image(role.asset))return false;
    const auto texture=call("sprite_get_texture",{nativeAsset,RValue(0.0)});
    if(texture.m_Kind==VALUE_PTR&&texture.m_Pointer&&Image(texture)==Image(value))return true;
   }
   return false;
  };
  // The main audio bus is a readonly engine-managed process singleton. Its
  // exact canonical identity is shared; no other AudioBus object is admitted.
  RValue mainAudioBus;Need(AurieSuccess(engine.GetBuiltin("audio_bus_main",nullptr,NULL_INDEX,mainAudioBus)),Code::WrongBuild);
  const auto audioSingletonSlot=base+(s.steam?0x38edd80u:0x38a9d00u);
  const auto audioVtable=base+(s.steam?0x2cd3098u:0x2c9a958u);
  const auto isMainAudioBus=[&](const RValue& value){
   if(value.m_Kind!=VALUE_OBJECT||!value.m_Pointer||!Memory(value.m_Pointer,0x84))return false;
   unsigned nativeClass=0;int busId=-1;std::memcpy(&nativeClass,static_cast<unsigned char*>(value.m_Pointer)+0x74,4);std::memcpy(&busId,static_cast<unsigned char*>(value.m_Pointer)+0x80,4);
   return nativeClass==26&&busId==0&&readPointer(value.m_Pointer)==audioVtable&&readPointer(audioSingletonSlot)==value.m_Pointer;
  };
  Need(isMainAudioBus(mainAudioBus),Code::WrongBuild);bindings.anchor(mainAudioBus);
  bool audioRoleDiagnostic=false;
  bindings.sharedProcessObject=[&,mainAudioBus](const RValue& candidate){
   // No other pointer can satisfy this exact singleton role. Avoid native
   // memory/header queries for every ordinary node during graph passes.
   if(candidate.m_Kind!=VALUE_OBJECT||candidate.m_Pointer!=mainAudioBus.m_Pointer)return false;
   if(!Memory(candidate.m_Pointer,0x84))return false;
   const bool samePointer=candidate.m_Pointer==mainAudioBus.m_Pointer;unsigned candidateClass=0;int candidateBus=-1;
   std::memcpy(&candidateClass,static_cast<unsigned char*>(candidate.m_Pointer)+0x74,4);
   std::memcpy(&candidateBus,static_cast<unsigned char*>(candidate.m_Pointer)+0x80,4);
   const bool vtableMatch=readPointer(candidate.m_Pointer)==audioVtable;RValue current;
   // Reference flags belong to this field/reference, not the engine object's
   // identity. Mapped returns the candidate unchanged, preserving all flags.
   const bool accepted=samePointer&&isMainAudioBus(candidate)
    &&AurieSuccess(engine.GetBuiltin("audio_bus_main",nullptr,NULL_INDEX,current))
    &&Image(current)==Image(mainAudioBus)&&isMainAudioBus(current);
   if(candidateClass==26&&!audioRoleDiagnostic&&(!accepted||candidate.m_Flags!=mainAudioBus.m_Flags)){
    audioRoleDiagnostic=true;auto& summary=staticContext?staticContext->stats.rootResourceSummary:out.staticContext.rootResourceSummary;
    const auto boolean=[](bool value){return value?"true":"false";};
    const auto note=std::string(";audio_role{same_pointer=")+boolean(samePointer)+",candidate_flags="+std::to_string(candidate.m_Flags)
     +",getter_flags="+std::to_string(mainAudioBus.m_Flags)+",vtable_match="+boolean(vtableMatch)+",busid_zero="+boolean(candidateBus==0)+",accepted="+boolean(accepted)+"}";
    if(summary.size()+note.size()>8192)summary.resize(8192-note.size());summary+=note;
   }
   return accepted;
  };
  bindings.wrap=reinterpret_cast<ObjectValue>(address("object_value"));bindings.find=s.originals[2].load(std::memory_order_acquire);
  bindings.barrier=reinterpret_cast<void(*)(YYObjectBase*,YYObjectBase*)>(native("gcWriteBarrierCompound"));
  bindings.addObject=reinterpret_cast<RValue*(*)(YYObjectBase*,const char*,YYObjectBase*,int)>(base+Rva(*addPin,s.steam));
  // ONE read-only allocator preflight, before the unchanged class6 guard.
  // Only private managed anchors are written; no pool/resource/collector API is
  // mutated or invoked. Report kinds/names/counts, never native payload values.
  out.stage="cold_pool_preflight";
  const auto sourceFind=bindings.find;
  const auto own=[&](const RValue& object,const char* name){Need(object.m_Kind==VALUE_OBJECT&&Memory(object.m_Pointer,0x80));
   int slot=-1;Need(AurieSuccess(engine.GetVariableSlot(object,name,slot))&&slot>=0);
   auto* cell=sourceFind(static_cast<YYObjectBase*>(object.m_Pointer),slot);Need(Memory(cell,sizeof(*cell)));return *cell;};
  const auto objectKind=[&](const RValue& object){Need(object.m_Kind==VALUE_OBJECT&&Memory(object.m_Pointer,0x80));unsigned value=0;
   std::memcpy(&value,static_cast<unsigned char*>(object.m_Pointer)+0x74,4);return value;};
  const auto safeName=[](std::string name){if(name.size()>48)name=name.substr(0,45)+"...";for(auto& c:name)if(static_cast<unsigned char>(c)<32||static_cast<unsigned char>(c)>126)c='?';return name;};
  struct PoolAdapter {const char* label;const char* global;const char* create;const char* destroy;RValue object;};
  struct MethodWitness {RValue object;const char* member;Cell value;const unsigned char* cache;std::int32_t code;const char* name;};
  std::vector<MethodWitness> methodWitnesses;
  constexpr unsigned cacheOffsets[4][2]{{0x259,0x297},{0x3af,0x3ed},{0x501,0x53c},{0x652,0x68d}};
  std::array<PoolAdapter,4> adapters{{
   {"Map","__catspeakAllocDSMapAdapter","ds_map_create","ds_map_destroy",{}},
   {"List","__catspeakAllocDSListAdapter","ds_list_create","ds_list_destroy",{}},
   {"Stack","__catspeakAllocDSStackAdapter","ds_stack_create","ds_stack_destroy",{}},
   {"Priority","__catspeakAllocDSPriorityAdapter","ds_priority_create","ds_priority_destroy",{}}}};
  bool adapterBindings=true;std::string bindingKinds;
  for(unsigned adapterIndex=0;adapterIndex<4;++adapterIndex){auto& adapter=adapters[adapterIndex];unsigned methodIndex=0;adapter.object=own(Object(real),adapter.global);Need(objectKind(adapter.object)==0);
   for(const auto& method:std::array<std::pair<const char*,const char*>,2>{{{"create",adapter.create},{"destroy",adapter.destroy}}}){
    const auto value=own(adapter.object,method.first);void* registered=nullptr;
    Need(AurieSuccess(engine.GetNamedRoutinePointer(method.second,&registered))&&registered==native(method.second),Code::WrongBuild);
    // Native init converts these SIGNED runtime-cache IDs directly to REAL.
    // SDK routine indices are a different namespace and are not transformed.
    const auto* instruction=native("catspeakInitAlloc")+cacheOffsets[adapterIndex][methodIndex++];
    Need(Memory(instruction,7,true)&&instruction[0]==0x44&&instruction[1]==0x8b&&instruction[2]==0x3d,Code::WrongBuild);
    const auto* cache=rip(instruction);Need(Memory(cache,4)&&ExactName(static_cast<const char*>(readPointer(cache-8)),method.second),Code::WrongBuild);
    std::int32_t signedCode=0;std::memcpy(&signedCode,cache,4);
    const bool matches=value.m_Kind==VALUE_REAL&&Numeric(value)&&value.ToDouble()==static_cast<double>(signedCode);
    methodWitnesses.push_back({adapter.object,method.first,Image(value),cache,signedCode,method.second});
    adapterBindings=adapterBindings&&matches;
    if(!matches){if(!bindingKinds.empty())bindingKinds+=",";bindingKinds+=std::string(adapter.label)+"."+method.first+":"+std::to_string(static_cast<int>(value.m_Kind));}
   }
  }
  void* aliveRoutine=nullptr;Need(AurieSuccess(engine.GetNamedRoutinePointer("weak_ref_alive",&aliveRoutine))&&aliveRoutine==native("weakRefAlive"),Code::WrongBuild);
  auto pool=own(Object(real),"__catspeakAllocPool");const auto poolSize=copies.ArraySize(pool);Need(poolSize<=16384);
  std::array<unsigned,4> types{};unsigned live=0,dead=0,unknown=0,shown=0;std::map<int,unsigned> dsKinds;std::string shapes;
  const auto weakVtable=base+(s.steam?0x2be3d58u:0x2bab618u);
  const auto weakAccessor=[&](const RValue& weak){Need(objectKind(weak)==6&&Memory(weak.m_Pointer,0x88)&&readPointer(weak.m_Pointer)==weakVtable
     &&readPointer(static_cast<unsigned char*>(weak.m_Pointer)+0x20)==weakPrototype);
   const auto property=own(weak,"ref");Need(objectKind(property)==4&&readPointer(property.m_Pointer)==expectedVtable&&readPointer(static_cast<unsigned char*>(property.m_Pointer)+8));
   for(unsigned c=0;c<3;++c){auto* cell=sourceFind(static_cast<YYObjectBase*>(property.m_Pointer),static_cast<int>(c));
    Need(Memory(cell,sizeof(*cell))&&cell->m_Kind==VALUE_PTR&&cell->m_Flags==0);
    Need(cell->m_Pointer==(c==0?weak.m_Pointer:c==1?native("weakRefGetter"):nullptr));}
   return property;
  };
  RValue weakPrototypeValue;reinterpret_cast<ObjectValue>(address("object_value"))(&weakPrototypeValue,static_cast<YYObjectBase*>(weakPrototype));bindings.anchor(weakPrototypeValue);
  std::vector<std::pair<std::string,Cell>> weakPrototypeMembers;auto [weakPrototypeNames,weakPrototypeNameCount]=names(weakPrototypeValue);
  for(std::size_t i=0;i<weakPrototypeNameCount;++i){const auto key=copies.At(weakPrototypeNames,i);Need(key.m_Kind==VALUE_STRING);const auto name=key.ToString();Need(!name.empty()&&name.size()<=256);weakPrototypeMembers.emplace_back(name,Image(own(weakPrototypeValue,name.c_str())));}
  const auto verifyWeakPrototype=[&](){Need(readPointer(weakPrototypeSlot)==weakPrototype,Code::PrivateChanged);unsigned member=0;
   for(const auto offset:{0u,0x20u,0x28u,0x30u,0x38u,0x40u})Need(readPointer(static_cast<unsigned char*>(weakPrototype)+offset)==weakPrototypeHeader[member++],Code::PrivateChanged);
   unsigned nativeClass=0,defaultKind=0;std::memcpy(&nativeClass,static_cast<unsigned char*>(weakPrototype)+0x74,4);std::memcpy(&defaultKind,static_cast<unsigned char*>(weakPrototype)+0x78,4);
   Need(nativeClass==weakPrototypeKind&&defaultKind==weakPrototypeDefault,Code::PrivateChanged);
   auto [keys,n]=names(weakPrototypeValue);(void)keys;Need(n==weakPrototypeMembers.size(),Code::PrivateChanged);
   for(const auto& entry:weakPrototypeMembers)Need(Image(own(weakPrototypeValue,entry.first.c_str()))==entry.second,Code::PrivateChanged);
  };
  struct PoolRecord {RValue weak,target,accessor,adapter,ds;unsigned type=0;bool live=false;};std::vector<PoolRecord> poolRecords;
  for(std::size_t i=0;i<poolSize;++i){const auto weak=copies.At(pool,i);Need(objectKind(weak)==6&&Memory(weak.m_Pointer,0x88)&&readPointer(weak.m_Pointer)==weakVtable);
   const auto adapter=own(weak,"adapter"),ds=own(weak,"ds"),property=own(weak,"ref");++dsKinds[static_cast<int>(ds.m_Kind)];
   unsigned type=4;for(unsigned t=0;t<4;++t)if(Image(adapter)==Image(adapters[t].object)){type=t;break;}
   if(type<4)++types[type];else ++unknown;
   Need(Image(weakAccessor(weak))==Image(property));
   auto target=call("variable_struct_get",{weak,RValue("ref")});
   if(target.m_Kind==VALUE_OBJECT)bindings.anchor(target); // immediately, before any other engine call
   const auto alive=call("weak_ref_alive",{weak});Need(alive.m_Kind==VALUE_BOOL);const bool isLive=Flag(alive);
   if(isLive){++live;Need(target.m_Kind==VALUE_OBJECT&&target.m_Flags==0&&target.m_Pointer==readPointer(static_cast<unsigned char*>(weak.m_Pointer)+0x80));}
   else{++dead;Need(target.m_Kind==VALUE_UNDEFINED&&target.m_Flags==0&&!readPointer(static_cast<unsigned char*>(weak.m_Pointer)+0x80));}
   poolRecords.push_back({weak,target,property,adapter,ds,type,isLive});
   if(isLive&&shown<3){++shown;const auto targetKind=objectKind(target);std::string fields,aliases;unsigned fieldShown=0,aliasShown=0;
    if(targetKind==0||targetKind==3){auto [keys,n]=names(target);for(std::size_t k=0;k<n;++k){const auto key=copies.At(keys,k);Need(key.m_Kind==VALUE_STRING);const auto name=key.ToString();Need(!name.empty()&&name.size()<=256);
      const auto value=own(target,name.c_str());if(fieldShown++<24){if(!fields.empty())fields+=",";fields+=safeName(name)+":"+std::to_string(static_cast<int>(value.m_Kind));}
      if(ds.m_Kind==VALUE_REF&&Image(value)==Image(ds)&&aliasShown++<12){if(!aliases.empty())aliases+=",";aliases+=safeName(name);}
     }}
    shapes+=";live["+std::to_string(i)+"]="+(type<4?std::string(adapters[type].label):"Unknown")+" target_nativekind="+std::to_string(targetKind)+" fields{"+fields+"} exact_ds_alias{"+aliases+"}";
   }
   Need(Image(own(weak,"adapter"))==Image(adapter)&&Image(own(weak,"ds"))==Image(ds)&&Image(own(weak,"ref"))==Image(property),Code::PrivateChanged);
  }
  std::string poolSummary="pool="+std::to_string(poolSize)+" Map="+std::to_string(types[0])+" List="+std::to_string(types[1])+" Stack="+std::to_string(types[2])+" Priority="+std::to_string(types[3])+" Unknown="+std::to_string(unknown)+" live="+std::to_string(live)+" dead="+std::to_string(dead)+" ds_kinds{";
  bool firstKind=true;for(const auto& [dsKind,n]:dsKinds){if(!firstKind)poolSummary+=",";firstKind=false;poolSummary+=std::to_string(dsKind)+":"+std::to_string(n);}poolSummary+="} bindings="+std::string(adapterBindings?"verified":"rejected")+" "+bindingKinds+shapes;
  poolSummary+=compiledStatics->Summary();
  if(poolSummary.size()>8192)poolSummary=poolSummary.substr(0,8189)+"...";out.staticContext.rootResourceSummary=poolSummary;
  Need(adapterBindings&&unknown==0,Code::WrongBuild);
  out.stage="cold_pool_resource_ownership";
  for(const auto& record:poolRecords){Need(record.type<2&&record.ds.m_Kind==VALUE_REF); // explicit Stack/Priority rejection
   if(record.live)Need(objectKind(record.target)==0||objectKind(record.target)==3);
   copies.Ds(record.ds,record.type==0?1u:2u);
   bindings.weakRecords.push_back({record.weak,record.target,record.accessor,record.live});
  }
  void* weakCreateRoutine=nullptr;Need(AurieSuccess(engine.GetNamedRoutinePointer("weak_ref_create",&weakCreateRoutine))&&weakCreateRoutine==native("weakRefCreate"),Code::WrongBuild);
  bindings.mapLeaf=[&](const RValue& value){return copies.TypedResource(value);};
  bindings.weakCreate=[&](RValue global){auto weak=call("weak_ref_create",{global});Need(objectKind(weak)==6&&readPointer(weak.m_Pointer)==weakVtable);return weak;};
  bindings.weakSetTarget=[&](RValue weak,RValue target){Need(objectKind(weak)==6&&Writable(weak.m_Pointer,0x88));
   Need(target.m_Kind==VALUE_UNDEFINED||(target.m_Kind==VALUE_OBJECT&&Memory(target.m_Pointer,0x80)));
   auto* next=target.m_Kind==VALUE_OBJECT?static_cast<YYObjectBase*>(target.m_Pointer):nullptr;
   if(readPointer(static_cast<unsigned char*>(weak.m_Pointer)+0x80)==next)return; // factory already registered unchanged target
   reinterpret_cast<void(*)(YYObjectBase*,YYObjectBase*)>(native("weakRefSetTarget"))(static_cast<YYObjectBase*>(weak.m_Pointer),next);
   if(next)reinterpret_cast<void(*)(YYObjectBase*,YYObjectBase*)>(native("weakRefRegister"))(next,static_cast<YYObjectBase*>(weak.m_Pointer));
   Need(readPointer(static_cast<unsigned char*>(weak.m_Pointer)+0x80)==next);
  };
  bindings.weakAccessor=weakAccessor;
  bindings.weakTarget=[&](RValue weak){return call("variable_struct_get",{weak,RValue("ref")});};
  const auto verifyPoolSources=[&](){verifyWeakPrototype();Need(Image(own(Object(real),"__catspeakAllocPool"))==Image(pool)&&copies.ArraySize(pool)==poolRecords.size(),Code::PrivateChanged);
   for(unsigned t=0;t<4;++t)Need(Image(own(Object(real),adapters[t].global))==Image(adapters[t].object),Code::PrivateChanged);
   for(const auto& witness:methodWitnesses){std::int32_t now=0;std::memcpy(&now,witness.cache,4);
    Need(now==witness.code&&ExactName(static_cast<const char*>(readPointer(witness.cache-8)),witness.name)&&Image(own(witness.object,witness.member))==witness.value,Code::PrivateChanged);}
   for(std::size_t i=0;i<poolRecords.size();++i){const auto& record=poolRecords[i];Need(Image(copies.At(pool,i))==Image(record.weak),Code::PrivateChanged);
    Need(Image(own(record.weak,"adapter"))==Image(record.adapter)&&Image(own(record.weak,"ds"))==Image(record.ds)&&Image(weakAccessor(record.weak))==Image(record.accessor),Code::PrivateChanged);
    const auto target=call("variable_struct_get",{record.weak,RValue("ref")});Need(Image(target)==Image(record.target),Code::PrivateChanged);
   }
  };
  verifyPoolSources();
  staticContext=std::make_unique<coldstatics::Context>(std::move(bindings),Object(real),container,ownedValue);
  staticContext->stats.rootResourceSummary=poolSummary;
  for(const auto& node:copies.containers)for(const auto& item:node.items){
   if(item.key.m_Kind==VALUE_ARRAY||item.key.m_Kind==VALUE_OBJECT)staticContext->AddSourceResourceRoot(item.key);
   if(!item.marker&&(item.value.m_Kind==VALUE_ARRAY||item.value.m_Kind==VALUE_OBJECT))staticContext->AddSourceResourceRoot(item.value);
  }
  out.stage="cold_static_context_prepare";staticContext->Prepare();out.staticContextPrepared=true;
  ownedValue=staticContext->Global();owned=static_cast<YYObjectBase*>(ownedValue.m_Pointer);
  call("variable_instance_set",{RValue(ids[0]),RValue("__stonksmp_native_global_owned"),ownedValue});
  Need(AurieSuccess(engine.GetArrayEntry(managed,1,ownedRoot))&&Writable(ownedRoot,sizeof(*ownedRoot)));*ownedRoot=ownedValue;
  call("variable_instance_set",{RValue(ids[0]),RValue("__stonksmp_native_global_roots"),managed});
  copies.mappedGraph=[&](const RValue& value){return staticContext->MappedValue(value);};
  // The completed DS memo was supplied as mapLeaf before Prepare. Its Repair
  // already remaps every scalar edge and VerifyOwned checks that mapping;
  // revisiting the entire graph here would repeat those same assignments.
  copies.RelinkData();for(const auto& root:dsRoots)call("variable_struct_set",{ownedValue,RValue(root.name),root.owned});
  out.ownedArrays=staticContext->stats.arrays;out.runtimeBootstrapFields=staticContext->stats.runtimeContainerEdges;
  copies.VerifyOwned();copies.VerifySources();verifyPoolSources();
  out.stage="cold_owned_pool_readback";
  for(const auto& record:poolRecords){const auto weak=staticContext->MappedValue(record.weak);Need(weak.m_Pointer!=record.weak.m_Pointer);
   Need(Image(own(weak,"adapter"))==Image(staticContext->MappedValue(record.adapter))&&Image(own(weak,"ds"))==Image(copies.TypedResource(record.ds)));
   Need(Image(call("variable_struct_get",{weak,RValue("ref")}))==Image(staticContext->MappedValue(record.target)));
   weakAccessor(weak);
  }
  out.coldObjectsBefore=coldBefore.Finish();
  const auto sourceRootParity=[&](){const auto find=s.originals[2].load(std::memory_order_acquire);Need(find);
   for(const auto& root:sourceRoots){auto* actual=find(reinterpret_cast<YYObjectBase*>(real),root.first);
    Need(actual!=nullptr,Code::PrivateChanged);Need(Memory(actual,sizeof(*actual)));
    Need(Image(*actual)==root.second,Code::PrivateChanged);}};
  sourceRootParity();
  // Source-proved new-game branch. Numeric0 is NOT equivalent to this string.
  out.stage="fresh_load_write";out.fieldName="load";out.fieldIndex=static_cast<unsigned>(sourceCount);out.nativeKind=static_cast<int>(VALUE_STRING);
  call("variable_struct_set",{ownedValue,RValue("load"),RValue("")});
  out.stage="fresh_load_read";out.nativeKind=-1;auto load=call("variable_struct_get",{ownedValue,RValue("load")});out.nativeKind=static_cast<int>(load.m_Kind);Need(load.m_Kind==VALUE_STRING&&load.ToString().empty());
  out.stage="select_only_new_control";activationTouched=true;
  for(unsigned i=0;i<2;++i){call("instance_deactivate_object",{RValue(ids[i])});Need(count()==1-i);}
  try{staticContext->Execute([&]{
   out.staticContextExecuted=true;
   const auto exchange=[](void* volatile* slot,void* value)noexcept{return InterlockedExchangePointer(slot,value);};
   detail::GlobalAliasLease lease(exchange,primary,exposed,real,owned);
   const auto identifyCreated=[&](){const auto n=count();Need(n==0||n==1);if(n==0)return;
    const auto id=Identity(call("instance_find",{controlType,RValue(0.0)}));Need(id>=100000&&id!=ids[0]&&id!=ids[1]);
    Need(Flag(call("instance_exists",{RValue(id)}))&&Identity(s.Member(RValue(id),"object_index"))==Identity(controlType));out.createdId=id;
    out.originalInvocationAttempted=marked(id,"__stonksmp_full_create_started");
    out.originalInvocationReturned=marked(id,"__stonksmp_full_create_returned");};
   try {
    out.stage="natural_original_create";Need(*primary==owned&&*exposed==owned);out.spawnAttempted=true;
    auto created=call("instance_create_depth",{RValue(0.0),RValue(0.0),RValue(0.0),controlType});out.spawnReturned=true;
    identifyCreated();Need(out.createdId==Identity(created)&&out.originalInvocationAttempted&&out.originalInvocationReturned,Code::NativeCallFailed);
    out.stage="constructed_own_fields";auto after=names(ownedValue);out.postFields=static_cast<unsigned>(after.second);
    Need(out.postFields>0&&*primary==owned&&*exposed==owned,Code::BindingChanged);
    if(fixedDisposableOpening){
     out.openingRequested=true;out.stage="fixed_native_opening";
     // This reference was wrapped from the actual Self at the native Create
     // boundary. No packet, integer-to-pointer cast, or fabricated instance.
     auto selfValue=s.Member(RValue(out.createdId),"__stonksmp_full_create_self");
     Need(selfValue.m_Kind==VALUE_OBJECT&&Memory(selfValue.m_Pointer,sizeof(void*)));
     auto* actual=static_cast<CInstance*>(selfValue.m_Pointer);Need(s.ObservedId(actual)==out.createdId);
     const bool defer=retainedOpening&&retainedOpening->deferUntilWarmup;
     if(!defer){
     const auto opening=retainedOpening?fixedDisposableOpening->RunRetainedGostart(actual,owned,out.createdId,*retainedOpening)
       :fixedDisposableOpening->RunDisposableGostart(actual,owned,out.createdId);
     out.openingStage=opening.stage;out.openingOriginalCalls=opening.originalCalls;
     out.registryIndex=opening.registryIndex;out.registryValueKind=opening.registryValueKind;
     out.countedDefinitions=opening.countedDefinitions;out.registryPerkId=opening.registryPerkId;
     out.numericComparison=opening.numericComparison;out.observedNumber=opening.observedNumber;
     out.expectedNumber=opening.expectedNumber;out.nativeUnlockPredicates=opening.nativeUnlockPredicates;
     out.driverUnlockMatched=opening.driverUnlockMatched;
     out.openingSaveCalls=opening.save.calls;out.openingReturned=opening.originalReturned;
     out.openingSaveDeferred=opening.saveDeferred;out.openingScopeClosed=opening.scopeClosed;
     out.selectedPerks=opening.selectedPerks;out.selectionMatched=opening.selectionMatched;
     out.nameBirthdayMatched=opening.nameBirthdayMatched;out.driverCarMatched=opening.driverCarMatched;
     out.debtorLoanMatched=opening.debtorLoanMatched;out.cashBefore=opening.cashBefore;out.cashAfter=opening.cashAfter;
     out.debtAfter=opening.debtAfter;out.moneyPlus=opening.moneyPlus;out.moneyDebt=opening.moneyDebt;
     Need(opening.originalCalls==1&&opening.originalReturned&&opening.saveDeferred&&opening.scopeClosed
          &&opening.selectedPerks==(retainedOpening&&retainedOpening->declaredCase==hostopening::RetainedOpeningCase::NativeNoPerks?0u:2u)
          &&opening.selectionMatched&&opening.nameBirthdayMatched
          &&opening.driverCarMatched&&opening.debtorLoanMatched,Code::NativeCallFailed);
     if(retaining){Need(opening.retainedCustodyReserved&&opening.retainedCustodyCompleted);retaining->finalized=true;}
     }else{out.openingDeferred=true;out.openingStage="awaiting_natural_selection";}
     if(retaining){
      retaining->keeper=roots[0];retaining->keeperId=ids[0];retaining->controller=actual;
      retaining->id=out.createdId;retaining->global=owned;retaining->primary=primary;retaining->exposed=exposed;
      retaining->opening=fixedDisposableOpening;
      retaining->copy=copy;retaining->restore=restore;retaining->coefficient=coefficient;retaining->wrap=compiledWrap;
      retaining->arrayEntry=reinterpret_cast<RValue*(*)(void*,int)>(base+Rva(RootArrayPins[0],s.steam));
      retaining->RecordRegistry();
      if(defer){Need(fixedDisposableOpening->RegisterRetainedConstruction(actual,owned,out.createdId,retainedOpening->identity));retaining->constructed=true;}
      else retaining->RecordFields();
      copy(retaining->rng.data());std::memcpy(&retaining->factor,coefficient,4);
      // The fresh controller is still active here. Its creation-only namespace
      // links can be dropped while preparation roots retain both Globals.
      for(const char* key:{"__stonksmp_native_global_roots","__stonksmp_native_global_owned"})
       call("variable_instance_set",{RValue(out.createdId),RValue(key),RValue()});
     }
    }
    out.code=Code::Completed;
   }catch(const Failure& failure){out.code=failure.code;}catch(...){out.code=Code::NativeCallFailed;}
   // Cleanup only the exact additionally observed controller. Other instances,
   // DS/graphics resources and borrowed aggregate effects are process-contained,
   // not claimed to be rolled back; root freezes and closes this test process.
   try{identifyCreated();if(out.createdId>=100000&&Flag(call("instance_exists",{RValue(out.createdId)}))){
     if(retaining&&out.code==Code::Completed)call("instance_deactivate_object",{RValue(out.createdId)});
     else call("instance_destroy",{RValue(out.createdId),RValue(false)});}
    out.removed=!retaining&&count()==0;
   }catch(...){out.removed=false;if(out.code==Code::Completed)out.code=Code::NativeCallFailed;}
  });}catch(const Failure& failure){if(out.code==Code::Pending||out.code==Code::Completed)out.code=failure.code;}
  catch(const std::exception&){out.staticContextFailureStage=staticContext->stats.stage;if(out.code==Code::Pending||out.code==Code::Completed)out.code=Code::NativeCallFailed;}
  catch(...){if(out.code==Code::Pending||out.code==Code::Completed)out.code=Code::NativeCallFailed;}
   // Observe the covered source state even when native construction/selection
   // failed. Both namespace/static leases have restored before this read-only
   // postflight; keep managed anchors alive and never turn an unobserved source into "unchanged".
   {
    const auto primaryCode=out.code;const auto* primaryStage=out.stage;
    const bool primaryFailed=primaryCode!=Code::Completed;
    out.sourcePostflightAttempted=true;out.stage="cold_object_postflight";
    try {
     coldobjects::Census coldAfter(&engine,real,owned,[](const void* p,std::size_t n){return Memory(p,n);});
     const auto find=s.originals[2].load(std::memory_order_acquire);Need(find);
     for(std::size_t i=0;i<sourceCount;++i){RValue* entry=nullptr;Need(AurieSuccess(engine.GetArrayEntry(sourceNames,i,entry))&&Memory(entry,sizeof(*entry))&&entry->m_Kind==VALUE_STRING);
      const auto name=entry->ToString();int slot=-1;Need(AurieSuccess(engine.GetVariableSlot(Object(real),name.c_str(),slot))&&slot>=0);
      auto* cell=find(reinterpret_cast<YYObjectBase*>(real),slot);Need(cell!=nullptr,Code::PrivateChanged);Need(Memory(cell,sizeof(*cell)));coldAfter.Observe(*cell);}
     coldAfter.Compare(coldBefore);out.coldObjectsAfter=coldAfter.Finish();out.censusCompleted=true;
     void* staticIndexCacheAfter=nullptr;std::memcpy(&staticIndexCacheAfter,staticIndexCacheSlot,sizeof(void*));
     out.staticIndexCachePointerChanged=staticIndexCacheBefore!=staticIndexCacheAfter;
     staticContext->VerifySources();out.staticSourcesVerified=true;
     copies.VerifySources();verifyPoolSources();sourceRootParity();out.coldSourcesUnchanged=true;
    }catch(const Failure& failure){
     out.coldSourcesChanged=failure.code==Code::PrivateChanged;
     out.coldSourcesReadFailed=!out.coldSourcesChanged;
     if(!primaryFailed)out.code=failure.code;
    }catch(const std::exception&){out.staticContextFailureStage=staticContext->stats.stage;
     const bool mismatch=out.staticContextFailureStage.find("unchanged")!=std::string::npos||out.staticContextFailureStage=="source_cache_restored"||out.staticContextFailureStage=="source_metadata_restored";
     out.coldSourcesChanged=mismatch;out.coldSourcesReadFailed=!mismatch;if(!primaryFailed)out.code=mismatch?Code::PrivateChanged:Code::NativeCallFailed;
    }catch(...){out.coldSourcesReadFailed=true;if(!primaryFailed)out.code=Code::NativeCallFailed;}
    if(primaryFailed){out.code=primaryCode;out.stage=primaryStage;}
   }
  if(retaining&&out.code==Code::Completed){
   out.stage="seal_retained_native_character";Need(out.staticSourcesVerified&&out.coldSourcesUnchanged);
   auto* persistent=retaining.get();runtimestatics::Bindings stable;stable.thread=s.thread;
   stable.readable=[persistent](const void* p,std::size_t n){return persistent->Readable(p,n);};
   stable.writable=[persistent](const void* p,std::size_t n){return persistent->Writeable(p,n);};
   stable.validate=[persistent](){return persistent->Validate();};
   stable.refreshRoots=[persistent](const std::vector<YYObjectBase*>& targets){persistent->RefreshRoots(targets);};
   retaining->statics=staticContext->Seal(std::move(stable));Need(retaining->statics&&retaining->statics->Healthy());
   retaining->sealed=true;
   // Genuine runtime root publication precedes release of every temporary
   // bundle/weak-target anchor. Clearing a root is not resource destruction.
   // Some preparation anchors contain native PROPERTY accessors. The public
   // instance setter dispatches those setters; release the verified own cell
   // directly instead. Undefined installs no new managed edge/barrier target.
   const auto releaseRoot=[&](const std::string& key){int slot=-1;
    Need(AurieSuccess(engine.GetVariableSlot(Object(roots[0]),key.c_str(),slot))&&slot>=0);
    const auto find=s.originals[2].load(std::memory_order_acquire);Need(find);
    auto* cell=find(reinterpret_cast<YYObjectBase*>(roots[0]),slot);Need(Writable(cell,sizeof(*cell)));*cell=RValue();};
   out.stage="release_retained_preparation_roots";
   for(unsigned i=0;i<anchors;++i)releaseRoot("__stonksmp_native_static_anchor_"+std::to_string(i));
   out.stage="release_retained_compiled_roots";
   for(unsigned i=0;i<compiledAnchors;++i)releaseRoot("__stonksmp_compiled_source_root_"+std::to_string(i));
   out.stage="publish_retained_runtime_owner";
   out.retained=true;s.retainedActors.push_back(std::move(retaining));
  }
 }catch(const Failure& failure){out.code=failure.code;}
 catch(const std::exception& error){out.code=Code::NativeCallFailed;
  if((!staticContext&&compiledStatics)||retainedOpening)out.staticContextFailureStage=std::string(error.what()).substr(0,256);
 }catch(...){out.code=Code::NativeCallFailed;}
 if(staticContext){out.staticContext=staticContext->stats;if(!out.staticContextPrepared&&out.staticContextFailureStage.empty())out.staticContextFailureStage=staticContext->stats.stage;}
 if(primary&&exposed&&real)out.aliasesRestored=*primary==real&&*exposed==real;
 if(activationTouched){try{
  for(const auto id:ids)if(id>=100000)call("instance_activate_object",{RValue(id)});
 }catch(...){out.controllersRestored=false;}}
 // Verify the original active selection even when preparation failed before
 // deactivation. No new controller existed if the spawn was never requested.
 if(ids[0]>=100000&&ids[1]>=100000){try{
  Need(count()==2);unsigned seen=0;for(unsigned i=0;i<2;++i){const auto id=Identity(call("instance_find",{controlType,RValue(i)}));
   Need(id==ids[0]||id==ids[1]);seen|=id==ids[0]?1u:2u;}
  Need(seen==3);out.controllersRestored=true;
 }catch(...){out.controllersRestored=false;}}
 if(!out.spawnAttempted)out.removed=true;
 if(rngCaptured){std::memcpy(coefficient,&coefficientBefore,4);restore(rngBefore.data());State after{};copy(after.data());
  out.rngRestored=after==rngBefore;std::uint32_t now=0;std::memcpy(&now,coefficient,4);out.coefficientRestored=now==coefficientBefore;}
 out.scopeClosed=(!out.staticContextExecuted||(out.staticContext.metadataRestored&&out.staticContext.cacheRestored))&&out.aliasesRestored&&out.rngRestored&&out.coefficientRestored&&out.controllersRestored&&(out.retained||out.removed)&&!s.active.load();
 if(out.code==Code::Completed){if(out.scopeClosed)out.stage=out.retained?"retained_native_character":"complete_disposable_observation";else out.code=Code::ScopeFault;}
 // All initialized statics/resources remain process-contained in this diagnostic.
 // This process is now spent; no subsequent broker/factory use is admitted.
 if((compiledAttempted||allocated||out.spawnAttempted)&&(!out.retained||out.code!=Code::Completed))s.failed=true;
 if(retainedOpening)s.retainedPreparation=false;
 return out;
}
RetainedSwitchResult NativeFieldContext::ObserveRetainedAtTitle(CInstance* title)noexcept{
 RetainedSwitchResult out;auto& s=*impl_;out.actors=static_cast<unsigned>(s.retainedActors.size());
 if(!s.opted)return out;if(GetCurrentThreadId()!=s.thread){out.code=Code::WrongThread;return out;}
 if(s.invoking||s.retainedPreparation){out.code=Code::Reentrant;return out;}
 if(s.failed||out.actors!=2){out.code=Code::Unsupported;return out;}
 s.invoking=true;struct End{bool& value;~End(){value=false;}}end{s.invoking};
 try{out.stage="retained_character_frame";Need(title&&s.ObservedId(title)>=100000&&s.Approved()&&s.Owns());
  out.distinctGlobals=s.retainedActors[0]->global!=s.retainedActors[1]->global;Need(out.distinctGlobals);
  auto& actor=*s.retainedActors[s.retainedVisits%2];out.characterFieldsMatched=actor.Visit();Need(out.characterFieldsMatched,Code::PrivateChanged);
  const auto& timing=actor.timing;out.visitMs=Impl::RetainedActor::Milliseconds(timing.visit);out.rootsMs=Impl::RetainedActor::Milliseconds(timing.roots);
  out.bodyMs=Impl::RetainedActor::Milliseconds(timing.body);out.readCheckMs=Impl::RetainedActor::Milliseconds(timing.reads);
  out.writeCheckMs=Impl::RetainedActor::Milliseconds(timing.writes);out.readChecks=timing.readCalls;out.writeChecks=timing.writeCalls;out.rootPublications=timing.publications;
  out.visits=++s.retainedVisits;out.aliasesRestored=true;out.rngRestored=true;out.code=Code::Completed;out.stage="retained_character_frame_matched";
 }catch(const Failure& failure){out.code=failure.code;s.failed=true;}catch(...){out.code=Code::NativeCallFailed;s.failed=true;}
 return out;
}
bool NativeFieldContext::BeginRetainedContinuation()noexcept{auto& s=*impl_;
 try{Need(s.opted&&!s.failed&&!s.invoking&&!s.continuation&&s.retainedActors.size()==2
    &&(s.retainedVisits>=120||s.retainedActors[0]->specification.deferUntilWarmup)
    &&GetCurrentThreadId()==s.thread&&s.Approved()&&s.Owns());
  auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
  for(const auto& pin:RetainedOuterEventPins)Need(Hash(base,pin,s.steam),Code::WrongBuild);
  Need(Hash(base,s.steam?RetainedSettlementSteam:RetainedSettlementGog,s.steam),Code::WrongBuild);
  auto& a=*s.retainedActors[0];Need(a.opening&&a.Validate());
  const auto control=a.Call("asset_get_index",{RValue("o_control")});
  Need(a.Call("instance_number",{control}).ToDouble()==2);
  // The only active controls here are the two constructor-suppressed keepers.
  // Retain their IDs before removing them from native event selection.
  std::array<std::int64_t,2> keepers{};for(unsigned i=0;i<2;++i)keepers[i]=Identity(a.Call("instance_find",{control,RValue(i)}));
  Need(keepers[0]!=keepers[1]&&(keepers[0]==a.keeperId||keepers[1]==a.keeperId));
  for(const auto id:keepers)a.Call("instance_deactivate_object",{RValue(id)});
  a.Call("instance_activate_object",{RValue(a.id)});
  Need(a.Call("instance_number",{control}).ToDouble()==1&&Identity(a.Call("instance_find",{control,RValue(0)}))==a.id);
  s.cursorType=a.Call("asset_get_index",{RValue("o_cursor")});Need(a.Call("instance_number",{s.cursorType}).ToDouble()==1);
  s.cursorId=Identity(a.Call("instance_find",{s.cursorType,RValue(0)}));Need(s.cursorId>=100000);
  a.InScope([&]{auto date=a.GlobalField("mydata");Need(Numeric(date));s.advancement.initialDate=date.ToDouble();s.initialMarket=s.ReadRetainedMarket(a);});
  s.continuation=true;return true;
 }catch(...){s.failed=true;return false;}
}
std::int64_t NativeFieldContext::RetainedWorldController()const noexcept{return impl_->continuation&&impl_->activeActor<impl_->retainedActors.size()?impl_->retainedActors[impl_->activeActor]->id:-1;}
std::int64_t NativeFieldContext::RetainedWorldCursor()const noexcept{return impl_->continuation?impl_->cursorId:-1;}
RetainedAdvanceResult NativeFieldContext::ContinueRetainedEvent(EngineCodeEvent& event,clockrate::NativeClockRate* clock)noexcept{
 auto& s=*impl_;auto out=s.advancement;out.originalReturned=false;out.scopeClosed=false;
 try{Need(s.continuation&&!s.failed&&!s.invoking&&GetCurrentThreadId()==s.thread&&clock&&!event.CalledOriginal());
  auto& actor=*s.retainedActors[s.activeActor];out.actor=s.activeActor;auto* self=std::get<0>(event.Arguments());auto* code=std::get<2>(event.Arguments());
  Need(self&&Memory(code,sizeof(*code))&&code->GetName()&&Memory(code->m_Functions,sizeof(YYGMLFuncs)));
  const auto* name=code->GetName();const Pin* selected=nullptr;unsigned eventKind=0;
  for(unsigned i=0;i<std::size(RetainedOuterEventPins);++i)if(ExactName(name,RetainedOuterEventPins[i].name)){selected=&RetainedOuterEventPins[i];eventKind=i;break;}
  Need(selected&&reinterpret_cast<const void*>(code->m_Functions->m_CodeFunction)
   ==reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+Rva(*selected,s.steam),Code::WrongBuild);
  const auto actual=s.ObservedId(self);Need(actual==(eventKind==2?s.cursorId:actor.id));
  if(eventKind==2){RValue type;Need(AurieSuccess(s.engine->GetBuiltin("object_index",self,NULL_INDEX,type))&&Identity(type)==Identity(s.cursorType));}
  s.invoking=true;struct EndInvocation{bool& value;~EndInvocation(){value=false;}}endInvocation{s.invoking};
  out.stage="retained_native_event";
  actor.InScope([&]{
   Need(actor.finalized?actor.opening->BeginRetainedExecution(actor.controller,actor.global,actor.id,actor.specification.identity)
    :actor.opening->BeginRetainedConstructionExecution(actor.controller,actor.global,actor.id,actor.specification.identity));
   bool clockEntered=false;bool executionEnded=false;
   struct Close{Impl::RetainedActor& actor;clockrate::NativeClockRate* clock;bool& entered;bool& ended;RetainedAdvanceResult& result;
    ~Close(){if(entered)clock->Leave();if(!ended){const auto boundary=actor.opening->EndRetainedExecution();result.saveBoundary|=boundary.attemptedSaveBoundary;}}}close{actor,clock,clockEntered,executionEnded,out};
   if(eventKind==0){Need(clock->Enter(s.thread,s.activeActor==0||s.clientDayRunning));clockEntered=true;}
   try{event.Call();out.originalReturned=true;}catch(...){event.Override(true);throw;}
   if(clockEntered){clock->Leave();clockEntered=false;}
   const auto execution=actor.opening->EndRetainedExecution();executionEnded=true;
   out.saveBoundary=execution.attemptedSaveBoundary;
   Need(execution.entered&&execution.closed&&!execution.rejected&&!execution.attemptedSaveBoundary,Code::NativeCallFailed);
   if(eventKind==0)++out.steps;else if(eventKind==1)++out.alarms;else ++out.cursorSteps;
   const auto number=[&](const RValue& value){Need(Numeric(value));return value.ToDouble();};const RValue key(actor.id);
   out.onlyload=number(s.Member(key,"onlyload"));out.timer=number(s.Member(key,"timer"));out.date=number(actor.GlobalField("mydata"));
   out.startgame2=number(s.Member(key,"startgame2"));out.newday=number(s.Member(key,"newday"));out.startmode=number(actor.GlobalField("startmode"));
   out.cash=number(actor.GlobalField("money"));out.debt=number(actor.GlobalField("dolg"));
   if(s.birthClockBound&&s.activeActor==1&&!s.clientDayRunning){
    out.birthClockBound=true;out.guestViewSteps=out.steps-s.guestViewInitialSteps;
    Need(out.date==out.boundDate&&out.timer==s.retainedHostWorld->clock.timer&&out.startgame2==0&&out.newday==0
     &&actor.MatchFields(),Code::PrivateChanged);
    const auto first=actor.GlobalField("newgame_first_turn");Need(Flag(first),Code::PrivateChanged);
    out.guestViewObserved=out.guestViewSteps>=120&&out.alarms>s.finalizerAlarmBaseline;
   }
   out.selectionObserved=!actor.finalized&&out.steps>0&&out.onlyload<0&&out.startmode==1
    &&out.startgame2==1&&out.newday==0&&out.date==out.initialDate;
   out.finalized=actor.finalized;
   const bool ready=actor.finalized&&out.steps&&out.alarms>s.finalizerAlarmBaseline
    &&out.onlyload<0&&out.startgame2==0&&out.newday==0&&out.startmode==0;
   if(ready&&!out.warmupObserved){out.warmupObserved=true;out.readyDate=out.date;out.warmupSteps=out.steps;s.initialMarket=s.ReadRetainedMarket(actor);}
   // Native startup reconstructs historical days. It is not a regular-clock
   // rollover. Only a later date beyond the completed warmup boundary counts.
   out.dateAdvanced=out.warmupObserved&&ready&&out.steps>out.warmupSteps&&out.date>out.readyDate;
   if(out.dateAdvanced)out.marketChanged=s.ReadRetainedMarket(actor)!=s.initialMarket;
  });
  out.code=Code::Completed;out.scopeClosed=true;out.stage=out.dateAdvanced?"retained_native_day_observed":"retained_native_warmup_observed";
 }catch(const Failure& failure){out.code=failure.code;s.failed=true;}
 catch(const std::exception& error){out.code=Code::NativeCallFailed;out.failure=std::string(error.what()).substr(0,160);s.failed=true;}
 catch(...){out.code=Code::NativeCallFailed;s.failed=true;}
 if(out.code!=Code::Completed&&!event.CalledOriginal())event.Override(true);
 s.advancement=out;return out;
}
RetainedAdvanceResult NativeFieldContext::FinalizeRetainedSelection()noexcept{
 auto& s=*impl_;auto out=s.advancement;out.scopeClosed=false;out.originalReturned=false;
 try{Need(s.continuation&&!s.failed&&!s.invoking&&GetCurrentThreadId()==s.thread&&out.selectionObserved);
  auto& actor=*s.retainedActors[s.activeActor];out.actor=s.activeActor;
  Need(actor.constructed&&!actor.finalized&&actor.specification.deferUntilWarmup);
  Need(s.activeActor==0||out.sharedBound,Code::BindingChanged);
  s.invoking=true;struct EndInvocation{bool& value;~EndInvocation(){value=false;}}endInvocation{s.invoking};
  out.stage="finalize_native_selection_after_warmup";
  actor.InScope([&]{
   const auto opening=actor.opening->RunRetainedGostart(actor.controller,actor.global,actor.id,actor.specification);
   out.stage=opening.stage;out.originalReturned=opening.originalReturned;
   out.finalizers=opening.originalCalls;out.selectedPerks=opening.selectedPerks;
   out.finalCashBefore=opening.cashBefore;out.finalCashAfter=opening.cashAfter;out.finalDebtAfter=opening.debtAfter;
   if(!opening.retainedCustodyCompleted)out.failure=std::string(opening.stage)+" save="+opening.save.stage
    +" kind="+std::to_string(opening.registryValueKind)+" index="+std::to_string(opening.registryIndex)
    +" observed="+std::to_string(opening.observedNumber)+" expected="+std::to_string(opening.expectedNumber);
   Need(opening.retainedCustodyReserved&&opening.retainedCustodyCompleted&&opening.originalCalls==1&&opening.originalReturned
    &&opening.saveDeferred&&opening.scopeClosed&&opening.selectionMatched&&opening.nameBirthdayMatched
    &&opening.driverCarMatched&&opening.debtorLoanMatched,Code::NativeCallFailed);
   const auto expected=actor.specification.declaredCase==hostopening::RetainedOpeningCase::DriverDebtor?2u:0u;Need(opening.selectedPerks==expected);
   actor.finalized=true;actor.RecordFields();out.finalized=true;s.finalizerAlarmBaseline=out.alarms;
   out.originalReturned=true;out.cash=opening.cashAfter;out.debt=opening.debtAfter;
   out.selectionObserved=false;out.warmupObserved=false;out.dateAdvanced=false;out.marketChanged=false;out.readyDate=0;out.warmupSteps=0;
   const auto date=actor.GlobalField("mydata");Need(Numeric(date));out.initialDate=date.ToDouble();s.initialMarket=s.ReadRetainedMarket(actor);
  });
  out.code=Code::Completed;out.scopeClosed=true;out.stage="native_selection_finalized_after_warmup";
 }catch(const Failure& failure){out.code=failure.code;s.failed=true;}
 catch(const std::exception& error){out.code=Code::NativeCallFailed;out.failure=std::string(error.what()).substr(0,160);s.failed=true;}
 catch(...){out.code=Code::NativeCallFailed;s.failed=true;}
 s.advancement=out;return out;
}
RetainedAdvanceResult NativeFieldContext::BeginRetainedGuestWarmup()noexcept{
 auto& s=*impl_;RetainedAdvanceResult out;out.stage="capture_retained_host_world";
 try{Need(s.continuation&&!s.failed&&!s.invoking&&s.activeActor==0&&s.retainedActors.size()==2
   &&s.advancement.dateAdvanced&&s.advancement.marketChanged&&s.advancement.scopeClosed
   &&GetCurrentThreadId()==s.thread&&!s.retainedHostWorld);
  auto& a=*s.retainedActors[0];auto& b=*s.retainedActors[1];
  Need(a.finalized&&b.constructed&&!b.finalized&&b.specification.deferUntilWarmup&&a.Validate()&&b.Validate());
  s.retainedHostAdvance=s.advancement;
  s.invoking=true;struct EndInvocation{bool& value;~EndInvocation(){value=false;}}endInvocation{s.invoking};
  // Diagnostic-local keys only; this trusted native value capture does not
  // establish server authorization or publish a world/financial Ready grant.
  s.retainedWorldContext.world=a.specification.identity.world;
  s.retainedWorldContext.session[0]=2;s.retainedWorldContext.connectionGeneration=1;
  a.InScope([&]{clientworld::NativeClientWorld mirror(s.engine,s.steam);
   Need(mirror.BindEngineThread(s.thread)&&mirror.BindHost(s.retainedWorldContext,a.id),Code::BindingChanged);
   clientworld::Result result;s.retainedHostWorld=mirror.ReadHost(1,1,&result);out.stage=result.stage;
   Need(s.retainedHostWorld.has_value()&&result.code==clientworld::Code::Captured,Code::NativeCallFailed);
   out.stage="capture_retained_opening_inputs";s.CaptureRetainedOpeningWorld(a);a.RecordFields();
   out.stage="capture_retained_host_clock_phase";unsigned i=0;for(const char* field:{"startgame2","newday","mymonth","myweekday","myday"}){
    const auto value=s.Member(RValue(a.id),field);Need(Numeric(value));s.retainedHostPhase[i++]=value.ToDouble();}
   const auto& calendar=s.retainedHostWorld->clock;
   Need(s.retainedHostPhase==std::array<double,5>{0,0,static_cast<double>(calendar.month),static_cast<double>(calendar.weekday),static_cast<double>(calendar.day)},Code::BindingChanged);
  });
  out.stage="activate_retained_guest_selection";
  a.Call("instance_deactivate_object",{RValue(a.id)});b.Call("instance_activate_object",{RValue(b.id)});
  const auto control=b.Call("asset_get_index",{RValue("o_control")});
  Need(b.Call("instance_number",{control}).ToDouble()==1&&Identity(b.Call("instance_find",{control,RValue(0)}))==b.id);
  s.activeActor=1;s.finalizerAlarmBaseline=0;out.actor=1;
  b.InScope([&]{
   Need(b.opening->BeginRetainedConstructionExecution(b.controller,b.global,b.id,b.specification.identity));
   bool ended=false;struct End{Impl::RetainedActor& actor;bool& ended;~End(){if(!ended)actor.opening->EndRetainedExecution();}}close{b,ended};
   s.retainedGuestMirror=std::make_unique<clientworld::NativeClientWorld>(s.engine,s.steam);
   Need(s.retainedGuestMirror->BindEngineThread(s.thread)
    &&s.retainedGuestMirror->BindConstructedGuest(s.retainedWorldContext,b.id),Code::BindingChanged);
   const auto applied=s.retainedGuestMirror->ApplyHost(s.retainedWorldContext,*s.retainedHostWorld);out.stage=applied.stage;
   Need(applied.code==clientworld::Code::Applied&&!applied.rolledBack,Code::NativeCallFailed);
   out.stage="import_retained_opening_inputs";s.ApplyRetainedOpeningWorld(b);
   const auto date=b.GlobalField("mydata");Need(Numeric(date)&&date.ToDouble()==s.retainedHostWorld->clock.nativeDate);
   out.initialDate=date.ToDouble();out.sharedBound=true;out.boundDate=date.ToDouble();
   out.boundCompanies=static_cast<unsigned>(s.retainedHostWorld->companies.size());s.initialMarket=s.ReadRetainedMarket(b);
   const auto execution=b.opening->EndRetainedExecution();ended=true;
   Need(execution.entered&&execution.closed&&!execution.rejected&&!execution.attemptedSaveBoundary);
  });
  out.code=Code::Completed;out.scopeClosed=true;out.stage="retained_guest_selection_activated";
 }catch(const Failure& failure){out.code=failure.code;s.failed=true;}
 catch(const std::exception& error){out.code=Code::NativeCallFailed;out.failure=std::string(error.what()).substr(0,160);s.failed=true;}
 catch(...){out.code=Code::NativeCallFailed;s.failed=true;}
 s.advancement=out;return out;
}
RetainedAdvanceResult NativeFieldContext::BindRetainedSelectionWorld()noexcept{
 auto& s=*impl_;auto out=s.advancement;out.scopeClosed=false;out.stage="bind_retained_guest_selection_world";
 try{Need(s.continuation&&!s.failed&&!s.invoking&&s.activeActor==1&&out.selectionObserved&&out.sharedBound
   &&s.retainedHostWorld&&s.retainedGuestMirror&&s.retainedGuestMirror->HasAppliedGuestFrame()&&GetCurrentThreadId()==s.thread);
  auto& b=*s.retainedActors[1];Need(b.constructed&&!b.finalized);
  s.invoking=true;struct EndInvocation{bool& value;~EndInvocation(){value=false;}}endInvocation{s.invoking};
  b.InScope([&]{
   clientworld::NativeClientWorld mirror(s.engine,s.steam);
   Need(mirror.BindEngineThread(s.thread)&&mirror.BindHost(s.retainedWorldContext,b.id));
   clientworld::Result read;const auto frame=mirror.ReadHost(s.retainedHostWorld->sequence,s.retainedHostWorld->economicRevision,&read);out.stage=read.stage;
   Need(frame&&*frame==*s.retainedHostWorld,Code::PrivateChanged);
   for(const auto& [name,data]:s.retainedOpeningWorld)
    Need(s.CaptureOpeningField(b,name.c_str(),b.GlobalField(name.c_str()))==data,Code::PrivateChanged);
   const auto date=b.GlobalField("mydata");Need(Numeric(date)&&date.ToDouble()==s.retainedHostWorld->clock.nativeDate);
   out.sharedBound=true;out.boundDate=date.ToDouble();out.boundCompanies=static_cast<unsigned>(s.retainedHostWorld->companies.size());
  });
  out.code=Code::Completed;out.scopeClosed=true;out.stage="retained_guest_world_bound_before_finalizer";
 }catch(const Failure& failure){out.code=failure.code;s.failed=true;}
 catch(const std::exception& error){out.code=Code::NativeCallFailed;out.failure=std::string(error.what()).substr(0,160);s.failed=true;}
 catch(...){out.code=Code::NativeCallFailed;s.failed=true;}
 s.advancement=out;return out;
}
RetainedAdvanceResult NativeFieldContext::VerifyRetainedWorldBinding()noexcept{
 auto& s=*impl_;auto out=s.advancement;out.scopeClosed=false;out.stage="verify_retained_world_binding";
 try{Need(s.continuation&&!s.failed&&!s.invoking&&s.activeActor==1&&out.sharedBound&&out.finalized
   &&s.retainedHostWorld&&GetCurrentThreadId()==s.thread);
  auto& a=*s.retainedActors[0];auto& b=*s.retainedActors[1];
  s.invoking=true;struct EndInvocation{bool& value;~EndInvocation(){value=false;}}endInvocation{s.invoking};
  b.InScope([&]{clientworld::NativeClientWorld mirror(s.engine,s.steam);
   Need(mirror.BindEngineThread(s.thread)&&mirror.BindHost(s.retainedWorldContext,b.id));
   clientworld::Result result;auto frame=mirror.ReadHost(s.retainedHostWorld->sequence,s.retainedHostWorld->economicRevision,&result);out.stage=result.stage;Need(frame.has_value());
   // Gostart's native timer reset is expected. No Step/Other10 is admitted
   // after guest finalization; a second world day must never be manufactured.
   Need(frame->clock.timer==(s.birthClockBound?s.retainedHostWorld->clock.timer:0));frame->clock.timer=s.retainedHostWorld->clock.timer;
   Need(*frame==*s.retainedHostWorld,Code::PrivateChanged);Need(b.MatchFields(),Code::PrivateChanged);
   for(const auto& [name,data]:s.retainedOpeningWorld)
    Need(s.CaptureOpeningField(b,name.c_str(),b.GlobalField(name.c_str()))==data,Code::PrivateChanged);
   out.stage="verify_retained_guest_loan_date";
   auto loans=b.GlobalField("loans");Need(s.DataSize(loans,1)==1);auto loan=s.DataEntry(loans,0);
   const auto issued=b.Call("variable_struct_get",{loan,RValue("iss")});const auto accrual=b.GlobalField("loan_accr_day");
   const auto close=b.GlobalField("loan_close_key");Need(Numeric(issued)&&Numeric(accrual)&&Numeric(close));
   const auto& calendar=s.retainedHostWorld->clock;
   const auto civil=std::chrono::year(static_cast<int>(calendar.year))/std::chrono::month(calendar.month)/std::chrono::day(calendar.day);
   Need(civil.ok());const auto expected=static_cast<double>(std::chrono::sys_days(civil).time_since_epoch().count());
   Need(issued.ToDouble()==expected&&accrual.ToDouble()==expected
    &&close.ToDouble()==static_cast<double>(calendar.year*12+calendar.month-1),Code::PrivateChanged);
   out.loanIssuedDay=issued.ToDouble();out.loanAccrualDay=accrual.ToDouble();out.loanDateMatched=true;
  });
  b.Call("instance_deactivate_object",{RValue(b.id)});a.Call("instance_activate_object",{RValue(a.id)});
  a.InScope([&]{clientworld::NativeClientWorld mirror(s.engine,s.steam);
   Need(mirror.BindEngineThread(s.thread)&&mirror.BindHost(s.retainedWorldContext,a.id));
   clientworld::Result result;auto frame=mirror.ReadHost(s.retainedHostWorld->sequence,s.retainedHostWorld->economicRevision,&result);out.stage=result.stage;
   Need(frame&&*frame==*s.retainedHostWorld&&a.MatchFields(),Code::PrivateChanged);
   for(const auto& [name,data]:s.retainedOpeningWorld)
    Need(s.CaptureOpeningField(a,name.c_str(),a.GlobalField(name.c_str()))==data,Code::PrivateChanged);
  });
  s.activeActor=0;out.hostUnchanged=true;out.code=Code::Completed;out.scopeClosed=true;out.stage="retained_shared_world_finalizer_verified";
 }catch(const Failure& failure){out.code=failure.code;s.failed=true;}
 catch(const std::exception& error){out.code=Code::NativeCallFailed;out.failure=std::string(error.what()).substr(0,160);s.failed=true;}
 catch(...){out.code=Code::NativeCallFailed;s.failed=true;}
 s.advancement=out;return out;
}
RetainedAdvanceResult NativeFieldContext::BeginRetainedGuestView()noexcept{
 auto& s=*impl_;auto out=s.advancement;out.scopeClosed=false;out.stage="bind_retained_multiplayer_birth_clock";
 try{Need(s.continuation&&!s.failed&&!s.invoking&&s.activeActor==0&&out.sharedBound&&out.finalized
   &&out.hostUnchanged&&out.loanDateMatched&&s.retainedHostWorld&&s.retainedGuestMirror
   &&!s.birthClockAttempted&&!s.birthClockBound&&GetCurrentThreadId()==s.thread);
  auto& a=*s.retainedActors[0];auto& b=*s.retainedActors[1];Need(a.finalized&&b.finalized);
  s.birthClockAttempted=true;s.invoking=true;struct EndInvocation{bool& value;~EndInvocation(){value=false;}}endInvocation{s.invoking};
  a.InScope([&]{Need(a.MatchFields(),Code::PrivateChanged);unsigned i=0;
   for(const char* name:{"startgame2","newday","mymonth","myweekday","myday"}){
    const auto value=s.Member(RValue(a.id),name);Need(Numeric(value)&&value.ToDouble()==s.retainedHostPhase[i++],Code::BindingChanged);}
   const auto date=a.GlobalField("mydata");Need(Numeric(date)&&date.ToDouble()==s.retainedHostWorld->clock.nativeDate);
   clientworld::NativeClientWorld mirror(s.engine,s.steam);
   Need(mirror.BindEngineThread(s.thread)&&mirror.BindHost(s.retainedWorldContext,a.id));
   clientworld::Result read;auto next=mirror.ReadHost(s.retainedHostWorld->sequence+1,s.retainedHostWorld->economicRevision,&read);
   Need(next.has_value());auto previous=*s.retainedHostWorld;previous.sequence=next->sequence;
   Need(*next==previous,Code::PrivateChanged);s.retainedHostWorld=std::move(next);
  });
  a.Call("instance_deactivate_object",{RValue(a.id)});b.Call("instance_activate_object",{RValue(b.id)});s.activeActor=1;
  b.InScope([&]{
   Need(b.opening->BeginRetainedExecution(b.controller,b.global,b.id,b.specification.identity));
   bool ended=false;struct End{Impl::RetainedActor& actor;bool& ended;~End(){if(!ended)actor.opening->EndRetainedExecution();}}close{b,ended};
   Need(b.MatchFields(),Code::PrivateChanged);const auto first=b.GlobalField("newgame_first_turn");Need(Flag(first));
   const std::array<const char*,5> fields{"startgame2","newday","mymonth","myweekday","myday"};std::array<RValue,5> before;
   for(unsigned i=0;i<fields.size();++i){before[i]=s.Member(RValue(b.id),fields[i]);Need(Numeric(before[i]));}
   Need(before[0].ToDouble()==1&&before[1].ToDouble()==1);
   out.stage="mirror_retained_birth_clock";
   const auto mirrored=s.retainedGuestMirror->ApplyHost(s.retainedWorldContext,*s.retainedHostWorld);
   Need(mirrored.code==clientworld::Code::Applied&&!mirrored.rolledBack,Code::NativeCallFailed);
   out.stage="adopt_completed_host_clock_phase";unsigned writes=0;
   try{
    // These are observed host timeline markers and date-derived UI caches,
    // not a fabricated private-day completion. First-turn state stays private.
    for(unsigned i=0;i<fields.size();++i){++writes;b.Call("variable_instance_set",{RValue(b.id),RValue(fields[i]),RValue(s.retainedHostPhase[i])});}
    for(unsigned i=0;i<fields.size();++i){const auto value=s.Member(RValue(b.id),fields[i]);Need(Numeric(value)&&value.ToDouble()==s.retainedHostPhase[i],Code::PrivateChanged);}
    Need(Image(b.GlobalField("newgame_first_turn"))==Image(first)&&b.MatchFields(),Code::PrivateChanged);
   }catch(...){for(unsigned i=writes;i>0;--i)b.Call("variable_instance_set",{RValue(b.id),RValue(fields[i-1]),before[i-1]});throw;}
   const auto execution=b.opening->EndRetainedExecution();ended=true;
   Need(execution.entered&&execution.closed&&!execution.rejected&&!execution.attemptedSaveBoundary);
  });
  s.birthClockBound=true;s.guestViewInitialSteps=out.steps;out.birthClockBound=true;out.guestViewSteps=0;
  out.warmupObserved=false;out.dateAdvanced=false;out.marketChanged=false;out.readyDate=0;out.warmupSteps=0;
  out.code=Code::Completed;out.scopeClosed=true;out.stage="retained_multiplayer_birth_clock_bound";
 }catch(const Failure& failure){out.code=failure.code;s.failed=true;}
 catch(const std::exception& error){out.code=Code::NativeCallFailed;out.failure=std::string(error.what()).substr(0,160);s.failed=true;}
 catch(...){out.code=Code::NativeCallFailed;s.failed=true;}
 s.advancement=out;return out;
}
bool NativeFieldContext::RetainedGuestViewActive()const noexcept{return impl_->birthClockBound&&impl_->activeActor==1&&!impl_->clientDayRunning;}
RetainedAdvanceResult NativeFieldContext::VerifyRetainedGuestView()noexcept{
 auto& s=*impl_;
 if(!s.birthClockBound||!s.advancement.guestViewObserved){auto result=s.advancement;result.code=Code::Unsupported;return result;}
 auto result=VerifyRetainedWorldBinding();if(result.code==Code::Completed)result.stage="retained_guest_view_without_extra_world_day_verified";
 s.advancement=result;return result;
}
RetainedAdvanceResult NativeFieldContext::BeginRetainedNextHostDay(bool trustedClientExperiment)noexcept{
 auto& s=*impl_;auto out=s.advancement;out.scopeClosed=false;out.stage="resume_retained_host_next_day";
 try{Need(s.continuation&&!s.failed&&!s.invoking&&s.activeActor==0&&s.birthClockBound
   &&out.guestViewObserved&&out.hostUnchanged&&s.retainedHostWorld&&GetCurrentThreadId()==s.thread);
  auto& a=*s.retainedActors[0];auto& b=*s.retainedActors[1];Need(a.finalized&&b.finalized&&a.Validate()&&!s.retainedLoanDay);
  Need(!s.trustedClientExperiment&&!s.clientDayRunning&&!s.clientDayCompleted);
  s.trustedClientExperiment=trustedClientExperiment;s.retainedGuestAdvance=out;
  s.invoking=true;struct EndInvocation{bool& value;~EndInvocation(){value=false;}}endInvocation{s.invoking};
  a.InScope([&]{Need(a.MatchFields(),Code::PrivateChanged);
   Need(a.opening->BeginRetainedExecution(a.controller,a.global,a.id,a.specification.identity));
   bool ended=false;struct End{Impl::RetainedActor& actor;bool& ended;~End(){if(!ended)actor.opening->EndRetainedExecution();}}close{a,ended};
   clientworld::NativeClientWorld mirror(s.engine,s.steam);Need(mirror.BindEngineThread(s.thread)&&mirror.BindHost(s.retainedWorldContext,a.id));
   clientworld::Result status;const auto frame=mirror.ReadHost(s.retainedHostWorld->sequence,s.retainedHostWorld->economicRevision,&status);
   out.stage=status.stage;Need(frame&&*frame==*s.retainedHostWorld,Code::PrivateChanged);
   out=s.retainedHostAdvance;out.actor=0;out.readyDate=frame->clock.nativeDate;out.initialDate=frame->clock.nativeDate;
   out.warmupSteps=out.steps;out.warmupObserved=true;out.dateAdvanced=false;out.marketChanged=false;
   s.initialMarket=s.ReadRetainedMarket(a);
   if(!s.trustedClientExperiment){characterloanday::NativeCharacterLoanDay observer(s.engine,s.steam,true);Need(observer.BindEngineThread(s.thread));
   const auto baseline=observer.Bind(a.controller,a.global,a.id,a.specification.identity,Impl::LoanDay(*frame));
   if(baseline.code!=characterloanday::Code::Bound)out.failure=Impl::LoanFailure(baseline);
   Need(baseline.code==characterloanday::Code::Bound&&baseline.beforeCaptured,Code::NativeCallFailed);
   s.retainedHostLoanBefore=baseline.before;}
   const auto execution=a.opening->EndRetainedExecution();ended=true;
   Need(execution.entered&&execution.closed&&!execution.rejected&&!execution.attemptedSaveBoundary);
  });
  if(!s.trustedClientExperiment){
  a.Call("instance_deactivate_object",{RValue(a.id)});b.Call("instance_activate_object",{RValue(b.id)});s.activeActor=1;
  b.InScope([&]{
   Need(b.opening->BeginRetainedExecution(b.controller,b.global,b.id,b.specification.identity));
   bool ended=false;struct End{Impl::RetainedActor& actor;bool& ended;~End(){if(!ended)actor.opening->EndRetainedExecution();}}close{b,ended};
   s.retainedLoanDay=std::make_unique<characterloanday::NativeCharacterLoanDay>(s.engine,s.steam,true);Need(s.retainedLoanDay->BindEngineThread(s.thread));
   s.retainedLoanBaseline=Impl::LoanDay(*s.retainedHostWorld);
   const auto baseline=s.retainedLoanDay->Bind(b.controller,b.global,b.id,b.specification.identity,*s.retainedLoanBaseline);
   if(baseline.code!=characterloanday::Code::Bound)out.failure=Impl::LoanFailure(baseline);
   out.stage=baseline.stage;Need(baseline.code==characterloanday::Code::Bound&&baseline.beforeCaptured,Code::NativeCallFailed);
   const auto execution=b.opening->EndRetainedExecution();ended=true;
   Need(execution.entered&&execution.closed&&!execution.rejected&&!execution.attemptedSaveBoundary);
  });
  b.Call("instance_deactivate_object",{RValue(b.id)});a.Call("instance_activate_object",{RValue(a.id)});s.activeActor=0;
  }
  out.code=Code::Completed;out.scopeClosed=true;out.stage="retained_host_awaiting_next_native_day";
 }catch(const Failure& failure){out.code=failure.code;s.failed=true;}
 catch(const std::exception& error){out.code=Code::NativeCallFailed;out.failure=std::string(error.what()).substr(0,160);s.failed=true;}
 catch(...){out.code=Code::NativeCallFailed;s.failed=true;}
 s.advancement=out;return out;
}
RetainedAdvanceResult NativeFieldContext::ApplyRetainedLoanDay()noexcept{
 auto& s=*impl_;auto out=s.advancement;out.scopeClosed=false;out.stage="capture_next_host_day_for_loan";
 try{Need(s.continuation&&!s.failed&&!s.invoking&&s.activeActor==0&&s.retainedLoanDay&&s.retainedLoanBaseline
   &&s.retainedHostLoanBefore&&s.retainedHostWorld&&out.dateAdvanced&&GetCurrentThreadId()==s.thread);
  auto& a=*s.retainedActors[0];auto& b=*s.retainedActors[1];
  s.invoking=true;struct EndInvocation{bool& value;~EndInvocation(){value=false;}}endInvocation{s.invoking};
  a.InScope([&]{
   Need(a.opening->BeginRetainedExecution(a.controller,a.global,a.id,a.specification.identity));
   bool ended=false;struct End{Impl::RetainedActor& actor;bool& ended;~End(){if(!ended)actor.opening->EndRetainedExecution();}}close{a,ended};
   clientworld::NativeClientWorld mirror(s.engine,s.steam);
   Need(mirror.BindEngineThread(s.thread)&&mirror.BindHost(s.retainedWorldContext,a.id));
   clientworld::Result read;auto next=mirror.ReadHost(s.retainedHostWorld->sequence+1,s.retainedHostWorld->economicRevision+1,&read);out.stage=read.stage;
   Need(next&&next->clock.nativeDate-s.retainedHostWorld->clock.nativeDate==1,Code::BindingChanged);
   s.retainedHostWorld=std::move(next);s.CaptureRetainedOpeningWorld(a);a.RecordFields();
   characterloanday::NativeCharacterLoanDay observer(s.engine,s.steam,true);Need(observer.BindEngineThread(s.thread));
   const auto observed=observer.Bind(a.controller,a.global,a.id,a.specification.identity,Impl::LoanDay(*s.retainedHostWorld));
   if(observed.code!=characterloanday::Code::Bound)out.failure=Impl::LoanFailure(observed);
   out.stage=observed.stage;Need(observed.code==characterloanday::Code::Bound&&observed.beforeCaptured,Code::NativeCallFailed);
   const auto execution=a.opening->EndRetainedExecution();ended=true;
   Need(execution.entered&&execution.closed&&!execution.rejected&&!execution.attemptedSaveBoundary);
  });
  a.Call("instance_deactivate_object",{RValue(a.id)});b.Call("instance_activate_object",{RValue(b.id)});s.activeActor=1;out.actor=1;
  b.InScope([&]{
   Need(b.opening->BeginRetainedExecution(b.controller,b.global,b.id,b.specification.identity));
   bool ended=false;struct End{Impl::RetainedActor& actor;bool& ended;~End(){if(!ended)actor.opening->EndRetainedExecution();}}close{b,ended};
   out.stage="mirror_host_day_before_private_loan";
   const auto mirrored=s.retainedGuestMirror->ApplyHost(s.retainedWorldContext,*s.retainedHostWorld);
   Need(mirrored.code==clientworld::Code::Applied&&!mirrored.rolledBack,Code::NativeCallFailed);s.ApplyRetainedOpeningWorld(b);
   characterloanday::DayToken token;token.owner=b.specification.identity;token.previous=*s.retainedLoanBaseline;token.current=Impl::LoanDay(*s.retainedHostWorld);
   const auto applied=s.retainedLoanDay->RunNextDay(b.controller,b.global,b.id,token);out.stage=applied.stage;
   if(applied.code!=characterloanday::Code::PartialApplied)out.failure=Impl::LoanFailure(applied);
   Need(applied.code==characterloanday::Code::PartialApplied&&applied.originalCalls==1&&applied.returned&&applied.beforeCaptured&&applied.afterCaptured,Code::NativeCallFailed);
   const auto debt=static_cast<unsigned>(characterloanday::Field::Debt);const auto money=static_cast<unsigned>(characterloanday::Field::Money);
   out.loanDebtBefore=characterloanday::Numeric(applied.before.globals[debt]);out.loanDebtAfter=characterloanday::Numeric(applied.after.globals[debt]);
   out.loanInterestBefore=applied.before.accrued;out.loanInterestAfter=applied.after.accrued;
   Need(out.loanDebtAfter>out.loanDebtBefore&&out.loanInterestAfter>out.loanInterestBefore,Code::PrivateChanged);
   const auto replay=s.retainedLoanDay->RunNextDay(b.controller,b.global,b.id,token);out.stage=replay.stage;
   Need(replay.code==characterloanday::Code::Duplicate&&replay.originalCalls==0&&!replay.attempted&&replay.beforeCaptured&&replay.afterCaptured
    &&replay.before.globals==applied.after.globals&&replay.after.globals==applied.after.globals
    &&replay.before.loans==applied.after.loans&&replay.after.loans==applied.after.loans,Code::NativeCallFailed);
   clientworld::NativeClientWorld mirror(s.engine,s.steam);Need(mirror.BindEngineThread(s.thread)&&mirror.BindHost(s.retainedWorldContext,b.id));
   clientworld::Result read;const auto frame=mirror.ReadHost(s.retainedHostWorld->sequence,s.retainedHostWorld->economicRevision,&read);
   Need(frame&&*frame==*s.retainedHostWorld,Code::PrivateChanged);
   for(const auto& [name,data]:s.retainedOpeningWorld)Need(s.CaptureOpeningField(b,name.c_str(),b.GlobalField(name.c_str()))==data,Code::PrivateChanged);
   out.cash=characterloanday::Numeric(applied.after.globals[money]);out.debt=out.loanDebtAfter;out.date=token.current.nativeDate;out.boundDate=out.date;
   out.loanDayApplied=true;out.loanDayDuplicate=true;out.loanDayCalls=applied.originalCalls;out.hostUnchanged=false;b.RecordFields();
   const auto execution=b.opening->EndRetainedExecution();ended=true;
   Need(execution.entered&&execution.closed&&!execution.rejected&&!execution.attemptedSaveBoundary);
  });
  b.Call("instance_deactivate_object",{RValue(b.id)});a.Call("instance_activate_object",{RValue(a.id)});s.activeActor=0;
  a.InScope([&]{Need(a.MatchFields(),Code::PrivateChanged);clientworld::NativeClientWorld mirror(s.engine,s.steam);
   Need(mirror.BindEngineThread(s.thread)&&mirror.BindHost(s.retainedWorldContext,a.id));clientworld::Result read;
   const auto frame=mirror.ReadHost(s.retainedHostWorld->sequence,s.retainedHostWorld->economicRevision,&read);Need(frame&&*frame==*s.retainedHostWorld,Code::PrivateChanged);
   for(const auto& [name,data]:s.retainedOpeningWorld)Need(s.CaptureOpeningField(a,name.c_str(),a.GlobalField(name.c_str()))==data,Code::PrivateChanged);
  });
  out.hostUnchanged=true;out.code=Code::Completed;out.scopeClosed=true;out.stage="retained_same_month_loan_day_and_replay_verified";
 }catch(const Failure& failure){out.code=failure.code;s.failed=true;}
 catch(const std::exception& error){out.code=Code::NativeCallFailed;out.failure=std::string(error.what()).substr(0,160);s.failed=true;}
 catch(...){out.code=Code::NativeCallFailed;s.failed=true;}
 s.advancement=out;return out;
}
RetainedAdvanceResult NativeFieldContext::BeginRetainedClientDay()noexcept{
 auto& s=*impl_;auto out=s.advancement;out.scopeClosed=false;out.stage="capture_host_day_for_local_native_client";
 try{Need(s.trustedClientExperiment&&s.continuation&&!s.failed&&!s.invoking&&s.activeActor==0
   &&!s.clientDayRunning&&!s.clientDayCompleted&&s.retainedHostWorld&&s.retainedGuestMirror
   &&out.dateAdvanced&&GetCurrentThreadId()==s.thread);
  auto& a=*s.retainedActors[0];auto& b=*s.retainedActors[1];
  s.invoking=true;struct EndInvocation{bool& value;~EndInvocation(){value=false;}}endInvocation{s.invoking};
  a.InScope([&]{clientworld::NativeClientWorld mirror(s.engine,s.steam);
   Need(mirror.BindEngineThread(s.thread)&&mirror.BindHost(s.retainedWorldContext,a.id));
   clientworld::Result read;const auto next=mirror.ReadHost(s.retainedHostWorld->sequence+1,s.retainedHostWorld->economicRevision+1,&read);
   out.stage=read.stage;Need(next&&next->clock.nativeDate-s.retainedHostWorld->clock.nativeDate==1,Code::BindingChanged);
   s.retainedHostWorld=*next;s.CaptureRetainedOpeningWorld(a);a.RecordFields();
  });
  a.Call("instance_deactivate_object",{RValue(a.id)});b.Call("instance_activate_object",{RValue(b.id)});s.activeActor=1;
  b.InScope([&]{Need(b.MatchFields(),Code::PrivateChanged);
   const auto date=b.GlobalField("mydata");Need(Numeric(date)&&s.retainedHostWorld->clock.nativeDate-date.ToDouble()==1);
   // Keep the real previous-day native state as input. In particular do NOT
   // pre-apply tomorrow and then ask the original body to settle a second day.
   out=s.retainedGuestAdvance;out.actor=1;out.clientCashBefore=out.cash;out.clientDebtBefore=out.debt;
   out.readyDate=date.ToDouble();out.initialDate=date.ToDouble();out.warmupSteps=out.steps;
   out.warmupObserved=true;out.dateAdvanced=false;out.marketChanged=false;out.guestViewObserved=false;
   s.initialMarket=s.ReadRetainedMarket(b);
  });
  s.clientDayRunning=true;out.code=Code::Completed;out.scopeClosed=true;out.stage="local_native_client_awaiting_one_day";
 }catch(const Failure& failure){out.code=failure.code;s.failed=true;}
 catch(const std::exception& error){out.code=Code::NativeCallFailed;out.failure=std::string(error.what()).substr(0,160);s.failed=true;}
 catch(...){out.code=Code::NativeCallFailed;s.failed=true;}
 s.advancement=out;return out;
}
RetainedAdvanceResult NativeFieldContext::FinishRetainedClientDay()noexcept{
 auto& s=*impl_;auto out=s.advancement;
 // Same-token experiment replay: no second original, setter or financial
 // effect. Production durable/network replay admission is separate work.
 if(s.clientDayCompleted&&GetCurrentThreadId()==s.thread&&!s.failed){out.clientDayReplay=true;return out;}
 out.scopeClosed=false;out.stage="reconcile_local_native_client_day";
 try{Need(s.trustedClientExperiment&&s.continuation&&!s.failed&&!s.invoking&&s.activeActor==1
   &&s.clientDayRunning&&s.retainedHostWorld&&s.retainedGuestMirror&&out.dateAdvanced&&GetCurrentThreadId()==s.thread);
  auto& a=*s.retainedActors[0];auto& b=*s.retainedActors[1];
  s.invoking=true;struct EndInvocation{bool& value;~EndInvocation(){value=false;}}endInvocation{s.invoking};
  b.InScope([&]{
   Need(b.opening->BeginRetainedExecution(b.controller,b.global,b.id,b.specification.identity));
   bool ended=false;struct End{Impl::RetainedActor& actor;bool& ended;~End(){if(!ended)actor.opening->EndRetainedExecution();}}close{b,ended};
   clientworld::NativeClientWorld mirror(s.engine,s.steam);Need(mirror.BindEngineThread(s.thread)&&mirror.BindHost(s.retainedWorldContext,b.id));
   clientworld::Result read;const auto speculative=mirror.ReadHost(s.retainedHostWorld->sequence,s.retainedHostWorld->economicRevision,&read);
   out.stage=read.stage;Need(speculative&&speculative->clock.nativeDate==s.retainedHostWorld->clock.nativeDate,Code::BindingChanged);
   Need(speculative->companies.size()==s.retainedHostWorld->companies.size());
   for(std::size_t i=0;i<speculative->companies.size();++i)
    if(speculative->companies[i]!=s.retainedHostWorld->companies[i])++out.clientCompanyDifferences;
   for(const auto& [name,data]:s.retainedOpeningWorld)
    if(s.CaptureOpeningField(b,name.c_str(),b.GlobalField(name.c_str()))!=data)++out.clientOpeningDifferences;
   const auto witness=[&]{std::vector<Impl::OpeningData> data;
    for(const char* name:{"money","dolg","loan_accr_day","loan_close_key","loan_mpaid","loan_mint","newgame_first_turn"})
     data.push_back(s.DataScalar(b,b.GlobalField(name),false));
    auto loans=b.GlobalField("loans");const auto loanCount=s.DataSize(loans,256);
    for(std::size_t i=0;i<loanCount;++i){const auto row=s.DataEntry(loans,i);
     for(const char* field:{"p0","p","r","n","left","inst","ppaid","acc","iss","bills","od"})
      data.push_back(s.DataScalar(b,b.Call("variable_struct_get",{row,RValue(field)}),false));}
    auto held=b.GlobalField("company_ac");const auto count=s.DataSize(held,30);
    for(std::size_t i=0;i<count;++i)data.push_back(s.DataScalar(b,s.DataEntry(held,i),false));
    auto cars=b.GlobalField("cars");const auto n=b.Call("ds_list_size",{cars}).ToDouble();Need(n>=0&&n<=256&&std::floor(n)==n);
    for(int i=0;i<static_cast<int>(n);++i)data.push_back(s.DataScalar(b,b.Call("ds_list_find_value",{cars,RValue(i)}),true));
    return data;
   };
   const auto privateBefore=witness();b.RecordFields();
   out.stage="local_native_client_financial_readback";
   characterloanday::NativeCharacterLoanDay observer(s.engine,s.steam,true);Need(observer.BindEngineThread(s.thread));
   const auto loan=observer.Bind(b.controller,b.global,b.id,b.specification.identity,Impl::LoanDay(*s.retainedHostWorld));
   if(loan.code!=characterloanday::Code::Bound)out.failure=Impl::LoanFailure(loan);
   Need(loan.code==characterloanday::Code::Bound&&loan.beforeCaptured,Code::NativeCallFailed);
   out.loanDebtBefore=out.clientDebtBefore;out.loanDebtAfter=characterloanday::Numeric(loan.before.globals[static_cast<unsigned>(characterloanday::Field::Debt)]);
   out.loanInterestAfter=loan.before.accrued;Need(out.loanDebtAfter>out.clientDebtBefore&&out.loanInterestAfter>0);
   Need(!Flag(b.GlobalField("newgame_first_turn")),Code::PrivateChanged);out.clientDayRan=true;
   out.stage="restore_host_shared_columns_after_client_day";
   const auto applied=s.retainedGuestMirror->ApplyHost(s.retainedWorldContext,*s.retainedHostWorld);out.stage=applied.stage;
   Need(applied.code==clientworld::Code::Applied&&!applied.rolledBack,Code::NativeCallFailed);s.ApplyRetainedOpeningWorld(b);
   const auto reconciled=mirror.ReadHost(s.retainedHostWorld->sequence,s.retainedHostWorld->economicRevision,&read);
   Need(reconciled&&*reconciled==*s.retainedHostWorld&&b.MatchFields()&&witness()==privateBefore,Code::PrivateChanged);
   for(const auto& [name,data]:s.retainedOpeningWorld)
    Need(s.CaptureOpeningField(b,name.c_str(),b.GlobalField(name.c_str()))==data,Code::PrivateChanged);
   out.clientDayReconciled=true;out.clientPrivatePreserved=true;out.cash=b.GlobalField("money").ToDouble();out.debt=b.GlobalField("dolg").ToDouble();
   const auto execution=b.opening->EndRetainedExecution();ended=true;
   Need(execution.entered&&execution.closed&&!execution.rejected&&!execution.attemptedSaveBoundary);
  });
  b.Call("instance_deactivate_object",{RValue(b.id)});a.Call("instance_activate_object",{RValue(a.id)});s.activeActor=0;
  a.InScope([&]{Need(a.MatchFields(),Code::PrivateChanged);clientworld::NativeClientWorld mirror(s.engine,s.steam);
   Need(mirror.BindEngineThread(s.thread)&&mirror.BindHost(s.retainedWorldContext,a.id));clientworld::Result read;
   const auto frame=mirror.ReadHost(s.retainedHostWorld->sequence,s.retainedHostWorld->economicRevision,&read);
   Need(frame&&*frame==*s.retainedHostWorld,Code::PrivateChanged);
   for(const auto& [name,data]:s.retainedOpeningWorld)Need(s.CaptureOpeningField(a,name.c_str(),a.GlobalField(name.c_str()))==data,Code::PrivateChanged);
  });
  s.clientDayRunning=false;s.clientDayCompleted=true;out.hostUnchanged=true;out.code=Code::Completed;out.scopeClosed=true;
  out.stage="local_native_full_day_and_partial_world_reconciliation_verified";
 }catch(const Failure& failure){out.code=failure.code;s.failed=true;}
 catch(const std::exception& error){out.code=Code::NativeCallFailed;out.failure=std::string(error.what()).substr(0,160);s.failed=true;}
 catch(...){out.code=Code::NativeCallFailed;s.failed=true;}
 s.advancement=out;return out;
}
bool NativeFieldContext::CanShutdown()const noexcept{return !impl_->retained.load()&&!impl_->calls.load();}
const char* Name(Code code)noexcept{switch(code){
#define C(n) case Code::n:return #n
 C(Disabled);C(Pending);C(Completed);C(WrongThread);C(WrongBuild);C(Conflict);C(Unsupported);C(Reentrant);C(ScopeFault);C(NativeCallFailed);C(BindingChanged);C(PrivateChanged);
#undef C
 }return "Unsupported";}
}
