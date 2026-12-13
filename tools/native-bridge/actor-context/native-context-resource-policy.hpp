#pragma once
#include "native-context-resource-snapshot.hpp"
#include <bit>
#include <cmath>
#include <map>
#include <set>
namespace stonks::actorcontext::resources::detail {
struct Budget {
 std::size_t nodes=0,bytes=0;
 bool Node(unsigned depth)noexcept{if(depth>MaxDepth||nodes==MaxNodes)return false;++nodes;return true;}
 bool Bytes(std::size_t n)noexcept{if(n>MaxBytes-bytes)return false;bytes+=n;return true;}
};
inline bool Scalar(unsigned kind,std::uint64_t bits)noexcept{
 switch(kind){case YYTK::VALUE_REAL:return std::isfinite(std::bit_cast<double>(bits));
 case YYTK::VALUE_INT32:return bits<=UINT32_MAX;case YYTK::VALUE_INT64:case YYTK::VALUE_NULL:case YYTK::VALUE_UNDEFINED:return true;
 case YYTK::VALUE_BOOL:{const auto n=std::bit_cast<double>(bits);return n==0||n==1;}default:return false;}
}
inline bool SafeMapKey(unsigned kind)noexcept{return kind==YYTK::VALUE_STRING||kind==YYTK::VALUE_REAL||kind==YYTK::VALUE_INT32||kind==YYTK::VALUE_INT64||kind==YYTK::VALUE_BOOL;}
inline std::optional<unsigned> ScalarBytes(unsigned kind,std::uint64_t bits)noexcept{
 if(!Scalar(kind,bits))return std::nullopt;
 if(kind==YYTK::VALUE_NULL||kind==YYTK::VALUE_UNDEFINED)return 0;
 return kind==YYTK::VALUE_INT32?4u:8u;
}
struct Identity {unsigned domain=0,kind=0;std::uint64_t bits=0;auto operator<=>(const Identity&)const=default;};
enum class Visit {New,Alias,Cycle};
struct Link {Visit visit;unsigned ordinal;};
class Graph {
 std::map<Identity,unsigned> seen_;std::set<Identity> active_;
public:
 Link Enter(Identity id){if(const auto it=seen_.find(id);it!=seen_.end())return {active_.contains(id)?Visit::Cycle:Visit::Alias,it->second};const auto ordinal=static_cast<unsigned>(seen_.size());seen_.emplace(id,ordinal);active_.insert(id);return {Visit::New,ordinal};}
 void Leave(Identity id){active_.erase(id);}
};
inline bool Binding(const retirement::Binding& b)noexcept{return retirement::detail::ValidBinding(b)&&b.actor.host==b.actor.player&&b.connectionGeneration==0;}
}
