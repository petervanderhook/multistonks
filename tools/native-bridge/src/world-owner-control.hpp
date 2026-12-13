#pragma once
#include "../session-limits.hpp"
#include "../gameplay/action-json.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

namespace stonks::worldcontrol {
using Key=std::array<unsigned char,16>;
enum class Kind {Status,Invitation,Save,SaveStatus};
struct Request {Kind kind=Kind::Status;unsigned index=0;};
inline std::optional<Request> Decode(std::string_view text){
    namespace j=gameplay::actionjson;
    const auto object=j::Parse(text);if(!object)return {};
    const auto kind=j::String(*object,"kind");if(!kind||j::Integer(*object,"schema")!=1)return {};
    if(*kind=="world_owner_status"&&j::ExactKeys(*object,{"kind","schema"}))return Request{};
    if(*kind=="world_owner_save"&&j::ExactKeys(*object,{"kind","schema"}))return Request{Kind::Save,0};
    if(*kind=="world_owner_save_status"&&j::ExactKeys(*object,{"kind","schema"}))return Request{Kind::SaveStatus,0};
    if(*kind=="world_owner_invitation"&&j::ExactKeys(*object,{"kind","schema","index"})){
        const auto index=j::Integer(*object,"index");if(index&&*index>0&&*index<stonks::PlayerCapacity)return Request{Kind::Invitation,static_cast<unsigned>(*index)};
    }
    return {};
}
inline bool Owns(bool ownedWorker,const Key& liveSession,const Key& requestSession,
    const Key& creator,const Key& requester,std::uint64_t connection,unsigned invitations){
    const auto nonzero=[](const Key& k){return std::any_of(k.begin(),k.end(),[](auto b){return b!=0;});};
    return ownedWorker&&connection&&invitations>=1&&invitations<=stonks::PlayerCapacity&&nonzero(liveSession)&&nonzero(creator)
        &&liveSession==requestSession&&creator==requester;
}
inline bool CanInvite(const Request& request,bool owner,unsigned invitations){
    // Identity zero is the creator's private credential, never a shareable invite.
    return owner&&invitations<=stonks::PlayerCapacity&&request.kind==Kind::Invitation&&request.index>0&&request.index<invitations;
}
}
