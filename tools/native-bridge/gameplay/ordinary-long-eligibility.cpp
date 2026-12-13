#include "ordinary-long-eligibility.hpp"
#include <algorithm>
#include <cmath>
#include <type_traits>

namespace stonks::gameplay {
namespace {
bool Limit(double n) noexcept {return std::isfinite(n)&&std::abs(n)<=static_cast<double>(CustodyMax);}
template<class T> bool Nonzero(const T& v){return std::any_of(v.begin(),v.end(),[](auto x){return x!=0;});}
const hostopening::Value* Field(const hostopening::Value::Object& o,const char* key){
    const hostopening::Value* out=nullptr;
    for(const auto& [name,value]:o)if(name==key){if(out)return nullptr;out=&value;}
    return out;
}
std::optional<double> Number(const hostopening::Value& value){
    return std::visit([](const auto& n)->std::optional<double>{using T=std::decay_t<decltype(n)>;
        if constexpr(std::is_same_v<T,double>||std::is_same_v<T,std::int32_t>||std::is_same_v<T,std::int64_t>){
            if constexpr(std::is_same_v<T,std::int64_t>)if(n>static_cast<std::int64_t>(CustodyMax)||n< -static_cast<std::int64_t>(CustodyMax))return {};
            const auto result=static_cast<double>(n);if(Limit(result))return result;
        }return {};
    },value.data);
}
}
std::optional<std::uint64_t> NativeCustodyLimit(std::uint64_t issued,double base,double perk,unsigned level) noexcept {
    if(!issued||issued>CustodyMax||!Limit(base)||!Limit(perk))return {};
    const double raised=level>=4&&perk>0?std::max(base,perk):base;
    const double cap=std::max(0.0,std::min(static_cast<double>(issued),raised));
    return static_cast<std::uint64_t>(std::floor(cap));
}
CustodyCode OrdinaryLongBuy(std::uint64_t issued,double base,std::uint64_t held,std::uint64_t quantity) noexcept {
    const auto cap=NativeCustodyLimit(issued,base,0,0);
    if(!cap||held>CustodyMax||!quantity||quantity>CustodyMax||held>issued)return CustodyCode::InvalidInput;
    // Subtraction avoids overflow at the runner's exact integer boundary.
    return held<=*cap&&quantity<=*cap-held?CustodyCode::Allowed:CustodyCode::CustodyExceeded;
}
CustodyCode OrdinaryLongSell(std::uint64_t held,std::uint64_t quantity) noexcept {
    if(held>CustodyMax||!quantity||quantity>CustodyMax)return CustodyCode::InvalidInput;
    return quantity<=held?CustodyCode::Allowed:CustodyCode::InsufficientShares;
}
std::optional<OrdinaryCustodySeed> ReadOrdinaryCustodySeed(const hostopening::Record& r) noexcept {
    try {
        const auto& p=r.opening.provenance;
        if(r.phase!=hostopening::Phase::PreparedRawCapture||!Nonzero(r.receiptId)||!Nonzero(r.fingerprint)
            ||!Nonzero(p.world)||!Nonzero(p.session)||!Nonzero(p.host)||!p.requestId||p.requestId>CustodyMax
            ||!p.creationEpoch||p.creationEpoch>CustodyMax||p.mappingRevision!=2)return {};
        const auto* field=Field(r.opening.fields,"globals");if(!field)return {};
        const auto* globals=std::get_if<hostopening::Value::Object>(&field->data);if(!globals)return {};
        const auto* b=Field(*globals,"company_limit_kil");const auto* k=Field(*globals,"company_limit_kil_perk");
        if(!b||!k)return {};
        const auto* base=std::get_if<hostopening::Value::Array>(&b->data);const auto* perk=std::get_if<hostopening::Value::Array>(&k->data);
        if(!base||!perk||base->size()!=30||perk->size()!=30)return {};
        OrdinaryCustodySeed seed{r.receiptId,p.world,p.session,p.host,r.fingerprint,p.creationEpoch,p.requestId,{}};
        for(std::size_t i=0;i<30;++i){const auto limit=Number((*base)[i]),bonus=Number((*perk)[i]);if(!limit||!bonus||*bonus!=0)return {};seed.openingBaseLimits[i]=*limit;}
        return seed;
    }catch(...){return {};}
}
const char* CustodyName(CustodyCode code) noexcept {
    switch(code){case CustodyCode::Allowed:return "allowed";case CustodyCode::InvalidInput:return "invalid_input";
        case CustodyCode::CustodyExceeded:return "custody_exceeded";case CustodyCode::InsufficientShares:return "insufficient_shares";}
    return "invalid_input";
}
}
