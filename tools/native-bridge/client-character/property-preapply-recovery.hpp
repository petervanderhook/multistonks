#pragma once
#include <array>
#include <charconv>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace stonks::clientproperties::recovery {
using Key=std::array<unsigned char,16>;
struct Record {
 Key world{},player{},request{},offer{},allocation{};
 std::uint64_t incarnation=0,generation=0;
 std::string phase;
};
inline bool Nonzero(const Key& k){for(auto b:k)if(b)return true;return false;}
inline std::string Hex(const Key& k){constexpr char h[]="0123456789abcdef";std::string s;for(auto b:k){s+=h[b>>4];s+=h[b&15];}return s;}
inline std::optional<Key> ParseKey(std::string_view s){
 if(s.size()!=32)return {};Key k{};
 for(unsigned i=0;i<32;++i){const char c=s[i];unsigned n;if(c>='0'&&c<='9')n=c-'0';else if(c>='a'&&c<='f')n=c-'a'+10;else return {};k[i/2]|=static_cast<unsigned char>(n<<(i%2?0:4));}return k;
}
inline std::optional<std::uint64_t> Integer(std::string_view s){
 std::uint64_t n=0;const auto [end,error]=std::from_chars(s.data(),s.data()+s.size(),n);
 if(error!=std::errc{}||end!=s.data()+s.size()||!n||n>9007199254740991ULL||std::to_string(n)!=s)return {};return n;
}
inline std::optional<Record> Decode(std::string_view basename,std::string_view bytes){
 if(bytes.empty()||bytes.size()>1024)return {};std::array<std::string_view,9> lines{};
 for(auto& line:lines){const auto end=bytes.find('\n');if(end==std::string_view::npos)return {};line=bytes.substr(0,end);bytes.remove_prefix(end+1);}if(!bytes.empty()||lines[0]!="NPP1")return {};
 const auto world=ParseKey(lines[1]),player=ParseKey(lines[2]),request=ParseKey(lines[4]),offer=ParseKey(lines[5]),allocation=ParseKey(lines[8]);const auto inc=Integer(lines[3]),gen=Integer(lines[6]);
 if(!world||!player||!request||!offer||!allocation||!inc||!gen||!Nonzero(*world)||!Nonzero(*player)||!Nonzero(*request)||!Nonzero(*offer))return {};
 const auto phase=lines[7];if(phase!="requested"&&phase!="reserved"&&phase!="attempted"&&phase!="applied"&&phase!="checkpointed"&&phase!="confirmed"&&phase!="cancelled"&&phase!="rolledback")return {};
 if((phase=="requested"&&Nonzero(*allocation))||(phase!="requested"&&phase!="cancelled"&&!Nonzero(*allocation)))return {};
 if(basename!=Hex(*world)+"-"+Hex(*player)+"-"+std::to_string(*inc)+"-"+Hex(*request)+"-"+std::string(phase)+".npp")return {};
 return Record{*world,*player,*request,*offer,*allocation,*inc,*gen,std::string(phase)};
}
enum class Decision{Invalid,Terminal,CancelBeforeApply,Ambiguous};
inline Decision Classify(std::span<const Record> records){
 if(records.empty()||records.size()>8)return Decision::Invalid;
 unsigned mask=0;Key allocation{};const auto& first=records.front();
 for(const auto& r:records){
  if(r.world!=first.world||r.player!=first.player||r.incarnation!=first.incarnation||r.request!=first.request||r.offer!=first.offer||r.generation!=first.generation)return Decision::Invalid;
  unsigned bit=0;if(r.phase=="requested")bit=1;else if(r.phase=="reserved")bit=2;else if(r.phase=="attempted")bit=4;else if(r.phase=="applied")bit=8;else if(r.phase=="confirmed")bit=16;else if(r.phase=="cancelled")bit=32;else if(r.phase=="checkpointed")bit=64;else if(r.phase=="rolledback")bit=128;else return Decision::Invalid;
  if(mask&bit)return Decision::Invalid;mask|=bit;
  if(Nonzero(r.allocation)){if(Nonzero(allocation)&&allocation!=r.allocation)return Decision::Invalid;allocation=r.allocation;}
 }
 if(!(mask&1)||((mask&4)&&!(mask&2))||((mask&8)&&!(mask&4))||((mask&16)&&!(mask&8))||((mask&16)&&(mask&32))||((mask&32)&&(mask&12))||((mask&64)&&!(mask&8))||((mask&128)&&(!(mask&4)||(mask&112))))return Decision::Invalid;
 if(mask&176)return Decision::Terminal;
 // An attempted original has an uncertain native result. Never replay,
 // refund, release its allocation or label that result recovered here.
 if(mask&12)return Decision::Ambiguous;
 return Decision::CancelBeforeApply;
}
enum class RestoredAction{Fence,Cancel,Rollback,Confirm};
enum class PurchasePhase{Reserve,Apply,Checkpoint,Confirm,Cancel};
// A live character cannot roll back a native write. Only confirm a saved
// allocation or abandon an offer that never reached the native buy script.
inline RestoredAction InterruptedPurchase(PurchasePhase phase,bool allocated,bool owned,bool ticket,bool durable){
 if(phase==PurchasePhase::Checkpoint||phase==PurchasePhase::Confirm)
  return allocated&&owned&&ticket&&durable?RestoredAction::Confirm:RestoredAction::Fence;
 if(owned||ticket||durable)return RestoredAction::Fence;
 if(phase==PurchasePhase::Reserve&&!allocated)return RestoredAction::Cancel;
 if(allocated&&(phase==PurchasePhase::Apply||phase==PurchasePhase::Cancel))return RestoredAction::Cancel;
 return RestoredAction::Fence;
}
inline RestoredAction AfterRestore(Decision decision,bool verifiedCheckpoint,bool savedAllocation,bool applied,bool checkpointed){
 if(decision==Decision::CancelBeforeApply)return savedAllocation?RestoredAction::Fence:RestoredAction::Cancel;
 if(decision!=Decision::Ambiguous||!verifiedCheckpoint)return RestoredAction::Fence;
 if(savedAllocation)return applied?RestoredAction::Confirm:RestoredAction::Fence;
 return checkpointed?RestoredAction::Fence:RestoredAction::Rollback;
}
}
