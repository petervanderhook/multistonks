#include "world-owner-process.hpp"
#include <windows.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace w=stonks::worldprocess;
void Check(bool b){if(!b)throw std::runtime_error("local worker check failed");}
w::Invitation Invitation(const w::Configuration& c,unsigned index){w::Invitation i;i.session[0]=1;i.world[0]=2;i.identity[0]=static_cast<unsigned char>(index+3);i.secret[0]=static_cast<unsigned char>(index+7);i.index=index;i.count=c.players;i.port=c.port;return i;}
std::wstring Env(const wchar_t* name){wchar_t b[1024];const auto n=GetEnvironmentVariableW(name,b,1024);return n&&n<1024?std::wstring(b,n):L"";}
int main(int argc,char** argv){try{
    if(w::Worker::Requested()){
        auto child=w::Worker::Adopt();Check(child!=nullptr);const auto& c=child->Initial();Check(c.request==17&&c.players==200&&c.port==49321&&c.gameName=="Local channel check");
        Check(std::wstring(GetCommandLineW()).find(L"w-")==std::wstring::npos);
        Check(Env(L"LOCALAPPDATA").ends_with(L"\\l")&&Env(L"APPDATA").ends_with(L"\\r"));
        Check(child->SendReady(Invitation(c,0)));Check(!child->SendReady(Invitation(c,0)));
        unsigned replies=0;const auto until=GetTickCount64()+15000;
        while(GetTickCount64()<until&&replies<2){if(const auto index=child->TakeInvitationRequest()){
            auto reply=Invitation(c,*index);auto wrong=reply;wrong.index=(*index+1)%3;Check(!child->ReplyInvitation(wrong));Check(child->ReplyInvitation(reply));++replies;
        }Sleep(10);}Check(replies==2);
        // Keep the pipe alive until the parent consumes the final reply. Its
        // next request explicitly ends this test child without a response.
        bool finish=false;const auto end=GetTickCount64()+10000;
        while(GetTickCount64()<end&&!finish){if(const auto index=child->TakeInvitationRequest()){Check(*index==2);finish=true;}Sleep(10);}
        Check(finish);return 0;
    }
    Check(argc==2);const auto container=std::filesystem::absolute(argv[1]);std::filesystem::create_directory(container);
    const auto originalLocal=Env(L"LOCALAPPDATA"),originalRoaming=Env(L"APPDATA");
    w::Configuration c;c.request=17;c.playerName="Player";c.gameName="Local channel check";c.players=200;c.port=49321;Check(w::Valid(c));
    auto bad=c;bad.request=0;Check(!w::Valid(bad)&&!w::Owner::Launch(bad,1,container));bad=c;bad.players=201;Check(!w::Valid(bad));bad=c;bad.gameName="\xff";Check(!w::Valid(bad));
    const auto filesBefore=std::distance(std::filesystem::directory_iterator(container),std::filesystem::directory_iterator{});
    auto owner=w::Owner::Launch(c,1,container);Check(owner!=nullptr&&owner->ProcessId()!=0);Check(!owner->RequestInvitation(0));
    std::optional<w::Invitation> ready;const auto until=GetTickCount64()+15000;
    while(GetTickCount64()<until&&!ready){Check(owner->Poll()!=w::State::Failed);ready=owner->TakeInvitation();Sleep(10);}Check(ready&&ready->count==200&&ready->index==0&&ready->identity[0]==3);
    Check(Env(L"LOCALAPPDATA")==originalLocal&&Env(L"APPDATA")==originalRoaming);Check(!w::Worker::Requested());
    Check(std::filesystem::exists(owner->ProfileRoot()/L"mp-profile.json"));Check(!owner->RequestInvitation(200));
    for(unsigned index:{199u,1u}){Check(owner->RequestInvitation(index));Check(!owner->RequestInvitation(index));std::optional<w::Invitation> reply;
        const auto deadline=GetTickCount64()+10000;while(GetTickCount64()<deadline&&!reply){Check(owner->Poll()!=w::State::Failed);reply=owner->TakeInvitation();Sleep(10);}
        Check(reply&&reply->index==index&&reply->identity[0]==index+3&&reply->session==ready->session&&reply->world==ready->world);
    }
    Check(owner->RequestInvitation(2));
    for(unsigned n=0;n<200&&owner->Poll()!=w::State::Exited;++n)Sleep(10);Check(owner->Poll()==w::State::Exited);
    Check(std::distance(std::filesystem::directory_iterator(container),std::filesystem::directory_iterator{})==filesBefore+1);
    std::cout<<"PASS actual same-image child, private inherited pipe, profile isolation, bounded settings, ordered invitation replies, no secret arguments; synthetic capability data, no native game\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
