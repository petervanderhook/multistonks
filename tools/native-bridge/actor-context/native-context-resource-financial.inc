// Included in the existing snapshot owner: no new hooks, setters or originals.
#include "native-financial-row-pins.inc"
void FinanceBuild(){const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));const unsigned e=steam?1u:0u;
 for(const auto& pin:FinancePins){const auto* entry=base+pin.rva[e];Need(Memory(entry,pin.length[e]),Code::WrongBuild);MEMORY_BASIC_INFORMATION memory{};Need(VirtualQuery(entry,&memory,sizeof(memory))&&memory.Type==MEM_IMAGE&&memory.AllocationBase==base,Code::WrongBuild);
  const auto digest=Hash({reinterpret_cast<const char*>(entry),pin.length[e]});constexpr char hex[]="0123456789abcdef";for(unsigned i=0;i<32;++i)Need(pin.sha[e][i*2]==hex[digest[i]>>4]&&pin.sha[e][i*2+1]==hex[digest[i]&15],Code::WrongBuild);
  if(pin.named){void* named=nullptr;Need(AurieSuccess(engine->GetNamedRoutinePointer(pin.name,&named))&&named==entry,Code::WrongBuild);}
 }
}
struct FinancialPass {FinancialRowsResult result;retirement::Number date;std::string witness;};
struct FinancialReader {
 Impl& s;detail::FinanceBudget& budget;FinancialPass out;unsigned root=0,row=0;
 std::deque<RValue> held;std::map<std::pair<unsigned,std::uintptr_t>,unsigned> seen;std::set<std::pair<unsigned,std::uintptr_t>> active;
 std::vector<unsigned> schemas;std::string shape;
 void Bytes(std::string& target,std::string_view data){Need(budget.Bytes(data.size()),Code::Limit);target.append(data);}
 void N(std::string& target,std::uint64_t n){char b[8];for(unsigned i=0;i<8;++i)b[i]=static_cast<char>(n>>(i*8));Bytes(target,{b,8});}
 void W(std::uint64_t n){N(out.witness,n);}
 void S(std::uint64_t n){N(shape,n);}
 RValue Call(const char* name,std::initializer_list<RValue> args){Need(budget.Call(),Code::Limit);return s.Call(name,args);}
 template<class T>T Read(const void* pointer){Need(Memory(pointer,sizeof(T)));T value;std::memcpy(&value,pointer,sizeof(T));return value;}
 std::string Text(const RValue& value){Need(value.m_Kind==VALUE_STRING);const auto n=Count(Call("string_byte_length",{value}),MaxStringBytes);const auto* text=value.ToCString();Need(Memory(text,n+1)&&text[n]==0&&!std::memchr(text,0,n));Need(budget.Bytes(n),Code::Limit);return {text,n};}
 void Value(const RValue& value){W(static_cast<unsigned>(value.m_Kind));if(value.m_Kind==VALUE_STRING){const auto text=Text(value);W(text.size());Bytes(out.witness,text);}else W(Bits(value));}
 void Issue(unsigned node,FinancialProblem problem,int kind=-1){Need(out.result.unresolved.size()<256,Code::Limit);out.result.unresolved.push_back({root,row,node,problem,kind});}
 RValue Keep(RValue value){held.push_back(value);return value;}
 std::size_t Size(RValue& value){std::size_t n=0;Need(value.m_Kind==VALUE_ARRAY&&AurieSuccess(s.engine->GetArraySize(value,n)));Need(n<=detail::FinanceMaxNodes,Code::Limit);return n;}
 RValue At(RValue& value,unsigned i){RValue* child=nullptr;Need(AurieSuccess(s.engine->GetArrayEntry(value,i,child))&&Memory(child,sizeof(*child)));return Keep(*child);}
 struct Slot {int key=-1;RValue value;};
 struct Table {const void* object=nullptr;const void* map=nullptr;const void* entries=nullptr;unsigned bound=0;std::vector<Slot> eligible;};
 Table Raw(const RValue& value,unsigned node){Table table;table.object=value.m_Pointer;Need(Memory(table.object,0x78));const auto* object=static_cast<const unsigned char*>(table.object);table.map=Read<void*>(object+8);W(reinterpret_cast<std::uintptr_t>(table.object));W(reinterpret_cast<std::uintptr_t>(table.map));if(!table.map)return table;
  const auto* map=static_cast<const unsigned char*>(table.map);table.bound=Read<unsigned>(map);Need(budget.Slots(table.bound),Code::Limit);const auto header=Read<unsigned>(map+4);table.entries=Read<void*>(map+16);W(table.bound);W(header);W(reinterpret_cast<std::uintptr_t>(table.entries));Need(table.bound<=detail::FinanceMaxSlots&&(!table.bound||Memory(table.entries,static_cast<std::size_t>(table.bound)*16)));
  out.result.nodes[node].rawSlots=table.bound;
  for(unsigned i=0;i<table.bound;++i){const auto* slot=static_cast<const unsigned char*>(table.entries)+static_cast<std::size_t>(i)*16;const auto status=Read<std::int32_t>(slot+12);W(static_cast<std::uint32_t>(status));if(status<=0)continue;
   auto* raw=Read<RValue*>(slot);const auto key=Read<int>(slot+8);Need(Memory(raw,sizeof(*raw)));W(static_cast<unsigned>(key));Value(*raw);
   if(raw->m_Kind==static_cast<RValueType>(0x00ffffff)){++out.result.nodes[node].excludedUnset;continue;}
   Need(detail::CloneEligible(status,static_cast<unsigned>(raw->m_Kind)));table.eligible.push_back({key,*raw});held.push_back(*raw);
  }
  out.result.nodes[node].cloneEligible=static_cast<unsigned>(table.eligible.size());return table;
 }
 void StableTable(const Table& table){const auto* object=static_cast<const unsigned char*>(table.object);Need(Read<void*>(object+8)==table.map,Code::Unstable);if(!table.map)return;const auto* map=static_cast<const unsigned char*>(table.map);Need(Read<unsigned>(map)==table.bound&&Read<void*>(map+16)==table.entries,Code::Unstable);}
 struct Constructor {const CScript* script=nullptr;const void* statics=nullptr;const char* name=nullptr;bool valid=false;};
 Constructor Ctor(unsigned schema){Constructor result;if(schema>1)return result;const auto e=s.steam?1u:0u;const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));const int id=Read<int>(base+FinanceCtorIndex[schema][e]);const auto* cache=Read<void*>(base+FinanceCtorCache[schema][e]);W(static_cast<unsigned>(id));W(reinterpret_cast<std::uintptr_t>(cache));if(id<100000||!cache)return result;
  CScript* script=nullptr;Need(budget.Call(),Code::Limit);if(!AurieSuccess(s.engine->GetScriptData(id-100000,script))||!Memory(script,sizeof(*script))||!Memory(script->m_Functions,sizeof(YYGMLFuncs)))return result;
  result.script=script;result.statics=script->m_StaticObject;result.name=script->m_Name;W(reinterpret_cast<std::uintptr_t>(script));W(reinterpret_cast<std::uintptr_t>(result.statics));W(reinterpret_cast<std::uintptr_t>(result.name));W(reinterpret_cast<std::uintptr_t>(script->m_Functions->m_ScriptFunction));
  result.valid=result.statics==cache&&reinterpret_cast<const void*>(script->m_Functions->m_ScriptFunction)==base+FinanceCtorEntry[schema][e]&&Memory(result.name,7);
  if(result.valid){unsigned length=0;while(length<256&&Read<char>(result.name+length))++length;Need(length<256,Code::Limit);W(length);Bytes(out.witness,{result.name,length});}return result;
 }
 bool PrototypePath(const RValue& value,unsigned index,unsigned schema,unsigned subtype,const void* link20,const void* link28,unsigned& nextSchema){const auto e=s.steam?1u:0u;const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));const auto* object=static_cast<const unsigned char*>(value.m_Pointer);const auto* vtable=Read<void*>(object);const auto* shared=Read<void*>(base+FinanceSharedRoot[e]);W(reinterpret_cast<std::uintptr_t>(vtable));W(reinterpret_cast<std::uintptr_t>(shared));
  const auto* get=Read<void*>(object+0x30);const auto* remove=Read<void*>(object+0x38);const auto* define=Read<void*>(object+0x40);W(reinterpret_cast<std::uintptr_t>(get));W(reinterpret_cast<std::uintptr_t>(remove));W(reinterpret_cast<std::uintptr_t>(define));
  bool path=false,handlers=false;
  if(schema<2){const auto ctor=Ctor(schema);path=ctor.valid&&detail::FinancialOrdinaryPath(subtype,reinterpret_cast<std::uintptr_t>(vtable),reinterpret_cast<std::uintptr_t>(link28),reinterpret_cast<std::uintptr_t>(link20),reinterpret_cast<std::uintptr_t>(base+FinanceBaseVtable[e]),reinterpret_cast<std::uintptr_t>(base+FinanceStructMarker[e]),reinterpret_cast<std::uintptr_t>(ctor.statics));nextSchema=3+schema;out.result.nodes[index].ordinaryRow=path;handlers=get==base+FinanceHandlers[e][0]&&remove==base+FinanceHandlers[e][1]&&define==base+FinanceHandlers[e][2];}
  else if(schema==3||schema==4){const auto ctor=Ctor(schema-3);path=ctor.valid&&value.m_Pointer==ctor.statics&&subtype==0&&vtable==base+FinanceBaseVtable[e]&&link20==shared&&(link28==ctor.name||link28==base+FinanceInitialMarker[e]);nextSchema=5;out.result.nodes[index].sharedStatic=path;handlers=get==base+FinanceHandlers[e][0]&&!remove&&!define;}
  else if(schema==5){path=value.m_Pointer==shared&&subtype==29&&vtable==base+FinanceBaseVtable[e]&&link28==base+FinanceStructMarker[e]&&!link20;out.result.nodes[index].sharedStatic=path;nextSchema=5;
   // Builtin prototype exposes native properties beyond the ordinary own map;
   // it is inspected as a shared native boundary, never empty actor DATA.
   handlers=false;
  }
  if(!path||!handlers)Issue(index,FinancialProblem::UnknownObject,VALUE_OBJECT);
  // The ordinary static_get path reads +20 only. Exclude its source-proven
  // seven-byte special-name path without invoking a fallback/constructor.
  if(path){Need(Memory(link28,7));const auto* special=base+(s.steam?0x2be30c0:0x2baa980);Need(Memory(special,7),Code::WrongBuild);if(!std::memcmp(link28,special,7)){Issue(index,FinancialProblem::UnknownObject,VALUE_OBJECT);path=false;}}
  out.result.nodes[index].prototypePathProven=path;return path;
 }
 unsigned Node(RValue value,unsigned depth,unsigned schema=2){Need(budget.Node(depth),Code::Limit);held.push_back(value);const auto kind=static_cast<unsigned>(value.m_Kind);Value(value);
  const bool linked=kind==VALUE_ARRAY||kind==VALUE_OBJECT;const auto identity=std::pair{kind,reinterpret_cast<std::uintptr_t>(value.m_Pointer)};
  if(linked){Need(identity.second);if(const auto found=seen.find(identity);found!=seen.end()){S(found->second);if(active.contains(identity))Issue(found->second,FinancialProblem::Cycle,static_cast<int>(kind));if(schema<2&&schemas[found->second]!=schema)Issue(found->second,FinancialProblem::UnknownOwnField,static_cast<int>(kind));return found->second;}}
  const auto index=static_cast<unsigned>(out.result.nodes.size());FinancialNodeShape node;node.ordinal=index;node.nativeKind=static_cast<int>(kind);out.result.nodes.push_back(node);schemas.push_back(schema);S(index);S(kind);
  if(!linked){if(kind==VALUE_REAL||kind==VALUE_INT32||kind==VALUE_INT64||kind==VALUE_BOOL){auto& target=out.result.nodes[index];target.finiteKnown=true;target.finite=std::isfinite(value.ToDouble());S(target.finite);if(!target.finite)Issue(index,FinancialProblem::Nonfinite,static_cast<int>(kind));if(kind==VALUE_BOOL&&value.ToDouble()!=0&&value.ToDouble()!=1)Issue(index,FinancialProblem::UnsupportedKind,static_cast<int>(kind));}
   else if(kind==VALUE_STRING){const auto text=Text(value);out.result.nodes[index].extent=text.size();S(text.size());}
   else if(kind!=VALUE_NULL&&kind!=VALUE_UNDEFINED)Issue(index,FinancialProblem::UnsupportedKind,static_cast<int>(kind));return index;}
  seen.emplace(identity,index);active.insert(identity);
  if(kind==VALUE_ARRAY){const auto size=Size(value);out.result.nodes[index].extent=size;S(size);for(unsigned i=0;i<size;++i){const auto child=Node(At(value,i),depth+1);out.result.nodes[index].items.push_back(child);}Need(Size(value)==size,Code::Unstable);}
  else Object(value,index,depth,schema);
  active.erase(identity);return index;
 }
 void Object(const RValue& value,unsigned index,unsigned depth,unsigned schema){
  Need(Memory(value.m_Pointer,0x78));
  auto method=Call("is_method",{value}),structure=Call("is_struct",{value});Need(method.m_Kind==VALUE_BOOL&&structure.m_Kind==VALUE_BOOL);const bool isMethod=Flag(method),isStruct=Flag(structure);
  out.result.nodes[index].methodKnown=out.result.nodes[index].structKnown=true;out.result.nodes[index].isMethod=isMethod;out.result.nodes[index].isStruct=isStruct;S(isMethod);S(isStruct);if(isMethod){Issue(index,FinancialProblem::Method,VALUE_OBJECT);return;}if(!isStruct){Issue(index,FinancialProblem::UnknownObject,VALUE_OBJECT);return;}
  const auto* object=static_cast<const unsigned char*>(value.m_Pointer);Need(Memory(object,0x78));const auto subtype=Read<unsigned>(object+0x74);const auto link20=Read<void*>(object+0x20),link28=Read<void*>(object+0x28);out.result.nodes[index].objectSubtype=subtype;out.result.nodes[index].link28Present=link28!=nullptr;W(subtype);W(reinterpret_cast<std::uintptr_t>(link20));W(reinterpret_cast<std::uintptr_t>(link28));S(subtype);S(link28!=nullptr);
  // is_struct excludes instances only. Enroll only source-closed actual
  // constructor/cache/class/handler paths, keeping shared statics distinct.
  unsigned nextSchema=2;const bool ordinary=PrototypePath(value,index,schema,subtype,link20,link28,nextSchema);
  auto table=Raw(value,index);Need(table.eligible.size()<=detail::FinanceMaxFields,Code::Limit);
  auto names=Keep(Call("variable_struct_get_names",{value}));const auto count=Size(names);Need(count<=detail::FinanceMaxFields,Code::Limit);out.result.nodes[index].visibleNames=static_cast<unsigned>(count);
  struct Named {std::string name;};std::vector<Named> fields;for(unsigned i=0;i<count;++i){auto key=At(names,i);auto text=Text(key);W(text.size());Bytes(out.witness,text);fields.push_back({std::move(text)});}std::sort(fields.begin(),fields.end(),[](const auto& a,const auto& b){return Less(a.name,b.name);});
  bool exactSet=schema<2&&count==(schema==0?detail::LoanNames.size():detail::BondNames.size());std::set<unsigned> members;std::vector<int> rawKeys;for(const auto& slot:table.eligible)rawKeys.push_back(slot.key);
  for(unsigned i=0;i<fields.size();++i){Need(!i||fields[i-1].name!=fields[i].name,Code::Unstable);const auto known=detail::FinancialMember(schema,fields[i].name);unsigned child=UINT_MAX;
   if(known==UINT_MAX||!members.insert(known).second){exactSet=false;Issue(index,FinancialProblem::UnknownOwnField);}
   else {const auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));const auto metadata=schema==0?FinanceLoanFields[known][s.steam?1:0]:FinanceBondFields[known][s.steam?1:0];const int id=Read<int>(base+metadata);Need(id>=0,Code::WrongBuild);W(static_cast<unsigned>(id));auto found=std::find_if(table.eligible.begin(),table.eligible.end(),[&](const auto& slot){return slot.key==id;});
    if(found==table.eligible.end()){Issue(index,FinancialProblem::HiddenCloneValue);exactSet=false;}else child=Node(found->value,depth+1);
   }
   // Known members resolve by pinned source metadata IDs, never by invoking
   // native getter handlers or registering a previously unknown field name.
   out.result.nodes[index].fields.push_back({known,static_cast<unsigned>(fields[i].name.size()),child});S(known);S(fields[i].name.size());
  }
  const bool complete=detail::CompleteVisibleCount(rawKeys,static_cast<unsigned>(count),true);out.result.nodes[index].visibleComplete=complete;out.result.nodes[index].expectedOwnSet=exactSet;S(complete);S(exactSet);
  if(!complete)Issue(index,FinancialProblem::HiddenCloneValue,VALUE_OBJECT);
  // Walk every raw value too: hidden methods/resources remain explicit.
  for(const auto& slot:table.eligible)out.result.nodes[index].items.push_back(Node(slot.value,depth+1));
  if(ordinary){auto parent=Keep(Call("static_get",{value}));if(parent.m_Kind==VALUE_UNDEFINED){Need(!link20,Code::Unstable);out.result.nodes[index].staticStatus=ReflectionStatus::Observed;}
   else if(parent.m_Kind==VALUE_OBJECT&&parent.m_Pointer==link20){const auto child=Node(parent,depth+1,nextSchema);out.result.nodes[index].staticNode=child;out.result.nodes[index].staticStatus=ReflectionStatus::Observed;}
   else{out.result.nodes[index].staticStatus=ReflectionStatus::Unsupported;Issue(index,FinancialProblem::UnknownObject,parent.m_Kind);}}
  else out.result.nodes[index].staticStatus=ReflectionStatus::Unsupported;
  StableTable(table);Need(Read<unsigned>(object+0x74)==subtype&&Read<void*>(object+0x20)==link20&&Read<void*>(object+0x28)==link28,Code::Unstable);
 }
 FinancialPass Run(CInstance* actual,const actorcells::Source& source){s.ActualCurrent(actual,source);out.date=s.CurrentDate(source);std::array<RValue,2> roots;std::array<RootIdentity,2> images;constexpr const char* names[]{"loans","bonds"};
  for(root=0;root<2;++root){row=0;auto& summary=out.result.roots[root];summary.present=Flag(Call("variable_global_exists",{RValue(names[root])}));images[root].present=summary.present;if(!summary.present){Issue(0,FinancialProblem::MissingRoot);continue;}roots[root]=Keep(Call("variable_global_get",{RValue(names[root])}));auto& value=roots[root];summary.nativeKind=value.m_Kind;images[root].kind=value.m_Kind;images[root].bits=Bits(value);Value(value);if(value.m_Kind!=VALUE_ARRAY){Issue(0,FinancialProblem::WrongRootKind,value.m_Kind);continue;}const auto size=Size(value);Need(budget.Rows(static_cast<unsigned>(size)),Code::Limit);summary.entries=size;
   for(row=0;row<size;++row){auto entry=At(value,row);if(entry.m_Kind!=VALUE_OBJECT)Issue(static_cast<unsigned>(out.result.nodes.size()),FinancialProblem::UnsupportedKind,entry.m_Kind);summary.rows.push_back(Node(entry,0,root));}
   Need(Size(value)==size,Code::Unstable);
  }
  for(unsigned i=0;i<2;++i){const bool present=Flag(Call("variable_global_exists",{RValue(names[i])}));Need(present==images[i].present,Code::Unstable);if(present){const auto value=Call("variable_global_get",{RValue(names[i])});Need(static_cast<unsigned>(value.m_Kind)==images[i].kind&&Bits(value)==images[i].bits,Code::Unstable);}}
  s.ActualCurrent(actual,source);Need(s.CurrentDate(source)==out.date,Code::Unstable);shape.clear();Bytes(shape,"NFRS1");
  for(const auto& item:out.result.roots){S(item.index);S(item.present);S(static_cast<unsigned>(item.nativeKind));S(item.entries);S(item.rows.size());for(auto n:item.rows)S(n);}
  S(out.result.nodes.size());for(const auto& n:out.result.nodes){S(static_cast<unsigned>(n.nativeKind));S(n.ordinal);S(n.extent);S(n.finiteKnown);S(n.finite);S(n.methodKnown);S(n.isMethod);S(n.structKnown);S(n.isStruct);S(n.objectSubtype);S(n.rawSlots);S(n.cloneEligible);S(n.excludedUnset);S(n.visibleNames);S(n.visibleComplete);S(n.expectedOwnSet);S(n.link28Present);S(n.ordinaryRow);S(n.sharedStatic);S(n.prototypePathProven);S(static_cast<unsigned>(n.staticStatus));S(n.staticNode.has_value());if(n.staticNode)S(*n.staticNode);S(n.items.size());for(auto child:n.items)S(child);S(n.fields.size());for(const auto& f:n.fields){S(f.knownMember);S(f.nameBytes);S(f.node);}}
  S(out.result.unresolved.size());for(const auto& issue:out.result.unresolved){S(issue.root);S(issue.row);S(issue.node);S(static_cast<unsigned>(issue.problem));S(static_cast<unsigned>(issue.nativeKind));}
  out.result.shapeFingerprint=Hash(shape);return std::move(out);
 }
};
FinancialPass ReadFinancial(CInstance* actual,const actorcells::Source& source,detail::FinanceBudget& budget){FinancialReader reader{*this,budget};return reader.Run(actual,source);}
