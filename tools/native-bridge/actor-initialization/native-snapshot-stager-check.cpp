#include <windows.h>
#include <winioctl.h>
#include "native-snapshot-stager.hpp"
#include "native-world-witness.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
#pragma warning(disable:4996) // Exact native-style CRT wb sharing on synthetic private fixtures.
namespace ns=stonks::nativesnapshot;namespace gen=stonks::generation;namespace ho=stonks::hostopening;namespace sw=stonks::savewitness;namespace ww=stonks::worldwitness;
namespace stonks::nativesnapshot::detail {extern void(*AfterSourceOpenForCheck)(void*)noexcept;extern void* CheckContext;
    extern void(*BeforePublicationForCheck)(void*,const wchar_t*)noexcept;
    extern const char* StageForCheck;extern DWORD ErrorForCheck,RenameErrorForCheck;}
namespace {
unsigned checks=0,serial=0;std::filesystem::path cases;
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);++checks;std::cout<<"PASS "<<message<<'\n';}
std::string Utf8(const std::filesystem::path& p){auto s=p.u8string();return {reinterpret_cast<const char*>(s.data()),s.size()};}
std::string Hex(const ho::Key& k){constexpr char digits[]="0123456789abcdef";std::string s;for(auto n:k){s+=digits[n>>4];s+=digits[n&15];}return s;}
const std::string Main("synthetic\0world",15),Settings="synthetic settings",Index="synthetic native index";
void Disk(const std::filesystem::path& p,const std::string& bytes){std::ofstream f(p,std::ios::binary|std::ios::trunc);f.write(bytes.data(),bytes.size());if(!f)throw std::runtime_error("fixture write failed");}
std::string Read(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary);if(!f)throw std::runtime_error("fixture read failed");return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};}
struct Fixture {
    std::filesystem::path root,native,snapshots,main,settings,index,complete;
    std::unique_ptr<gen::Store> store;gen::Record record;
    Fixture(){
        root=cases/std::to_string(++serial);native=root/"n";snapshots=root/"s";main=native/"saveslot_0"/"auto_0.save";settings=native/"settings.ini";index=native/"savedb.9800";
        std::filesystem::create_directories(main.parent_path());std::filesystem::create_directories(snapshots);Disk(main,Main);Disk(settings,Settings);Disk(index,Index);
        ho::Opening opening;auto& p=opening.provenance;p.world[0]=1;p.session[0]=2;p.host[0]=3;p.selectionFingerprint[0]=4;p.creationEpoch=1;p.requestId=1;p.controllerId=123;
        p.edition=ho::Edition::Gog;p.gostartEntryRva=0x869330;p.afterCreationReturnRva=0x86d5e8;p.nativeSaveCallRva=0x86d687;opening.fields={{"synthetic",ho::Value{true}}};
        ho::Store raw(root/"h");auto hop=raw.Prepare(opening);if(!hop.record)throw std::runtime_error("synthetic HOP prepare failed");
        sw::Context context{p.world,p.session,p.host,p.creationEpoch,p.controllerId,"saveslot_0",p.edition};sw::NativeSaveWitness capture(GetCurrentThreadId());auto arm=capture.Arm(context,native);
        if(arm.code!=sw::Code::Accepted)throw std::runtime_error("synthetic native witness Arm failed");const auto pins=*sw::NativePins(p.edition);
        auto write=[&](std::uint64_t job,const std::filesystem::path& path,const std::string& bytes){auto b=capture.BeginWrite({arm.ticket,job,pins.writerEntry,pins.writerCallerReturn,true,{reinterpret_cast<const std::byte*>(bytes.data()),bytes.size()}});
            if(b.code!=sw::Code::Accepted||capture.ResolvedPath(b.token,pins.normalizerEntry,pins.normalizerCallerReturn,Utf8(path))!=sw::Code::Accepted||capture.EndWrite(b.token,true)!=sw::Code::Accepted)throw std::runtime_error("synthetic copied writer evidence failed");};
        write(100,main,Main);write(100,settings,Settings);write(200,index,Index);capture.BindIndexSubmission(arm.ticket,pins.indexGroupReturn,200,200);
        if(!capture.VerifyLatest(arm.ticket,{{200,1.,0.},true,-1,false,false}).fileGenerationMatched)throw std::runtime_error("synthetic index proof failed");
        auto boundaries=*stonks::checkpoint::NativePins(p.edition);ww::Submission submission{context,arm.ticket,p,100,100,boundaries.worldGroupEndReturn,{"saveslot_0","auto","saveslot_0/auto_0.save",0,0}};
        ww::CommitIndex commit{100,200,boundaries.worldCommitEntry,boundaries.worldCommitReturn,boundaries.indexFromCommitReturn,submission.pendingRow,{"saveslot_0","auto_0_seq","0"}};
        ww::NativeWorldSaveWitness world(GetCurrentThreadId(),capture,p);if(world.Arm(submission)!=sw::Code::Accepted||world.BindCommittedIndex(commit)!=sw::Code::Accepted)throw std::runtime_error("synthetic world row binding failed");
        auto matched=world.Verify({{100,1.,0.},true,true,true});if(!matched.fileSetGenerationsMatched)throw std::runtime_error("synthetic real file-set proof failed");
        store=std::make_unique<gen::Store>(root/"g",native);auto prepared=store->Prepare(*hop.record,submission,commit,matched);
        if(prepared.code!=gen::Code::Stored||!prepared.record)throw std::runtime_error("synthetic generation Store prepare failed");record=*prepared.record;complete=snapshots/("g-"+Hex(record.receiptId));
    }
    ns::Result Stage(){return ns::Stage(*store,record.receiptId,native,snapshots);}
};
struct Race {Fixture* f=nullptr;bool rename=false,createConflict=false,called=false,opened=false,written=false,moved=false,privateGuards=false,ancestorMoved=false,rootWriteOpened=false,ancestorWriteOpened=false;
    unsigned publicationMode=0;bool reparseAttempted=false,reparseSet=false,stageReplaced=false,rootDeleteOpened=false;};
void DuringRead(void* opaque)noexcept{auto& r=*static_cast<Race*>(opaque);r.called=true;
    if(r.privateGuards){
        r.moved=MoveFileExW(r.f->snapshots.c_str(),(r.f->root/"escaped-snapshots").c_str(),0)!=FALSE;
        r.ancestorMoved=MoveFileExW(r.f->root.c_str(),(r.f->root.wstring()+L"-escaped").c_str(),0)!=FALSE;
        auto h=CreateFileW(r.f->snapshots.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr);
        r.rootWriteOpened=h!=INVALID_HANDLE_VALUE;if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);
        h=CreateFileW(r.f->root.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr);
        r.ancestorWriteOpened=h!=INVALID_HANDLE_VALUE;if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);return;
    }
    if(r.createConflict){r.moved=CreateDirectoryW(r.f->complete.c_str(),nullptr)!=FALSE;return;}
    if(r.rename){r.moved=MoveFileExW(r.f->main.c_str(),(r.f->main.parent_path()/"old-main.save").c_str(),0)!=FALSE;if(!r.moved)return;}
    auto* writer=_wfopen(r.f->main.c_str(),L"wb");r.opened=writer!=nullptr;if(!writer)return;
    auto bytes=Main;bytes[0]='X';const auto count=std::fwrite(bytes.data(),1,bytes.size(),writer);const auto closed=std::fclose(writer);r.written=count==bytes.size()&&closed==0;
}
void AtPublication(void* opaque,const wchar_t* staging)noexcept{auto& r=*static_cast<Race*>(opaque);r.called=true;
    if(r.publicationMode==1){
        auto deletion=CreateFileW(r.f->snapshots.c_str(),DELETE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr);
        r.rootDeleteOpened=deletion!=INVALID_HANDLE_VALUE;if(deletion!=INVALID_HANDLE_VALUE)CloseHandle(deletion);
        r.moved=MoveFileExW(r.f->snapshots.c_str(),(r.f->root/"escaped-publication-root").c_str(),0)!=FALSE;
        if(r.moved)return;r.reparseAttempted=true;
        auto h=CreateFileW(r.f->snapshots.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(h==INVALID_HANDLE_VALUE)return;
        struct Mount {DWORD tag;USHORT length,reserved,subOffset,subLength,printOffset,printLength;wchar_t paths[512];} mount{};
        const auto target=(r.f->root/"outside").wstring(),substitute=L"\\??\\"+target;
        if(substitute.size()+target.size()+2<std::size(mount.paths)){
            mount.tag=IO_REPARSE_TAG_MOUNT_POINT;mount.subLength=static_cast<USHORT>(substitute.size()*2);mount.printOffset=mount.subLength+2;mount.printLength=static_cast<USHORT>(target.size()*2);
            std::memcpy(mount.paths,substitute.data(),mount.subLength);std::memcpy(reinterpret_cast<std::byte*>(mount.paths)+mount.printOffset,target.data(),mount.printLength);
            mount.length=static_cast<USHORT>(8+mount.printOffset+mount.printLength+2);DWORD ignored=0;
            r.reparseSet=DeviceIoControl(h,FSCTL_SET_REPARSE_POINT,&mount,mount.length+8,nullptr,0,&ignored,nullptr)!=FALSE;
        }CloseHandle(h);return;
    }
    if(r.publicationMode==2){r.moved=MoveFileExW(staging,(r.f->snapshots/"moved-stage").c_str(),0)!=FALSE;if(r.moved)r.stageReplaced=CreateDirectoryW(staging,nullptr)!=FALSE;return;}
    if(r.publicationMode==3){
        r.moved=CreateDirectoryW(r.f->complete.c_str(),nullptr)!=FALSE;if(!r.moved)return;
        r.written=true;for(const auto* name:{L"world.save",L"settings.ini",L"savedb.9800",L"generation.nfs1"})
            if(!CopyFileW((std::filesystem::path(staging)/name).c_str(),(r.f->complete/name).c_str(),TRUE))r.written=false;
    }
}
struct Clear {~Clear(){ns::detail::AfterSourceOpenForCheck=nullptr;ns::detail::BeforePublicationForCheck=nullptr;ns::detail::CheckContext=nullptr;}};
void Tests(){
    {
        Fixture f;auto r=f.Stage();if(r.code!=ns::Code::Preserved)throw std::runtime_error(std::string("first Stage: ")+ns::Name(r.code)+" stage="+ns::detail::StageForCheck+" error="+std::to_string(ns::detail::ErrorForCheck)+" rename="+std::to_string(ns::detail::RenameErrorForCheck));
        Check(r.preservedGeneration&&r.completePath==f.complete&&r.retainedStagingPath.empty(),"validated actual Store receipt publishes one private directory");
        Check(Read(r.completePath/"world.save")==Main&&Read(r.completePath/"settings.ini")==Settings&&Read(r.completePath/"savedb.9800")==Index,"all private output roles preserve exact matched bytes including embedded NUL");
        Check(!r.ready&&!r.checkpointProven&&!r.reloadProven,"private snapshot confers no load, checkpoint or Ready authority");
        Check(Read(f.main)==Main&&Read(f.settings)==Settings&&Read(f.index)==Index,"stager leaves every native fixture file unchanged");
        auto changed=Main;changed[0]='X';Disk(f.main,changed);r=f.Stage();Check(r.code==ns::Code::Duplicate&&r.preservedGeneration,"verified private duplicate survives native autosave rotation without rereading rotated sources");
    }
    for(unsigned role=0;role<4;++role){Fixture f;Check(f.Stage().code==ns::Code::Preserved,"fresh snapshot setup succeeds");const auto path=f.complete/(role==0?"world.save":role==1?"settings.ini":role==2?"savedb.9800":"generation.nfs1");auto bytes=Read(path);bytes[0]^=1;Disk(path,bytes);
        auto r=f.Stage();Check(r.code==ns::Code::Conflict&&!r.preservedGeneration&&Read(path)==bytes,"conflicting private bytes or metadata never overwrite or become Duplicate");}
    for(unsigned role=0;role<3;++role){Fixture f;const auto path=role==0?f.main:role==1?f.settings:f.index;auto bytes=Read(path);bytes[0]^=1;Disk(path,bytes);const auto r=f.Stage();
        Check(r.code==ns::Code::SourceChanged&&!r.preservedGeneration&&!std::filesystem::exists(f.complete),"changed expected source SHA prevents complete publication");
        Check(!r.retainedStagingPath.empty()&&std::filesystem::is_directory(r.retainedStagingPath),"ambiguous incomplete private staging directory is preserved");}
    {
        Fixture f;Disk(f.main,"short");const auto r=f.Stage();Check(r.code==ns::Code::SourceChanged&&!std::filesystem::exists(f.complete),"source length mismatch rejects before publication");
    }
    {
        Fixture f;if(!DeleteFileW(f.main.c_str()))throw std::runtime_error("synthetic missing-file setup failed");Check(f.Stage().code==ns::Code::SourceReadFailure&&!std::filesystem::exists(f.complete),"missing native source cannot create complete snapshot");
    }
    {
        Fixture f;const auto outside=f.root/"alias";if(!MoveFileExW(f.main.c_str(),outside.c_str(),0)||!CreateHardLinkW(f.main.c_str(),outside.c_str(),nullptr))throw std::runtime_error("synthetic hardlink setup failed");Check(f.Stage().code==ns::Code::PathRejected,"native file hardlink alias fails even with matching expected bytes");
    }
    for(bool rename:{false,true}){Fixture f;Race race{&f,rename};Clear clear;ns::detail::AfterSourceOpenForCheck=DuringRead;ns::detail::CheckContext=&race;const auto r=f.Stage();
        Check(race.called&&race.opened&&race.written&&(!rename||race.moved),"native-style wb writer and rename succeed while stager holds source handles");
        Check(!r.preservedGeneration&&!std::filesystem::exists(f.complete),"racing write or identity replacement fails generation preservation");}
    {
        Fixture f;Race race;race.f=&f;race.privateGuards=true;Clear clear;ns::detail::AfterSourceOpenForCheck=DuringRead;ns::detail::CheckContext=&race;const auto r=f.Stage();
        Check(race.called&&!race.moved&&!race.ancestorMoved&&!race.rootWriteOpened&&!race.ancestorWriteOpened,"private root and ancestor mutation attempts are denied while absolute private creates are possible");
        Check(r.code==ns::Code::Preserved,"private mutation guards preserve normal private snapshot creation");
    }
    {
        Fixture f;std::filesystem::create_directory(f.root/"outside");Race race;race.f=&f;race.publicationMode=1;Clear clear;ns::detail::BeforePublicationForCheck=AtPublication;ns::detail::CheckContext=&race;const auto r=f.Stage();
        Check(race.called&&!race.rootDeleteOpened&&!race.moved&&race.reparseAttempted,"publication parent denies actual DELETE access and rename while reparse mutation is attempted");
        Check(std::filesystem::is_empty(f.root/"outside")&&(!race.reparseSet||!r.preservedGeneration),"publication reparse race cannot create any snapshot file outside private root");
    }
    {
        Fixture f;Race race;race.f=&f;race.publicationMode=2;Clear clear;ns::detail::BeforePublicationForCheck=AtPublication;ns::detail::CheckContext=&race;const auto r=f.Stage();
        Check(race.called&&((!race.moved&&r.code==ns::Code::Preserved)||(race.moved&&race.stageReplaced&&!r.preservedGeneration&&!std::filesystem::exists(f.complete))),"source-stage substitution is denied with valid original preserved or rejected before publication");
    }
    {
        Fixture f;Race race;race.f=&f;race.publicationMode=3;Clear clear;ns::detail::BeforePublicationForCheck=AtPublication;ns::detail::CheckContext=&race;const auto r=f.Stage();
        Check(race.called&&race.moved&&race.written&&r.code==ns::Code::Duplicate&&r.preservedGeneration,"racing complete destination is Duplicate only after all actual private bytes and metadata verify");
        Check(!r.retainedStagingPath.empty()&&std::filesystem::is_directory(r.retainedStagingPath),"racing valid duplicate keeps its unpublished staging evidence");
    }
    {
        Fixture f;Race race;race.f=&f;race.createConflict=true;Clear clear;ns::detail::AfterSourceOpenForCheck=DuringRead;ns::detail::CheckContext=&race;const auto r=f.Stage();
        Check((race.moved&&r.code==ns::Code::Conflict&&!r.preservedGeneration&&std::filesystem::is_empty(f.complete))||(!race.moved&&r.code==ns::Code::Preserved),"competing destination creation is denied or atomic publication preserves conflict without overwrite");
        Check(!race.moved||(!r.retainedStagingPath.empty()&&std::filesystem::exists(r.retainedStagingPath/"generation.nfs1")),"any actually raced unpublished staging evidence remains for recovery");
    }
    {
        Fixture f;CreateDirectoryW(f.complete.c_str(),nullptr);Check(f.Stage().code==ns::Code::Conflict&&std::filesystem::is_empty(f.complete),"preexisting unoccupied-looking destination is a conflict, never reused");
    }
    {
        Fixture f;f.Stage();Disk(f.complete/"unexpected", "foreign");Check(f.Stage().code==ns::Code::Conflict,"private complete directory with extra files is rejected");
    }
    {
        Fixture f;auto missing=f.record.receiptId;missing[0]^=1;auto r=ns::Stage(*f.store,missing,f.native,f.snapshots);Check(r.code==ns::Code::MissingReceipt&&!r.preservedGeneration,"caller cannot submit forged DTO or missing receipt as generation authority");
        ho::Key zero{};Check(ns::Stage(*f.store,zero,f.native,f.snapshots).code==ns::Code::ReceiptRejected,"absent zero receipt cannot authorize file reads");
    }
    {
        Fixture f;std::filesystem::create_directory(f.native/"snapshots");Check(ns::Stage(*f.store,f.record.receiptId,f.native,f.native/"snapshots").code==ns::Code::InvalidRoot,"private snapshot root cannot overlap native profile");
        Check(ns::Stage(*f.store,f.record.receiptId,L"relative-native",f.snapshots).code==ns::Code::InvalidRoot,"relative native root cannot select arbitrary files");
    }
    {
        Fixture f;if(!SetFileAttributesW(f.main.c_str(),FILE_ATTRIBUTE_READONLY))throw std::runtime_error("synthetic readonly setup failed");Check(f.Stage().code==ns::Code::Preserved,"native read-only source attributes remain compatible with preservation");
    }
}
}
int wmain(int argc,wchar_t** argv){try{if(argc!=2)throw std::runtime_error("expected new ignored fixture root");cases=std::filesystem::absolute(argv[1]);if(std::filesystem::exists(cases))throw std::runtime_error("fixture root exists");std::filesystem::create_directories(cases);Tests();std::cout<<checks<<" native snapshot stager checks PASS\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
