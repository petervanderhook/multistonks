#include "native-day-context-graph.hpp"
#include "native-actor-cell-frame-data.hpp"
#include <bcrypt.h>
#include <functional>
namespace stonks::actorcontext::daycontext::detail {
namespace {struct Descriptor {const char* name;Receiver receiver;bool resource;unsigned gog,steam;};
#include "native-day-context-catalogue.inc"
}
void InitializeRoots(Data& data){for(unsigned i=0;i<RootCount;++i){auto& root=data.roots[i];root.index=i;root.cellAlias=i;root.name=Catalogue[i].name;root.receiver=Catalogue[i].receiver;}}
bool ValidData(const Data& d)noexcept{try{
 if(!actorcells::detail::ValidSource(d.source)||!d.partial||d.wholeDayAdmission||d.wholeActorReady||d.worldContinuation||d.nodes.size()>MaxNodes)return false;
 if(d.currentDate.kind!=YYTK::VALUE_REAL&&d.currentDate.kind!=YYTK::VALUE_INT32&&d.currentDate.kind!=YYTK::VALUE_INT64)return false;
 if(d.currentDate.kind==YYTK::VALUE_REAL){double date=0;std::memcpy(&date,&d.currentDate.bits,8);if(!std::isfinite(date))return false;}
 std::size_t strings=0;unsigned edges=0;for(const auto& n:d.nodes){if(n.kind==YYTK::VALUE_ARRAY){if(n.bits||!n.stringBytes.empty()||n.items.size()>MaxArrayItems||n.items.size()>MaxEdges-edges)return false;edges+=static_cast<unsigned>(n.items.size());for(auto c:n.items)if(c>=d.nodes.size())return false;}else if(!ValidScalar(n))return false;if(n.stringBytes.size()>MaxTotalStringBytes-strings)return false;strings+=n.stringBytes.size();}
 std::vector<unsigned char> state(d.nodes.size());std::vector<unsigned> heights(d.nodes.size());std::function<bool(unsigned,unsigned)> visit=[&](unsigned index,unsigned depth){if(depth>MaxDepth||state[index]==1)return false;if(state[index]==2)return depth+heights[index]<=MaxDepth;state[index]=1;for(auto child:d.nodes[index].items){if(!visit(child,depth+1)||heights[child]>=MaxDepth)return false;heights[index]=std::max(heights[index],1+heights[child]);}state[index]=2;return true;};
 for(unsigned i=0;i<RootCount;++i){const auto& r=d.roots[i];if(r.index!=i||r.name!=Catalogue[i].name||r.receiver!=Catalogue[i].receiver||r.cellAlias>i||static_cast<unsigned>(r.sourceAvailability)>static_cast<unsigned>(Availability::ResourceRequired)||static_cast<unsigned>(r.availability)>static_cast<unsigned>(Availability::ResourceRequired))return false;
  if(r.node){if(Catalogue[i].resource||*r.node>=d.nodes.size()||r.receiver==Receiver::Unresolved||!visit(*r.node,0)||(r.availability!=Availability::Observed&&r.availability!=Availability::Undefined))return false;if(r.sourceAvailability!=Availability::Observed&&r.sourceAvailability!=Availability::Undefined)return false;
   if((r.availability==Availability::Undefined)!=(d.nodes[*r.node].kind==YYTK::VALUE_UNDEFINED))return false;
   if(r.cellAlias!=i){const auto& a=d.roots[r.cellAlias];if(!a.node||*a.node>=d.nodes.size()||a.availability!=r.availability||d.nodes[*a.node]!=d.nodes[*r.node])return false;
    // One physical top cell cannot hold two ARRAY backings. Equal contents
    // are insufficient: arrays use their canonical alias-node identity.
    if(d.nodes[*r.node].kind==YYTK::VALUE_ARRAY&&r.node!=a.node)return false;
   }
  }else if(r.availability==Availability::Observed||r.availability==Availability::Undefined)return false;
 }
 for(auto mark:state)if(mark!=2)return false;
 for(const auto& issue:d.issues){if(issue.root>RootCount||issue.path.size()>MaxDepth+1||static_cast<unsigned>(issue.kind)>static_cast<unsigned>(IssueKind::SourceChanged))return false;if(issue.root==RootCount&&(issue.path.size()!=1||(issue.kind==IssueKind::EffectClosure?issue.path[0]>=static_cast<unsigned>(Effect::Count):issue.kind==IssueKind::Resource?issue.path[0]>=static_cast<unsigned>(Resource::Count):true)))return false;}
 return true;
 }catch(...){return false;}}
bool Seal(Data& d)noexcept{try{if(!ValidData(d))return false;std::string bytes="NDCF1";
 auto put=[&](std::uint64_t n){for(unsigned i=0;i<8;++i)bytes.push_back(static_cast<char>(n>>(8*i)));};auto blob=[&](auto const& v){put(v.size());bytes.append(reinterpret_cast<const char*>(v.data()),v.size());};auto str=[&](const std::string& v){put(v.size());bytes+=v;};
 const auto& a=d.source.binding.actor;const auto& b=d.source.binding;const auto& p=d.source.openingProvenance;
 for(const auto* k:{&a.world,&a.player,&a.host,&a.localCreation,&b.session})blob(*k);blob(a.localCreationFingerprint);put(a.incarnation);put(a.configurationRevision);put(a.slot);put(b.creationEpoch);put(b.connectionGeneration);put(static_cast<std::uint64_t>(b.controller));put(static_cast<unsigned>(b.edition));
 blob(p.world);blob(p.session);blob(p.host);blob(p.selectionFingerprint);put(p.requestId);put(p.creationEpoch);put(static_cast<std::uint64_t>(p.controllerId));put(p.mappingRevision);put(p.fieldSchemaRevision);put(static_cast<unsigned>(p.edition));put(p.gostartEntryRva);put(p.afterCreationReturnRva);put(p.nativeSaveCallRva);put(d.currentDate.kind);put(d.currentDate.bits);
 for(const auto& r:d.roots){put(r.index);put(static_cast<unsigned>(r.receiver));str(r.name);put(static_cast<unsigned>(r.sourceAvailability));put(static_cast<unsigned>(r.availability));put(r.node?static_cast<std::uint64_t>(*r.node):UINT64_MAX);put(r.cellAlias);}
 put(d.nodes.size());for(const auto& n:d.nodes){put(n.kind);put(n.bits);str(n.stringBytes);put(n.items.size());for(auto c:n.items)put(c);}put(d.issues.size());for(const auto& issue:d.issues){put(static_cast<unsigned>(issue.kind));put(issue.root);put(issue.path.size());for(auto c:issue.path)put(c);}
 if(bytes.size()>8*1024*1024)return false;return BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(bytes.data()),static_cast<ULONG>(bytes.size()),d.fingerprint.data(),32)>=0;
 }catch(...){return false;}}
}
