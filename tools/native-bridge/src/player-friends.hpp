#pragma once
#include "../session-limits.hpp"
#include "../ledger/receipt-store.hpp"
#include "../transport/worker/voice-channel.hpp"
#include "../gameplay/action-json.hpp"
#include <algorithm>
#include <array>
#include <deque>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace stonks::friends {
using Key=ledger::Key;
using Tick=std::uint64_t;
constexpr unsigned Limit=stonks::PlayerCapacity;
constexpr std::size_t RequestBytes=512;
constexpr Tick ProfileLifetime=10000;
struct Profile {
    std::string name;
    std::optional<std::int64_t> assets;
    Tick received=0;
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
struct Request {
    std::string op;
    unsigned slot=0;
    Tick token=0;
    Profile profile{};
    std::string message{};
    std::optional<Tick> after{};
    unsigned page=0;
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
        const auto name=json::String(*obj,"name");
        if(!name||!Displayable(*name))return {};
        Request result{"list"};
        result.profile.name=*name;
        if(obj->contains("page")){
            auto page=json::Integer(*obj,"page");
            if(!page||*page>=(Limit+RosterPageSize-1)/RosterPageSize)return {};
            result.page=static_cast<unsigned>(*page);
            obj->erase("page");
        }
        if(obj->contains("after")){
            result.after=json::Integer(*obj,"after");
            if(!result.after)return {};
            obj->erase("after");
        }
        if(json::ExactKeys(*obj,{"kind","op","name"}))return result;
        if(!json::ExactKeys(*obj,{"kind","op","name","amount","negative"}))return {};
        auto amount=json::Integer(*obj,"amount"),negative=json::Integer(*obj,"negative");
        if(!amount||*amount>1000000000000000ULL||!negative||*negative>1)return {};
        auto yen=static_cast<std::int64_t>(*amount);
        result.profile.assets=*negative?-yen:yen;
        return result;
    }
    if(!json::ExactKeys(*obj,{"kind","op","slot","token"}))return {};
    auto slot=json::Integer(*obj,"slot"),token=json::Integer(*obj,"token");
    if((*op!="ask"&&*op!="accept"&&*op!="decline"&&*op!="remove"&&*op!="cancel"&&!IsPhone(*op))
       ||!slot||!*slot||*slot>Limit||!token||!*token)return {};
    return Request{*op,static_cast<unsigned>(*slot),*token};
}

// Calls live only in this host session. The authenticated sender is resolved
// by Roster::Reply. A peer cannot select the caller or supply a deadline.
class Switchboard {
    // Host calendar seconds for answering. Real milliseconds only throttle
    // repeated dialing. Connected calls last for the connection or until hangup.
    static constexpr Tick RingSeconds=48*60*60;
    Tick gameSeconds=0;
    enum class Phase { Idle, Dialing, Ringing, Connected };
    struct Line {
        Phase phase=Phase::Idle;
        unsigned peer=Limit;
        Tick until=0,nextDial=0,call=0;
        void Clear(){phase=Phase::Idle;peer=Limit;until=0;call=0;}
    };
    Tick serial=0;
    std::array<Line,Limit> lines{};
    std::vector<std::array<Tick,Limit>> tickets{Limit};
    Tick& Ticket(unsigned a,unsigned b){return tickets[(std::min)(a,b)][(std::max)(a,b)];}
    void End(unsigned i){
        const unsigned j=lines[i].peer;
        if(j==Limit)return;
        lines[i].Clear();lines[j].Clear();++Ticket(i,j);
    }
public:
    Switchboard(){for(auto& row:tickets)row.fill(1);}
    void SetGameSeconds(Tick now){gameSeconds=(std::max)(gameSeconds,now);}
    unsigned PeerSlot(unsigned i)const{return lines[i].peer;}
    bool InCall(unsigned i)const{return lines[i].phase!=Phase::Idle;}
    void Sync(unsigned i,bool changed,bool available){
        if(changed){
            for(unsigned j=0;j<Limit;++j)if(j!=i)++Ticket(i,j);
        }
        if(changed||!available||(lines[i].until&&gameSeconds>=lines[i].until))End(i);
    }
    std::string_view Change(unsigned me,unsigned other,const Request& request,Tick now){
        auto& ticket=Ticket(me,other);
        if(ticket!=request.token)return "stale";
        auto& mine=lines[me];
        auto& theirs=lines[other];
        if(request.op=="dial"){
            if(!gameSeconds||mine.peer!=Limit||theirs.peer!=Limit)return "busy";
            if(now<mine.nextDial)return "wait";
            mine.nextDial=now+10000;
            mine.peer=other;theirs.peer=me;
            mine.phase=Phase::Dialing;theirs.phase=Phase::Ringing;
            mine.until=theirs.until=gameSeconds+RingSeconds;
            ++ticket;return "dialing";
        }
        if(mine.peer!=other||theirs.peer!=me)return "stale";
        if(request.op=="hangup"){End(me);return "ended";}
        if(request.op!="answer"||mine.phase!=Phase::Ringing)return "stale";
        mine.call=theirs.call=++serial;
        mine.phase=theirs.phase=Phase::Connected;
        mine.until=theirs.until=0;
        return "connected";
    }
    voice::Routes Routes(const std::array<Tick,Limit>& generations)const{
        voice::Routes routes{};
        unsigned n=0;
        for(unsigned i=0;i<Limit;++i){
            const auto& line=lines[i];
            if(line.phase==Phase::Connected&&line.peer>i)
                routes[n++]={generations[i],generations[line.peer],line.call};
        }
        return routes;
    }
    std::string View(unsigned me,unsigned other){
        const auto& line=lines[me];
        if(line.peer!=Limit&&line.peer!=other)return {};
        const auto state=line.phase==Phase::Idle?"ready":line.phase==Phase::Dialing?"dialing":
                         line.phase==Phase::Ringing?"ringing":"connected";
        return std::string(",\"phone\":\"")+state+"\",\"ticket\":"+std::to_string(Ticket(me,other))
            // Split for GameMaker's signed 32-bit JSON integer path.
            +",\"answerDay\":"+std::to_string(line.until/86400)
            +",\"answerSecond\":"+std::to_string(line.until%86400)
            +",\"callId\":"+std::to_string(line.call);
    }
};

// Slot numbers are public only within this session. Credentials never leave
// the host. Each reply describes only the requesting player's own relations.
class Roster {
    struct Pair {
        bool linked=false;
        unsigned from=0; // one-based sender, zero when idle
        Tick until=0,token=1,allowAsk=0,linkedAt=0;
        void ClearRequest(){from=0;until=0;++token;}
    };
    std::vector<std::array<Pair,Limit>> pairs{Limit};
    std::array<unsigned,Limit> pages{};
    Switchboard phone;
    // The channel is scoped to this live world. Keep only bounded, plain-text
    // scrollback, separate from save files, receipts and friend-only balances.
    struct Post { Tick id;std::string json; };
    std::deque<Post> chat;
    Tick lastPost=0;
    std::array<Tick,Limit> nextPost{};
    std::string_view Say(unsigned me,const Request& request,Tick now){
        if(!gameSeconds||profiles[me].name.empty())return "unavailable";
        if(now<nextPost[me])return "wait";
        nextPost[me]=now+750;
        const auto id=++lastPost;
        chat.push_back({id,"{\"id\":"+std::to_string(id)+",\"slot\":"+std::to_string(me+1)
            +",\"minute\":"+std::to_string(gameSeconds/60%1440)+",\"name\":"+QuotedName(profiles[me].name)
            +",\"text\":"+QuotedName(request.message)+"}"});
        if(chat.size()>32)chat.pop_front();
        return "posted";
    }
    void AppendChat(std::string& json,Tick after)const{
        json+=",\"chat\":[";
        bool first=true;
        for(const auto& post:chat){
            if(post.id<=after)continue;
            if(json.size()+post.json.size()+3>4096)break;
            if(!first)json+=",";
            json+=post.json;
            first=false;
        }
        json+="]";
    }
    Tick gameSeconds=0;
    std::array<Tick,Limit> online{};
    std::array<Profile,Limit> profiles{};
    std::vector<Key> players;
    Key session{};
    Pair& At(unsigned i,unsigned j){return pairs[(std::min)(i,j)][(std::max)(i,j)];}
    void Sync(const std::array<Tick,Limit>& live,Tick now){
        for(unsigned i=0;i<players.size();++i){
            if(online[i]!=live[i])profiles[i]={};
            else if(now-profiles[i].received>=ProfileLifetime){
                if(phone.InCall(i))profiles[i].assets.reset();
                else profiles[i]={};
            }
        }
        for(unsigned i=0;i<players.size();++i)for(unsigned j=0;j<i;++j){
            auto& p=At(i,j);
            if(online[i]!=live[i]||online[j]!=live[j]||(p.from&&gameSeconds>=p.until))p.ClearRequest();
        }
        for(unsigned i=0;i<players.size();++i)
            phone.Sync(i,online[i]!=live[i],live[i]&&!profiles[i].name.empty());
        online=live;
    }
    std::string_view Change(ledger::ReceiptStore& store,unsigned me,const Request& request,Tick now){
        if(request.op=="list")return "ok";
        if(request.op=="chat")return Say(me,request,now);
        if(!request.slot||request.slot>players.size()||request.slot==me+1)return "invalid";
        const auto other=request.slot-1;
        if(IsPhone(request.op)){
            if(!online[other]||profiles[me].name.empty()||profiles[other].name.empty())return "stale";
            return phone.Change(me,other,request,now);
        }
        auto& p=At(me,other);
        if(p.token!=request.token)return "stale";
        if(request.op=="remove"&&p.linked){
            store.SetFriends(session,players[me],players[other],false);
            p.linked=false;p.ClearRequest();return "removed";
        }
        if(!online[other]||p.linked)return "stale";
        if(request.op=="ask"&&!p.from){
            if(now<p.allowAsk)return "wait";
            p.from=me+1;p.until=gameSeconds+7*86400;p.allowAsk=now+10000;++p.token;
            return "sent";
        }
        if(request.op=="cancel"&&p.from==me+1){p.ClearRequest();return "cancelled";}
        if(p.from!=other+1)return "stale";
        if(request.op=="decline"){p.ClearRequest();return "declined";}
        if(request.op!="accept")return "stale";
        store.SetFriends(session,players[me],players[other],true);
        p.linked=true;p.linkedAt=now;p.ClearRequest();return "accepted";
    }
public:
    void SetGameSeconds(Tick seconds){gameSeconds=(std::max)(gameSeconds,seconds);phone.SetGameSeconds(gameSeconds);}
    voice::Routes VoiceRoutes()const{return phone.Routes(online);}
    void Open(ledger::ReceiptStore& store,const Key& world,const std::vector<Key>& roster){
        Roster fresh;
        if(roster.empty()||roster.size()>Limit||world==Key{}||world!=store.CurrentSession())
            throw std::invalid_argument("Invalid player roster");
        fresh.session=world;fresh.players=roster;
        for(unsigned i=0;i<roster.size();++i){
            if(roster[i]==Key{})throw std::invalid_argument("Invalid player");
            for(unsigned j=0;j<i;++j)if(roster[i]==roster[j])throw std::invalid_argument("Duplicate player");
        }
        for(const auto& [a,b]:store.FriendPairs(world)){
            const auto i=std::find(roster.begin(),roster.end(),a),j=std::find(roster.begin(),roster.end(),b);
            if(i!=roster.end()&&j!=roster.end()&&i!=j)
                fresh.At(static_cast<unsigned>(i-roster.begin()),static_cast<unsigned>(j-roster.begin())).linked=true;
        }
        *this=std::move(fresh);
    }
    template<class Peers>
    std::string Reply(ledger::ReceiptStore& store,const Key& world,const Key& actor,Tick generation,
                      const Peers& peers,const Request& request,Tick now){
        if(world!=session||!generation)return std::string(Unavailable);
        std::array<Tick,Limit> live{};
        unsigned me=Limit;
        for(unsigned i=0;i<players.size();++i){
            if(players[i]==actor)me=i;
            for(auto& peer:peers)if(peer.identity==players[i])live[i]=peer.connectionGeneration;
        }
        if(me==Limit||live[me]!=generation)return std::string(Unavailable);
        Sync(live,now);
        const auto code=Change(store,me,request,now);
        if(request.op=="list"){
            // The authenticated owner supplies native Fortune. Do not keep
            // a reported balance when nobody is allowed to receive it.
            pages[me]=request.page;
            profiles[me]=request.profile;
            profiles[me].received=now;
            if(profiles[me].name.empty())phone.Sync(me,false,false);
        }
        for(unsigned i=0;i<players.size();++i)if(profiles[i].assets){
            bool visible=false;
            for(unsigned j=0;j<players.size();++j)if(i!=j&&live[j]&&At(i,j).linked)visible=true;
            if(!visible)profiles[i].assets.reset();
        }
        // Limit each poll to one page. Surface a ringing call immediately
        // even if its caller is on another page. Actions use absolute slots.
        const unsigned total=static_cast<unsigned>(players.size());
        const unsigned requested=phone.InCall(me)?phone.PeerSlot(me)/RosterPageSize:pages[me];
        const unsigned first=(std::min)(requested,(total-1)/RosterPageSize)*RosterPageSize;
        auto json=std::string("{\"code\":\"")+std::string(code)+"\",\"you\":"+std::to_string(me+1)+",\"rows\":[";
        for(unsigned i=first;i<(std::min)(total,first+RosterPageSize);++i){
            auto& p=At(me,i);
            const char* state=i==me?"you":p.linked?(live[i]?"friend":"away"):!live[i]?"offline":
                !p.from?"online":p.from==me+1?"sent":"incoming";
            if(i!=first)json+=",";
            json+="{\"state\":\""+std::string(state)+"\",\"token\":"+std::to_string(p.token)
                +",\"seconds\":"+std::to_string(p.from?p.until-gameSeconds:0);
            const auto& profile=profiles[i];
            if(i!=me&&live[i]&&!profile.name.empty()&&!profiles[me].name.empty())json+=phone.View(me,i);
            if(live[i]&&!profile.name.empty())json+=",\"name\":"+QuotedName(profile.name);
            if(i!=me&&live[i]&&p.linked&&profile.assets&&profile.received>p.linkedAt)
                json+=",\"assets\":"+std::to_string(*profile.assets);
            json+="}";
        }
        json+="]";
        if(total>RosterPageSize){
            unsigned incoming=0;bool share=false;
            for(unsigned i=0;i<total;++i)if(i!=me){
                const auto& p=At(me,i);
                if(p.from&&p.from!=me+1)++incoming;
                if(live[i]&&p.linked)share=true;
            }
            json+=",\"offset\":"+std::to_string(first)+",\"total\":"+std::to_string(total)
                +",\"incoming\":"+std::to_string(incoming)+",\"share\":"+(share?"true":"false");
        }
        if(request.after&&!profiles[me].name.empty())AppendChat(json,*request.after);
        return json+"}";
    }
};
}
