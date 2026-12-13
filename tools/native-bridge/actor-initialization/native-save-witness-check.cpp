#include <windows.h>
#include "native-save-witness.hpp"
#include <algorithm>
#include <fstream>
#include <cstdio>
#pragma warning(disable:4996) // Intentionally exercise exact native _wfopen wb semantics on private fixtures.
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>

namespace sw=stonks::savewitness;
namespace stonks::savewitness::detail {extern void(*ReadbackSnapshotForCheck)(void*)noexcept;extern void* ReadbackCheckContext;}
namespace {
unsigned checks=0,serial=0;
std::filesystem::path cases;
void Check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);++checks;std::cout<<"PASS "<<text<<'\n';}
sw::Context Context(stonks::hostopening::Edition edition){sw::Context c;c.world[0]=1;c.session[0]=2;c.host[0]=3;c.creationEpoch=1;c.controllerId=123;c.slot="saveslot_0";c.edition=edition;return c;}
std::string Utf8(const std::filesystem::path& p){auto s=p.u8string();return {reinterpret_cast<const char*>(s.data()),s.size()};}
const std::vector<std::byte> payload{std::byte{'i'},std::byte{0},std::byte{'n'},std::byte{'d'},std::byte{'e'},std::byte{'x'}};
struct ObserverFirst {
    std::filesystem::path file,backup;std::vector<std::byte> bytes;
    bool replace=false,called=false,opened=false,written=false,moved=false;
};
void NativeWriterWhileObserverOpen(void* opaque)noexcept{
    auto& c=*static_cast<ObserverFirst*>(opaque);c.called=true;
    if(c.replace){c.moved=MoveFileExW(c.file.c_str(),c.backup.c_str(),0)!=FALSE;if(!c.moved)return;}
    auto* stream=_wfopen(c.file.c_str(),L"wb");c.opened=stream!=nullptr;if(!stream)return;
    const auto count=std::fwrite(c.bytes.data(),1,c.bytes.size(),stream);const auto closed=std::fclose(stream);
    c.written=count==c.bytes.size()&&closed==0;
}
struct ClearReadbackCheck {~ClearReadbackCheck(){sw::detail::ReadbackSnapshotForCheck=nullptr;sw::detail::ReadbackCheckContext=nullptr;}};
struct Fixture {
    std::filesystem::path root,file;sw::NativeSaveWitness observer{GetCurrentThreadId()};sw::Ticket ticket;sw::Pins pins;
    explicit Fixture(stonks::hostopening::Edition e=stonks::hostopening::Edition::Gog){
        root=cases/std::to_string(++serial);std::filesystem::create_directory(root);file=root/"savedb.9800";pins=*sw::NativePins(e);
        auto r=observer.Arm(Context(e),root);if(r.code!=sw::Code::Accepted)throw std::runtime_error(std::string("fixture Arm: ")+sw::CodeName(r.code));ticket=r.ticket;
    }
    void Disk(const std::vector<std::byte>& bytes=payload){std::ofstream f(file,std::ios::binary|std::ios::trunc);f.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));if(!f)throw std::runtime_error("fixture write failed");}
    sw::BeginResult Begin(std::uint64_t id=200,const std::vector<std::byte>& bytes=payload){return observer.BeginWrite({ticket,id,pins.writerEntry,pins.writerCallerReturn,true,bytes});}
    sw::Token Capture(std::uint64_t id=200,bool success=true,const std::filesystem::path& path={}){
        auto b=Begin(id);if(b.code!=sw::Code::Accepted)throw std::runtime_error("capture Begin failed");
        if(observer.ResolvedPath(b.token,pins.normalizerEntry,pins.normalizerCallerReturn,Utf8(path.empty()?file:path))!=sw::Code::Accepted
            ||observer.EndWrite(b.token,success)!=sw::Code::Accepted)throw std::runtime_error("capture end failed");return b.token;
    }
    sw::Code Bind(std::uint64_t id=200){return observer.BindIndexSubmission(ticket,pins.indexGroupReturn,id,static_cast<std::int64_t>(id));}
    sw::Completion Complete(std::uint64_t id=200){return {{id,1.0,0.0},true,-1,false,false};}
    sw::Result Verify(){return observer.VerifyLatest(ticket,Complete());}
};
void Tests(){
    for(auto e:{stonks::hostopening::Edition::Gog,stonks::hostopening::Edition::Steam}){
        Fixture f(e);f.Disk();f.Capture();Check(f.observer.Drain(f.ticket)==sw::Code::Pending&&!f.observer.Evidence(f.ticket).fileGenerationMatched,"worker capture before native group binding grants no authority");
        Check(f.Bind()==sw::Code::Accepted&&f.observer.Drain(f.ticket)==sw::Code::Accepted,"late exact new group binding correlates pending copied payload");
        auto result=f.Verify();Check(result.code==sw::Code::FileGenerationMatched&&result.fileGenerationMatched&&result.byteCount==payload.size(),"both editions prove only matching file generation from exact job bytes");
        auto other=f.ticket;other.generation[0]^=1;Check(!f.observer.VerifyLatest(other,f.Complete()).fileGenerationMatched,"foreign ticket cannot receive existing successful file authority");
        Check(f.Bind()==sw::Code::Duplicate&&f.Verify().fileGenerationMatched,"exact submission retry and stable readback are idempotent");
    }
    {
        Fixture f;f.Disk();f.Bind();f.Capture();Check(f.Verify().fileGenerationMatched,"engine binding may precede worker payload capture");
        auto changed=payload;changed[0]=std::byte{'x'};f.Disk(changed);Check(f.Verify().code==sw::Code::ContentMismatch&&!f.observer.Evidence(f.ticket).fileGenerationMatched,"same-length replacement is detected by expected payload digest");
    }
    for(unsigned change=0;change<2;++change){Fixture f;auto bytes=payload;if(change)bytes.push_back(std::byte{0});else bytes.pop_back();f.Disk(bytes);f.Capture();f.Bind();Check(f.Verify().code==sw::Code::ContentMismatch,"short or trailing native write cannot satisfy exact expected byte count");}
    {
        Fixture f;f.Disk();auto bytes=payload;auto b=f.Begin(200,bytes);std::fill(bytes.begin(),bytes.end(),std::byte{'x'});
        f.observer.ResolvedPath(b.token,f.pins.normalizerEntry,f.pins.normalizerCallerReturn,Utf8(f.file));f.observer.EndWrite(b.token,true);f.Bind();
        Check(f.Verify().fileGenerationMatched,"BeginWrite hashes synchronously and retains no caller span or native bytes pointer");
    }
    {
        Fixture f;auto b=f.Begin();f.Bind();Check(f.observer.Drain(f.ticket)==sw::Code::Pending,"writer entry alone cannot replace normalizer and whole writer return");
        f.observer.ResolvedPath(b.token,f.pins.normalizerEntry,f.pins.normalizerCallerReturn,Utf8(f.file));Check(f.observer.Drain(f.ticket)==sw::Code::Pending,"resolved path alone cannot replace whole writer return");
        f.observer.EndWrite(b.token,false);Check(f.observer.Drain(f.ticket)==sw::Code::NativeWriteFailure,"native false write result fails its bound generation");
    }
    {
        Fixture f;f.Capture();f.Bind();Check(f.Verify().code==sw::Code::ReadbackFailure,"successful callback without actual file cannot establish generation");
    }
    for(unsigned mode=0;mode<5;++mode){Fixture f;auto path=mode==0?f.root/"another.9800":mode==1?cases/"savedb.9800":mode==2?f.root/"savedb.9800:stream":mode==3?std::filesystem::path("savedb.9800"):f.root/"child"/".."/"savedb.9800";f.Disk();f.Capture(200,true,path);f.Bind();Check(f.observer.Drain(f.ticket)==sw::Code::PathRejected,"wrong basename/profile/ADS/relative/dot alias resolved path is rejected");}
    {
        Fixture f;f.Disk();f.Capture(999,true,cases/"foreign.9800");f.Capture();f.Bind();Check(f.Verify().fileGenerationMatched,"unbound unrelated save never substitutes for owned index payload");
    }
    {
        Fixture f;f.Disk();f.Capture();f.Bind();f.Capture(201);Check(f.observer.Drain(f.ticket)==sw::Code::Pending,"racing unbound index rewrite blocks proof of previous submission");
        f.Bind(201);Check(!f.observer.VerifyLatest(f.ticket,f.Complete()).fileGenerationMatched,"old async completion cannot prove later rewrite");
        Check(f.observer.VerifyLatest(f.ticket,f.Complete(201)).fileGenerationMatched,"latest rewrite needs its own payload and matched completion");
        Check(f.Bind()==sw::Code::ConflictingEvidence,"old submission replay cannot roll latest generation backward");
    }
    {
        Fixture f;f.Disk();f.Capture();f.Capture();f.Bind();Check(f.observer.Drain(f.ticket)==sw::Code::ConflictingEvidence,"multiple actual writer executions for one index job are quarantined");
    }
    for(unsigned mode=0;mode<10;++mode){Fixture f;f.Disk();f.Capture();f.Bind();auto c=f.Complete();
        switch(mode){case 0:c.fields.status=0.0;break;case 1:c.fields.status=std::nullopt;break;case 2:c.fields.errorCode=std::nullopt;break;case 3:c.fields.errorCode=4.0;break;case 4:c.fields.errorCode=std::numeric_limits<double>::quiet_NaN();break;case 5:c.fields.status=std::numeric_limits<double>::infinity();break;case 6:c.wholeHandlerReturned=false;break;case 7:c.savedbIdAfter=200;break;case 8:c.savePending=true;break;default:c.switchCommitPending=true;}
        Check(f.observer.VerifyLatest(f.ticket,c).code==sw::Code::MissingCompletion,"typed status1/error0 whole handler and idle queue are all mandatory");}
    {
        Fixture f;auto b=f.Begin();Check(f.observer.ResolvedPath(b.token,f.pins.normalizerEntry,f.pins.normalizerCallerReturn,Utf8(f.file))==sw::Code::Accepted
            &&f.observer.ResolvedPath(b.token,f.pins.normalizerEntry,f.pins.normalizerCallerReturn,Utf8(f.file))==sw::Code::Duplicate,"exact repeated normalizer witness is idempotent");
        Check(f.observer.ResolvedPath(b.token,f.pins.normalizerEntry,f.pins.normalizerCallerReturn,Utf8(f.root/"other"))==sw::Code::ConflictingEvidence,"conflicting resolved paths for same write token fail closed");
    }
    {
        Fixture f;auto b=f.Begin();Check(f.observer.ResolvedPath(b.token,f.pins.normalizerEntry,f.pins.normalizerCallerReturn,std::string("bad\xc0\xaf",5))==sw::Code::Accepted,"worker only queues bounded copied path bytes");
        f.observer.EndWrite(b.token,true);f.Bind();Check(f.observer.Drain(f.ticket)==sw::Code::PathRejected,"engine drain rejects malformed UTF8 before file access");
    }
    {
        Fixture f;auto b=f.Begin();Check(f.observer.ResolvedPath(b.token,f.pins.normalizerEntry,f.pins.normalizerCallerReturn+1,Utf8(f.file))==sw::Code::WrongBoundary,"unproved normalizer caller cannot provide OS path witness");
    }
    {
        Fixture f;Check(f.observer.BeginWrite({f.ticket,200,f.pins.writerEntry,f.pins.writerCallerReturn+1,true,payload}).code==sw::Code::WrongBoundary,"foreign writer callsite cannot supply expected native bytes");
    }
    {
        Fixture f;std::vector<std::byte> huge(sw::MaxPayload+1);Check(f.Begin(200,huge).code==sw::Code::InvalidInput,"native payload size bound is enforced before hashing");
    }
    {
        Fixture f;for(unsigned i=0;i<sw::MaxPending;++i)f.Capture(1000+i,true,f.root/"other.9800");Check(f.Begin(5000).code==sw::Code::Capacity&&!f.observer.Evidence(f.ticket).fileGenerationMatched,"fixed pending evidence capacity cannot evict or adopt old records");
    }
    {
        Fixture f;for(unsigned i=0;i<sw::MaxIndexJobs;++i)f.Bind(1000+i);Check(f.Bind(5000)==sw::Code::Capacity,"index rewrite history is bounded without overwriting old identities");
    }
    {
        Fixture f;sw::Code result=sw::Code::Accepted;std::thread t([&]{result=f.Bind();});t.join();Check(result==sw::Code::WrongThread,"worker cannot bind engine index ownership");
        std::thread capture([&]{f.Capture();});capture.join();f.Disk();f.Bind();Check(f.Verify().fileGenerationMatched,"worker value capture can safely drain on engine thread");
    }
    {
        Fixture f;std::array<std::thread,8> threads;std::array<sw::Code,8> results{};
        for(unsigned i=0;i<threads.size();++i)threads[i]=std::thread([&,i]{auto b=f.Begin(1000+i);results[i]=b.code;if(b.code==sw::Code::Accepted){f.observer.ResolvedPath(b.token,f.pins.normalizerEntry,f.pins.normalizerCallerReturn,Utf8(f.root/"other.9800"));f.observer.EndWrite(b.token,true);}});
        for(auto& t:threads)t.join();Check(std::all_of(results.begin(),results.end(),[](auto c){return c==sw::Code::Accepted;}),"concurrent workers preserve distinct fixed queue tokens");
        f.Disk();f.Capture();f.Bind();Check(f.Verify().fileGenerationMatched,"foreign concurrent writes cannot replace actual owned index evidence");
    }
    {
        Fixture f;auto outside=cases/"outside.9800";{std::ofstream stream(outside,std::ios::binary);stream.write(reinterpret_cast<const char*>(payload.data()),payload.size());}
        if(!CreateHardLinkW(f.file.c_str(),outside.c_str(),nullptr))throw std::runtime_error("fixture hardlink setup denied");
        f.Capture();f.Bind();Check(f.Verify().code==sw::Code::PathRejected,"readback rejects hardlink alias despite matching content and lexical path");
    }
    {
        Fixture f;f.Disk();f.Capture();f.Bind();auto changed=payload;changed[0]=std::byte{'x'};
        auto* writer=_wfopen(f.file.c_str(),L"wb");if(!writer)throw std::runtime_error("fixture wb writer-first open failed");
        const bool wrote=std::fwrite(changed.data(),1,changed.size(),writer)==changed.size()&&std::fflush(writer)==0;
        auto result=f.Verify();const bool closed=std::fclose(writer)==0;
        Check(wrote&&closed&&result.code==sw::Code::ContentMismatch&&!result.fileGenerationMatched,"writer-first native wb remains compatible and changed bytes fail proof");
    }
    for(bool replace:{false,true}){
        Fixture f;f.Disk();f.Capture();f.Bind();ObserverFirst c{f.file,f.root/"old-index.9800",payload,replace};
        if(!replace)c.bytes[0]=std::byte{'x'};
        ClearReadbackCheck clear;sw::detail::ReadbackCheckContext=&c;sw::detail::ReadbackSnapshotForCheck=NativeWriterWhileObserverOpen;
        const auto result=f.Verify();
        Check(c.called&&c.opened&&c.written&&(!replace||c.moved),"observer-first read handle never denies real wb write or rename/replacement");
        Check(!result.fileGenerationMatched&&(result.code==sw::Code::ContentMismatch||result.code==sw::Code::PathRejected),"observer-first changed bytes or replaced path identity fail closed");
    }
    {
        Fixture f;auto other=f.ticket;other.generation[0]^=1;Check(f.observer.BeginWrite({other,200,f.pins.writerEntry,f.pins.writerCallerReturn,true,payload}).code==sw::Code::IgnoredForeign,"stale generation ticket cannot enqueue worker evidence");
        auto changed=Context(stonks::hostopening::Edition::Gog);changed.creationEpoch++;Check(f.observer.Arm(changed,f.root).code==sw::Code::WrongOrder,"observer cannot adopt a second epoch/controller/slot context");
    }
}
}
int main(int argc,char** argv){try{if(argc!=2)throw std::runtime_error("provide fresh ignored fixture directory");cases=std::filesystem::absolute(argv[1]);if(std::filesystem::exists(cases))throw std::runtime_error("fixture root already exists");std::filesystem::create_directories(cases);Tests();std::cout<<checks<<" native write witness checks passed; component performed no native writes or actor grants.\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
