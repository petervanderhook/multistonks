#include "native-market.hpp"
#include "../day-transition/native-day-distance.hpp"
#include "ordinary-long-eligibility.hpp"
#include "../actor-context/native-calendar-observer.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace stonks::gameplay {
namespace {
using namespace YYTK;
constexpr std::size_t Slots=30,MaxBacking=4096;
void Require(bool value){if(!value)throw 1;}
double Number(const RValue& v){Require(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);
    const double n=v.ToDouble();Require(std::isfinite(n));return n;}
bool ClosedFlag(const RValue& v){const auto n=v.m_Kind==VALUE_BOOL?v.ToDouble():Number(v);Require(std::isfinite(n)&&(n==0||n==1));return n==1;}
std::uint64_t Integer(const RValue& v){const double n=Number(v);Require(n>=0&&n<=static_cast<double>(trade::Max)&&std::floor(n)==n);return static_cast<std::uint64_t>(n);}
RValue Global(YYTKInterface& e,const char* name){Require(e.CallBuiltin("variable_global_exists",{RValue(name)}).ToBoolean());return e.CallBuiltin("variable_global_get",{RValue(name)});}
RValue Member(YYTKInterface& e,const RValue& self,const char* name){Require(e.CallBuiltin("variable_instance_exists",{self,RValue(name)}).ToBoolean());return e.CallBuiltin("variable_instance_get",{self,RValue(name)});}
std::size_t Size(YYTKInterface& e,RValue& a){std::size_t n=0;Require(a.m_Kind==VALUE_ARRAY&&Aurie::AurieSuccess(e.GetArraySize(a,n))&&n<=MaxBacking);return n;}
RValue Entry(YYTKInterface& e,RValue& a,std::size_t n){RValue* v=nullptr;Require(Aurie::AurieSuccess(e.GetArrayEntry(a,n,v))&&v);return *v;}
std::string Text(YYTKInterface& e,const RValue& value){Require(value.m_Kind==VALUE_STRING);const auto n=Integer(e.CallBuiltin("string_byte_length",{value}));Require(n<=384);
    auto s=value.ToString();Require(s.size()==n&&s.find('\0')==s.npos);return s;}
std::string Hex(const trade::Key& key){constexpr char h[]="0123456789abcdef";std::string out;for(auto b:key){out+=h[b>>4];out+=h[b&15];}return out;}
bool Key(const trade::Key& key){return std::any_of(key.begin(),key.end(),[](auto b){return b!=0;});}
template<class Stage>double IndicatorNumber(YYTKInterface& e,unsigned index,Stage stage){
    constexpr std::array<const char*,3> names{{"rynochek","trend","cpi_rate"}};
    // Each label is fixed metadata, never a native value/name from DATA. Keep
    // the indicator's read/type failure distinguishable from financial fields.
    constexpr const char* labels[3][9]{{
        "market_indicator_market_exists","market_indicator_market_read","market_indicator_market_nonfinite",
        "market_indicator_market_bool_rejected","market_indicator_market_string_rejected","market_indicator_market_undefined_rejected",
        "market_indicator_market_ref_rejected","market_indicator_market_kind_rejected","market_indicator_market_number"},
        {"market_indicator_trend_exists","market_indicator_trend_read","market_indicator_trend_nonfinite",
        "market_indicator_trend_bool_rejected","market_indicator_trend_string_rejected","market_indicator_trend_undefined_rejected",
        "market_indicator_trend_ref_rejected","market_indicator_trend_kind_rejected","market_indicator_trend_number"},
        {"market_indicator_cpi_rate_exists","market_indicator_cpi_rate_read","market_indicator_cpi_rate_nonfinite",
        "market_indicator_cpi_rate_bool_rejected","market_indicator_cpi_rate_string_rejected","market_indicator_cpi_rate_undefined_rejected",
        "market_indicator_cpi_rate_ref_rejected","market_indicator_cpi_rate_kind_rejected","market_indicator_cpi_rate_number"}};
    Require(index<names.size());stage(labels[index][0]);
    Require(e.CallBuiltin("variable_global_exists",{RValue(names[index])}).ToBoolean());
    stage(labels[index][1]);const auto value=e.CallBuiltin("variable_global_get",{RValue(names[index])});
    unsigned kind=7;switch(value.m_Kind){
    case VALUE_REAL:case VALUE_INT32:case VALUE_INT64:kind=8;break;
    case VALUE_BOOL:kind=3;break;case VALUE_STRING:kind=4;break;case VALUE_UNDEFINED:kind=5;break;case VALUE_REF:kind=6;break;
    default:break;}
    stage(labels[index][kind]);Require(kind==8);
    const auto n=value.ToDouble();if(!std::isfinite(n)){stage(labels[index][2]);throw 1;}return n;
}
}
std::optional<NativeMarketFrame> ReadNativeMarket(YYTK::YYTKInterface& e,DWORD thread,const char** fixedFailureStage,actorcontext::calendar::NativeCalendarObserver* calendar) noexcept {
    const auto stage=[&](const char* label)noexcept{if(fixedFailureStage)*fixedFailureStage=label;};
    try{
    stage("market_thread");
    Require(thread&&thread==GetCurrentThreadId());
    stage("market_world_ready");
    Require(Number(Global(e,"stonks_mp_native_world_ready"))==1);
    stage("market_controller_type");
    const auto type=e.CallBuiltin("asset_get_index",{RValue("o_control")});
    stage("market_controller_count");
    Require(Number(e.CallBuiltin("instance_number",{type}))==1);
    stage("market_controller_instance");
    const auto control=e.CallBuiltin("instance_find",{type,RValue(0)});
    stage("market_controller_onlyload");
    Require(e.CallBuiltin("instance_exists",{control}).ToBoolean()&&Number(Member(e,control,"onlyload"))<0);
    stage("market_controller_identity");
    NativeMarketFrame frame;auto id=Member(e,control,"id");
    frame.controller=id.m_Kind==VALUE_REF?id.ToInt64():static_cast<std::int64_t>(Integer(id));Require(frame.controller>=0);
    stage("market_controller_closed");
    frame.hostPersonalClosed=ClosedFlag(Member(e,control,"holyday"));
    if(calendar){
        stage("market_canonical_calendar_pending");
        const auto observed=calendar->Read(frame.controller);Require(observed.has_value());
        // The observation binds settlement to this controller and day.
    }else{
        // Legacy diagnostic callers have no independent calendar projection.
        // Production multiplayer passes the observer; no fallback on failure.
        frame.marketClosed=frame.hostPersonalClosed;
    }
    stage("market_date");
    const auto date=Member(e,control,"mydatetime");Number(date);
    frame.date={static_cast<int>(Integer(e.CallBuiltin("date_get_year",{date}))),static_cast<int>(Integer(e.CallBuiltin("date_get_month",{date}))),static_cast<int>(Integer(e.CallBuiltin("date_get_day",{date})))};
    frame.weekday=static_cast<unsigned>(Integer(e.CallBuiltin("date_get_weekday",{date})));frame.hour=static_cast<unsigned>(Integer(e.CallBuiltin("date_get_hour",{date})));Require(frame.weekday<=7&&frame.hour<=23);
    Require(onboarding::ValidDate(frame.date));
    if(calendar)frame.marketClosed=clientworld::detail::MarketWeekendClosed(frame.date.year,frame.date.month,frame.date.day);
    // Native creation/newspaper/inflation routines use cpi_rate. The old Meow
    // global.inflation projection could omit an undefined property in JSON;
    // successful legacy publication did not establish a native scalar alias.
    frame.market=IndicatorNumber(e,0,stage);frame.trend=IndicatorNumber(e,1,stage);frame.inflation=IndicatorNumber(e,2,stage);
    stage("market_native_arrays");
    auto generations=Global(e,"stonks_mp_native_company_generations"),issued=Global(e,"company_number_a");
    auto capitalization=Global(e,"company_stockprice"),reported=Global(e,"company_price"),liquid=Global(e,"company_liq");
    auto names=Global(e,"company_name"),held=Global(e,"company_ac"),custody=Global(e,"company_limit_kil");
    stage("market_array_backings");
    for(auto* a:{&generations,&issued,&capitalization,&reported,&liquid,&names,&held,&custody})Require(Size(e,*a)>=Slots);
    stage("market_company_count");
    const auto count=Integer(Global(e,"numberofcompany"));Require(count>=1&&count<=Slots);
    for(unsigned slot=0;slot<count;++slot){NativeIssuer item;item.slot=slot;
        stage("market_issuer_generation_supply");
        item.generation=Integer(Entry(e,generations,slot));item.issued=Integer(Entry(e,issued,slot));
        stage("market_issuer_host_held");
        item.hostHeld=Integer(Entry(e,held,slot));Require(item.hostHeld<=item.issued);
        stage("market_issuer_prices");
        item.capitalization=Number(Entry(e,capitalization,slot));item.reportedPrice=Number(Entry(e,reported,slot));
        stage("market_issuer_name_status");
        item.name=Text(e,Entry(e,names,slot));item.active=Number(Entry(e,liquid,slot))!=1&&!item.name.empty();
        stage("market_issuer_custody");
        item.custodyBase=Number(Entry(e,custody,slot));Require(std::abs(item.custodyBase)<=static_cast<double>(trade::Max));
        stage("market_issuer_price_bounds");
        Require(item.capitalization>=0&&item.capitalization<=static_cast<double>(trade::Max)&&item.reportedPrice>=0);
        stage("market_issuer_active_requirements");
        if(item.active)Require(item.issued&&item.capitalization>0&&item.generation&&NativeCustodyLimit(item.issued,item.custodyBase,0,0).has_value());
        stage("market_issuer_copy");
        frame.issuers.push_back(std::move(item));
    }
    stage("market_active_set");
    Require(std::any_of(frame.issuers.begin(),frame.issuers.end(),[](const auto& i){return i.active;}));
    if(fixedFailureStage)*fixedFailureStage=nullptr;
    return frame;
}catch(...){return {};}}
bool SameEconomicMarket(const NativeMarketFrame& a,const NativeMarketFrame& b) noexcept {
    return a.date==b.date&&a.controller==b.controller&&a.marketClosed==b.marketClosed&&a.issuers==b.issuers
        &&a.market==b.market&&a.trend==b.trend&&a.inflation==b.inflation;
}
trade::Key FreshWorldIssuer(const trade::Key& world,unsigned slot,std::uint64_t generation){
    const auto input=FreshIssuerInput(world,slot,generation);if(!input)throw std::invalid_argument("Fresh issuer provenance required");
    auto bytes=*input;
    trade::Digest hash{};if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(bytes.data()),static_cast<ULONG>(bytes.size()),hash.data(),static_cast<ULONG>(hash.size()))<0)throw std::runtime_error("Issuer fingerprint unavailable");
    trade::Key result{};std::copy_n(hash.begin(),result.size(),result.begin());if(!Key(result))throw std::runtime_error("Issuer identity unavailable");return result;
}
onboarding::Market SettledMarket(const trade::Key& world,const NativeMarketFrame& frame,std::uint64_t revision){
    if(!revision||revision>trade::Max||!onboarding::ValidDate(frame.date))throw std::invalid_argument("Settled market revision required");
    onboarding::Market out;out.revision=revision;out.date=frame.date;
    for(const auto& i:frame.issuers)if(i.active)out.companies.push_back({FreshWorldIssuer(world,i.slot,i.generation),i.capitalization/static_cast<double>(i.issued)});
    return out;
}
std::vector<trade::Issuer> TradingIssuers(const trade::Key& world,const NativeMarketFrame& frame,std::uint64_t revision,bool nativeHeld){
    if(!revision||revision>trade::Max)throw std::invalid_argument("Issuer revision required");std::vector<trade::Issuer> out;
    for(const auto& i:frame.issuers)if(i.generation){
        if(!std::isfinite(i.custodyBase)||std::abs(i.custodyBase)>static_cast<double>(trade::Max))throw std::invalid_argument("Current native custody allowance required");
        const auto cap=i.issued?NativeCustodyLimit(i.issued,i.custodyBase,0,0):std::optional<std::uint64_t>{0};
        if(!cap||(i.active&&!i.issued))throw std::invalid_argument("Current native custody allowance required");
        out.push_back({FreshWorldIssuer(world,i.slot,i.generation),revision,i.issued,nativeHeld?i.hostHeld:0,i.active,*cap});
    }
    return out;
}
bool ExportIssuerIds(YYTK::YYTKInterface& e,const trade::Key& world,const NativeMarketFrame& frame) noexcept {try{
    auto ids=e.CallBuiltin("array_create",{RValue(static_cast<double>(Slots)),RValue("")});Require(ids.m_Kind==VALUE_ARRAY);
    for(const auto& i:frame.issuers)if(i.active){RValue* item=nullptr;Require(Aurie::AurieSuccess(e.GetArrayEntry(ids,i.slot,item))&&item);*item=RValue(Hex(FreshWorldIssuer(world,i.slot,i.generation)));}
    e.CallBuiltin("variable_global_set",{RValue("stonks_mp_authoritative_issuer_ids"),ids});return true;
}catch(...){return false;}}
}
