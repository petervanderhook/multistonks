#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <cmath>
#include <optional>

namespace stonks::gameplay {
struct SplitNotice {
    unsigned id=0,factor=0;
    bool Reverse()const noexcept{return id>=4161;}
};
// Read only this issuer's native split announcement. A supply change by
// itself can be a buyback, merger or issue. Never infer a split from prices.
inline std::optional<SplitNotice> NativeSplit(YYTK::YYTKInterface& e,unsigned slot,
        const std::string& company,double day)noexcept{try{
    using namespace YYTK;
    auto global=[&](const char* key){return e.CallBuiltin("variable_global_get",{RValue(key)});};
    auto field=[&](const RValue& row,const char* key){
        if(!e.CallBuiltin("is_struct",{row}).ToBoolean())throw 1;
        return e.CallBuiltin("variable_struct_get",{row,RValue(key)});
    };
    auto num=[](const RValue& v){
        if(v.m_Kind!=VALUE_REAL&&v.m_Kind!=VALUE_INT32&&v.m_Kind!=VALUE_INT64)throw 1;
        const auto x=v.ToDouble();if(!std::isfinite(x))throw 1;return x;
    };
    auto at=[&](RValue& array,std::size_t i){
        RValue* v=nullptr;
        if(array.m_Kind!=VALUE_ARRAY||!Aurie::AurieSuccess(e.GetArrayEntry(array,i,v))||!v)throw 1;
        return *v;
    };
    auto dates=global("company_split_day");
    std::size_t count=0;
    if(!Aurie::AurieSuccess(e.GetArraySize(dates,count))||slot>=count||slot>=30||
       num(at(dates,slot))!=day||company.empty())return {};
    auto rows=field(global("newspaper"),"journal");
    if(rows.m_Kind!=VALUE_ARRAY||!Aurie::AurieSuccess(e.GetArraySize(rows,count)))return {};
    for(unsigned i=0;i<64&&i<count;++i){
        const auto row=at(rows,count-i-1);
        const auto date=std::floor(num(field(row,"d")));
        if(date<day)break;
        if(date!=day||num(field(row,"c"))!=slot)continue;
        const auto code=field(row,"i");
        if(code.m_Kind==VALUE_STRING)continue;
        const auto id=num(code);
        if(id<4158||id>4163||std::floor(id)!=id||num(field(row,"t"))!=76)continue;
        const auto vars=field(row,"v"),name=field(vars,"companyname"),size=field(vars,"size");
        if(name.m_Kind!=VALUE_STRING||name.ToString()!=company||size.m_Kind!=VALUE_STRING)return {};
        const auto text=size.ToString();
        if(text.empty()||text.size()>3||text[0]=='0')return {};
        unsigned factor=0;
        for(char c:text){if(c<'0'||c>'9')return {};factor=10*factor+(c-'0');}
        if(factor<2||factor>100)return {};
        return SplitNotice{static_cast<unsigned>(id),factor};
    }
    return {};
}catch(...){return {};}}
}
