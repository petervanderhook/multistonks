#include "world-owner-control.hpp"
#include <iostream>
#include <stdexcept>
namespace w=stonks::worldcontrol;
int main(){try{
    unsigned checks=0;const auto check=[&](bool b){if(!b)throw std::runtime_error("owner control guard failed");++checks;};
    const auto status=w::Decode(R"({"kind":"world_owner_status","schema":1})");check(status&&status->kind==w::Kind::Status);
    const auto invite=w::Decode(R"({"kind":"world_owner_invitation","schema":1,"index":1})");check(invite&&invite->index==1);
    const auto save=w::Decode(R"({"kind":"world_owner_save","schema":1})"),saved=w::Decode(R"({"kind":"world_owner_save_status","schema":1})");
    check(save&&save->kind==w::Kind::Save);check(saved&&saved->kind==w::Kind::SaveStatus);
    check(!w::Decode(R"({"kind":"world_owner_save","schema":1,"path":"anywhere"})"));
    check(!w::Decode(R"({"kind":"world_owner_save","schema":1,"script":"savegame"})"));
    check(!w::CanInvite(*save,true,3));
    for(const auto text:{R"({"kind":"world_owner_invitation","schema":1,"index":0})",R"({"kind":"world_owner_invitation","schema":1,"index":200})",
        R"({"kind":"world_owner_invitation","schema":1,"index":-1})",R"({"kind":"world_owner_invitation","schema":1,"index":1.5})",
        R"({"kind":"world_owner_invitation","schema":1,"index":1,"owner":1})",R"({"kind":"world_owner_status","schema":2})",
        R"({"kind":"world_owner_status","schema":1,"identity":"creator"})",R"({"kind":"world_owner_status","schema":1,"schema":1})",
        R"({"kind":"other","schema":1})"})check(!w::Decode(text));
    w::Key session{},creator{},guest{},empty{},foreign{};session[0]=1;creator[0]=2;guest[0]=3;foreign[0]=4;
    check(w::Owns(true,session,session,creator,creator,1,3));
    check(!w::Owns(false,session,session,creator,creator,1,3)); // Ordinary host's first guest is NOT its owner.
    check(!w::Owns(true,session,session,creator,guest,1,3));
    check(!w::Owns(true,session,foreign,creator,creator,1,3));
    check(!w::Owns(true,empty,empty,creator,creator,1,3));
    check(!w::Owns(true,session,session,empty,empty,1,3));
    check(!w::Owns(true,session,session,creator,creator,0,3));
    check(!w::Owns(true,session,session,creator,creator,1,0));
    check(w::Owns(true,session,session,creator,creator,1,8));
    check(!w::Owns(true,session,session,creator,creator,1,201));
    const auto last=w::Decode(R"({"kind":"world_owner_invitation","schema":1,"index":199})");
    check(last&&w::CanInvite(*last,true,200));
    const auto seventh=w::Decode(R"({"kind":"world_owner_invitation","schema":1,"index":7})");
    check(seventh&&w::CanInvite(*seventh,true,8));
    check(!w::CanInvite(*seventh,false,8)&&!w::CanInvite(*seventh,true,7)&&!w::CanInvite(*seventh,true,201));
    check(w::CanInvite(*invite,true,3));check(!w::CanInvite(*invite,false,3));
    check(!w::CanInvite({w::Kind::Invitation,0},true,3));check(!w::CanInvite({w::Kind::Invitation,3},true,3));
    check(!w::CanInvite(*status,true,3));
    std::cout<<"PASS "<<checks<<" compiled owner identity/session/mode and strict DATA checks; no native gameplay proof\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
