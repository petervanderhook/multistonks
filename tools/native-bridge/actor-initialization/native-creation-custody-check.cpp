#include "native-host-opening.hpp"
#include <iostream>
#include <stdexcept>

using stonks::hostopening::GenerationIdentity;
using stonks::hostopening::detail::CreationCustody;
static void Require(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
int main(){try{
    CreationCustody owner;GenerationIdentity a,b;a.world[0]=b.world[0]=1;a.player[0]=2;b.player[0]=3;
    a.incarnation=b.incarnation=1;a.creationEpoch=10;b.creationEpoch=11;
    Require(owner.Reserve(a,0x1000,0x2000,100001),"first creation reservation");
    Require(!owner.MatchesCompleted(a,0x1000,0x2000,100001),"active creation is not execution custody");
    Require(!owner.Reserve(b,0x1100,0x2100,100002),"overlapping creation must not enter");
    Require(!owner.Close(b,true)&&owner.Active(),"wrong key must not release current custody");
    Require(owner.Close(a,false),"failed creation closes its own custody");
    Require(!owner.MatchesCompleted(a,0x1000,0x2000,100001),"failed creation cannot enter continuation");
    Require(!owner.Reserve(a,0x1200,0x2200,100003),"failed generation is consumed, not replayed");
    Require(owner.Reserve(b,0x1100,0x2100,100002)&&owner.Close(b,true),"second distinct character may complete");
    Require(owner.MatchesCompleted(b,0x1100,0x2100,100002),"completed exact native identity may enter continuation");
    Require(!owner.MatchesCompleted(a,0x1100,0x2100,100002)&&!owner.MatchesCompleted(b,0x1200,0x2100,100002)
        &&!owner.MatchesCompleted(b,0x1100,0x2200,100002)&&!owner.MatchesCompleted(b,0x1100,0x2100,100003),"continuation rejects changed key/controller/Global/id");
    Require(!owner.Reserve(b,0x1300,0x2300,100004),"completed generation cannot replay");
    auto replacement=b;replacement.incarnation=2;replacement.creationEpoch=12;
    Require(!owner.Reserve(replacement,0x1100,0x2400,100002),"a consumed native controller cannot finalize another generation");
    Require(!owner.Reserve(replacement,0x1400,0x2100,100005),"a consumed owned Global cannot be reused");
    Require(owner.Reserve(replacement,0x1400,0x2400,100005)&&owner.Close(replacement,true),"replacement has independent fresh native identities");
    Require(!owner.Empty()&&!owner.Active()&&!CreationCustody::Valid({}),"history retained and zero identity rejected");
    CreationCustody constructed,finalized;auto c=replacement;c.creationEpoch=13;
    Require(constructed.Reserve(c,0x1500,0x2500,100006)&&constructed.Close(c,true),"natural constructor custody registered independently");
    Require(constructed.MatchesCompleted(c,0x1500,0x2500,100006)&&!finalized.Contains(c),"registered unfinalized character may warm up");
    Require(finalized.Reserve(c,0x1500,0x2500,100006),"one finalization attempt consumes its distinct custody");
    Require(finalized.Contains(c)&&finalized.Close(c,false)&&finalized.Contains(c),"failed finalization never reopens construction execution");
    std::cout<<"Per-creation custody flow passed: overlap, failed/completed replay, native identity reuse and replacement; no native execution.\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
