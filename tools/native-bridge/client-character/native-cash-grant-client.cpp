#include "native-cash-grant-client.hpp"
#include "client-custody-protocol.hpp"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace stonks::cashgrant {
namespace {
bool Same(const game::JoinBootstrap& a,const game::JoinBootstrap& b){
    return a.session==b.session&&a.player==b.player&&a.connectionGeneration==b.connectionGeneration&&a.permit==b.permit;
}
Context ContextOf(const game::JoinBootstrap& b){const auto& p=b.permit;
    return {b.session,p.world,b.player,p.configurationRevision,p.creationEpoch,p.incarnation,p.startingCash};
}
}
NativeCashGrantClient::NativeCashGrantClient(game::NativeSessionBridge& session,std::function<void(const std::string&)> log)
    :session_(session),log_(std::move(log)){}
std::optional<game::JoinBootstrap> NativeCashGrantClient::Source(const clientcharacter::JoinWorld& join)const{
    if(!thread_||thread_!=GetCurrentThreadId())return {};
    const auto live=session_.GetJoinBootstrap();if(!live)return {};
    const auto& a=join.authority;const auto& p=live->permit;
    if(a.session!=live->session||a.player!=live->player||a.remoteWorld!=p.world||a.remoteHost!=p.host
        ||a.connectionGeneration!=live->connectionGeneration||a.configurationRevision!=p.configurationRevision
        ||a.creationEpoch!=p.creationEpoch||a.incarnation!=p.incarnation||a.playerLimit!=p.playerLimit)return {};
    return live;
}
void NativeCashGrantClient::Fail(const char* message){fact_.reset();failure_=message;
    if(log_)log_("native_cash_grant_client phase=failed financial_ready=0");}
void NativeCashGrantClient::Tick(std::uint32_t thread){
    if(!thread||thread!=GetCurrentThreadId()||(thread_&&thread_!=thread))return;thread_=thread;
    if(!pending_)return;
    const auto result=session_.TakeNativeActionResultFor(pending_);if(!result)return;
    pending_=0;
    if(!owner_||!Same(result->source,*owner_)){Fail("The character connection changed. Rejoin the world.");return;}
    if(result->delivery==game::NativeActionDelivery::OutcomeUnknown){nextAttempt_=GetTickCount64()+500;return;}
    const auto fact=Decode(result->json);
    if(fact){if(!Matches(*fact,ContextOf(*owner_))){Fail("The host returned a different character grant.");return;}
        fact_=fact;failure_.reset();if(log_)log_("native_cash_grant_client phase=granted financial_ready=0");return;}
    const auto error=clientcustody::ReadError(result->json);
    if(error&&*error=="native_cash_grant_returning"){
        Fail("This world already has your character. Rejoin using its existing multiplayer save.");return;
    }
    if(error&&(*error=="native_cash_grant_unavailable"||*error=="custody_world_not_ready"
        ||*error=="Unavailable"||*error=="StorageFailure")){
        nextAttempt_=GetTickCount64()+500;return;
    }
    Fail("The host could not verify this character's opening grant.");
}
bool NativeCashGrantClient::Request(const clientcharacter::JoinWorld& join){
    const auto source=Source(join);if(!source)return false;
    if(!owner_||!Same(*owner_,*source)){
        // An old owner keeps its result until Tick consumes it, including an
        // unknown disconnect outcome. Never steal another native RPC's reply.
        if(pending_)return false;
        owner_=source;fact_.reset();failure_.reset();attempts_=0;nextAttempt_=0;
    }
    if(failure_)return false;if(fact_||pending_)return true;
    if(GetTickCount64()<nextAttempt_)return false;
    if(attempts_>=8){Fail("The host cannot prepare starting cash yet. Rejoin after the host is ready.");return false;}
    const auto& p=source->permit;
    const auto json=std::string("{\"kind\":\"native_cash_grant\",\"configurationRevision\":")+std::to_string(p.configurationRevision)
        +",\"creationEpoch\":"+std::to_string(p.creationEpoch)+",\"incarnation\":"+std::to_string(p.incarnation)+"}";
    const auto id=session_.SubmitNativeAction(json);if(!id)return false;
    pending_=*id;++attempts_;if(log_)log_("native_cash_grant_client phase=requested financial_ready=0");return true;
}
std::optional<Fact> NativeCashGrantClient::Read(const clientcharacter::JoinWorld& join)const{
    const auto source=Source(join);if(!source||!owner_||!Same(*source,*owner_)||!fact_||!Matches(*fact_,ContextOf(*source)))return {};
    return fact_;
}
std::optional<std::string> NativeCashGrantClient::Failure(const clientcharacter::JoinWorld& join)const{
    const auto source=Source(join);return source&&owner_&&Same(*source,*owner_)?failure_:std::nullopt;
}
}
