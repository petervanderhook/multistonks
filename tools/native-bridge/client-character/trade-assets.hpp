#pragma once
#include "../gameplay/art-titles.hpp"
#include "../ledger/stock-swap.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace stonks {
// Wire rows never contain JSON, script names, resource handles, or arbitrary
// sprite names. Rebuild native artwork strings only after validating all fields.
struct TradeAsset {
    unsigned slot=0;
    std::uint64_t generation=0;
    std::string wire,native,label;
    int artRarity=-1;
    std::uint64_t estimatedYen=0;
};

inline std::optional<TradeAsset> TradeAssetRow(unsigned slot,std::string_view row,bool native=false){
    if(slot<custody::SwapCar||slot>=custody::SwapLimit||row.empty()||row.size()>240)return {};
    const bool art=slot>=custody::SwapArt;
    TradeAsset result{slot};
    result.native=row;
    if(art&&native){
        const auto first=row.find('"'),last=row.rfind('"');
        if(first==row.npos||first==last||!first||last+1>=row.size()||row[first-1]!=','||row[last+1]!=',')return {};
        result.wire=result.native;result.wire.erase(last,1);result.wire.erase(first,1);
    }else result.wire=row;
    row=result.wire;
    if(art){
        if(row.front()!='['||row.back()!=']')return {};
        row.remove_prefix(1);row.remove_suffix(1);
    }else{
        if(!row.starts_with('_')||!row.ends_with("__")||row.size()<4)return {};
        row.remove_prefix(1);row.remove_suffix(2);
    }
    std::array<std::string_view,11> f{};
    const auto fields=art?7u:11u;
    for(unsigned i=0;i<fields;++i){
        const auto end=row.find(art?',':'_');
        if((end==row.npos)!=(i+1==fields))return {};
        f[i]=row.substr(0,end);
        if(f[i].empty())return {};
        if(end!=row.npos)row.remove_prefix(end+1);
    }
    std::array<double,11> values{};
    auto num=[&](unsigned i,double low,double high,bool integral=false){
        auto token=f[i];
        if(!art)while(token.starts_with(' '))token.remove_prefix(1);
        if(token.empty()||token.size()>30||token.find_first_not_of("0123456789.")!=token.npos
           ||token.front()=='.'||token.back()=='.'||(art&&token.size()>1&&token[0]=='0'&&token[1]!='.'))return false;
        auto& n=values[i];const auto end=token.data()+token.size();
        auto [next,ec]=std::from_chars(token.data(),end,n,std::chars_format::fixed);
        return ec==std::errc{}&&next==end&&n>=low&&n<=high&&(!integral||std::floor(n)==n);
    };
    if(art){
        if(!num(0,0,3,true)||f[1]!=std::string("spr_art_")+f[0].front()||!num(2,0,88,true)||
           !num(3,1,custody::Max)||!num(4,1,custody::Max)||!num(5,0,1,true)||!num(6,1,custody::Max))return {};
        if(!native){
            result.native=result.wire;
            const auto pos=result.native.find(',')+1;
            result.native.insert(pos+f[1].size(),1,'"');result.native.insert(pos,1,'"');
        }
        static constexpr const char* rarity[]{"Common","Uncommon","Rare","Very rare"};
        const auto tier=static_cast<unsigned>(values[0]);
        result.artRarity=static_cast<int>(tier);
        // Field 4 is the current appraisal. Field 6 retains the price paid.
        result.estimatedYen=std::llround(values[4]);
        const auto frame=static_cast<unsigned>(values[2]);
        const auto title=ArtTitle(tier,frame);
        if(title.empty()) result.label=std::string(rarity[tier])+" art #"+std::to_string(frame);
        else result.label=std::string(title)+" ("+rarity[tier]+")";
    }else{
        static constexpr std::string_view sprites[]{"sprcarshatchback","sprcarspickup","sprcarsvan2","sprcarnorm3",
            "sprcarnorm2","sprcarnorm1","sprcarlimusin","sprcarsvan1","sprcarscabriolet","sprcarsallsus"};
        if(!num(0,0,7,true)||!num(1,0,7,true)||f[2].size()>24||
           f[2].find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .-")!=row.npos||
           std::find(std::begin(sprites),std::end(sprites),f[3])==std::end(sprites)||
           !num(4,0,100,true)||!num(5,0,1000000)||!num(6,0,100)||!num(7,0,1)||
           !num(8,1,custody::Max)||!num(9,0,1,true)||!num(10,0,1))return {};
        result.label=std::string(f[2])+" car";
        // Estimate the garage value from price and remaining condition.
        result.estimatedYen=std::llround(values[8]*values[7]);
    }
    // Keep identity stable during normal day-to-day wear and repricing.
    // This is a stale-offer guard only, never authority to transfer an item.
    std::uint32_t hash=2166136261u;
    for(unsigned i=0;i<fields;++i){
        if(art?(i==3||i==6):(i==7||i==10))continue;
        for(unsigned char c:f[i])hash=(hash^c)*16777619u;
        hash=(hash^255u)*16777619u;
    }
    result.generation=hash?hash:1;
    return result;
}

inline std::optional<std::vector<TradeAsset>> ParseTradeAssets(std::string_view assets,
        std::span<const custody::SwapLeg> legs,bool invert=false){
    if(assets.size()>1024||assets.ends_with(';'))return {};
    std::vector<TradeAsset> out;
    for(const auto& leg:legs){
        if(leg.slot<custody::SwapCar)continue;
        if(out.size()>=4||leg.give==invert||leg.quantity!=1)return {};
        const auto prefix=std::to_string(leg.slot)+"|";
        if(!assets.starts_with(prefix))return {};
        assets.remove_prefix(prefix.size());
        const auto end=assets.find(';');
        auto item=TradeAssetRow(leg.slot,assets.substr(0,end));
        if(!item||item->generation!=leg.generation)return {};
        out.push_back(std::move(*item));
        assets.remove_prefix(end==assets.npos?assets.size():end+1);
    }
    if(!assets.empty())return {};
    return out;
}
inline bool ValidTradeAssets(std::string_view assets,std::span<const custody::SwapLeg> legs,bool invert=false){
    return ParseTradeAssets(assets,legs,invert).has_value();
}
}
