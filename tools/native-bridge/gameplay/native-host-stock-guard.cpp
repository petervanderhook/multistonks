#include "native-host-stock-guard.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace stonks::gameplay {
namespace {
using namespace YYTK;
bool Memory(const void* pointer,std::size_t bytes,bool executable=false){
    if(!pointer||!bytes)return false;auto at=reinterpret_cast<std::uintptr_t>(pointer);
    if(at>std::numeric_limits<std::uintptr_t>::max()-bytes)return false;
    const auto end=at+bytes;
    while(at<end){MEMORY_BASIC_INFORMATION page{};
        if(!VirtualQuery(reinterpret_cast<void*>(at),&page,sizeof(page))||page.State!=MEM_COMMIT||
            (page.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
        const auto access=page.Protect&255;
        if(executable&&access!=PAGE_EXECUTE&&access!=PAGE_EXECUTE_READ&&access!=PAGE_EXECUTE_READWRITE&&access!=PAGE_EXECUTE_WRITECOPY)return false;
        if(!executable&&access!=PAGE_READONLY&&access!=PAGE_READWRITE&&access!=PAGE_WRITECOPY&&access!=PAGE_EXECUTE_READ&&access!=PAGE_EXECUTE_READWRITE&&access!=PAGE_EXECUTE_WRITECOPY)return false;
        const auto base=reinterpret_cast<std::uintptr_t>(page.BaseAddress);
        if(base>at||page.RegionSize>std::numeric_limits<std::uintptr_t>::max()-base||base+page.RegionSize<=at)return false;
        at=std::min(end,base+page.RegionSize);
    }return true;
}
constexpr std::array<unsigned char,32> EntryBytes{
    0x48,0x89,0x54,0x24,0x10,0x48,0x89,0x4c,0x24,0x08,0x55,0x53,0x56,0x57,0x41,0x54,
    0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0xac,0x24,0xe8,0xec,0xff,0xff,0xb8,0x18};
std::int64_t Integer(const RValue& value){
    switch(value.m_Kind){
    case VALUE_INT32:return value.m_i32;
    case VALUE_INT64:if(value.m_i64>=-MaxHostStockQuantity&&value.m_i64<=MaxHostStockQuantity)return value.m_i64;break;
    case VALUE_REAL:if(std::isfinite(value.m_Real)&&value.m_Real>=-static_cast<double>(MaxHostStockQuantity)&&
        value.m_Real<=static_cast<double>(MaxHostStockQuantity)&&std::floor(value.m_Real)==value.m_Real)return static_cast<std::int64_t>(value.m_Real);break;
    default:break;
    }throw 1;
}
// Only the two known native object-identity reads may be runner references.
// Never reuse this conversion for vkladka or any quantity/balance/array row.
std::int64_t ObjectIdentity(const RValue& value){
    const auto id=value.m_Kind==VALUE_REF?value.ToInt64():Integer(value);
    if(id<0||id>std::numeric_limits<std::int32_t>::max())throw 1;
    return id;
}
bool Predicate(const RValue& value){
    if(value.m_Kind==VALUE_BOOL){const auto n=value.ToDouble();if(n==0||n==1)return n==1;throw 1;}
    const auto n=Integer(value);if(n!=0&&n!=1)throw 1;return n==1;
}
RValue Member(YYTKInterface& engine,const RValue& self,const char* field){
    if(!Predicate(engine.CallBuiltin("variable_instance_exists",{self,RValue(field)})))throw 1;
    return engine.CallBuiltin("variable_instance_get",{self,RValue(field)});
}
template<std::size_t N>
std::array<std::int64_t,N> Rows(YYTKInterface& engine,RValue& array){
    std::size_t size=0;if(array.m_Kind!=VALUE_ARRAY||!array.m_Pointer||
        !Aurie::AurieSuccess(engine.GetArraySize(array,size))||size!=N)throw 1;
    std::array<std::int64_t,N> rows{};
    for(std::size_t i=0;i<rows.size();++i){RValue* value=nullptr;
        if(!Aurie::AurieSuccess(engine.GetArrayEntry(array,i,value))||!Memory(value,sizeof(*value)))throw 1;
        rows[i]=Integer(*value);
    }return rows;
}
bool Boundary(CCode* code,bool steam){
    if(!Memory(code,sizeof(*code))||!Memory(code->m_Functions,sizeof(*code->m_Functions)))return false;
    const auto base=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    const auto entry=reinterpret_cast<std::uintptr_t>(code->m_Functions->m_CodeFunction);
    if(!base||entry!=base+(steam?SteamHostStockEntry:GogHostStockEntry)||!Memory(reinterpret_cast<void*>(entry),EntryBytes.size(),true)||
        std::memcmp(reinterpret_cast<void*>(entry),EntryBytes.data(),EntryBytes.size()))return false;
    const auto* name=code->GetName(); // attached SDK fixed read helper, no GML script
    return Memory(name,sizeof(HostStockEventName))&&!std::memcmp(name,HostStockEventName,sizeof(HostStockEventName));
}
}
bool NativeStockDeltaFits(std::uint64_t issued,std::uint64_t host,std::uint64_t other,std::int64_t delta)noexcept{
    const auto max=static_cast<std::uint64_t>(MaxHostStockQuantity);
    if(issued>max||host>issued||other>issued-host||delta< -MaxHostStockQuantity||delta>MaxHostStockQuantity)return false;
    if(delta<0)return static_cast<std::uint64_t>(-delta)<=host;
    return static_cast<std::uint64_t>(delta)<=issued-host-other;
}
bool NativeShortDeltaFits(std::uint64_t issued,std::uint64_t held,double borrowed,std::int64_t delta)noexcept{
    if(!issued||issued>MaxHostStockQuantity||held>issued||!std::isfinite(borrowed)
        ||borrowed<0||borrowed>MaxHostStockQuantity||std::floor(borrowed)!=borrowed
        ||!delta||delta< -MaxHostStockQuantity||delta>MaxHostStockQuantity)return false;
    const auto open=static_cast<std::uint64_t>(borrowed);
    if(delta<0)return static_cast<std::uint64_t>(-delta)<=std::min(open,held);
    return open<=issued&&static_cast<std::uint64_t>(delta)<=issued-open;
}
bool CommodityBasketFits(const CommodityPrices& host,const CommodityPrices& displayed,
    const CommodityQuantities& owned,const CommodityQuantities& changes)noexcept{
    double gross=0;
    for(std::size_t i=0;i<CommoditySlots;++i){
        if(!std::isfinite(host[i])||host[i]<=0||host[i]>MaxHostStockQuantity||host[i]!=displayed[i]
            ||owned[i]<0||owned[i]>MaxHostStockQuantity
            ||changes[i]< -owned[i]||changes[i]>MaxHostStockQuantity-owned[i])return false;
        gross+=std::abs(static_cast<double>(changes[i]))*host[i];
    }
    return gross>0&&gross<=MaxHostStockQuantity;
}
template<std::size_t N>
static HostStockDecision CheckRows(std::span<const std::int64_t> rows,const NativeStockPredicate& predicate)noexcept{
    if(rows.size()!=N||std::any_of(rows.begin(),rows.end(),[](auto n){return n< -MaxHostStockQuantity||n>MaxHostStockQuantity;}))return {HostStockCode::InvalidBasket};
    if(!predicate)return {HostStockCode::PredicateUnavailable};
    try{for(unsigned slot=0;slot<N;++slot)if(rows[slot]&&!predicate(slot,rows[slot]))return {HostStockCode::SupplyRejected};}
    catch(...){return {HostStockCode::PredicateFailure};}
    return {HostStockCode::Approved};
}
HostStockDecision CheckNativeStockBasket(std::int64_t tab,std::span<const std::int64_t> rows,const NativeStockPredicate& predicate)noexcept{
    if(tab!=0)return {HostStockCode::UnsupportedTab};
    return CheckRows<HostStockSlots>(rows,predicate);
}
template<std::int64_t requiredTab>
static HostStockDecision InspectBasket(YYTKInterface& engine,bool steam,std::uint32_t thread,CInstance* self,CCode* code,
    bool alreadyHandled,const NativeStockPredicate& predicate)noexcept{
    constexpr auto slots=requiredTab==CommodityTab?CommoditySlots:HostStockSlots;
    constexpr auto field=requiredTab==CommodityTab?"comm_ac_buy":"comp_ac_buy";
    if(!thread||GetCurrentThreadId()!=thread)return {HostStockCode::WrongThread};
    if(alreadyHandled)return {HostStockCode::AlreadyHandled};
    try{
        if(!Boundary(code,steam))return {HostStockCode::WrongBoundary};
        if(!Memory(self,sizeof(*self)))return {HostStockCode::InvalidInstance};
        RValue instance(self);
        const auto object=ObjectIdentity(Member(engine,instance,"object_index"));
        const auto expected=ObjectIdentity(engine.CallBuiltin("asset_get_index",{RValue("o_birza")}));
        if(object!=expected)return {HostStockCode::InvalidInstance};
        const auto tab=Integer(Member(engine,instance,"vkladka"));if(tab!=requiredTab)return {HostStockCode::UnsupportedTab};
        if constexpr(requiredTab==CommodityTab){
            auto stocks=Member(engine,instance,"comp_ac_buy");
            const auto pending=Rows<HostStockSlots>(engine,stocks);
            if(std::any_of(pending.begin(),pending.end(),[](auto n){return n!=0;}))return {HostStockCode::InvalidBasket};
        }
        auto array=Member(engine,instance,field);
        std::array<std::int64_t,slots> rows;
        try{rows=Rows<slots>(engine,array);}catch(...){return {HostStockCode::InvalidBasket};}
        const void* identity=array.m_Pointer;
        if(tab==1&&std::count_if(rows.begin(),rows.end(),[](auto n){return n!=0;})!=1)return {HostStockCode::InvalidBasket};
        const auto decision=CheckRows<slots>(rows,predicate);if(!decision.AllowOriginal())return decision;
        // Predicate may only observe. Detect any replacement/change before the
        // original is authorized; no cached UI amount or truncated prefix.
        if(Integer(Member(engine,instance,"vkladka"))!=tab)return {HostStockCode::BasketChanged};
        auto after=Member(engine,instance,field);
        if(after.m_Kind!=VALUE_ARRAY||after.m_Pointer!=identity||Rows<slots>(engine,after)!=rows)return {HostStockCode::BasketChanged};
        return decision;
    }catch(...){return {HostStockCode::ReadFailure};}
}
HostStockDecision BeforeNativeHostStock(YYTKInterface& engine,bool steam,std::uint32_t thread,CInstance* self,CCode* code,
    bool scope,bool alreadyHandled,const NativeStockPredicate& predicate)noexcept{
    if(!scope)return {HostStockCode::PassThrough};
    return InspectBasket<0>(engine,steam,thread,self,code,alreadyHandled,predicate);
}
HostStockDecision BeforeNativeClientShort(YYTKInterface& engine,bool steam,std::uint32_t thread,CInstance* self,CCode* code,
    const NativeStockPredicate& predicate)noexcept{
    return InspectBasket<1>(engine,steam,thread,self,code,false,predicate);
}
HostStockDecision BeforeNativeCommodities(YYTKInterface& engine,bool steam,std::uint32_t thread,CInstance* self,CCode* code,
    const NativeStockPredicate& predicate)noexcept{
    return InspectBasket<CommodityTab>(engine,steam,thread,self,code,false,predicate);
}
HostStockPost AfterNativeHostStock(const HostStockDecision& before,bool returned)noexcept{
    if(!before.RequiresNativeSync())return HostStockPost::Unchanged;
    return returned?HostStockPost::NativeSyncRequired:HostStockPost::RevokeGuestTrading;
}
const char* HostStockCodeName(HostStockCode code)noexcept{switch(code){
#define C(x) case HostStockCode::x:return #x;
C(PassThrough) C(Approved) C(WrongThread) C(AlreadyHandled) C(WrongBoundary) C(InvalidInstance) C(UnsupportedTab)
C(InvalidBasket) C(SupplyRejected) C(PredicateUnavailable) C(PredicateFailure) C(BasketChanged) C(ReadFailure)
#undef C
}return "Unknown";}
}
