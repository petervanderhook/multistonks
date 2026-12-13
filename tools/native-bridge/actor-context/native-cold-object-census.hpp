// Read-only metadata for the fixed disposable initialization flow.
// Source-qualified ScriptRef layout; counts never grant alias isolation.
#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <set>
#include <map>

namespace stonks::actorcontext::fieldcontext::coldobjects {
struct Summary {
 unsigned objectReferences=0,uniqueObjects=0,scriptRefs=0,unreadable=0,otherKinds=0;
 std::array<unsigned,32> objectKinds{};
 unsigned boundReal=0,boundOwned=0,boundNull=0,boundOther=0;
 unsigned scopeReal=0,scopeOwned=0,scopeUnset=0,scopeOther=0;
 unsigned cppCalls=0,yycCalls=0,callScripts=0,staticNull=0,uniqueStatics=0;
 unsigned scriptMetadata=0,scriptMetadataMiss=0,staticMetadataMatch=0,staticMetadataMismatch=0;
 unsigned codePrototypeMatch=0,codePrototypeMismatch=0,missingCode=0;
 unsigned uniqueCodeObjects=0,uniqueScriptObjects=0;
 unsigned bindingChanges=0,scopeChanges=0,staticLinkChanges=0,metadataChanges=0,missingPriorRefs=0,newRefs=0;
 bool wholeActorReady=false,fullAliasIsolation=false;
};
class Census {
 using RV=YYTK::RValue;
 YYTK::YYTKInterface* engine_;void* real_;void* owned_;
 std::function<bool(const void*,std::size_t)> memory_;
 std::set<const void*> objects_,statics_,codes_,scripts_;
 struct State {std::array<unsigned char,16> scope{},bound{};void* staticObject=nullptr;void* directScript=nullptr;void* cpp=nullptr;void* yyc=nullptr;void* metadata=nullptr;void* metadataStatic=nullptr;void* code=nullptr;void* codePrototype=nullptr;};
 std::map<const void*,State> states_;
 State* current_=nullptr;
 template<class T>T Read(const void* p,std::size_t offset){T v{};std::memcpy(&v,static_cast<const unsigned char*>(p)+offset,sizeof(v));return v;}
 bool Accessible(const void* p,std::size_t n){return p&&memory_&&memory_(p,n);}
 void Metadata(const void* pointer,const void* expectedStatic){
  if(!Accessible(pointer,0x30)){++summary.scriptMetadataMiss;return;}
  ++summary.scriptMetadata;scripts_.insert(pointer);
  if(current_)current_->metadata=const_cast<void*>(pointer);
  const auto actual=Read<void*>(pointer,0x18);if(current_)current_->metadataStatic=actual;
  if(actual==expectedStatic)++summary.staticMetadataMatch;else ++summary.staticMetadataMismatch;
  const auto code=Read<void*>(pointer,8);
  if(!code){++summary.missingCode;return;}
  if(!Accessible(code,0xb8)){++summary.unreadable;return;}
  codes_.insert(code);if(current_){current_->code=code;current_->codePrototype=Read<void*>(code,0xb0);}
  if(Read<void*>(code,0xb0)==expectedStatic)++summary.codePrototypeMatch;else ++summary.codePrototypeMismatch;
 }
public:
 Summary summary;
 Census(YYTK::YYTKInterface* engine,void* real,void* owned,
        std::function<bool(const void*,std::size_t)> readable)
  :engine_(engine),real_(real),owned_(owned),memory_(std::move(readable)){}
 void Observe(const RV& raw){
  if(raw.m_Kind!=YYTK::VALUE_OBJECT)return;
  ++summary.objectReferences;const auto object=raw.m_Pointer;
  if(!objects_.insert(object).second)return;
  ++summary.uniqueObjects;
  if(!Accessible(object,0x80)){++summary.unreadable;return;}
  const auto kind=Read<std::uint32_t>(object,0x74);
  if(kind<summary.objectKinds.size())++summary.objectKinds[kind];else ++summary.otherKinds;
  if(kind!=3)return;
  ++summary.scriptRefs;
  if(!Accessible(object,0xe0)){++summary.unreadable;return;}
  const auto bound=Read<void*>(object,0xa8),scope=Read<void*>(object,0x98);
  const auto scopeKind=Read<std::uint32_t>(object,0xa4);
  const auto boundKind=Read<std::uint32_t>(object,0xb4);
  if(boundKind==YYTK::VALUE_OBJECT&&bound==real_)++summary.boundReal;else if(boundKind==YYTK::VALUE_OBJECT&&bound==owned_)++summary.boundOwned;
  else if(!bound&&(boundKind==0xffffff||boundKind==YYTK::VALUE_UNDEFINED))++summary.boundNull;else ++summary.boundOther;
  auto& state=states_[object];current_=&state;
  std::memcpy(state.scope.data(),static_cast<const unsigned char*>(object)+0x98,16);
  std::memcpy(state.bound.data(),static_cast<const unsigned char*>(object)+0xa8,16);
  if(scopeKind==0xffffff)++summary.scopeUnset;
  else if(scopeKind==YYTK::VALUE_OBJECT&&scope==real_)++summary.scopeReal;
  else if(scopeKind==YYTK::VALUE_OBJECT&&scope==owned_)++summary.scopeOwned;
  else ++summary.scopeOther;
  const auto staticObject=Read<void*>(object,0xb8);
  if(!staticObject)++summary.staticNull;else statics_.insert(staticObject);state.staticObject=staticObject;
  const auto directScript=Read<void*>(object,0x80);
  const auto cpp=Read<void*>(object,0x88),yyc=Read<void*>(object,0x90);
  state.directScript=directScript;state.cpp=cpp;state.yyc=yyc;
  summary.cppCalls+=cpp!=nullptr;summary.yycCalls+=yyc!=nullptr;summary.callScripts+=directScript!=nullptr;
  if(directScript){Metadata(directScript,staticObject);return;}
  if(!yyc||cpp)return; // Native builtin refs do not imply a CScript static owner.
  try {
   auto index=engine_->CallBuiltin("method_get_index",{raw});
   std::uint64_t bits=0;std::memcpy(&bits,&index,sizeof(bits));
   constexpr std::uint64_t ScriptTag=0x0100000500000000ULL;
   if(index.m_Kind!=YYTK::VALUE_REF||(bits&0xffffffff00000000ULL)!=ScriptTag
      ||(bits&0xffffffffULL)<100000||(bits&0xffffffffULL)>INT32_MAX){++summary.scriptMetadataMiss;return;}
   YYTK::CScript* metadata=nullptr;
   if(!Aurie::AurieSuccess(engine_->GetScriptData(static_cast<int>(bits&0xffffffffULL)-100000,metadata))||!metadata){++summary.scriptMetadataMiss;return;}
   Metadata(metadata,staticObject);
  }catch(...){++summary.scriptMetadataMiss;}
 }
 void Compare(const Census& prior){
  for(const auto& [object,before]:prior.states_){const auto found=states_.find(object);if(found==states_.end()){++summary.missingPriorRefs;continue;}const auto& after=found->second;
   summary.bindingChanges+=before.bound!=after.bound;summary.scopeChanges+=before.scope!=after.scope;summary.staticLinkChanges+=before.staticObject!=after.staticObject;
   summary.metadataChanges+=before.metadata!=after.metadata||before.metadataStatic!=after.metadataStatic||before.code!=after.code||before.codePrototype!=after.codePrototype||before.cpp!=after.cpp||before.yyc!=after.yyc||before.directScript!=after.directScript;
  }
  for(const auto& [object,state]:states_){(void)state;summary.newRefs+=!prior.states_.contains(object);}
 }
 Summary Finish(){summary.uniqueStatics=static_cast<unsigned>(statics_.size());
  summary.uniqueScriptObjects=static_cast<unsigned>(scripts_.size());summary.uniqueCodeObjects=static_cast<unsigned>(codes_.size());return summary;}
};
}
