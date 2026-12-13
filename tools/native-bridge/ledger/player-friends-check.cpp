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
            Roster room;room.Open(store,world,players);room.SetGameSeconds(3600);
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
        auto route=calls.VoiceRoutes()[0];
        assert(route.call&&route.first==live[0].connectionGeneration&&route.second==live[1].connectionGeneration);
        assert(!calls.VoiceRoutes()[1].call);
        assert(has(command(1,{"answer",1,4},123),"stale"));
        assert(has(command(0,*report,130),R"("phone":"connected","ticket":4,"answerDay":0,"answerSecond":0)"));
        assert(has(command(0,{"hangup",2,4},135),"ended"));
        assert(!calls.VoiceRoutes()[0].call);
        assert(has(command(1,{"hangup",1,4},136),"stale"));
        assert(has(command(0,{"dial",2,5},137),"wait"));
        refresh(8000);
        assert(has(command(0,{"dial",2,5},11000),"dialing"));
        for(auto t:{16000,23000,31000,39000})refresh(t);
        assert(has(command(1,*zero,40999),"ringing"));
        calls.SetGameSeconds(1345599);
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
        Key otherWorld{10};
        assert(store.BeginSession(otherWorld)==ledger::ResultCode::Committed);
        assert(!store.Friends(otherWorld,a,b));
        bool blocked=false;
        try{store.SetFriends(world,a,b,false);}catch(...){blocked=true;}
        assert(blocked);
    }
    std::cout<<"Call and friendship lifecycle, scoping, stale responses, expiry and persistent pairs passed\n";
}
