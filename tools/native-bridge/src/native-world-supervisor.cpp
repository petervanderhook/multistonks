#include "../session-limits.hpp"
#include "native-world-supervisor.hpp"
#include "../gameplay/action-json.hpp"
#include "../actor-initialization/world-checkpoint-bundle.hpp"
#include "player-connection-store.hpp"
#include "host-session-store.hpp"
#include "saved-world-calendar.hpp"
#include "../actor-initialization/client-checkpoint-store.hpp"
#include "../client-character/native-client-rejoin.hpp"
#include "../client-character/native-character-journals.hpp"
#include "../client-character/native-checkpoint-journals.hpp"
#include <algorithm>
#include <cstring>
#include <string_view>

namespace stonks::worldprocess {
using namespace YYTK;
namespace j=gameplay::actionjson;
namespace {
void Need(bool b){if(!b)throw 1;}
HWND GameWindow(DWORD thread){
    // Title, foreground window and creation order are ambiguous during a
    // host restart. Only accept a unique top-level runner on our own thread.
    if(!thread||thread!=GetCurrentThreadId())return nullptr;
    struct Match{HWND window=nullptr;unsigned count=0;} match;
    EnumThreadWindows(thread,[](HWND window,LPARAM value)->BOOL{
        DWORD process=0;
        wchar_t name[64]{};
        if(GetWindowThreadProcessId(window,&process)==GetCurrentThreadId()&&process==GetCurrentProcessId()
            &&GetClassNameW(window,name,64)>0&&wcscmp(name,L"YYGameMakerYY")==0){
            auto& match=*reinterpret_cast<Match*>(value);match.window=window;++match.count;
        }return TRUE;
    },reinterpret_cast<LPARAM>(&match));
    return match.count==1?match.window:nullptr;
}
Configuration Parse(std::string_view text){
    Need(text.size()<=2048);
    auto object=j::Parse(text);
    Need(object.has_value());
    // A pending host request from the previous build has no mode.
    object->try_emplace("winCondition",std::uint64_t{0});
    Need(j::ExactKeys(*object,{"schema","requestId","playerName","gameName","difficulty","cashPreset","companyCount","dividendsOption","luckOption","playerLimit","port","listenScope","startingCash","speedPercent","winCondition"}));
    const auto num=[&](const char* name,std::uint64_t max){const auto n=j::Integer(*object,name);Need(n&&*n<=max);return *n;};
    Need(num("schema",2)==2);Configuration c;c.request=num("requestId",9007199254740000ULL);
    const auto player=j::String(*object,"playerName"),game=j::String(*object,"gameName");Need(player&&game);c.playerName=*player;c.gameName=*game;
    c.difficulty=static_cast<unsigned>(num("difficulty",3));c.cashPreset=static_cast<unsigned>(num("cashPreset",3));c.companies=static_cast<unsigned>(num("companyCount",14));
    c.dividends=static_cast<unsigned>(num("dividendsOption",1));c.luck=static_cast<unsigned>(num("luckOption",2));c.players=static_cast<unsigned>(num("playerLimit",stonks::PlayerCapacity));
    c.startingCash=static_cast<unsigned>(num("startingCash",1000000000));Need(c.startingCash>=250000);
    c.speedPercent=static_cast<unsigned>(num("speedPercent",100));
    c.openMarket=num("winCondition",1)!=0;
    c.port=static_cast<std::uint16_t>(num("port",65535));c.allInterfaces=num("listenScope",1)!=0;Need(Valid(c));return c;
}
// One local launcher session, no files or credentials. The old process writes
// a validated form and exits. Only a fresh, unbound frontend can consume it.
struct HostTransfer {
    static constexpr int Capacity=2048;
    HANDLE mapping=nullptr;
    struct Form { LONG length; char bytes[Capacity]; }* form=nullptr;
    HostTransfer() {
        wchar_t name[96]{};
        const auto length=GetEnvironmentVariableW(L"MULTISTONKS_HOST_CHANNEL",name,96);
        constexpr std::wstring_view prefix=LR"(Local\MultiStonks.Host.)";
        if(length!=prefix.size()+32)return;
        const std::wstring_view key(name,length);
        if(!key.starts_with(prefix)||key.substr(prefix.size()).find_first_not_of(L"0123456789abcdef")!=key.npos)return;
        mapping=OpenFileMappingW(FILE_MAP_WRITE,FALSE,name);
        if(mapping)form=static_cast<Form*>(MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,sizeof(Form)));
    }
    ~HostTransfer(){if(form)UnmapViewOfFile(form);if(mapping)CloseHandle(mapping);}
    HostTransfer(const HostTransfer&)=delete;
    HostTransfer& operator=(const HostTransfer&)=delete;
    bool CanRestart()const{return form&&form->length==0;}
    void Send(const std::string& text){
        Need(CanRestart()&&!text.empty()&&text.size()<=Capacity);
        std::memcpy(form->bytes,text.data(),text.size());
        InterlockedExchange(&form->length,static_cast<LONG>(text.size()));
    }
    std::string Receive(){
        if(!form||form->length>=0)return {};
        Need(form->length>=-Capacity);
        std::string text(form->bytes,static_cast<std::size_t>(-form->length));
        Parse(text);
        InterlockedExchange(&form->length,0);
        return text;
    }
};
std::string EncodeSecret(const Invitation& i){constexpr char h[]="0123456789abcdef";std::string out;out.reserve(96);
    const auto append=[&](const auto& bytes){for(auto b:bytes){out+=h[b>>4];out+=h[b&15];}};append(i.identity);append(i.secret);return out;
}
bool SameSource(const game::JoinBootstrap& a,const game::JoinBootstrap& b){
    return a.session==b.session&&a.player==b.player&&a.connectionGeneration==b.connectionGeneration
        &&a.permit.world==b.permit.world&&a.permit.host==b.permit.host
        &&a.permit.configurationRevision==b.permit.configurationRevision
        &&a.permit.creationEpoch==b.permit.creationEpoch&&a.permit.incarnation==b.permit.incarnation;
}
std::optional<std::string> CatalogFile(const std::filesystem::path& path,std::uint32_t maximum){
    const auto a=GetFileAttributesW(path.c_str());if(a==INVALID_FILE_ATTRIBUTES)return {};if(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))throw 1;
    HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);Need(file!=INVALID_HANDLE_VALUE);
    struct Close{HANDLE h;~Close(){CloseHandle(h);}}close{file};BY_HANDLE_FILE_INFORMATION info{};LARGE_INTEGER size{};
    Need(GetFileInformationByHandle(file,&info)&&info.nNumberOfLinks==1&&GetFileSizeEx(file,&size)&&size.QuadPart>=0&&static_cast<std::uint64_t>(size.QuadPart)<=maximum);
    std::string out(static_cast<std::size_t>(size.QuadPart),'\0');DWORD n=0;Need(ReadFile(file,out.data(),static_cast<DWORD>(out.size()),&n,nullptr)&&n==out.size());return out;
}
}
struct NativeWorldSupervisor::Impl {
    YYTKInterface* engine;game::NativeSessionBridge& session;mpprofile::NativeMultiplayerProfile& profile;
    unsigned edition;bool enabled,childReady=false,joined=false,failed=false,windowReported=false;DWORD thread=0;
    std::unique_ptr<Worker> child;ChildInvitation childInvitation;std::unique_ptr<Owner> owner;
    std::function<void(const std::string&)> log;std::uint64_t handled=0;
    Key expectedWorld{},expectedSession{},expectedPlayer{};unsigned inviteCount=0;
    std::optional<game::JoinBootstrap> controlSource,controlRequestSource;
    std::uint64_t controlRequest=0;unsigned controlIndex=0;
    static constexpr unsigned StartIndex=stonks::PlayerCapacity,SaveIndex=StartIndex+1;
    bool controlChecked=false,controlOwner=false;std::optional<unsigned> queuedInvite;
    bool queuedSave=false,savePolling=false;std::uint64_t saveRequest=0,nextSavePoll=0;
    bool resumedOwner=false;std::optional<game::SavedPlayerContext> resumedPlayer;
    std::string phase="idle",note="",lastPhase;
    HostTransfer transfer;
    bool transferChecked=false;
    bool CanStart() {
        const auto state=profile.Inspect();
        return enabled&&!child&&!owner&&!failed&&phase!="restarting"&&state.opened&&(!state.bound||transfer.CanRestart());
    }
    const char* resumeStage="idle";
    Impl(YYTKInterface* e,game::NativeSessionBridge& s,mpprofile::NativeMultiplayerProfile& p,unsigned edition,bool enabled,std::unique_ptr<Worker> child,ChildInvitation reader,std::function<void(const std::string&)> log)
        :engine(e),session(s),profile(p),edition(edition),enabled(enabled),child(std::move(child)),childInvitation(std::move(reader)),log(std::move(log)){}
    void Set(const char* name,const RValue& v){engine->CallBuiltin("variable_global_set",{RValue(name),v});}
    RValue Read(const char* name){if(!engine->CallBuiltin("variable_global_exists",{RValue(name)}).ToBoolean())return {};return engine->CallBuiltin("variable_global_get",{RValue(name)});}
    bool OwnsCurrentJoin(){const auto current=session.GetJoinBootstrap();if(failed||!current)return false;
        if(owner)return owner->Poll()==State::Ready&&current->session==expectedSession&&current->permit.world==expectedWorld&&current->player==expectedPlayer;
        return controlOwner&&controlSource&&SameSource(*current,*controlSource);
    }
    bool Invite(unsigned index){
        if(!thread||GetCurrentThreadId()!=thread||!OwnsCurrentJoin()||index>=inviteCount)return false;
        if(owner)return owner->RequestInvitation(index+1);
        if(queuedInvite||controlRequest)return false;
        queuedInvite=index+1;return true;
    }
    void InviteFailed(){
        // Existing UI clears its pending copy on a nonempty invalid result;
        // it never copies this marker or replaces the clipboard with it.
        Set("stonks_mp_native_invite",RValue("unavailable"));
    }
    bool QueueSave(){if(!OwnsCurrentJoin()||queuedSave||savePolling)return false;queuedSave=true;return true;}
    SavedWorldStart Resume(const game::SavedPlayerContext& expected,const clientcharacter::NativeLoadSelection& selection){
        resumeStage="local_context";
        if(child||!enabled||failed||owner||!thread||GetCurrentThreadId()!=thread)return SavedWorldStart::NotLocal;
        const auto bound=profile.InspectBinding();if(!bound||bound->world!=expected.world||bound->player!=expected.player)return SavedWorldStart::Rejected;
        const auto playerRoot=profile.NativeGameRoot().parent_path().parent_path();
        resumeStage="saved_connection";
        auto connection=playerconnection::Load(playerRoot/"player-connections",expected.world,expected.player);
        if(connection.code!=playerconnection::Code::Loaded||!connection.record||connection.record->address!="127.0.0.1")return SavedWorldStart::NotLocal;
        const auto container=playerRoot.parent_path();std::optional<worldbundle::Bundle> selected;std::filesystem::path selectedProfile;unsigned players=0;
        wchar_t image[32768]{};const auto length=GetModuleFileNameW(nullptr,image,static_cast<DWORD>(std::size(image)));Need(length&&length<std::size(image));
        resumeStage="world_catalog";
        for(const auto& entry:std::filesystem::directory_iterator(container)){
            const auto name=entry.path().filename().string();if(name.size()!=18||!name.starts_with("w-")||!entry.is_directory())continue;
            if(GetFileAttributesW(entry.path().c_str())&FILE_ATTRIBUTE_REPARSE_POINT)continue;
            const auto raw=CatalogFile(entry.path()/"mp-profile.json",4096);if(!raw)continue;
            const auto manifest=j::Parse(*raw);if(!manifest||j::Integer(*manifest,"edition")!=edition)continue;
            const auto registered=j::String(*manifest,"executable");std::error_code imageError;
            if(!registered||!std::filesystem::equivalent(std::filesystem::u8path(*registered),std::filesystem::path(image),imageError)||imageError)continue;
            const auto checkpoints=entry.path()/"world-checkpoints";if(!std::filesystem::is_directory(checkpoints))continue;
            const auto lineage=CatalogFile(entry.path()/"world-timeline.tag",256);const auto baseline=lineage?worldbundle::ResumeCut(entry.path()):std::nullopt;
            unsigned capacity=0;
            auto newest=worldbundle::Latest(checkpoints,expected.world,[&](const worldbundle::Bundle& candidate){
                const auto tag=std::find_if(candidate.files.begin(),candidate.files.end(),[](const auto& f){return f.logical=="state/world-timeline.tag";});
                if(lineage){const bool same=tag!=candidate.files.end()&&CatalogFile(candidate.directory/tag->stored,256)==lineage;
                    if(!same&&(!baseline||candidate.generation!=baseline->generation))return false;}
                else if(tag!=candidate.files.end())return false;
                auto identity=hostsession::Load(candidate.directory/"identity",candidate.anchor.source.session);
                if(identity.code!=hostsession::Code::Loaded||!identity.record||identity.record->session!=connection.record->session||identity.record->host!=connection.record->host
                    ||identity.record->guests.empty()||identity.record->guests.front().identity!=expected.player||identity.record->guests.front().key!=connection.record->player.key)return false;
                capacity=static_cast<unsigned>(identity.record->guests.size());
                return true;
            });
            if(newest&&(!selected||newest->anchor.row.sequence>selected->anchor.row.sequence)){
                selected=std::move(newest);selectedProfile=entry.path();players=capacity;
            }
        }
        if(!selected)return SavedWorldStart::NotLocal;
        resumeStage="world_profile_lease";
        HANDLE probe=CreateFileW((selectedProfile/"mp-profile.lock").c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(probe==INVALID_HANDLE_VALUE){const auto error=GetLastError();return error==ERROR_SHARING_VIOLATION||error==ERROR_LOCK_VIOLATION?SavedWorldStart::Running:SavedWorldStart::Rejected;}CloseHandle(probe);
        std::optional<Key> recoveryReceipt;clientreconcile::JournalInventory recoveryInventory;
        resumeStage="personal_checkpoint";
        const auto tag=profile.InspectLocalSlot(selection.slot);Need(tag&&tag->context.world==expected.world&&tag->context.player==expected.player);
        clientcheckpointstore::Store checkpoints(playerRoot/"client-checkpoints",profile.NativeGameRoot());
        const worldwitness::IndexRow personalRow{"saveslot_"+std::to_string(selection.slot),selection.prefix,selection.path+".save",selection.index,selection.sequence};
        const auto personal=checkpoints.LookupNativeRow(expected.world,expected.player,tag->incarnation,personalRow);
        if(personal.code==clientcheckpointstore::Code::Stored&&personal.record&&checkpoints.CheckResumeParent(personal.record->receiptId)==clientcheckpointstore::Code::Conflict){
            Need(personal.record->observation.context.session==selected->anchor.source.session);
            const auto index=std::find_if(selected->files.begin(),selected->files.end(),[](const auto& f){return f.logical=="native/savedb.9800";});Need(index!=selected->files.end());
            const auto date=[](const std::filesystem::path& file,const worldwitness::IndexRow& row){
                const auto section=std::filesystem::path(row.slot).wstring(),key=std::filesystem::path(row.prefix+"_"+std::to_string(row.index)+"_time").wstring();wchar_t value[32]{};
                const auto n=GetPrivateProfileStringW(section.c_str(),key.c_str(),L"",value,32,file.c_str());Need(n==10&&value[4]==L'/'&&value[7]==L'/');
                for(unsigned i=0;i<n;++i)Need(i==4||i==7||(value[i]>=L'0'&&value[i]<=L'9'));return std::wstring(value,n);
            };
            // The player can have been disconnected before the world cut.
            // Its unchanged shared-action history is still required below;
            // native ordered personal days catch up after authenticated rejoin.
            // A personal save ahead of the restored world must still reject.
            resumeStage="personal_calendar_not_after_world";
            Need(PersonalSaveWithinWorld(date(profile.NativeGameRoot()/"savedb.9800",personalRow),date(selected->directory/index->stored,selected->anchor.row)));
            resumeStage="personal_file_generation";
            Need(clientrejoin::detail::NativeFileGenerationMatches(profile.NativeGameRoot(),selection.path,personal.record->observation.files.main.byteCount,personal.record->observation.files.main.expectedSha256));
            resumeStage="personal_journal_inventory";
            const auto journals=clientjournal::RootForIncarnation(playerRoot/"trade-state",tag->incarnation);Need(journals.has_value());recoveryInventory=clientreconcile::CopyJournalInventory(*journals);Need(recoveryInventory.code==clientreconcile::InventoryCode::Copied);
            resumeStage="personal_journal_history";
            const auto history=checkpoints.ResolveHistory(personal.record->receiptId);Need(history.code==clientcheckpointstore::Code::Stored&&history.history&&history.history->journals==recoveryInventory.fingerprints);
            recoveryReceipt=personal.record->receiptId;
        }else Need(personal.code==clientcheckpointstore::Code::Stored||personal.code==clientcheckpointstore::Code::Missing);
        Configuration config;config.request=handled+1;config.playerName="World worker";config.gameName="Restored world";config.players=players;config.port=connection.record->port;
        owner=Owner::Resume(config,edition,container,selectedProfile,expected.world,selected->generation,expected.player,resumeStage);
        if(!owner){phase="failed";note="Could not load the game. Your save is intact.";return SavedWorldStart::Rejected;}
        resumeStage="personal_recovery_parent";
        if(recoveryReceipt){Need(checkpoints.SelectRecoveryParent(*recoveryReceipt,selected->generation,recoveryInventory.fingerprints)==clientcheckpointstore::Code::Stored);if(log)log("local_world_owner personal_recovery_parent_selected=1 later_observations_preserved=1 trade_frontier_unchanged=1");}
        handled=config.request;resumedOwner=true;resumedPlayer=expected;phase="starting_worker";note="Loading game...";
        Set("stonks_mp_owned_worker_pid",RValue(static_cast<double>(owner->ProcessId())));
        if(log)log("local_world_owner restored_worker_launched=1 pid="+std::to_string(owner->ProcessId())+" profile="+owner->ProfileRoot().filename().string());
        return SavedWorldStart::Starting;
    }
    void SaveNotice(bool complete){
        queuedSave=false;savePolling=false;
        Set("stonks_mp_world_save_result",RValue(complete?3.0:4.0));
        CInstance* global=nullptr;if(Aurie::AurieSuccess(engine->GetGlobalInstance(&global))&&global){RValue result;
            engine->CallGameScriptEx(result,"gml_Script_mods_call_event",global,global,{RValue("mp_world_save_result"),RValue(global)});}
        if(log)log(std::string("local_world_save completed=")+(complete?"1":"0")+" native_world_restore_proven=0");
    }
    void TickReconnectedOwner(){
        if(!enabled||failed)return;
        const auto current=session.GetJoinBootstrap();
        if(controlRequest)if(auto result=session.TakeNativeActionResultFor(controlRequest)){
            controlRequest=0;
            struct Wipe{std::string& s;~Wipe(){if(!s.empty())SecureZeroMemory(s.data(),s.size());}}wipe{result->json};
            const bool same=current&&controlRequestSource&&SameSource(*current,*controlRequestSource)&&SameSource(result->source,*controlRequestSource);
            auto object=same&&result->delivery==game::NativeActionDelivery::Receipt?j::Parse(result->json):std::nullopt;
            if(controlIndex==0){
                controlChecked=same;controlOwner=false;inviteCount=0;
                if(object&&j::ExactKeys(*object,{"kind","schema","owner","invitations"})
                    &&j::Integer(*object,"schema")==1){
                    const auto kind=j::String(*object,"kind");const auto isOwner=j::Integer(*object,"owner"),count=j::Integer(*object,"invitations");
                    if(kind&&*kind=="world_owner_status"&&isOwner&&*isOwner<=1&&count&&*count<stonks::PlayerCapacity
                        &&(*isOwner||*count==0)){
                        controlOwner=*isOwner==1;inviteCount=static_cast<unsigned>(*count);
                        if(controlOwner){phase="player";note="Hosting.";
                            if(log)log("local_world_owner restored_via_authenticated_session=1");}
                    }
                }
            }else if(controlIndex==StartIndex||controlIndex==SaveIndex){
                bool valid=false;
                if(object&&j::ExactKeys(*object,{"kind","schema","state","request","generation"})&&j::Integer(*object,"schema")==1){
                    const auto kind=j::String(*object,"kind"),generation=j::String(*object,"generation");
                    const auto state=j::Integer(*object,"state"),request=j::Integer(*object,"request");
                    if(kind&&*kind=="world_owner_save"&&state&&*state<=4&&request&&generation
                        &&(controlIndex==StartIndex||*request==saveRequest)){
                        valid=true;saveRequest=*request;
                        if(*state==3&&generation->size()==32&&std::all_of(generation->begin(),generation->end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');}))SaveNotice(true);
                        else if(*state==1||*state==2){savePolling=true;nextSavePoll=GetTickCount64()+250;}
                        else SaveNotice(false);
                    }
                }
                if(!valid)SaveNotice(false);
            }else{
                bool exported=false;
                if(object&&controlOwner&&j::ExactKeys(*object,{"kind","schema","index","invite"})
                    &&j::Integer(*object,"schema")==1&&j::Integer(*object,"index")==controlIndex){
                    const auto kind=j::String(*object,"kind");const auto secret=object->find("invite");
                    if(kind&&*kind=="world_owner_invitation"&&secret!=object->end())if(auto text=std::get_if<std::string>(&secret->second)){
                        if(text->size()==96&&std::all_of(text->begin(),text->end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');})){
                            Set("stonks_mp_native_invite",RValue(*text));exported=true;
                        }
                        if(!text->empty())SecureZeroMemory(text->data(),text->size());
                    }
                }
                if(!exported)InviteFailed();
            }
            controlRequestSource.reset();controlIndex=0;
        }
        if(!current){
            if(queuedInvite){queuedInvite.reset();InviteFailed();}
            if(queuedSave||savePolling)SaveNotice(false);
            controlOwner=false;controlChecked=false;if(!owner)inviteCount=0;controlSource.reset();return;
        }
        if(!controlSource||!SameSource(*current,*controlSource)){
            if(queuedInvite){queuedInvite.reset();InviteFailed();}
            controlSource=*current;controlOwner=false;controlChecked=false;if(!owner)inviteCount=0;
        }
        if(owner&&OwnsCurrentJoin()){controlOwner=true;controlChecked=true;}
        if(controlRequest)return;
        if(!controlChecked){
            if(const auto request=session.SubmitNativeAction("{\"kind\":\"world_owner_status\",\"schema\":1}")){
                controlRequest=*request;controlIndex=0;controlRequestSource=*current;
            }
        }else if(controlOwner&&(queuedSave||(savePolling&&GetTickCount64()>=nextSavePoll))){
            const bool start=queuedSave;const auto json=start?"{\"kind\":\"world_owner_save\",\"schema\":1}":"{\"kind\":\"world_owner_save_status\",\"schema\":1}";
            if(const auto request=session.SubmitNativeAction(json)){
                controlRequest=*request;controlIndex=start?StartIndex:SaveIndex;controlRequestSource=*current;queuedSave=false;
            }
        }else if(queuedInvite&&controlOwner){
            const auto json="{\"kind\":\"world_owner_invitation\",\"schema\":1,\"index\":"+std::to_string(*queuedInvite)+"}";
            if(const auto request=session.SubmitNativeAction(json)){
                controlRequest=*request;controlIndex=*queuedInvite;controlRequestSource=*current;queuedInvite.reset();
            }
        }
    }
    void Publish(){
        Set("stonks_mp_owned_host_enabled",RValue(enabled&&!child?1.0:0.0));
        const bool available=CanStart();
        Set("stonks_mp_host_restarts",RValue(available&&profile.Inspect().bound?1.0:0.0));
        Set("stonks_mp_owned_host_available",RValue(available?1.0:0.0));
        Set("stonks_mp_owned_host_request_id",RValue(static_cast<double>(handled)));
        Set("stonks_mp_owned_host_phase",RValue(phase));Set("stonks_mp_owned_host_note",RValue(note));
        const bool current=OwnsCurrentJoin();Set("stonks_mp_local_host_owner",RValue(current?1.0:0.0));
        Set("stonks_mp_local_host_invite_count",RValue(current?static_cast<double>(inviteCount):0.0));
        if(phase!=lastPhase){lastPhase=phase;if(log)log("local_world_owner phase="+phase);}
    }
    void SyncWindow(DWORD engineThread){
        if(!child&&!enabled)return;
        // Check the player on startup and during both new and resumed host
        // handoffs. Leave minimization and foreground focus to the user.
        if(!child&&windowReported&&(!owner||failed||phase=="player"))return;
        const auto window=GameWindow(engineThread);
        if(!window)return;
        if(child){
            if(IsWindowEnabled(window))EnableWindow(window,FALSE);
            if(IsWindowVisible(window))ShowWindow(window,SW_HIDE);
            if(IsWindowEnabled(window)||IsWindowVisible(window))return;
            if(!windowReported&&log)log("local_world_worker window_hidden=1 window_input_disabled=1 pid="+std::to_string(GetCurrentProcessId()));
        }else{
            // STARTF_USESHOWWINDOW is meant for the loader console but can
            // be consumed by the runner instead. Never activate or unmute it.
            const bool hidden=!IsWindowVisible(window);
            if(hidden&&!IsIconic(window))ShowWindow(window,SW_SHOWNA);
            if(!IsWindowVisible(window))return;
            if((!windowReported||hidden)&&log)log("local_world_owner window_visible=1 recovered="+std::to_string(hidden)+" pid="+std::to_string(GetCurrentProcessId()));
        }
        windowReported=true;
    }
    void TickChild(bool (*finishWorld)()){
        // GameMaker can restore the saved volume when changing rooms.
        engine->CallBuiltin("audio_master_gain",{RValue(0.0)});
        if(child->StopRequested()){
            // Keep the engine pumping save callbacks, without reading the
            // owner's pipe after the parent process has exited.
            if(!childReady||finishWorld())engine->CallBuiltin("game_end",{});
            return;
        }
        if(!childReady){if(const auto ready=childInvitation?childInvitation(0):std::nullopt){Need(child->SendReady(*ready));childReady=true;
            if(log)log("local_world_worker private_handoff_ready=1");}return;}
        if(const auto index=child->TakeInvitationRequest()){const auto invitation=childInvitation?childInvitation(*index):std::nullopt;Need(invitation&&child->ReplyInvitation(*invitation));}
    }
    void TickParent(){
        if(!transferChecked&&profile.Inspect().opened){
            transferChecked=true;
            if(!profile.Inspect().bound){
                const auto pending=transfer.Receive();
                if(!pending.empty())Set("stonks_mp_resume_host_request",RValue(pending));
            }
        }
        if(phase=="restarting")return;
        const auto request=Read("stonks_mp_owned_host_request");
        if(request.m_Kind==VALUE_STRING&&!request.ToString().empty()){
            Set("stonks_mp_owned_host_request",RValue(""));
            try{const auto config=Parse(request.ToString());Need(config.request>handled&&CanStart());
                handled=config.request;const auto control=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
                Need(!engine->CallBuiltin("instance_exists",{control}).ToBoolean());
                if(profile.Inspect().bound){
                    const auto menu=engine->CallBuiltin("asset_get_index",{RValue("o_pc_menu")});
                    Need(engine->CallBuiltin("instance_exists",{menu}).ToBoolean()&&!session.GetJoinBootstrap());
                    transfer.Send(request.ToString());
                    phase="restarting";note="Starting a new game...";
                    Publish();
                    engine->CallBuiltin("game_end",{});
                    return;
                }
                owner=Owner::Launch(config,edition,profile.NativeGameRoot().parent_path().parent_path().parent_path());Need(owner!=nullptr);
                phase="starting_worker";note="Starting server...";
                Set("stonks_mp_owned_worker_pid",RValue(static_cast<double>(owner->ProcessId())));
                if(log)log("local_world_owner launched pid="+std::to_string(owner->ProcessId())+" profile="+owner->ProfileRoot().filename().string());
            }catch(...){phase="failed";note="Could not start the server. Your saves are intact.";failed=true;}
        }
        if(!owner||failed){TickReconnectedOwner();Publish();return;}
        const auto state=owner->Poll();if(state==State::Exited||state==State::Failed){phase="failed";note="The local world connection ended. The world was not restarted.";failed=true;Publish();return;}
        if(auto invitation=owner->TakeInvitation()){
            if(!joined){
                game::LocalHostInvitation local{invitation->session,invitation->identity,invitation->secret,invitation->port,invitation->count};
                const bool accepted=resumedOwner&&resumedPlayer?session.ResumeSavedPlayer(*resumedPlayer)==game::SavedPlayerJoin::Started:session.JoinOwnedLoopback(local);SecureZeroMemory(local.secret.data(),local.secret.size());Need(accepted);
                expectedWorld=invitation->world;expectedSession=invitation->session;expectedPlayer=invitation->identity;inviteCount=invitation->count-1;
                joined=true;phase="connecting_player";note="Connecting...";
            }else{
                Need(OwnsCurrentJoin()&&invitation->index>0);auto encoded=EncodeSecret(*invitation);
                Set("stonks_mp_native_invite",RValue(encoded));SecureZeroMemory(encoded.data(),encoded.size());
            }
            SecureZeroMemory(invitation->secret.data(),invitation->secret.size());
        }
        if(joined&&OwnsCurrentJoin()){phase="player";note="Choose your character.";}
        TickReconnectedOwner();
        Publish();
    }
};
NativeWorldSupervisor::NativeWorldSupervisor(YYTKInterface* e,game::NativeSessionBridge& s,mpprofile::NativeMultiplayerProfile& p,unsigned edition,bool enabled,std::unique_ptr<Worker> child,ChildInvitation reader,std::function<void(const std::string&)> log,std::function<std::string(bool)> childSave)
    :impl_(std::make_unique<Impl>(e,s,p,edition,enabled,std::move(child),std::move(reader),std::move(log))){
    if(impl_->child)Need(s.EnableOwnedWorldControl(impl_->child->Initial().openMarket));
    if(impl_->child&&childSave)Need(s.SetOwnedWorldSaveHandler(std::move(childSave)));
    if(!impl_->child&&enabled)s.SetLocalOwnerInvitationHandler([this](unsigned i){return impl_->Invite(i);});
}
NativeWorldSupervisor::~NativeWorldSupervisor(){
    if(!impl_->child&&impl_->enabled)impl_->session.SetLocalOwnerInvitationHandler({});
}
bool NativeWorldSupervisor::SaveCurrentWorld()noexcept{auto& s=*impl_;try{return !s.child&&s.thread&&GetCurrentThreadId()==s.thread&&s.QueueSave();}catch(...){return false;}}
const char* NativeWorldSupervisor::ResumeFailureMessage()const noexcept{
    const std::string_view stage=impl_->resumeStage;
    if(stage=="player_records_differ_from_cut")return "Cannot verify player records for this world save.";
    if(stage=="personal_calendar_not_after_world")return "Check the dates. Try an earlier character save.";
    if(stage=="personal_journal_history"||stage=="personal_file_generation")
        return "Trade history or save changed. Try the latest save.";
    if(stage=="profile_is_active"||stage=="host_session_is_active")
        return "Server already active. Close it before rehosting.";
    return "Could not rehost this save. Check the host log.";
}
SavedWorldStart NativeWorldSupervisor::ResumeForCharacter(const game::SavedPlayerContext& expected,const clientcharacter::NativeLoadSelection& selection)noexcept{try{const auto result=impl_->Resume(expected,selection);if(result==SavedWorldStart::Rejected&&impl_->log)impl_->log(std::string("local_world_owner resume_rejected=1 stage=")+impl_->resumeStage);return result;}catch(...){if(impl_->log)impl_->log(std::string("local_world_owner resume_rejected=1 stage=")+impl_->resumeStage);return SavedWorldStart::Rejected;}}
void NativeWorldSupervisor::SyncWindow(DWORD thread)noexcept{
    try{impl_->SyncWindow(thread);}catch(...){}
}
void NativeWorldSupervisor::Tick(DWORD thread,bool (*finishWorld)())noexcept{auto& s=*impl_;if(!thread||GetCurrentThreadId()!=thread||(s.thread&&s.thread!=thread))return;s.thread=thread;
    SyncWindow(thread);
    try{if(s.child)s.TickChild(finishWorld);else if(s.enabled)s.TickParent();}
    catch(...){s.failed=true;s.phase="failed";s.note="Could not start the server.";try{if(!s.child)s.Publish();}catch(...){}}
}
}
