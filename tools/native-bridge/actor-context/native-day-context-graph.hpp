#pragma once
#include "native-day-context-frame.hpp"
#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace stonks::actorcontext::daycontext::detail {
struct Failure {Availability availability;std::vector<unsigned> path;};
inline bool ScalarKind(unsigned kind)noexcept{return kind==YYTK::VALUE_REAL||kind==YYTK::VALUE_INT32||kind==YYTK::VALUE_INT64||kind==YYTK::VALUE_BOOL||kind==YYTK::VALUE_UNDEFINED||kind==YYTK::VALUE_STRING;}
inline bool ValidScalar(const Node& n)noexcept{
 if(!n.items.empty()||!ScalarKind(n.kind))return false;
 if(n.kind==YYTK::VALUE_STRING)return n.bits==0&&n.stringBytes.size()<=MaxStringBytes;
 if(!n.stringBytes.empty())return false;
 if(n.kind==YYTK::VALUE_UNDEFINED)return n.bits==0;
 if(n.kind==YYTK::VALUE_INT32)return (n.bits>>32)==0;
 if(n.kind==YYTK::VALUE_REAL||n.kind==YYTK::VALUE_BOOL){double value=0;std::memcpy(&value,&n.bits,8);return std::isfinite(value)&&(n.kind!=YYTK::VALUE_BOOL||value==0||value==1);}
 return true;
}
// The production reader and detached fixture execute this SAME traversal.
// Adapter tokens/array identities remain transient; only local alias indices
// enter DATA. Root-level checkpoint rollback preserves prior shared aliases.
template<class Adapter> class Reader {
 Adapter& adapter_;std::vector<Node>& nodes_;std::vector<unsigned> heights_;std::unordered_map<std::uintptr_t,unsigned> seen_;std::unordered_set<std::uintptr_t> visiting_;std::size_t bytes_=0;unsigned edges_=0;
 unsigned Walk(typename Adapter::Token token,std::vector<unsigned>& path){
  if(path.size()>MaxDepth)throw Failure{Availability::Limit,path};
  const auto kind=adapter_.Kind(token);std::uintptr_t identity=0;
  if(kind==YYTK::VALUE_ARRAY){identity=adapter_.ArrayIdentity(token);if(!identity)throw Failure{Availability::Unsupported,path};if(visiting_.contains(identity))throw Failure{Availability::Unsupported,path};if(auto i=seen_.find(identity);i!=seen_.end()){if(path.size()+heights_[i->second]>MaxDepth)throw Failure{Availability::Limit,path};return i->second;}}
  if(nodes_.size()>=MaxNodes)throw Failure{Availability::Limit,path};
  if(kind!=YYTK::VALUE_ARRAY){Node node;try{node=adapter_.Scalar(token);}catch(Failure failure){failure.path=path;throw failure;}if(!ValidScalar(node))throw Failure{Availability::Unsupported,path};if(node.stringBytes.size()>MaxTotalStringBytes-bytes_)throw Failure{Availability::Limit,path};bytes_+=node.stringBytes.size();const auto index=static_cast<unsigned>(nodes_.size());nodes_.push_back(std::move(node));heights_.push_back(0);return index;}
  const auto size=adapter_.Size(token);if(size>MaxArrayItems||size>MaxEdges-edges_)throw Failure{Availability::Limit,path};edges_+=static_cast<unsigned>(size);const auto index=static_cast<unsigned>(nodes_.size());Node array;array.kind=kind;nodes_.push_back(std::move(array));heights_.push_back(0);seen_[identity]=index;visiting_.insert(identity);
  for(unsigned i=0;i<size;++i){path.push_back(i);const auto child=Walk(adapter_.Child(token,i),path);path.pop_back();nodes_[index].items.push_back(child);heights_[index]=std::max(heights_[index],1+heights_[child]);}visiting_.erase(identity);return index;
 }
public:
 Reader(Adapter& adapter,std::vector<Node>& nodes):adapter_(adapter),nodes_(nodes){}
 std::optional<unsigned> Add(typename Adapter::Token token,Failure& failure){const auto size=nodes_.size(),bytes=bytes_;const auto edges=edges_;auto seen=seen_;try{std::vector<unsigned> path;return Walk(token,path);}catch(const Failure& f){failure=f;nodes_.resize(size);heights_.resize(size);bytes_=bytes;edges_=edges;seen_=std::move(seen);visiting_.clear();return {};}}
};
bool ValidData(const Data&)noexcept;
bool Seal(Data&)noexcept;
void InitializeRoots(Data&);
}
