// Integrated DATA + real private SQLite/Windows-journal checks. Native game
// ownership/PE pin are explicit stubs in the extracted actual wallet methods.
#include "native-client-trade-wallet.cpp"
#include "../actor-initialization/client-checkpoint-store.cpp"
#include "../build/client-checkpoint-store/observation-fixture.hpp"
#include "../build/wallet-epoch/actual-wallet-epoch-fixture.hpp"
#include <fstream>
#include <iostream>
namespace stonks::clientrejoin {
// Test double for the sole trusted native load owner. No public proof issuer
// or fixture-only constructor is added to production.
class NativeClientRejoin {public:static clientwallet::ResumeProof ProvenForFixture(clientwallet::ResumeInputs i){return clientwallet::ResumeProof(std::move(i));}};
}
namespace {
using namespace stonks;namespace w=clientwallet;namespace e=w::epochfixture;namespace s=clientcheckpointstore;
unsigned checks=0;
void Check(bool b,const char* label){++checks;if(!b)throw std::runtime_error(label);}
std::string Name(const custody::Quote& q,const char* phase){std::string name;constexpr char h[]="0123456789abcdef";for(auto b:q.id){name+=h[b>>4];name+=h[b&15];}return name+"-"+phase+".nwe";}
e::Cell Cell(double n){return e::Cell(n);}
struct ActualTradeFiles {std::vector<std::pair<std::string,std::string>> files;std::vector<clientjournal::Record> records;std::vector<w::JournalEvidence> evidence;};
ActualTradeFiles TradeFiles(const clientcharacter::LocalCharacter& character,const w::CompletedTrade& trade,const std::optional<w::EpochData>& epoch={},double saleCash=900){
 e::WriterFixture writer;writer.character=character;writer.fee=trade.localFee;const auto& q=trade.quote;const bool buy=q.side==custody::Side::Buy;
 std::vector<e::Plan> reserve;if(buy)reserve.push_back({"money",Cell(1000),Cell(900),{}});
 std::vector<e::Plan> plan;if(buy)plan.push_back({"rashod",Cell(0),Cell(100),{}});else{plan.push_back({"money",Cell(saleCash),Cell(saleCash+99),{}});plan.push_back({"dohod",Cell(0),Cell(99),{}});plan.push_back({"sobivartist",Cell(0),Cell(100),{}});}
 plan.push_back({"company_ac",e::Array(buy?0:1),e::Array(buy?1:0),{}});plan.push_back({"company_ac_average",e::Array(buy?0:100),e::Array(buy?100:0),{}});plan.push_back({"company_ac_bought_number",e::Array(buy?0:1),e::Array(1),{}});plan.push_back({"company_rashod",e::Array(buy?0:100),e::Array(100),{}});plan.push_back({"company_dohod",e::Array(0),e::Array(buy?0:99),{}});
 ActualTradeFiles out;unsigned phase=0;for(const auto* name:{"prepared","reserved","accepting","applied"}){const auto filename=Name(q,name);auto bytes=writer.Encode(q,phase<2?reserve:plan,phase<2?nullptr:&trade.receipt);auto decoded=clientjournal::Decode(filename,bytes);Check(decoded.has_value(),"actual NCWE1 writer body valid");if(epoch){auto wrapped=w::WrapEpochJournal(bytes,*epoch);Check(wrapped.has_value(),"NCWE2 wraps actual writer");bytes=*wrapped;const auto observed=w::DecodeEpochJournal(filename,bytes);Check(observed&&observed->record==*decoded&&observed->epoch==epoch->id&&observed->epochFingerprint==epoch->fingerprint,"NCWE2 exact legacy body and epoch retained");Check(!clientjournal::Decode(filename,bytes),"legacy decoder does not silently accept NCWE2");}
  out.records.push_back(*decoded);out.evidence.push_back({decoded->phase,static_cast<std::uint64_t>(bytes.size()),clientwallet::checkpointfixture::Digest(bytes)});out.files.emplace_back(filename,bytes);++phase;}
 Check(clientjournal::ValidateChain(out.records).code==clientjournal::Code::TerminalObserved,"exact writer phase chain terminal only");return out;
}
void Put(const std::filesystem::path& root,const ActualTradeFiles& files){for(const auto& [name,bytes]:files.files){std::ofstream out(root/name,std::ios::binary);out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));if(!out)throw std::runtime_error("fixture file write");}}
std::vector<w::CoveredJournal> Inventory(const std::vector<ActualTradeFiles>& trades){std::vector<w::CoveredJournal> result;for(const auto& t:trades)for(const auto& [name,bytes]:t.files)result.push_back({name,static_cast<std::uint64_t>(bytes.size()),clientwallet::checkpointfixture::Digest(bytes)});std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.basename<b.basename;});return result;}
void Sequence(clientcheckpoint::Observation& o,std::uint64_t n){o.pendingRow.sequence=n;o.commit.pendingBeforeCommit=o.pendingRow;o.commit.committedBeforeIndex.rawSequenceValue=std::to_string(n);}
void Rebind(clientcheckpoint::Observation& o){if(o.frontier.epoch){custody::Digest fp=o.frontier.epoch->fingerprint;for(std::size_t i=0;i<o.frontier.trades.size();++i){const auto legacy=clientwallet::checkpointfixture::FrontierDigest({},o.frontier.character,o.frontier.trades[i],i+1);fp=*w::EpochStep(*o.frontier.epoch,fp,legacy,i+1);}o.frontier.fingerprint=fp;o.frontier.ordinal=o.frontier.epoch->anchor.ordinal+o.frontier.trades.size();}else checkpointfixture::RehashFrontier(o.frontier);o.context=*clientcheckpoint::Bind(o.frontier,o.context.edition);}
}
void CorporateEpochChecks(const std::filesystem::path& root){
 for(unsigned mode=0;mode<9;++mode){const bool merger=mode>=4;const auto caseRoot=root/("corporate-"+std::to_string(mode));const auto native=caseRoot/"native",journals=caseRoot/"journals";std::filesystem::create_directories(native);std::filesystem::create_directories(journals);
  auto saved=checkpointfixture::MakeObservation(1);std::vector<ActualTradeFiles> files;files.push_back(TradeFiles(saved.frontier.character,saved.frontier.trades[0]));saved.frontier.trades[0].journals=files[0].evidence;Put(journals,files[0]);
  saved.privateReadback.fields[8].values[0].bits=std::bit_cast<std::uint64_t>(0.0);
  if(merger)saved.privateReadback.fields[8].values[1].bits=std::bit_cast<std::uint64_t>(mode==5?1.0:mode==8?3.0:2.0);
  saved.privateReadback.fingerprint=*clientcheckpoint::Fingerprint(saved.privateReadback.fields);Rebind(saved);
  s::Store store(caseRoot/"metadata",native);const auto parent=store.Prepare(saved);Check(parent.code==s::Code::Stored,"post-bankruptcy native snapshot persists with original buy receipt");
  w::ResumeInputs input;input.parentReceipt=parent.record->receiptId;input.parentFingerprint=parent.record->fingerprint;input.sourcePrivateFingerprint=input.loadedPrivateFingerprint=saved.privateReadback.fingerprint;
  input.current=saved.frontier.character;input.current.controller=654;input.current.affinity.connectionGeneration=2;input.journalRoot=journals;input.actualVerifiedJournalInventory=Inventory(files);input.authenticatedPlayerRevision=2;
  clientcustody::CompanyClosure x;x.context=saved.frontier.trades[0].quote.context;x.incarnation=x.generation=x.quantity=1;x.event.fill(91);x.fingerprint.fill(92);x.issuer=saved.frontier.trades[0].quote.issuer;x.worldRevision=x.marketRevision=2;
  x.fact={0,1,100000,1,29221,1000000,1000000,-0.2,1.2,"Fixture"};input.authenticatedClosures={x};
  if(merger){auto a=x.fact;a.slot=1;a.name="Acquirer";a.capitalization=a.stockValue=500000;
   input.authenticatedClosures[0].merger=clientcustody::CompanyClosure::Merger{a,300000,0,2};
   const auto bytes=gameplay::FreshIssuerInput(x.context.world,1,1);Check(bytes.has_value(),"merger uses production issuer identity preimage");const auto digest=w::checkpointfixture::Digest(*bytes);custody::Key acquiring{};std::copy_n(digest.begin(),acquiring.size(),acquiring.begin());
   input.authenticatedHeldIssuers={{acquiring,1,mode==8?3u:2u,1}};
   if(mode==6)input.authenticatedClosures[0].merger->acquirer.slot=0;
   if(mode==7)input.authenticatedClosures[0].merger->afterQuantity=300001;
  }
  if(mode==1)input.authenticatedClosures[0].context.player[0]^=1;if(mode==2)input.authenticatedClosures[0].quantity=2;if(mode==3)input.authenticatedClosures.clear();
  const auto epoch=store.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(input));
  if(mode!=0&&mode!=4){Check(epoch.code!=s::Code::Stored&&epoch.code!=s::Code::Duplicate,"foreign wrong-quantity absent closure or mismatched merger grant cannot advance resume revision");continue;}
  Check(epoch.code==s::Code::Stored&&epoch.epoch&&epoch.epoch->Data().anchor.playerRevision==2&&epoch.epoch->Data().anchor.held==input.authenticatedHeldIssuers,"authenticated closure or merger holding advances new epoch exactly once");
  auto resumed=saved;resumed.frontier.character=input.current;resumed.frontier.epoch=epoch.epoch->Data();resumed.frontier.trades.clear();Rebind(resumed);Sequence(resumed,2);
  const auto next=store.Prepare(resumed);Check(next.code==s::Code::Stored,"closed-position resumed epoch can produce another checkpoint");
  const auto history=store.ResolveHistory(next.record->receiptId);Check(history.code==s::Code::Stored&&history.history&&history.history->endPlayerRevision==2,"second rejoin reads the closed-position epoch history");
  input.parentReceipt=next.record->receiptId;input.parentFingerprint=next.record->fingerprint;input.current.controller=777;input.current.affinity.connectionGeneration=3;
  const auto again=store.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(input));Check(again.code==s::Code::Stored&&again.epoch&&again.epoch->Data().anchor.playerRevision==2,"recovered historical closure is not counted again on second resume");
 }
}
int wmain(int argc,wchar_t** argv){try{
 if(argc!=2)throw std::runtime_error("fresh fixture root required");const auto root=std::filesystem::absolute(argv[1]);const auto native=root/L"native",journals=root/L"journals",metadata=root/L"metadata";std::filesystem::create_directories(native);std::filesystem::create_directories(journals);
 auto legacy=checkpointfixture::MakeObservation(2);std::vector<ActualTradeFiles> files;for(auto& t:legacy.frontier.trades){files.push_back(TradeFiles(legacy.frontier.character,t));t.journals=files.back().evidence;Put(journals,files.back());}Rebind(legacy);Check(s::ValidateObservation(legacy),"actual-writer legacy observation valid");Check(s::Encode(legacy).starts_with("CCKS1"),"legacy codec remains CCKS1");const auto oldBytes=s::Encode(legacy);
 s::Store store(metadata,native);const auto parent=store.Prepare(legacy);Check(parent.code==s::Code::Stored,"legacy parent actually persisted");
 const auto oldEpochBytes=e::LegacyEpochBytes();const auto oldEpoch=w::DecodeEpoch(oldEpochBytes);Check(oldEpoch&&oldEpoch->format==2&&oldEpoch->anchor.sourcePrivateFingerprint==oldEpoch->anchor.loadedPrivateFingerprint,"actual prior NCWA2 fixture decoded with old equality contract");Check(w::EncodeEpoch(*oldEpoch)==oldEpochBytes&&w::FingerprintEpoch(*oldEpoch)==clientwallet::checkpointfixture::Digest(oldEpochBytes),"NCWA2 old bytes and hash remain exact");auto invalidOld=*oldEpoch;invalidOld.anchor.loadedPrivateFingerprint[0]^=1;Check(!w::EncodeEpoch(invalidOld),"format2 cannot silently encode distinct raw/loaded fingerprints");
 {
  auto p=legacy.privateReadback;
  const auto set=[&](unsigned field,double value){p.fields.at(field).values.at(0).bits=std::bit_cast<std::uint64_t>(value);};
  set(17,1);set(18,10727.5);
  Check(clientcheckpoint::ValidShortPositions(p),"open short principal is money, independent of held shares");
  for(double q:{-1.,0.,.5,1.e20}){set(17,q);Check(!clientcheckpoint::ValidShortPositions(p),"invalid share count or orphan principal");}
  set(17,1);set(18,-1);Check(!clientcheckpoint::ValidShortPositions(p),"negative principal denied");
  set(18,0);p.fields.at(18).values.pop_back();Check(!clientcheckpoint::ValidShortPositions(p),"truncated short rows denied");
 }
 auto loaded=legacy.privateReadback;loaded.fields[0].values[0].kind=0;loaded.fingerprint=*clientcheckpoint::Fingerprint(loaded.fields);Check(loaded.fingerprint!=legacy.privateReadback.fingerprint,"native numeric kind conversion yields distinct raw/canonical fingerprint");
 auto current=legacy.frontier.character;current.controller=456;current.affinity.connectionGeneration=2;w::ResumeInputs input;input.parentReceipt=parent.record->receiptId;input.parentFingerprint=parent.record->fingerprint;input.sourcePrivateFingerprint=legacy.privateReadback.fingerprint;input.loadedPrivateFingerprint=loaded.fingerprint;input.current=current;input.journalRoot=journals;input.actualVerifiedJournalInventory=Inventory(files);input.authenticatedPlayerRevision=2;
 auto proof=clientrejoin::NativeClientRejoin::ProvenForFixture(input);auto epochResult=store.BeginResumeEpoch(proof);Check(epochResult.code==s::Code::Stored&&epochResult.epoch.has_value(),"sealed owner proof creates durable epoch");const auto epoch=*epochResult.epoch;Check(epoch.Data().anchor.ordinal==2&&epoch.Data().anchor.playerRevision==2&&epoch.Data().character.controller==456&&epoch.Data().character.affinity.connectionGeneration==2,"old ordinal/revision vs new controller/connection separate");Check(epoch.Data().financialSubsetOnly&&epoch.Data().nativeCharacterOnly&&!epoch.Data().wholeActorReady&&!epoch.Data().serverWalletValidated,"epoch authority flags remain limited");
 Check(epoch.Data().format==3&&epoch.Data().anchor.sourcePrivateFingerprint==legacy.privateReadback.fingerprint&&epoch.Data().anchor.loadedPrivateFingerprint==loaded.fingerprint,"NCWA3 independently binds raw source and actual loaded fingerprints");auto wrongSource=input;wrongSource.sourcePrivateFingerprint=loaded.fingerprint;Check(store.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(wrongSource)).code==s::Code::Conflict,"loaded fingerprint cannot substitute for raw parent fingerprint");wrongSource=input;wrongSource.sourcePrivateFingerprint={};Check(store.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(wrongSource)).code==s::Code::InvalidInput,"required raw source fingerprint has no fallback");wrongSource=input;wrongSource.loadedPrivateFingerprint={};Check(store.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(wrongSource)).code==s::Code::InvalidInput,"required actual loaded fingerprint has no fallback");
 {
  s::Store ownedStore(root/L"owner-native-metadata",native);const auto parentOwned=ownedStore.Prepare(legacy);Check(parentOwned.record.has_value(),"resource ancestor for owner native recovery persists separately");
  const auto head=ownedStore.LookupResourceHead(legacy.context.world,legacy.context.player,legacy.context.incarnation);Check(head.record&&head.record->receiptId==parentOwned.record->receiptId,"resource head lookup never selects a personal native load path");
  auto owned=input;owned.parentReceipt=parentOwned.record->receiptId;owned.parentFingerprint=parentOwned.record->fingerprint;
  owned.ownerNativeSave=w::OwnerNativeSave{{legacy.context.slot,"manual",legacy.context.slot+"/manual_0.save",0,legacy.pendingRow.sequence+1},100,{1}};owned.ownerNativeNoPending=true;
  const auto accepted=ownedStore.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(owned));Check(accepted.epoch&&accepted.epoch->Data().format==4,"distinct owner native source mints NCWA4, not false checkpoint evidence");
  const auto bytes=w::EncodeEpoch(accepted.epoch->Data());const auto decoded=bytes?w::DecodeEpoch(*bytes):std::nullopt;
  Check(decoded&&decoded->ownerNativeSave==owned.ownerNativeSave&&w::EncodeEpoch(*decoded)==bytes,"NCWA4 keeps exact selected native row length and file hash");
  auto wrong=owned;wrong.ownerNativeHeld[0]=1;Check(ownedStore.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(wrong)).code==s::Code::Conflict,"owned native holdings must agree with authenticated resource inventory");
  wrong=owned;wrong.ownerNativeNoPending=false;Check(ownedStore.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(wrong)).code==s::Code::Conflict,"owner path cannot conceal shorts or pending positions");
  auto changed=accepted.epoch->Data();changed.ownerNativeSave->sha256[0]^=1;Check(w::FingerprintEpoch(changed)!=accepted.epoch->Data().fingerprint,"owner file hash participates in durable epoch identity");
  changed=accepted.epoch->Data();changed.ownerNativeSave->row.sequence=legacy.pendingRow.sequence;Check(!w::EncodeEpoch(changed),"same/older personal source is not silently substituted");
  auto after=legacy;after.frontier.character=current;after.frontier.epoch=accepted.epoch->Data();after.frontier.trades.clear();Rebind(after);Sequence(after,owned.ownerNativeSave->row.sequence+1);
  Check(ownedStore.Prepare(after).code==s::Code::Stored,"later ordinary checkpoint can descend from owner-selected native source");
 }
 auto changedHash=epoch.Data();changedHash.anchor.loadedPrivateFingerprint[0]^=1;Check(w::FingerprintEpoch(changedHash)!=epoch.Data().fingerprint,"actual loaded fingerprint bound to epoch hash");changedHash=epoch.Data();changedHash.anchor.sourcePrivateFingerprint[0]^=1;Check(w::FingerprintEpoch(changedHash)!=epoch.Data().fingerprint,"raw source fingerprint separately bound to epoch hash");
 const auto encoded=w::EncodeEpoch(epoch.Data());Check(encoded&&w::DecodeEpoch(*encoded)&&w::EncodeEpoch(*w::DecodeEpoch(*encoded))==encoded,"epoch canonical bounded codec");for(std::size_t i=0;i<encoded->size();i+=37)Check(!w::DecodeEpoch(std::string_view(*encoded).substr(0,i)),"truncated epoch rejected");
 e::FixtureWallet wallet;wallet.impl_->callbacks.journalRoot=journals;wallet.impl_->journalBase=journals;wallet.impl_->callbacks.currentCharacter=[&](){return std::optional(current);};Check(wallet.BindResumed(GetCurrentThreadId(),current,epoch),"ACTUAL BindResumed verifies real pinned journal files");Check(wallet.impl_->completed.empty()&&wallet.impl_->completedTrades.empty()&&wallet.impl_->frontierFingerprint==epoch.Data().fingerprint,"old trades never copied/rehashed into new controller");
 auto resumed=legacy;resumed.frontier.character=current;resumed.frontier.epoch=epoch.Data();resumed.frontier.trades.clear();Rebind(resumed);Sequence(resumed,2);Check(s::ValidateObservation(resumed)&&resumed.context.frontierOrdinal==2,"zero-new-trade epoch exposable for ordinary save");Check(store.Prepare(resumed).code==s::Code::Stored,"zero-new-trade native generation persists");Check(s::Encode(resumed).starts_with("CCKS2")&&s::Encode(s::Decode(s::Encode(resumed)))==s::Encode(resumed),"CCKS2 canonical roundtrip");Check(s::Encode(store.LookupReceipt(parent.record->receiptId).record->observation)==oldBytes,"old CCKS1 payload not altered");
 auto next=legacy.frontier.trades[0];next.quote.id[0]=99;next.quote.playerRevision=next.quote.worldRevision=2;next.quote.issuerRevision=3;next.receipt.id[0]=100;next.receipt.quote=next.quote.id;next.receipt.playerRevision=next.receipt.worldRevision=3;next.receipt.issuerRevision=4;auto newFiles=TradeFiles(current,next,epoch.Data());Put(journals,newFiles);wallet.impl_->activeEvidence=newFiles.evidence;wallet.impl_->activeRecords=newFiles.records;wallet.impl_->pending=next.quote;wallet.impl_->Complete(next.quote,next.receipt,w::Code::Applied);Check(wallet.impl_->completedTrades.size()==1&&wallet.impl_->completedTrades[0].journals==newFiles.evidence,"ACTUAL Complete records ONLY new epoch trade");resumed.frontier.trades=wallet.impl_->completedTrades;Rebind(resumed);Sequence(resumed,3);Check(resumed.frontier.fingerprint==wallet.impl_->frontierFingerprint&&resumed.frontier.ordinal==3,"actual NCWF2 writer matches independent store prefix");Check(store.Prepare(resumed).code==s::Code::Stored,"new actual resolved epoch trade saved");Check(store.Prepare(resumed).code==s::Code::Duplicate,"new epoch immutable duplicate");
 auto changed=input;changed.parentFingerprint[0]^=1;Check(store.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(changed)).code==s::Code::Conflict,"wrong parent fingerprint rejected");changed=input;changed.authenticatedPlayerRevision=3;Check(store.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(changed)).code==s::Code::Conflict,"uncheckpointed host revision rejected");changed=input;changed.actualVerifiedJournalInventory.pop_back();Check(store.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(changed)).code==s::Code::Conflict,"missing covered journal rejected");
 // A new post-checkpoint journal cannot be hidden by accepting the old epoch.
 e::FixtureWallet afterTrade;afterTrade.impl_->callbacks=wallet.impl_->callbacks;afterTrade.impl_->journalBase=wallet.impl_->journalBase;Check(!afterTrade.BindResumed(GetCurrentThreadId(),current,epoch)&&afterTrade.impl_->recovery,"extra journal/terminal after anchored save remains RecoveryPending");
 // A new character can persist and resume with no stock trade or journal.
 const auto emptyRoot=root/L"empty",emptyNative=emptyRoot/L"native",emptyJournals=emptyRoot/L"journals";
 std::filesystem::create_directories(emptyNative);std::filesystem::create_directories(emptyJournals);
 auto initial=checkpointfixture::MakeObservation(0);Check(s::ValidateObservation(initial)&&initial.context.frontierOrdinal==0,"identity-bound zero-trade checkpoint validates");
 s::Store emptyStore(emptyRoot/L"metadata",emptyNative);const auto initialSaved=emptyStore.Prepare(initial);Check(initialSaved.code==s::Code::Stored,"new character checkpoint persists before a trade");
 const auto emptyHistory=emptyStore.ResolveHistory(initialSaved.record->receiptId);Check(emptyHistory.code==s::Code::Stored&&emptyHistory.history->totalOrdinal==0&&emptyHistory.history->journals.empty(),"zero-trade ancestry has no invented journals or receipts");
 auto firstTrade=checkpointfixture::MakeObservation(1);Sequence(firstTrade,1);Check(emptyStore.Prepare(firstTrade).code==s::Code::Stored,"first real legacy trade extends the zero-trade checkpoint");
 // Resume from a fresh independent zero-trade parent, keeping the first case's
 // already-completed trade immutable rather than selecting an older history.
 s::Store zeroResumeStore(emptyRoot/L"resume-metadata",emptyNative);const auto zeroParent=zeroResumeStore.Prepare(initial);
 auto zeroCurrent=initial.frontier.character;zeroCurrent.controller=456;zeroCurrent.affinity.connectionGeneration=2;
 w::ResumeInputs zeroInput;zeroInput.parentReceipt=zeroParent.record->receiptId;zeroInput.parentFingerprint=zeroParent.record->fingerprint;zeroInput.sourcePrivateFingerprint=zeroInput.loadedPrivateFingerprint=initial.privateReadback.fingerprint;zeroInput.current=zeroCurrent;zeroInput.journalRoot=emptyJournals;
 const auto zeroEpoch=zeroResumeStore.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(zeroInput));Check(zeroEpoch.code==s::Code::Stored&&zeroEpoch.epoch&&zeroEpoch.epoch->Data().anchor.ordinal==0&&zeroEpoch.epoch->Data().journalCount==0,"verified native load may mint a zero-trade resume epoch");
 {
  auto opened=initial;
  w::HeldIssuer h{{},5,3,7};
  const auto hash=s::Hash(*gameplay::FreshIssuerInput(opened.context.world,h.slot,h.generation));
  std::copy_n(hash.begin(),h.issuer.size(),h.issuer.begin());
  opened.frontier.opening.push_back(h);
  opened.privateReadback.fields[8].values[h.slot].bits=std::bit_cast<std::uint64_t>(3.0);
  opened.privateReadback.fingerprint=*clientcheckpoint::Fingerprint(opened.privateReadback.fields);
  s::Store openingStore(emptyRoot/L"opening-metadata",emptyNative);
  const auto saved=openingStore.Prepare(opened);
  Check(saved.code==s::Code::Stored,"persist pre-trade opening shares");
  auto openingProof=zeroInput;
  openingProof.parentReceipt=saved.record->receiptId;openingProof.parentFingerprint=saved.record->fingerprint;
  openingProof.sourcePrivateFingerprint=openingProof.loadedPrivateFingerprint=opened.privateReadback.fingerprint;
  Check(!openingStore.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(openingProof)).epoch,"missing opening shares rejected");
  openingProof.authenticatedHeldIssuers.push_back(h);
  const auto result=openingStore.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(openingProof));
  Check(result.epoch&&result.epoch->Data().anchor.held==openingProof.authenticatedHeldIssuers&&result.epoch->Data().journalCount==0,"untraded shares survive a verified restart");
  // A native event disposed of one starter share without a wallet order.
  auto reduced=opened;Sequence(reduced,2);
  reduced.privateReadback.fields[8].values[h.slot].bits=std::bit_cast<std::uint64_t>(2.0);
  reduced.privateReadback.fingerprint=*clientcheckpoint::Fingerprint(reduced.privateReadback.fields);
  const auto newer=openingStore.Prepare(reduced);
  Check(newer.code==s::Code::Stored&&newer.record.has_value(),"persist native reduction before first trade");
  auto reducedProof=openingProof;
  reducedProof.parentReceipt=newer.record->receiptId;reducedProof.parentFingerprint=newer.record->fingerprint;
  reducedProof.sourcePrivateFingerprint=reducedProof.loadedPrivateFingerprint=reduced.privateReadback.fingerprint;
  reducedProof.authenticatedHeldIssuers.front().quantity=2;
  reducedProof.authenticatedPlayerRevision=1;
  Check(!openingStore.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(reducedProof)).epoch,"unexplained pre-trade revision rejected");
  ownerrelease::Record release;
  release.checkpoint=reducedProof.parentReceipt;release.checkpointFingerprint=reducedProof.parentFingerprint;
  release.slot=h.slot;release.before=3;release.after=2;
  release.quote=firstTrade.frontier.trades.front().quote;release.receipt=firstTrade.frontier.trades.front().receipt;
  release.quote.issuer=release.receipt->issuer=h.issuer;
  release.quote.side=release.receipt->side=custody::Side::Sell;
  release.quote.generation=release.receipt->generation=h.generation;release.receipt->playerQuantity=2;
  Check(ownerrelease::Valid(release),"starter share release matches the custody protocol");
  reducedProof.authenticatedOwnerReleases.push_back(release);
  const auto recovered=openingStore.BeginResumeEpoch(clientrejoin::NativeClientRejoin::ProvenForFixture(reducedProof));
  Check(recovered.epoch&&recovered.epoch->Data().anchor.playerRevision==1&&recovered.epoch->Data().anchor.ordinal==0
    &&recovered.epoch->Data().journalCount==0&&recovered.epoch->Data().anchor.held==reducedProof.authenticatedHeldIssuers,
    "verified pre-trade reduction restores the remaining shares without inventing a wallet trade");
  auto resaved=reduced;resaved.frontier.opening.clear();resaved.frontier.character=zeroCurrent;
  resaved.frontier.epoch=recovered.epoch->Data();Rebind(resaved);Sequence(resaved,3);
  const auto child=openingStore.Prepare(resaved);
  Check(child.code==s::Code::Stored&&child.record.has_value(),"resumed starter holdings can be saved again");
  const auto ancestry=openingStore.ResolveHistory(child.record->receiptId);
  Check(ancestry.history&&ancestry.history->endPlayerRevision==1&&ancestry.history->totalOrdinal==0
    &&ancestry.history->journals.empty(),"reopened history separates custody revisions from the trade count");
 }
 e::FixtureWallet zeroWallet;zeroWallet.impl_->callbacks.journalRoot=emptyJournals;zeroWallet.impl_->journalBase=emptyJournals;zeroWallet.impl_->callbacks.currentCharacter=[&](){return std::optional(zeroCurrent);};Check(zeroWallet.BindResumed(GetCurrentThreadId(),zeroCurrent,*zeroEpoch.epoch),"actual resumed binding verifies empty pinned journal directory");
 auto zeroResaved=initial;zeroResaved.frontier.character=zeroCurrent;zeroResaved.frontier.epoch=zeroEpoch.epoch->Data();Rebind(zeroResaved);Sequence(zeroResaved,1);Check(zeroResumeStore.Prepare(zeroResaved).code==s::Code::Stored,"resumed untraded character can save again");
 auto forged=initial;forged.frontier.character.affinity.player[2]^=1;Check(!s::ValidateObservation(forged),"empty checkpoint fingerprint cannot move to another identity");
 CorporateEpochChecks(root);
 for(const double cash:{-200.0,-20.0,0.0}){const auto data=checkpointfixture::MakeObservation(2);const auto records=TradeFiles(data.frontier.character,data.frontier.trades[1],{},cash);
  const auto& write=records.records.back().writes.front();Check(write.name=="money"&&std::bit_cast<double>(write.before.cell.bits)==cash&&std::bit_cast<double>(write.after.cell.bits)==cash+99,"actual sale journal preserves bounded negative cash and crossing zero");}
 std::cout<<"wallet epoch: "<<checks<<" checks PASS (native ownership stubs; actual writer/store/files)\n";return 0;
 }catch(const std::exception& ex){std::cerr<<"wallet epoch failed after "<<checks<<": "<<ex.what()<<'\n';return 1;}catch(...){std::cerr<<"wallet epoch fixed invariant after "<<checks<<'\n';return 1;}}
