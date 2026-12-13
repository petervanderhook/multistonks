#include "native-host-origin.hpp"
#include <mutex>
#include <thread>

namespace stonks::hostorigin {
struct NativeHostOrigin::Impl {
 std::filesystem::path privateRoot,nativeRoot;Callbacks callbacks;bool enabled=false,queued=false,stopped=false,active=false,provider=false,failed=false;DWORD thread=0;
 std::optional<Facts> expected;std::optional<Record> durable;Code code=Code::Disabled;const char* stage="disabled";
 std::mutex mutex;std::optional<StorageResult> completed;std::thread worker;
 bool Thread()const noexcept{return thread&&thread==GetCurrentThreadId();}
 std::optional<SavedHost> Source(){if(provider||!callbacks.savedHost)return {};provider=true;struct Leave{bool& b;~Leave(){b=false;}}leave{provider};return callbacks.savedHost();}
};
NativeHostOrigin::NativeHostOrigin(std::filesystem::path privateRoot,std::filesystem::path nativeRoot,Callbacks callbacks,bool enabled):impl_(std::make_unique<Impl>()){impl_->privateRoot=std::move(privateRoot);impl_->nativeRoot=std::move(nativeRoot);impl_->callbacks=std::move(callbacks);impl_->enabled=enabled;if(enabled){impl_->code=Code::WaitingSource;impl_->stage="waiting_actual_saved_host_source";}}
NativeHostOrigin::~NativeHostOrigin(){if(!CanShutdown()){impl_.release();return;}Shutdown();}
void NativeHostOrigin::Tick(DWORD thread)noexcept{auto& s=*impl_;if(!s.enabled||s.stopped||s.active||s.provider||s.failed||!thread||GetCurrentThreadId()!=thread||(s.thread&&s.thread!=thread))return;s.thread=thread;s.active=true;struct Leave{bool& b;~Leave(){b=false;}}leave{s.active};try{
 std::optional<StorageResult> complete;{std::lock_guard lock(s.mutex);complete=std::move(s.completed);s.completed.reset();}if(complete){s.code=complete->code;s.stage=complete->stage;if((complete->code!=Code::Stored&&complete->code!=Code::Duplicate)||!complete->record||!s.expected||complete->record->facts!=*s.expected||!detail::Encode(*complete->record)){s.failed=true;s.durable.reset();return;}const auto current=s.Source();if(!current||!detail::Current(*complete->record,*current)){s.failed=true;s.code=Code::InvalidSource;s.stage="origin_ack_current_source_changed";return;}s.durable=complete->record;return;}
 if(s.queued||s.durable)return;const auto source=s.Source();if(!source)return;const auto facts=detail::FromSaved(*source);if(!facts){s.failed=true;s.code=Code::InvalidSource;s.stage="saved_host_source_rejected";return;}s.expected=facts;s.queued=true;s.code=Code::Queued;s.stage="explicit_initial_origin_queued";
 s.worker=std::thread([state=&s,facts=*facts,existingOnly=source->resumedNative]{auto result=detail::RegisterInitial(state->privateRoot,state->nativeRoot,facts,existingOnly);std::lock_guard lock(state->mutex);state->completed=std::move(result);});
 }catch(...){s.failed=true;s.durable.reset();s.code=Code::StorageFailure;s.stage="origin_callback_or_worker_failed";}}
std::optional<retirement::Binding> NativeHostOrigin::CurrentBinding()noexcept{auto& s=*impl_;if(!s.Thread()||!s.enabled||s.stopped||s.failed||s.active||s.provider||!s.durable)return {};s.active=true;struct Leave{bool& b;~Leave(){b=false;}}leave{s.active};try{const auto current=s.Source();return current?detail::Current(*s.durable,*current):std::nullopt;}catch(...){return {};}}
Status NativeHostOrigin::Inspect()const noexcept{const auto& s=*impl_;Status out;if(s.thread&&!s.Thread()){out.code=Code::WrongThread;out.stage="wrong_thread";return out;}out.code=s.code;out.stage=s.stage;out.queued=s.queued&&!s.durable&&!s.failed;out.durableInitialOrigin=s.durable.has_value();return out;}
bool NativeHostOrigin::CanShutdown()const noexcept{const auto& s=*impl_;return !s.active&&!s.provider&&(!s.thread||s.Thread());}
void NativeHostOrigin::Shutdown()noexcept{if(!impl_||!CanShutdown())return;auto& s=*impl_;try{if(s.worker.joinable())s.worker.join();s.stopped=true;s.code=Code::Stopped;s.stage="stopped";}catch(...){}}
}
