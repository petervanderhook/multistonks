#include "native-multiplayer-load-guard.hpp"
#include <cassert>
#include <iostream>
#include <stdexcept>

int main(){using stonks::clientcharacter::detail::ForwardNativeLoad;unsigned tests=0;
 auto check=[&](bool v){if(!v)throw std::runtime_error("native load forwarding check");++tests;};
 int originalCalls=0,blockedCalls=0,native=7,denied=3;
 auto original=[&]()->int&{++originalCalls;return native;};auto rejected=[&]()->int&{++blockedCalls;return denied;};
 auto& first=ForwardNativeLoad(true,original,rejected);check(&first==&native);check(originalCalls==1&&blockedCalls==0);
 auto& second=ForwardNativeLoad(false,original,rejected);check(&second==&denied);check(originalCalls==1&&blockedCalls==1);
 const auto* marker=&native;int caught=0;
 try{ForwardNativeLoad(true,[&]()->int&{++originalCalls;throw marker;},rejected);}catch(const int* p){check(p==marker);++caught;}
 check(caught==1&&originalCalls==2&&blockedCalls==1);
 try{ForwardNativeLoad(false,original,[&]()->int&{++blockedCalls;throw marker;});}catch(const int* p){check(p==marker);++caught;}
 check(caught==2&&originalCalls==2&&blockedCalls==2);
 for(unsigned i=0;i<10;++i)ForwardNativeLoad(false,original,rejected);
 check(originalCalls==2&&blockedCalls==12);
 using stonks::clientcharacter::detail::ObservePermittedLoad;using stonks::clientcharacter::detail::ForwardNativeLoadObserved;
 for(unsigned mask=0;mask<32;++mask){const bool mp=(mask&1)!=0,allowed=(mask&2)!=0,onThread=(mask&4)!=0,path=(mask&8)!=0,observer=(mask&16)!=0;
  for(const unsigned depth:{0u,1u,2u,UINT_MAX})check(ObservePermittedLoad(mp,allowed,onThread,depth,path,observer)==(mask==31&&depth==1));}
 unsigned normal=0,aborted=0;bool postRan=false;
 auto& observed=ForwardNativeLoadObserved(true,true,[&]()->int&{++originalCalls;check(!postRan);return native;},rejected,[&](bool returned){postRan=true;check(returned&&originalCalls==3);++normal;});
 check(&observed==&native&&native==7&&originalCalls==3&&normal==1&&aborted==0);
 auto& sp=ForwardNativeLoadObserved(true,false,original,rejected,[&](bool returned){returned?++normal:++aborted;});check(&sp==&native&&originalCalls==4&&normal==1&&aborted==0);
 auto& blocked=ForwardNativeLoadObserved(false,true,original,rejected,[&](bool returned){returned?++normal:++aborted;});check(&blocked==&denied&&originalCalls==4&&blockedCalls==13&&normal==1&&aborted==0);
 volatile bool throwOriginal=true;
 try{ForwardNativeLoadObserved(true,true,[&]()->int&{++originalCalls;if(throwOriginal)throw marker;return native;},rejected,[&](bool returned){check(!returned);++aborted;});}catch(const int* actual){check(actual==marker);++caught;}
 check(originalCalls==5&&aborted==1&&normal==1&&caught==3);
 auto& same=ForwardNativeLoadObserved(true,true,original,rejected,[&](bool returned){check(returned);++normal;throw marker;});check(&same==&native&&same==7&&originalCalls==6&&normal==2);
 try{ForwardNativeLoadObserved(true,true,[&]()->int&{++originalCalls;if(throwOriginal)throw marker;return native;},rejected,[&](bool returned){check(!returned);++aborted;throw &denied;});}catch(const int* actual){check(actual==marker);++caught;}
 check(originalCalls==7&&aborted==2&&normal==2&&caught==4);
 unsigned nestedNotifications=0;
 ForwardNativeLoadObserved(true,true,original,rejected,[&](bool returned){check(returned);++nestedNotifications;
  // The actual dispatch retains calls depth1 through the observer. A nested
  // MP request has depth2 and never enters the permission/original path.
  const bool nested=ObservePermittedLoad(true,false,true,2,true,true);
  ForwardNativeLoadObserved(false,nested,original,rejected,[&](bool){++nestedNotifications;});
 });check(nestedNotifications==1&&originalCalls==8&&blockedCalls==14);
 std::cout<<tests<<" native-load forwarding/identity/exception checks PASS; no engine or native load invoked\n";
}
