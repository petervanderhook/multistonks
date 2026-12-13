#include "host-creation-hooks.hpp"
#include <array>
#include <atomic>
#include <cstring>
#include <string>

namespace stonks::titlemenu {
using namespace YYTK;using namespace Aurie;
namespace {
struct Hook{void* source=nullptr;void* trampoline=nullptr;bool owned=false;const char* id;};
std::array<Hook,2> hooks{{{nullptr,nullptr,false,"StonksMP.HostCreation.Assign"},
    {nullptr,nullptr,false,"StonksMP.HostCreation.Continue"}}};
std::atomic<unsigned> calls{0};NativeHostCreation* owner=nullptr;void* slotGuardOwner=nullptr;
struct CallScope{CallScope(){++calls;}~CallScope(){--calls;}};
bool Memory(const void* pointer,std::size_t size,bool execute=false){MEMORY_BASIC_INFORMATION region{};
    if(!pointer||!VirtualQuery(pointer,&region,sizeof(region))||region.State!=MEM_COMMIT
        ||(region.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    const auto start=reinterpret_cast<std::uintptr_t>(pointer),base=reinterpret_cast<std::uintptr_t>(region.BaseAddress);
    if(start<base||start-base>region.RegionSize||size>region.RegionSize-(start-base))return false;
    const auto access=region.Protect&255;
    return !execute||access==PAGE_EXECUTE||access==PAGE_EXECUTE_READ||access==PAGE_EXECUTE_READWRITE||access==PAGE_EXECUTE_WRITECOPY;
}
bool Name(const char* pointer,const char* value){const auto n=std::strlen(value)+1;return Memory(pointer,n)&&!std::memcmp(pointer,value,n);}
bool ScriptName(const char* pointer,const char* value){return Name(pointer,value)||Name(pointer,(std::string("gml_Script_")+value).c_str());}
RValue& Deny(RValue& result){result=RValue();return result;}
RValue& Assignment(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
    CallScope scope;
    if(owner&&!owner->BeforeAssignment(self,argc,args))return Deny(result);
    const auto original=reinterpret_cast<PFUNC_YYGMLScript>(hooks[0].trampoline);
    auto& returned=original(self,other,result,argc,args); // exactly once
    if(owner)owner->AfterAssignment();return returned;
}
RValue& Continue(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
    CallScope scope;
    if(owner&&!owner->AllowPickerContinue(self,argc))return Deny(result);
    const auto original=reinterpret_cast<PFUNC_YYGMLScript>(hooks[1].trampoline);
    auto& returned=original(self,other,result,argc,args); // exactly once
    if(owner)owner->AfterPickerContinue();return returned;
}
constexpr std::array<std::array<unsigned char,16>,2> prologues{{
    {{0x44,0x89,0x4c,0x24,0x20,0x4c,0x89,0x44,0x24,0x18,0x48,0x89,0x54,0x24,0x10,0x55}},
    {{0x48,0x89,0x54,0x24,0x10,0x48,0x89,0x4c,0x24,0x08,0x55,0x53,0x56,0x57,0x41,0x56}}}};
}
struct HostCreationSlotGuards::Impl{
    YYTKInterface* engine;AurieModule* module;bool steam;DWORD thread;NativeHostCreation* creation;
    bool ready=false,failed=false;
};
HostCreationSlotGuards::HostCreationSlotGuards(YYTKInterface* e,AurieModule* m,bool steam,DWORD thread,NativeHostCreation& creation)
    :impl_(std::make_unique<Impl>(Impl{e,m,steam,thread,&creation})){}
HostCreationSlotGuards::~HostCreationSlotGuards()=default;
bool HostCreationSlotGuards::Install(){
    auto& s=*impl_;if(s.ready)return true;
    if(s.failed||!s.engine||!s.module||!s.thread||GetCurrentThreadId()!=s.thread
        ||(slotGuardOwner&&slotGuardOwner!=this))return false;
    try{
        constexpr const char* names[]{"savedb_assign_slot_for_new_game","_slot_picker_start_game"};
        constexpr std::uintptr_t steamRva[]{0xce02b0,0xce08b0},gogRva[]{0xce0630,0xce0c30};
        const auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
        for(std::size_t i=0;i<hooks.size();++i){auto& hook=hooks[i];
            if(MmHookExists(s.module,hook.id)!=AURIE_OBJECT_NOT_FOUND)throw 1;
            void* pointer=nullptr;const auto full=std::string("gml_Script_")+names[i];
            if(!AurieSuccess(s.engine->GetNamedRoutinePointer(full.c_str(),&pointer))||!Memory(pointer,sizeof(CScript)))throw 1;
            const auto* script=static_cast<CScript*>(pointer);
            if(!ScriptName(script->m_Name,names[i])||!Memory(script->m_Functions,sizeof(YYGMLFuncs))
                ||!ScriptName(script->m_Functions->m_Name,names[i]))throw 1;
            hook.source=reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction);
            if(hook.source!=base+(s.steam?steamRva[i]:gogRva[i])||!Memory(hook.source,16,true)
                ||std::memcmp(hook.source,prologues[i].data(),16))throw 1;
        }
        slotGuardOwner=this;owner=s.creation;
        const std::array<void*,2> destinations{reinterpret_cast<void*>(Assignment),reinterpret_cast<void*>(Continue)};
        for(std::size_t i=0;i<hooks.size();++i){auto& hook=hooks[i];void* trampoline=nullptr;
            const auto status=MmCreateHook(s.module,hook.id,hook.source,destinations[i],&trampoline);
            const auto exists=MmHookExists(s.module,hook.id);hook.owned=AurieSuccess(status)||AurieSuccess(exists);
            if(!trampoline&&hook.owned)trampoline=MmGetHookTrampoline(s.module,hook.id);
            const auto valid=Memory(trampoline,1,true)&&trampoline!=hook.source&&trampoline!=destinations[i]
                &&MmGetHookTrampoline(s.module,hook.id)==trampoline;
            if(valid)hook.trampoline=trampoline;
            if(!AurieSuccess(status)||!AurieSuccess(exists)||!valid)throw 1;
        }
        s.ready=true;return true;
    }catch(...){
        s.failed=true;
        if(!Shutdown())for(std::size_t i=0;i<hooks.size();++i){auto& hook=hooks[i];if(!hook.owned)continue;
            MmDisableHook(s.module,hook.id);
            if(Memory(hook.source,16)&&!std::memcmp(hook.source,prologues[i].data(),16))continue;
            // No safe pass-through exists if a live detour lacks a valid
            // trampoline and owned removal/disable both failed.
            if(!hook.trampoline)RaiseFailFastException(nullptr,nullptr,0);
        }
        return false;
    }
}
bool HostCreationSlotGuards::Ready()const noexcept{return impl_->ready;}
bool HostCreationSlotGuards::CanShutdown()const noexcept{return !calls.load()&&GetCurrentThreadId()==impl_->thread
    &&!impl_->creation->OwnsContinuation();}
bool HostCreationSlotGuards::Shutdown(){
    auto& s=*impl_;if(!CanShutdown())return false;bool success=true;
    for(std::size_t i=hooks.size();i-->0;){auto& hook=hooks[i];if(!hook.owned)continue;
        const auto status=MmRemoveHook(s.module,hook.id);
        if((status!=AURIE_SUCCESS&&status!=AURIE_OBJECT_NOT_FOUND)||MmHookExists(s.module,hook.id)!=AURIE_OBJECT_NOT_FOUND)success=false;
        else{hook.owned=false;hook.trampoline=nullptr;}
    }
    s.ready=false;if(success&&slotGuardOwner==this){slotGuardOwner=nullptr;owner=nullptr;}return success;
}
}
