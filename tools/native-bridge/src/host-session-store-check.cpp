#include "host-session-store.hpp"
#include <windows.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <algorithm>
namespace h=stonks::hostsession;
unsigned checks=0;
void Check(bool yes,const char* why){++checks;if(!yes)throw std::runtime_error(why);}
std::filesystem::path File(const std::filesystem::path& root,const stonks::transport::SessionId& id){constexpr char hex[]="0123456789abcdef";std::string n;for(auto b:id){n+=hex[b>>4];n+=hex[b&15];}return root/(n+".host");}
bool Equal(const h::Record& a,const h::Record& b){if(a.session!=b.session||a.host!=b.host||a.guests.size()!=b.guests.size())return false;for(std::size_t i=0;i<a.guests.size();++i)if(a.guests[i].identity!=b.guests[i].identity||a.guests[i].key!=b.guests[i].key)return false;return true;}
int wmain(int argc,wchar_t** argv){try{
    Check(argc==2,"fixture root required");const auto root=std::filesystem::absolute(argv[1]).lexically_normal();Check(std::filesystem::create_directory(root),"fresh fixture root");
    Check(!h::Generate(1)&&!h::Generate(201),"player count bounds");
    Check(!h::Generate(1,true)&&!h::Generate(201,true),"worker human count bounds");
    for(bool worker:{false,true})for(unsigned players:{2u,3u,4u,5u,6u,7u,8u,200u}){
        auto generated=h::Generate(players,worker);Check(generated&&h::Valid(*generated),"OS generated bounded roster");const auto& r=*generated;
        Check(r.guests.size()==players-(worker?0:1),"worker never consumes a player slot");
        Check(h::Load(root,r.session).code==h::Code::Missing,"missing is not synthesized");
        const auto stored=h::Store(root,r);if(stored.code!=h::Code::Stored)std::cerr<<"Store stage="<<stored.stage<<" error="<<stored.nativeError<<'\n';
        Check(stored.code==h::Code::Stored,"real DPAPI durable store");
        auto loaded=h::Load(root,r.session);Check(loaded.code==h::Code::Loaded&&loaded.record&&Equal(r,*loaded.record),"real DPAPI exact roundtrip");
        Check(h::Store(root,r).code==h::Code::Conflict,"immutable duplicate refuses overwrite");
        std::ifstream in(File(root,r.session),std::ios::binary);std::vector<unsigned char> cipher((std::istreambuf_iterator<char>(in)),{});in.close();
        for(const auto& c:r.guests)Check(std::search(cipher.begin(),cipher.end(),c.key.begin(),c.key.end())==cipher.end(),"secret key absent from encrypted file");
        auto lease=h::Lease::Acquire(root,r.session);Check(static_cast<bool>(lease),"exclusive session lease");
        Check(!h::Lease::Acquire(root,r.session),"duplicate host lease rejected");
        Check(h::Load(root,r.session).code==h::Code::StorageFailure,"leased file cannot be replaced or read by concurrent host");
        lease.reset();Check(h::Load(root,r.session).code==h::Code::Loaded,"quiescent lease release");
        auto changed=r;changed.host={};Check(h::Store(root,changed).code==h::Code::InvalidRecord,"zero host rejected");
        changed=r;changed.guests[0].identity=r.host;Check(!h::Valid(changed),"guest cannot equal host");
        if(players>2){changed=r;changed.guests[1].key=changed.guests[0].key;Check(!h::Valid(changed),"duplicate keys rejected");}
        const auto other=h::Generate(2);Check(other.has_value(),"different session generated");
        std::filesystem::copy_file(File(root,r.session),File(root,other->session));
        Check(h::Load(root,other->session).code==h::Code::Corrupt,"ciphertext cannot be relabeled as another session");
        cipher[cipher.size()/2]^=1;std::ofstream out(File(root,r.session),std::ios::binary|std::ios::trunc);out.write(reinterpret_cast<const char*>(cipher.data()),static_cast<std::streamsize>(cipher.size()));out.close();
        Check(h::Load(root,r.session).code==h::Code::Corrupt,"DPAPI tamper rejected");
    }
    Check(h::Load(root,{}).code==h::Code::InvalidRecord,"zero lookup rejected");
    Check(h::Store(root/".."/root.filename(),*h::Generate(2)).code==h::Code::StorageFailure,"noncanonical root rejected");
    Check(h::Store("relative-root",*h::Generate(2)).code==h::Code::StorageFailure,"relative root rejected");
    std::cout<<checks<<" real Windows DPAPI, immutable-file and exclusive-host checks PASS; no native world resume claim\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
