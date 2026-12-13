#include "../src/player-friends.hpp"
#include <cassert>
#include <iostream>

using namespace stonks;
using namespace stonks::friends;
struct Peer{Key identity;Tick connectionGeneration;};
int wmain(int argc,wchar_t** argv){
    assert(argc==2);
    std::filesystem::path root(argv[1]);
    assert(std::filesystem::create_directory(root));
    auto file=root/L"players.sqlite";
    Key world{9},a{1},b{2},c{3};
    std::vector<Key> players{a,b,c};
    std::vector<Peer> live{{a,7},{b,8},{c,9}};
    assert(Parse(Poll));
    assert(Parse(R"({"op":"list","kind":"friends"})"));
    auto report=Parse(R"({"kind":"friends","op":"list","name":"Mio \"A\"","amount":1234567,"negative":1})");
    auto zero=Parse(R"({"kind":"friends","op":"list","name":"Kai","amount":0,"negative":0})");
    assert(report&&zero);
    assert(Parse(R"({"kind":"friends","op":"ask","slot":2,"token":2})"));
    for(auto msg:{
        R"({"kind":"friends","op":"list","name":"bad\nline"})",
        R"({"kind":"friends","op":"list","name":"bad\u202e"})",
        R"({"kind":"friends","op":"list","name":"Mio","amount":3,"negative":2})",
        R"({"kind":"friends","op":"list","name":"Mio","amount":1000000000000001,"negative":0})",
        R"({"kind":"friends","op":"list","name":"Mio","player":2})",
        R"({"kind":"friends","op":"list","name":"Mio","start":200})",
        R"({"kind":"friends","op":"list","name":"Mio","start":0,"page":0})",
        R"({"kind":"friends","op":"list","name":"Mio","start":0,"board":0})",
        R"({"kind":"friends","op":"list","name":"Mio","start":0,"board":8})",
        R"({"kind":"friends","op":"list","name":"Mio","start":0,"board":3,"focus":1})",
        R"({"kind":"friends","op":"list","name":"Mio","start":0,"board":5,"focus":201})",
        R"({"kind":"friends","op":"list","name":"Mio","start":0,"board":5,"age":365})",
        R"({"kind":"friends","op":"list","name":"Mio","start":0,"art":10001})",
        R"({"kind":"friends","op":"list","name":"Mio","start":0,"cash":1000000000000001,"cashNeg":0})",
        R"({"kind":"friends","op":"list","name":"Mio","start":0,"cashNeg":0})",
        R"({"kind":"friends","op":"list","name":"Mio","start":0,"worth":1,"worthNeg":2})",
        R"({"kind":"friends","op":"list","name":"Mio","start":0,"worth":0})",
        R"({"kind":"friends","op":"list","name":"Mio","start":0,"board":1,"after":0})",
        R"({"kind":"friends","op":"list","name":"Mio","start":0,"cars":10001})",
        R"({"kind":"friends","op":"list","name":"Mio","start":0,"homes":"1"})",
        R"({"kind":"friends","op":"list","name":"Mio","homes":2})",
        R"({"kind":"friends","op":"list","start":0,"cars":1})",
        R"({"kind":"friends","op":"ask","slot":201,"token":2})",
        R"({"kind":"friends","op":"ask","slot":2,"token":0})",
        R"({"kind":"friends","op":"accept","slot":1,"token":2,"player":1})",
        R"({"kind":"friends","op":"ask","slot":2,"slot":1,"token":2})",
        R"({"kind":"friends","op":"assets","slot":2,"token":2})"})
        assert(!Parse(msg));
    {
        ledger::ReceiptStore store(file);
        assert(store.BeginSession(world)==ledger::ResultCode::Committed);
        for(auto p:players)assert(store.AddActor(p,"{}")==ledger::ResultCode::Committed);
        auto rev=store.WorldRevision();
        {
            Roster room;room.Open(store,world,players);
            // UTC serial has crossed into March, host calendar is still Feb 29.
            room.SetGameSeconds(29281ULL*86400+3600,29280);
            auto say=Parse(R"({"kind":"friends","op":"chat","text":"hello \"MEC\"","after":0})");
            auto read=Parse(R"({"kind":"friends","op":"list","name":"Kai","after":0})");
            assert(say&&read);
            assert(!Parse(R"({"kind":"friends","op":"chat","text":"hi","after":0,"slot":1})"));
            assert(!Parse(R"({"kind":"friends","op":"chat","text":"two\nlines","after":0})"));
            assert(!Parse(R"({"kind":"friends","op":"chat","text":"  ","after":0})"));
            assert(!Parse(R"({"kind":"friends","op":"chat","text":")"+std::string(73,'a')+R"(","after":0})"));
            auto send=[&](Tick t){return room.Reply(store,world,a,7,live,*say,t);};
            assert(send(1).find("unavailable")!=std::string::npos);
            room.Reply(store,world,a,7,live,*report,2);
            assert(send(3).find("posted")!=std::string::npos);
            assert(send(4).find("wait")!=std::string::npos);
            auto poll=[&](Tick t){return room.Reply(store,world,b,8,live,*read,t);};
            auto lines=poll(5);
            const std::string expectedLine=R"msg("id":1,"slot":1,"minute":60,"name":"Mio \"A\"","text":"hello \"MEC\"")msg";
            assert(lines.find(expectedLine)!=std::string::npos);
            assert(lines.find(R"("year":1980,"month":2,"day":29)")!=std::string::npos);
            assert(lines.find("1234567")==std::string::npos);
            read->after=1;assert(poll(6).find("hello")==std::string::npos);
            for(int i=1;i<=32;++i){
                room.Reply(store,world,a,7,live,*report,i*1000);
                say->message=std::string(72,'"');
                assert(send(i*1000+1).size()<=4096);
            }
            read->after=0;lines=poll(32002);
            assert(lines.size()<=4096&&lines.find("\"id\":2,")!=std::string::npos&&lines.find("hello")==std::string::npos);
            read->after=32;assert(poll(32003).find("\"id\":33,")!=std::string::npos);
            room.Open(store,world,players);read->after=0;assert(poll(32004).find("\"chat\":[]")!=std::string::npos);
        }
        Roster calls;calls.Open(store,world,players);
        auto command=[&](unsigned i,Request q,Tick now){
            return calls.Reply(store,world,players[i],live[i].connectionGeneration,live,q,now);
        };
        auto third=*zero;third.profile.name="Aki";
        auto refresh=[&](Tick now){command(0,*report,now);command(1,*zero,now);command(2,third,now);};
        calls.SetGameSeconds(1000000);
        refresh(100);
        auto dial=Parse(R"({"kind":"friends","op":"dial","slot":2,"token":3})");
        assert(dial&&!Parse(R"({"kind":"friends","op":"answer","slot":1,"token":4,"caller":2})"));
        auto has=[](const std::string& s,const char* sub){return s.find(sub)!=s.npos;};
        assert(has(command(0,*dial,110),R"("phone":"dialing","ticket":4,"answerDay":13,"answerSecond":49600)"));
        assert(has(command(0,*dial,111),"stale"));
        assert(has(command(1,*zero,115),R"("phone":"ringing","ticket":4,"answerDay":13,"answerSecond":49600)"));
        assert(!has(command(2,third,120),"ringing"));
        assert(has(command(2,{"dial",2,3},120),"busy"));
        assert(has(command(2,{"answer",1,3},121),"stale"));
        assert(has(command(0,{"answer",2,4},121),"stale"));
        assert(!calls.VoiceRoutes()[0].call);
        calls.SetGameSeconds(1172799); // a second before the two-day deadline
        assert(has(command(1,{"answer",1,4},122),"connected"));
        auto away=Parse(R"({"kind":"friends","op":"list","start":0,"name":"Mio","out":1})");
        assert(away&&away->profile.out&&!Parse(R"({"kind":"friends","op":"list","start":0,"name":"Mio","out":2})"));
        assert(has(command(1,*away,122),"connected")); // ongoing conversations stay up
        auto route=calls.VoiceRoutes()[0];
        assert(route.call&&route.first==live[0].connectionGeneration&&route.second==live[1].connectionGeneration);
        assert(!calls.VoiceRoutes()[1].call);
        assert(has(command(1,{"answer",1,4},123),"stale"));
        assert(has(command(0,*report,130),R"("phone":"connected","ticket":4,"answerDay":0,"answerSecond":0)"));
        assert(has(command(0,{"hangup",2,4},135),"ended"));
        assert(!calls.VoiceRoutes()[0].call);
        assert(has(command(1,{"hangup",1,4},136),"stale"));
        assert(has(command(0,{"dial",2,5},137),"busy"));
        assert(has(command(0,*report,137),R"("out":1)"));
        command(1,*zero,137);
        assert(has(command(0,{"dial",2,5},137),"wait"));
        refresh(8000);
        assert(has(command(0,{"dial",2,5},11000),"dialing"));
        calls.SetGameSeconds(1345599); // accelerated host, 48 game hours already elapsed
        for(auto t:{16000,23000})refresh(t);
        assert(has(command(1,*zero,26000),R"("answerMs":15000)"));
        for(auto t:{31000,39000})refresh(t);
        assert(has(command(1,*zero,40999),R"("answerMs":1)"));
        assert(has(command(1,{"answer",1,6},41000),"stale"));
        assert(has(command(0,{"dial",2,7},41010),"dialing"));
        assert(has(command(1,{"hangup",1,8},41011),"ended"));
        assert(has(command(1,{"dial",1,9},41012),"dialing"));
        assert(has(command(0,{"answer",2,10},41013),"connected"));
        assert(calls.VoiceRoutes()[0].call>route.call);
        for(auto t:{49000,57000,65000})refresh(t);
        calls.SetGameSeconds(2345600);
        assert(has(command(1,*zero,71013),"connected"));
        assert(has(command(1,{"hangup",1,10},71013),"ended"));
        assert(has(command(0,{"dial",2,11},71014),"dialing"));
        assert(!has(command(1,*away,71014),"ringing"));
        assert(!has(command(0,*report,71014),"dialing"));
        ++live[1].connectionGeneration;
        assert(!has(command(1,*zero,71015),"ringing"));
        assert(has(command(1,{"answer",1,12},71016),"stale"));
        --live[1].connectionGeneration;
        assert(store.WorldRevision()==rev);
        Roster r;r.Open(store,world,players);
        auto reply=[&](unsigned i,Request request,Tick now=1){
            return r.Reply(store,world,players[i],live[i].connectionGeneration,live,request,now);
        };
        assert(r.Reply(store,world,a,6,live,{"list"},0)==Unavailable);
        assert(r.Reply(store,c,a,7,live,{"list"},0)==Unavailable);
        assert(reply(0,{"ask",1,2}).find("invalid")!=std::string::npos);
        assert(reply(0,{"ask",2,2}).find("sent")!=std::string::npos);
        reply(0,*report);
        const auto pending=reply(1,*zero);
        const std::string expectedName=R"("name":"Mio \"A\"")";
        assert(pending.find(expectedName)!=std::string::npos);
        assert(pending.find("assets")==std::string::npos);
        assert(reply(1,{"ask",1,2}).find("stale")!=std::string::npos);
        assert(reply(0,{"accept",2,3}).find("stale")!=std::string::npos);
        assert(reply(2,{"list"}).find("incoming")==std::string::npos);
        assert(!store.Friends(world,a,b));
        assert(reply(1,{"accept",1,3}).find("accepted")!=std::string::npos);
        assert(reply(1,{"accept",1,3}).find("stale")!=std::string::npos);
        assert(store.Friends(world,a,b)&&!store.Friends(world,b,c));
        assert(reply(2,{"ask",1,2}).find("sent")!=std::string::npos);
        assert(reply(1,*zero,2).find("assets")==std::string::npos);
        assert(reply(0,*report,3).find(R"("assets":0)")!=std::string::npos);
        assert(reply(1,*zero,4).find(R"("assets":-1234567)")!=std::string::npos);
        const auto outsider=reply(2,{"list"},5);
        assert(outsider.find("assets")==std::string::npos&&outsider.find("1234567")==std::string::npos);
        assert(reply(1,*zero,10003).find("assets")==std::string::npos);
        r.SetGameSeconds(7*86400-1);
        assert(reply(0,*report,30000).find("incoming")!=std::string::npos);
        r.SetGameSeconds(7*86400);
        assert(reply(0,{"accept",3,3},30001).find("stale")!=std::string::npos);
        assert(reply(2,{"ask",1,4},30002).find("sent")!=std::string::npos);
        ++live[2].connectionGeneration;
        assert(reply(0,{"accept",3,5},30003).find("stale")!=std::string::npos);
        assert(!store.Friends(world,a,c));
        reply(0,*report,30004);
        live[0].connectionGeneration=17;
        assert(reply(1,*zero,30005).find("assets")==std::string::npos);
        live[0].connectionGeneration=7;
        assert(store.WorldRevision()==rev);
    }
    {
        ledger::ReceiptStore store(file);
        Roster r;r.Open(store,world,players);
        r.Reply(store,world,b,8,live,*zero,1);
        assert(r.Reply(store,world,a,7,live,*report,2).find("assets")!=std::string::npos);
        assert(r.Reply(store,world,b,8,live,{"remove",1,2},3).find("assets")==std::string::npos);
        assert(r.Reply(store,world,a,7,live,*report,4).find("assets")==std::string::npos);
        store.SetFriends(world,a,b,true);
        r.Open(store,world,players);
        live.erase(live.begin()+1);
        assert(store.Friends(world,b,a));
        assert(r.Reply(store,world,b,8,live,{"list"},1)==Unavailable);
        assert(r.Reply(store,world,a,7,live,{"list"},1).find("away")!=std::string::npos);
        assert(r.Reply(store,world,a,7,live,{"remove",2,2},1).find("removed")!=std::string::npos);
        assert(!store.Friends(world,b,a));
        live.push_back({b,88});
        assert(r.Reply(store,world,a,7,live,{"ask",2,4},2).find("sent")!=std::string::npos);
        assert(r.Reply(store,world,b,88,live,{"decline",1,5},3).find("declined")!=std::string::npos);
        assert(r.Reply(store,world,a,7,live,{"ask",2,6},4).find("wait")!=std::string::npos);
        assert(r.Reply(store,world,a,7,live,{"ask",2,6},11000).find("sent")!=std::string::npos);
        assert(r.Reply(store,world,a,7,live,{"cancel",2,7},11001).find("cancelled")!=std::string::npos);
        assert(r.Reply(store,world,b,88,live,{"accept",1,7},11002).find("stale")!=std::string::npos);
        assert(!store.Friends(world,b,a));
        store.SetFriends(world,a,b,true);
        for(unsigned slot=4;slot<=200;++slot){
            Key id{static_cast<unsigned char>(slot),1};
            players.push_back(id); live.push_back({id,slot});
            assert(store.AddActor(id,"{}")==ledger::ResultCode::Committed);
        }
        r.Open(store,world,players);
        auto lastPage=Parse(R"({"kind":"friends","op":"list","name":"Kai","page":24})");
        assert(lastPage&&!Parse(R"({"kind":"friends","op":"list","name":"Kai","page":25})"));
        for(unsigned slot=0;slot<200;++slot){
            auto reply=r.Reply(store,world,live[slot].identity,live[slot].connectionGeneration,live,*lastPage,12000);
            assert(reply.size()<4096&&reply.find(R"("offset":192,"total":200)")!=std::string::npos);
        }
        auto last=r.Reply(store,world,players.back(),200,live,*lastPage,12001);
        assert(last.find(R"("you":200)")!=std::string::npos);
        assert(r.Reply(store,world,a,7,live,{"ask",200,2},12002).find("sent")!=std::string::npos);
        assert(r.Reply(store,world,players.back(),200,live,*lastPage,12003).find(R"("incoming":1)")!=std::string::npos);
        {
            auto empty=Parse(R"({"kind":"friends","op":"list","start":0})");
            auto contacts=Parse(R"({"kind":"friends","op":"list","name":"Mio","start":0,"homes":7,"cars":0,"amount":1234567,"negative":0})");
            auto homes=Parse(R"({"kind":"friends","op":"list","name":"Kai","start":199,"board":1,"homes":3,"cars":2})");
            auto cars=Parse(R"({"kind":"friends","op":"list","name":"Kai","start":0,"board":2,"homes":3,"cars":2})");
            auto chat=Parse(R"({"kind":"friends","op":"list","name":"Mio","start":0,"after":0})");
            assert(empty&&contacts&&homes&&cars&&chat);
            auto has=[](const std::string& s,const char* sub){return s.find(sub)!=s.npos;};
            auto call=[&](unsigned slot,const Request& q,Tick now=13000){
                auto who=players.at(slot-1);
                auto peer=std::find_if(live.begin(),live.end(),[&](const auto& p){return p.identity==who;});
                assert(peer!=live.end());
                const auto s=r.Reply(store,world,who,peer->connectionGeneration,live,q,now);
                assert(s!=Unavailable&&s.size()<=4096);
                return s;
            };
            r.Open(store,world,players);
            r.SetGameSeconds(3600);
            const auto legacy=call(1,{"list"});
            assert(has(legacy,R"("directory":1)")&&!has(legacy,"compact"));
            const auto none=call(1,*empty);
            assert(has(none,R"("rows":[])")&&has(none,R"("offset":0,"total":0)")&&has(none,R"("compact":true)"));
            assert(has(call(1,*contacts),R"("offset":0,"total":1)"));
            auto sparse=call(200,*homes);
            assert(has(sparse,R"("rows":[])")&&has(sparse,R"("rankTotal":2,"rankOffset":0)"));
            assert(has(sparse,R"("leaders":[{"slot":1,"name":"Mio","count":7},{"slot":200,"name":"Kai","count":3}])"));
            assert(!has(sparse,"assets")&&!has(sparse,"1234567"));
            assert(has(call(200,*cars),R"("leaders":[{"slot":200,"name":"Kai","count":2}])"));
            assert(has(call(1,*contacts),R"("slot":200,)"));
            for(unsigned slot=3;slot<=10;++slot)call(slot,*contacts);
            auto scrolled=*contacts;
            scrolled.view.start=1;
            const auto first=call(1,scrolled);
            assert(has(first,R"("offset":1,"total":10)")&&has(first,R"("slot":3,)")&&!has(first,R"("slot":200,)"));
            assert(has(call(200,{"dial",1,3}),R"("phone":"dialing")"));
            const auto ringing=call(1,scrolled);
            assert(has(ringing,R"("offset":1,"total":10)")&&has(ringing,R"("call":{)")&&has(ringing,R"("slot":200,"phone":"ringing")"));
            const auto ranked=call(200,*homes);
            assert(has(ranked,R"("rankTotal":3,"rankOffset":0,"leaders":[{"slot":1,)"));
            assert(!has(ranked,R"("slot":200,)")&&!has(ranked,R"("slot":5,)"));
            assert(has(ranked,R"("slot":1,"phone":"dialing")")&&!has(ranked,"assets"));
            assert(has(call(1,{"hangup",200,4}),R"("code":"ended")"));
            auto tail=call(1,*homes);
            assert(!has(tail,R"("call":)"));
            // Only Contacts include offline friends. Chat is a list of online characters.
            const auto friendPeer=live[2];
            assert(friendPeer.identity==b);
            live.erase(live.begin()+2);
            assert(has(call(1,*contacts),R"("state":"away")"));
            assert(!has(call(1,*chat),R"("state":"away")"));
            live.push_back(friendPeer);
            assert(has(call(1,*contacts,23001),R"("total":1,)"));
            assert(has(call(200,*cars,23002),R"("rankTotal":1,)"));
            // Adversarially long escaped names and chat with every slot occupied.
            auto escaped=*contacts;
            escaped.profile.name=std::string(96,'"');
            for(unsigned slot=1;slot<=200;++slot)call(slot,escaped,23003);
            auto post=Request{"chat"};
            post.message=std::string(72,'\\');
            post.after=0;
            assert(has(call(1,post,23004),R"("posted")"));
            auto lastRows=*chat;
            lastRows.view.start=199;
            auto full=call(1,lastRows,23005);
            assert(has(full,R"("offset":192,"total":200)")&&has(full,R"("slot":200,)")&&has(full,R"("chat":[{"id":1,)"));
            assert(has(call(200,*homes,23006),R"("rankTotal":3,"rankOffset":0,)"));

            // Non-reporting and legacy clients cannot contribute friend-only
            // balances to the public boards. Changing start cannot expose #4.
            r.Open(store,world,players);
            const auto day=[&](int d){r.SetGameSeconds((d+1)*86400+10,d);};
            day(100);
            auto watch=Parse(R"({"kind":"friends","op":"list","name":"Viewer","start":199,"board":5,"focus":200,"age":0})");
            auto richest=Parse(R"({"kind":"friends","op":"list","name":"Aya","start":0,"board":5,"homes":4674144,"cars":2,"art":3,"winnings":5500000000,"arcade":21,"cash":7,"cashNeg":1,"worth":42,"worthNeg":0,"amount":777777,"negative":0})");
            auto poor=Parse(R"({"kind":"friends","op":"list","name":"Ben","start":0,"art":5,"cash":0,"cashNeg":0,"worth":99,"worthNeg":1})");
            assert(watch&&richest&&poor);
            call(200,*report);
            auto blank=call(3,*watch);
            assert(has(blank,R"("rankTotal":0)")&&!has(blank,"history")&&!has(blank,"focus"));
            call(200,*richest);
            richest->profile.scores[4]=43;
            call(200,*richest);
            day(102);
            richest->profile.scores[4]=0;
            call(200,*richest);
            call(4,*poor);
            auto survey=call(3,*watch);
            assert(has(survey,R"("focus":200,"day":102,"age":0,"history":[0,"",43])"));
            assert(!has(survey,"777777")&&!has(survey,"1234567"));
            assert(has(survey,R"("slot":4,"name":"Ben","count":-99)"));
            for (const auto [board,amount] : {std::pair{1,4674144LL}, {6,5500000000LL}, {7,21LL}}) {
                auto view=*watch;
                view.view={};view.view.start=0;view.view.board=board;
                assert(has(call(3,view),(std::string("\"name\":\"Aya\",\"count\":")+std::to_string(amount)).c_str()));
            }
            auto art=*watch;
            art.view={};art.view.start=0;art.view.board=3;
            assert(has(call(3,art),R"("leaders":[{"slot":4,"name":"Ben","count":5},{"slot":200,"name":"Aya","count":3}])"));
            art.view.board=4;
            assert(has(call(3,art),R"("leaders":[{"slot":4,"name":"Ben","count":0},{"slot":200,"name":"Aya","count":-7}])"));
            assert(has(call(3,*chat),R"("medals":[200,0,0,200,0,0,4,200,0,4,200,0,200,4,0,200,0,0,200,0,0])"));
            watch->view.age=1;
            assert(has(call(3,*watch),R"("age":1,"history":["",43])"));
            // Same character reconnects before the next daily observation.
            auto lastPeer=std::find_if(live.begin(),live.end(),[&](const auto& p){return p.identity==players.back();});
            assert(lastPeer!=live.end());
            ++lastPeer->connectionGeneration;
            call(200,*richest);
            assert(has(call(3,*watch),R"("age":1,"history":["",43])"));
            poor->profile.scores[4]=17;
            for(unsigned slot=4;slot<=6;++slot)call(slot,*poor);
            auto demoted=call(3,*watch);
            assert(has(demoted,R"("focus":4,"day":102,"age":0,"history":[17])")&&!has(demoted,"Aya"));
            richest->profile.name="New";
            richest->profile.scores[4]=99;
            call(200,*richest);
            assert(has(call(3,*watch),R"("age":1,"history":[])"));
            // A full chunk with worst-case numbers and names stays bounded,
            // and historical ages cannot wrap into a previous year.
            richest->profile.name=std::string(96,'"');
            richest->profile.scores[4]=-1000000000000000LL;
            for(unsigned slot=4;slot<=6;++slot)call(slot,*empty);
            for(int d=103;d<=198;++d){day(d);call(200,*richest);}
            watch->view.age=0;
            auto sample=call(3,*watch);
            auto start=sample.find(R"("history":[)");
            assert(start!=sample.npos&&std::count(sample.begin()+start,sample.end(),',')==95);
            day(467);
            watch->view.age=364;
            assert(has(call(3,*watch),R"("age":364,"history":[-1000000000000000])"));
            day(563);
            assert(has(call(3,*watch),R"("age":364,"history":[])"));
        }
        Key otherWorld{10};
        assert(store.BeginSession(otherWorld)==ledger::ResultCode::Committed);
        assert(!store.Friends(otherWorld,a,b));
        bool blocked=false;
        try{store.SetFriends(world,a,b,false);}catch(...){blocked=true;}
        assert(blocked);
    }
    {
        // Never splice two lives together, even if the player reuses a name
        // and the next poll comes after both retirement and replacement.
        ledger::ReceiptStore store(root/L"new-life.sqlite");
        Key id{99};
        assert(store.BeginSession(world)==ledger::ResultCode::Committed);
        assert(store.AddActor(a,R"({"state":"uninitialized"})")==ledger::ResultCode::Committed);
        assert(store.ConfigureOnboarding(world,{id,{1980,1,1},750000})==ledger::ResultCode::Committed);
        const auto state=[](Tick){return std::string("{}");};
        auto selection=ledger::Fingerprint("same name");
        assert(store.InitializeCharacter({world,a,id,1,0,0,selection},state).code==ledger::ResultCode::Committed);
        auto q=Parse(R"({"kind":"friends","op":"list","name":"Mio","start":0,"board":5,"worth":400,"worthNeg":0})");
        assert(q);
        Roster room;room.Open(store,world,{a});room.SetGameSeconds(29222ULL*86400,29221);
        const std::vector<Peer> only{{a,7}};
        assert(room.Reply(store,world,a,7,only,*q,1).find(R"("history":[400])")!=std::string::npos);
        assert(store.RetireCharacter({world,a,2,ledger::Fingerprint("retire")},1,1,"{}").code==ledger::ResultCode::Committed);
        assert(store.InitializeCharacter({world,a,id,3,1,2,selection},state).code==ledger::ResultCode::Committed);
        room.SetGameSeconds(29223ULL*86400,29222);
        q->profile.scores[4]=55;
        assert(room.Reply(store,world,a,7,only,*q,2).find(R"("history":[55])")!=std::string::npos);
    }
    std::cout<<"Call and friendship lifecycle, compact roster, IRC dates, podiums, and daily history passed\n";
}
