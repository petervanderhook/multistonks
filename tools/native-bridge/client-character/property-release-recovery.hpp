#pragma once
#include "property-preapply-recovery.hpp"

namespace stonks::clientproperties::release_recovery {
using recovery::Key;
struct Record {Key world{},player{},request{},allocation{};std::uint64_t incarnation=0;std::string phase;};
inline std::optional<Record> Decode(std::string_view basename,std::string_view bytes){
 if(bytes.empty()||bytes.size()>1024)return {};std::array<std::string_view,7> lines{};
 for(auto& line:lines){const auto end=bytes.find('\n');if(end==bytes.npos)return {};line=bytes.substr(0,end);bytes.remove_prefix(end+1);}
 if(!bytes.empty()||lines[0]!="NPR1")return {};
 const auto world=recovery::ParseKey(lines[1]),player=recovery::ParseKey(lines[2]),request=recovery::ParseKey(lines[4]),allocation=recovery::ParseKey(lines[5]);const auto inc=recovery::Integer(lines[3]);
 if(!world||!player||!request||!allocation||!inc||!recovery::Nonzero(*world)||!recovery::Nonzero(*player)||!recovery::Nonzero(*request)||!recovery::Nonzero(*allocation))return {};
 const auto phase=lines[6];if(phase!="intent"&&phase!="checkpointed"&&phase!="released"&&phase!="cancelled")return {};
 if(basename!=recovery::Hex(*world)+"-"+recovery::Hex(*player)+"-"+std::to_string(*inc)+"-"+recovery::Hex(*request)+"-"+std::string(phase)+".npr")return {};
 return Record{*world,*player,*request,*allocation,*inc,std::string(phase)};
}
enum class Decision {Invalid,Pending,Checkpointed,Terminal};
inline Decision Classify(std::span<const Record> records){
 if(records.empty()||records.size()>3)return Decision::Invalid;const auto& first=records.front();unsigned mask=0;
 for(const auto& r:records){if(r.world!=first.world||r.player!=first.player||r.incarnation!=first.incarnation||r.request!=first.request||r.allocation!=first.allocation)return Decision::Invalid;
  const unsigned bit=r.phase=="intent"?1:r.phase=="checkpointed"?2:r.phase=="released"?4:r.phase=="cancelled"?8:0;if(!bit||(mask&bit))return Decision::Invalid;mask|=bit;}
 if(!(mask&1)||((mask&4)&&!(mask&2))||((mask&8)&&(mask&6)))return Decision::Invalid;
 return mask&12?Decision::Terminal:mask&2?Decision::Checkpointed:Decision::Pending;
}
enum class Action {Fence,Cancel,Release};
inline Action AfterRestore(Decision d,bool verified,bool savedAllocation){
 if(!verified||(d!=Decision::Pending&&d!=Decision::Checkpointed))return Action::Fence;
 if(savedAllocation)return d==Decision::Pending?Action::Cancel:Action::Fence;
 return Action::Release;
}
}
