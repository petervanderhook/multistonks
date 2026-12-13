#include "host-checkpoint-store.hpp"
#include "../gameplay/native-client-world.hpp"
#include "../client-character/native-client-rejoin.hpp"
#include <windows.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace h=stonks::hostcheckpoint;namespace cc=stonks::clientcheckpoint;namespace sw=stonks::savewitness;namespace cp=stonks::checkpoint;namespace w=stonks::clientworld;
unsigned checks=0;void Check(bool yes,const char* text){++checks;if(!yes)throw std::runtime_error(text);}
h::Source Source(stonks::hostopening::Edition edition){h::Source s;s.world[0]=1;s.session[0]=2;s.host[0]=3;s.openingReceipt[0]=4;s.openingFingerprint[0]=5;s.creationEpoch=s.configurationRevision=1;s.custodyRevision=4;s.marketRevision=2;s.controller=123;s.edition=edition;s.slot="saveslot_4";
 w::Snapshot f;f.world=s.world;f.session=s.session;f.sequence=1;f.economicRevision=4;f.clock={29221,29221.5,50,1980,1,1,3,12};f.market=1.2;f.trend=-0.25;f.cpiRate=.03;
 for(unsigned i=0;i<13;++i)f.companies.push_back({i,1,100000,1000000.+i,10.+i,0,"Company"+std::to_string(i),50000.+i,123456.25+i,42.25+i,{{false,1.,{}},{true,0,"attribute"}}});const auto encoded=w::Encode(f);Check(encoded.has_value(),"typed synthetic public frame");s.worldState=*encoded;return s;
}
cc::Facts Observe(const h::Source& s){cc::Observer o(s,1);const auto p=*cp::NativePins(s.edition);Check(o.BeforeSave(p.saveEntry,p.saveEntry+5),"explicit host ordinary save starts");Check(o.BindRow(s.edition==stonks::hostopening::Edition::Gog?0xccdc1a:0xcdecea,{s.slot,"auto",s.slot+"/auto_0.save",0,0}),"actual row boundary required");Check(o.GroupReturned(p.worldGroupEndReturn,0)&&o.Serialized()&&o.AfterSave(0),"serialized group returns");Check(o.BeforeAsync(p.asyncEntry,{0,1.,0.})&&o.BeforeCommit(p.worldCommitEntry,p.worldCommitReturn)&&o.BeforeIndex(p.indexEntry,p.indexFromCommitReturn,-1),"world completion owns commit");Check(o.GroupReturned(p.indexGroupEndReturn,1)&&o.AfterIndex(1)&&o.AfterCommit()&&o.AfterAsync(1,false,false),"nested index submission returns");Check(o.BeforeAsync(p.asyncEntry,{1,1.,0.})&&o.AfterAsync(-1,false,false)&&o.CanRelease(),"index completion and queue idle required");return o.Evidence();}
h::Observation Observation(const h::Source& s){h::Observation o;o.source=s;o.captureSerial=1;o.ticket.generation[0]=7;o.row={s.slot,"auto",s.slot+"/auto_0.save",0,0};o.commit.worldJobId=0;o.commit.indexJobId=1;o.commit.pendingBeforeCommit=o.row;o.files.ticket=o.ticket;o.files.worldJobId=0;o.files.indexJobId=1;o.files.code=sw::Code::FileGenerationMatched;o.files.nativeRowWitnessBound=o.files.fileSetGenerationsMatched=true;o.files.main={100,{1}};o.files.settings={20,{2}};o.files.index={30,{3}};o.boundaries=Observe(s);return o;}
#include "world-checkpoint-bundle-check.hpp"
int wmain(int argc,wchar_t** argv){try{
 if(argc==4&&std::wstring_view(argv[1])==L"--inspect-bundle"){
  const std::wstring_view hex(argv[3]);Check(hex.size()==32,"expected world key");stonks::hostopening::Key world{};
  const auto nibble=[](wchar_t c)->unsigned{if(c>=L'0'&&c<=L'9')return c-L'0';if(c>=L'a'&&c<=L'f')return c-L'a'+10;throw std::runtime_error("world key encoding");};
  for(unsigned i=0;i<16;++i)world[i]=static_cast<unsigned char>((nibble(hex[i*2])<<4)|nibble(hex[i*2+1]));
  const auto read=stonks::worldbundle::Read(std::filesystem::absolute(argv[2]).lexically_normal(),world);
  if(read.code!=stonks::worldbundle::ReadCode::Verified||!read.bundle)throw std::runtime_error(read.stage);
  std::cout<<"actual_world_bundle verified=1 files="<<read.bundle->files.size()<<" native_sequence="<<read.bundle->anchor.row.sequence<<" receipt_revision="<<*read.bundle->anchor.source.receiptRevision<<" native_reload_proven=0\n";return 0;
 }
 if(argc==4&&std::wstring_view(argv[1])==L"--inspect"){
  const auto root=std::filesystem::absolute(argv[2]).lexically_normal(),native=std::filesystem::absolute(argv[3]).lexically_normal();unsigned count=0;
  for(const auto& file:std::filesystem::directory_iterator(root)){if(file.path().extension()!=L".hca")continue;Check(++count<=64,"bounded private anchor inspection");const auto name=file.path().stem().string();Check(name.size()>33&&name[32]=='-',"anchor filename");stonks::hostopening::Key world{};
   const auto nibble=[](char c)->unsigned{if(c>='0'&&c<='9')return static_cast<unsigned>(c-'0');if(c>='a'&&c<='f')return static_cast<unsigned>(c-'a'+10);throw std::runtime_error("anchor key encoding");};for(unsigned i=0;i<16;++i)world[i]=static_cast<unsigned char>((nibble(name[2*i])<<4)|nibble(name[2*i+1]));
   const auto sequence=std::stoull(name.substr(33));const auto loaded=h::Lookup(root,world,sequence);Check(loaded.code==h::StoreCode::Stored&&loaded.anchor,"production anchor lookup");const auto& a=*loaded.anchor;Check(a.row.relativeMainPath.ends_with(".save"),"native row suffix");const auto base=a.row.relativeMainPath.substr(0,a.row.relativeMainPath.size()-5);const char* stage=nullptr;
   const auto matched=stonks::clientrejoin::detail::NativeFileGenerationMatches(native,base,a.main.byteCount,a.main.expectedSha256,&stage);Check(matched,stage?stage:"actual native file generation");const auto view=w::Decode(a.source.worldState);Check(view.has_value(),"typed company generations decoded");
   std::cout<<"actual_host_anchor sequence="<<sequence<<" companies="<<view->companies.size()<<" date="<<view->clock.year<<'-'<<view->clock.month<<'-'<<view->clock.day<<" native_main_hash_matched=1 native_resume_proven=0\n";
  }Check(count>0,"actual anchor required");return 0;
 }
 Check(argc==2,"fresh fixture root required");const auto root=std::filesystem::absolute(argv[1]).lexically_normal();Check(std::filesystem::create_directory(root),"ordinary private root");
 for(const auto edition:{stonks::hostopening::Edition::Steam,stonks::hostopening::Edition::Gog}){
  auto s=Source(edition);Check(h::Valid(s)&&h::Fingerprint(s).has_value(),"bounded host source validates");const auto owner=h::WitnessOwner(s,1);Check(owner&&owner->player==s.host&&owner->host==s.host&&owner->connectionGeneration==0,"host owner is not a fabricated guest connection");Check(!h::WitnessOwner(s,0),"zero capture serial rejected");
  auto changed=s;changed.session[0]^=1;Check(!h::Valid(changed),"world session mismatch rejected");changed=s;changed.custodyRevision++;Check(!h::Valid(changed),"custody revision mismatch rejected");changed=s;changed.slot="../saveslot_4";Check(!h::Valid(changed),"native slot path injection rejected");changed=s;changed.controller=-1;Check(!h::Valid(changed),"negative controller rejected");
  auto f=*w::Decode(s.worldState);f.companies[12].generation++;changed=s;changed.worldState=*w::Encode(f);Check(h::Fingerprint(changed)!=h::Fingerprint(s),"thirteenth company generation changes anchor fingerprint");Check(h::SameOwner(s,changed),"historical state independent of stable owner");changed=s;changed.openingReceipt[0]++;Check(!h::SameOwner(s,changed),"another opening cannot replace owner");
  sw::NativeSaveWitness native(GetCurrentThreadId());cc::NativeClientCheckpointWitness hostWitness(GetCurrentThreadId(),native,s,1);Check(hostWitness.Arm({})==sw::Code::InvalidInput,"host witness rejects client submission API");cc::NativeClientCheckpointWitness clientWitness(GetCurrentThreadId(),native,*owner);Check(clientWitness.ArmHost({})==sw::Code::InvalidInput,"client witness rejects host submission API");
  const auto caseRoot=root/(edition==stonks::hostopening::Edition::Steam?"steam":"gog");Check(std::filesystem::create_directory(caseRoot),"separate edition case");auto o=Observation(s);Check(h::Lookup(caseRoot,s.world,0).code==h::StoreCode::Missing,"missing anchor not synthesized");const auto stored=h::Persist(caseRoot,o);Check(stored.code==h::StoreCode::Stored&&stored.anchor,"historical seq0 anchor persisted");const auto loaded=h::Lookup(caseRoot,s.world,0);Check(loaded.code==h::StoreCode::Stored&&loaded.anchor&&loaded.anchor->source==s&&loaded.anchor->row==o.row&&loaded.anchor->fingerprint==stored.anchor->fingerprint,"exact bounded anchor roundtrip");Check(h::Persist(caseRoot,o).code==h::StoreCode::Duplicate,"exact retry idempotent");auto conflict=o;conflict.source.marketRevision++;Check(h::Persist(caseRoot,conflict).code==h::StoreCode::Conflict,"conflicting sequence never overwrites");
  for(unsigned which=0;which<8;++which){auto bad=o;switch(which){case 0:bad.boundaries.failed=true;break;case 1:bad.boundaries.indexQueueIdle=false;break;case 2:bad.files.fileSetGenerationsMatched=false;break;case 3:bad.ticket.generation[0]++;break;case 4:bad.row.sequence++;break;case 5:bad.nativeResumeProven=true;break;case 6:bad.source.openingReceipt={};break;case 7:bad.files.main.byteCount=0;break;}Check(h::Persist(caseRoot,bad).code==h::StoreCode::InvalidInput,"incomplete/misbound proof rejected");}
  const auto file=std::filesystem::directory_iterator(caseRoot)->path();std::ifstream in(file,std::ios::binary);const std::string bytes((std::istreambuf_iterator<char>(in)),{});in.close();
  for(const auto at:{std::size_t{0},bytes.size()/2,bytes.size()-1}){auto bad=bytes;bad[at]^=1;std::ofstream out(file,std::ios::binary|std::ios::trunc);out.write(bad.data(),static_cast<std::streamsize>(bad.size()));out.close();Check(h::Lookup(caseRoot,s.world,0).code==h::StoreCode::Corrupt,"modified private anchor rejected");}
  const auto modernRoot=root/(edition==stonks::hostopening::Edition::Steam?"steam-v2":"gog-v2");Check(std::filesystem::create_directory(modernRoot),"separate ledger-aware anchor root");
  auto modern=s;modern.receiptRevision=0;Check(h::Valid(modern)&&h::Fingerprint(modern)!=h::Fingerprint(s),"observed receipt revision zero distinct from missing legacy witness");
  auto modernObservation=Observation(modern);Check(h::Persist(modernRoot,modernObservation).code==h::StoreCode::Stored,"ledger-aware ordinary native save anchor stored");
  const auto modernRead=h::Lookup(modernRoot,modern.world,0);Check(modernRead.anchor&&modernRead.anchor->source==modern&&modernRead.anchor->source.receiptRevision==0,"receipt frontier roundtrips without fabricating absent zero");
  modern.receiptRevision=1;Check(h::SameOwner(s,modern)&&h::Fingerprint(modern)!=h::Fingerprint(modernObservation.source),"new receipt frontier changes fingerprint while preserving owner identity");
  Check(h::Persist(modernRoot,Observation(modern)).code==h::StoreCode::Conflict,"different ledger frontier cannot replace same native sequence");
  modern.receiptRevision=stonks::hostopening::MaxExactId+1;Check(!h::Valid(modern),"out of range receipt revision rejected");
 }
 bundlecheck::Run(root);
 std::cout<<checks<<" host save ownership/observer/immutable-anchor/WAL-bundle checks PASS; synthetic native files, no native host reload proof\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
