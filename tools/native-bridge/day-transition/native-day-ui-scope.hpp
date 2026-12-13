#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <cmath>
#include <optional>
#include <vector>

namespace stonks::gameplay {
// The original daily body reads o_birza.bonus_vplyv through the object family.
// Native modal children normally pause that body and need not have stock UI
// fields. Keep those same menu instances out of native family queries only
// during our synchronous personal day; restore them before mirror/Step/Draw.
// Never deactivate the exact exchange, the character controller, or a scene.
class NativeDayUiScope {
    struct Menu {std::int64_t id,type;bool hidden=false;};
    YYTK::YYTKInterface& engine_;
    std::vector<Menu> menus_;
    bool started_=false;
    static std::optional<std::int64_t> Id(const YYTK::RValue& v,bool ref=false) {
        using namespace YYTK;
        if(ref&&v.m_Kind==VALUE_REF){const auto n=v.ToInt64();if(n>=0&&n<=INT32_MAX)return n;return {};}
        if(v.m_Kind!=VALUE_REAL&&v.m_Kind!=VALUE_INT32&&v.m_Kind!=VALUE_INT64)return {};
        const auto n=v.ToDouble();
        if(!std::isfinite(n)||n<0||n>INT32_MAX||std::floor(n)!=n)return {};
        return static_cast<std::int64_t>(n);
    }
    bool Exists(std::int64_t id,bool expected) {
        using namespace YYTK;
        const auto value=engine_.CallBuiltin("instance_exists",{RValue(static_cast<double>(id))});
        if(value.m_Kind!=VALUE_BOOL&&!Id(value))return false;
        return value.ToDouble()==(expected?1:0);
    }
public:
    explicit NativeDayUiScope(YYTK::YYTKInterface& engine):engine_(engine){}
    NativeDayUiScope(const NativeDayUiScope&)=delete;
    NativeDayUiScope& operator=(const NativeDayUiScope&)=delete;
    ~NativeDayUiScope(){Restore();}
    bool Hide()noexcept {
        using namespace YYTK;
        if(started_)return false;
        started_=true;
        try {
            const auto asset=engine_.CallBuiltin("asset_get_index",{RValue("o_birza")});
            const auto type=Id(asset,true);if(!type)return false;
            const auto count=Id(engine_.CallBuiltin("instance_number",{asset}));
            if(!count||*count>256)return false;
            for(std::int64_t i=0;i<*count;++i){
                const auto instance=engine_.CallBuiltin("instance_find",{asset,RValue(static_cast<double>(i))});
                const auto id=Id(instance,true);if(!id||!Exists(*id,true))return false;
                const auto actual=Id(engine_.CallBuiltin("variable_instance_get",{instance,RValue("object_index")}),true);
                if(!actual)return false;
                if(*actual==*type)continue;
                for(const auto& menu:menus_)if(menu.id==*id)return false;
                menus_.push_back({*id,*actual});
            }
            // Capture the whole active list before changing enumeration.
            for(auto& menu:menus_){
                menu.hidden=true; // Even a failing call must be restored.
                engine_.CallBuiltin("instance_deactivate_object",{RValue(static_cast<double>(menu.id))});
                if(!Exists(menu.id,false))return false;
            }
            return true;
        }catch(...){return false;}
    }
    std::size_t Count()const noexcept{return menus_.size();}
    bool Restore()noexcept {
        using namespace YYTK;
        bool okay=true;
        for(auto& menu:menus_)if(menu.hidden){
            try {
                engine_.CallBuiltin("instance_activate_object",{RValue(static_cast<double>(menu.id))});
                if(!Exists(menu.id,true)){okay=false;continue;}
                const auto value=RValue(static_cast<double>(menu.id));
                const auto id=Id(engine_.CallBuiltin("variable_instance_get",{value,RValue("id")}),true);
                const auto type=Id(engine_.CallBuiltin("variable_instance_get",{value,RValue("object_index")}),true);
                if(id!=menu.id||type!=menu.type){okay=false;continue;}
                menu.hidden=false;
            }catch(...){okay=false;}
        }
        return okay;
    }
};
}
