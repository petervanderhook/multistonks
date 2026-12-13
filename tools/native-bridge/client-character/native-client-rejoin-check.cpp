// Actual production pure preflight helpers + actual host custody SQLite.
// No native runner/load/clock/file decode is executed by these detached tests.
#include "native-client-rejoin.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <bcrypt.h>
namespace re=stonks::clientrejoin;namespace c=stonks::custody;namespace w=stonks::clientworld;
namespace {
unsigned checks=0;void Check(bool b,const char* name){if(!b)throw std::runtime_error(name);++checks;std::cout<<"PASS "<<name<<'\n';}
c::Key Key(unsigned char n){c::Key k{};k[0]=n;return k;}
stonks::clientcharacter::JoinWorld Join(){stonks::clientcharacter::JoinWorld j;auto& a=j.authority;a.session=Key(1);a.remoteWorld=Key(2);a.player=Key(3);a.remoteHost=Key(4);a.configurationRevision=1;a.creationEpoch=2;a.incarnation=1;a.connectionGeneration=3;a.playerLimit=4;return j;}
stonks::creation::Record Ticket(){stonks::creation::Record r;r.worldId=Key(90);r.phase=stonks::creation::Phase::CharacterSelecting;r.nativeAssigned=true;r.context.session=Key(88);r.context.host=Key(3);r.context.requestId=1;r.context.slotKey="saveslot_0";return r;}
void ReconstructionChecks(){using R=re::detail::Reconstruction;R a;
 Check(!a.Ready(),"cold reconstruction never confers readiness");Check(a.BeginStep()&&a.BeginChild(false)&&a.EndChild(true)&&a.EndStep(true,false),"normal loading Step and nonmain child remain source-owned");
 Check(!a.Ready()&&a.BeginAlarm()&&a.EndAlarm(true),"whole actual Alarm normal return is separate evidence");
 Check(a.BeginStep()&&a.BeginChild(true)&&a.EndChild(true)&&a.EndStep(true,true)&&a.Ready(),"zero-to-negative replay may finish natural main once then complete wholeStep");
 Check(a.mainChildren==1&&a.children==2&&a.steps==2,"startup counts preserve nonmain versus main originals");
 R clean;Check(clean.BeginAlarm()&&clean.EndAlarm(true)&&clean.BeginStep()&&clean.EndStep(true,true)&&clean.Ready(),"already-settled checkpoint needs no fabricated main replay");
 R noAlarm;Check(noAlarm.BeginStep()&&noAlarm.EndStep(true,true)&&!noAlarm.Ready(),"native globals alone cannot replace whole Alarm evidence");
 R extra;Check(extra.BeginStep()&&extra.BeginChild(true)&&extra.EndChild(true)&&!extra.BeginChild(false)&&!extra.Ready(),"second child in same originalStep faults closed");
 R secondMain;Check(secondMain.BeginStep()&&secondMain.BeginChild(true)&&secondMain.EndChild(true)&&secondMain.EndStep(true,false)&&secondMain.BeginStep()&&!secondMain.BeginChild(true)&&secondMain.failed,"second MAIN across startup steps is never permitted");
 R out;Check(!out.BeginChild(false)&&out.failed&&!out.BeginStep(),"outside parent child fails and cannot restart lease");
 R reentrant;Check(reentrant.BeginStep()&&!reentrant.BeginStep()&&reentrant.failed,"reentrant Step cannot gain second original");
 R childAbort;Check(childAbort.BeginStep()&&childAbort.BeginChild(true)&&!childAbort.EndChild(false)&&!childAbort.EndStep(true,true)&&!childAbort.Ready(),"native child abort terminally fences adoption");
 R stepAbort;Check(stepAbort.BeginAlarm()&&stepAbort.EndAlarm(true)&&stepAbort.BeginStep()&&!stepAbort.EndStep(false,true)&&!stepAbort.Ready(),"outer Step abort never credits child success");
 R alarmAbort;Check(alarmAbort.BeginAlarm()&&!alarmAbort.EndAlarm(false)&&!alarmAbort.BeginStep()&&!alarmAbort.Ready(),"Alarm abort remains held");
 R missingChildEnd;Check(missingChildEnd.BeginStep()&&missingChildEnd.BeginChild(true)&&!missingChildEnd.EndStep(true,true),"parent cannot return while child lease remains outstanding");
 R alarmNested;Check(alarmNested.BeginStep()&&!alarmNested.BeginAlarm(),"nested Alarm cannot change active Step ownership");
 R bounded;bool all=true;for(unsigned i=0;i<R::MaxSteps;++i)all=all&&bounded.BeginStep()&&bounded.EndStep(true,false);Check(all&&bounded.steps==R::MaxSteps&&!bounded.BeginStep()&&bounded.failed,"startup originalStep budget is finite and exact");
 R children;all=true;for(unsigned i=0;i<R::MaxChildren;++i)all=all&&children.BeginStep()&&children.BeginChild(false)&&children.EndChild(true)&&children.EndStep(true,false);Check(all&&children.children==R::MaxChildren&&children.BeginStep()&&!children.BeginChild(false)&&children.failed,"native nonmain replay count bounded without allowing unlimited originals");
 Check(!children.Ready()&&!bounded.Ready(),"exhausted startup never grants Ready");
}
void RetiredTitleChecks(){auto current=Join().authority;current.incarnation=2;
 stonks::mpprofile::LocalSlotTag tag{{current.remoteWorld,current.player},0,1};
 Check(re::detail::OlderTitleCharacter(tag,current,0),"same-player older title hint permits ordinary grant-checked replacement routing");
 Check(!re::detail::OlderTitleCharacter(tag,current,2),"existing current-incarnation slot cannot be hidden by retired title row");
 auto bad=tag;bad.context.world=Key(99);Check(!re::detail::OlderTitleCharacter(bad,current,0),"different world cannot route replacement");
 bad=tag;bad.context.player=Key(99);Check(!re::detail::OlderTitleCharacter(bad,current,0),"different player cannot route replacement");
 for(const auto incarnation:{0ull,2ull,3ull}){bad=tag;bad.incarnation=incarnation;Check(!re::detail::OlderTitleCharacter(bad,current,0),"zero/current/future title incarnation remains fenced");}
 bad=tag;bad.slot=16;Check(!re::detail::OlderTitleCharacter(bad,current,0),"invalid title slot cannot route replacement");
 current.incarnation=1;Check(!re::detail::OlderTitleCharacter(tag,current,0),"local hint without authenticated incarnation advance cannot create");
}
re::WorldView World(){re::WorldView v;const auto j=Join();v.source={j.authority.remoteWorld,j.authority.session,j.authority.connectionGeneration};auto& s=v.snapshot;s.world=j.authority.remoteWorld;s.session=j.authority.session;s.sequence=3;s.economicRevision=4;s.clock={29221,29221.5,50,1980,1,1,3,12};s.market=1.2;s.trend=-0.25;s.cpiRate=0.03;for(unsigned i=0;i<12;++i)s.companies.push_back({i,1,100000,1000000.0+i,10.0+i,0,"Company "+std::to_string(i),50000,0,0,{{false,1.0,{}}}});return v;}
void Data(){auto ticket=Ticket();auto j=Join();Check(re::detail::EligibleTicket(ticket,0,j),"original local creation identity remains distinct from current join/session/world");Check(ticket.context.session!=j.authority.session&&ticket.worldId!=j.authority.remoteWorld,"fixture separates original identity from current authority");
 for(unsigned slot=0;slot<16;++slot)Check(re::detail::SingleMatchingSlot(static_cast<std::uint16_t>(1u<<slot),slot),"all sixteen single exact profile slot masks accepted");Check(!re::detail::SingleMatchingSlot(0,0)&&!re::detail::SingleMatchingSlot(3,0)&&!re::detail::SingleMatchingSlot(3,1)&&!re::detail::SingleMatchingSlot(1,1)&&!re::detail::SingleMatchingSlot(1,16),"missing ambiguous wrong or overflow slot masks rejected");
 for(unsigned n=0;n<14;++n){auto r=ticket;switch(n){case 0:r.nativeAssigned=false;break;case 1:r.phase=stonks::creation::Phase::Prepared;break;case 2:r.phase=stonks::creation::Phase::Failed;break;case 3:r.context.mappingRevision=1;break;case 4:r.context.host=Key(8);break;case 5:r.context.slotKey="saveslot_1";break;case 6:r.context.companyCount++;break;case 7:r.context.cashPreset++;break;case 8:r.context.requestedDifficulty++;break;case 9:r.context.dividendsOption++;break;case 10:r.context.luckOption++;break;case 11:r.context.playerLimit++;break;case 12:r.context.requestId=0;break;case 13:r.worldId={};break;}Check(!re::detail::EligibleTicket(r,0,j),"mismatched/unassigned/failed local ticket cannot authorize rejoin");}
 Check(!re::detail::EligibleTicket(ticket,16,j),"out-of-range slot rejected");
 const stonks::clientcustody::Registration registered{1,0,4,1};const auto view=World();Check(re::detail::NoTradeHostProof(j,registered,view),"actual authenticated no-trade host proof and registry accepted");
 for(unsigned n=0;n<12;++n){auto a=j;auto p=registered;auto v=view;switch(n){case 0:p.playerRevision=1;break;case 1:p.incarnation=2;break;case 2:v.source.connectionGeneration++;break;case 3:v.source.session=Key(8);break;case 4:v.source.world=Key(8);break;case 5:v.snapshot.world=Key(8);break;case 6:v.snapshot.session=Key(8);break;case 7:v.snapshot.companies[0].generation=0;break;case 8:v.snapshot.companies[0].slot=1;break;case 9:v.snapshot.clock.day=32;break;case 10:a.authority.creationEpoch=0;break;case 11:a.authority.remoteHost=a.authority.player;break;}Check(!re::detail::NoTradeHostProof(a,p,v),"traded/stale/crossed/untyped host proof rejected");}
 for(const auto* good:{"saveslot_0/auto_0","saveslot_15/manual_12","saveslot_0/quick_0"})Check(re::detail::SafeNativePath(good),"actual relative native path grammar accepted");
 for(const auto* bad:{"","/saveslot_0/auto_0","../auto_0","saveslot_0/../auto_0","saveslot_0//auto_0","saveslot_0/./auto_0","C:/save","saveslot_0\\auto_0","saveslot_0/auto_0/","saveslot_0/a\n0"})Check(!re::detail::SafeNativePath(bad),"absolute/traversal/control/alternate native path rejected");
 Check(!re::detail::SafeNativePath(std::string(241,'a')),"native path byte budget enforced");
}
void Journals(const std::filesystem::path& root){const auto empty=root/"empty";std::filesystem::create_directory(empty);Check(re::detail::NoTradeJournals(empty),"fresh empty trade journal preflight");Check(!re::detail::NoTradeJournals(root/"absent"),"missing journal root is not assumed reconciled");Check(!re::detail::NoTradeJournals("relative"),"relative journal path rejected");
 for(const auto* name:{"quote-prepared.nwe","quote-reserved.nwe","quote-applied.nwe","quote-refunded.NWE"}){const auto dir=root/name;std::filesystem::create_directory(dir);std::ofstream f(dir/name);f<<"preserved fixture";f.close();Check(!re::detail::NoTradeJournals(dir),"pending OR terminal NWE always blocks no-trade adoption");Check(std::filesystem::exists(dir/name),"rejoin preflight never deletes journal evidence");}
 const auto nested=root/"nested";std::filesystem::create_directories(nested/"child");Check(!re::detail::NoTradeJournals(nested),"unexpected nested journal layout rejected");
}
void Files(const std::filesystem::path& root){const auto game=root/"native-game";std::filesystem::create_directories(game/"saveslot_0");const auto file=game/"saveslot_0"/"auto_0.save";{std::ofstream out(file);out<<"fixture DATA, not native save codec";}
 const char* fileStage=nullptr;const bool fileOkay=re::detail::NativeFilePreflight(game,"saveslot_0/auto_0",&fileStage);if(!fileOkay)std::cout<<"file_fixture_stage="<<(fileStage?fileStage:"none")<<" error="<<GetLastError()<<'\n';Check(fileOkay,"exact native root descendant existing regular file preflight");
 const std::string bytes="fixture DATA, not native save codec";stonks::hostopening::Digest digest{};
 Check(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),digest.data(),32)>=0,"hash expected fixture generation independently");
 Check(re::detail::NativeFileGenerationMatches(game,"saveslot_0/auto_0",bytes.size(),digest),"exact selected save bytes and digest match");
 const auto observed=re::detail::ReadNativeFileGeneration(game,"saveslot_0/auto_0");Check(observed&&observed->byteCount==bytes.size()&&observed->sha256==digest,"owner native source reads exact ordinary file identity independently");
 auto wrong=digest;wrong[0]^=1;Check(!re::detail::NativeFileGenerationMatches(game,"saveslot_0/auto_0",bytes.size(),wrong),"foreign generation hash rejected");
 Check(!re::detail::NativeFileGenerationMatches(game,"saveslot_0/auto_0",bytes.size()+1,digest),"changed generation length rejected");
 Check(!re::detail::NativeFileGenerationMatches(game,"saveslot_0/auto_0",0,digest)&&!re::detail::NativeFileGenerationMatches(game,"saveslot_0/auto_0",bytes.size(),{}),"missing expected generation not accepted");
 HANDLE writer=CreateFileW(file.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);Check(writer!=INVALID_HANDLE_VALUE,"concurrent native-save writer fixture opened");
 const bool concurrent=re::detail::NativeFileGenerationMatches(game,"saveslot_0/auto_0",bytes.size(),digest);CloseHandle(writer);Check(!concurrent,"concurrent write handle prevents hash observation");
 {std::ofstream changed(file,std::ios::binary);auto replacement=bytes;replacement[0]='X';changed<<replacement;}
 Check(!re::detail::NativeFileGenerationMatches(game,"saveslot_0/auto_0",bytes.size(),digest),"same-length changed save generation rejected");
 {std::ofstream restored(file,std::ios::binary);restored<<bytes;}
 Check(re::detail::NativeFileGenerationMatches(game,"saveslot_0/auto_0",bytes.size(),digest),"exact restored test generation matches again");
 Check(!re::detail::NativeFilePreflight(game,"saveslot_0/missing"),"absent native save file rejected");
 Check(!re::detail::NativeFilePreflight(game,"../auto_0"),"catalog traversal cannot escape native root");
 Check(!re::detail::NativeFilePreflight(game/"..","native-game/saveslot_0/auto_0"),"noncanonical native root rejected");
 Check(!re::detail::NativeFilePreflight("relative","saveslot_0/auto_0"),"relative native root rejected");
 {std::ofstream out(game/"saveslot_0"/"empty.save");}Check(!re::detail::NativeFilePreflight(game,"saveslot_0/empty"),"empty native file rejected before decode");
 std::filesystem::create_directory(game/"saveslot_0"/"directory.save");Check(!re::detail::NativeFilePreflight(game,"saveslot_0/directory"),"directory cannot masquerade as native save");
 const auto alias=game/"saveslot_0"/"hardlink.save";Check(CreateHardLinkW(alias.c_str(),file.c_str(),nullptr)!=0,"fresh private hardlink fixture created");Check(!re::detail::NativeFilePreflight(game,"saveslot_0/auto_0")&&!re::detail::NativeFilePreflight(game,"saveslot_0/hardlink"),"multiply linked native file rejected without deleting it");
}
c::Intent Intent(const c::Quote& q){return {q.id,q.issuer,q.incarnation,q.generation,q.quantity,q.playerRevision,q.worldRevision,q.marketRevision,q.issuerRevision,q.side};}
c::Quote Quote(c::Store& s,unsigned char id,c::Side side){const auto world=*s.ReadWorld();const auto p=*s.ReadPlayer(Key(2),Key(3));const auto i=*s.ReadIssuer(Key(2),Key(5));c::Quote q;q.context={Key(2),Key(1),Key(3)};q.id=Key(id);q.issuer=Key(5);q.nativeInputFingerprint[0]=1;q.incarnation=p.incarnation;q.generation=i.generation;q.playerRevision=p.revision;q.worldRevision=world.revision;q.marketRevision=world.marketRevision;q.issuerRevision=i.revision;q.quantity=1;q.gross=100;q.issuedAtMs=100;q.expiresAtMs=200;q.side=side;return q;}
void Host(const std::filesystem::path& root){c::Store s(root/"custody.sqlite3");Check(s.Configure(Key(2),Key(4))==c::Code::Committed,"host custody fixture configured");Check(s.RegisterPlayer(Key(2),Key(3),1)==c::Code::Committed,"new native incarnation registered");auto player=s.ReadPlayer(Key(2),Key(3));Check(player&&player->revision==0&&player->positions.empty(),"actual Store registration rev0 guarantees zero custody");Check(s.RegisterPlayer(Key(2),Key(3),1)==c::Code::Duplicate&&s.ReadPlayer(Key(2),Key(3))->revision==0,"same-incarnation register preserves empty state");const c::Issuer issuer{Key(5),1,100,0,true};Check(s.PublishMarket(Key(2),s.ReadWorld()->revision,1,{&issuer,1})==c::Code::Committed,"host registry initialized");
 auto expired=Quote(s,20,c::Side::Buy);Check(s.PublishQuote(expired,100)==c::Code::Committed,"publish rejected fixture quote");auto rejection=s.Execute(expired.context,Intent(expired),201);Check(rejection.receipt&&!rejection.receipt->custodyCommitted&&s.ReadPlayer(Key(2),Key(3))->revision==0&&s.ReadPlayer(Key(2),Key(3))->positions.empty(),"rejected quote does not create holdings or advance player revision");
 auto buy=Quote(s,21,c::Side::Buy);Check(s.PublishQuote(buy,100)==c::Code::Committed,"publish native buy");auto accepted=s.Execute(buy.context,Intent(buy),101);Check(accepted.receipt&&accepted.receipt->custodyCommitted&&s.ReadPlayer(Key(2),Key(3))->revision==1,"successful buy advances actual player revision");Check(s.RegisterPlayer(Key(2),Key(3),1)==c::Code::Duplicate&&s.ReadPlayer(Key(2),Key(3))->revision==1&&!s.ReadPlayer(Key(2),Key(3))->positions.empty(),"return registration cannot reset traded incarnation");Check(s.RegisterPlayer(Key(2),Key(3),2)==c::Code::Conflict,"new incarnation cannot erase positive custody");
 auto sell=Quote(s,22,c::Side::Sell);Check(s.PublishQuote(sell,100)==c::Code::Committed,"publish native sale");accepted=s.Execute(sell.context,Intent(sell),101);player=s.ReadPlayer(Key(2),Key(3));Check(accepted.receipt&&accepted.receipt->custodyCommitted&&player&&player->revision==2&&player->positions.empty(),"net-zero roundtrip still has nonzero revision and cannot use no-trade resume");Check(s.RegisterPlayer(Key(2),Key(3),1)==c::Code::Duplicate&&s.ReadPlayer(Key(2),Key(3))->revision==2,"net-zero registered survivor cannot reset revision");
}
}
int main(int argc,char**argv){try{
 RetiredTitleChecks();
 if(argc==2&&std::string_view(argv[1])=="--reconstruction"){ReconstructionChecks();std::cout<<checks<<" actual reconstruction DATA lifecycle checks passed; no files or native execution\n";return 0;}
 if(argc==6&&std::string_view(argv[1])=="--actual-save"){
  const std::string_view text(argv[5]);if(text.size()!=64)throw std::runtime_error("expected digest size");stonks::hostopening::Digest digest{};
  const auto hex=[](char c)->unsigned{if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;throw std::runtime_error("expected lowercase digest");};
  for(std::size_t i=0;i<digest.size();++i)digest[i]=static_cast<unsigned char>(hex(text[i*2])*16+hex(text[i*2+1]));
  const char* stage=nullptr;const auto matched=re::detail::NativeFileGenerationMatches(std::filesystem::path(argv[2]),argv[3],std::stoull(argv[4]),digest,&stage);
  if(!matched)throw std::runtime_error(stage?stage:"actual generation unmatched");std::cout<<"PASS actual selected native save generation; read only, no native load\n";return 0;
 }
 if(argc!=2)throw std::runtime_error("fresh fixture directory required");const auto root=std::filesystem::absolute(argv[1]);if(std::filesystem::exists(root))throw std::runtime_error("existing fixture directory");std::filesystem::create_directories(root);Data();Journals(root);Files(root);Host(root);std::cout<<checks<<" rejoin preflight/custody checks passed; no native load execution\n";return 0;
 }catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
