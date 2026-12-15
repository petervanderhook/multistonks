#include "native-topbar.hpp"
#include <intrin.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <utility>

namespace stonks::topbar {
using namespace YYTK;using namespace Aurie;
namespace {
constexpr char HookName[]="StonksMP.Topbar.CashText";
constexpr char EventName[]="gml_Object_o_control_Draw_73";
constexpr std::array<unsigned char,16> Prologue{
    0x48,0x89,0x5c,0x24,0x10,0x4c,0x89,0x44,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41};
NativeTopbar* owner=nullptr;
PFUNC_YYGMLScript original=nullptr;
std::atomic<unsigned> activeCalls{0};
bool Memory(const void* address,std::size_t size,bool executable=false,bool runner=false){
    MEMORY_BASIC_INFORMATION p{};if(!address||!size||!VirtualQuery(address,&p,sizeof(p))
        ||p.State!=MEM_COMMIT||(p.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    const auto start=reinterpret_cast<std::uintptr_t>(address);
    const auto end=reinterpret_cast<std::uintptr_t>(p.BaseAddress)+p.RegionSize;
    if(start>end||size>end-start)return false;
    const auto access=p.Protect&255;
    if(executable&&access!=PAGE_EXECUTE&&access!=PAGE_EXECUTE_READ
        &&access!=PAGE_EXECUTE_READWRITE&&access!=PAGE_EXECUTE_WRITECOPY)return false;
    if(!executable&&access==PAGE_EXECUTE)return false;
    if(runner&&(p.Type!=MEM_IMAGE||p.AllocationBase!=GetModuleHandleW(nullptr)))return false;
    return true;
}
bool Name(const char* value,const char* expected){
    const auto size=std::strlen(expected)+1;
    return Memory(value,size)&&std::memcmp(value,expected,size)==0;
}
bool ScriptName(const char* value){return Name(value,"draw_text_scribble")||Name(value,"gml_Script_draw_text_scribble");}
bool Number(const RValue& value,double& number)noexcept{
    if(value.m_Kind!=VALUE_REAL&&value.m_Kind!=VALUE_INT32&&value.m_Kind!=VALUE_INT64)return false;
    number=value.ToDouble();return std::isfinite(number);
}
struct Patch {
    std::uint32_t rva=0;
    std::size_t size=0;
    std::array<unsigned char,6> before{},after{};
    bool applied=false;
};
std::array<Patch,4> Patches(bool steam){
    if(steam)return {{
        {0x200a62a,5,{0xe8,0x71,0xca,0x36,0x00},{0x90,0x90,0x90,0x90,0x90}},
        {0x200a737,5,{0xe8,0x64,0xc9,0x36,0x00},{0x90,0x90,0x90,0x90,0x90}},
        {0x200c011,6,{0x0f,0x84,0x24,0x04,0,0},{0xe9,0x25,0x04,0,0,0x90}},
        {0x200c56a,5,{0xe8,0x11,0x64,0x3c,0x00},{0x90,0x90,0x90,0x90,0x90}}
    }};
    return {{
        {0x200a9aa,5,{0xe8,0x41,0xed,0x36,0x00},{0x90,0x90,0x90,0x90,0x90}},
        {0x200aab7,5,{0xe8,0x34,0xec,0x36,0x00},{0x90,0x90,0x90,0x90,0x90}},
        {0x200c391,6,{0x0f,0x84,0x24,0x04,0,0},{0xe9,0x25,0x04,0,0,0x90}},
        {0x200c8ea,5,{0xe8,0xe1,0x86,0x3c,0x00},{0x90,0x90,0x90,0x90,0x90}}
    }};
}
bool Write(void* address,const unsigned char* bytes,std::size_t size,bool& protectionFailure){
    DWORD previous=0;if(!VirtualProtect(address,size,PAGE_EXECUTE_READWRITE,&previous))return false;
    std::memcpy(address,bytes,size);
    const bool flushed=FlushInstructionCache(GetCurrentProcess(),address,size)!=FALSE;
    DWORD ignored=0;bool restored=VirtualProtect(address,size,previous,&ignored)!=FALSE;
    if(!restored)restored=VirtualProtect(address,size,previous,&ignored)!=FALSE;
    if(!restored)protectionFailure=true;
    return flushed&&restored&&std::memcmp(address,bytes,size)==0;
}
__declspec(noinline) RValue& Detour(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
    void* caller=_ReturnAddress();++activeCalls;
    struct Exit{~Exit(){--activeCalls;}}exit;
    if(owner)return owner->Dispatch(caller,self,other,result,argc,args);
    // owner is established before installation and retained until checked removal.
    return original(self,other,result,argc,args);
}
}
struct NativeTopbar::Impl {
    YYTKInterface* engine=nullptr;AurieModule* module=nullptr;bool steam=false;
    Log log;DWORD thread=0;bool installed=false,owned=false,enabled=false,failed=false;
    bool protectionFailure=false;unsigned depth=0;CInstance* self=nullptr;double width=0;
    std::uint64_t shifted=0;void* source=nullptr;
    std::array<void*,3> callers{};std::array<Patch,4> patches{};
    void Say(const char* text){if(log)log(std::string("topbar ")+text);}
    bool OnThread()const noexcept{return thread&&thread==GetCurrentThreadId();}
    unsigned char* Base()const noexcept{return reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));}
    bool Matches(const Patch& p,bool after)const noexcept{
        auto* a=Base()+p.rva;return Memory(a,p.size,true,true)
            &&std::memcmp(a,(after?p.after:p.before).data(),p.size)==0;
    }
    bool Restore(){
        bool okay=true;for(std::size_t i=patches.size();i-->0;){auto& p=patches[i];if(!p.applied)continue;
            if(!Matches(p,true)){okay=false;continue;}
            const bool wrote=Write(Base()+p.rva,p.before.data(),p.size,protectionFailure);
            if(Matches(p,false))p.applied=false;
            if(!wrote||p.applied)okay=false;
        }
        if(okay)enabled=false;return okay;
    }
};
NativeTopbar::NativeTopbar(YYTKInterface* engine,AurieModule* module,bool steam,Log log)
    :impl_(std::make_unique<Impl>()){
    impl_->engine=engine;impl_->module=module;impl_->steam=steam;impl_->log=std::move(log);
    impl_->patches=Patches(steam);
}
NativeTopbar::~NativeTopbar()=default; // checked Shutdown required before unload/destruction
bool NativeTopbar::Install(){
    auto& s=*impl_;if(!s.engine||!s.module||s.failed||(owner&&owner!=this))return false;
    if(s.thread&&!s.OnThread())return false;s.thread=GetCurrentThreadId();
    if(s.installed)return true;
    for(const auto& p:s.patches)if(!s.Matches(p,false)){s.failed=true;s.Say("policy byte preflight rejected");return false;}
    // Cash shadow, cash foreground, then the Fishing Points label in
    // oPlayer Draw End. The fishing aim and prompts use other draws.
    const std::array<std::uint32_t,3> sites=s.steam
        ?std::array<std::uint32_t,3>{0x20105f1,0x20108d9,0x2331046}
        :std::array<std::uint32_t,3>{0x2010971,0x2010c59,0x2333696};
    const auto scribble=s.steam?0x6d8710:0x6d9030;
    for(std::size_t i=0;i<sites.size();++i){auto* a=s.Base()+sites[i];
        if(!Memory(a,5,true,true)||a[0]!=0xe8){s.failed=true;s.Say("text call missing");return false;}
        std::int32_t displacement;
        std::memcpy(&displacement,a+1,sizeof(displacement));
        if(static_cast<std::int64_t>(sites[i])+5+displacement!=scribble){
            s.failed=true;s.Say("text caller fingerprint rejected");return false;
        }
        s.callers[i]=a+5;
    }
    void* pointer=nullptr;
    if(!AurieSuccess(s.engine->GetNamedRoutinePointer("gml_Script_draw_text_scribble",&pointer))||!Memory(pointer,sizeof(CScript))){s.failed=true;s.Say("cash script resolution rejected");return false;}
    auto* script=static_cast<CScript*>(pointer);
    if(!ScriptName(script->m_Name)||!Memory(script->m_Functions,sizeof(YYGMLFuncs))
        ||!ScriptName(script->m_Functions->m_Name)){s.failed=true;s.Say("cash script identity rejected");return false;}
    s.source=reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction);
    if(s.source!=s.Base()+scribble
        ||!Memory(s.source,Prologue.size(),true,true)||std::memcmp(s.source,Prologue.data(),Prologue.size())
        ||MmHookExists(s.module,HookName)!=AURIE_OBJECT_NOT_FOUND){s.failed=true;s.Say("cash entry fingerprint/ownership rejected");return false;}
    owner=this;void* trampoline=nullptr;
    const auto status=MmCreateHook(s.module,HookName,s.source,reinterpret_cast<void*>(Detour),&trampoline);
    const auto exists=MmHookExists(s.module,HookName);s.owned=AurieSuccess(status)||AurieSuccess(exists);
    if(!trampoline&&s.owned)trampoline=MmGetHookTrampoline(s.module,HookName);
    const bool valid=Memory(trampoline,1,true)&&trampoline!=s.source&&trampoline!=reinterpret_cast<void*>(Detour)
        &&MmGetHookTrampoline(s.module,HookName)==trampoline;
    if(valid)original=reinterpret_cast<PFUNC_YYGMLScript>(trampoline);
    if(!AurieSuccess(status)||!AurieSuccess(exists)||!valid){
        s.failed=true;s.Say("cash hook installation failed");
        if(!Shutdown()&&s.owned){MmDisableHook(s.module,HookName);
            if(std::memcmp(s.source,Prologue.data(),Prologue.size())&&!valid)RaiseFailFastException(nullptr,nullptr,0);
        }return false;
    }
    s.installed=true;s.Say("installed; policy disabled until Apply and trusted draw scope");return true;
}
bool NativeTopbar::Apply(bool enable){
    auto& s=*impl_;if(!s.OnThread()||s.depth||activeCalls.load()||!s.installed||s.protectionFailure)return false;
    if(!enable){const bool okay=s.Restore();if(!okay){s.failed=true;s.Say("policy restore failed; retain module");}return okay;}
    if(s.failed)return false;if(s.enabled)return true;
    for(const auto& p:s.patches)if(p.applied||!s.Matches(p,false)){s.failed=true;s.Say("policy enable preflight rejected");return false;}
    for(auto& p:s.patches){const bool okay=Write(s.Base()+p.rva,p.after.data(),p.size,s.protectionFailure);
        p.applied=s.Matches(p,true);
        if(!okay||!p.applied){s.failed=true;const bool restored=s.Restore();
            s.Say(restored?"policy apply rejected; all bytes rolled back":"policy rollback failed; retain module");return false;}
    }
    s.enabled=true;s.Say("enabled: brand/wrench hidden; cash offset=18");return true;
}
bool NativeTopbar::BeginDraw(const char* eventName,CInstance* self,bool activeMultiplayer){
    auto& s=*impl_;
    if(!activeMultiplayer||!Ready()||!s.OnThread()||s.depth||!self||!Name(eventName,EventName))return false;
    RValue width;double number=0;
    if(!AurieSuccess(s.engine->GetBuiltin("room_width",self,NULL_INDEX,width))||!Number(width,number)
        ||number<200||number>100000)return false;
    s.width=number;s.self=self;s.depth=1;return true;
}
void NativeTopbar::EndDraw()noexcept{auto& s=*impl_;if(s.OnThread()){s.depth=0;s.self=nullptr;s.width=0;}}
bool NativeTopbar::Ready()const noexcept{const auto& s=*impl_;return s.installed&&s.enabled&&!s.failed&&!s.protectionFailure;}
std::uint64_t NativeTopbar::ShiftedCalls()const noexcept{return impl_->shifted;}
RValue& NativeTopbar::Dispatch(void* caller,CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
    auto& s=*impl_;const bool shadow=caller==s.callers[0],main=caller==s.callers[1];
    double x=0,y=0;
    // The label follows the camera, so a larger board inset alone cannot
    // move it. Offset only its Y argument, retaining the native text and style.
    if(caller==s.callers[2]&&Ready()&&s.OnThread()&&argc==4&&args&&args[0]&&args[1]
        &&args[2]&&args[3]&&args[2]->m_Kind==VALUE_STRING&&Number(*args[1],y)){
        RValue belowBar(y+15.0);
        std::array<RValue*,4> copy{args[0],&belowBar,args[2],args[3]};
        return original(self,other,result,argc,copy.data());
    }
    if(s.installed&&s.enabled&&!s.failed&&s.depth==1&&s.OnThread()&&s.self==self&&(shadow||main)
        &&argc==4&&args&&args[0]&&args[1]&&args[2]&&args[3]
        &&Number(*args[0],x)&&Number(*args[1],y)&&std::abs(y)<100000
        &&args[2]->m_Kind==VALUE_STRING&&args[3]->m_Kind==VALUE_UNDEFINED
        &&std::abs(x-(s.width/2-(shadow?70.0:69.0)))<1e-6){
        RValue shifted(x+18.0);std::array<RValue*,4> copy{&shifted,args[1],args[2],args[3]};
        ++s.shifted;return original(self,other,result,argc,copy.data());
    }
    return original(self,other,result,argc,args);
}
bool NativeTopbar::CanShutdown()const noexcept{
    const auto& s=*impl_;if(activeCalls.load()||s.depth||s.protectionFailure||(s.thread&&!s.OnThread()))return false;
    for(const auto& p:s.patches)if(p.applied&&!s.Matches(p,true))return false;
    if(s.owned&&MmGetHookTrampoline(s.module,HookName)!=reinterpret_cast<void*>(original))return false;
    return true;
}
bool NativeTopbar::Shutdown(){
    auto& s=*impl_;if(!CanShutdown()||!s.Restore())return false;
    if(s.owned){const auto status=MmRemoveHook(s.module,HookName);
        if((status!=AURIE_SUCCESS&&status!=AURIE_OBJECT_NOT_FOUND)
            ||MmHookExists(s.module,HookName)!=AURIE_OBJECT_NOT_FOUND)return false;}
    s.installed=s.owned=s.enabled=false;s.self=nullptr;s.width=0;
    if(owner==this){owner=nullptr;original=nullptr;}return true;
}
}
