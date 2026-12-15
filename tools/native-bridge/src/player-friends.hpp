#pragma once
#include "../session-limits.hpp"
#include "../ledger/receipt-store.hpp"
#include "../transport/worker/voice-channel.hpp"
#include "../gameplay/action-json.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <deque>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace stonks::friends {
using Key=ledger::Key;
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

// Calls live only in this host session. The authenticated sender is resolved
// by Roster::Reply. A peer cannot select the caller or supply a deadline.
constexpr Tick RingMs=30000,CallCooldownMs=30000,FriendRequestMs=90000;
class Switchboard {
    // Only the host's monotonic clock expires a ring. Connected calls have no deadline.
    Tick gameSeconds=0;
    enum class Phase { Idle, Dialing, Ringing, Connected };
    struct Line {
        Phase phase=Phase::Idle;
        unsigned peer=Limit;
        Tick dialGameTime=0,ringEndMs=0,availableAt=0,call=0;
        void Clear(){phase=Phase::Idle;peer=Limit;dialGameTime=0;ringEndMs=0;call=0;}
    };
    Tick serial=0;
    std::array<Line,Limit> lines{};
    std::vector<std::array<Tick,Limit>> tickets{Limit};
    Tick& Ticket(unsigned a,unsigned b){return tickets[(std::min)(a,b)][(std::max)(a,b)];}
    void End(unsigned i,Tick now){
        const unsigned j=lines[i].peer;
        if(j==Limit)return;
        lines[i].Clear();lines[j].Clear();++Ticket(i,j);
        // Protect both ends against a different caller as well as an immediate redial.
        lines[i].availableAt=lines[j].availableAt=now+CallCooldownMs;
    }
public:
    Switchboard(){for(auto& row:tickets)row.fill(1);}
    void SetGameSeconds(Tick now){gameSeconds=(std::max)(gameSeconds,now);}
    unsigned PeerSlot(unsigned i)const{return lines[i].peer;}
    bool InCall(unsigned i)const{return lines[i].phase!=Phase::Idle;}
    void EnterActivity(unsigned i,Tick now){
        if(lines[i].phase==Phase::Dialing||lines[i].phase==Phase::Ringing)End(i,now);
    }
    void Sync(unsigned i,bool changed,bool available,Tick now){
        if(changed){
            for(unsigned j=0;j<Limit;++j)if(j!=i)++Ticket(i,j);
        }
        if(changed||!available||(lines[i].ringEndMs&&now>=lines[i].ringEndMs))End(i,now);
    }
    std::string_view Change(unsigned me,unsigned other,const Request& request,Tick now){
        auto& ticket=Ticket(me,other);
        if(ticket!=request.token)return "stale";
        auto& mine=lines[me];
        auto& theirs=lines[other];
        if(request.op=="dial"){
            if(!gameSeconds||mine.peer!=Limit||theirs.peer!=Limit)return "busy";
            if(now<mine.availableAt||now<theirs.availableAt)return "busy";
            mine.peer=other;theirs.peer=me;
            mine.phase=Phase::Dialing;theirs.phase=Phase::Ringing;
            mine.dialGameTime=theirs.dialGameTime=gameSeconds;
            mine.ringEndMs=theirs.ringEndMs=now+RingMs;
            ++ticket;return "dialing";
        }
        if(mine.peer!=other||theirs.peer!=me)return "stale";
        if(request.op=="hangup"){End(me,now);return "ended";}
        if(request.op!="answer"||mine.phase!=Phase::Ringing)return "stale";
        mine.call=theirs.call=++serial;
        mine.phase=theirs.phase=Phase::Connected;
        mine.dialGameTime=theirs.dialGameTime=0;
        mine.ringEndMs=theirs.ringEndMs=0;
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
    std::string View(unsigned me,unsigned other,Tick now){
        const auto& line=lines[me];
        if(line.peer!=Limit&&line.peer!=other)return {};
        if(line.phase==Phase::Idle && (now<line.availableAt||now<lines[other].availableAt||InCall(other)))return {};
        const auto state=line.phase==Phase::Idle?"ready":line.phase==Phase::Dialing?"dialing":
                         line.phase==Phase::Ringing?"ringing":"connected";
        return std::string(",\"phone\":\"")+state+"\",\"ticket\":"+std::to_string(Ticket(me,other))
            // Keep the legacy game-time fields for older clients. answerMs controls ringing.
            +",\"answerDay\":"+std::to_string(line.dialGameTime/86400)
            +",\"answerSecond\":"+std::to_string(line.dialGameTime%86400)
            +",\"callId\":"+std::to_string(line.call)
            +(line.dialGameTime&&now<line.ringEndMs?",\"answerMs\":"+std::to_string(line.ringEndMs-now):"");
    }
};

// Slot numbers are public only within this session. Credentials never leave
// the host. Each reply describes only the requesting player's own relations.
class Roster {
    struct Pair {
        bool linked=false;
        unsigned from=0; // one-based sender, zero when idle
        Tick untilMs=0,token=1,allowAsk=0,linkedAt=0;
        void ClearRequest(){from=0;untilMs=0;++token;}
    };
    std::vector<std::array<Pair,Limit>> pairs{Limit};
    std::array<DirectoryView,Limit> views{};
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
        using namespace std::chrono;
        const year_month_day date{sys_days{1899y/12/30}+days{static_cast<int>(civilDay)}};
        chat.push_back({id,"{\"id\":"+std::to_string(id)+",\"slot\":"+std::to_string(me+1)
            +",\"minute\":"+std::to_string(gameSeconds/60%1440)+",\"name\":"+QuotedName(profiles[me].name)
            +",\"text\":"+QuotedName(request.message)+",\"year\":"+std::to_string(int(date.year()))
            +",\"month\":"+std::to_string(unsigned(date.month()))+",\"day\":"+std::to_string(unsigned(date.day()))+"}"});
        if(chat.size()>32)chat.pop_front();
        return "posted";
    }
    void AppendChat(std::string& json,Tick after)const{
        json+=",\"chat\":[";
        bool first=true;
        for(const auto& post:chat){
            if(post.id<=after)continue;
            if(json.size()+post.json.size()+3>gameplay::actionjson::MaxBytes)break;
            if(!first)json+=",";
            json+=post.json;
            first=false;
        }
        json+="]";
    }
    Tick gameSeconds=0,civilDay=0;
    std::array<Tick,Limit> online{};
    std::array<Profile,Limit> profiles{};
    // Roster slots are bound to authenticated player keys for this host
    // session. Retain their usernames across reconnects and new characters.
    std::array<std::string,Limit> usernames{};
    std::array<std::wstring,Limit> nameKeys{};
    const std::string& Username(unsigned me,const std::string& requested){
        if(!usernames[me].empty())return usernames[me];
        auto base=requested;
        const auto first=base.find_first_not_of(' ');
        if(first==std::string::npos)base="Player";
        else base=base.substr(first,base.find_last_not_of(' ')-first+1);
        for(unsigned n=1;;++n){
            auto suffix=n==1?std::string{}:"-"+std::to_string(n);
            auto length=(std::min)(base.size(),96-suffix.size());
            while(length<base.size()&&(base[length]&0xc0)==0x80)--length;
            auto candidate=base.substr(0,length)+suffix;
            wchar_t wide[96];
            int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,candidate.data(),
                                         static_cast<int>(candidate.size()),wide,96);
            if(!count){base="Player";continue;}
            bool taken=std::any_of(nameKeys.begin(),nameKeys.end(),[&](const auto& key){
                return !key.empty()&&CompareStringOrdinal(key.data(),static_cast<int>(key.size()),
                                                         wide,count,TRUE)==CSTR_EQUAL;
            });
            if(taken)continue;
            nameKeys[me].assign(wide,count);
            usernames[me]=std::move(candidate);
            return usernames[me];
        }
    }
    // Session-only history, allocated on first report. Absolute day tags
    // distinguish a missing observation from both zero and a previous year.
    struct Daily {Tick dayPlusOne=0;std::int64_t yen=0;};
    struct History {
        std::string name;
        Tick incarnation=0;
        std::vector<Daily> days;
    };
    std::array<History,Limit> history{};
    bool openMarket=false;
    ledger::InfluenceRun title;
    static Tick YearLength(Tick first) {
        using namespace std::chrono;
        auto start=sys_days{1899y/12/30}+days{static_cast<int>(first)};
        auto anniversary=year_month_day{start}+years{1};
        // A leap-day reign reaches its anniversary on the next February's last day.
        if(!anniversary.ok())anniversary=year_month_day{anniversary.year()/February/28};
        return static_cast<Tick>((sys_days{anniversary}-start).count());
    }
    void UpdateTitle(ledger::ReceiptStore& store,unsigned reporter){
        if(openMarket||!civilDay||title.won||civilDay<title.last)return;
        using namespace std::chrono;
        const year_month_day date{sys_days{1899y/12/30}+days{static_cast<int>(civilDay)}};
        const unsigned today=static_cast<unsigned>(int(date.year()))*10000+
            unsigned(date.month())*100+unsigned(date.day());
        if(profiles[reporter].influenceDate!=today)return;
        auto prev=year_month_day{sys_days{date}-days{1}};
        const unsigned yesterday=static_cast<unsigned>(int(prev.year()))*10000+
            unsigned(prev.month())*100+unsigned(prev.day());
        unsigned best=Limit;
        bool tie=false;
        for(unsigned i=0;i<players.size();++i){
            const auto& p=profiles[i];
            if(!online[i]||p.name.empty()||!p.influenceDate)continue;
            // Allow one rollover for a fresh report. A client replaying older
            // days must not prevent everyone else from recording progress.
            if(p.influenceDate==yesterday)return;
            if(p.influenceDate!=today)continue;
            if(!p.tokyoFirst||!p.scores[4]||!history[i].incarnation)continue;
            if(best==Limit||*p.scores[4]>*profiles[best].scores[4]){
                best=i;tie=false;
            }else if(*p.scores[4]==*profiles[best].scores[4])tie=true;
        }
        ledger::InfluenceRun next;
        if(best!=Limit&&!tie){
            const auto incarnation=history[best].incarnation;
            const bool continues=title.player==players[best]&&title.incarnation==incarnation&&civilDay<=title.last+1;
            const auto first=continues?title.first:civilDay;
            next={players[best],incarnation,first,civilDay,profiles[best].name,civilDay-first>=YearLength(first)};
        }
        if(next==title)return;
        store.SaveInfluence(session,next);
        title=std::move(next);
    }
    void AppendTitle(std::string& json)const{
        // Both modes accept compact player reports.
        json+=",\"influence\":1";
        if(openMarket){json+=",\"openMarket\":1";return;}
        if(!title.first||(!title.won&&civilDay>title.last+1))return;
        json+=",\"champion\":"+QuotedName(title.name)+",\"heldDays\":"+std::to_string(title.last-title.first)
             +",\"yearDays\":"+std::to_string(YearLength(title.first))+",\"won\":"+(title.won?"1":"0");
    }
    void Observe(ledger::ReceiptStore& store,unsigned me){
        auto& profile=profiles[me];
        auto& series=history[me];
        if(profile.name.empty())return; // reconnect and pre-creation polls
        if(profile.name!=series.name)series={};
        if(!profile.scores[4])return;
        const auto grant=store.ReadCharacter(players[me]);
        if(grant&&grant->retired){series={};profile={};return;}
        const auto incarnation=grant?grant->incarnation:0;
        if(series.incarnation!=incarnation)series={};
        series.name=profile.name;
        series.incarnation=incarnation;
        if(series.days.empty())series.days.resize(HistoryDays);
        series.days[civilDay%HistoryDays]={civilDay+1,*profile.scores[4]};
    }
    std::vector<Key> players;
    Key session{};
    Pair& At(unsigned i,unsigned j){return pairs[(std::min)(i,j)][(std::max)(i,j)];}
    void Sync(const std::array<Tick,Limit>& live,Tick now){
        for(unsigned i=0;i<players.size();++i){
            if(online[i]!=live[i]){profiles[i]={};views[i]={};}
            else if(now-profiles[i].received>=ProfileLifetime){
                // Keep an active caller's display name, never stale figures.
                if(phone.InCall(i)){
                    profiles[i].assets.reset();
                    profiles[i].scores={};
                }else profiles[i]={};
            }
        }
        for(unsigned i=0;i<players.size();++i)for(unsigned j=0;j<i;++j){
            auto& p=At(i,j);
            if(online[i]!=live[i]||online[j]!=live[j]||(p.from&&now>=p.untilMs))p.ClearRequest();
        }
        for(unsigned i=0;i<players.size();++i)
            phone.Sync(i,online[i]!=live[i],live[i]&&!profiles[i].name.empty(),now);
        online=live;
    }
    std::string_view Change(ledger::ReceiptStore& store,unsigned me,const Request& request,Tick now){
        if(request.op=="list")return "ok";
        if(request.op=="chat")return Say(me,request,now);
        if(!request.slot||request.slot>players.size()||request.slot==me+1)return "invalid";
        const auto other=request.slot-1;
        if((request.op=="dial"||request.op=="ask")&&(profiles[me].out||profiles[other].out))return "busy";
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
            p.from=me+1;p.untilMs=now+FriendRequestMs;p.allowAsk=now+10000;++p.token;
            return "sent";
        }
        if(request.op=="cancel"&&p.from==me+1){p.ClearRequest();return "cancelled";}
        if(p.from!=other+1)return "stale";
        if(request.op=="decline"){p.ClearRequest();return "declined";}
        if(request.op!="accept")return "stale";
        store.SetFriends(session,players[me],players[other],true);
        p.linked=true;p.linkedAt=now;p.ClearRequest();return "accepted";
    }
    void AppendRow(std::string& json,unsigned me,unsigned i,Tick now){
        const auto& p=At(me,i);
        const char* state=i==me?"you":p.linked?(online[i]?"friend":"away"):!online[i]?"offline":
            !p.from?"online":p.from==me+1?"sent":"incoming";
        json+="{\"state\":\""+std::string(state)+"\",\"token\":"+std::to_string(p.token)
            +",\"seconds\":"+std::to_string(p.from&&p.untilMs>now?(p.untilMs-now+999)/1000:0);
        if(views[me].start)json+=",\"slot\":"+std::to_string(i+1);
        const auto& profile=profiles[i];
        if(profile.out)json+=",\"out\":1";
        if(i!=me&&online[i]&&!profile.name.empty()&&!profiles[me].name.empty()
            &&((!profile.out&&!profiles[me].out)||phone.PeerSlot(me)==i))json+=phone.View(me,i,now);
        if(online[i]&&!profile.name.empty())json+=",\"name\":"+QuotedName(profile.name);
        if(i!=me&&online[i]&&p.linked&&profile.assets&&profile.received>p.linkedAt)
            json+=",\"assets\":"+std::to_string(*profile.assets);
        // Publish availability without revealing a call's peer or ticket to bystanders.
        if(phone.InCall(i))json+=",\"busy\":1";
        json+="}";
    }
    static unsigned ClampStart(unsigned start,unsigned total){
        return total>RosterPageSize?(std::min)(start,total-RosterPageSize):0;
    }
    // Return at most three one-based slots. Zero denotes an unfilled place.
    // Slot traversal breaks ties deterministically without publishing anyone
    // below the podium, even if the requester submits a nonzero offset.
    using Podium=std::array<unsigned,Places>;
    Podium Winners(unsigned index)const{
        Podium slots{};
        for(unsigned i=0;i<players.size();++i){
            const auto score=profiles[i].scores[index];
            if(!online[i]||profiles[i].name.empty()||!score||((index<3||index>=5)&&*score==0))continue;
            for(unsigned place=0;place<Places;++place){
                if(slots[place]&&score<=profiles[slots[place]-1].scores[index])continue;
                for(unsigned shift=Places-1;shift>place;--shift)slots[shift]=slots[shift-1];
                slots[place]=i+1;
                break;
            }
        }
        return slots;
    }
    void AppendMedals(std::string& json)const{
        json+=",\"medals\":[";
        for(unsigned index=0;index<BoardCount;++index){
            const auto slots=Winners(index);
            for(unsigned place=0;place<Places;++place){
                if(index||place)json+=",";
                json+=std::to_string(slots[place]);
            }
        }
        json+="]";
    }
    void AppendHistory(std::string& json,const DirectoryView& view,const Podium& slots)const{
        // Recheck eligibility on every chunk. A stale focus cannot be used
        // to read a former winner after they leave the top three.
        const bool eligible=view.focus&&std::find(slots.begin(),slots.end(),view.focus)!=slots.end();
        const unsigned slot=eligible?view.focus:slots[0],age=eligible?view.age:0;
        const auto day=civilDay;
        const auto& days=history[slot-1].days;
        json+=",\"focus\":"+std::to_string(slot)+",\"day\":"+std::to_string(day)
            +",\"age\":"+std::to_string(age)+",\"history\":[";
        auto keep=json.size();
        for(unsigned n=age;n<(std::min)(HistoryDays,age+HistoryChunk)&&n<=day;++n){
            if(n!=age)json+=",";
            const auto& value=days[(day-n)%HistoryDays];
            if(value.dayPlusOne==day-n+1){
                json+=std::to_string(value.yen);
                keep=json.size();
            }else json+="\"\"";
        }
        json.resize(keep);
        json+="]";
    }
    void AppendBoard(std::string& json,const DirectoryView& view)const{
        const unsigned index=view.board-1;
        const auto slots=Winners(index);
        unsigned total=0;
        while(total<Places&&slots[total])++total;
        json+=",\"board\":"+std::to_string(view.board)+",\"rankTotal\":"+std::to_string(total)
            +",\"rankOffset\":0,\"leaders\":[";
        for(unsigned row=0;row<total;++row){
            const auto i=slots[row]-1;
            if(row)json+=",";
            json+="{\"slot\":"+std::to_string(slots[row])+",\"name\":"+QuotedName(profiles[i].name)
                +",\"count\":"+std::to_string(*profiles[i].scores[index])+"}";
        }
        json+="]";
        if(view.board==5&&total)AppendHistory(json,view,slots);
    }
public:
    void SetGameSeconds(Tick seconds,int hostDay=0){
        gameSeconds=(std::max)(gameSeconds,seconds);
        phone.SetGameSeconds(gameSeconds);
        // The native serial includes a timezone and intraday progress. The
        // host's displayed year/month/day owns chat dates and daily reports.
        civilDay=hostDay>0?static_cast<Tick>(hostDay):gameSeconds/86400;
    }
    voice::Routes VoiceRoutes()const{return phone.Routes(online);}
    void Open(ledger::ReceiptStore& store,const Key& world,const std::vector<Key>& roster,bool freePlay=false){
        Roster fresh;
        if(roster.empty()||roster.size()>Limit||world==Key{}||world!=store.CurrentSession())
            throw std::invalid_argument("Invalid player roster");
        fresh.session=world;fresh.players=roster;
        fresh.openMarket=freePlay;
        if(!freePlay)fresh.title=store.ReadInfluence(world);
        if(fresh.title.first&&!Displayable(fresh.title.name))throw std::invalid_argument("Invalid influence leader");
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
            views[me]=request.view;
            profiles[me]=request.profile;
            profiles[me].received=now;
            if(profiles[me].out)phone.EnterActivity(me,now);
            Observe(store,me);
            if(!profiles[me].name.empty())profiles[me].name=Username(me,profiles[me].name);
            if(profiles[me].name.empty())phone.Sync(me,false,false,now);
            if(profiles[me].influenceDate)UpdateTitle(store,me);
        }
        for(unsigned i=0;i<players.size();++i)if(profiles[i].assets){
            bool visible=false;
            for(unsigned j=0;j<players.size();++j)if(i!=j&&live[j]&&At(i,j).linked)visible=true;
            if(!visible)profiles[i].assets.reset();
        }
        const auto& view=views[me];
        std::array<unsigned,Limit> slots{};
        unsigned total=0,incoming=0;
        bool share=false;
        for(unsigned i=0;i<players.size();++i){
            const auto& p=At(me,i);
            if(view.start){
                const bool present=live[i]&&!profiles[i].name.empty();
                const bool away=!live[i]&&p.linked&&!view.onlineOnly;
                if(!present&&!away)continue;
            }
            slots[total++]=i;
            if(i==me)continue;
            if(p.from&&p.from!=me+1)++incoming;
            if(live[i]&&p.linked)share=true;
        }
        // Legacy clients rely on the page containing the caller. Compact
        // clients receive a separate call so their scroll position is stable.
        unsigned first=0;
        if(!view.start){
            const unsigned requested=phone.InCall(me)?phone.PeerSlot(me)/RosterPageSize:view.page;
            first=(std::min)(requested,(total-1)/RosterPageSize)*RosterPageSize;
        }else if(!view.board)first=ClampStart(*view.start,total);
        auto json=std::string("{\"code\":\"")+std::string(code)+"\",\"you\":"+std::to_string(me+1)+",\"rows\":[";
        // One set of eight rows per response keeps even fully escaped names
        // within the transport envelope. Ranking polls replace contact rows.
        if(!view.board)for(unsigned row=first;row<(std::min)(total,first+RosterPageSize);++row){
            if(row!=first)json+=",";
            AppendRow(json,me,slots[row],now);
        }
        json+="]";
        // Include the cursor in ordinary polls without fetching message bodies.
        if(!profiles[me].name.empty())json+=",\"chatHead\":"+std::to_string(lastPost);
        if(view.start&&!usernames[me].empty())json+=",\"username\":"+QuotedName(usernames[me]);
        if(view.start||request.op=="list")json+=",\"directory\":1";
        if(view.start||total>RosterPageSize){
            json+=",\"offset\":"+std::to_string(first)+",\"total\":"+std::to_string(total)
                +",\"incoming\":"+std::to_string(incoming)+",\"share\":"+(share?"true":"false");
        }
        if(view.start){
            json+=",\"compact\":true,\"outStatus\":1";
            if(phone.InCall(me)){
                json+=",\"call\":";
                AppendRow(json,me,phone.PeerSlot(me),now);
            }
            AppendTitle(json);
            if(view.board)AppendBoard(json,view);
            else AppendMedals(json);
        }
        if(request.after&&!profiles[me].name.empty())AppendChat(json,*request.after);
        if(json.size()+1>gameplay::actionjson::MaxBytes)return std::string(Unavailable);
        return json+"}";
    }
};
}
