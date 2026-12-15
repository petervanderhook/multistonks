#pragma once
#include "shared-stock-custody.hpp"
#include <charconv>

namespace stonks::custody {
// Compact, canonical wire rows. The server resolves slot + generation to
// issuer IDs in its own world. Non-stock slots are strictly typed terms,
// never reports of a wallet balance or an instruction to run a script.
inline std::string SwapRows(std::span<const SwapLeg> legs,bool invert=false){
    std::string out;
    for(const auto& l:legs){
        if(!out.empty())out+=',';
        out+=std::to_string(l.slot)+":"+std::to_string(l.generation)
            +(l.give!=invert?":1:":":0:")+std::to_string(l.quantity);
    }
    return out;
}
inline std::vector<SwapLeg> ParseSwapRows(std::string_view text){
    std::vector<SwapLeg> out;
    if(text.empty()||text.size()>1024)return {};
    auto rest=text;
    auto number=[&](auto& value,char sep){
        auto end=rest.data()+rest.size();
        const auto [p,ec]=std::from_chars(rest.data(),end,value);
        if(ec!=std::errc{}||(p==end?sep!=0:*p!=sep))return false;
        rest.remove_prefix((p-rest.data())+(p!=end));return true;
    };
    bool give=false,take=false;
    while(!rest.empty()){
        SwapLeg l;unsigned side=0;
        if(!number(l.slot,':')||l.slot>=SwapLimit||(!out.empty()&&out.back().slot>=l.slot)
            ||!number(l.generation,':')||!l.generation||l.generation>Max
            ||!number(side,':')||side>1
            ||!number(l.quantity,rest.find(',')==rest.npos?0:',')||!l.quantity||l.quantity>Max)return {};
        l.give=side==1;
        if(l.slot==SwapCash&&l.generation!=1)return {};
        if(l.slot==SwapMonthly&&(l.generation>120||l.quantity>Max/l.generation))return {};
        if(l.slot>=SwapCar&&l.quantity!=1)return {};
        if(l.slot==SwapMonthly&&!out.empty()&&out.back().slot==SwapCash&&out.back().give==l.give
           &&out.back().quantity>Max-l.generation*l.quantity)return {};
        if(l.give)give=true;else take=true;
        out.push_back(l);
    }
    if(!give||!take||SwapRows(out)!=text)return {};
    return out;
}
}
