#include "native-save-evidence.hpp"
#include <iostream>
#include <stdexcept>

namespace se=stonks::saveevidence;
namespace {
unsigned checks=0,calls=0;Aurie::AurieModule* forwarded=nullptr;Aurie::AurieStatus response=Aurie::AURIE_SUCCESS;
Aurie::AurieStatus Original(Aurie::AurieModule* target){++calls;forwarded=target;return response;}
void Check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);++checks;std::cout<<"PASS "<<text<<'\n';}
}
int main(){try{
    auto* self=reinterpret_cast<Aurie::AurieModule*>(0x1000);
    auto* dependency=reinterpret_cast<Aurie::AurieModule*>(0x2000);
    auto* unrelated=reinterpret_cast<Aurie::AurieModule*>(0x3000);
    Check(se::detail::RouteUnmap(self,self,dependency,Original)==Aurie::AURIE_ACCESS_DENIED&&calls==0,"our protected descriptor is denied before original unload work");
    Check(se::detail::RouteUnmap(dependency,self,dependency,Original)==Aurie::AURIE_ACCESS_DENIED&&calls==0,"actual YYTK dependency is denied before interface destruction");
    for(auto result:{Aurie::AURIE_SUCCESS,Aurie::AURIE_EXTERNAL_ERROR,Aurie::AURIE_INVALID_PARAMETER}){
        calls=0;response=result;forwarded=nullptr;
        Check(se::detail::RouteUnmap(unrelated,self,dependency,Original)==result&&calls==1&&forwarded==unrelated,"unrelated module forwards exactly once and preserves actual original result");
    }
    calls=0;response=Aurie::AURIE_INVALID_PARAMETER;forwarded=self;
    Check(se::detail::RouteUnmap(nullptr,self,dependency,Original)==response&&calls==1&&forwarded==nullptr,"no-target request forwards exactly once without dereferencing a descriptor");
    calls=0;response=Aurie::AURIE_SUCCESS;
    Check(se::detail::RouteUnmap(unrelated,nullptr,nullptr,Original)==response&&calls==1&&forwarded==unrelated,"unqualified or reused descriptor identity confers no unload protection");
    calls=0;Check(se::detail::RouteUnmap(self,self,self,Original)==Aurie::AURIE_ACCESS_DENIED&&calls==0,"coincident protected identities do not double-forward");
    Check(se::NativeSaveEvidence::CheckOriginalAbortForTest(),"real Script forwarding seam rethrows identical exception once, disables capture and preserves incomplete lease while Tick reports failure");
    Check(se::NativeSaveEvidence::CheckRetainedSaveBoundaryForTest(),"retained save denial seam records all six entry families and throws without native calls");
    Check(se::NativeSaveEvidence::CheckRetiredSaveFlagScopeForTest(),"inactive retired-save scope touches no native values or engine API before attachment, off thread or for unrelated saves");
    {
        int value=42;unsigned original=0,normal=0,aborted=0;
        auto& returned=se::detail::ForwardOriginal([&]()->int&{++original;return value;},[&](int& actual){++normal;actual=43;},[&]()noexcept{++aborted;});
        Check(&returned==&value&&value==43&&original==1&&normal==1&&aborted==0,"real Script forwarding seam preserves returned reference and runs only normal post on success");
    }
    for(auto edition:{stonks::hostopening::Edition::Gog,stonks::hostopening::Edition::Steam}){
        se::NativeSaveEvidence disabled(nullptr,edition);
        Check(!disabled.Install(false,false)&&disabled.CanShutdown()&&!disabled.Evidence().processLifetimeHooks&&!disabled.WorldObservationForPersistence(),"construction and absent opt-in install no hooks, expose no persistence observation and allow shutdown");
        Check(!disabled.Install(true,true)&&disabled.CanShutdown()&&!disabled.AttachEngine(nullptr,0)&&!disabled.WorldObservationForPersistence(),"missing loader/module cannot enable instrumentation, persistence observation or native calls");
    }
    std::cout<<checks<<" native save adapter routing checks passed; no native hooks, DLL pins, engine calls or game writes.\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
