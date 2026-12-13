#pragma once
#include "../actor-initialization/native-client-checkpoint.hpp"
#include <algorithm>
#include <bit>
#include <cmath>

namespace stonks::clientcheckpoint {
// company_short counts shares. company_short_borrowed holds native money
// and can retain a fraction after a partial return. Neither is long custody.
inline bool ValidShortPositions(const PrivateReadback& saved) noexcept {
    const auto find=[&](const char* name) -> const Field* {
        const auto it=std::find_if(saved.fields.begin(),saved.fields.end(),
            [&](const Field& f){return f.name==name&&f.array;});
        return it==saved.fields.end()?nullptr:&*it;
    };
    const auto* shares=find("company_short");
    const auto* borrowed=find("company_short_borrowed");
    if(!shares||!borrowed||shares->values.size()!=30||borrowed->values.size()!=30)return false;
    for(std::size_t i=0;i<30;++i){
        const double quantity=std::bit_cast<double>(shares->values[i].bits);
        const double principal=std::bit_cast<double>(borrowed->values[i].bits);
        if(!std::isfinite(quantity)||quantity<0||quantity>hostopening::MaxExactId||std::floor(quantity)!=quantity
            ||!std::isfinite(principal)||principal<0||principal>hostopening::MaxExactId
            ||((quantity==0)!=(principal==0)))return false;
    }
    return true;
}
}
