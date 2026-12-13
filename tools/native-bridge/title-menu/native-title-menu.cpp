#include "native-title-menu.hpp"
#include <intrin.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <sstream>
#include <utility>

namespace stonks::titlemenu {
using namespace YYTK;using namespace Aurie;
namespace {
struct Hook {void* source=nullptr;void* trampoline=nullptr;bool owned=false;const char* id;};
std::array<std::array<unsigned char,16>,4> originals{};
std::array<Hook,4> hooks{{{nullptr,nullptr,false,"StonksMP.Title.Submenu"},
    {nullptr,nullptr,false,"StonksMP.Title.Frame"},
    {nullptr,nullptr,false,"StonksMP.Title.Select"},
    {nullptr,nullptr,false,"StonksMP.Title.Community"}}};
NativeTitleMenu* owner=nullptr;
std::atomic<unsigned> calls{0};
struct CallScope {CallScope(){++calls;}~CallScope(){--calls;}};
bool Memory(void* pointer,std::size_t size,bool executable=false){
    MEMORY_BASIC_INFORMATION p{};
    if(!pointer||!VirtualQuery(pointer,&p,sizeof(p))||p.State!=MEM_COMMIT
        ||(p.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    const auto start=reinterpret_cast<std::uintptr_t>(pointer),end=reinterpret_cast<std::uintptr_t>(p.BaseAddress)+p.RegionSize;
    if(start>end||size>end-start)return false;
    auto access=p.Protect&255;
    return executable?(access==PAGE_EXECUTE||access==PAGE_EXECUTE_READ||access==PAGE_EXECUTE_READWRITE||access==PAGE_EXECUTE_WRITECOPY):access!=PAGE_EXECUTE;
}
bool RunnerText(void* pointer){
    if(!Memory(pointer,1,true))return false;
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    MEMORY_BASIC_INFORMATION p{};if(!VirtualQuery(pointer,&p,sizeof(p))||p.Type!=MEM_IMAGE||p.AllocationBase!=base)return false;
    auto* dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if(!Memory(dos,sizeof(*dos))||dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0||dos->e_lfanew>1048576)return false;
    auto* nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    if(!Memory(nt,sizeof(*nt))||nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.NumberOfSections>96)return false;
    auto* sections=IMAGE_FIRST_SECTION(nt);if(!Memory(sections,nt->FileHeader.NumberOfSections*sizeof(*sections)))return false;
    auto rva=reinterpret_cast<unsigned char*>(pointer)-base;
    for(unsigned i=0;i<nt->FileHeader.NumberOfSections;++i)if(!std::memcmp(sections[i].Name,".text\0\0\0",8)
        &&rva>=sections[i].VirtualAddress&&static_cast<std::uint64_t>(rva)-sections[i].VirtualAddress<sections[i].Misc.VirtualSize)return true;
    return false;
}
bool Name(const char* pointer,const char* value){auto n=std::strlen(value)+1;return Memory(const_cast<char*>(pointer),n)&&!std::memcmp(pointer,value,n);}
bool ScriptName(const char* pointer,const char* name){
    const auto full=std::string("gml_Script_")+name;
    return Name(pointer,name)||Name(pointer,full.c_str());
}
bool Number(const RValue& value){return value.m_Kind==VALUE_REAL||value.m_Kind==VALUE_INT32||value.m_Kind==VALUE_INT64||value.m_Kind==VALUE_BOOL;}
RValue& Submenu(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
    CallScope call;
    auto original=reinterpret_cast<PFUNC_YYGMLScript>(hooks[0].trampoline);
    auto& returned=original(self,other,result,argc,args);
    if(owner)owner->AfterSubmenu(self,argc,args);
    return returned;
}
void Frame(RValue& result,CInstance* self,CInstance* other,int argc,RValue* args){
    CallScope call;double bottom=0;
    auto original=reinterpret_cast<TRoutine>(hooks[1].trampoline);
    if(owner&&owner->AdjustFrame(self,argc,args,bottom)){
        RValue previous=args[3];
        struct Restore{RValue* target;RValue saved;~Restore(){*target=saved;}} restore{&args[3],previous};
        args[3]=RValue(bottom);original(result,self,other,argc,args);return;
    }
    original(result,self,other,argc,args);
}
RValue& Select(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
    CallScope call;
    auto original=reinterpret_cast<PFUNC_YYGMLScript>(hooks[2].trampoline);
    auto& returned=original(self,other,result,argc,args);
    if(owner)owner->AfterSelect(self,argc,args);
    return returned;
}
__declspec(noinline) RValue& Community(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){
    void* caller=_ReturnAddress();CallScope call;
    auto original=reinterpret_cast<PFUNC_YYGMLScript>(hooks[3].trampoline);
    if(owner&&owner->MoveCommunityButton(self,argc,args,caller)){
        RValue top=*args[1],bottom=*args[3];
        struct Restore{RValue* top;RValue* bottom;RValue oldTop,oldBottom;
            ~Restore(){*top=oldTop;*bottom=oldBottom;}} restore{args[1],args[3],top,bottom};
        *args[1]=RValue(197.0);*args[3]=RValue(213.0);
        return original(self,other,result,argc,args);
    }
    return original(self,other,result,argc,args);
}
}
struct NativeTitleMenu::Impl {
    YYTKInterface* engine;AurieModule* module;bool steam;
    std::function<void(const std::string&)> log;
    DWORD thread=0;bool installed=false,failed=false;unsigned depth=0;
    CInstance* menu=nullptr;double left=0,bottom=168;
    RValue* liveX=nullptr; // borrowed only for this synchronous native Draw0
    bool customRow=false;
    std::uint32_t reported=0;
    struct FrameObservation {
        int argc=0;bool selfMatch=false;unsigned numericMask=0;
        double expectedLeft=0;std::array<int,7> kinds{};std::array<double,7> values{};
        bool operator==(const FrameObservation&)const=default;
    };
    std::array<FrameObservation,8> frames{};
    std::size_t frameCount=0,framesReported=0;
    bool submenuSeen=false,submenuWritten=false,selectSeen=false,frameAdjusted=false,communityMoved=false;
    bool submenuThisDraw=false,rightFrameSeen=false,geometryPublished=false;
    std::array<double,5> geometry{},lastGeometry{};
    void* communityReturn=nullptr;
    RValue* Member(CInstance* self,const char* name){RValue* value=nullptr;
        if(!self||!AurieSuccess(engine->GetInstanceMember(RValue(self),name,value))||!value)throw 1;return value;}
    void Say(const char* message){if(log)log(std::string("title_menu ")+message);}
    void Once(unsigned bit,const std::string& message){
        if(reported&(1u<<bit))return;reported|=1u<<bit;
        if(log)log("title_menu diag "+message);
    }
};
NativeTitleMenu::NativeTitleMenu(YYTKInterface* engine,AurieModule* module,bool steam,std::function<void(const std::string&)> log)
    :impl_(std::make_unique<Impl>()){impl_->engine=engine;impl_->module=module;impl_->steam=steam;impl_->log=std::move(log);}
NativeTitleMenu::~NativeTitleMenu()=default;
bool NativeTitleMenu::Install(DWORD thread){
    auto& s=*impl_;if(!thread||thread!=GetCurrentThreadId()||s.failed||(s.thread&&s.thread!=thread)||(owner&&owner!=this))return false;
    s.thread=thread;if(s.installed)return true;
    try{
        for(auto& hook:hooks)if(MmHookExists(s.module,hook.id)!=AURIE_OBJECT_NOT_FOUND)throw 1;
        void* pointer=nullptr;
        if(!AurieSuccess(s.engine->GetNamedRoutinePointer("gml_Script_menu_build_submenu",&pointer))||!Memory(pointer,sizeof(CScript)))throw 1;
        auto* script=static_cast<CScript*>(pointer);
        if(!ScriptName(script->m_Name,"menu_build_submenu")||!Memory(script->m_Functions,sizeof(YYGMLFuncs))
            ||!ScriptName(script->m_Functions->m_Name,"menu_build_submenu"))throw 1;
        hooks[0].source=reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction);
        // Full game-build guard is enforced by the bridge before construction.
        // Resolve each edition by its actual native script identity, never by
        // assuming a fixed Steam/GOG address delta.
        if(!RunnerText(hooks[0].source))throw 1;
        if(s.steam&&hooks[0].source!=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+0x1773f00)throw 1;
        if(!AurieSuccess(s.engine->GetNamedRoutinePointer("draw_roundrect_color",&hooks[1].source))||!RunnerText(hooks[1].source))throw 1;
        pointer=nullptr;
        if(!AurieSuccess(s.engine->GetNamedRoutinePointer("gml_Script_menu_handle_select",&pointer))||!Memory(pointer,sizeof(CScript)))throw 1;
        script=static_cast<CScript*>(pointer);
        if(!ScriptName(script->m_Name,"menu_handle_select")||!Memory(script->m_Functions,sizeof(YYGMLFuncs))
            ||!ScriptName(script->m_Functions->m_Name,"menu_handle_select"))throw 1;
        hooks[2].source=reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction);
        if(!RunnerText(hooks[2].source))throw 1;
        if(s.steam&&hooks[2].source!=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+0x1778250)throw 1;
        pointer=nullptr;
        if(!AurieSuccess(s.engine->GetNamedRoutinePointer("gml_Script_draw_button_my",&pointer))||!Memory(pointer,sizeof(CScript)))throw 1;
        script=static_cast<CScript*>(pointer);
        if(!ScriptName(script->m_Name,"draw_button_my")||!Memory(script->m_Functions,sizeof(YYGMLFuncs))
            ||!ScriptName(script->m_Functions->m_Name,"draw_button_my"))throw 1;
        hooks[3].source=reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction);
        auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
        if(!RunnerText(hooks[3].source)||hooks[3].source!=base+(s.steam?0x5c60a0:0x5c69c0))throw 1;
        auto* communityCall=base+(s.steam?0x21817f3:0x2183e43);
        if(!RunnerText(communityCall)||!Memory(communityCall,5)||communityCall[0]!=0xe8)throw 1;
        std::int32_t displacement=0;std::memcpy(&displacement,communityCall+1,4);
        if(communityCall+5+displacement!=hooks[3].source)throw 1;
        s.communityReturn=communityCall+5;
        for(std::size_t i=0;i<hooks.size();++i){if(!Memory(hooks[i].source,originals[i].size()))throw 1;
            std::memcpy(originals[i].data(),hooks[i].source,originals[i].size());}
        std::array<void*,4> destinations{reinterpret_cast<void*>(Submenu),reinterpret_cast<void*>(Frame),reinterpret_cast<void*>(Select),reinterpret_cast<void*>(Community)};
        if(hooks[0].source==hooks[1].source||hooks[0].source==hooks[2].source||hooks[1].source==hooks[2].source)throw 1;owner=this;
        for(std::size_t i=0;i<3;++i)if(hooks[i].source==hooks[3].source)throw 1;
        for(std::size_t i=0;i<hooks.size();++i){
            auto& hook=hooks[i];void* trampoline=nullptr;
            auto status=MmCreateHook(s.module,hook.id,hook.source,destinations[i],&trampoline);
            auto present=MmHookExists(s.module,hook.id);hook.owned=AurieSuccess(status)||AurieSuccess(present);
            if(!trampoline&&hook.owned)trampoline=MmGetHookTrampoline(s.module,hook.id);
            const bool valid=Memory(trampoline,1,true)&&trampoline!=hook.source&&trampoline!=destinations[i]
                &&MmGetHookTrampoline(s.module,hook.id)==trampoline;
            if(valid)hook.trampoline=trampoline;
            if(!AurieSuccess(status)||!AurieSuccess(present)||!valid)throw 1;
        }
        s.installed=true;s.Say("native submenu and frame hooks ready");return true;
    }catch(...){
        s.failed=true;s.Say("native submenu/frame integration unavailable");
        if(!Shutdown())for(std::size_t i=0;i<hooks.size();++i){auto& hook=hooks[i];
            if(!hook.owned)continue;
            MmDisableHook(s.module,hook.id);
            if(!std::memcmp(hook.source,originals[i].data(),originals[i].size()))continue;
            // Valid trampolines can remain safe pass-throughs in the retained
            // module. Invalid trampoline plus refused removal/disable has no
            // safe runner continuation; match the bridge's fail-fast policy.
            if(!hook.trampoline)RaiseFailFastException(nullptr,nullptr,0);
        }
        return false;
    }
}
bool NativeTitleMenu::BeginDraw(CInstance* self,DWORD thread){
    auto& s=*impl_;if(!Install(thread)||s.depth||!self){s.Once(0,"scope_rejected install_depth_self");return false;}
    unsigned stage=1;
    try{
        auto object=s.engine->CallBuiltin("asset_get_index",{RValue("o_pc_menu")});
        // Use the established live CInstance builtin accessor. A VALUE_OBJECT
        // wrapping self is not an instance ID argument for variable_instance_get.
        RValue index;
        if(!AurieSuccess(s.engine->GetBuiltin("object_index",self,NULL_INDEX,index))){
            s.Once(1,"scope_rejected object_index_builtin");return false;
        }
        if(index.ToInt64()!=object.ToInt64()){
            s.Once(2,"scope_rejected object_index_mismatch actual_kind="+std::to_string(index.m_Kind)
                +" asset_kind="+std::to_string(object.m_Kind));return false;
        }
        stage=2;
        auto control=s.engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        if(s.engine->CallBuiltin("instance_exists",{control}).ToBoolean()){s.Once(3,"scope_rejected controller_present");return false;}
        stage=3;
        auto& items=*s.Member(self,"menu_items");std::size_t size=0;
        if(items.m_Kind!=VALUE_ARRAY||!AurieSuccess(s.engine->GetArraySize(items,size))||size<4||size>8){
            s.Once(4,"scope_rejected menu_array kind="+std::to_string(items.m_Kind)+" size="+std::to_string(size));return false;
        }
        stage=4;
        unsigned found=0;
        for(std::size_t i=0;i<size;++i){RValue* item=nullptr;
            if(!AurieSuccess(s.engine->GetArrayEntry(items,i,item))||!item)throw 1;
            if(!s.engine->CallBuiltin("is_struct",{*item}).ToBoolean())throw 1;
            auto id=s.engine->CallBuiltin("variable_struct_get",{*item,RValue("id")});
            if(id.m_Kind==VALUE_STRING&&Name(id.ToCString(),"mp_multiplayer"))++found;
        }
        if(found!=1){s.Once(5,"scope_rejected mp_rows size="+std::to_string(size)+" found="+std::to_string(found));return false;}
        stage=5;
        auto& x=*s.Member(self,"x_move");if(!Number(x)||!std::isfinite(x.ToDouble())){
            s.Once(6,"scope_rejected x_move kind="+std::to_string(x.m_Kind));return false;
        }
        s.menu=self;s.left=x.ToDouble();s.liveX=&x;s.bottom=size==8?185.0:168.0;s.customRow=true;s.depth=1;
        s.submenuThisDraw=false;s.rightFrameSeen=false;
        s.Once(size==8?8:7,"scope_ready items="+std::to_string(size)+" x_move="+std::to_string(s.left)
            +" bottom="+std::to_string(s.bottom));return true;
    }catch(...){s.Once(9+stage,"scope_rejected engine_access stage="+std::to_string(stage));return false;}
}
void NativeTitleMenu::EndDraw()noexcept{auto& s=*impl_;if(GetCurrentThreadId()!=s.thread)return;
    try{s.engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_mp_focus_pending"),RValue(0.0)});}catch(...){}
    try{
        if(s.rightFrameSeen&&(!s.geometryPublished||s.geometry!=s.lastGeometry)){
            auto spacing=*s.Member(s.menu,"pepes");
            if(Number(spacing)&&std::isfinite(spacing.ToDouble())&&spacing.ToDouble()>=12&&spacing.ToDouble()<=30){
                s.geometry[3]=spacing.ToDouble();
                auto value=s.engine->CallBuiltin("array_create",{RValue(5.0),RValue(0.0)});
                for(std::size_t i=0;i<s.geometry.size();++i){RValue* entry=nullptr;
                    if(!AurieSuccess(s.engine->GetArrayEntry(value,i,entry))||!entry)throw 1;*entry=RValue(s.geometry[i]);}
                s.engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_submenu_geometry"),value});
                s.lastGeometry=s.geometry;s.geometryPublished=true;
            }
        }else if(!s.rightFrameSeen&&s.geometryPublished){
            s.engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_native_submenu_geometry"),RValue()});
            s.geometryPublished=false;
        }
    }catch(...){}
    s.depth=0;s.menu=nullptr;s.liveX=nullptr;s.customRow=false;
    try{
        while(s.framesReported<s.frameCount){const auto& frame=s.frames[s.framesReported++];
            std::ostringstream text;text<<"title_menu diag frame argc="<<frame.argc<<" self_match="<<frame.selfMatch
                <<" numeric_mask="<<frame.numericMask<<" expected_left="<<frame.expectedLeft;
            for(std::size_t i=0;i<frame.values.size();++i)text<<" k"<<i<<'='<<frame.kinds[i]<<" a"<<i<<'='<<frame.values[i];
            if(s.log)s.log(text.str());
        }
        if(s.submenuSeen)s.Once(16,std::string("submenu_custom observed=1 labels_written=")+(s.submenuWritten?"1":"0"));
        if(s.selectSeen)s.Once(17,"select_custom observed=1");
        if(s.frameAdjusted)s.Once(18,"left_frame_adjusted bottom=185");
        if(s.communityMoved)s.Once(19,"community_button_shifted dy=17");
    }catch(...){}
}
void NativeTitleMenu::AfterSubmenu(CInstance* self,int argc,RValue** args){
    auto& s=*impl_;if(!s.installed||GetCurrentThreadId()!=s.thread||s.depth!=1||self!=s.menu||!s.customRow
        ||argc!=1||!args||!args[0]||args[0]->m_Kind!=VALUE_STRING||!Name(args[0]->ToCString(),"mp_multiplayer"))return;
    try{
        s.submenuSeen=true;
        s.submenuThisDraw=true;
        auto labels=s.engine->CallBuiltin("array_create",{RValue(2.0),RValue("")});
        RValue* first=nullptr;RValue* second=nullptr;
        if(labels.m_Kind!=VALUE_ARRAY||!AurieSuccess(s.engine->GetArrayEntry(labels,0,first))||!first
            ||!AurieSuccess(s.engine->GetArrayEntry(labels,1,second))||!second)throw 1;
        *first=RValue("Host");*second=RValue("Join");*s.Member(self,"menu_settings")=labels;
        s.submenuWritten=true;
    }catch(...){/* original unknown-ID behavior remains safe and unchanged */}
}
void NativeTitleMenu::AfterSelect(CInstance* self,int argc,RValue** args){
    auto& s=*impl_;if(!s.installed||GetCurrentThreadId()!=s.thread||s.depth!=1||self!=s.menu||!s.customRow
        ||argc!=1||!args||!args[0]||args[0]->m_Kind!=VALUE_STRING||!Name(args[0]->ToCString(),"mp_multiplayer"))return;
    try{
        s.selectSeen=true;
        if(s.engine->CallBuiltin("variable_global_exists",{RValue("stonks_mp_native_mp_focus_pending")}).ToBoolean()
            &&s.engine->CallBuiltin("variable_global_get",{RValue("stonks_mp_native_mp_focus_pending")}).ToDouble()==1)return;
        auto& pane=*s.Member(self,"menunow");auto& choice=*s.Member(self,"activepodmenu");
        if(!Number(pane)||pane.ToDouble()!=2||!Number(choice)||(choice.ToDouble()!=0&&choice.ToDouble()!=1))return;
        CInstance* global=nullptr;if(!AurieSuccess(s.engine->GetGlobalInstance(&global))||!global)return;
        RValue result;
        const char* event=choice.ToDouble()==0?"mp_open_host_setup":"mp_open_join_setup";
        s.engine->CallGameScriptEx(result,"gml_Script_mods_call_event",global,global,{RValue(event),RValue(global)});
    }catch(...){/* leave unknown native selection inert if setup is unavailable */}
}
bool NativeTitleMenu::AdjustFrame(CInstance* self,int argc,RValue* args,double& bottom)noexcept{
    auto& s=*impl_;if(!s.installed||GetCurrentThreadId()!=s.thread||s.depth!=1||!s.customRow)return false;
    // Fixed-capacity observations only; format/log after the native draw returns.
    Impl::FrameObservation observation;observation.argc=argc;observation.selfMatch=self==s.menu;observation.expectedLeft=s.left;
    if(args&&argc==7)for(int i=0;i<7;++i){observation.kinds[i]=args[i].m_Kind;
        if(Number(args[i])&&std::isfinite(args[i].ToDouble())){observation.numericMask|=1u<<i;observation.values[i]=args[i].ToDouble();}}
    bool duplicate=false;for(std::size_t i=0;i<s.frameCount;++i)if(s.frames[i]==observation)duplicate=true;
    if(!duplicate&&s.frameCount<s.frames.size())s.frames[s.frameCount++]=observation;
    if(self!=s.menu||argc!=7||!args||!s.liveX||!Memory(s.liveX,sizeof(RValue))
        ||!Number(*s.liveX)||!std::isfinite(s.liveX->ToDouble()))return false;
    for(int i=0;i<7;++i)if(!Number(args[i])||!std::isfinite(args[i].ToDouble()))return false;
    // Export the actual native MP right-pane bounds after Draw0 has applied
    // tween/viewport adjustments. Catspeak can consume only those two rows
    // before native readers; no fixed screen-space click guesses are needed.
    if(s.submenuThisDraw&&args[1].ToDouble()==29&&args[3].ToDouble()==87
        &&args[0].ToDouble()>s.liveX->ToDouble()+130&&args[2].ToDouble()>args[0].ToDouble()+100
        &&args[2].ToDouble()-args[0].ToDouble()<350&&args[4].ToDouble()==16777215
        &&args[5].ToDouble()==16777215&&args[6].ToDouble()==1){
        s.geometry={args[0].ToDouble()+15,args[2].ToDouble(),44,18,2};s.rightFrameSeen=true;
    }
    if(s.bottom==168)return false;
    // Only the existing native left main-menu outline, not other 168-pixel
    // rectangles or any modal. Geometry comes from the pinned Draw0 path.
    // The original Draw tweens x_move before drawing this outline. Read that
    // existing lvalue now, rather than assuming its BeginDraw snapshot survived.
    // Native label/viewport width adjustment produced155 in the observed GOG
    // call; keep the native variable width instead of substituting a new one.
    const auto liveLeft=s.liveX->ToDouble();
    const auto width=args[2].ToDouble()-args[0].ToDouble();
    if(std::abs(args[0].ToDouble()-liveLeft-3)>1e-6||args[1].ToDouble()!=30||args[3].ToDouble()!=168
        ||width<120||width>240
        ||args[4].ToDouble()!=16777215||args[5].ToDouble()!=16777215||args[6].ToDouble()!=1)return false;
    bottom=s.bottom;s.frameAdjusted=true;return true;
}
bool NativeTitleMenu::MoveCommunityButton(CInstance* self,int argc,RValue** args,void* caller)noexcept{
    auto& s=*impl_;if(!s.installed||GetCurrentThreadId()!=s.thread||s.depth!=1||self!=s.menu||!s.customRow
        ||s.bottom!=185||caller!=s.communityReturn||argc!=22||!args||!s.liveX
        ||!Memory(s.liveX,sizeof(RValue))||!Number(*s.liveX)||!std::isfinite(s.liveX->ToDouble()))return false;
    for(int i=0;i<4;++i)if(!args[i]||!Number(*args[i])||!std::isfinite(args[i]->ToDouble()))return false;
    if(std::abs(args[0]->ToDouble()-s.liveX->ToDouble()-3)>1e-6||args[1]->ToDouble()!=180||args[3]->ToDouble()!=196)return false;
    const auto width=args[2]->ToDouble()-args[0]->ToDouble();if(width<120||width>240)return false;
    s.communityMoved=true;return true;
}
bool NativeTitleMenu::CanShutdown()const noexcept{return !calls.load()&&!impl_->depth&&(!impl_->thread||GetCurrentThreadId()==impl_->thread);}
bool NativeTitleMenu::Shutdown(){
    auto& s=*impl_;if(!CanShutdown())return false;bool success=true;
    for(std::size_t i=hooks.size();i-->0;){auto& hook=hooks[i];if(!hook.owned)continue;
        auto status=MmRemoveHook(s.module,hook.id);
        if((status!=AURIE_SUCCESS&&status!=AURIE_OBJECT_NOT_FOUND)||MmHookExists(s.module,hook.id)!=AURIE_OBJECT_NOT_FOUND)success=false;
        else{hook.owned=false;hook.trampoline=nullptr;}
    }
    s.installed=false;if(success&&owner==this)owner=nullptr;return success;
}
}
