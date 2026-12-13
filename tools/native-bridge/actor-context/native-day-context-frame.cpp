#include "native-day-context-graph.hpp"
#include "native-actor-cell-frame-data.hpp"
#include <algorithm>
#include <atomic>
#include <bcrypt.h>
#include <mutex>
#include <unordered_map>

namespace stonks::actorcontext::daycontext {
namespace {
using namespace YYTK;using namespace Aurie;
struct Descriptor {const char* name;Receiver receiver;bool resource;unsigned gog,steam;};
#include "native-day-context-catalogue.inc"
struct Failure {Code code;const char* stage;unsigned root=0;};
void Need(bool b,const char* stage,Code code=Code::Unsupported,unsigned root=0){if(!b)throw Failure{code,stage,root};}
bool Memory(const void* ptr,std::size_t size){auto at=reinterpret_cast<std::uintptr_t>(ptr);if(!at||size>UINTPTR_MAX-at)return false;const auto end=at+size;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;const auto p=m.Protect&255;if(p!=PAGE_READONLY&&p!=PAGE_READWRITE&&p!=PAGE_WRITECOPY&&p!=PAGE_EXECUTE_READ&&p!=PAGE_EXECUTE_READWRITE&&p!=PAGE_EXECUTE_WRITECOPY)return false;const auto next=reinterpret_cast<std::uintptr_t>(m.BaseAddress)+m.RegionSize;if(next<=at)return false;at=next;}return true;}
struct Image {std::uint64_t bits=0;unsigned kind=0,flags=0;bool operator==(const Image&)const=default;};
Image Raw(const RValue& value){Image out;std::memcpy(&out.bits,&value,8);out.kind=value.m_Kind;out.flags=value.m_Flags;return out;}
retirement::Number Number(const RValue& value){const auto image=Raw(value);return {image.kind,image.bits};}
bool Numeric(const RValue& value){return (value.m_Kind==VALUE_REAL||value.m_Kind==VALUE_INT32||value.m_Kind==VALUE_INT64)&&std::isfinite(value.ToDouble());}
bool Flag(const RValue& value){Need(value.m_Kind==VALUE_BOOL||Numeric(value),"predicate_kind");const auto n=value.ToDouble();Need(n==0||n==1,"predicate_value");return n==1;}
std::int64_t Id(const RValue& value){Need(value.m_Kind==VALUE_REF||Numeric(value),"identity_kind");const auto n=value.m_Kind==VALUE_REF?static_cast<double>(value.ToInt64()):value.ToDouble();Need(n>=0&&n<=INT32_MAX&&std::floor(n)==n,"identity_range");return static_cast<std::int64_t>(n);}
void Body(bool steam){const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));const auto* entry=base+(steam?0x1cc1350:0x1cc16d0);const unsigned length=steam?0x1a9650:0x1a9650;MEMORY_BASIC_INFORMATION memory{};Need(Memory(entry,length)&&VirtualQuery(entry,&memory,sizeof(memory))&&memory.Type==MEM_IMAGE&&memory.AllocationBase==base,"whole_other10_image",Code::WrongBuild);hostopening::Digest hash{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<PUCHAR>(entry),length,hash.data(),32)>=0,"whole_other10_hash",Code::WrongBuild);const char* expected=steam?"7445bbd72b49c106d9b12a28644300199c7f88f4e08d5ec8ccd3d7cd7a73b40c":"c363bd23202ccdf0e2ad8757b30bf4e462841e81dd1dc502b5f3255a660dae0f";constexpr char hex[]="0123456789abcdef";for(unsigned i=0;i<32;++i)Need(hex[hash[i]>>4]==expected[2*i]&&hex[hash[i]&15]==expected[2*i+1],"whole_other10_hash",Code::WrongBuild);}
struct Trace {const RValue* cell=nullptr;Image image;bool operator==(const Trace&)const=default;};
struct NativeReader {
 using Token=RValue*;YYTKInterface& engine;std::vector<Trace> traces;std::unordered_set<std::uintptr_t> arrays;
 unsigned Kind(Token value){Need(Memory(value,sizeof(*value)),"readable_value");traces.push_back({value,Raw(*value)});return value->m_Kind;}
 std::uintptr_t ArrayIdentity(Token value){const auto identity=reinterpret_cast<std::uintptr_t>(value->m_Pointer);arrays.insert(identity);return identity;}
 std::size_t Size(Token value){std::size_t n=0;Need(AurieSuccess(engine.GetArraySize(*value,n)),"array_size");return n;}
 Token Child(Token value,unsigned i){RValue* child=nullptr;Need(AurieSuccess(engine.GetArrayEntry(*value,i,child))&&Memory(child,sizeof(*child)),"array_child");return child;}
 Node Scalar(Token value){Node out;out.kind=value->m_Kind;
  if(out.kind==VALUE_STRING){const auto* text=value->ToCString();if(!text)throw detail::Failure{Availability::Unsupported,{}};std::size_t n=0;while(n<=MaxStringBytes){if(!Memory(text+n,1))throw detail::Failure{Availability::Unsupported,{}};if(!text[n])break;++n;}if(n>MaxStringBytes)throw detail::Failure{Availability::Limit,{}};const auto size=engine.CallBuiltin("string_byte_length",{*value});if(!Numeric(size)||size.ToDouble()!=static_cast<double>(n))throw detail::Failure{Availability::Unsupported,{}};out.stringBytes.assign(text,n);}
  else if(out.kind==VALUE_INT32)out.bits=static_cast<std::uint32_t>(value->m_i32);
  else if(out.kind!=VALUE_UNDEFINED)std::memcpy(&out.bits,value,8);
  return out;
 }
};
struct RootImage {RValue* cell=nullptr;Image image;int runtimeId=-1;bool present=false;bool operator==(const RootImage&)const=default;};
struct Snapshot {Data data;std::array<RootImage,RootCount> roots;std::vector<Trace> traces;std::unordered_set<std::uintptr_t> arrays;CInstance* global=nullptr;};
bool Same(const Snapshot& a,const Snapshot& b){return a.global==b.global&&a.roots==b.roots&&a.traces==b.traces&&a.arrays==b.arrays&&a.data.fingerprint==b.data.fingerprint;}
}
struct NativeDayContextFrame::Impl {
 struct Cells {std::vector<RValue> nodes;std::array<RValue,RootCount> roots;std::vector<CellBinding> bindings;std::unordered_set<std::uintptr_t> backings;};
 YYTKInterface* engine=nullptr;bool steam=false,opted=false;DWORD thread=0;Callbacks callbacks;
 std::atomic<bool> live{false},active{false};std::unique_ptr<Cells> cells;std::optional<Snapshot> captured;
 mutable std::mutex mutex;std::optional<Data> cached;
 bool Thread()const{return thread&&thread==GetCurrentThreadId();}
 void Build(){Need(callbacks.nativeBuildApproved&&callbacks.nativeBuildApproved(),"approved_build",Code::WrongBuild);Body(steam);for(const char* name:{"variable_global_exists","variable_instance_exists","variable_global_get","variable_instance_get","asset_get_index","instance_exists","instance_number","instance_find","array_create","string_byte_length"}){void* pointer=nullptr;Need(AurieSuccess(engine->GetNamedRoutinePointer(name,&pointer))&&Memory(pointer,1),"required_read_builtin",Code::Unsupported);}}
 Source Current(){Need(callbacks.currentSavedSource!=nullptr,"saved_source",Code::WrongBinding);auto source=callbacks.currentSavedSource();Need(source&&actorcells::detail::ValidSource(*source),"saved_source",Code::WrongBinding);Need(source->binding.edition==(steam?hostopening::Edition::Steam:hostopening::Edition::Gog),"source_edition",Code::WrongBuild);return *source;}
 RValue Member(const RValue& instance,const char* name){Need(Flag(engine->CallBuiltin("variable_instance_exists",{instance,RValue(name)})),"required_member");return engine->CallBuiltin("variable_instance_get",{instance,RValue(name)});}
 void Control(CInstance* actual,const Source& source){const auto id=source.binding.controller;RValue key(id);Need(Flag(engine->CallBuiltin("instance_exists",{key}))&&Id(Member(key,"id"))==id,"controller_exists",Code::WrongBinding);auto type=engine->CallBuiltin("asset_get_index",{RValue("o_control")});const auto count=engine->CallBuiltin("instance_number",{type});Need(Numeric(count)&&count.ToDouble()==1,"sole_controller",Code::WrongBinding);const auto found=engine->CallBuiltin("instance_find",{type,RValue(0.0)});Need(Id(Member(found,"id"))==id&&Id(Member(found,"object_index"))==Id(type),"controller_type",Code::WrongBinding);const auto load=Member(found,"onlyload");Need(Numeric(load)&&load.ToDouble()<0,"native_ready",Code::Pending);Need(actual&&Memory(actual,sizeof(void*)),"observed_controller",Code::WrongBinding);void** table=nullptr;std::memcpy(&table,actual,sizeof(table));const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));Need(reinterpret_cast<const void*>(table)==base+(steam?0x2c60470:0x2c634f0),"controller_class",Code::WrongBuild);RValue actualId;Need(AurieSuccess(engine->GetBuiltin("id",actual,NULL_INDEX,actualId))&&Id(actualId)==id,"observed_controller_id",Code::WrongBinding);
  const auto slot=engine->CallBuiltin("variable_global_get",{RValue("current_save_slot")});Need(slot.m_Kind==VALUE_STRING&&slot.ToString()=="saveslot_"+std::to_string(source.binding.actor.slot),"native_slot",Code::WrongBinding);
 }
 Data Initial(const Source& source,retirement::Number date){Data data;data.source=source;data.currentDate=date;for(unsigned i=0;i<RootCount;++i){data.roots[i].index=i;data.roots[i].cellAlias=i;data.roots[i].name=Catalogue[i].name;data.roots[i].receiver=Catalogue[i].receiver;}for(unsigned i=0;i<static_cast<unsigned>(Effect::Count);++i)data.issues.push_back({IssueKind::EffectClosure,RootCount,{i}});for(unsigned i=0;i<static_cast<unsigned>(Resource::Count);++i)data.issues.push_back({IssueKind::Resource,RootCount,{i}});return data;}
 Snapshot Read(CInstance* actual){Snapshot out;const auto source=Current();Control(actual,source);RValue key(source.binding.controller);const auto date=Member(key,"mydatetime");Need(Numeric(date),"current_date");out.data=Initial(source,Number(date));Need(AurieSuccess(engine->GetGlobalInstance(&out.global))&&Memory(out.global,sizeof(void*)),"global_instance");const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));void* expected=nullptr;const auto* registry=base+(steam?0x3630e50:0x3634ca0);Need(Memory(registry,sizeof(expected)),"global_registry");std::memcpy(&expected,registry,sizeof(expected));Need(out.global==expected,"actual_global",Code::WrongBuild);NativeReader adapter{*engine,{},{}};detail::Reader reader(adapter,out.data.nodes);std::unordered_map<RValue*,unsigned> aliases;
  for(unsigned i=0;i<RootCount;++i){const auto& descriptor=Catalogue[i];auto& root=out.data.roots[i];if(descriptor.receiver==Receiver::Unresolved){root.sourceAvailability=root.availability=Availability::ReceiverRequired;out.data.issues.push_back({IssueKind::Receiver,i,{}});continue;}
   auto& image=out.roots[i];const bool self=descriptor.receiver==Receiver::Self;image.present=Flag(self?engine->CallBuiltin("variable_instance_exists",{key,RValue(descriptor.name)}):engine->CallBuiltin("variable_global_exists",{RValue(descriptor.name)}));if(!image.present){root.sourceAvailability=root.availability=Availability::Missing;continue;}
   RValue object(self?actual:out.global);object.m_Flags=0;Need(AurieSuccess(engine->GetInstanceMember(object,descriptor.name,image.cell))&&Memory(image.cell,sizeof(*image.cell)),"source_cell",Code::Unsupported,i);image.image=Raw(*image.cell);const auto metadata=steam?descriptor.steam:descriptor.gog;Need(Memory(base+metadata,sizeof(int)),"field_metadata",Code::WrongBuild,i);std::memcpy(&image.runtimeId,base+metadata,sizeof(int));int slot=-1;Need(image.runtimeId>=0&&AurieSuccess(engine->GetVariableSlot(object,descriptor.name,slot))&&slot==image.runtimeId,"field_runtime_id",Code::WrongBuild,i);
   auto [alias,inserted]=aliases.emplace(image.cell,i);(void)inserted;root.cellAlias=alias->second;
   if(descriptor.resource){root.sourceAvailability=root.availability=Availability::ResourceRequired;out.data.issues.push_back({IssueKind::Resource,i,{}});continue;}
   detail::Failure failure{Availability::Unsupported,{}};root.node=reader.Add(image.cell,failure);if(root.node){root.sourceAvailability=root.availability=out.data.nodes[*root.node].kind==VALUE_UNDEFINED?Availability::Undefined:Availability::Observed;}else{root.sourceAvailability=root.availability=failure.availability;out.data.issues.push_back({failure.availability==Availability::Limit?IssueKind::Limit:IssueKind::Unsupported,i,std::move(failure.path)});}
  }
  out.traces=std::move(adapter.traces);out.arrays=std::move(adapter.arrays);Control(actual,source);Need(Current()==source&&Number(Member(key,"mydatetime"))==out.data.currentDate,"source_bracket",Code::SourceChanged);Need(detail::Seal(out.data),"source_data_graph");return out;
 }
 void Clone(){Need(captured&&cells,"clone_state");const auto& data=captured->data;cells->nodes.resize(data.nodes.size());std::vector<bool> done(data.nodes.size());std::function<void(unsigned)> fill=[&](unsigned index){if(done[index])return;const auto& node=data.nodes[index];auto& value=cells->nodes[index];
   if(node.kind==VALUE_ARRAY){value=engine->CallBuiltin("array_create",{RValue(static_cast<double>(node.items.size()))});Need(value.m_Kind==VALUE_ARRAY&&value.m_Pointer,"owned_array_create");std::size_t size=0;Need(AurieSuccess(engine->GetArraySize(value,size))&&size==node.items.size(),"owned_array_size");const auto backing=reinterpret_cast<std::uintptr_t>(value.m_Pointer);Need(!captured->arrays.contains(backing)&&cells->backings.insert(backing).second,"owned_array_source_or_cross_alias");for(unsigned i=0;i<node.items.size();++i){fill(node.items[i]);RValue* child=nullptr;Need(AurieSuccess(engine->GetArrayEntry(value,i,child))&&Memory(child,sizeof(*child)),"owned_array_child");*child=cells->nodes[node.items[i]];}}
   else if(node.kind==VALUE_STRING)value=RValue(node.stringBytes.c_str());
   else {value.m_Flags=0;value.m_Kind=static_cast<RValueType>(node.kind);std::memcpy(&value,&node.bits,8);}done[index]=true;
  };
  for(unsigned i=0;i<RootCount;++i){const auto& root=data.roots[i];if(!root.node)continue;fill(*root.node);RValue* owned=nullptr;if(root.cellAlias==i){cells->roots[i]=cells->nodes[*root.node];owned=&cells->roots[i];}else{Need(root.cellAlias<i&&data.roots[root.cellAlias].node,"top_cell_alias");owned=&cells->roots[root.cellAlias];}Need(owned!=captured->roots[i].cell,"owned_root_cell_alias");cells->bindings.push_back({i,root.receiver,root.name,captured->roots[i].runtimeId,owned});}
 }
 Data Owned(){Need(captured&&cells,"owned_state");Data data=captured->data;data.nodes.clear();NativeReader adapter{*engine,{},{}};detail::Reader reader(adapter,data.nodes);
  for(auto& root:data.roots){if(!root.node)continue;const auto binding=std::find_if(cells->bindings.begin(),cells->bindings.end(),[&](const auto& b){return b.index==root.index;});Need(binding!=cells->bindings.end(),"owned_binding");detail::Failure failure{Availability::Unsupported,{}};root.node=reader.Add(binding->ownedCell,failure);Need(root.node.has_value(),"owned_unsupported_graph",failure.availability==Availability::Limit?Code::Limit:Code::Unsupported,root.index);root.availability=data.nodes[*root.node].kind==VALUE_UNDEFINED?Availability::Undefined:Availability::Observed;
  }
  for(auto array:adapter.arrays)Need(!captured->arrays.contains(array)&&cells->backings.contains(array),"current_owned_source_or_unknown_backing");for(const auto& b:cells->bindings)for(const auto& trace:captured->traces)Need(b.ownedCell!=trace.cell,"current_owned_source_cell_alias");Need(detail::Seal(data),"owned_data_graph");return data;
 }
 void Cache(Data data){std::lock_guard lock(mutex);cached=std::move(data);}
 Result Out(Code code,const char* stage,unsigned root=0,bool parity=false){Result out;out.code=code;out.stage=stage;out.root=root;out.cellsLive=live.load();out.sourceUnchanged=parity;out.ownedAliasGraphVerified=parity&&live.load();std::lock_guard lock(mutex);if(cached)for(const auto& field:cached->roots){out.captured+=field.node.has_value();out.missing+=field.sourceAvailability==Availability::Missing;out.unresolvedReceivers+=field.sourceAvailability==Availability::ReceiverRequired;out.resourcesRequired+=field.sourceAvailability==Availability::ResourceRequired;out.unsupported+=field.sourceAvailability==Availability::Unsupported||field.sourceAvailability==Availability::Limit;}return out;}
};
NativeDayContextFrame::NativeDayContextFrame(YYTKInterface* engine,bool steam,Callbacks callbacks,bool opted):impl_(std::make_unique<Impl>()){impl_->engine=engine;impl_->steam=steam;impl_->callbacks=std::move(callbacks);impl_->opted=opted;}
NativeDayContextFrame::~NativeDayContextFrame(){if(impl_&&(impl_->live.load()||impl_->active.load()))impl_.release();}
bool NativeDayContextFrame::BindEngineThread(DWORD thread)noexcept{auto& s=*impl_;if(!s.engine||!thread||GetCurrentThreadId()!=thread||s.live.load()||s.active.load()||(s.thread&&s.thread!=thread))return false;s.thread=thread;return true;}
Result NativeDayContextFrame::Capture(CInstance* actual)noexcept{auto& s=*impl_;if(!s.opted)return s.Out(Code::Disabled,"disabled");if(!s.Thread())return s.Out(Code::WrongThread,"engine_thread");if(s.active.exchange(true))return s.Out(Code::Busy,"active_scope");struct End{std::atomic<bool>& active;~End(){active.store(false);}}end{s.active};if(s.live.load())return s.Out(Code::Busy,"close_previous_frame");
 try{s.Build();auto before=s.Read(actual);Need(Same(before,s.Read(actual)),"capture_source_changed",Code::SourceChanged);s.captured=std::move(before);s.Cache(s.captured->data);s.live.store(true);s.cells=std::make_unique<Impl::Cells>();s.Clone();auto owned=s.Owned();Need(owned.fingerprint==s.captured->data.fingerprint,"initial_owned_alias_graph");Need(Same(*s.captured,s.Read(actual)),"clone_source_changed",Code::SourceChanged);s.Cache(std::move(owned));return s.Out(Code::CapturedPartial,"current_private_data_owned_partial",0,true);
 }catch(const Failure& f){s.cells.reset();s.captured.reset();s.live.store(false);return s.Out(f.code,f.stage,f.root);}catch(...){s.cells.reset();s.captured.reset();s.live.store(false);return s.Out(Code::NativeFailure,"capture_exception");}}
Result NativeDayContextFrame::Inspect(CInstance* actual)noexcept{auto& s=*impl_;if(!s.opted)return s.Out(Code::Disabled,"disabled");if(!s.Thread())return s.Out(Code::WrongThread,"engine_thread");if(s.active.exchange(true))return s.Out(Code::Busy,"active_scope");struct End{std::atomic<bool>& active;~End(){active.store(false);}}end{s.active};if(!s.live.load())return s.Out(Code::Empty,"empty");try{s.Build();Need(Same(*s.captured,s.Read(actual)),"source_changed",Code::SourceChanged);auto data=s.Owned();Need(Same(*s.captured,s.Read(actual)),"source_changed",Code::SourceChanged);s.Cache(std::move(data));return s.Out(Code::Verified,"owned_graph_verified",0,true);}catch(const Failure& f){return s.Out(f.code,f.stage,f.root);}catch(...){return s.Out(Code::NativeFailure,"inspect_exception");}}
Result NativeDayContextFrame::VisitCells(CInstance* actual,const std::function<void(std::span<const CellBinding>)>& visit)noexcept{auto& s=*impl_;if(!s.opted)return s.Out(Code::Disabled,"disabled");if(!s.Thread())return s.Out(Code::WrongThread,"engine_thread");if(s.active.exchange(true))return s.Out(Code::Busy,"active_scope");struct End{std::atomic<bool>& active;~End(){active.store(false);}}end{s.active};if(!s.live.load()||!visit)return s.Out(Code::Empty,"empty");try{s.Build();Need(Same(*s.captured,s.Read(actual)),"source_changed",Code::SourceChanged);visit(s.cells->bindings);auto data=s.Owned();Need(Same(*s.captured,s.Read(actual)),"source_changed",Code::SourceChanged);s.Cache(std::move(data));return s.Out(Code::Visited,"owned_data_visit_closed",0,true);}catch(const Failure& f){return s.Out(f.code,f.stage,f.root);}catch(...){return s.Out(Code::NativeFailure,"visit_exception");}}
AverageReadResult NativeDayContextFrame::InvokeAverageRead(fieldcontext::NativeFieldContext& broker,CInstance* actual,RValue& output)noexcept{
 AverageReadResult result;
 try{
  const auto before=Export();
  if(!before){result.frame=impl_->Out(Code::Empty,"empty");return result;}
  result.frame=VisitCells(actual,[&](std::span<const CellBinding> cells){
   std::array<fieldcontext::CellBinding,2> bindings{{{fieldcontext::Field::CompanyExpense},{fieldcontext::Field::BoughtCount}}};
   for(const auto& cell:cells){
    if(cell.receiver!=Receiver::Global)continue;
    const int index=cell.name=="company_rashod"?0:cell.name=="company_ac_bought_number"?1:-1;
    if(index<0)continue;
    Need(!bindings[index].ownedCell&&cell.runtimeField>=0&&cell.ownedCell,"average_owned_binding");
    bindings[index].ownedCell=cell.ownedCell;
   }
   Need(bindings[0].ownedCell&&bindings[1].ownedCell,"average_required_roots");
   result.invocation=broker.Invoke(fieldcontext::Family::AverageRead,actual,bindings,output);
  });
  if(result.frame.code==Code::Visited){
   const auto after=Export();
   if(!after||after->source!=before->source||after->currentDate!=before->currentDate||after->fingerprint!=before->fingerprint)
    result.frame=impl_->Out(Code::Unsupported,"average_owned_graph_changed");
  }
 }catch(...){result.frame=impl_->Out(Code::NativeFailure,"average_read_exception");}
 return result;
}
std::optional<Data> NativeDayContextFrame::Export()const{std::lock_guard lock(impl_->mutex);return impl_->cached;}
Result NativeDayContextFrame::Close()noexcept{auto& s=*impl_;if(!s.opted)return s.Out(Code::Disabled,"disabled");if(!s.Thread())return s.Out(Code::WrongThread,"engine_thread");if(s.active.load())return s.Out(Code::Busy,"active_scope");s.cells.reset();s.captured.reset();s.live.store(false);return s.Out(Code::Closed,"created_cells_closed");}
bool NativeDayContextFrame::CanShutdown()const noexcept{return !impl_->live.load()&&!impl_->active.load();}
const char* Name(Code code)noexcept{switch(code){
#define C(n) case Code::n:return #n
 C(Disabled);C(Empty);C(CapturedPartial);C(Verified);C(Visited);C(Closed);C(Pending);C(WrongThread);C(Busy);C(WrongBuild);C(WrongBinding);C(Unsupported);C(Limit);C(NativeFailure);C(SourceChanged);
#undef C
 }return "Unsupported";}
}
