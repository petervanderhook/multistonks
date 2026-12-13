#pragma once
#include "../ledger/shared-stock-custody.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>

namespace stonks::companyclosure {
// Public native inputs only. No payout, player balance, script name or pointer.
// Bankruptcy option1 preserves the original owner's recovery/rounding rules.
struct Bankruptcy {
 unsigned slot=0;std::uint64_t generation=0,issued=0,field=0;
 double date=0,capitalization=0,stockValue=0,profit=0,hype=0;
 std::string name;
 // Alarm 7 can write a zero-value delisting directly, leaving the native
 // issued count in a dead slot. It never uses the equity recovery routine.
 bool delisted=false;
 bool operator==(const Bankruptcy&)const=default;
};
inline bool Valid(const Bankruptcy& f)noexcept{
 const auto number=[](double n){return std::isfinite(n)&&std::abs(n)<=static_cast<double>(custody::Max);};
 return f.slot<custody::MaxIssuers&&f.generation&&f.generation<=custody::Max&&f.issued&&f.issued<=custody::Max
  &&f.field<=255&&number(f.date)&&f.date>0&&number(f.capitalization)&&(f.delisted?(f.capitalization==0&&f.stockValue==0&&f.field==0&&f.profit==0&&f.hype==0):f.capitalization>0)
  &&number(f.stockValue)&&f.stockValue>=0&&number(f.profit)&&number(f.hype)
  &&!f.name.empty()&&f.name.size()<=384&&f.name.find('\0')==f.name.npos;
}
inline std::string Encode(const Bankruptcy& f){if(!Valid(f))return {};std::string bytes=f.delisted?"NCD1":"NCB1";
 const auto n=[&](std::uint64_t v){for(unsigned i=0;i<8;++i)bytes+=static_cast<char>(v>>(i*8));};
 n(f.slot);n(f.generation);n(f.issued);n(f.field);
 for(const auto v:{f.date,f.capitalization,f.stockValue,f.profit,f.hype})n(std::bit_cast<std::uint64_t>(v));
 n(f.name.size());bytes+=f.name;constexpr char h[]="0123456789abcdef";std::string out;out.reserve(bytes.size()*2);
 for(const auto c:bytes){out+=h[static_cast<unsigned char>(c)>>4];out+=h[static_cast<unsigned char>(c)&15];}return out;
}
inline std::optional<Bankruptcy> Decode(std::string_view hex)noexcept{try{
 if(hex.size()<168||hex.size()>936||hex.size()%2)return {};std::string bytes;bytes.reserve(hex.size()/2);
 const auto digit=[](char c)->unsigned{if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;throw 1;};
 for(std::size_t i=0;i<hex.size();i+=2)bytes+=static_cast<char>(digit(hex[i])*16+digit(hex[i+1]));
 if(!bytes.starts_with("NCB1")&&!bytes.starts_with("NCD1"))return {};std::size_t at=4;
 const auto n=[&](){if(at+8>bytes.size())throw 1;std::uint64_t v=0;for(unsigned i=0;i<8;++i)v|=std::uint64_t(static_cast<unsigned char>(bytes[at++]))<<(i*8);return v;};
 Bankruptcy f;f.delisted=bytes.starts_with("NCD1");const auto slot=n();if(slot>=custody::MaxIssuers)return {};f.slot=static_cast<unsigned>(slot);f.generation=n();f.issued=n();f.field=n();
 f.date=std::bit_cast<double>(n());f.capitalization=std::bit_cast<double>(n());f.stockValue=std::bit_cast<double>(n());f.profit=std::bit_cast<double>(n());f.hype=std::bit_cast<double>(n());
 const auto size=n();if(size>384||size!=bytes.size()-at)return {};f.name=bytes.substr(at);if(!Valid(f)||Encode(f)!=hex)return {};return f;
 }catch(...){return {};}}
inline std::optional<Bankruptcy> FromSource(const custody::ClosureSource& s)noexcept{try{
 const bool delisted=s.observation.starts_with("{\"schema\":1,\"delistingFact\":\"");
 const std::string_view marker=delisted?",\"delistingFact\":\"":",\"bankruptcyFact\":\"";const auto at=s.observation.rfind(marker);
 if(at==std::string::npos||!s.observation.ends_with("\"}"))return {};
 const auto start=at+marker.size();auto f=Decode(std::string_view(s.observation).substr(start,s.observation.size()-start-2));
 if(!f||f->delisted!=delisted||f->generation!=s.generation)return {};return f;
 }catch(...){return {};}}
}
