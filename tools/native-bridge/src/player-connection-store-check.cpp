#include "player-connection-store.hpp"
#include <windows.h>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace p=stonks::playerconnection;
int main(int argc,char** argv){try{
    if(argc!=2)throw std::runtime_error("fresh fixture path required");
    const auto root=std::filesystem::absolute(argv[1]);if(std::filesystem::exists(root))throw std::runtime_error("preserve existing fixture");
    std::filesystem::create_directories(root);unsigned checks=0;
    const auto check=[&](bool b,const char* label){if(!b)throw std::runtime_error(label);++checks;};
    p::Record r;r.world.fill(1);r.session.fill(2);r.host.fill(3);r.player.identity.fill(4);r.player.key.fill(171);r.address="127.0.0.1";r.port=49325;
    check(p::Valid(r),"valid connection");check(p::Load(root,r.world,r.player.identity).code==p::Code::Missing,"missing is not a different identity");
    for(const auto& address:{"","localhost","127.0.0","127.0.0.256","127.0.0.1|join","1.2.3.4.5","1.2.3.-1"}){
        auto bad=r;bad.address=address;check(!p::Valid(bad),"numeric IPv4 bounds");check(p::Store(root,bad).code==p::Code::Invalid,"invalid endpoint not persisted");
    }
    for(unsigned field=0;field<6;++field){auto bad=r;
        switch(field){case 0:bad.world={};break;case 1:bad.session={};break;case 2:bad.host={};break;case 3:bad.player.identity={};break;case 4:bad.player.key={};break;default:bad.port=0;}
        check(!p::Valid(bad),"nonzero authority/credential/port");
    }
    check(p::Store("relative",r).code==p::Code::StorageFailure,"relative root denied");
    const auto first=p::Store(root,r);if(first.code!=p::Code::Stored)std::cerr<<"store_stage="<<first.stage<<" native_error="<<first.nativeError<<'\n';
    check(first.code==p::Code::Stored,"first encrypted durable store");
    auto loaded=p::Load(root,r.world,r.player.identity);
    check(loaded.code==p::Code::Loaded&&loaded.record.has_value(),"actual Windows DPAPI roundtrip");
    check(p::SameAuthority(*loaded.record,r.world,r.session,r.host,r.player.identity)&&loaded.record->player.key==r.player.key,"identity and secret restored exactly");
    check(loaded.record->address==r.address&&loaded.record->port==r.port,"endpoint restored");
    check(p::MatchesJoin(*loaded.record,r.world,r.player.identity,r.address,r.port),"same profile and destination can retry Join");
    check(!p::MatchesJoin(r,r.world,r.player.identity,"127.0.0.2",r.port),"no saved identity to another address");
    check(!p::MatchesJoin(r,r.world,r.player.identity,r.address,49326),"no saved identity to another port");
    check(!p::MatchesJoin(r,r.session,r.player.identity,r.address,r.port),"no other world");
    check(!p::MatchesJoin(r,r.world,r.host,r.address,r.port),"no other player");
    auto changed=r.world;changed[0]^=1;
    check(!p::SameAuthority(r,changed,r.session,r.host,r.player.identity),"wrong world pin");
    changed=r.session;changed[0]^=1;check(!p::SameAuthority(r,r.world,changed,r.host,r.player.identity),"wrong session pin");
    changed=r.host;changed[0]^=1;check(!p::SameAuthority(r,r.world,r.session,changed,r.player.identity),"wrong host pin");
    changed=r.player.identity;changed[0]^=1;check(!p::SameAuthority(r,r.world,r.session,r.host,changed),"wrong player pin");
    check(p::Store(root,r).code==p::Code::Duplicate,"repeat does not rewrite identity");
    std::filesystem::path file;for(const auto& item:std::filesystem::directory_iterator(root))if(item.path().extension()==L".join")file=item.path();
    check(!file.empty(),"fixed record filename");
    std::ifstream input(file,std::ios::binary);std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(input)),{});input.close();
    check(std::search(bytes.begin(),bytes.end(),r.player.key.begin(),r.player.key.end())==bytes.end(),"secret absent from ciphertext");
    check(std::search(bytes.begin(),bytes.end(),r.address.begin(),r.address.end())==bytes.end(),"address encrypted too");
    for(unsigned field=0;field<3;++field){auto other=r;if(!field)other.session[0]^=1;else if(field==1)other.host[0]^=1;else other.player.key[0]^=1;
        check(p::Store(root,other).code==p::Code::Conflict,"different authority/key cannot replace record");
    }
    auto moved=r;moved.address="192.168.1.8";moved.port=49326;
    check(p::Store(root,moved).code==p::Code::Stored,"authenticated same identity may update endpoint");
    loaded=p::Load(root,r.world,r.player.identity);check(loaded.record&&loaded.record->address==moved.address&&loaded.record->port==moved.port,"atomic endpoint update retained authority");
    const auto pending=std::filesystem::path(file.native()+L".pending");{std::ofstream stream(pending,std::ios::binary);stream<<"interrupted";}
    check(p::Store(root,r).code==p::Code::StorageFailure,"interrupted pending record never truncated");
    loaded=p::Load(root,r.world,r.player.identity);check(loaded.record&&loaded.record->address==moved.address,"interrupted update preserves old committed record");
    check(DeleteFileW(pending.c_str())!=0,"remove only own known fixture pending file");
    const auto alias=root/L"alias";check(CreateHardLinkW(alias.c_str(),file.c_str(),nullptr)!=0,"fixture hardlink created");
    check(p::Load(root,r.world,r.player.identity).code==p::Code::Corrupt,"hardlink record denied");
    check(DeleteFileW(alias.c_str())!=0,"remove only own known fixture alias");
    {std::ofstream stream(file,std::ios::binary|std::ios::trunc);stream<<"corrupt";}
    check(p::Load(root,r.world,r.player.identity).code==p::Code::Corrupt,"damaged cipher denied");
    check(p::Store(root,r).code==p::Code::Corrupt,"corrupt record never silently replaced");
    std::cout<<checks<<" private player connection checks passed: real DPAPI, identity pins, endpoint update and interrupted write; no native gameplay proof\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
