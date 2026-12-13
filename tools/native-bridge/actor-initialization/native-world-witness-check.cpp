#include <windows.h>
#include "native-world-witness.hpp"
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>
namespace sw=stonks::savewitness;
namespace ww=stonks::worldwitness;
namespace stonks::savewitness::detail {extern void(*ReadbackSnapshotForCheck)(void*)noexcept;extern void* ReadbackCheckContext;}
namespace {
std::filesystem::path cases;unsigned checks=0,serial=0;
void Check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);++checks;std::cout<<"PASS "<<message<<'\n';}
std::string Utf8(const std::filesystem::path& p){const auto s=p.u8string();return {reinterpret_cast<const char*>(s.data()),s.size()};}
const std::vector<std::byte> mainBytes{std::byte{'w'},std::byte{0},std::byte{'r'},std::byte{'l'},std::byte{'d'}};
const std::vector<std::byte> settingsBytes{std::byte{'s'},std::byte{'e'},std::byte{'t'}};
const std::vector<std::byte> indexBytes{std::byte{'i'},std::byte{'n'},std::byte{'d'},std::byte{'x'}};
stonks::hostopening::Provenance Provenance(stonks::hostopening::Edition e){
    stonks::hostopening::Provenance p;p.world[0]=1;p.session[0]=2;p.host[0]=3;p.creationEpoch=17;p.controllerId=123;p.edition=e;p.requestId=41;p.selectionFingerprint[0]=4;
    const auto pins=*stonks::checkpoint::NativePins(e);p.gostartEntryRva=pins.gostartEntry;p.afterCreationReturnRva=pins.afterCreationReturn;p.nativeSaveCallRva=pins.creationSaveReturn-5;return p;
}
struct Fixture {
    std::filesystem::path root,main,settings,index;
    sw::NativeSaveWitness capture{GetCurrentThreadId()};stonks::hostopening::Provenance trusted;ww::NativeWorldSaveWitness world;
    sw::Ticket ticket;sw::Pins writer;stonks::checkpoint::Pins pins;ww::Submission submission;ww::CommitIndex commit;
    explicit Fixture(stonks::hostopening::Edition edition=stonks::hostopening::Edition::Gog):trusted(Provenance(edition)),world(GetCurrentThreadId(),capture,trusted){
        root=cases/std::to_string(++serial);std::filesystem::create_directories(root/"saveslot_4");
        main=root/"saveslot_4"/"auto_0.save";settings=root/"settings.ini";index=root/"savedb.9800";
        sw::Context c;c.world[0]=1;c.session[0]=2;c.host[0]=3;c.creationEpoch=17;c.controllerId=123;c.slot="saveslot_4";c.edition=edition;
        const auto armed=capture.Arm(c,root);if(armed.code!=sw::Code::Accepted)throw std::runtime_error("capture Arm failed");ticket=armed.ticket;
        writer=*sw::NativePins(edition);pins=*stonks::checkpoint::NativePins(edition);
        submission.context=c;submission.ticket=ticket;submission.openingProvenance=trusted;
        submission.worldJobId=submission.saveIdAfter=100;submission.worldGroupReturnRva=pins.worldGroupEndReturn;
        submission.pendingRow={c.slot,"auto","saveslot_4/auto_0.save",0,1};
        commit={100,200,pins.worldCommitEntry,pins.worldCommitReturn,pins.indexFromCommitReturn,submission.pendingRow,{c.slot,"auto_0_seq","1"}};
    }
    void Disk(const std::filesystem::path& p,const std::vector<std::byte>& bytes){std::ofstream f(p,std::ios::binary|std::ios::trunc);f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());if(!f)throw std::runtime_error("fixture write failed");}
    void Capture(std::uint64_t job,const std::filesystem::path& p,const std::vector<std::byte>& bytes,bool success=true){
        const auto b=capture.BeginWrite({ticket,job,writer.writerEntry,writer.writerCallerReturn,true,bytes});
        if(b.code!=sw::Code::Accepted||capture.ResolvedPath(b.token,writer.normalizerEntry,writer.normalizerCallerReturn,Utf8(p))!=sw::Code::Accepted||capture.EndWrite(b.token,success)!=sw::Code::Accepted)throw std::runtime_error("fixture capture failed");
    }
    void Member(const std::filesystem::path& p,const std::vector<std::byte>& bytes,std::uint64_t job=100){Disk(p,bytes);Capture(job,p,bytes);}
    sw::Completion IndexCompletion(std::uint64_t job=200){return {{job,1.,0.},true,-1,false,false};}
    void Index(){Member(index,indexBytes,200);if(capture.BindIndexSubmission(ticket,writer.indexGroupReturn,200,200)!=sw::Code::Accepted||!capture.VerifyLatest(ticket,IndexCompletion()).fileGenerationMatched)throw std::runtime_error("fixture index proof failed");}
    void Both(){Member(main,mainBytes);Member(settings,settingsBytes);Index();}
    void Bind(){if(world.Arm(submission)!=ww::Code::Accepted||world.BindCommittedIndex(commit)!=ww::Code::Accepted)throw std::runtime_error("world binding failed");}
    ww::Completion Completion(){return {{100,1.,0.},true,true,true};}
};
struct Race {Fixture* f;bool ran=false;};
void RaceWrite(void* context)noexcept{auto& r=*static_cast<Race*>(context);if(r.ran)return;r.ran=true;try{r.f->Capture(999,r.f->main,mainBytes);}catch(...){}}
struct Clear {~Clear(){sw::detail::ReadbackSnapshotForCheck=nullptr;sw::detail::ReadbackCheckContext=nullptr;}};
void Tests(){
    for(auto e:{stonks::hostopening::Edition::Gog,stonks::hostopening::Edition::Steam}){
        Fixture f(e);f.Both();f.Bind();auto result=f.world.Verify(f.Completion());
        Check(result.fileSetGenerationsMatched&&result.nativeRowWitnessBound&&result.main.byteCount==mainBytes.size()&&result.settings.byteCount==settingsBytes.size()&&result.index.byteCount==indexBytes.size(),"both editions bind actual main/settings/index bytes to one trusted row generation");
        Check(!result.ready&&!result.checkpointProven&&!result.reloadProven&&!result.diskIndexRowDecoded,"generation proof never claims decoded disk row, loadability, checkpoint or Ready");
        Check(f.world.Arm(f.submission)==ww::Code::Duplicate&&f.world.BindCommittedIndex(f.commit)==ww::Code::Duplicate&&f.world.Verify(f.Completion()).fileSetGenerationsMatched,"identical native witness retry preserves generation identity");
    }
    for(auto e:{stonks::hostopening::Edition::Gog,stonks::hostopening::Edition::Steam}){Fixture f(e);f.Member(f.root/"stonks.9800",settingsBytes,99);f.Both();f.Bind();Check(f.world.Verify(f.Completion()).fileSetGenerationsMatched,"independent exact-root global-achievement job never joins or invalidates WORLD/INDEX evidence");}
    for(unsigned role=0;role<5;++role){Fixture f;const auto file=role==0?f.main:role==1?f.settings:role==2?f.index:role==3?f.root/"other"/"stonks.9800":f.root/"skin_unlocks.9800";std::filesystem::create_directories(file.parent_path());if(role!=2)f.Member(file,settingsBytes,99);f.Both();if(role==2)f.Member(file,settingsBytes,99);f.Bind();Check(!f.world.Verify(f.Completion()).fileSetGenerationsMatched,"unbound protected-file writers, other directories and unaudited profile filenames remain rejected");}
    {Fixture f;f.Member(f.root/"stonks.9800",settingsBytes);f.Both();f.Bind();Check(!f.world.Verify(f.Completion()).fileSetGenerationsMatched,"achievement filename cannot become an extra owned WORLD member");}
    for(unsigned mode=0;mode<3;++mode){Fixture f;f.Member(f.root/"stonks.9800",settingsBytes,99);if(mode==0)f.Member(f.settings,settingsBytes);if(mode==1)f.Member(f.main,mainBytes);f.Index();f.Bind();Check(!f.world.Verify(f.Completion()).fileSetGenerationsMatched,"achievement write cannot replace settings-only, main-only or absent native group members");}
    for(auto e:{stonks::hostopening::Edition::Gog,stonks::hostopening::Edition::Steam}){
        Fixture f(e);f.submission.pendingRow.sequence=0;f.commit.pendingBeforeCommit.sequence=0;f.commit.committedBeforeIndex.rawSequenceValue="0";
        f.Both();f.Bind();Check(f.world.Verify(f.Completion()).fileSetGenerationsMatched,"native first save sequence ZERO and independent raw STRING zero prove a real file set in both editions");
    }
    {
        Fixture f;f.submission.pendingRow.sequence=0;f.commit.pendingBeforeCommit.sequence=0;f.commit.committedBeforeIndex.rawSequenceValue="0.0000000000000000";
        f.Both();f.Bind();Check(f.world.Verify(f.Completion()).fileSetGenerationsMatched,"zero sequence allows exact zero-only fractional raw string without floating conversion");
    }
    for(const auto* raw:{"","1","00","-0","+0","0e0","0.1"}){
        Fixture f;f.submission.pendingRow.sequence=0;f.commit.pendingBeforeCommit.sequence=0;f.commit.committedBeforeIndex.rawSequenceValue=raw;f.Both();f.world.Arm(f.submission);
        Check(f.world.BindCommittedIndex(f.commit)==ww::Code::ConflictingEvidence,"zero sequence still rejects absent, mismatching, signed, exponent and nonzero fractional cache evidence");
    }
    {
        Fixture f;f.Both();f.submission.pendingRow.sequence=stonks::hostopening::MaxExactId+1;
        Check(f.world.Arm(f.submission)==ww::Code::InvalidInput,"sequence greater than native exact integer bound cannot arm");
    }
    {
        Fixture f;f.Member(f.main,mainBytes);f.Member(f.settings,settingsBytes,101);f.Index();f.Bind();Check(!f.world.Verify(f.Completion()).fileSetGenerationsMatched,"a foreign group settings member cannot complete selected WORLD group");
    }
    {
        Fixture f;f.Both();f.Capture(100,f.main,mainBytes);f.Bind();Check(!f.world.Verify(f.Completion()).fileSetGenerationsMatched,"duplicate native main member rejects ambiguity even with identical bytes");
    }
    {
        Fixture f;f.Member(f.main,mainBytes);f.Disk(f.settings,settingsBytes);f.Capture(100,f.settings,settingsBytes,false);f.Index();f.Bind();Check(f.world.Verify(f.Completion()).code==ww::Code::NativeWriteFailure,"one false native member result cannot be hidden by successful async map");
    }
    for(unsigned mode=0;mode<3;++mode){Fixture f;f.Both();f.Bind();const auto p=mode==0?f.main:mode==1?f.settings:f.index;auto bytes=mode==0?mainBytes:mode==1?settingsBytes:indexBytes;bytes[0]=std::byte{'X'};f.Disk(p,bytes);Check(!f.world.Verify(f.Completion()).fileSetGenerationsMatched,"same-length rewrite of any required file rejects expected SHA proof");}
    {
        Fixture f;const auto outside=cases/"foreign-main.save";f.Disk(outside,mainBytes);f.Capture(100,outside,mainBytes);f.Member(f.settings,settingsBytes);f.Index();f.Bind();Check(f.world.Verify(f.Completion()).code==ww::Code::PathRejected,"actual writer path outside trusted profile cannot substitute matching main bytes");
    }
    {
        Fixture f;const auto outside=cases/"linked-main.save";f.Disk(outside,mainBytes);if(!CreateHardLinkW(f.main.c_str(),outside.c_str(),nullptr))throw std::runtime_error("private hardlink fixture denied");f.Capture(100,f.main,mainBytes);f.Member(f.settings,settingsBytes);f.Index();f.Bind();Check(f.world.Verify(f.Completion()).code==ww::Code::PathRejected,"secure shared readback rejects hardlink identity alias for native main save");
    }
    for(unsigned mode=0;mode<7;++mode){Fixture f;f.Both();auto& s=f.submission;switch(mode){case 0:s.context.world[0]^=1;break;case 1:s.openingProvenance.requestId=0;break;case 2:s.openingProvenance.host[0]^=1;break;case 3:s.openingProvenance.creationEpoch++;break;case 4:s.saveIdAfter++;break;case 5:s.pendingRow.slot="saveslot_5";break;default:s.ticket.generation[0]^=1;}
        Check(f.world.Arm(s)!=ww::Code::Accepted,"foreign lifecycle/provenance/request/slot/group/ticket cannot arm the source");}
    {
        Fixture f;f.Both();f.submission.openingProvenance.requestId++;Check(f.world.Arm(f.submission)==ww::Code::InvalidInput,"first nonzero substituted request cannot replace separately pinned sealed HOP provenance");
    }
    for(unsigned mode=0;mode<3;++mode){Fixture f;f.Both();auto p=f.trusted;if(mode==0)p.selectionFingerprint={};if(mode==1)p.gostartEntryRva++;if(mode==2)p.fieldSchemaRevision++;
        ww::NativeWorldSaveWitness invalid(GetCurrentThreadId(),f.capture,p);f.submission.openingProvenance=p;Check(invalid.Arm(f.submission)==ww::Code::InvalidInput,"malformed fingerprint, native pin or schema cannot validate even as pinned provenance");}
    {
        Fixture f;f.submission.worldJobId=f.submission.saveIdAfter=f.commit.worldJobId=0;f.Member(f.main,mainBytes,0);f.Member(f.settings,settingsBytes,0);f.Index();f.Bind();auto c=f.Completion();c.world.id=0;Check(f.world.Verify(c).fileSetGenerationsMatched,"actual WORLD job zero remains distinguishable from missing world evidence");
    }
    {
        Fixture f;f.Member(f.main,mainBytes);f.Member(f.settings,settingsBytes);f.Member(f.index,indexBytes,0);f.capture.BindIndexSubmission(f.ticket,f.writer.indexGroupReturn,0,0);Check(f.capture.VerifyLatest(f.ticket,f.IndexCompletion(0)).fileGenerationMatched,"source can prove actual INDEX job zero");f.commit.indexJobId=0;f.Bind();Check(f.world.Verify(f.Completion()).fileSetGenerationsMatched,"actual INDEX job zero binds without replacing its distinct world group");
    }
    {
        Fixture f;f.world.Arm(f.submission);f.commit.indexJobId=0;Check(f.world.BindCommittedIndex(f.commit)==ww::Code::ConflictingEvidence&&!f.world.Evidence().nativeRowWitnessBound,"unbound zero sentinel cannot masquerade as a submitted INDEX job");
    }
    for(unsigned mode=0;mode<5;++mode){Fixture f;f.Both();f.world.Arm(f.submission);switch(mode){case 0:f.commit.committedBeforeIndex.rawSequenceValue="2";break;case 1:f.commit.pendingBeforeCommit.index++;break;case 2:f.commit.worldJobId++;break;case 3:f.commit.indexJobId++;break;default:f.commit.commitCallerReturnRva++;}
        Check(f.world.BindCommittedIndex(f.commit)!=ww::Code::Accepted,"wrong row sequence/index/world/index group or commit caller rejects binding");}
    {
        Fixture f;f.Both();f.commit.committedBeforeIndex.rawSequenceValue="1.0000000000000000";f.Bind();Check(f.world.Verify(f.Completion()).fileSetGenerationsMatched,"independent INI raw STRING permits only an exact zero-fraction integer witness");
    }
    for(const auto* bad:{"+1","-1","1e0"," 1","1 ","1.","1.0000000000000001","01","0","18446744073709551616",""}){Fixture f;f.Both();f.world.Arm(f.submission);f.commit.committedBeforeIndex.rawSequenceValue=bad;Check(f.world.BindCommittedIndex(f.commit)==ww::Code::ConflictingEvidence,"independent INI sequence rejects signs, exponent, whitespace, nonzero fraction and overflow");}
    for(unsigned mode=0;mode<2;++mode){Fixture f;f.Both();f.world.Arm(f.submission);if(mode)f.commit.committedBeforeIndex.sectionKey="saveslot_5";else f.commit.committedBeforeIndex.sequenceKey="auto_1_seq";Check(f.world.BindCommittedIndex(f.commit)==ww::Code::ConflictingEvidence,"independent committed cache must use exact native slot section and row sequence key");}
    for(const auto* bad:{"saveslot_4/../auto_0.save","saveslot_5/auto_0.save","saveslot_4/auto_0.save:stream","C:/auto_0.save","saveslot_4/auto_0.save/extra"}){Fixture f;f.Both();f.submission.pendingRow.relativeMainPath=bad;Check(f.world.Arm(f.submission)==ww::Code::InvalidInput,"relative row path cannot escape exact trusted native slot");}
    for(unsigned mode=0;mode<7;++mode){Fixture f;f.Both();f.Bind();auto c=f.Completion();switch(mode){case 0:c.world.status=0.;break;case 1:c.world.errorCode=1.;break;case 2:c.world.status.reset();break;case 3:c.world.errorCode=std::numeric_limits<double>::quiet_NaN();break;case 4:c.wholeWorldHandlerReturned=false;break;case 5:c.wholeCommitReturned=false;break;default:c.wholeAlarm1Returned=false;}
        Check(f.world.Verify(c).code==ww::Code::MissingCompletion,"typed world status1/error0 and whole commit/handler/Alarm1 remain mandatory");}
    {
        Fixture f;f.Both();f.Bind();auto c=f.Completion();c.world.id=101;Check(f.world.Verify(c).code==ww::Code::IgnoredForeign&&!f.world.Evidence().fileSetGenerationsMatched,"foreign async completion cannot adopt valid bytes");Check(f.world.Verify(f.Completion()).fileSetGenerationsMatched,"foreign completion does not poison subsequent actual owned completion");
    }
    {
        Fixture f;f.Both();f.Bind();f.world.Verify(f.Completion());f.Capture(201,f.index,indexBytes);f.capture.BindIndexSubmission(f.ticket,f.writer.indexGroupReturn,201,201);Check(!f.world.Evidence().fileSetGenerationsMatched&&!f.world.Verify(f.Completion()).fileSetGenerationsMatched,"later index generation invalidates old adoption even if file bytes are identical");
    }
    {
        Fixture f;f.Both();f.Bind();Race race{&f};Clear clear;sw::detail::ReadbackSnapshotForCheck=RaceWrite;sw::detail::ReadbackCheckContext=&race;Check(!f.world.Verify(f.Completion()).fileSetGenerationsMatched&&race.ran,"a worker beginning during actual readback invalidates generation set without blocking original write");
    }
    {
        Fixture f;f.Both();f.Bind();ww::Result r;std::thread worker([&]{r=f.world.Verify(f.Completion());});worker.join();Check(r.code==ww::Code::WrongThread,"worker cannot make engine-owned row/generation adoption decisions");
    }
    {
        Fixture f;f.Both();f.world.Arm(f.submission);auto changed=f.submission;changed.openingProvenance.requestId++;Check(f.world.Arm(changed)==ww::Code::ConflictingEvidence,"changed logical request cannot recycle an armed world witness");
    }
    {
        Fixture f;f.Both();f.Bind();auto changed=f.commit;changed.committedBeforeIndex.rawSequenceValue="2";Check(f.world.BindCommittedIndex(changed)==ww::Code::ConflictingEvidence&&!f.world.Evidence().fileSetGenerationsMatched,"conflicting committed duplicate fails closed permanently");
    }
}
}
int wmain(int argc,wchar_t** argv){try{if(argc!=2)throw std::runtime_error("expected private ignored fixture root");cases=std::filesystem::absolute(argv[1]);if(std::filesystem::exists(cases))throw std::runtime_error("fixture root already exists");std::filesystem::create_directories(cases);Tests();std::cout<<checks<<" native world witness checks PASS\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
