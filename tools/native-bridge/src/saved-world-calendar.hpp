#pragma once
#include <string_view>

namespace stonks::worldprocess {
// Native save catalog dates have a fixed Gregorian YYYY/MM/DD shape. A
// returning character may catch up to a later world cut; it may never import
// personal days from beyond that cut.
constexpr bool PersonalSaveWithinWorld(std::wstring_view personal,std::wstring_view world) {
    const auto valid=[](std::wstring_view date) {
        if(date.size()!=10||date[4]!=L'/'||date[7]!=L'/')return false;
        unsigned year=0,month=0,day=0;
        for(unsigned i=0;i<10;++i){
            if(i==4||i==7)continue;
            if(date[i]<L'0'||date[i]>L'9')return false;
            auto& value=i<4?year:i<7?month:day;
            value=value*10+static_cast<unsigned>(date[i]-L'0');
        }
        if(!year||month<1||month>12||!day)return false;
        constexpr unsigned days[]{31,28,31,30,31,30,31,31,30,31,30,31};
        const bool leap=year%4==0&&(year%100!=0||year%400==0);
        return day<=days[month-1]+(month==2&&leap?1:0);
    };
    return valid(personal)&&valid(world)&&personal<=world;
}
}
