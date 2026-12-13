#include "native-toolbar-command.hpp"
#include "../options/options-clock.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

namespace stonks::toolbar {
using namespace YYTK;using namespace Aurie;
namespace {
constexpr char HookId[]="StonksMP.Toolbar.KeyboardPressed";
constexpr char ConflictId[]="StonksMP.Options.Input.1";
constexpr char EventName[]="gml_Object_o_control_Step_2";
constexpr char Mailbox[]="stonks_mp_toolbar_command";
constexpr std::array<unsigned char,16> BuiltinPrologue{
    0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x33};
constexpr std::array<unsigned char,16> EndStepPrologue{
    0x48,0x89,0x54,0x24,0x10,0x48,0x89,0x4c,0x24,0x08,0x55,0x53,0x56,0x57,0x41,0x54};
NativeToolbarCommand* owner=nullptr;
TRoutine original=nullptr;
std::atomic<unsigned> calls{0};
struct Lease{Lease(){++calls;}~Lease(){--calls;}};
bool Memory(const void* address,std::size_t size,bool executable=false,bool runner=false){
    MEMORY_BASIC_INFORMATION p{};
    if(!address||!size||!VirtualQuery(address,&p,sizeof(p))||p.State!=MEM_COMMIT||(p.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    const auto start=reinterpret_cast<std::uintptr_t>(address),end=reinterpret_cast<std::uintptr_t>(p.BaseAddress)+p.RegionSize;
    if(start>end||size>end-start)return false;const auto access=p.Protect&255;
    if(executable&&access!=PAGE_EXECUTE&&access!=PAGE_EXECUTE_READ&&access!=PAGE_EXECUTE_READWRITE&&access!=PAGE_EXECUTE_WRITECOPY)return false;
    if(!executable&&access==PAGE_EXECUTE)return false;
    return !runner||(p.Type==MEM_IMAGE&&p.AllocationBase==GetModuleHandleW(nullptr));
}
bool Name(const char* value,const char* expected){const auto n=std::strlen(expected)+1;return Memory(value,n)&&std::memcmp(value,expected,n)==0;}
bool Numeric(const RValue& value){return value.m_Kind==VALUE_REAL||value.m_Kind==VALUE_INT32||value.m_Kind==VALUE_INT64;}
std::int64_t Id(const RValue& value){
    if(value.m_Kind==VALUE_REF){const auto id=value.ToInt64();if(id>=0&&id<=std::numeric_limits<int>::max())return id;throw 1;}
    if(!Numeric(value))throw 1;const auto id=value.ToDouble();
    if(!std::isfinite(id)||id<0||id>std::numeric_limits<int>::max()||std::floor(id)!=id)throw 1;return static_cast<std::int64_t>(id);
}
void Query(RValue& result,CInstance* self,CInstance* other,int argc,RValue args[]){
    Lease lease;
    if(owner&&owner->Override(self,argc,args)){result=RValue(1.0);return;}
    if(original)original(result,self,other,argc,args);else result=RValue(0.0);
}
struct Profile {
    std::uint32_t builtin,stepStart,stepEnd,dispatcher;
    std::array<std::uint32_t,7> returns,constants;
};
Profile Pinned(bool steam){
    if(steam)return {0x23f7390,0x1cb0120,0x1cbf571,0x23770a0,
        {0x1cb1894,0x1cb1a8f,0x1cb1c80,0x1cb1e71,0x1cb2083,0x1cb2274,0x1cb26a1},
        {0x3541000,0x3541010,0x3540f30,0x3540f80,0x3540f00,0x3540fb0,0x3540e20}};
    return {0x23f99e0,0x1cb04a0,0x1cbf8f1,0x23796f0,
        {0x1cb1c14,0x1cb1e0f,0x1cb2000,0x1cb21f1,0x1cb2403,0x1cb25f4,0x1cb2a21},
        {0x3544ee0,0x3544de0,0x3544e30,0x3544f10,0x3544f20,0x3544ff0,0x3544ef0}};
}
}
struct NativeToolbarCommand::Impl {
    YYTKInterface* engine=nullptr;AurieModule* module=nullptr;bool steam=false;Log log;
    stonks::options::OptionsClock* sharedInput=nullptr;bool shared=false;
    Profile profile{};DWORD thread=0;bool installed=false,owned=false,failed=false,scope=false,delivered=false;
    NativeToolbarCommand* bindingOwner=nullptr;
    CInstance* controller=nullptr;unsigned command=0;void* source=nullptr;
    std::string beforeChoice,beforeTab;
    unsigned char* Base()const noexcept{return reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));}
    void Say(const char* text)noexcept{try{if(log)log(std::string("toolbar_command ")+text);}catch(...) {}}
    bool OnThread()const noexcept{return thread&&GetCurrentThreadId()==thread;}
    std::string NumericField(CInstance* instance,const char* name){
        RValue* value=nullptr;
        if(!instance||!AurieSuccess(engine->GetInstanceMember(RValue(instance),name,value))||!value||!Numeric(*value))return "unavailable";
        const auto number=value->ToDouble();return std::isfinite(number)?std::to_string(number):"nonfinite";
    }
    std::string Tab(){CInstance* global=nullptr;return AurieSuccess(engine->GetGlobalInstance(&global))?NumericField(global,"vybrano"):"unavailable";}
    bool SameController(CInstance* self){
        if(!self)return false;RValue actual;
        if(!AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,actual)))return false;
        auto object=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        auto count=engine->CallBuiltin("instance_number",{object});if(!Numeric(count)||count.ToDouble()!=1)return false;
        auto live=engine->CallBuiltin("instance_find",{object,RValue(0)});
        if(!engine->CallBuiltin("instance_exists",{live}).ToBoolean())return false;
        auto liveId=engine->CallBuiltin("variable_instance_get",{live,RValue("id")});
        return Id(actual)==Id(liveId);
    }
    unsigned Take(){
        if(!engine->CallBuiltin("variable_global_exists",{RValue(Mailbox)}).ToBoolean())return 0;
        const auto value=engine->CallBuiltin("variable_global_get",{RValue(Mailbox)});
        engine->CallBuiltin("variable_global_set",{RValue(Mailbox),RValue(0.0)});
        if(!Numeric(value))return 0;const auto number=value.ToDouble();
        if(!std::isfinite(number)||number<1||number>7||std::floor(number)!=number)return 0;
        return static_cast<unsigned>(number);
    }
    bool VerifySites(){
        auto base=Base();
        // Each allowed native standard-number key path calls the same pinned
        // builtin dispatcher. The full .text guard supplied by root proves the
        // intervening argument wiring; these checks additionally bind its E8
        // ownership and exact double key literals at runtime.
        for(std::size_t i=0;i<profile.returns.size();++i){auto call=base+profile.returns[i]-5;
            if(!Memory(call,5,true,true)||call[0]!=0xe8)return false;std::int32_t displacement=0;std::memcpy(&displacement,call+1,4);
            if(call+5+displacement!=base+profile.dispatcher)return false;
            auto literal=base+profile.constants[i];double value=0;
            if(!Memory(literal,sizeof(value),false,true))return false;std::memcpy(&value,literal,sizeof(value));if(value!=49.0+i)return false;
        }
        return Memory(base+profile.stepStart,EndStepPrologue.size(),true,true)
            &&std::memcmp(base+profile.stepStart,EndStepPrologue.data(),EndStepPrologue.size())==0
            &&Memory(base+profile.stepEnd-1,1,true,true);
    }
    bool Install(NativeToolbarCommand* adapter){
        if(installed)return true;if(failed||(owner&&owner!=adapter))return false;
        if(sharedInput){
            void* pointer=nullptr;
            if(!AurieSuccess(engine->GetNamedRoutinePointer("keyboard_check_pressed",&pointer))||pointer!=Base()+profile.builtin
                ||!VerifySites()||(!sharedInput->HooksReady()&&(!Memory(pointer,BuiltinPrologue.size(),true,true)
                    ||std::memcmp(pointer,BuiltinPrologue.data(),BuiltinPrologue.size())!=0))
                ||!sharedInput->SetPressedKeyOverride(pointer,[adapter](CInstance* self,int argc,RValue* args){Lease lease;return adapter->Override(self,argc,args);})){failed=true;Say("shared_keyboard_adapter_rejected");return false;}
            source=pointer;shared=installed=true;Say("shared_options_keyboard_adapter_ready");return true;
        }
        if(MmHookExists(module,ConflictId)!=AURIE_OBJECT_NOT_FOUND){Say("conflicting_options_input_hook");return false;}
        void* pointer=nullptr;int index=-1;
        if(!AurieSuccess(engine->GetNamedRoutineIndex("keyboard_check_pressed",&index))||index<0||index>=100000
            ||!AurieSuccess(engine->GetNamedRoutinePointer("keyboard_check_pressed",&pointer))||pointer!=Base()+profile.builtin
            ||!Memory(pointer,BuiltinPrologue.size(),true,true)||std::memcmp(pointer,BuiltinPrologue.data(),BuiltinPrologue.size())!=0
            ||!VerifySites()||MmHookExists(module,HookId)!=AURIE_OBJECT_NOT_FOUND){failed=true;Say("pinned_builtin_or_callsite_rejected");return false;}
        source=pointer;bindingOwner=adapter;owner=adapter;void* trampoline=nullptr;
        const auto status=MmCreateHook(module,HookId,source,reinterpret_cast<void*>(Query),&trampoline);
        const auto present=MmHookExists(module,HookId);owned=AurieSuccess(status)||AurieSuccess(present);
        if(!trampoline&&owned)trampoline=MmGetHookTrampoline(module,HookId);
        const bool valid=Memory(trampoline,1,true)&&trampoline!=source&&trampoline!=reinterpret_cast<void*>(Query)
            &&MmGetHookTrampoline(module,HookId)==trampoline;
        if(valid)original=reinterpret_cast<TRoutine>(trampoline);
        if(!AurieSuccess(status)||!AurieSuccess(present)||!valid){failed=true;Say("builtin_hook_install_failed");Remove();return false;}
        installed=true;Say("scoped_native_numbered_key_adapter_ready");return true;
    }
    bool Remove(){
        if(shared){if(!sharedInput||!sharedInput->ClearPressedKeyOverride(source))return false;shared=installed=false;return true;}
        if(owned){const auto status=MmRemoveHook(module,HookId),present=MmHookExists(module,HookId);
            if((status!=AURIE_SUCCESS&&status!=AURIE_OBJECT_NOT_FOUND)||present!=AURIE_OBJECT_NOT_FOUND)return false;owned=false;}
        installed=false;if(owner==bindingOwner){owner=nullptr;original=nullptr;}return true;
    }
    bool DirectNativeKeyCaller(){
        // The builtin is invoked by the generic runner dispatcher. Walk only a
        // small bounded stack and require the FIRST frame within this exact
        // EndStep to be the pinned call return for this command. A helper's
        // unrelated key query has a different EndStep return and passes through.
        std::array<void*,16> stack{};const auto count=RtlCaptureStackBackTrace(0,static_cast<ULONG>(stack.size()),stack.data(),nullptr);
        const auto base=reinterpret_cast<std::uintptr_t>(Base());
        for(USHORT i=0;i<count;++i){const auto address=reinterpret_cast<std::uintptr_t>(stack[i]);
            if(address>=base+profile.stepStart&&address<base+profile.stepEnd)
                return address==base+profile.returns[command-1];}
        return false;
    }
};
NativeToolbarCommand::NativeToolbarCommand(YYTKInterface* engine,AurieModule* module,bool steam,stonks::options::OptionsClock* sharedInput,Log log):impl_(std::make_unique<Impl>()){
    impl_->engine=engine;impl_->module=module;impl_->steam=steam;impl_->profile=Pinned(steam);impl_->sharedInput=sharedInput;impl_->log=std::move(log);
}
NativeToolbarCommand::~NativeToolbarCommand()=default;
bool NativeToolbarCommand::BeginEndStep(const char* eventName,CInstance* self,bool active){auto& s=*impl_;
    if(!s.engine||!s.module||!Name(eventName,EventName))return false;
    if(!s.thread)s.thread=GetCurrentThreadId();if(!s.OnThread())return false;
    if(s.scope){s.command=0;s.Say("nested_endstep_command_cancelled");return false;}
    try{const auto command=s.Take();if(!active||!command)return false;
        if(!s.SameController(self)||!s.Install(this)||(!s.shared&&MmHookExists(s.module,ConflictId)!=AURIE_OBJECT_NOT_FOUND)){s.Say("ui_command_not_armed");return false;}
        s.beforeChoice=s.NumericField(self,"vybr");s.beforeTab=s.Tab();
        s.controller=self;s.command=command;s.delivered=false;s.scope=true;return true;
    }catch(...){s.Say("ui_command_validation_rejected");return false;}
}
void NativeToolbarCommand::EndEndStep()noexcept{auto& s=*impl_;if(!s.OnThread()||!s.scope)return;
    try{s.Say(("native_result command="+std::to_string(s.command)+" choice_before="+s.beforeChoice
        +" choice_after="+s.NumericField(s.controller,"vybr")+" tab_before="+s.beforeTab+" tab_after="+s.Tab()).c_str());}catch(...){}
    const bool delivered=s.delivered;s.scope=false;s.command=0;s.controller=nullptr;s.delivered=false;
    s.Say(delivered?"native_numbered_key_delivered":"native_numbered_key_not_reached");
}
bool NativeToolbarCommand::Override(CInstance* self,int argc,RValue* args){auto& s=*impl_;
    if(!s.OnThread()||!s.scope||s.delivered||s.failed||!s.installed||self!=s.controller||!s.command||s.command>7
        ||argc!=1||!Memory(args,sizeof(RValue))||!Numeric(args[0]))return false;
    try{const auto key=args[0].ToDouble();
        if(!std::isfinite(key)||key!=48.0+s.command
            ||(s.shared?!s.sharedInput->PressedKeyOverrideReady(s.source):MmHookExists(s.module,ConflictId)!=AURIE_OBJECT_NOT_FOUND)||!s.DirectNativeKeyCaller())return false;
        s.delivered=true;return true;
    }catch(...){return false;}
}
bool NativeToolbarCommand::CanShutdown()const noexcept{return !calls.load()&&!impl_->scope&&(!impl_->owned||impl_->OnThread());}
bool NativeToolbarCommand::Shutdown(){auto& s=*impl_;if(!CanShutdown())return false;s.command=0;s.controller=nullptr;return s.Remove();}
}
