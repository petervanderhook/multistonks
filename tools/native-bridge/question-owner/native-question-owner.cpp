#include "native-question-owner.hpp"
#include <bcrypt.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace stonks::questions {
using namespace YYTK;using namespace Aurie;
namespace {
constexpr const char* OverlayHook="StonksMP.QuestionOwner.Overlay";
std::atomic<void*> activeState{nullptr};
enum Event : unsigned {Create,Destroy,Yes,Alarm3,Alarm4,Step,BeginStep,No,Third,Async,Draw,Cleanup,ParentAlarm6,EventCount};
struct Pin {const char* name;unsigned gog,steam,length;const char* gogHash;const char* steamHash;};
constexpr Pin pins[]={
 {"gml_Object_o_window_q_Create_0",0x21b7dc0,0x21e84d0,0x2bd0,"c544b3a363c32a0b5adee464ce774ca124e35bc32d91846727fa7623f6512054","5c33c19bab9c851d5b11e44542e5c9692cbf2491cdc6d74f9f27e83a71ffbe60"},
 {"gml_Object_o_window_q_Destroy_0",0x21baab0,0x21eb1c0,0xd30,"00935d9f48f49e67aa992b887c419975e9c3a43f507e23cc31e8f677c2bf74e1","b7c925329fafc995c162a8c50f3ea18277ea222794da5fd8a325dd47f96a69c9"},
 {"gml_Object_o_window_q_Alarm_0",0x21bb7e0,0x21ebef0,0x2778,"09c8fa1c2ae9ebf6ba975bb8d7a839c2ca868ba7fd84f8aa23d9f44287662006","1210113c8c080134312836d8196fff87bf8f3d767d1bace8f504d29051113b5f"},
 {"gml_Object_o_window_q_Alarm_3",0x21be030,0x21ee740,0x38b2,"83e0500015e4fe7b9a9d21b438ac0b13759afb51b1396d309cb64d34767d4e53","e1dacc911c293947db3d7c20dcb158b2e7eeacfbb84e79b64232f5f7c7fe479c"},
 {"gml_Object_o_window_q_Alarm_4",0x21c1b30,0x21f2240,0x3a6c,"26c817b446532a5f88a233663e8ec850ad2b8ad6316469167a8b4d6cdd1c70b7","564d47b42c0304fe46cffdc1678f0a18cdb7bfc3d319b0bef6f8b093ff4fd597"},
 {"gml_Object_o_window_q_Step_0",0x21c55a0,0x21f5cb0,0x719f,"f57a3668411689eaf56bcb3b4591990a53355654cce747cce933ee15ddca939d","7927aeaffb276793987c92d123a16971d02da7768457fc70831ba5ec66775b82"},
 {"gml_Object_o_window_q_Step_1",0x21ccf00,0x21fd610,0x6e6,"560a19942e7ef5769b5f43f9092b9077de325cd74dcc1fa3d9ef1450db75dc42","cadf136f50a3c83863a180f39362e9aedde9fa4ce3c1d23d4fadb0aeb8c074e9"},
 {"gml_Object_o_window_q_Other_10",0x21cd5f0,0x21fdd00,0x3d8,"5bd84d8864799c9b37f2f08fd9e989054180e3cd06c7fa7b645a9e80a16f54d2","0da41100cb8c0f2be4da90560f20b829c58bde18cfee4d8db75639d42bb4cd0e"},
 {"gml_Object_o_window_q_Other_11",0x21cd9d0,0x21fe0e0,0x1aa,"6b88d49e68092d0a3de814fbe952720027c141f1c3cee6601319ad2d7ba46bb0","9251948cd07e0cca9e65cf804f6820e46eb511a11395f1921d37737abba58fb0"},
 {"gml_Object_o_window_q_Other_69",0x21cdb80,0x21fe290,0x4dd,"888e72f76db99085d2058b10989740a41845e696006ee5ac8eb0c7b21f0337f5","fa1803fd7c2ee4186ecfc4f83a31f1f5fa1f6cb40708230e63b4782124505d82"},
 {"gml_Object_o_window_q_Draw_73",0x21ce090,0x21fe7a0,0x13429,"5411412d71bb86f513cb0c3c436ba4b8cc94b9f9c112afe9aa77c9d6337d6430","b06183e902e849dc4fd823d4a9ffc02cf4201a207c89d613cf14814f75b890b0"},
 {"gml_Object_o_window_q_CleanUp_0",0x21e1b50,0x2212260,0xb4f,"f9228ea773093df23e56f49cfb2e7a52019290d3949921c9bb11ac7f297bad47","0de4c84f1f41d6891ad006566db03bff2db0ae343fd8dc15fd749ae9bed53af0"},
 {"gml_Object_o_window_Alarm_6",0x21e3bb0,0x22142c0,0x245,"d17b4d6ba2baadb3dd6646f8768d9b0d9385d3ae686d781e29535134a3a203bc","556fa3d9e33858ecb502cd5a37b20bfa47fea60e944e91b1b960804d2a93c623"},
 {"gml_Script_draw_overlay@anon@32445@GUIElementController@Controller",0x54aff0,0x54d560,0x22d,"aa3c8f78592d04a3dd0f62c12ccc34e861f63275d6e5bd557188364fecde3139","e369fb93b92b7eb5d891bd8e58ff41580080316d28ff7e6f6fb84f006b451b8f"}
};
static_assert(std::size(pins)==EventCount+1);
struct Guard {};
void Need(bool condition){if(!condition)throw Guard{};}
bool Memory(const void* p,std::size_t n,bool executable=false){
 auto at=reinterpret_cast<std::uintptr_t>(p);if(!at||n>std::numeric_limits<std::uintptr_t>::max()-at)return false;
 const auto end=at+n;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
 const auto a=m.Protect&255;if(executable?(a!=PAGE_EXECUTE_READ&&a!=PAGE_EXECUTE_READWRITE&&a!=PAGE_EXECUTE_WRITECOPY):(a!=PAGE_READONLY&&a!=PAGE_READWRITE&&a!=PAGE_WRITECOPY&&a!=PAGE_EXECUTE_READ&&a!=PAGE_EXECUTE_READWRITE&&a!=PAGE_EXECUTE_WRITECOPY))return false;
 const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>std::numeric_limits<std::uintptr_t>::max()-m.RegionSize||base+m.RegionSize<=at)return false;at=base+m.RegionSize;}return true;
}
bool Hash(void* entry,unsigned length,const char* expected){std::array<unsigned char,32> hash{};if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,static_cast<PUCHAR>(entry),length,hash.data(),static_cast<ULONG>(hash.size()))<0)return false;
 constexpr char hex[]="0123456789abcdef";for(std::size_t i=0;i<hash.size();++i)if(expected[i*2]!=hex[hash[i]>>4]||expected[i*2+1]!=hex[hash[i]&15])return false;return true;
}
double Number(const RValue& v){Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);const auto x=v.ToDouble();Need(std::isfinite(x));return x;}
bool Truth(const RValue& v){if(v.m_Kind==VALUE_BOOL)return v.m_i32!=0;const auto n=Number(v);Need(n==0||n==1);return n==1;}
std::int64_t Id(const RValue& v){if(v.m_Kind==VALUE_REF){const auto n=v.ToInt64();Need(n>=0&&n<=INT32_MAX);return n;}const auto n=Number(v);Need(n>=0&&n<=INT32_MAX&&std::floor(n)==n);return static_cast<std::int64_t>(n);}
bool SameScalar(const RValue& a,const RValue& b){if(a.m_Kind!=b.m_Kind)return false;if(a.m_Kind==VALUE_REF)return a.m_i64==b.m_i64;if(a.m_Kind==VALUE_REAL||a.m_Kind==VALUE_INT32||a.m_Kind==VALUE_INT64)return Number(a)==Number(b);return false;}
bool NonzeroWorld(const Context& c){unsigned n=0;for(auto b:c.world)n|=b;return n&&c.epoch&&c.controller>=0&&c.controller<=INT32_MAX;}
RValue TypedZero(const RValue& v){auto zero=v;Number(v);if(v.m_Kind==VALUE_REAL)zero.m_Real=0;else if(v.m_Kind==VALUE_INT32)zero.m_i32=0;else zero.m_i64=0;return zero;}
RValue& Overlay(CInstance* s,CInstance* o,RValue& r,int n,RValue** a){return NativeQuestionOwner::OverlayDispatch(s,o,r,n,a);}
}
bool detail::Decision::Start(std::uint64_t next,std::uint64_t now)noexcept{if(phase!=Phase::Empty||!next||next>9007199254740991ULL||now>UINT64_MAX-30000)return false;token=next;deadline=now+30000;phase=Phase::Parked;return true;}
bool detail::Decision::Submit(std::uint64_t expected,bool yes)noexcept{if(phase!=Phase::Parked||!expected||expected!=token)return false;phase=yes?Phase::QueuedYes:Phase::QueuedNo;return true;}
bool detail::Decision::Expire(std::uint64_t now)noexcept{if(phase!=Phase::Parked||now<deadline)return false;phase=Phase::QueuedNo;return true;}
bool detail::Decision::Begin()noexcept{if(phase!=Phase::QueuedYes&&phase!=Phase::QueuedNo)return false;phase=Phase::Resolving;return true;}

struct NativeQuestionOwner::Impl {
 YYTKInterface* engine=nullptr;AurieModule* module=nullptr;bool steam=false,optin=false,installed=false,hooked=false,failed=false;std::atomic<bool> shutdown{false};
 DWORD thread=0;ContextProvider context;Counts counts;const char* stage="disabled";
 std::array<void*,EventCount+1> entries{};PFUNC_YYGMLScript overlayOriginal=nullptr;std::atomic<unsigned> calls{0};
 std::uint64_t nextGeneration=0,nextToken=0;unsigned handling=0,resolutionEntries=0,expectedResolution=EventCount;bool destroyObserved=false,cleanupObserved=false;
 struct Candidate {std::int64_t id=-1;CInstance* instance=nullptr;std::uint64_t generation=0;Context context;};
 std::optional<Candidate> candidate;
 struct Lease {Candidate owner;detail::Decision decision;std::string title,text;RValue control,windowOpen;};
 std::optional<Lease> lease;
 bool Thread()const{return thread&&GetCurrentThreadId()==thread;}
 RValue Global(const char* name){Need(Truth(engine->CallBuiltin("variable_global_exists",{RValue(name)})));return engine->CallBuiltin("variable_global_get",{RValue(name)});}
 RValue Member(const RValue& self,const char* name){Need(Truth(engine->CallBuiltin("variable_instance_exists",{self,RValue(name)})));return engine->CallBuiltin("variable_instance_get",{self,RValue(name)});}
 void SetGlobal(const char* name,const RValue& value){engine->CallBuiltin("variable_global_set",{RValue(name),value});Need(SameScalar(Global(name),value));}
 std::int64_t LiveId(CInstance* self){RValue id;Need(self&&AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,id)));return Id(id);}
 RValue Instance(const Candidate& c){CInstance* actual=nullptr;Need(AurieSuccess(engine->GetInstanceObject(static_cast<std::int32_t>(c.id),actual))&&actual==c.instance);RValue id(static_cast<double>(c.id));Need(Id(Member(id,"object_index"))==Id(engine->CallBuiltin("asset_get_index",{RValue("o_window_q")})));return id;}
 Context Current(){Need(Thread()&&context);auto c=context();Need(c&&NonzeroWorld(*c));auto object=engine->CallBuiltin("asset_get_index",{RValue("o_control")});Need(Number(engine->CallBuiltin("instance_number",{object}))==1);auto controller=engine->CallBuiltin("instance_find",{object,RValue(0.0)});Need(Id(Member(controller,"id"))==c->controller&&Number(Member(controller,"onlyload"))<0);return *c;}
 void SameOwner(){Need(lease&&Current()==lease->owner.context);auto instance=Instance(lease->owner);auto control=Member(instance,"control");Need(control.m_Kind==VALUE_OBJECT&&control.m_Object==lease->control.m_Object);}
 bool SoleWindow(){const auto parent=engine->CallBuiltin("asset_get_index",{RValue("o_window")});Need(Id(parent)>=0);if(Number(engine->CallBuiltin("instance_number",{parent}))!=1)return false;
  auto stack=Global("window_stack");std::size_t n=0;Need(stack.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(stack,n)));return n==0;
 }
 std::string Text(const RValue& v,std::size_t max){Need(v.m_Kind==VALUE_STRING);auto bytes=Number(engine->CallBuiltin("string_byte_length",{v}));Need(bytes>=0&&bytes<=static_cast<double>(max)&&std::floor(bytes)==bytes);const auto* p=v.ToCString();Need(p&&Memory(p,static_cast<std::size_t>(bytes)+1)&&p[static_cast<std::size_t>(bytes)]==0);return std::string(p,static_cast<std::size_t>(bytes));}
 bool EmptyArguments(RValue value){if(value.m_Kind==VALUE_UNDEFINED)return true;if(value.m_Kind==VALUE_ARRAY){std::size_t n=0;return AurieSuccess(engine->GetArraySize(value,n))&&n==0;}return Number(value)==0;}
 void NativeAction(const char* name,unsigned gog,unsigned steamRva,unsigned length,const char* gogHash,const char* steamHash){auto asset=engine->CallBuiltin("asset_get_index",{RValue(name)});const auto index=Id(asset);Need(index>=100000);CScript* script=nullptr;Need(AurieSuccess(engine->GetScriptData(static_cast<int>(index)-100000,script))&&Memory(script,sizeof(CScript))&&Memory(script->m_Functions,sizeof(YYGMLFuncs)));auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));auto* entry=reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction);Need(entry==base+(steam?steamRva:gog)&&Memory(entry,length,true)&&Hash(entry,length,steam?steamHash:gogHash));}
 void Actions(){NativeAction("s_negpr",0x199e4e0,0x19d0270,0x9e3,"ff61f255e892d1cab922919d3c6a3971bf79f8e65b3da2e2d7882cc7480db27c","6830c678f7f89e4ec86b1c2300d7f7a9ec4372c7de4f704b9f98a847eb099c44");NativeAction("s_negpr2",0x199eed0,0x19d0c60,0x438,"ac7f2a7b0855ea01b89508039d7ae8ba843c4a6562e16a8b5ce3d7c42ba8d150","5e9ffb3232ef4a8ea9d7d1c0fd638b3bb67a6b715aeb09a664b427e88d708b63");}
 void EventBuiltin(){void* actual=nullptr;auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));Need(AurieSuccess(engine->GetNamedRoutinePointer("event_perform",&actual))&&actual==base+(steam?0x232e390:0x22fdc80)&&Memory(actual,0x79,true)&&Hash(actual,0x79,"3cbe74824a7624b92aa2fce119ed580f13f1e7a40d796993664aa459bec29d13"));}
 void OverlayBinding(const RValue& control){Need(Truth(engine->CallBuiltin("variable_struct_exists",{control,RValue("draw_overlay")})));auto method=engine->CallBuiltin("variable_struct_get",{control,RValue("draw_overlay")});Need(Truth(engine->CallBuiltin("is_method",{method})));
  auto self=engine->CallBuiltin("method_get_self",{method});Need(self.m_Kind==VALUE_OBJECT&&self.m_Object==control.m_Object);auto index=engine->CallBuiltin("method_get_index",{method});
  if(index.m_Kind==VALUE_REF)Need((static_cast<std::uint64_t>(index.m_i64)&0xffffffff00000000ULL)==0x0100000500000000ULL);
  auto id=Id(index);Need(id>=100000);CScript* script=nullptr;Need(AurieSuccess(engine->GetScriptData(static_cast<int>(id)-100000,script))&&Memory(script,sizeof(CScript))&&Memory(script->m_Functions,sizeof(YYGMLFuncs))&&reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction)==entries[EventCount]);
 }
 RValue Txt(CInstance* self,int key){RValue r;Need(AurieSuccess(engine->CallGameScriptEx(r,"gml_Script_txt",self,self,{RValue(key)})));return r;}
 void Shape(CInstance* self,const RValue& id,std::string& title,std::string& text){
  stage="shape_type";Need(Number(Member(id,"typenow"))==2);
  stage="shape_actions";Need(SameScalar(Member(id,"deistvie"),engine->CallBuiltin("asset_get_index",{RValue("s_negpr")}))&&SameScalar(Member(id,"vidmova"),engine->CallBuiltin("asset_get_index",{RValue("s_negpr2")})));
  stage="shape_buttons";for(const auto* name:{"deistvie3","buttons","scripts_array","array_buttons"})Need(Number(Member(id,name))==0);
  stage="shape_arguments";Need(EmptyArguments(Member(id,"array_arguments_for_deistvie"))&&Member(id,"answer_bind").m_Kind==VALUE_UNDEFINED);
  stage="shape_text";title=Text(Member(id,"title"),256);text=Text(Member(id,"text"),4096);Need(title==Text(Txt(self,218),256)&&text==Text(Txt(self,1452),4096));
  stage="shape_control";auto control=Member(id,"control");Need(control.m_Kind==VALUE_OBJECT&&control.m_Object&&Truth(engine->CallBuiltin("is_struct",{control})));
  stage="shape_control_overlay_binding";OverlayBinding(control);
 }
 void Fail(const char* why)noexcept{failed=true;stage=why;++counts.failed;if(lease)lease->decision.phase=detail::Phase::Terminal;}
 void Drop()noexcept{lease.reset();candidate.reset();resolutionEntries=0;destroyObserved=false;cleanupObserved=false;}
 void TryAdopt(CInstance* self){if(lease||failed||shutdown)return;try{
   stage="adopt_context";auto ctx=Current();Need(candidate&&candidate->instance==self&&candidate->context==ctx&&candidate->generation);
   auto id=Instance(*candidate);std::string title,text;Shape(self,id,title,text);
   stage="adopt_native_actions";Actions();
   stage="adopt_window_ownership";Need(SoleWindow());auto window=Global("windowopen");Need(Number(window)==1&&Number(Global("focus"))==0);
   Lease owned;owned.owner=*candidate;owned.title=std::move(title);owned.text=std::move(text);owned.control=Member(id,"control");owned.windowOpen=window;
   Need(owned.decision.Start(++nextToken,GetTickCount64()));lease.emplace(std::move(owned));
   // Create wrote REAL1 to windowopen, REAL0 to focus. Only its sole-window
   // windowopen flag is detached, once; focus and all stop tokens stay native.
   try{SetGlobal("windowopen",TypedZero(window));}catch(...){try{SetGlobal("windowopen",window);}catch(...){Fail("park_flag_restore_failed");throw;}lease.reset();throw;}
   ++counts.adopted;stage="parked";
  }catch(...){++counts.rejected;}
 }
 bool EventPin(CCode* code,unsigned& event){if(!Memory(code,sizeof(CCode))||!code->GetName()||!Memory(code->m_Functions,sizeof(YYGMLFuncs)))return false;
  const auto* name=code->GetName();for(unsigned i=0;i<EventCount;++i){const auto length=std::strlen(pins[i].name);if(Memory(name,length+1)&&std::memcmp(name,pins[i].name,length+1)==0){Need(reinterpret_cast<void*>(code->m_Functions->m_CodeFunction)==entries[i]);event=i;return true;}}return false;
 }
};

NativeQuestionOwner::NativeQuestionOwner(YYTKInterface* e,AurieModule* m,bool steam,ContextProvider context,bool enabled):impl_(std::make_unique<Impl>()){
 impl_->engine=e;impl_->module=m;impl_->steam=steam;impl_->context=std::move(context);impl_->optin=enabled;if(enabled)impl_->stage="uninstalled";
}
NativeQuestionOwner::~NativeQuestionOwner(){if(impl_&&impl_->hooked){impl_->shutdown=true;impl_.release();}}
bool NativeQuestionOwner::Install(DWORD thread){auto& s=*impl_;if(!s.optin||s.shutdown||!thread||thread!=GetCurrentThreadId()||!s.engine||!s.module||!s.context||s.calls.load()||s.handling)return false;if(s.installed)return s.thread==thread;if(s.hooked)return false;
 try{s.thread=thread;auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));Need(base!=nullptr);s.EventBuiltin();
  for(unsigned i=0;i<=EventCount;++i){const auto& p=pins[i];auto* entry=base+(s.steam?p.steam:p.gog);MEMORY_BASIC_INFORMATION m{};Need(VirtualQuery(entry,&m,sizeof(m))&&m.Type==MEM_IMAGE&&m.AllocationBase==base&&Memory(entry,p.length,true)&&Hash(entry,p.length,s.steam?p.steamHash:p.gogHash));s.entries[i]=entry;}
  Need(MmHookExists(s.module,OverlayHook)==AURIE_OBJECT_NOT_FOUND);void* expected=nullptr;Need(activeState.compare_exchange_strong(expected,&s));void* trampoline=nullptr;
  const auto status=MmCreateHook(s.module,OverlayHook,s.entries[EventCount],reinterpret_cast<void*>(Overlay),&trampoline);s.hooked=AurieSuccess(status)||AurieSuccess(MmHookExists(s.module,OverlayHook));if(!trampoline&&s.hooked)trampoline=MmGetHookTrampoline(s.module,OverlayHook);
  if(Memory(trampoline,1,true)&&trampoline!=s.entries[EventCount]&&trampoline!=reinterpret_cast<void*>(Overlay)&&trampoline==MmGetHookTrampoline(s.module,OverlayHook))s.overlayOriginal=reinterpret_cast<PFUNC_YYGMLScript>(trampoline);
  Need(AurieSuccess(status)&&s.hooked&&s.overlayOriginal);s.installed=true;s.stage="installed_waiting_question";return true;
 }catch(...){s.stage=s.hooked?"partial_forward_only_restart_required":"install_rejected";if(!s.hooked){void* own=&s;activeState.compare_exchange_strong(own,nullptr);}return false;}
}
bool NativeQuestionOwner::HandleCode(EngineCodeEvent& event){auto& s=*impl_;if(!s.installed||s.shutdown||!s.Thread())return false;auto* self=std::get<0>(event.Arguments());auto* code=std::get<2>(event.Arguments());unsigned kind=0;
 try{if(!s.EventPin(code,kind))return false;}catch(...){if(s.lease)s.Fail("event_pin_changed");return false;}
 if(event.CalledOriginal())return false;
 struct Handling{unsigned& n;explicit Handling(unsigned& x):n(x){++n;}~Handling(){--n;}} handling{s.handling};
 if(kind==Create){if(s.lease&&s.lease->owner.instance==self)s.Fail("receiver_generation_reused");if(s.failed||s.lease)return false;
  event.Call();try{auto id=s.LiveId(self);auto ctx=s.Current();Need(s.nextGeneration<UINT64_MAX);s.candidate=Impl::Candidate{id,self,++s.nextGeneration,ctx};}catch(...){s.candidate.reset();}return true;}
 if(!s.lease){if(kind==Alarm4&&s.candidate&&s.candidate->instance==self){event.Call();s.TryAdopt(self);return s.lease.has_value();}return false;}
 if(self!=s.lease->owner.instance)return false;
 // Same live identity is re-acquired before any suppression. Do not dereference
 // the cached native pointer after destruction or use an ID-only owner match.
 // Cleanup can occur after removal from the active-instance table. The exact
 // synchronous Destroy already observed for this generation establishes that
 // one terminal cleanup; it is always forwarded and is never an action gate.
 if(kind!=Cleanup||!s.destroyObserved)try{s.Instance(s.lease->owner);}catch(...){s.Fail("receiver_identity_lost");return false;}
 if(kind==Destroy||kind==Cleanup){if(kind==Destroy){s.destroyObserved=true;++s.counts.destroyed;}else{s.cleanupObserved=true;++s.counts.cleaned;}
  const bool resolving=s.lease->decision.phase==detail::Phase::Resolving;if(!resolving)s.lease->decision.phase=detail::Phase::Terminal;
  detail::NativeOnce([&]{return event.Call();},[&]()noexcept{s.Fail("native_cleanup_unwound");});return true;}
 if(s.lease->decision.phase==detail::Phase::Terminal)return false;
 try{s.SameOwner();}catch(...){s.Fail("world_or_receiver_scope_lost");return false;}
 if(s.lease->decision.phase==detail::Phase::Resolving){if(kind==s.expectedResolution&&!s.resolutionEntries){++s.resolutionEntries;detail::NativeOnce([&]{return event.Call();},[&]()noexcept{s.Fail("native_resolution_unwound");});return true;}s.Fail("unexpected_resolution_event");return false;}
 // Alarm3/4 initialization has already completed. Native input and scheduled
 // responses cannot race the single local decision; only explicit resolution
 // scope permits Alarm0/Other10 through.
 event.Override(true);++s.counts.suppressed;return true;
}
void NativeQuestionOwner::Tick(){auto& s=*impl_;if(!s.installed||s.shutdown||!s.Thread()||s.handling||s.calls.load()||!s.lease)return;
 if(s.lease->decision.phase==detail::Phase::Terminal){CInstance* current=nullptr;const auto id=s.lease->owner.id;if(!AurieSuccess(s.engine->GetInstanceObject(static_cast<std::int32_t>(id),current))||current!=s.lease->owner.instance){s.Drop();s.stage=s.failed?"terminal_unavailable":"native_removed";}return;}
 try{s.SameOwner();if(s.lease->decision.Expire(GetTickCount64()))++s.counts.expired;
  const auto phase=s.lease->decision.phase;if(phase!=detail::Phase::QueuedYes&&phase!=detail::Phase::QueuedNo)return;
  // An unrelated foreground native window owns its own focus/lifetime. Keep
  // the expired decision queued rather than run native cleanup across it.
  if(!s.SoleWindow()){s.stage="resolution_waiting_native_window";return;}
  std::string title,text;auto id=s.Instance(s.lease->owner);s.Shape(s.lease->owner.instance,id,title,text);Need(title==s.lease->title&&text==s.lease->text);s.Actions();
  s.EventBuiltin();const bool yes=phase==detail::Phase::QueuedYes;Need(s.lease->decision.Begin());s.resolutionEntries=0;s.expectedResolution=yes?Yes:No;s.destroyObserved=false;s.cleanupObserved=false;
  // event_perform uses the actual retained Self/Other. Native event code is
  // independently pinned by HandleCode; no action script/args are supplied.
  RValue result;const auto status=s.engine->CallBuiltinEx(result,"event_perform",s.lease->owner.instance,s.lease->owner.instance,{RValue(yes?2:7),RValue(yes?0:10)});
  Need(AurieSuccess(status)&&s.resolutionEntries==1&&s.destroyObserved&&s.cleanupObserved);
  CInstance* current=nullptr;Need(!AurieSuccess(s.engine->GetInstanceObject(static_cast<std::int32_t>(s.lease->owner.id),current))||current!=s.lease->owner.instance);
  if(yes)++s.counts.yes;else ++s.counts.no;s.Drop();s.stage=yes?"native_yes_cleaned":"native_no_cleaned";
 }catch(const Guard&){s.Fail("resolution_unavailable_no_replay");}catch(...){s.Fail("native_resolution_exception_no_replay");throw;}
}
std::optional<View> NativeQuestionOwner::CurrentView()const{const auto& s=*impl_;if(!s.Thread()||!s.lease||s.lease->decision.phase==detail::Phase::Terminal)return std::nullopt;const auto& q=*s.lease;const auto now=GetTickCount64();const auto remain=now<q.decision.deadline?(q.decision.deadline-now+999)/1000:0;return View{q.decision.token,q.title,q.text,static_cast<unsigned>(remain),q.decision.phase!=detail::Phase::Parked};}
std::optional<std::int64_t> NativeQuestionOwner::CurrentInstanceId()const noexcept{const auto& s=*impl_;if(!s.Thread()||!s.lease||s.lease->decision.phase==detail::Phase::Terminal)return std::nullopt;return s.lease->owner.id;}
bool NativeQuestionOwner::Submit(std::uint64_t token,bool yes){auto& s=*impl_;if(!s.Thread()||!s.installed||s.shutdown||s.failed||s.handling||s.calls.load()||!s.lease)return false;try{s.SameOwner();if(s.lease->decision.Expire(GetTickCount64()))++s.counts.expired;return s.lease->decision.Submit(token,yes);}catch(...){s.Fail("submit_scope_lost");return false;}}
bool NativeQuestionOwner::Owns(std::int64_t id)const noexcept{const auto& s=*impl_;return s.Thread()&&s.installed&&!s.shutdown&&s.lease&&s.lease->owner.id==id&&s.lease->decision.phase!=detail::Phase::Terminal;}
bool NativeQuestionOwner::CanShutdown()const noexcept{return !impl_->hooked&&!impl_->lease&&!impl_->calls.load()&&!impl_->handling;}
bool NativeQuestionOwner::Shutdown(){if(!CanShutdown())return false;impl_->shutdown=true;return true;}
Counts NativeQuestionOwner::GetCounts()const noexcept{return impl_->counts;}
const char* NativeQuestionOwner::Stage()const noexcept{return impl_->stage;}
RValue& NativeQuestionOwner::OverlayDispatch(CInstance* self,CInstance* other,RValue& result,int argc,RValue** args){auto* s=static_cast<Impl*>(activeState.load());if(!s||!s->overlayOriginal)std::terminate();
 struct Call{Impl* s;unsigned depth;explicit Call(Impl* x):s(x),depth(++x->calls){}~Call(){--s->calls;}} call{s};
 if(s->installed&&!s->shutdown&&s->Thread()&&call.depth==1&&argc==0&&s->lease&&s->lease->decision.phase!=detail::Phase::Terminal&&self==reinterpret_cast<CInstance*>(s->lease->control.m_Object)){
  try{s->SameOwner();
   // Exact pinned overlay prologue writes kind5/payload0 and leaves flags.
   // Preserve that result ABI without allocating or inventing a return value.
   result.m_Kind=VALUE_UNDEFINED;result.m_i64=0;++s->counts.overlaySuppressed;return result;
  }catch(...){s->Fail("overlay_owner_scope_lost");}
 }
 return s->overlayOriginal(self,other,result,argc,args);
}
}
