#pragma once
#include <array>
#include <cstdint>
#include <climits>
#include <string_view>
#include <span>
namespace stonks::actorcontext::resources::detail {
inline constexpr unsigned FinanceMaxRows=256,FinanceMaxNodes=4096,FinanceMaxSlots=16384,
 FinanceMaxFields=128,FinanceMaxDepth=8,FinanceMaxCalls=32768;
inline constexpr std::size_t FinanceMaxBytes=1024*1024;
inline bool CloneEligible(std::int32_t status,unsigned kind)noexcept{return status>0&&kind!=0x00ffffff;}
inline bool FinancialOrdinaryPath(unsigned subtype,std::uintptr_t vtable,std::uintptr_t marker,
 std::uintptr_t prototype,std::uintptr_t expectedVtable,std::uintptr_t expectedMarker,std::uintptr_t expectedPrototype)noexcept{
 return subtype==0&&expectedVtable&&expectedMarker&&expectedPrototype&&vtable==expectedVtable&&marker==expectedMarker&&prototype==expectedPrototype;
}
inline constexpr std::array<std::string_view,11> LoanNames{"p0","p","r","n","left","inst","ppaid","acc","iss","bills","od"};
inline constexpr std::array<std::string_view,7> BondNames{"n","c","r","cost","d","pt","m"};
inline unsigned FinancialMember(unsigned root,std::string_view name)noexcept{
 if(root==0){for(unsigned i=0;i<LoanNames.size();++i)if(name==LoanNames[i])return i;}
 if(root==1){for(unsigned i=0;i<BondNames.size();++i)if(name==BondNames[i])return i;}
 return UINT_MAX;
}
inline bool CompleteVisible(unsigned eligible,std::span<const int> ownKeys,std::span<const int> visibleKeys)noexcept{
 if(eligible!=ownKeys.size()||eligible!=visibleKeys.size())return false;
 for(unsigned i=0;i<ownKeys.size();++i){for(unsigned j=0;j<i;++j)if(ownKeys[i]==ownKeys[j]||visibleKeys[i]==visibleKeys[j])return false;
  unsigned hits=0;for(auto k:visibleKeys)if(k==ownKeys[i])++hits;if(hits!=1)return false;}
 return true;
}
inline bool CompleteVisibleCount(std::span<const int> ownKeys,unsigned visibleCount,bool uniqueNames)noexcept{
 if(!uniqueNames||ownKeys.size()!=visibleCount)return false;
 for(unsigned i=0;i<ownKeys.size();++i)for(unsigned j=0;j<i;++j)if(ownKeys[i]==ownKeys[j])return false;
 return true;
}
struct FinanceBudget {
 unsigned nodes=0,slots=0,rows=0,calls=0;std::size_t bytes=0;
 bool Node(unsigned depth)noexcept{if(depth>FinanceMaxDepth||nodes==FinanceMaxNodes)return false;++nodes;return true;}
 bool Slots(unsigned n)noexcept{if(n>FinanceMaxSlots-slots)return false;slots+=n;return true;}
 bool Rows(unsigned n)noexcept{if(n>FinanceMaxRows-rows)return false;rows+=n;return true;}
 bool Bytes(std::size_t n)noexcept{if(n>FinanceMaxBytes-bytes)return false;bytes+=n;return true;}
 bool Call()noexcept{if(calls==FinanceMaxCalls)return false;++calls;return true;}
};
}
