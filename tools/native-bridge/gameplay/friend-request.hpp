#pragma once
#include "../session-limits.hpp"
#include "action-json.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace stonks::friends {
using Tick=std::uint64_t;
constexpr unsigned Limit=stonks::PlayerCapacity;
constexpr std::size_t RequestBytes=512;
constexpr Tick ProfileLifetime=10000;
constexpr unsigned BoardCount=7,Places=3,HistoryDays=365,HistoryChunk=96;
struct Profile {
    std::string name;
    std::optional<std::int64_t> assets;
    Tick received=0;
    bool out=false;
    unsigned influenceDate=0;
    bool tokyoFirst=false;
    // Explicit reports for real estate, cars, art, cash, worth, winnings and arcade. Never
    // populate Forum values from a friend's private Fortune field.
    std::array<std::optional<std::int64_t>,BoardCount> scores{};
};
// actionjson already verifies UTF-8. Exclude control and direction override
// characters so a name cannot create a second row or reorder its status.
inline bool Displayable(std::string_view name){
    if(name.empty()||name.size()>96)return false;
    for(unsigned char c:name)if(c<32||c==127)return false;
    for(std::size_t i=0;i+1<name.size();++i){
        auto c=static_cast<unsigned char>(name[i+1]);
        if(name[i]=='\xc2'&&c<0xa0)return false;
        if(name[i]=='\xe2'&&i+2<name.size()){
            auto d=static_cast<unsigned char>(name[i+2]);
            if((c==0x80&&((d>=0xa8&&d<=0xae)||d==0x8e||d==0x8f))
                ||(c==0x81&&d>=0xa6&&d<=0xa9))return false;
        }
    }
    return true;
}
inline std::string QuotedName(std::string_view name){
    std::string out="\"";
    for(char c:name){
        if(c=='"'||c=='\\')out+='\\';
        out+=c;
    }
    return out+'"';
}
inline bool IsPhone(std::string_view op){return op=="dial"||op=="answer"||op=="hangup";}
constexpr std::string_view Poll=R"({"kind":"friends","op":"list"})";
constexpr std::string_view Unavailable=R"({"code":"unavailable","you":0,"rows":[]})";
struct DirectoryView {
    unsigned page=0; // old clients request a physical page of slots
    std::optional<unsigned> start;
    unsigned board=0,focus=0,age=0;
    bool onlineOnly=false;
};
struct Request {
    std::string op;
    unsigned slot=0;
    Tick token=0;
    Profile profile{};
    std::string message{};
    std::optional<Tick> after{};
    DirectoryView view{};
};
inline std::optional<Request> Parse(std::string_view text) {
    namespace json=gameplay::actionjson;
    if(text==Poll)return Request{"list"};
    if(text.size()>RequestBytes)return {};
    auto obj=json::Parse(text);
    if(!obj)return {};
    auto kind=json::String(*obj,"kind"),op=json::String(*obj,"op");
    if(!kind||*kind!="friends"||!op)return {};
    if(*op=="list"&&json::ExactKeys(*obj,{"kind","op"}))return Request{"list"};
    if(*op=="chat"){
        auto line=json::String(*obj,"text");
        auto after=json::Integer(*obj,"after");
        if(!json::ExactKeys(*obj,{"kind","op","text","after"})||!after||!line||
           !Displayable(*line)||line->size()>72||line->find_first_not_of(' ')==std::string::npos)return {};
        Request result{"chat"};result.message=*line;result.after=after;
        return result;
    }
    if(*op=="list"){
        Request result{"list"};
        auto yen=[&](const char* key,const char* sign,std::optional<std::int64_t>& target){
            if(!obj->contains(key)&&!obj->contains(sign))return true;
            auto value=json::Integer(*obj,key),negative=json::Integer(*obj,sign);
            if(!value||*value>1000000000000000ULL||!negative||*negative>1)return false;
            auto magnitude=static_cast<std::int64_t>(*value);
            target=*negative?-magnitude:magnitude;
            obj->erase(key);obj->erase(sign);
            return true;
        };
        if(obj->contains("start")){
            auto start=json::Integer(*obj,"start");
            if(!start||*start>=Limit||obj->contains("page"))return {};
            result.view.start=static_cast<unsigned>(*start);
            obj->erase("start");
            if(json::ExactKeys(*obj,{"kind","op"}))return result;
            if(obj->contains("board")){
                auto board=json::Integer(*obj,"board");
                if(!board||*board<1||*board>BoardCount||obj->contains("after"))return {};
                result.view.board=static_cast<unsigned>(*board);
                obj->erase("board");
                if(*board==5){
                    if(obj->contains("focus")){
                        auto focus=json::Integer(*obj,"focus");
                        if(!focus||!*focus||*focus>Limit)return {};
                        result.view.focus=static_cast<unsigned>(*focus);
                        obj->erase("focus");
                    }
                    if(obj->contains("age")){
                        auto age=json::Integer(*obj,"age");
                        if(!age||*age>=HistoryDays)return {};
                        result.view.age=static_cast<unsigned>(*age);
                        obj->erase("age");
                    }
                }
            }
            // One calendar stamp plus flags replaces out/amount/negative/worthNeg.
            // Even a focused Forum history request stays inside the 16-key cap.
            if(obj->contains("influence")){
                auto stamp=json::Integer(*obj,"influence");
                if(!stamp||*stamp<19000101ULL*16||*stamp>99991231ULL*16+15||
                   obj->contains("out")||obj->contains("worthNeg")||obj->contains("amount")||obj->contains("negative"))return {};
                result.profile.influenceDate=static_cast<unsigned>(*stamp/16);
                result.profile.tokyoFirst=(*stamp&1)!=0;
                result.profile.out=(*stamp&2)!=0;
                obj->erase("influence");
                if(obj->contains("worth"))obj->emplace("worthNeg",(*stamp>>3)&1);
                if(!yen("worth","worthNeg",result.profile.scores[4]))return {};
                if((*stamp&4)!=0)result.profile.assets=result.profile.scores[4];
            }
            if(obj->contains("out")){
                auto out=json::Integer(*obj,"out");
                if(!out||*out>1)return {};
                result.profile.out=*out!=0;
                obj->erase("out");
            }
            constexpr const char* boards[]={"homes","cars","art",nullptr,nullptr,"winnings","arcade"};
            for(unsigned i=0;i<BoardCount;++i){
                auto key=boards[i];
                if(!key)continue;
                if(!obj->contains(key))continue;
                auto count=json::Integer(*obj,key);
                if(!count||*count>((i==0||i==5)?1000000000000000ULL:10000ULL))return {};
                result.profile.scores[i]=static_cast<std::int64_t>(*count);
                obj->erase(key);
            }
            if(!yen("cash","cashNeg",result.profile.scores[3])
                ||!yen("worth","worthNeg",result.profile.scores[4]))return {};
        }
        const auto name=json::String(*obj,"name");
        if(!name||!Displayable(*name))return {};
        result.profile.name=*name;
        if(obj->contains("page")){
            auto page=json::Integer(*obj,"page");
            if(!page||*page>=(Limit+RosterPageSize-1)/RosterPageSize)return {};
            result.view.page=static_cast<unsigned>(*page);
            obj->erase("page");
        }
        if(obj->contains("after")){
            result.after=json::Integer(*obj,"after");
            if(!result.after)return {};
            result.view.onlineOnly=true;
            obj->erase("after");
        }
        if(!yen("amount","negative",result.profile.assets)
            ||!json::ExactKeys(*obj,{"kind","op","name"}))return {};
        return result;
    }
    if(!json::ExactKeys(*obj,{"kind","op","slot","token"}))return {};
    auto slot=json::Integer(*obj,"slot"),token=json::Integer(*obj,"token");
    if((*op!="ask"&&*op!="accept"&&*op!="decline"&&*op!="remove"&&*op!="cancel"&&!IsPhone(*op))
       ||!slot||!*slot||*slot>Limit||!token||!*token)return {};
    return Request{*op,static_cast<unsigned>(*slot),*token};
}
}
