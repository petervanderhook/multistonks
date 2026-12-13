#include "native-checkpoint-reconcile.hpp"

namespace stonks::nativecheckpointreconcile {
namespace {
bool Same(const game::JoinBootstrap& a,const game::JoinBootstrap& b){return a.session==b.session&&a.player==b.player&&a.connectionGeneration==b.connectionGeneration&&a.permit==b.permit;}
detail::Io SessionIo(game::NativeSessionBridge& session,Callbacks callbacks){detail::Io io;
 io.current=[&session,callbacks=std::move(callbacks)]()->std::optional<detail::CurrentSource>{const auto before=session.GetJoinBootstrap();if(!before||!callbacks.joinedWorld||!callbacks.authenticatedWorldSnapshot)return {};
  const auto joined=callbacks.joinedWorld();const auto world=callbacks.authenticatedWorldSnapshot();const auto after=session.GetJoinBootstrap();if(!joined||!world||!after||!Same(*before,*after))return {};return detail::CurrentSource{*before,*joined,*world};};
 io.submit=[&session](std::string_view readonlyRequest){return session.SubmitNativeAction(readonlyRequest);};
 io.take=[&session](std::uint64_t expected){return session.TakeNativeActionResultFor(expected);};return io;
}
}
NativeCheckpointReconcile::NativeCheckpointReconcile(game::NativeSessionBridge& session,Callbacks callbacks):coordinator_(SessionIo(session,std::move(callbacks))){}
bool NativeCheckpointReconcile::Thread()const noexcept{return thread_&&GetCurrentThreadId()==thread_;}
bool NativeCheckpointReconcile::BindEngineThread(DWORD thread)noexcept{if(!thread||thread!=GetCurrentThreadId()||running_||(thread_&&thread_!=thread))return false;thread_=thread;return true;}
Code NativeCheckpointReconcile::Arm(const clientcheckpoint::Observation& history,const clientreconcile::JournalInventory& inventory)noexcept{if(!Thread())return Code::WrongThread;if(running_)return Code::WrongOrder;running_=true;struct Done{bool& b;~Done(){b=false;}}done{running_};return coordinator_.Arm(history,inventory,GetTickCount64());}
Code NativeCheckpointReconcile::ArmHistory(const clientcheckpointstore::History& history,const clientreconcile::JournalInventory& inventory,std::span<const ownerrelease::Record> releases,std::optional<PendingAcceptance> pending)noexcept{if(!Thread())return Code::WrongThread;if(running_)return Code::WrongOrder;running_=true;struct Done{bool& b;~Done(){b=false;}}done{running_};return coordinator_.ArmHistory(history,inventory,GetTickCount64(),releases,std::move(pending));}
Code NativeCheckpointReconcile::Tick()noexcept{if(!Thread())return Code::WrongThread;if(running_)return Code::WrongOrder;running_=true;struct Done{bool& b;~Done(){b=false;}}done{running_};return coordinator_.Tick(GetTickCount64());}
Result NativeCheckpointReconcile::Evidence()const noexcept{try{if(Thread())return coordinator_.Evidence();}catch(...){}Result result;result.code=Code::WrongThread;return result;}
}
