#include "native-context-resource-snapshot.hpp"
#include "native-context-resource-policy.hpp"
#include "native-actor-cell-frame-data.hpp"
#include "native-day-context-graph.hpp"
#include "native-financial-row-policy.hpp"
#include <algorithm>
#include <bit>
#include <bcrypt.h>
#include <cstring>
#include <map>
#include <set>
#include <deque>

namespace stonks::actorcontext::resources {
namespace {
using namespace YYTK;using namespace Aurie;
constexpr Descriptor Descriptors[]{
 {"player_inventory",Storage::Global,Container::Map},{"saveglobalvars",Storage::Global,Container::List},
 {"savelocalvars",Storage::Global,Container::List},{"savearrayvars",Storage::Global,Container::List},
 {"window_message_reserve",Storage::Global,Container::List},{"logs",Storage::Global,Container::List},
 {"notific",Storage::Global,Container::List},{"notific2",Storage::Global,Container::List},
 {"houses",Storage::Global,Container::List},{"cars",Storage::Global,Container::List},
 {"art_collection",Storage::Global,Container::List},
 // Same cached global field supplies ds_list_destroy at GOG1bdf8ab /
 // Steam1c12a1b on every normal Create return. A later ds_exists can refer
 // to a reused ID; neither existence nor the stale field proves ownership.
 {"humans",Storage::Global,Container::List,Lifetime::EndedOnNormalCreateReturn},
 {"news",Storage::Global,Container::List},{"companies_list",Storage::Self,Container::List},
 {"cars_list",Storage::Self,Container::List},{"saveglobalvars_defaults",Storage::Global,Container::Map}
};static_assert(std::size(Descriptors)==RootCount);
constexpr const char* Builtins[]{"variable_global_exists","variable_global_get","variable_instance_exists","variable_instance_get",
 "instance_exists","instance_number","instance_find","asset_get_index","is_struct","variable_struct_exists","variable_struct_get_names","variable_struct_get",
 "ds_exists","ds_list_size","ds_list_find_value","ds_list_is_list","ds_list_is_map","ds_map_size","ds_map_keys_to_array","ds_map_find_value","ds_map_is_list","ds_map_is_map","string_byte_length"};
struct Failure {Code code;};void Need(bool v,Code c=Code::Unsupported){if(!v)throw Failure{c};}
bool Memory(const void* pointer,std::size_t n){auto at=reinterpret_cast<std::uintptr_t>(pointer);if(!at||n>UINTPTR_MAX-at)return false;const auto end=at+n;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;const auto access=m.Protect&255;if(access!=PAGE_READONLY&&access!=PAGE_READWRITE&&access!=PAGE_WRITECOPY&&access!=PAGE_EXECUTE_READ&&access!=PAGE_EXECUTE_READWRITE&&access!=PAGE_EXECUTE_WRITECOPY)return false;const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>at||m.RegionSize>UINTPTR_MAX-base||base+m.RegionSize<=at)return false;at=std::min(end,base+m.RegionSize);}return true;}
std::uint64_t Bits(const RValue& v){if(v.m_Kind==VALUE_INT32)return static_cast<std::uint32_t>(v.m_i32);if(v.m_Kind==VALUE_NULL||v.m_Kind==VALUE_UNDEFINED||v.m_Kind==VALUE_UNSET)return 0;std::uint64_t bits=0;std::memcpy(&bits,&v,8);return bits;}
double Number(const RValue& v){Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);const auto n=v.ToDouble();Need(std::isfinite(n));return n;}
std::size_t Count(const RValue& v,std::size_t max=MaxItems){const auto n=Number(v);Need(n>=0&&n<=static_cast<double>(max)&&std::floor(n)==n,Code::Limit);return static_cast<std::size_t>(n);}
bool Flag(const RValue& v){const auto n=v.m_Kind==VALUE_BOOL?v.ToDouble():Number(v);Need(n==0||n==1);return n==1;}
std::int64_t Id(const RValue& v){const auto n=v.m_Kind==VALUE_REF?static_cast<double>(v.ToInt64()):Number(v);Need(n>=0&&n<=INT32_MAX&&std::floor(n)==n,Code::WrongBinding);return static_cast<std::int64_t>(n);}
retirement::Digest Hash(std::string_view s){retirement::Digest d{};Need(s.size()<=MaxBytes&&BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(s.data())),static_cast<ULONG>(s.size()),d.data(),32)>=0);return d;}
struct Writer {detail::Budget& budget;std::string data;void Bytes(std::string_view s){Need(budget.Bytes(s.size()),Code::Limit);data.append(s);}void N(std::uint64_t n){char b[8];for(unsigned i=0;i<8;++i)b[i]=static_cast<char>(n>>(8*i));Bytes({b,8});}void Text(std::string_view s){N(s.size());Bytes(s);}};
struct RootIdentity {bool present=false;unsigned kind=0;std::uint64_t bits=0;bool operator==(const RootIdentity&)const=default;};
using RootIds=std::array<RootIdentity,RootCount>;
void Add(Counts& a,const Counts& b){a.nodes+=b.nodes;a.items+=b.items;a.strings+=b.strings;a.stringBytes+=b.stringBytes;a.arrays+=b.arrays;a.structs+=b.structs;a.aliases+=b.aliases;a.cycles+=b.cycles;a.opaque+=b.opaque;for(unsigned i=0;i<a.nativeKinds.size();++i)a.nativeKinds[i]+=b.nativeKinds[i];}
bool Less(const std::string& a,const std::string& b){return std::lexicographical_compare(a.begin(),a.end(),b.begin(),b.end(),[](unsigned char x,unsigned char y){return x<y;});}
}
std::span<const Descriptor> Roots()noexcept{return Descriptors;}
struct NativeContextResourceSnapshot::Impl {
 YYTKInterface* engine=nullptr;bool steam=false,enabled=false,active=false,provider=false;DWORD thread=0;Callbacks callbacks;std::size_t calls=0;const char* stage="disabled";
 std::array<void*,std::size(Builtins)> functions{};
 std::array<void*,2> rowReflection{}; // Optional real named APIs, no guessed substitute.
 bool Thread()const{return thread&&thread==GetCurrentThreadId();}
 RValue Call(const char* name,std::initializer_list<RValue> args){Need(++calls<=MaxNodes*8,Code::Limit);return engine->CallBuiltin(name,args);}
 std::optional<retirement::Binding> Authority(){Need(callbacks.currentSavedHost&&!provider,Code::WrongBinding);provider=true;struct End{bool& v;~End(){v=false;}}end{provider};const auto result=callbacks.currentSavedHost();Need(result&&detail::Binding(*result)&&result->edition==(steam?hostopening::Edition::Steam:hostopening::Edition::Gog),Code::WrongBinding);return result;}
 void Build(){Need(callbacks.nativeBuildApproved&&callbacks.nativeBuildApproved(),Code::WrongBuild);auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));Need(base,Code::WrongBuild);auto* entry=base+(steam?0x1bfa6e0:0x1bc75c0);const auto length=steam?0x21078u:0x20ff8u;Need(Memory(entry,length),Code::WrongBuild);MEMORY_BASIC_INFORMATION memory{};Need(VirtualQuery(entry,&memory,sizeof(memory))&&memory.Type==MEM_IMAGE&&memory.AllocationBase==base,Code::WrongBuild);std::array<unsigned char,32> d{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,entry,length,d.data(),32)>=0,Code::WrongBuild);const char* expected=steam?"11f2f43db738356b530ac629ea92fc0dd96752d2e9dd59c0ec1688f2045a37db":"66ab6e67c10b549e904fef3840de24902f9c94a06e5adfb8628449ed1a4ff9b3";constexpr char hex[]="0123456789abcdef";for(unsigned i=0;i<32;++i)Need(expected[i*2]==hex[d[i]>>4]&&expected[i*2+1]==hex[d[i]&15],Code::WrongBuild);}
 void Discover(){for(unsigned i=0;i<std::size(Builtins);++i){stage=Builtins[i];void* f=nullptr;Need(AurieSuccess(engine->GetNamedRoutinePointer(Builtins[i],&f))&&Memory(f,1));MEMORY_BASIC_INFORMATION m{};Need(VirtualQuery(f,&m,sizeof(m))&&m.AllocationBase==GetModuleHandleW(nullptr)&&m.Type==MEM_IMAGE&&(m.Protect&(PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)));if(functions[i])Need(functions[i]==f,Code::Unstable);functions[i]=f;}}
 void DiscoverRowReflection(){constexpr const char* names[]{"is_method","static_get"};for(unsigned i=0;i<2;++i){void* f=nullptr;MEMORY_BASIC_INFORMATION m{};if(!AurieSuccess(engine->GetNamedRoutinePointer(names[i],&f))||!Memory(f,1)||!VirtualQuery(f,&m,sizeof(m))||m.AllocationBase!=GetModuleHandleW(nullptr)||m.Type!=MEM_IMAGE||!(m.Protect&(PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))){Need(!rowReflection[i],Code::Unstable);continue;}if(rowReflection[i])Need(rowReflection[i]==f,Code::Unstable);rowReflection[i]=f;}}
 RowShape ProbeRow(const RValue& root,bool present,Lifetime lifetime,detail::Budget& budget){RowShape result;
  if(lifetime==Lifetime::EndedOnNormalCreateReturn){result.status=RowStatus::AllocationExpired;return result;}
  // Intentionally direct builtin reads, independent of Reader/Node/marker logic.
  const auto direct=[this](const char* name,std::initializer_list<RValue> args){Need(++calls<=MaxNodes*8,Code::Limit);return engine->CallBuiltin(name,args);};
  try{if(!present){result.status=RowStatus::MissingRoot;return result;}
   if(root.m_Kind!=VALUE_REF&&root.m_Kind!=VALUE_REAL&&root.m_Kind!=VALUE_INT32&&root.m_Kind!=VALUE_INT64){result.status=RowStatus::InvalidContainer;return result;}
   if(root.m_Kind!=VALUE_REF){const auto n=Number(root);if(n<0||std::floor(n)!=n){result.status=RowStatus::InvalidContainer;return result;}}
   if(!Flag(direct("ds_exists",{root,RValue(2.0)}))){result.status=RowStatus::InvalidContainer;return result;}
   if(Count(direct("ds_list_size",{root}))==0){result.status=RowStatus::Empty;return result;}
   const auto value=direct("ds_list_find_value",{root,RValue(0.0)});result.nativeKind=static_cast<int>(value.m_Kind);result.status=RowStatus::Read;
   if(const auto bytes=detail::ScalarBytes(static_cast<unsigned>(value.m_Kind),Bits(value))){result.scalarSizeKnown=true;result.scalarBytes=*bytes;}
   if(value.m_Kind==VALUE_STRING){result.stringBytes=Count(direct("string_byte_length",{value}),MaxStringBytes);result.stringSizeKnown=true;}
   if(value.m_Kind!=VALUE_OBJECT&&value.m_Kind!=VALUE_REF)return result;
   result.methodStatus=rowReflection[0]?ReflectionStatus::Unsupported:ReflectionStatus::MissingApi;
   if(rowReflection[0]){result.isMethod=Flag(direct("is_method",{value}));result.methodStatus=ReflectionStatus::Observed;}
   if(value.m_Kind!=VALUE_OBJECT)return result;
   result.staticStatus=ReflectionStatus::Unsupported;
   if(!Flag(direct("is_struct",{value})))return result;
   const auto namesCount=[&](const RValue& object){auto names=direct("variable_struct_get_names",{object});Need(names.m_Kind==VALUE_ARRAY);std::size_t n=0;Need(AurieSuccess(engine->GetArraySize(names,n)));Need(n<=MaxItems,Code::Limit);for(std::size_t i=0;i<n;++i)Need(budget.Node(0),Code::Limit);return static_cast<std::uint64_t>(n);};
   result.ownNames=namesCount(value);result.ownNamesKnown=true;
   if(!rowReflection[1]){result.staticStatus=ReflectionStatus::MissingApi;return result;}
   std::set<std::uint64_t> seen{Bits(value)};RValue current=value;
   for(unsigned i=0;i<MaxDepth;++i){auto parent=direct("static_get",{current});if(parent.m_Kind==VALUE_UNDEFINED){result.staticStatus=ReflectionStatus::Observed;return result;}
    auto& node=result.statics[result.staticNodes++];node.nativeKind=static_cast<int>(parent.m_Kind);
    if(parent.m_Kind!=VALUE_OBJECT||!Flag(direct("is_struct",{parent})))return result;
    if(!seen.insert(Bits(parent)).second){result.staticStatus=ReflectionStatus::Cycle;return result;}
    node.ownNames=namesCount(parent);node.ownNamesKnown=true;current=parent;
   }result.staticStatus=ReflectionStatus::Limit;return result;
  }catch(const Failure& failure){result.status=failure.code==Code::Limit?RowStatus::Limit:RowStatus::Unsupported;if(result.staticStatus==ReflectionStatus::Unsupported&&failure.code==Code::Limit)result.staticStatus=ReflectionStatus::Limit;return result;}
  catch(...){result.status=RowStatus::Unsupported;return result;}
 }
 RValue Member(const RValue& key,const char* name){Need(Flag(Call("variable_instance_exists",{key,RValue(name)})),Code::WrongBinding);return Call("variable_instance_get",{key,RValue(name)});}
 RValue Owner(const retirement::Binding& b){stage="actual_saved_host_identity";Need(Authority()==std::optional<retirement::Binding>{b},Code::WrongBinding);RValue key(b.controller);Need(Flag(Call("instance_exists",{key}))&&Id(Member(key,"id"))==b.controller,Code::WrongBinding);const auto object=Call("asset_get_index",{RValue("o_control")});Need(Count(Call("instance_number",{object}),1)==1&&Id(Member(Call("instance_find",{object,RValue(0)}),"id"))==b.controller&&Id(Member(key,"object_index"))==Id(object),Code::WrongBinding);Need(Number(Member(key,"onlyload"))<0,Code::WrongBinding);
  Need(Flag(Call("variable_global_exists",{RValue("current_save_slot")})),Code::WrongBinding);const auto slot=Call("variable_global_get",{RValue("current_save_slot")});Need(slot.m_Kind==VALUE_STRING,Code::WrongBinding);const auto wanted="saveslot_"+std::to_string(b.actor.slot);const auto* p=slot.ToCString();Need(Count(Call("string_byte_length",{slot}),64)==wanted.size()&&Memory(p,wanted.size()+1)&&!std::memcmp(p,wanted.c_str(),wanted.size()+1),Code::WrongBinding);return key;
 }
 std::array<RValue,RootCount> ReadRoots(const RValue& key,RootIds& ids){
  std::array<RValue,RootCount> roots;
  for(unsigned i=0;i<RootCount;++i){
   const auto& d=Descriptors[i];const auto name=RValue(d.name);
   ids[i].present=Flag(d.storage==Storage::Global?Call("variable_global_exists",{name}):Call("variable_instance_exists",{key,name}));
   if(!ids[i].present||d.lifetime==Lifetime::EndedOnNormalCreateReturn)continue;
   roots[i]=d.storage==Storage::Global?Call("variable_global_get",{name}):Call("variable_instance_get",{key,name});
   ids[i].kind=static_cast<unsigned>(roots[i].m_Kind);ids[i].bits=Bits(roots[i]);
  }
  return roots;
 }
 struct Reader {
  Impl& s;detail::Budget& budget;detail::Graph graph;Result& out;unsigned root=0;RootSummary* summary=nullptr;std::vector<Step> path;Writer data,trace;bool complete=true;
  Reader(Impl& state,detail::Budget& b,Result& r):s(state),budget(b),out(r),data{b,{}},trace{b,{}}{}
  void IssueAt(Problem problem,int kind){complete=false;++summary->counts.opaque;if(out.unresolved.size()<MaxIssues)out.unresolved.push_back({root,path,problem,kind});else out.issuesTruncated=true;data.N(0xffff);data.N(static_cast<unsigned>(problem));data.N(static_cast<std::uint32_t>(kind));}
  struct Path {Reader& r;explicit Path(Reader& reader,Edge edge,unsigned i):r(reader){r.path.push_back({edge,i});}~Path(){r.path.pop_back();}};
  std::size_t Size(RValue& a){Need(a.m_Kind==VALUE_ARRAY);std::size_t n=0;Need(AurieSuccess(s.engine->GetArraySize(a,n)));Need(n<=MaxItems,Code::Limit);return n;}
  RValue At(RValue& a,std::size_t i){RValue* v=nullptr;Need(AurieSuccess(s.engine->GetArrayEntry(a,i,v))&&Memory(v,sizeof(*v)));return *v;}
  std::string Text(const RValue& v){Need(v.m_Kind==VALUE_STRING);const auto n=Count(s.Call("string_byte_length",{v}),MaxStringBytes);const auto* p=v.ToCString();Need(Memory(p,n+1)&&p[n]==0);return {p,n};}
  bool Enter(detail::Identity id,unsigned kind){trace.N(id.domain);trace.N(id.kind);trace.N(id.bits);const auto link=graph.Enter(id);data.N(static_cast<unsigned>(link.visit));data.N(link.ordinal);if(link.visit==detail::Visit::New)return true;++summary->counts.aliases;if(link.visit==detail::Visit::Cycle){++summary->counts.cycles;IssueAt(Problem::Cycle,static_cast<int>(kind));}return false;}
  void Node(RValue value,unsigned depth){Need(budget.Node(depth),Code::Limit);auto& c=summary->counts;++c.nodes;const auto kind=static_cast<unsigned>(value.m_Kind);if(kind<c.nativeKinds.size())++c.nativeKinds[kind];data.N(kind);
   if(detail::Scalar(kind,Bits(value))){data.N(Bits(value));return;}if(kind==VALUE_REAL){IssueAt(Problem::Nonfinite,static_cast<int>(kind));trace.N(Bits(value));return;}
   if(kind==VALUE_UNSET){IssueAt(Problem::Unset,static_cast<int>(kind));return;}if(kind==VALUE_STRING){const auto text=Text(value);++c.strings;c.stringBytes+=text.size();data.Text(text);return;}
   if(kind!=VALUE_ARRAY&&kind!=VALUE_OBJECT){trace.N(Bits(value));IssueAt(Problem::UnsupportedKind,static_cast<int>(kind));return;}
   if(kind==VALUE_OBJECT&&!Flag(s.Call("is_struct",{value}))){trace.N(Bits(value));IssueAt(Problem::InstanceOrMethod,static_cast<int>(kind));return;}
   const detail::Identity id{kind==VALUE_ARRAY?3u:4u,kind,Bits(value)};Need(value.m_Pointer);if(!Enter(id,kind))return;struct End{detail::Graph& g;detail::Identity id;~End(){g.Leave(id);}}end{graph,id};
   if(kind==VALUE_ARRAY){++c.arrays;const auto n=Size(value);data.N(n);c.items+=n;for(unsigned i=0;i<n;++i){Path p(*this,Edge::ArrayItem,i);Node(At(value,i),depth+1);}return;}
   ++c.structs;auto names=s.Call("variable_struct_get_names",{value});const auto n=Size(names);struct Name{std::string text;RValue value;};std::vector<Name> fields;fields.reserve(n);for(unsigned i=0;i<n;++i){auto name=At(names,i);fields.push_back({Text(name),std::move(name)});}std::sort(fields.begin(),fields.end(),[](const auto& a,const auto& b){return Less(a.text,b.text);});data.N(n);c.items+=n;for(unsigned i=0;i<n;++i){Path p(*this,Edge::StructField,i);Need(i==0||fields[i-1].text!=fields[i].text,Code::Unstable);data.Text(fields[i].text);Need(Flag(s.Call("variable_struct_exists",{value,fields[i].value})),Code::Unstable);Node(s.Call("variable_struct_get",{value,fields[i].value}),depth+1);}
  }
  void Ds(RValue value,const Descriptor& descriptor){auto& c=summary->counts;const auto kind=static_cast<unsigned>(value.m_Kind);if(kind!=VALUE_REF&&kind!=VALUE_REAL&&kind!=VALUE_INT32&&kind!=VALUE_INT64){IssueAt(kind==VALUE_UNDEFINED?Problem::Undefined:kind==VALUE_UNSET?Problem::Unset:Problem::UnsupportedKind,static_cast<int>(kind));return;}if(kind!=VALUE_REF){const auto number=Number(value);if(number<0||std::floor(number)!=number){IssueAt(Problem::ContainerMissing,static_cast<int>(kind));return;}}
   if(!Flag(s.Call("ds_exists",{value,RValue(static_cast<double>(static_cast<unsigned>(descriptor.container)))}))){IssueAt(Problem::ContainerMissing,static_cast<int>(kind));return;}summary->containerValid=true;const detail::Identity id{static_cast<unsigned>(descriptor.container),kind,Bits(value)};if(!Enter(id,kind))return;struct End{detail::Graph& g;detail::Identity id;~End(){g.Leave(id);}}end{graph,id};Need(budget.Node(0),Code::Limit);++c.nodes;const bool list=descriptor.container==Container::List;const auto size=Count(s.Call(list?"ds_list_size":"ds_map_size",{value}));summary->entries=size;data.N(size);c.items+=size;
   if(list){for(unsigned i=0;i<size;++i){Path p(*this,Edge::ListItem,i);const auto index=RValue(static_cast<double>(i));const auto item=s.Call("ds_list_find_value",{value,index});const bool nestedList=Flag(s.Call("ds_list_is_list",{value,index})),nestedMap=Flag(s.Call("ds_list_is_map",{value,index}));if(nestedList||nestedMap){trace.N(static_cast<unsigned>(item.m_Kind));trace.N(Bits(item));data.N((nestedList?1u:0u)|(nestedMap?2u:0u));IssueAt(Problem::NestedDsMarker,static_cast<int>(item.m_Kind));}else Node(item,1);}Need(Count(s.Call("ds_list_size",{value}))==size,Code::Unstable);return;}
   auto keys=s.Call("ds_map_keys_to_array",{value});Need(Size(keys)==size,Code::Unstable);struct Key{RValue value;std::string token;};std::vector<Key> ordered;ordered.reserve(size);for(unsigned i=0;i<size;++i){auto k=At(keys,i);Writer token{budget,{}};token.N(static_cast<unsigned>(k.m_Kind));if(k.m_Kind==VALUE_STRING)token.Text(Text(k));else token.N(Bits(k));ordered.push_back({std::move(k),std::move(token.data)});}std::sort(ordered.begin(),ordered.end(),[](const auto& a,const auto& b){return Less(a.token,b.token);});
   for(unsigned i=0;i<size;++i){Need(!i||ordered[i-1].token!=ordered[i].token,Code::Unstable);const auto& key=ordered[i].value;{Path p(*this,Edge::MapKey,i);Node(key,1);}Path p(*this,Edge::MapValue,i);if(!detail::SafeMapKey(static_cast<unsigned>(key.m_Kind))||(key.m_Kind!=VALUE_STRING&&!detail::Scalar(static_cast<unsigned>(key.m_Kind),Bits(key)))){IssueAt(Problem::UnsupportedKind,static_cast<int>(key.m_Kind));continue;}const auto item=s.Call("ds_map_find_value",{value,key});const bool nestedList=Flag(s.Call("ds_map_is_list",{value,key})),nestedMap=Flag(s.Call("ds_map_is_map",{value,key}));if(nestedList||nestedMap){trace.N(static_cast<unsigned>(item.m_Kind));trace.N(Bits(item));data.N((nestedList?1u:0u)|(nestedMap?2u:0u));IssueAt(Problem::NestedDsMarker,static_cast<int>(item.m_Kind));}else Node(item,1);}
   Need(Count(s.Call("ds_map_size",{value}))==size,Code::Unstable);
  }
  std::array<retirement::Digest,RootCount> Pass(const std::array<RValue,RootCount>& roots,const RootIds& ids){
   std::array<retirement::Digest,RootCount> opaque{};
   for(root=0;root<RootCount;++root){
    summary=&out.roots[root];summary->index=root;summary->present=ids[root].present;
    complete=true;data.data.clear();trace.data.clear();data.N(root);
    if(Descriptors[root].lifetime==Lifetime::EndedOnNormalCreateReturn){
     summary->initialAllocationExpired=true;
     IssueAt(Problem::InitialAllocationExpired,-1);
    }else if(!ids[root].present)IssueAt(Problem::Missing,-1);
    else Ds(roots[root],Descriptors[root]);
    summary->walkComplete=complete;summary->fingerprint=Hash(data.data);
    opaque[root]=Hash(trace.data);Add(out.totals,summary->counts);
   }
   return opaque;
  }
 };
 #include "native-context-resource-current.inc"
 #include "native-context-resource-financial.inc"
};
NativeContextResourceSnapshot::NativeContextResourceSnapshot(YYTKInterface* e,bool steam,Callbacks c,bool enabled):impl_(std::make_unique<Impl>()){impl_->engine=e;impl_->steam=steam;impl_->callbacks=std::move(c);impl_->enabled=enabled;}
NativeContextResourceSnapshot::~NativeContextResourceSnapshot(){if(!CanShutdown())impl_.release();}
bool NativeContextResourceSnapshot::BindEngineThread(DWORD thread)noexcept{auto& s=*impl_;if(!s.engine||!thread||thread!=GetCurrentThreadId()||s.active||s.provider||(s.thread&&s.thread!=thread))return false;s.thread=thread;return true;}
Result NativeContextResourceSnapshot::Capture()noexcept{Result out;for(unsigned i=0;i<RootCount;++i)out.roots[i].index=i;auto& s=*impl_;if(!s.enabled)return out;if(!s.Thread()){out.code=Code::WrongThread;out.stage="wrong_thread";return out;}if(s.active||s.provider){out.code=Code::Reentrant;out.stage="capture_active";return out;}s.active=true;struct End{bool& b;~End(){b=false;}}end{s.active};detail::Budget budget;s.calls=0;
 try{
  s.stage="approved_build_and_create_roots";s.Build();s.Discover();s.DiscoverRowReflection();
  const auto owner=*s.Authority();const auto key=s.Owner(owner);RootIds before;
  auto roots=s.ReadRoots(key,before);
  for(auto& check:out.rowCrossChecks)
   check.early=s.ProbeRow(roots[check.rootIndex],before[check.rootIndex].present,Descriptors[check.rootIndex].lifetime,budget);
  s.stage="first_complete_bounded_read";Impl::Reader first{s,budget,out};
  const auto firstOpaque=first.Pass(roots,before);
  Result second;for(unsigned i=0;i<RootCount;++i)second.roots[i].index=i;
  RootIds middle;auto again=s.ReadRoots(s.Owner(owner),middle);Need(before==middle,Code::Unstable);
  s.stage="second_complete_bounded_read";Impl::Reader verify{s,budget,second};
  const auto secondOpaque=verify.Pass(again,middle);
  for(auto& check:out.rowCrossChecks){
   check.late=s.ProbeRow(again[check.rootIndex],middle[check.rootIndex].present,Descriptors[check.rootIndex].lifetime,budget);
   check.sameShape=check.early==check.late;
  }
  RootIds after;s.ReadRoots(s.Owner(owner),after);Need(before==after,Code::Unstable);s.Build();s.Discover();
  for(const auto& check:out.rowCrossChecks)Need(check.sameShape,Code::Unstable);
  Need(out.totals==second.totals&&firstOpaque==secondOpaque,Code::Unstable);
  for(unsigned i=0;i<RootCount;++i)
   Need(out.roots[i].fingerprint==second.roots[i].fingerprint&&out.roots[i].entries==second.roots[i].entries
    &&out.roots[i].walkComplete==second.roots[i].walkComplete
    &&out.roots[i].initialAllocationExpired==second.roots[i].initialAllocationExpired,Code::Unstable);
  Writer combined{budget,{}};combined.Bytes("NCRS1");for(const auto& r:out.roots)combined.Bytes({reinterpret_cast<const char*>(r.fingerprint.data()),32});out.fingerprint=Hash(combined.data);out.stable=true;out.allRootsWalked=std::all_of(out.roots.begin(),out.roots.end(),[](const auto& r){return r.present&&r.containerValid&&r.walkComplete;});out.code=out.allRootsWalked?Code::Observed:Code::Partial;out.stage="stable_readonly_resource_shapes";return out;
 }catch(const Failure& failure){out.code=failure.code;out.stage=s.stage;const auto problem=failure.code==Code::Limit?Problem::Limit:failure.code==Code::Unstable?Problem::Unstable:Problem::MissingBuiltin;if(out.unresolved.size()<MaxIssues)out.unresolved.push_back({0,{},problem,-1});else out.issuesTruncated=true;return out;}catch(...){out.code=Code::Unsupported;out.stage=s.stage;return out;}}
Result NativeContextResourceSnapshot::CaptureCurrent(CInstance* actual,const actorcells::Source& source)noexcept{return WithCurrent(actual,source,[](const CurrentView&){});}
Result NativeContextResourceSnapshot::WithCurrent(CInstance* actual,const actorcells::Source& source,const std::function<void(const CurrentView&)>& visit)noexcept{
 Result out;for(unsigned i=0;i<RootCount;++i)out.roots[i].index=i;auto& s=*impl_;if(!s.enabled)return out;if(!s.Thread()){out.code=Code::WrongThread;out.stage="current_wrong_thread";return out;}if(s.active||s.provider){out.code=Code::Reentrant;out.stage="current_active";return out;}s.active=true;struct End{bool& active;~End(){active=false;}}end{s.active};s.currentExport.reset();s.calls=0;
 try{s.stage="current_build_and_apis";s.Build();s.Discover();s.stage="current_first_read";const auto first=s.ReadCurrent(actual,source);s.stage="current_second_read";const auto second=s.ReadCurrent(actual,source);Need(s.CurrentEqual(first,second),Code::Unstable);auto data=std::make_shared<const CurrentData>(first.data);auto witness=std::make_shared<detail::CurrentWitness>();witness->thread=s.thread;witness->actual=actual;witness->active=true;witness->revalidate=[&](CInstance* observed){return observed==actual&&s.CurrentEqual(first,s.ReadCurrent(observed,source));};struct CloseWitness{detail::CurrentWitness& witness;~CloseWitness(){witness.active=false;}}close{*witness};const CurrentView view(data,witness);s.stage="current_scoped_view";Need(view.Current(actual),Code::Unstable);if(visit)visit(view);Need(view.Current(actual),Code::Unstable);s.Build();s.Discover();s.currentExport=first.data;out.stable=true;out.code=Code::Partial;out.stage="current_typed_private_roots_partial";out.fingerprint=first.data.fingerprint;
  for(const auto& root:first.data.roots){auto& summary=out.roots[root.descriptor];summary.present=first.handles[&root-first.data.roots.data()].present;summary.containerValid=root.node.has_value();summary.walkComplete=root.availability==CurrentAvailability::Observed;if(root.node)summary.entries=first.data.nodes[*root.node].sourceEntries;summary.fingerprint=first.data.fingerprint;}
  return out;
 }catch(const Failure& failure){out.code=failure.code;out.stage=s.stage;return out;}catch(...){out.code=Code::Unsupported;out.stage=s.stage;return out;}
}
std::optional<CurrentData> NativeContextResourceSnapshot::ExportCurrent()const{if(!impl_->Thread())return {};return impl_->currentExport;}
FinancialRowsResult NativeContextResourceSnapshot::InspectFinancialRows(CInstance* actual,const actorcells::Source& source)noexcept{
 FinancialRowsResult out;auto& s=*impl_;if(!s.enabled)return out;
 if(!s.Thread()){out.code=Code::WrongThread;out.stage="financial_wrong_thread";return out;}
 if(s.active||s.provider){out.code=Code::Reentrant;out.stage="financial_active";return out;}
 s.active=true;struct End{bool& active;~End(){active=false;}}end{s.active};s.calls=0;detail::FinanceBudget budget;
 try{s.stage="financial_build_and_pins";s.Build();s.FinanceBuild();s.stage="financial_first_read";
  auto first=s.ReadFinancial(actual,source,budget);s.stage="financial_second_read";auto second=s.ReadFinancial(actual,source,budget);
  Need(first.witness==second.witness&&first.result.roots==second.result.roots&&first.result.nodes==second.result.nodes&&first.result.unresolved==second.result.unresolved,Code::Unstable);
  s.stage="financial_final_bracket";s.ActualCurrent(actual,source);Need(s.CurrentDate(source)==first.date,Code::Unstable);s.Build();s.FinanceBuild();
  out=std::move(first.result);out.stable=true;out.completeMetadata=out.unresolved.empty();out.code=out.completeMetadata?Code::Observed:Code::Partial;out.stage="financial_stable_metadata_only";return out;
 }catch(const Failure& failure){out.code=failure.code;out.stage=s.stage;return out;}catch(...){out.code=Code::Unsupported;out.stage=s.stage;return out;}
}
bool NativeContextResourceSnapshot::CanShutdown()const noexcept{return !impl_->active&&!impl_->provider&&(!impl_->thread||impl_->Thread());}
const char* Name(Code c)noexcept{switch(c){
#define C(x) case Code::x:return #x
 C(Disabled);C(Observed);C(Partial);C(Unsupported);C(WrongThread);C(WrongBuild);C(WrongBinding);C(Reentrant);C(Unstable);C(Limit);
#undef C
 }return "Unsupported";}
const char* Name(Problem c)noexcept{switch(c){
#define C(x) case Problem::x:return #x
 C(Missing);C(Undefined);C(Unset);C(UnsupportedKind);C(Nonfinite);C(ContainerMissing);C(NestedDsMarker);C(InstanceOrMethod);C(Cycle);C(Limit);C(MissingBuiltin);C(Unstable);C(InitialAllocationExpired);
#undef C
 }return "UnsupportedKind";}
const char* Name(RowStatus c)noexcept{switch(c){
#define C(x) case RowStatus::x:return #x
 C(NotRun);C(MissingRoot);C(InvalidContainer);C(Empty);C(Read);C(Unsupported);C(Limit);C(AllocationExpired);
#undef C
 }return "Unsupported";}
const char* Name(ReflectionStatus c)noexcept{switch(c){
#define C(x) case ReflectionStatus::x:return #x
 C(NotApplicable);C(MissingApi);C(Observed);C(Unsupported);C(Cycle);C(Limit);
#undef C
 }return "Unsupported";}
const char* Name(FinancialProblem c)noexcept{switch(c){
#define C(x) case FinancialProblem::x:return #x
 C(MissingRoot);C(WrongRootKind);C(UnsupportedKind);C(Nonfinite);C(Method);C(UnknownObject);C(UnknownOwnField);C(HiddenCloneValue);C(Cycle);C(Limit);C(Unstable);
#undef C
 }return "UnsupportedKind";}
}
