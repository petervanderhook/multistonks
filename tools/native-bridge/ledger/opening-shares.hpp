#pragma once
#include "shared-stock-custody.hpp"
#include <charconv>

namespace stonks::custody {
// A new character may request long shares once, at registration. Index is the
// host slot. The host reconstructs each issuer ID from its own registry.
struct OpeningLot {
    std::uint64_t generation=0,quantity=0;
    bool operator==(const OpeningLot&) const = default;
};
using OpeningShares=std::array<OpeningLot,MaxIssuers>;

inline std::string EncodeOpeningShares(const OpeningShares& lots){
    std::string text;
    for(const auto& lot:lots){
        if(!text.empty())text+=',';
        text+=std::to_string(lot.generation)+":"+std::to_string(lot.quantity);
    }
    return text;
}
inline std::optional<OpeningShares> DecodeOpeningShares(std::string_view text){
    // Two exact 16-digit numbers and two delimiters per slot fit the action
    // parser's 1024-byte string limit. No names, peer IDs or financial fields.
    if(text.empty()||text.size()>34*MaxIssuers-1)return {};
    OpeningShares lots{};
    const char* cursor=text.data();
    const auto end=cursor+text.size();
    const auto number=[&](std::uint64_t& value){
        const auto parsed=std::from_chars(cursor,end,value);
        if(parsed.ec!=std::errc{}||value>Max||(parsed.ptr-cursor>1&&*cursor=='0'))return false;
        cursor=parsed.ptr;return true;
    };
    bool requested=false;
    for(auto& lot:lots){
        if(&lot!=lots.data()&&(cursor==end||*cursor++!=','))return {};
        if(!number(lot.generation)||cursor==end||*cursor++!=':'||!number(lot.quantity))return {};
        if(bool(lot.generation)!=bool(lot.quantity))return {};
        requested|=lot.quantity!=0;
    }
    if(cursor!=end||!requested)return {};
    return lots;
}
}
