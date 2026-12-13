// Exercise the exact production predicates and original/post order. No RValue
// construction, fake instance execution, hook installation or native calls.
#include "native-host-opening.hpp"
#include "build/after-load-post/production-loadpost.inc"
#include <iostream>
#include <stdexcept>
#include <type_traits>
namespace p=stonks::hostopening::loadpost;
namespace {unsigned checks=0;void Check(bool yes,const char* label){++checks;if(!yes)throw std::runtime_error(label);}}
int main(){try{
 for(const bool steam:{false,true}){
  const auto sites=steam?std::array<std::uint64_t,2>{0x99bc20,0x99bd1c}:std::array<std::uint64_t,2>{0x98e310,0x98e40c};
  for(const auto site:sites){Check(p::Site(steam,site)&&!p::Site(!steam,site),"native exact site and edition");Check(p::Eligible(steam,site,3,true,true,true,1,true,true,false)==(site==sites[0]),"only native with-control emitter eligible; no-control fallback denied");
   for(const auto other:{site-1,site+1,0ull,0x87abc8ull,0x86d5e8ull})Check(!p::Eligible(steam,other,3,true,true,true,1,true,true,false),"unrelated/creation return cannot be load completion");
   for(const int argc:{INT_MIN,-1,0,1,2,4,INT_MAX})Check(!p::Eligible(steam,site,argc,true,true,true,1,true,true,false),"exact argc3 only");
   for(unsigned mask=0;mask<7;++mask)Check(!p::Eligible(steam,site,3,(mask&1)!=0,(mask&2)!=0,(mask&4)!=0,1,true,true,false),"name and both native UNDEFINED positions mandatory");
   for(const unsigned depth:{0u,2u,3u,UINT_MAX})Check(!p::Eligible(steam,site,3,true,true,true,depth,true,true,false),"nested/unscoped invocation ignored");
   Check(!p::Eligible(steam,site,3,true,true,true,1,false,true,false),"wrong thread not observed");Check(!p::Eligible(steam,site,3,true,true,true,1,true,false,false),"unbound observer not observed");Check(!p::Eligible(steam,site,3,true,true,true,1,true,true,true),"reentrant callback cannot emit second observation");
  }
 }
 Check(p::Bindable(0,7,7,0,0,false,true,true,true),"cold engine binding allowed");Check(p::Bindable(7,7,7,0,0,false,true,true,true),"same engine thread can bind existing creation hooks");
 Check(!p::Bindable(8,7,7,0,0,false,true,true,true),"different bound thread rejected");Check(!p::Bindable(0,0,0,0,0,false,true,true,true),"zero thread rejected");Check(!p::Bindable(7,7,8,0,0,false,true,true,true),"caller wrong thread rejected");
 Check(!p::Bindable(7,7,7,1,0,false,true,true,true),"binding inside native call rejected");Check(!p::Bindable(7,7,7,0,1,false,true,true,true),"binding inside creation depth rejected");Check(!p::Bindable(7,7,7,0,0,true,true,true,true),"binding inside Gostart rejected");
 Check(!p::Bindable(7,7,7,0,0,false,false,true,true)&&!p::Bindable(7,7,7,0,0,false,true,false,true)&&!p::Bindable(7,7,7,0,0,false,true,true,false),"missing callback/engine/module rejected");
 int opaque=0,other=0;const p::Identity first{reinterpret_cast<YYTK::CInstance*>(&opaque),123,5};
 Check(p::Stable(first,first),"unchanged same actual identity eligible");auto changed=first;changed.self=reinterpret_cast<YYTK::CInstance*>(&other);Check(!p::Stable(first,changed),"pointer replacement rejected");changed=first;++changed.id;Check(!p::Stable(first,changed),"instance id changed rejected");changed=first;++changed.object;Check(!p::Stable(first,changed),"object index changed rejected");
 for(const auto invalid:{p::Identity{nullptr,123,5},p::Identity{first.self,-1,5},p::Identity{first.self,static_cast<std::int64_t>(INT32_MAX)+1,5},p::Identity{first.self,123,-1},p::Identity{first.self,123,static_cast<std::int64_t>(INT32_MAX)+1}})Check(!p::Stable(invalid,invalid),"invalid self/id/object never stable");
 const p::Lease pair{first,{reinterpret_cast<YYTK::CInstance*>(&other),456,6},0x98e310};
 Check(p::StablePair(pair,pair),"distinct unchanged cursor/controller eligible");
 auto rebound=pair;rebound.cursor=pair.controller;Check(!p::StablePair(pair,rebound),"emitter replaced by controller rejected");
 rebound=pair;rebound.controller=pair.cursor;Check(!p::StablePair(pair,rebound),"controller replaced by emitter rejected");
 rebound=pair;++rebound.controller.id;Check(!p::StablePair(pair,rebound),"controller id replacement rejected");
 rebound=pair;rebound.controller.self=nullptr;Check(!p::StablePair(pair,rebound),"destroyed controller cannot notify");
 rebound=pair;rebound.cursor.self=nullptr;Check(!p::StablePair(pair,rebound),"destroyed cursor cannot notify");
 rebound=pair;++rebound.returnRva;Check(!p::StablePair(pair,rebound),"different emitter site rejected");
 for(unsigned part=0;part<3;++part){auto alias=pair;if(part==0)alias.controller.self=alias.cursor.self;if(part==1)alias.controller.id=alias.cursor.id;if(part==2)alias.controller.object=alias.cursor.object;Check(!p::StablePair(alias,alias),"cursor/controller alias rejected");}
 unsigned lookups=0,providers=0;auto* actual=first.self;
 Check(p::ActualOrSdk(actual,[&](YYTK::CInstance*&){++lookups;return false;})==actual&&lookups==0,"actual native pointer never requires SDK active-room membership");
 Check(p::ActualOrSdk(nullptr,[&](YYTK::CInstance*& output){++lookups;output=actual;return true;})==actual&&lookups==1,"absent actual pointer uses one SDK fallback");
 try{p::ActualOrSdk(nullptr,[&](YYTK::CInstance*&){++lookups;return false;});Check(false,"failed SDK fallback must reject");}catch(int){Check(lookups==2,"SDK unavailable fails closed");}
 try{p::ActualOrSdk(nullptr,[&](YYTK::CInstance*&){++lookups;return true;});Check(false,"null SDK result must reject");}catch(int){Check(lookups==3,"successful status with null pointer rejects");}
 Check(p::CursorPointer(false,[&]{++providers;return actual;})==nullptr&&providers==0,"missing provider retains SDK fallback without invocation");
 Check(p::CursorPointer(true,[&]{++providers;return actual;})==actual&&providers==1,"trusted current cursor pointer preserved unchanged");
 try{p::CursorPointer(true,[&]()->YYTK::CInstance*{++providers;return nullptr;});Check(false,"supplied null provider must reject");}catch(int){Check(providers==2,"supplied null cannot silently fall back to SDK");}
 volatile bool providerThrows=true;try{p::CursorPointer(true,[&]()->YYTK::CInstance*{++providers;if(providerThrows)throw &opaque;return actual;});Check(false,"throwing provider must reject");}catch(int* error){Check(error==&opaque&&providers==3,"provider failure cannot invent native pointer");}
 unsigned originals=0,posts=0;int result=91;
 auto& output=p::Forward([&]()->int&{++originals;Check(posts==0,"original executes before post");return result;},[&]{++posts;Check(originals==1,"post only after original completed");});
 static_assert(std::is_same_v<decltype(output),int&>);Check(&output==&result&&originals==1&&posts==1&&result==91,"original reference/result preserved exactly once");
 const int value=p::Forward([&]{++originals;return 42;},[&]{++posts;});Check(value==42&&originals==2&&posts==2,"value result forwarding exact once");
 volatile bool shouldThrow=true;try{p::Forward([&]()->int&{++originals;if(shouldThrow)throw &opaque;return result;},[&]{++posts;});Check(false,"original exception must propagate");}catch(int* actual){Check(actual==&opaque&&originals==3&&posts==2,"same original exception forwards once without normal post");}
 bool observing=false;unsigned notifications=0;
 p::Notify(observing,[&]{++notifications;Check(observing,"callback active throughout trusted observation");p::Notify(observing,[&]{++notifications;});});Check(!observing&&notifications==1,"recursive callback rejected without second emit and lease clears");
 p::Notify(observing,[&]{++notifications;throw &opaque;});Check(!observing&&notifications==2,"callback exception swallowed and active state clears");
 auto& preserved=p::Forward([&]()->int&{++originals;return result;},[&]{p::Notify(observing,[&]{++notifications;throw &opaque;});});Check(&preserved==&result&&preserved==91&&notifications==3&&originals==4&&!observing,"throwing observer cannot replace native result or cause second original");
 std::cout<<checks<<" native after-load production predicate/order checks PASS; no hooks or native calls\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
