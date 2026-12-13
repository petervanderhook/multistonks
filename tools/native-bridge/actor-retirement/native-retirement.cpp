#include "native-retirement.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <cwctype>
#include <mutex>
#include <thread>

namespace stonks::retirement {
namespace {
using namespace YYTK;using namespace Aurie;
void Need(bool value){if(!value)throw 1;}
bool Memory(const void* pointer,std::size_t bytes){auto at=reinterpret_cast<std::uintptr_t>(pointer);if(!at||bytes>UINTPTR_MAX-at)return false;const auto end=at+bytes;
 while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;const auto p=m.Protect&255;
  Need(p==PAGE_READONLY||p==PAGE_READWRITE||p==PAGE_WRITECOPY||p==PAGE_EXECUTE_READ||p==PAGE_EXECUTE_READWRITE||p==PAGE_EXECUTE_WRITECOPY);const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>at||m.RegionSize>UINTPTR_MAX-base||base+m.RegionSize<=at)return false;at=std::min(end,base+m.RegionSize);
 }return true;
}
double Numeric(const RValue& value){Need(value.m_Kind==VALUE_REAL||value.m_Kind==VALUE_INT32||value.m_Kind==VALUE_INT64);if(value.m_Kind==VALUE_INT64)Need(value.m_i64>=-static_cast<std::int64_t>(hostopening::MaxExactId)&&value.m_i64<=static_cast<std::int64_t>(hostopening::MaxExactId));const auto n=value.ToDouble();Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(hostopening::MaxExactId));return n;}
Number Copy(const RValue& value){Numeric(value);return {static_cast<unsigned>(value.m_Kind),value.m_Kind==VALUE_REAL?std::bit_cast<std::uint64_t>(value.m_Real):value.m_Kind==VALUE_INT32?static_cast<std::uint32_t>(value.m_i32):static_cast<std::uint64_t>(value.m_i64)};}
std::int64_t Id(const RValue& value){if(value.m_Kind==VALUE_REF){const auto n=value.ToInt64();Need(n>=0&&n<=INT32_MAX);return n;}const auto n=Numeric(value);Need(n>=0&&n<=INT32_MAX&&std::floor(n)==n);return static_cast<std::int64_t>(n);}
bool Flag(const RValue& value){const auto n=value.m_Kind==VALUE_BOOL?value.ToDouble():Numeric(value);Need(n==0||n==1);return n==1;}
std::wstring Lower(std::wstring value){std::transform(value.begin(),value.end(),value.begin(),[](wchar_t c){return static_cast<wchar_t>(towlower(c));});return value;}
struct DirectoryPin{HANDLE value=INVALID_HANDLE_VALUE;explicit DirectoryPin(HANDLE h):value(h){}~DirectoryPin(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}DirectoryPin(const DirectoryPin&)=delete;DirectoryPin&operator=(const DirectoryPin&)=delete;DirectoryPin(DirectoryPin&& p)noexcept:value(p.value){p.value=INVALID_HANDLE_VALUE;}};
std::vector<DirectoryPin> NativePins(std::filesystem::path root){Need(root.is_absolute()&&root==root.lexically_normal()&&root.native().size()<=240&&root.root_name().native().size()==2&&root.root_name().native()[1]==L':');root.make_preferred();std::vector<DirectoryPin> pins;auto current=root.root_path();std::vector<std::filesystem::path> paths{current};for(const auto& part:root.relative_path()){current/=part;paths.push_back(current);}Need(paths.size()>1);
 for(const auto& path:paths){auto expected=Lower(L"\\\\?\\"+path.native());while(expected.size()>7&&expected.back()==L'\\')expected.pop_back();DirectoryPin pin(CreateFileW((L"\\\\?\\"+path.native()).c_str(),FILE_LIST_DIRECTORY|FILE_TRAVERSE|FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));Need(pin.value!=INVALID_HANDLE_VALUE);BY_HANDLE_FILE_INFORMATION info{};Need(GetFileInformationByHandle(pin.value,&info)&&(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&!(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT));std::wstring final(32768,L'\0');const auto length=GetFinalPathNameByHandleW(pin.value,final.data(),static_cast<DWORD>(final.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);Need(length&&length<final.size());final.resize(length);while(final.size()>7&&final.back()==L'\\')final.pop_back();Need(Lower(final)==expected);pins.push_back(std::move(pin));}return pins;
}
}
struct NativeRetirementCoordinator::Impl {
 YYTKInterface* engine=nullptr;bool steam=false,optIn=false,bound=false,providerActive=false,stopped=false,lookupComplete=false,storageHealthy=false;
 DWORD thread=0;Callbacks callbacks;std::filesystem::path privateRoot,nativeRoot;std::optional<Binding> binding;
 struct Boundary {CInstance* self=nullptr;Binding binding;NativeState before;};std::optional<Boundary> active;
 detail::Lifecycle lifecycle;Code code=Code::Unavailable;const char* stage="disabled";std::array<unsigned char,32> prologue{};
 std::mutex mutex;std::condition_variable condition;std::thread worker;bool workerStop=false,workerFailed=false;
 std::optional<Loss> pending;std::optional<StorageResult> completed;
 bool Thread()const{return thread&&GetCurrentThreadId()==thread;}
 std::uint64_t Entry()const{return steam?0x1c50a80:0x1c1d8e0;}
 std::optional<Binding> Current(){if(!callbacks.currentSavedActor||providerActive)return {};providerActive=true;struct Exit{bool& value;~Exit(){value=false;}}exit{providerActive};return callbacks.currentSavedActor();}
 void CurrentMatches(){const auto actual=Current();Need(binding&&actual&&*binding==*actual&&detail::ValidBinding(*actual));}
 void PinBody(){stage="pin_whole_other10";auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));auto* entry=base+Entry();const auto size=steam?0x1a9344u:0x1a9b04u;Need(base&&Memory(entry,size));MEMORY_BASIC_INFORMATION memory{};Need(VirtualQuery(entry,&memory,sizeof(memory))&&memory.Type==MEM_IMAGE&&memory.AllocationBase==base);std::array<unsigned char,32> hash{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,entry,size,hash.data(),32)>=0);
  const char* expected=steam?"baadb50a38c2e633564473352c48782774badf40329866f72cacc6a6a6e20168":"85cbea458f4544e330fbe32a5ab6c2c6b80a16d2e0a883c2f75afb6cd6805fc5";constexpr char hex[]="0123456789abcdef";for(unsigned i=0;i<32;++i)Need(expected[i*2]==hex[hash[i]>>4]&&expected[i*2+1]==hex[hash[i]&15]);std::memcpy(prologue.data(),entry,prologue.size());
 }
 bool BoundaryCode(CCode* actual){constexpr char name[]="gml_Object_o_control_Other_10";if(!Memory(actual,sizeof(*actual))||!Memory(actual->m_Functions,sizeof(YYGMLFuncs)))return false;const auto text=actual->GetName();if(!Memory(text,sizeof(name))||std::memcmp(text,name,sizeof(name)))return false;auto* entry=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+Entry();return reinterpret_cast<void*>(actual->m_Functions->m_CodeFunction)==entry&&Memory(entry,prologue.size())&&!std::memcmp(entry,prologue.data(),prologue.size());}
 RValue Global(const char* name){Need(Flag(engine->CallBuiltin("variable_global_exists",{RValue(name)})));return engine->CallBuiltin("variable_global_get",{RValue(name)});}
 RValue Member(const RValue& self,const char* name){Need(Flag(engine->CallBuiltin("variable_instance_exists",{self,RValue(name)})));return engine->CallBuiltin("variable_instance_get",{self,RValue(name)});}
 NativeState Capture(CInstance* self,const Binding& expected){stage="native_saved_actor_identity";Need(binding&&expected==*binding);CurrentMatches();const RValue key(expected.controller);Need(Flag(engine->CallBuiltin("instance_exists",{key}))&&Id(Member(key,"id"))==expected.controller);
  const auto object=engine->CallBuiltin("asset_get_index",{RValue("o_control")});Need(Numeric(engine->CallBuiltin("instance_number",{object}))==1);const auto sole=engine->CallBuiltin("instance_find",{object,RValue(0)});Need(Id(Member(sole,"id"))==expected.controller&&Id(Member(key,"object_index"))==Id(object));
  Need(Memory(self,sizeof(CInstance)));RValue actualId;Need(AurieSuccess(engine->GetBuiltin("id",self,NULL_INDEX,actualId))&&Id(actualId)==expected.controller&&Numeric(Member(key,"onlyload"))<0);
  stage="native_saved_slot";const auto slot=Global("current_save_slot");Need(slot.m_Kind==VALUE_STRING);const auto wanted="saveslot_"+std::to_string(expected.actor.slot);const auto length=Numeric(engine->CallBuiltin("string_byte_length",{slot}));const auto* text=slot.ToCString();Need(length==wanted.size()&&Memory(text,wanted.size()+1)&&!std::memcmp(text,wanted.c_str(),wanted.size()+1));
  stage="native_loss_and_raw_dates";const auto flag=Global("totalbankrupt"),global=Global("mydata"),local=Member(key,"mydatetime");const auto n=Numeric(flag);Need((n==0||n==1)&&Numeric(global)>0&&Numeric(local)>0);return {Copy(flag),Copy(global),Copy(local)};
 }
 bool HistoricalLost(){CurrentMatches();Need(binding.has_value());const RValue key(binding->controller);if(!Flag(engine->CallBuiltin("instance_exists",{key})))return false;
  const auto object=engine->CallBuiltin("asset_get_index",{RValue("o_control")});Need(Numeric(engine->CallBuiltin("instance_number",{object}))==1&&Id(Member(key,"id"))==binding->controller&&Id(Member(key,"object_index"))==Id(object)&&Numeric(Member(key,"onlyload"))<0);
  const auto slot=Global("current_save_slot");Need(slot.m_Kind==VALUE_STRING);const auto wanted="saveslot_"+std::to_string(binding->actor.slot);const auto* text=slot.ToCString();Need(Numeric(engine->CallBuiltin("string_byte_length",{slot}))==wanted.size()&&Memory(text,wanted.size()+1)&&!std::memcmp(text,wanted.c_str(),wanted.size()+1));return Numeric(Global("totalbankrupt"))==1;
 }
 void Publish(StorageResult result,bool terminal=false){std::lock_guard lock(mutex);workerFailed=workerFailed||terminal;completed=std::move(result);}
 void Work(Actor actor)noexcept{try{
   if(!detail::DisjointRoots(privateRoot,nativeRoot)){StorageResult failure;failure.code=Code::WrongBinding;failure.stage="private_native_roots_not_disjoint";Publish(failure,true);return;}
   auto nativePins=NativePins(nativeRoot); // Metadata only; never opens native save files.
   auto initial=detail::Read(privateRoot,actor);const bool bad=initial.code!=Code::Missing&&initial.code!=Code::AlreadyRetired;Publish(std::move(initial),bad);if(bad)return;
   for(;;){std::optional<Loss> job;{std::unique_lock lock(mutex);condition.wait(lock,[&]{return workerStop||pending.has_value();});if(!pending){if(workerStop)return;continue;}job=std::move(pending);pending.reset();}
    auto result=detail::Persist(privateRoot,*job);const bool failed=result.code!=Code::Stored&&result.code!=Code::Duplicate&&result.code!=Code::AlreadyRetired;Publish(std::move(result),failed);if(failed)return;
   }
  }catch(...){StorageResult failure;failure.code=Code::StorageFailure;failure.stage="worker_exception";Publish(failure,true);}
 }
 void Queue(const Loss& loss){std::lock_guard lock(mutex);Need(!workerStop&&!workerFailed&&!pending);pending=loss;condition.notify_one();}
};
NativeRetirementCoordinator::NativeRetirementCoordinator(YYTKInterface* engine,bool steam,const std::filesystem::path& root,const std::filesystem::path& native,Callbacks callbacks,bool enabled):impl_(std::make_unique<Impl>()){impl_->engine=engine;impl_->steam=steam;impl_->privateRoot=root;impl_->nativeRoot=native;impl_->callbacks=std::move(callbacks);impl_->optIn=enabled;}
NativeRetirementCoordinator::~NativeRetirementCoordinator(){if(!CanShutdown()){impl_.release();return;}Shutdown();}
bool NativeRetirementCoordinator::BindEngineThread(DWORD thread){auto& s=*impl_;if(!s.optIn||!s.engine||!thread||GetCurrentThreadId()!=thread||(s.thread&&s.thread!=thread)||s.active||s.stopped)return false;
 try{const auto actual=s.Current();Need(actual&&detail::ValidBinding(*actual)&&actual->edition==(s.steam?hostopening::Edition::Steam:hostopening::Edition::Gog));if(s.bound)return s.binding==actual&&s.Thread();s.thread=thread;s.PinBody();Need(s.lifecycle.Bind(actual->actor));s.binding=actual;s.bound=true;s.code=Code::Watching;s.stage="watching_native_original_loss";s.worker=std::thread([state=&s,actor=actual->actor]{state->Work(actor);});return true;}catch(...){s.bound=false;s.code=Code::Unavailable;s.stage="bind_rejected";return false;}}
bool NativeRetirementCoordinator::BeforeOther10(CInstance* self,CCode* code,bool already)noexcept{auto& s=*impl_;if(!s.optIn||!s.bound||!s.Thread()||s.stopped||s.active||already||s.lifecycle.Fenced())return false;
 try{if(!s.BoundaryCode(code)){s.code=Code::WrongBoundary;return false;}s.CurrentMatches();const auto before=s.Capture(self,*s.binding);if(!detail::ZeroFlag(before.bankrupt)){s.lifecycle.AlreadyLostWithoutReceipt();s.code=Code::Unavailable;s.stage="already_lost_no_fresh_transition_record";return false;}s.active=Impl::Boundary{self,*s.binding,before};s.stage="whole_native_loss_boundary_active";return true;}catch(...){s.code=Code::Unavailable;s.stage="native_loss_precheck_failed";return false;}}
void NativeRetirementCoordinator::AfterOther10(bool normal)noexcept{auto& s=*impl_;if(!s.Thread()||!s.active)return;const auto boundary=std::move(*s.active);s.active.reset();if(!normal){s.lifecycle.OriginalAborted();s.code=Code::Unavailable;s.stage="native_original_aborted_no_loss_receipt";return;}
 try{const auto after=s.Capture(boundary.self,boundary.binding);Loss loss{boundary.binding,s.Entry(),boundary.before,after};if(!detail::ValidLoss(loss)){s.code=Code::Watching;s.stage="normal_original_no_loss_transition";return;}
  Need(s.lifecycle.AcceptValidatedLoss(loss)==Code::Observed);s.code=Code::Observed;s.stage="actual_native_loss_observed";s.Queue(loss);s.code=Code::Queued;s.stage="retirement_queued_not_durable";
 }catch(...){s.lifecycle.OriginalAborted();s.code=Code::Unavailable;s.stage="native_loss_postcheck_or_queue_failed";}}
void NativeRetirementCoordinator::Tick()noexcept{auto& s=*impl_;if(!s.Thread()||!s.bound||s.stopped)return;try{
  if(!s.active&&!s.lifecycle.Fenced()&&s.HistoricalLost()){s.lifecycle.AlreadyLostWithoutReceipt();s.code=Code::Unavailable;s.stage="historical_native_loss_no_fresh_transition";}
  std::optional<StorageResult> result;{std::lock_guard lock(s.mutex);result=std::move(s.completed);s.completed.reset();}if(!result)return;s.code=result->code;s.stage=result->stage;s.lookupComplete=true;s.storageHealthy=result->code==Code::Missing||result->code==Code::Stored||result->code==Code::Duplicate||result->code==Code::AlreadyRetired;
  if(result->record){const auto accepted=s.lifecycle.AcceptStored(*result->record);Need(accepted==Code::Stored||accepted==Code::AlreadyRetired);}
 }catch(...){s.code=Code::Unavailable;s.stage="retirement_ack_wrong_binding";}}
std::optional<Notice> NativeRetirementCoordinator::TakeReplacementNotice()noexcept{auto& s=*impl_;return s.Thread()&&s.bound?s.lifecycle.TakeNotice():std::nullopt;}
bool NativeRetirementCoordinator::BlocksPrivateActions(const Actor& actor)const noexcept{const auto& s=*impl_;return s.Thread()&&s.bound&&s.binding&&detail::SameActor(s.binding->actor,actor)&&(!s.lookupComplete||!s.storageHealthy||s.lifecycle.Blocks(actor));}
std::optional<Record> NativeRetirementCoordinator::DurableRetirement()const{const auto& s=*impl_;return s.Thread()&&s.bound?s.lifecycle.Durable():std::nullopt;}
Status NativeRetirementCoordinator::Inspect()const noexcept{const auto& s=*impl_;Status out;if(!s.Thread())return out;out.code=s.code;out.stage=s.stage;out.bound=s.bound;out.boundaryActive=s.active.has_value();out.lostIncarnationFenced=s.lifecycle.Fenced();out.durableRetirement=s.lifecycle.Durable().has_value();out.worldAuthorityRetained=s.bound;out.initialLookupComplete=s.lookupComplete;out.storageHealthy=s.storageHealthy;out.privateActionsBlocked=s.bound&&(!s.lookupComplete||!s.storageHealthy||s.lifecycle.Fenced());return out;}
bool NativeRetirementCoordinator::CanShutdown()const noexcept{const auto& s=*impl_;return !s.active&&!s.providerActive&&(!s.thread||s.Thread());}
void NativeRetirementCoordinator::Shutdown()noexcept{if(!impl_)return;auto& s=*impl_;if(!CanShutdown())return;try{{std::lock_guard lock(s.mutex);s.workerStop=true;}s.condition.notify_all();if(s.worker.joinable())s.worker.join();s.stopped=true;s.code=Code::Stopped;s.stage="stopped";}catch(...){}}
}
