#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <cmath>
#include <optional>

namespace stonks::gameplay {
struct NativeExchangeLookup {
    bool valid=false;
    std::optional<YYTK::RValue> instance;
};

// instance_number/find include descendants. Native property files, profiles,
// shops and other menus derive from o_birza, but do not own its stock caches.
// Absence of an exact exchange is normal; ambiguous or malformed lookup is not.
inline NativeExchangeLookup FindExactNativeExchange(YYTK::YYTKInterface& engine)noexcept {
    using namespace YYTK;
    try {
        const auto integer=[](const RValue& v,bool reference=false)->std::optional<std::int64_t>{
            if(reference&&v.m_Kind==VALUE_REF){const auto n=v.ToInt64();if(n>=0&&n<=INT32_MAX)return n;return {};}
            if(v.m_Kind!=VALUE_REAL&&v.m_Kind!=VALUE_INT32&&v.m_Kind!=VALUE_INT64)return {};
            const auto n=v.ToDouble();
            if(!std::isfinite(n)||n<0||n>INT32_MAX||std::floor(n)!=n)return {};
            return static_cast<std::int64_t>(n);
        };
        const auto asset=engine.CallBuiltin("asset_get_index",{RValue("o_birza")});
        const auto object=integer(asset,true);
        const auto count=integer(engine.CallBuiltin("instance_number",{asset}));
        if(!object||!count||*count>256)return {};
        NativeExchangeLookup result{true,{}};
        for(std::int64_t i=0;i<*count;++i){
            const auto instance=engine.CallBuiltin("instance_find",{asset,RValue(static_cast<double>(i))});
            if(!integer(instance,true))return {};
            const auto exists=engine.CallBuiltin("instance_exists",{instance});
            if(exists.m_Kind!=VALUE_BOOL&&!integer(exists))return {};
            if(exists.ToDouble()!=1)return {};
            const auto type=integer(engine.CallBuiltin("variable_instance_get",{instance,RValue("object_index")}),true);
            if(!type)return {};
            if(*type!=*object)continue;
            if(result.instance)return {};
            result.instance=instance;
        }
        return result;
    }catch(...){return {};}
}
}
