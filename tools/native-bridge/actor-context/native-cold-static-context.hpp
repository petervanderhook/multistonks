// Fixed disposable native initialization context; the existing owner verifies
// paired source pins before preparation. Not a factory or durable checkpoint.
#pragma once
#include "native-cold-static-stats.hpp"
#include "native-compiled-static-context.hpp"
#include "native-runtime-static-context.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
#include <Windows.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace stonks::actorcontext::fieldcontext::coldstatics {
using RV=YYTK::RValue;using Object=YYTK::YYObjectBase;
// Supplied only by the source-qualified pool preflight in the existing owner.
struct WeakRecord {RV source,target,accessor;bool live=false;};
struct Bindings {
 YYTK::YYTKInterface* engine=nullptr;unsigned char* image=nullptr;bool steam=false;
 DWORD thread=0;
 std::function<bool(const void*,std::size_t)> readable,writable;
 std::function<RV(const char*,std::vector<RV>)> call;
 // Must anchor every supplied bundle in a genuine existing managed root.
 // Keep earlier bundles rooted too; do not replace the original namespace root.
 std::function<void(const RV&)> anchor;
 std::function<bool(void*)> sharedPrototype; // exact source-qualified identities
 // Exact, source-qualified engine service identities only; not a nativekind whitelist.
 std::function<bool(const RV&)> sharedProcessObject;
 // Exact source-qualified original Global CRT texture fields only.
 // This grants neither pointer traversal nor permission for any other PTR cell.
 std::function<bool(const std::string&,const RV&)> sharedProcessLeaf;
 std::vector<WeakRecord> weakRecords;
 std::function<RV(RV)> weakCreate;
 std::function<void(RV,RV)> weakSetTarget;
 std::function<RV(RV)> weakAccessor,weakTarget;
 std::function<RV(RV)> mapLeaf; // source-enrolled typed DS references only
 std::vector<compiledstatics::PointerWitness> compiledPointers;
 std::vector<compiledstatics::ByteWitness> compiledFlags;
 RV*(*wrap)(RV*,Object*)=nullptr; // pinned 14B object_value
 RV*(*find)(Object*,int)=nullptr; // existing owner's actual original DirectFind
 void(*barrier)(Object*,Object*)=nullptr; // pinned compound GC write barrier
 RV*(*addObject)(Object*,const char*,Object*,int)=nullptr; // qualified bootstrap
};

// One native variable_clone(bundle,1) materializes every enumerated mutable
// generic node at depth0. Its own fields are copied at depth-1 without traversal;
// Repair then maps ALL ordinary/hidden edges, closing the complete graph.
// Actual Global is node0, populated into its authentic native allocation.
// Exact process prototypes/ObjectContainer are excluded
// from the node list and never enter native kind-specific cloning.
class Context {
 struct Image {std::array<unsigned char,16> bytes{};bool operator==(const Image&)const=default;};
 struct Edge {std::string name;RV value;Image before;};
 struct Node {RV source,clone;unsigned objectKind=0;std::vector<Edge> fields;
  int weakRecord=-1;
  int originParent=-1,originArrayIndex=-1;std::string originField;
  void* parent=nullptr;void* staticObject=nullptr;void* bound=nullptr;void* scope=nullptr;
  unsigned boundKind=YYTK::VALUE_UNSET,scopeKind=YYTK::VALUE_UNSET;
  unsigned flags=0,defaultKind=0;int extension=-1;
  std::array<void*,5> fixedHeader{};std::array<void*,6> callable{};Image boundImage{},scopeImage{};};
 struct Slot {void* volatile* address=nullptr;void* source=nullptr;void* actor=nullptr;};
 struct FlagSlot {unsigned char* address=nullptr;unsigned char source=0,actor=0;bool actorOwned=false;std::string label;};
 Bindings b_;RV real_,bootstrap_,bundle_,owned_;void* container_=nullptr;
 void* globalVtable_=nullptr;void* scriptRefVtable_=nullptr;
 std::vector<RV> resourceRoots_;
 std::vector<Node> nodes_;std::map<std::pair<unsigned,void*>,unsigned> index_;
 std::map<void*,unsigned> weakBySource_,accessorOwners_;
 std::map<void*,RV> accessorClones_;
 std::vector<Slot> slots_;std::set<void* volatile*> slotSet_;std::vector<FlagSlot> flags_;
 void* volatile* cache_=nullptr;void* sourceCache_=nullptr;void* actorCache_=nullptr;
 int scriptCount_=0;void* scriptTable_=nullptr;void* codeHead_=nullptr;
 bool prepared_=false,active_=false,consumed_=false;unsigned exchanged_=0,flagsExchanged_=0;
 static constexpr unsigned MaxNodes=131072,MaxEdges=1048576,BundleDepth=1,MaxScripts=65536;
 void Need(bool v,const char* stage){stats.stage=stage;if(!v)throw std::runtime_error(stage);}
 template<class T>T Read(const void* p,std::size_t offset=0){T v{};
  Need(p&&b_.readable(p,offset+sizeof(v)),"readable_native_layout");
  std::memcpy(&v,static_cast<const unsigned char*>(p)+offset,sizeof(v));return v;}
 template<class T>void Write(void* p,std::size_t offset,T v){
  Need(p&&b_.writable(p,offset+sizeof(v)),"writable_owned_layout");
  std::memcpy(static_cast<unsigned char*>(p)+offset,&v,sizeof(v));}
 RV Wrap(void* p){RV out;b_.wrap(&out,static_cast<Object*>(p));
  Need(out.m_Kind==YYTK::VALUE_OBJECT&&out.m_Pointer==p,"native_object_wrapper");return out;}
 Image Bits(const RV& v){Image i;std::memcpy(i.bytes.data(),&v,16);return i;}
 RV At(RV& array,std::size_t i){RV* p=nullptr;
  Need(Aurie::AurieSuccess(b_.engine->GetArrayEntry(array,i,p))&&p&&b_.readable(p,16),"native_array_entry");return *p;}
 std::size_t Size(RV& array){std::size_t n=0;
  Need(array.m_Kind==YYTK::VALUE_ARRAY&&Aurie::AurieSuccess(b_.engine->GetArraySize(array,n))&&n<=262144,"native_array_size");return n;}
 void SetAt(RV& array,std::size_t i,const RV& value){RV* p=nullptr;
  Need(Aurie::AurieSuccess(b_.engine->GetArrayEntry(array,i,p))&&p&&b_.writable(p,16),"owned_array_entry");*p=value;}
 RV Raw(const RV& object,const std::string& name,bool allowMissing=false){int slot=-1;
  Need(Aurie::AurieSuccess(b_.engine->GetVariableSlot(object,name.c_str(),slot))&&slot>=0,"actual_member_id");
  auto* cell=b_.find(static_cast<Object*>(object.m_Pointer),slot);
  if(!cell&&allowMissing)return RV();Need(cell&&b_.readable(cell,16),"actual_own_member");return *cell;}
 void SlotAt(void* object,std::size_t offset,const std::string& origin){stats.failingNodeIndex=-1;stats.failingArrayIndex=-1;
  stats.failingFieldName=origin;
  auto* at=reinterpret_cast<void* volatile*>(static_cast<unsigned char*>(object)+offset);
  Need(b_.writable(const_cast<void**>(at),8),"writable_metadata_slot");
  if(!slotSet_.insert(at).second)return;slots_.push_back({at,*at,nullptr});
  if(*at)Queue(Wrap(*at));}
 static bool PointerSentinel(const RV& value){if(value.m_Kind!=YYTK::VALUE_PTR||value.m_Flags!=0)return false;
  std::uint64_t bits=0;std::memcpy(&bits,&value,8);return bits==0||bits==UINT64_MAX;
 }
 void Queue(const RV& value,const std::string& originalRootField={}){
  stats.failingValueKind=static_cast<int>(value.m_Kind);
  // The pinned native pointer_null/pointer_invalid getters produce exactly
  // these flags0 scalar constants. No destination name can admit a real PTR.
  if(PointerSentinel(value))return;
  if(value.m_Kind==YYTK::VALUE_PTR&&!originalRootField.empty()&&b_.sharedProcessLeaf
    &&b_.sharedProcessLeaf(originalRootField,value))return;
  if(value.m_Kind==YYTK::VALUE_REF){++stats.borrowedRefValues;return;}
  if(value.m_Kind!=YYTK::VALUE_ARRAY&&value.m_Kind!=YYTK::VALUE_OBJECT){
   Need(value.m_Kind==YYTK::VALUE_REAL||value.m_Kind==YYTK::VALUE_STRING||value.m_Kind==YYTK::VALUE_UNDEFINED
     ||value.m_Kind==YYTK::VALUE_INT32||value.m_Kind==YYTK::VALUE_INT64||value.m_Kind==YYTK::VALUE_BOOL
     ||value.m_Kind==YYTK::VALUE_NULL||value.m_Kind==YYTK::VALUE_UNSET,"supported_graph_value");return;}
  if(value.m_Kind==YYTK::VALUE_OBJECT&&(value.m_Pointer==container_||b_.sharedPrototype(value.m_Pointer)||(b_.sharedProcessObject&&b_.sharedProcessObject(value))))return;
  // The factory recreates this exact ref PROPERTY with a new receiver. It is
  // metadata owned by its WeakRef, never an ordinary clonable payload object.
  if(value.m_Kind==YYTK::VALUE_OBJECT&&accessorOwners_.contains(value.m_Pointer))return;
  Need(value.m_Pointer!=nullptr,"nonnull_graph_node");
  const auto key=std::pair{static_cast<unsigned>(value.m_Kind),value.m_Pointer};
  if(index_.contains(key))return;Need(nodes_.size()<MaxNodes,"graph_node_budget");
  index_[key]=static_cast<unsigned>(nodes_.size());Node node;node.source=value;node.originParent=stats.failingNodeIndex;node.originArrayIndex=stats.failingArrayIndex;
  node.originField=stats.failingFieldName.substr(0,256);nodes_.push_back(std::move(node));stats.graphNodes=static_cast<unsigned>(nodes_.size());
 }
 void Hidden(void* pointer){if(!pointer||pointer==container_||b_.sharedPrototype(pointer))return;auto value=Wrap(pointer);if(b_.sharedProcessObject&&b_.sharedProcessObject(value))return;Queue(value);}
 void Ordinary(const RV& value,bool exactContainerField=false){
  stats.failingValueKind=static_cast<int>(value.m_Kind);
  if(value.m_Kind!=YYTK::VALUE_OBJECT)return;
  // These identities are fixed process metadata, never source actor payload.
  // Depth-1 copying prevents native traversal of their special native classes.
  if(value.m_Pointer==container_||b_.sharedPrototype(value.m_Pointer)||(b_.sharedProcessObject&&b_.sharedProcessObject(value)))return;
  if(value.m_Pointer==real_.m_Pointer)
   Need(index_.contains({YYTK::VALUE_OBJECT,real_.m_Pointer}),"source_global_node_enrolled");
  (void)exactContainerField;
 }

 std::string NativeName(const char* text){std::string name;if(!text)return name;
  for(unsigned i=0;i<96;++i){if(!b_.readable(text+i,1))break;const auto c=static_cast<unsigned char>(text[i]);if(!c)break;
   name+=c>=32&&c<=126?static_cast<char>(c):'?';}
  return name;
 }
 std::string ClassOrigin(std::size_t nodeIndex,unsigned nativeKind){
  std::string origin="nativekind="+std::to_string(nativeKind)+";node"+std::to_string(nodeIndex);int at=static_cast<int>(nodeIndex);
  for(unsigned depth=0;at>=0&&depth<8;++depth){const auto& n=nodes_[static_cast<std::size_t>(at)];origin+="<-";
   if(n.originParent>=0)origin+="node"+std::to_string(n.originParent);
   if(n.originArrayIndex>=0)origin+="["+std::to_string(n.originArrayIndex)+"]";
   else origin+="."+n.originField.substr(0,120);
   at=n.originParent;
  }
  if(at>=0)origin+="<-...";if(origin.size()>1024)origin=origin.substr(0,1021)+"...";return origin;
 }
 void Registry(){
  const auto countRva=b_.steam?0x35a7310u:0x3563290u,tableRva=b_.steam?0x35a7330u:0x35632b0u;
  scriptCount_=Read<int>(b_.image+countRva);scriptTable_=Read<void*>(b_.image+tableRva);
  Need(scriptCount_>0&&scriptCount_<=static_cast<int>(MaxScripts)&&scriptTable_
       &&b_.readable(scriptTable_,static_cast<std::size_t>(scriptCount_)*8),"complete_script_registry");
  for(int i=0;i<scriptCount_;++i){auto* actual=Read<void*>(scriptTable_,static_cast<std::size_t>(i)*8);
   YYTK::CScript* viaApi=nullptr;const auto status=b_.engine->GetScriptData(i,viaApi);
   if(!actual){Need(status==Aurie::AURIE_OBJECT_NOT_FOUND||(Aurie::AurieSuccess(status)&&!viaApi),"script_registry_hole");++stats.scriptHoles;continue;}
   Need(Aurie::AurieSuccess(status)&&viaApi==actual&&b_.readable(actual,0x30),"script_registry_api_matches");
   const auto scriptName=NativeName(viaApi->m_Name);const auto label="<CScript["+std::to_string(i)+"]"+(scriptName.empty()?std::string{}:":"+scriptName);
   ++stats.scripts;SlotAt(actual,0x18,label+".Static>");if(auto* code=Read<void*>(actual,8)){Need(b_.readable(code,0xb8),"script_code_layout");SlotAt(code,0xb0,label+".CCode.Prototype>");}
  }
  // Native get-static fallback traverses this actual CCode next-list.
  codeHead_=Read<void*>(b_.image+(b_.steam?0x3593550u:0x354f4d0u));std::set<void*> seen;
  for(void* code=codeHead_;code;code=Read<void*>(code,8)){
   Need(seen.size()<MaxScripts&&seen.insert(code).second&&b_.readable(code,0xb8),"complete_code_registry");
   ++stats.codeObjects;SlotAt(code,0xb0,"<CCode["+std::to_string(stats.codeObjects-1)+"].Prototype>");
  }
  for(const auto& pointer:b_.compiledPointers){
   Need(pointer.address&&pointer.source&&*pointer.address==pointer.source,"compiled_cache_source_pointer");
   if(pointer.guard)Need(Read<int>(pointer.guard)==pointer.guardBefore&&pointer.guardBefore< -1,"compiled_crt_guard_stable");
   SlotAt(const_cast<void**>(pointer.address),0,pointer.label);
  }
  std::set<unsigned char*> flagAddresses;
  for(const auto& flag:b_.compiledFlags){
   Need(flag.address&&flag.source<=1&&Read<unsigned char>(flag.address)==flag.source&&b_.writable(flag.address,1),"compiled_gml_source_flag");
   Need(flagAddresses.insert(flag.address).second,"unique_compiled_gml_flag");
   flags_.push_back({flag.address,flag.source,flag.source,flag.actorOwned,flag.label});
  }
  cache_=reinterpret_cast<void* volatile*>(b_.image+(b_.steam?0x3599d78u:0x3555cf8u));
  Need(b_.writable(const_cast<void**>(cache_),8),"native_static_cache_slot");sourceCache_=*cache_;
 }
 // Complete source-own-cell census before Queue can reject the first PTR.
 // Record names/kinds only: never format native pointer values or traverse them.
 void ScanRootPointers(){
  auto names=b_.call("variable_struct_get_names",{real_});const auto count=Size(names);unsigned shown=0;
  stats.rootPointerCount=0;stats.rootPointerFields.clear();
  for(std::size_t i=0;i<count;++i){auto key=At(names,i);Need(key.m_Kind==YYTK::VALUE_STRING,"root_pointer_member_name");
   const auto name=key.ToString();Need(!name.empty()&&name.size()<=256,"root_pointer_bounded_name");
   const auto value=Raw(real_,name);if(value.m_Kind!=YYTK::VALUE_PTR)continue;++stats.rootPointerCount;
   if(shown++<16){if(!stats.rootPointerFields.empty())stats.rootPointerFields+=",";stats.rootPointerFields+=name;}
  }
 }
 void Walk(){
  for(std::size_t i=0;i<nodes_.size();++i){
   // Queue can reallocate nodes_, so keep the working record by value.
   Node n=nodes_[i];auto source=n.source;
   stats.failingNodeIndex=static_cast<int>(i);stats.failingArrayIndex=-1;stats.failingFieldName="<node>";stats.failingValueKind=static_cast<int>(source.m_Kind);
   if(source.m_Kind==YYTK::VALUE_ARRAY){++stats.arrays;const auto size=Size(source);
    for(std::size_t j=0;j<size;++j){stats.failingArrayIndex=static_cast<int>(j);stats.failingFieldName="<array element>";auto v=At(source,j);Ordinary(v);n.fields.push_back({{},v,Bits(v)});Queue(v);}
   }else{
    ++stats.objects;n.objectKind=Read<unsigned>(source.m_Pointer,0x74);
    if(n.objectKind==6){const auto found=weakBySource_.find(source.m_Pointer);
     Need(found!=weakBySource_.end(),"weakref_requires_qualified_pool_record");n.weakRecord=static_cast<int>(found->second);
     Need(Bits(b_.weakAccessor(source))==Bits(b_.weakRecords[found->second].accessor),"source_weak_accessor_qualified");
     stats.failingFieldName="<WeakRef.target>";const auto& weak=b_.weakRecords[found->second];
     if(weak.live){b_.anchor(weak.target);Queue(weak.target);}
    }
    if(n.objectKind!=0&&n.objectKind!=3&&n.weakRecord<0){stats.failingFieldName=ClassOrigin(i,n.objectKind);stats.failingArrayIndex=n.originArrayIndex;}
    Need(n.objectKind==0||n.objectKind==3||n.weakRecord>=0,"cloneable_actual_native_class");
    const auto* expectedVtable=n.objectKind==0?globalVtable_:n.objectKind==3?scriptRefVtable_:Read<void*>(b_.weakRecords[static_cast<unsigned>(n.weakRecord)].source.m_Pointer);const auto* actualVtable=Read<void*>(source.m_Pointer);
    if(actualVtable!=expectedVtable){stats.failingFieldName=ClassOrigin(i,n.objectKind)+";vtable_mismatch";stats.failingArrayIndex=n.originArrayIndex;}
    Need(actualVtable==expectedVtable,"source_native_class_vtable");
    n.defaultKind=Read<unsigned>(source.m_Pointer,0x78);
    unsigned fixedIndex=0;for(const auto offset:{0u,0x28u,0x30u,0x38u,0x40u})n.fixedHeader[fixedIndex++]=Read<void*>(source.m_Pointer,offset);
    stats.failingFieldName="<prototype>";n.parent=Read<void*>(source.m_Pointer,0x20);Hidden(n.parent);
    auto names=b_.call("variable_struct_get_names",{source});const auto count=Size(names);std::set<std::string> unique;
    for(std::size_t j=0;j<count;++j){stats.failingFieldName="<member name>";stats.failingArrayIndex=-1;auto key=At(names,j);stats.failingValueKind=static_cast<int>(key.m_Kind);Need(key.m_Kind==YYTK::VALUE_STRING,"member_name_kind");
     auto name=key.ToString();Need(!name.empty()&&name.size()<=256&&unique.insert(name).second,"unique_member_names");
     stats.failingFieldName=name;auto v=Raw(source,name);stats.failingValueKind=static_cast<int>(v.m_Kind);
     const bool containerField=source.m_Pointer==real_.m_Pointer&&name=="@@ObjectContainer@@";
     if(containerField)Need(v.m_Kind==YYTK::VALUE_OBJECT&&v.m_Pointer==container_&&v.m_Flags==0,"exact_source_runtime_container");
     const std::string renderField=source.m_Pointer==real_.m_Pointer?name:std::string{};
     Ordinary(v,containerField);n.fields.push_back({std::move(name),v,Bits(v)});Queue(v,renderField);}
    if(n.objectKind==3){++stats.scriptRefs;Need(b_.readable(source.m_Pointer,0xe0),"actual_scriptref_layout");
     stats.failingFieldName="<ScriptRef.Static>";n.staticObject=Read<void*>(source.m_Pointer,0xb8);Hidden(n.staticObject);
     n.bound=Read<void*>(source.m_Pointer,0xa8);n.boundKind=Read<unsigned>(source.m_Pointer,0xb4);
     n.scope=Read<void*>(source.m_Pointer,0x98);n.scopeKind=Read<unsigned>(source.m_Pointer,0xa4);
     unsigned scopeEdge=0;for(const auto& edge:std::array<std::pair<unsigned,void*>,2>{{{n.boundKind,n.bound},{n.scopeKind,n.scope}}}){
      stats.failingFieldName=scopeEdge++==0?"<ScriptRef.BoundThis>":"<ScriptRef.Scope>";stats.failingValueKind=static_cast<int>(edge.first);
      Need(edge.first==YYTK::VALUE_UNSET||edge.first==YYTK::VALUE_UNDEFINED||edge.first==YYTK::VALUE_OBJECT,"object_or_unset_script_scope");
      if(edge.first==YYTK::VALUE_OBJECT&&edge.second)Hidden(edge.second);}
     n.flags=Read<unsigned>(source.m_Pointer,0x58);n.extension=Read<int>(source.m_Pointer,0xd8);
     n.boundImage=Read<Image>(source.m_Pointer,0xa8);n.scopeImage=Read<Image>(source.m_Pointer,0x98);
     unsigned codeIndex=0;for(const auto offset:{0x80u,0x88u,0x90u,0xc0u,0xc8u,0xd0u})n.callable[codeIndex++]=Read<void*>(source.m_Pointer,offset);
    }
   }
   stats.edges+=static_cast<unsigned>(n.fields.size());Need(stats.edges<=MaxEdges,"graph_edge_budget");nodes_[i]=std::move(n);
  }
 }
 void* Mapped(void* source){if(!source)return nullptr;if(source==container_||b_.sharedPrototype(source)||(b_.sharedProcessObject&&b_.sharedProcessObject(Wrap(source))))return source;
  if(const auto accessor=accessorClones_.find(source);accessor!=accessorClones_.end())return accessor->second.m_Pointer;
  const auto found=index_.find({YYTK::VALUE_OBJECT,source});Need(found!=index_.end(),"hidden_object_correspondence");return nodes_[found->second].clone.m_Pointer;}
 RV Mapped(const RV& source){if(source.m_Kind!=YYTK::VALUE_ARRAY&&source.m_Kind!=YYTK::VALUE_OBJECT)return b_.mapLeaf?b_.mapLeaf(source):source;
  if(source.m_Kind==YYTK::VALUE_OBJECT&&(source.m_Pointer==container_||b_.sharedPrototype(source.m_Pointer)||(b_.sharedProcessObject&&b_.sharedProcessObject(source))))return source;
  if(source.m_Kind==YYTK::VALUE_OBJECT){const auto accessor=accessorClones_.find(source.m_Pointer);if(accessor!=accessorClones_.end()){RV value=accessor->second;value.m_Flags=source.m_Flags;return value;}}
  const auto found=index_.find({static_cast<unsigned>(source.m_Kind),source.m_Pointer});Need(found!=index_.end(),"value_correspondence");
  RV value=nodes_[found->second].clone;value.m_Flags=source.m_Flags;return value;}
 void Pointer(void* owner,std::size_t offset,void* value){Write(owner,offset,value);if(value)b_.barrier(static_cast<Object*>(owner),static_cast<Object*>(value));}
 void NormalizeGlobalDispatch(){
  // The pinned allocator's recycled-object path resets capacity/default but
  // leaves these four members from its earlier native struct lifetime. Only
  // NULL and the exact pinned generic initializer roles are compatible here.
  const auto role=[&](unsigned rva,unsigned char modrm){
   auto* instruction=b_.image+rva+(b_.steam?0x30710u:0u);
   Need(Read<unsigned char>(instruction)==0x48&&Read<unsigned char>(instruction,1)==0x8d
     &&Read<unsigned char>(instruction,2)==modrm,"global_dispatch_role_instruction");
   return static_cast<void*>(instruction+7+Read<std::int32_t>(instruction,3));
  };
  const std::array<void*,4> expected{role(0x23d1922,0x05),role(0x23d1929,0x35),role(0x23d1938,0x05),role(0x23d1943,0x05)};
  const std::array<unsigned,4> offsets{0x28,0x30,0x38,0x40};
  auto* scribbleName=b_.image+(b_.steam?0x2d389e0u:0x2d002c8u);
  const bool sourceScribble=Read<void*>(real_.m_Pointer,0x28)==scribbleName;
  if(sourceScribble){
   constexpr const char* name="gml_Script___scribble_initialize";
   Need(NativeName(reinterpret_cast<const char*>(scribbleName))==name,"source_global_scribble_name_literal");
   void* metadata=nullptr;Need(Aurie::AurieSuccess(b_.engine->GetNamedRoutinePointer(name,&metadata))
     &&metadata&&b_.readable(metadata,sizeof(YYTK::CScript)),"source_global_scribble_script_metadata");
   auto* script=static_cast<YYTK::CScript*>(metadata);
   Need(script->m_Functions&&b_.readable(script->m_Functions,sizeof(YYTK::YYGMLFuncs))
     &&NativeName(script->m_Name)==name&&NativeName(script->m_Functions->m_Name)==name
     &&reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction)==b_.image+(b_.steam?0x32e530u:0x32b9a0u)
     &&(Read<unsigned>(real_.m_Pointer,0x58)&8u)!=0,"source_global_scribble_constructor_identity");
  }
  std::array<void*,4> source{},destination{};bool qualified=true;
  std::string summary=";global_dispatch{";
  for(unsigned i=0;i<offsets.size();++i){source[i]=Read<void*>(real_.m_Pointer,offsets[i]);destination[i]=Read<void*>(bootstrap_.m_Pointer,offsets[i]);
   const auto label=[&](void* value){return !value?"null":value==expected[i]?"native_generic":i==0&&value==scribbleName?"native_scribble":"other";};
   summary+=std::to_string(offsets[i])+":source="+label(source[i])+",destination="+label(destination[i])+",same="+(source[i]==destination[i]?"true":"false")+";";
   qualified=qualified&&(!source[i]||source[i]==expected[i]||(i==0&&sourceScribble))&&(!destination[i]||destination[i]==expected[i]);
  }
  stats.rootResourceSummary+=summary+"}";
  Need(qualified,"source_qualified_global_initial_dispatch");
  // Same genuine native class, qualified immutable metadata only. Never copy
  // capacity, variable slots, flags or collector bookkeeping from the source.
  if(sourceScribble){
   Need((Read<unsigned>(bootstrap_.m_Pointer,0x58)&8u)==0,"fresh_global_not_previously_named");
   using NameObject=void(*)(Object*,const char*);
   reinterpret_cast<NameObject>(b_.image+(b_.steam?0x2308ad0u:0x22d83c0u))(static_cast<Object*>(bootstrap_.m_Pointer),reinterpret_cast<const char*>(scribbleName));
   Need(Read<void*>(bootstrap_.m_Pointer,0x28)==scribbleName&&(Read<unsigned>(bootstrap_.m_Pointer,0x58)&8u)!=0,"native_global_scribble_name_applied");
  }
  for(unsigned i=0;i<offsets.size();++i)if(!(i==0&&sourceScribble)&&source[i]!=destination[i])Write(bootstrap_.m_Pointer,offsets[i],source[i]);
 }
 void Repair(){
  for(auto& n:nodes_){
   if(n.source.m_Kind==YYTK::VALUE_ARRAY){Need(Size(n.clone)==n.fields.size(),"cloned_array_shape");
    for(std::size_t i=0;i<n.fields.size();++i){SetAt(n.clone,i,Mapped(n.fields[i].value));stats.runtimeContainerEdges+=n.fields[i].value.m_Kind==YYTK::VALUE_OBJECT&&n.fields[i].value.m_Pointer==container_;}
    continue;
   }
   auto* target=n.clone.m_Pointer;Need(Read<unsigned>(target,0x74)==n.objectKind,"cloned_object_class");
   Need(Read<void*>(target)==Read<void*>(n.source.m_Pointer),"cloned_native_class_vtable");
   // Native clone's generic kind0 initializer normalizes callbacks/defaults.
   // Preserve this same genuine native class's immutable property dispatch and
   // actual missing-field kind, as the original Get/GetL semantics require.
   if(n.source.m_Pointer==real_.m_Pointer){
    // Preserve the genuine Global allocation's dispatch/default and native
    // slot/GC bookkeeping; never normalize it through the struct initializer.
    for(const auto offset:{0x28u,0x30u,0x38u,0x40u})
     Need(Read<void*>(target,offset)==Read<void*>(n.source.m_Pointer,offset),"authentic_global_property_dispatch");
    Need(Read<unsigned>(target,0x78)==n.defaultKind,"authentic_global_missing_kind");
   }else{
    for(const auto offset:{0x28u,0x30u,0x38u,0x40u})Write(target,offset,Read<void*>(n.source.m_Pointer,offset));
    Write(target,0x78,Read<unsigned>(n.source.m_Pointer,0x78));
   }
   auto* parent=Mapped(n.parent);if(Read<void*>(target,0x20)!=parent){Pointer(target,0x20,parent);++stats.repairedParents;}
   for(const auto& field:n.fields){if(field.value.m_Kind==YYTK::VALUE_UNSET)continue;auto v=Mapped(field.value);
    if(n.weakRecord>=0&&field.name=="ref"){
     Need(Bits(Raw(n.clone,"ref"))==Bits(v),"fresh_weak_accessor_preserved");continue;
    }
    if(field.name=="@@ObjectContainer@@"){
     Need(n.source.m_Pointer==real_.m_Pointer&&field.value.m_Kind==YYTK::VALUE_OBJECT&&field.value.m_Pointer==container_,"exact_runtime_container_root");
     auto* cell=b_.addObject(static_cast<Object*>(target),field.name.c_str(),static_cast<Object*>(container_),0);
     Need(cell&&cell->m_Kind==YYTK::VALUE_OBJECT&&cell->m_Pointer==container_,"runtime_container_reinstalled");++stats.runtimeContainerEdges;
    }else if(n.weakRecord>=0||n.source.m_Pointer==real_.m_Pointer){
     // Factory destinations start without these OWN fields. Insert missing
     // members, including explicit undefined values; absence is distinct.
     int slot=-1;Need(Aurie::AurieSuccess(b_.engine->GetVariableSlot(n.clone,field.name.c_str(),slot))&&slot>=0,"owned_factory_member_id");
     auto* cell=b_.find(static_cast<Object*>(target),slot);
     if(cell)Need(b_.readable(cell,16),"owned_factory_member_readable");
     if(!cell||Bits(*cell)!=Bits(v))b_.call("variable_struct_set",{n.clone,RV(field.name),v});
    }else if(Bits(Raw(n.clone,field.name))!=Bits(v))b_.call("variable_struct_set",{n.clone,RV(field.name),v});
   }
   if(n.objectKind==3){
    auto* stat=Mapped(n.staticObject);Pointer(target,0xb8,stat);++stats.repairedStatics;
    if(n.boundKind==YYTK::VALUE_OBJECT&&n.bound){Pointer(target,0xa8,Mapped(n.bound));++stats.repairedBindings;}
    if(n.scopeKind==YYTK::VALUE_OBJECT&&n.scope){Pointer(target,0x98,Mapped(n.scope));++stats.repairedScopes;}
    // Native variable_clone omits the constructor flag: @@NewGMLObject@@
    // explicitly tests bit4. Preserve ONLY this semantic bit, not GC flags.
    const auto flags=Read<unsigned>(target,0x58);Write(target,0x58,(flags&~4u)|(n.flags&4u));
    Write(target,0xd8,n.extension);stats.constructorFlagsPreserved+=(n.flags&4u)!=0;
   }
  }
  for(auto& slot:slots_)slot.actor=Mapped(slot.source);
 }
 void VerifySource(){
  stats.sourceVerified=false;
  for(const auto& pointer:b_.compiledPointers){stats.failingFieldName=pointer.label;
   Need(*pointer.address==pointer.source,"source_compiled_cache_pointer_unchanged");
   if(pointer.guard)Need(Read<int>(pointer.guard)==pointer.guardBefore,"source_compiled_crt_guard_unchanged");}
  for(const auto& flag:flags_){stats.failingFieldName=flag.label;
   Need(Read<unsigned char>(flag.address)==flag.source,flag.actorOwned?"source_compiled_gml_flag_restored":"source_compiled_unresolved_gml_flag_unchanged");}
  Need(Read<int>(b_.image+(b_.steam?0x35a7310u:0x3563290u))==scriptCount_
    &&Read<void*>(b_.image+(b_.steam?0x35a7330u:0x35632b0u))==scriptTable_
    &&Read<void*>(b_.image+(b_.steam?0x3593550u:0x354f4d0u))==codeHead_,"unchanged_complete_registries");
  for(std::size_t nodeIndex=0;nodeIndex<nodes_.size();++nodeIndex){auto& n=nodes_[nodeIndex];
   stats.failingNodeIndex=static_cast<int>(nodeIndex);stats.failingArrayIndex=-1;
   stats.failingFieldName=n.source.m_Kind==YYTK::VALUE_ARRAY?"<source array>":"<source object>";
   if(n.source.m_Kind==YYTK::VALUE_ARRAY){const auto actualSize=Size(n.source);
    if(actualSize!=n.fields.size()){
     const auto origin=ClassOrigin(nodeIndex,YYTK::VALUE_ARRAY);
     stats.failingFieldName=origin+";expected_size="+std::to_string(n.fields.size())+";actual_size="+std::to_string(actualSize);
     stats.rootResourceSummary+=";changed_array{node="+std::to_string(nodeIndex)+",expected_size="+std::to_string(n.fields.size())
       +",actual_size="+std::to_string(actualSize)+",origin="+origin+"}";
    }
    Need(actualSize==n.fields.size(),"source_array_shape_unchanged");
    for(std::size_t i=0;i<n.fields.size();++i){const bool unchanged=Bits(At(n.source,i))==n.fields[i].before;
     if(!unchanged){stats.failingArrayIndex=static_cast<int>(i);stats.failingFieldName=ClassOrigin(nodeIndex,YYTK::VALUE_ARRAY);}
     Need(unchanged,"source_array_value_unchanged");}
   }else{
    auto names=b_.call("variable_struct_get_names",{n.source});Need(Size(names)==n.fields.size(),"source_object_shape_unchanged");
    for(const auto& field:n.fields){Need(Bits(Raw(n.source,field.name))==field.before,"source_member_unchanged");
     if(n.source.m_Pointer==real_.m_Pointer&&field.value.m_Kind==YYTK::VALUE_PTR&&!PointerSentinel(field.value))
      Need(b_.sharedProcessLeaf&&b_.sharedProcessLeaf(field.name,field.value),"source_render_texture_unchanged");
    }
    Need(Read<void*>(n.source.m_Pointer,0x20)==n.parent,"source_parent_unchanged");
    Need(Read<unsigned>(n.source.m_Pointer,0x74)==n.objectKind&&Read<unsigned>(n.source.m_Pointer,0x78)==n.defaultKind,"source_class_defaults_unchanged");
    unsigned fixedIndex=0;for(const auto offset:{0u,0x28u,0x30u,0x38u,0x40u})Need(Read<void*>(n.source.m_Pointer,offset)==n.fixedHeader[fixedIndex++],"source_immutable_header_unchanged");
    if(n.objectKind==3){
     Need(Read<Image>(n.source.m_Pointer,0xa8)==n.boundImage&&Read<Image>(n.source.m_Pointer,0x98)==n.scopeImage,"source_complete_method_links_unchanged");
     unsigned codeIndex=0;for(const auto offset:{0x80u,0x88u,0x90u,0xc0u,0xc8u,0xd0u})Need(Read<void*>(n.source.m_Pointer,offset)==n.callable[codeIndex++],"source_callable_code_unchanged");
    }
    if(n.weakRecord>=0){const auto& weak=b_.weakRecords[static_cast<unsigned>(n.weakRecord)];
     Need(Bits(b_.weakAccessor(n.source))==Bits(weak.accessor)&&Bits(b_.weakTarget(n.source))==Bits(weak.target),"source_weak_target_accessor_unchanged");}
    if(n.objectKind==3)Need(Read<void*>(n.source.m_Pointer,0xb8)==n.staticObject
      &&Read<void*>(n.source.m_Pointer,0xa8)==n.bound&&Read<unsigned>(n.source.m_Pointer,0xb4)==n.boundKind
      &&Read<void*>(n.source.m_Pointer,0x98)==n.scope&&Read<unsigned>(n.source.m_Pointer,0xa4)==n.scopeKind
      &&(Read<unsigned>(n.source.m_Pointer,0x58)&4u)==(n.flags&4u)
      &&Read<int>(n.source.m_Pointer,0xd8)==n.extension,"source_scriptref_links_unchanged");
   }
  }
 }
 void VerifyOwned(){
  for(auto& n:nodes_){
   if(n.clone.m_Kind==YYTK::VALUE_ARRAY){Need(Size(n.clone)==n.fields.size(),"verified_owned_array_shape");
    for(std::size_t i=0;i<n.fields.size();++i)Need(Bits(At(n.clone,i))==Bits(Mapped(n.fields[i].value)),"verified_owned_array_alias");
    continue;
   }
   Need(Read<void*>(n.clone.m_Pointer,0x20)==Mapped(n.parent),"verified_owned_parent");
   Need(Read<void*>(n.clone.m_Pointer)==Read<void*>(n.source.m_Pointer)
      &&Read<unsigned>(n.clone.m_Pointer,0x78)==Read<unsigned>(n.source.m_Pointer,0x78),"verified_native_class_defaults");
   for(const auto offset:{0x28u,0x30u,0x38u,0x40u})
    Need(Read<void*>(n.clone.m_Pointer,offset)==Read<void*>(n.source.m_Pointer,offset),"verified_immutable_property_dispatch");
   for(const auto& field:n.fields)if(field.value.m_Kind!=YYTK::VALUE_UNSET)
    Need(Bits(Raw(n.clone,field.name))==Bits(Mapped(field.value)),"verified_owned_member_alias");
   if(n.weakRecord>=0){const auto& weak=b_.weakRecords[static_cast<unsigned>(n.weakRecord)];
    const auto expected=weak.live?Mapped(weak.target):RV();
    Need(Bits(b_.weakTarget(n.clone))==Bits(expected),"verified_owned_weak_target");
    const auto accessor=b_.weakAccessor(n.clone);
    Need(accessor.m_Kind==YYTK::VALUE_OBJECT&&accessor.m_Pointer!=weak.accessor.m_Pointer
      &&Bits(accessor)==Bits(Mapped(weak.accessor)),"verified_owned_weak_accessor");}
   if(n.objectKind==3){
    auto* target=n.clone.m_Pointer;Need(Read<void*>(target,0xb8)==Mapped(n.staticObject),"verified_owned_static");
    Need(Read<unsigned>(target,0xb4)==n.boundKind&&Read<unsigned>(target,0xa4)==n.scopeKind,"verified_script_scope_kinds");
    if(n.boundKind==YYTK::VALUE_OBJECT)Need(Read<void*>(target,0xa8)==Mapped(n.bound),"verified_owned_binding");
    if(n.scopeKind==YYTK::VALUE_OBJECT)Need(Read<void*>(target,0x98)==Mapped(n.scope),"verified_owned_scope");
    Need((Read<unsigned>(target,0x58)&4u)==(n.flags&4u)&&Read<int>(target,0xd8)==n.extension,"verified_constructor_semantics");
    for(const auto offset:{0x80u,0x88u,0x90u,0xc0u,0xc8u,0xd0u})
     Need(Read<void*>(target,offset)==Read<void*>(n.source.m_Pointer,offset),"verified_immutable_callable_code");
   }
  }
 }
 void Restore()noexcept{
  // No allocation, engine call or event reentry between these exchanges.
  if(!active_)return;
  actorCache_=*cache_;InterlockedExchangePointer(cache_,sourceCache_);
  for(unsigned i=flagsExchanged_;i>0;--i){auto& flag=flags_[i-1];if(flag.actorOwned){flag.actor=*flag.address;*flag.address=flag.source;}}
  flagsExchanged_=0;
  for(unsigned i=exchanged_;i>0;--i){auto& slot=slots_[i-1];slot.actor=*slot.address;
   stats.lazyMetadataChanges+=slot.actor!=MappedNoThrow(slot.source);
   InterlockedExchangePointer(slot.address,slot.source);}
  active_=false;stats.cacheRestored=*cache_==sourceCache_;stats.metadataRestored=true;
  for(const auto& slot:slots_)stats.metadataRestored=stats.metadataRestored&&*slot.address==slot.source;
 }
 void* MappedNoThrow(void* source)const noexcept{
  if(!source||source==container_)return source;const auto found=index_.find({YYTK::VALUE_OBJECT,source});
  return found==index_.end()?source:nodes_[found->second].clone.m_Pointer;
 }
public:
 Stats stats;
 Context(Bindings bindings,RV actualGlobal,void* actualRuntimeContainer,RV actualFreshGlobalPlaceholder)
  :b_(std::move(bindings)),real_(std::move(actualGlobal)),bootstrap_(std::move(actualFreshGlobalPlaceholder)),container_(actualRuntimeContainer){}
 ~Context(){Restore();}Context(const Context&)=delete;Context& operator=(const Context&)=delete;
 // Existing typed DS snapshots supply their actual ARRAY/OBJECT row values.
 // They join this ONE bundle so DS/global/static aliases survive together.
 void AddSourceResourceRoot(const RV& value){Need(!consumed_&&!prepared_&&!active_&&b_.thread==GetCurrentThreadId(),"cold_resource_root_before_prepare");
  Need(resourceRoots_.size()<MaxEdges,"resource_root_budget");resourceRoots_.push_back(value);}
 void Prepare(){
  Need(!consumed_&&!prepared_&&b_.engine&&b_.image&&b_.thread==GetCurrentThreadId()&&b_.readable&&b_.writable
       &&b_.call&&b_.anchor&&b_.sharedPrototype&&b_.wrap&&b_.find&&b_.barrier&&b_.addObject,"trusted_native_bindings");
  Need(real_.m_Kind==YYTK::VALUE_OBJECT&&real_.m_Pointer&&container_,"actual_source_global");
  Need(b_.weakRecords.empty()||(b_.weakCreate&&b_.weakSetTarget&&b_.weakAccessor&&b_.weakTarget),"qualified_weak_factory_bindings");
  for(unsigned i=0;i<b_.weakRecords.size();++i){const auto& weak=b_.weakRecords[i];
   Need(weak.source.m_Kind==YYTK::VALUE_OBJECT&&weak.source.m_Pointer&&Read<unsigned>(weak.source.m_Pointer,0x74)==6
     &&weak.accessor.m_Kind==YYTK::VALUE_OBJECT&&weak.accessor.m_Pointer&&Read<unsigned>(weak.accessor.m_Pointer,0x74)==4,"qualified_weak_record_classes");
   Need(weak.live?(weak.target.m_Kind==YYTK::VALUE_OBJECT&&weak.target.m_Pointer):weak.target.m_Kind==YYTK::VALUE_UNDEFINED,"qualified_weak_record_target");
   const auto [existing,inserted]=weakBySource_.emplace(weak.source.m_Pointer,i);
   if(!inserted){const auto& prior=b_.weakRecords[existing->second];Need(prior.live==weak.live&&Bits(prior.target)==Bits(weak.target)
      &&Bits(prior.accessor)==Bits(weak.accessor),"consistent_weak_record_alias");}
   const auto [accessor,unique]=accessorOwners_.emplace(weak.accessor.m_Pointer,existing->second);
   Need(unique||accessor->second==existing->second,"one_receiver_per_weak_accessor");
   b_.anchor(weak.source);if(weak.live)b_.anchor(weak.target);
  }
  globalVtable_=Read<void*>(real_.m_Pointer);
  // This LEA is inside the paired, pinned complete ScriptRef constructor.
  const auto* instruction=b_.image+(b_.steam?0x22e5f30u:0x22b5820u);
  Need(Read<unsigned char>(instruction)==0x48&&Read<unsigned char>(instruction,1)==0x8d
      &&Read<unsigned char>(instruction,2)==0x05,"scriptref_vtable_source_instruction");
  scriptRefVtable_=const_cast<unsigned char*>(instruction)+7+Read<std::int32_t>(instruction,3);
  Need(bootstrap_.m_Kind==YYTK::VALUE_OBJECT&&bootstrap_.m_Pointer&&bootstrap_.m_Pointer!=real_.m_Pointer&&bootstrap_.m_Pointer!=container_
    &&Read<void*>(bootstrap_.m_Pointer)==globalVtable_&&Read<unsigned>(bootstrap_.m_Pointer,0x74)==0
    &&Read<unsigned>(bootstrap_.m_Pointer,0x78)==YYTK::VALUE_UNSET,"genuine_fresh_global_destination");
  Need(Read<unsigned>(bootstrap_.m_Pointer,0x54)==Read<unsigned>(real_.m_Pointer,0x54)
    &&Read<unsigned>(bootstrap_.m_Pointer,0x5c)>=Read<unsigned>(real_.m_Pointer,0x54)
    &&Read<void*>(bootstrap_.m_Pointer,0x18)==nullptr
    &&Read<void*>(bootstrap_.m_Pointer,0x20)==Read<void*>(real_.m_Pointer,0x20),"authentic_global_native_capacity");
  NormalizeGlobalDispatch();
  b_.anchor(real_);b_.anchor(bootstrap_);
  auto bootstrapNames=b_.call("variable_struct_get_names",{bootstrap_});Need(Size(bootstrapNames)==0,"empty_global_bootstrap_required");
  ScanRootPointers();stats.failingFieldName="<Global>";Queue(real_);Registry();for(const auto& value:resourceRoots_){stats.failingNodeIndex=-1;stats.failingArrayIndex=-1;stats.failingFieldName="<DS data root>";b_.anchor(value);Queue(value);}Walk();stats.graphNodes=static_cast<unsigned>(nodes_.size());
  // Global alone retains the real bootstrap allocator's native capacity and
  // dispatch semantics. Its undefined bundle slot is replaced below; the
  // unchanged source->destination map closes every ordinary/hidden cycle.
  Need(nodes_[0].source.m_Kind==YYTK::VALUE_OBJECT&&nodes_[0].source.m_Pointer==real_.m_Pointer,"actual_global_is_graph_node_zero");
  stats.stage="input_bundle_allocate";auto input=b_.call("array_create",{RV(static_cast<double>(nodes_.size())),RV(0.0)});
  // Native variable_clone supports only generic structs/methods. Qualified
  // Global/WeakRefs use undefined placeholders and genuine factory objects;
  // their source ref PROPERTY is excluded and recreated by that factory.
  stats.stage="input_bundle_fill";for(unsigned i=0;i<nodes_.size();++i)SetAt(input,i,(i==0||nodes_[i].weakRecord>=0)?RV():nodes_[i].source);
  stats.stage="input_bundle_root";b_.anchor(input);
  stats.stage="native_variable_clone_call";bundle_=b_.call("variable_clone",{input,RV(static_cast<double>(BundleDepth))});
  stats.stage="clone_bundle_root";b_.anchor(bundle_);
  Need(Size(bundle_)==nodes_.size(),"cloned_bundle_shape");std::set<void*> freshObjects,freshArrays;
  for(unsigned i=0;i<nodes_.size();++i){auto& n=nodes_[i];n.clone=At(bundle_,i);
   if(i==0){Need(n.clone.m_Kind==YYTK::VALUE_UNDEFINED,"native_global_placeholder_untouched");
    n.clone=bootstrap_;stats.stage="authentic_global_bundle_install";SetAt(bundle_,i,n.clone);}
   if(n.weakRecord>=0){Need(n.clone.m_Kind==YYTK::VALUE_UNDEFINED,"native_weak_placeholder_untouched");continue;}
   Need(n.clone.m_Kind==n.source.m_Kind&&n.clone.m_Pointer&&n.clone.m_Pointer!=n.source.m_Pointer,"genuine_fresh_clone");
   Need(!index_.contains({static_cast<unsigned>(n.clone.m_Kind),n.clone.m_Pointer}),"clone_disjoint_from_all_source_nodes");
   Need(i==0?n.clone.m_Pointer==bootstrap_.m_Pointer:n.clone.m_Pointer!=bootstrap_.m_Pointer,"authentic_global_only_node_zero");
   auto& identities=n.clone.m_Kind==YYTK::VALUE_ARRAY?freshArrays:freshObjects;
   Need(identities.insert(n.clone.m_Pointer).second,"one_clone_per_source_identity");}
  owned_=nodes_[0].clone;
  Need(Read<void*>(owned_.m_Pointer)==Read<void*>(real_.m_Pointer)&&Read<unsigned>(owned_.m_Pointer,0x74)==0
       &&Read<unsigned>(owned_.m_Pointer,0x78)==YYTK::VALUE_UNSET,"native_global_class_and_unset");
  for(unsigned i=0;i<nodes_.size();++i){auto& n=nodes_[i];if(n.weakRecord<0)continue;
   n.clone=b_.weakCreate(owned_);stats.stage="weak_wrapper_root";b_.anchor(n.clone);
   Need(n.clone.m_Kind==YYTK::VALUE_OBJECT&&n.clone.m_Pointer&&n.clone.m_Pointer!=n.source.m_Pointer
     &&Read<unsigned>(n.clone.m_Pointer,0x74)==6&&Read<void*>(n.clone.m_Pointer)==Read<void*>(n.source.m_Pointer),"genuine_fresh_weak_factory_object");
   Need(!index_.contains({YYTK::VALUE_OBJECT,n.clone.m_Pointer})&&freshObjects.insert(n.clone.m_Pointer).second,"disjoint_weak_factory_identity");
   SetAt(bundle_,i,n.clone);
   const auto& weak=b_.weakRecords[static_cast<unsigned>(n.weakRecord)];
   stats.stage="weak_accessor_get";auto accessor=b_.weakAccessor(n.clone);stats.stage="weak_accessor_root";b_.anchor(accessor);
   Need(accessor.m_Kind==YYTK::VALUE_OBJECT&&accessor.m_Pointer&&accessor.m_Pointer!=weak.accessor.m_Pointer
     &&Read<unsigned>(accessor.m_Pointer,0x74)==4&&!index_.contains({YYTK::VALUE_OBJECT,accessor.m_Pointer})
     &&!accessorOwners_.contains(accessor.m_Pointer)&&freshObjects.insert(accessor.m_Pointer).second,"genuine_fresh_weak_accessor_identity");
   Need(accessorClones_.emplace(weak.accessor.m_Pointer,std::move(accessor)).second,"unique_owned_weak_accessor");
  }
  // Every generic node and weak wrapper exists before any weak target is
  // installed, preserving cycles without transient links to original owners.
  for(auto& n:nodes_)if(n.weakRecord>=0){const auto& weak=b_.weakRecords[static_cast<unsigned>(n.weakRecord)];
   b_.weakSetTarget(n.clone,weak.live?Mapped(weak.target):RV());
  }
  Repair();VerifyOwned();VerifySource();prepared_=true;stats.metadataSlots=static_cast<unsigned>(slots_.size());stats.stage="prepared_disposable_static_context";
 }
 const RV& Global()const{if(consumed_)throw std::runtime_error("consumed_preparation_context");return owned_;}
 void VerifySources(){Need(!consumed_&&prepared_&&!active_,"postflight_after_static_restore");
  Need(*cache_==sourceCache_,"source_cache_restored");
  for(const auto& slot:slots_)Need(*slot.address==slot.source,"source_metadata_restored");
  VerifySource();stats.sourceVerified=true;
 }
 void RetainActorStatics(){
  Need(active_,"retain_actor_statics_inside_lease");
  // Pin lazily initialized genuine objects before replacing process metadata.
  // No source pointers are installed or overwritten by this retention step.
  for(const auto& slot:slots_)if(*slot.address&&*slot.address!=slot.actor){b_.anchor(Wrap(*slot.address));++stats.anchoredLazyStatics;}
 }

 RV MappedValue(const RV& actualSource){Need(!consumed_&&prepared_&&!active_&&b_.thread==GetCurrentThreadId(),"prepared_resource_mapping");return Mapped(actualSource);}
 // Trusted DS/resource integration can replace source-qualified handle edges
 // on these cloned nodes; leave the already cloned ARRAY/OBJECT aliases intact.
 // Source parity is still checked after Execute. This is not a wire visitor.
 template<class Visitor>void VisitClonedNodes(Visitor&& visitor){
  Need(!consumed_&&prepared_&&!active_&&b_.thread==GetCurrentThreadId(),"prepared_resource_visit");
  for(const auto& node:nodes_)visitor(node.source,node.clone);
 }
 // Consume the verified preparation exactly once. New callbacks must belong
 // to the persistent owner; none of the captured preparation callbacks survive.
 std::unique_ptr<runtimestatics::RuntimeContext> Seal(runtimestatics::Bindings bindings){
  Need(!consumed_&&prepared_&&!active_&&stats.sourceVerified&&stats.metadataRestored&&stats.cacheRestored
    &&b_.thread==GetCurrentThreadId(),"seal_verified_idle_static_context");
  runtimestatics::Snapshot snapshot;snapshot.global=static_cast<Object*>(owned_.m_Pointer);
  snapshot.cacheSlot=cache_;snapshot.actorCache=actorCache_;
  for(const auto& slot:slots_)snapshot.metadata.push_back({slot.address,slot.actor});
  for(const auto& flag:flags_)snapshot.flags.push_back({flag.address,flag.actor,flag.actorOwned});
  std::map<int*,int> guards;
  for(const auto& pointer:b_.compiledPointers)if(pointer.guard){const auto [found,inserted]=guards.emplace(pointer.guard,pointer.guardBefore);
   Need(inserted||found->second==pointer.guardBefore,"seal_consistent_crt_guard");}
  for(const auto& [address,value]:guards)snapshot.guards.push_back({address,value});
  consumed_=true;
  auto runtime=std::unique_ptr<runtimestatics::RuntimeContext>(new runtimestatics::RuntimeContext(std::move(bindings),std::move(snapshot)));
  // Runtime now owns a replacement managed root set. Preparation-only graph
  // and callbacks may be dropped; caller separately clears its prep root keys.
  b_=Bindings{};resourceRoots_.clear();nodes_.clear();index_.clear();weakBySource_.clear();accessorOwners_.clear();accessorClones_.clear();
  slots_.clear();slotSet_.clear();flags_.clear();real_=RV();bootstrap_=RV();bundle_=RV();owned_=RV();
  prepared_=false;stats.stage="sealed_runtime_static_context";return runtime;
 }
 // Caller enters its EXISTING dual-Global/controller/RNG scope inside body.
 // No production retention is claimed: newly allocated statics/cache stay in
 // this disposable process; native cache destruction/checkpoint is unresolved.
 template<class Body>void Execute(Body&& body){
  Need(!consumed_&&prepared_&&!active_&&b_.thread==GetCurrentThreadId(),"prepared_engine_thread");
  Need(*cache_==sourceCache_,"unchanged_world_static_cache");for(const auto& slot:slots_)Need(*slot.address==slot.source,"unchanged_world_metadata");
  for(const auto& pointer:b_.compiledPointers)if(pointer.guard)Need(Read<int>(pointer.guard)==pointer.guardBefore,"unchanged_world_compiled_crt_guard");
  for(const auto& flag:flags_)Need(Read<unsigned char>(flag.address)==flag.source,"unchanged_world_compiled_gml_flag");
  active_=true;exchanged_=0;flagsExchanged_=0;
  try{for(auto& slot:slots_){InterlockedExchangePointer(slot.address,slot.actor);++exchanged_;}
   for(auto& flag:flags_){if(flag.actorOwned)*flag.address=flag.actor;++flagsExchanged_;}
   InterlockedExchangePointer(cache_,actorCache_);body();RetainActorStatics();Restore();
  }catch(...){try{RetainActorStatics();}catch(...){}Restore();throw;}
  Need(stats.metadataRestored&&stats.cacheRestored,"restored_world_static_metadata");stats.stage="closed_disposable_static_context";
 }
};
}
