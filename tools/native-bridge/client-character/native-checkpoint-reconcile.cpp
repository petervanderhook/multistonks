#include "native-checkpoint-reconcile.hpp"
#include "../actor-initialization/client-checkpoint-store.hpp"
#include "../gameplay/native-market.hpp"
#include "client-checkpoint-reconcile-history.hpp"
#include <algorithm>
#include <bit>
#include <bcrypt.h>
#include <map>
#include <set>

namespace stonks::nativecheckpointreconcile {
namespace {
constexpr std::uint64_t StageTimeoutMs=30000;
void Need(bool b,Code c){if(!b)throw c;}
bool Same(const game::JoinBootstrap& a,const game::JoinBootstrap& b){return a.session==b.session&&a.player==b.player&&a.connectionGeneration==b.connectionGeneration&&a.permit==b.permit;}
bool Rules(const titlemenu::HostCreationRequest& r,const game::NativeClientPermit& p){return r.difficulty==p.difficulty&&r.cashPreset==p.cashPreset&&r.companyCount==p.companyCount&&r.dividendsOption==p.dividendsOption&&r.luckOption==p.luckOption&&r.playerLimit==p.playerLimit&&r.clockRate==0.6&&!r.explicitSeed;}
clientreconcile::Source Source(const detail::CurrentSource& s){const auto& a=s.joined.authority;return {{a.remoteWorld,a.session,a.player},a.remoteHost,a.incarnation,a.configurationRevision,a.creationEpoch,a.connectionGeneration};}
bool CurrentValid(const detail::CurrentSource& s,const clientcheckpoint::Context& c){const auto& b=s.bootstrap;const auto& a=s.joined.authority;const auto& p=b.permit;const auto& w=s.snapshot;
 return game::EncodeNativeClientPermit(p).has_value()&&b.connectionGeneration&&b.connectionGeneration<=custody::Max&&b.player==p.player&&Same(b,w.source)
  &&a.session==b.session&&a.player==b.player&&a.connectionGeneration==b.connectionGeneration&&a.remoteWorld==p.world&&a.remoteHost==p.host
  &&a.incarnation==p.incarnation&&a.configurationRevision==p.configurationRevision&&a.creationEpoch==p.creationEpoch&&a.playerLimit==p.playerLimit&&Rules(s.joined.nativeRules,p)
  &&c.world==a.remoteWorld&&c.session==a.session&&c.player==a.player&&c.host==a.remoteHost&&c.incarnation==a.incarnation&&c.configurationRevision==a.configurationRevision&&c.creationEpoch==a.creationEpoch
  &&w.world.world==a.remoteWorld&&w.world.session==a.session&&clientworld::Validate(w.world);
}
custody::Digest Hash(std::string_view bytes){Need(!bytes.empty()&&bytes.size()<=8192,Code::InvalidInventory);custody::Digest out{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),out.data(),static_cast<ULONG>(out.size()))>=0,Code::Unavailable);return out;}
void Inventory(const clientreconcile::JournalInventory& input){Need(input.code==clientreconcile::InventoryCode::Copied&&input.files.size()<=clientreconcile::MaxJournalFiles&&input.files.size()==input.fingerprints.size()&&clientwallet::FingerprintInventory(input.fingerprints).has_value(),Code::InvalidInventory);
 std::map<std::string,const clientreconcile::JournalFile*,std::less<>> files;std::uint64_t bytes=0;for(const auto& f:input.files){Need(!f.bytes.empty()&&f.bytes.size()<=8192&&bytes<=clientreconcile::MaxJournalBytes-f.bytes.size()&&files.emplace(f.basename,&f).second,Code::InvalidInventory);bytes+=f.bytes.size();}
 Need(bytes==input.byteCount,Code::InvalidInventory);for(const auto& f:input.fingerprints){const auto i=files.find(f.basename);Need(i!=files.end()&&i->second->bytes.size()==f.byteCount&&Hash(i->second->bytes)==f.fingerprint,Code::InvalidInventory);}
}
std::vector<clientreconcile::MarketIssuer> Market(const clientworld::Snapshot& world){std::vector<clientreconcile::MarketIssuer> out;for(const auto& c:world.companies)if(c.liquidation!=1&&!c.name.empty()){Need(c.generation&&c.issued&&c.capitalization>0,Code::WrongSource);out.push_back({c.slot,gameplay::FreshWorldIssuer(world.world,c.slot,c.generation),c.generation});}return out;}
}
namespace detail {
struct Coordinator::State {
 Io io;Result result;std::optional<clientcheckpoint::Observation> history;std::vector<clientreconcile::JournalFile> files;
 std::optional<clientcheckpointstore::History> ancestry;std::vector<clientwallet::CompletedTrade> trades;std::optional<PendingAcceptance> pendingAcceptance;
 std::vector<ownerrelease::Record> ownerReleases;std::size_t ownerReleaseIndex=0;
 std::vector<std::pair<custody::Key,std::uint64_t>> closing;std::size_t closingIndex=0;bool closuresScanned=false;
 std::optional<game::JoinBootstrap> bootstrap;std::uint64_t lastNow=0,stageStarted=0,lastRequest=0;
 explicit State(Io callbacks):io(std::move(callbacks)){}
 Code Fail(Code c){result.code=c;result.phase=Phase::Failed;result.comparison={};result.recoveredReceipts.clear();result.recoveredClosures.clear();result.recoveredOwnerReleases.clear();result.currentStatus.reset();result.beforePendingAcceptance.reset();result.recoveredPendingAcceptance.reset();result.market.clear();return c;}
 CurrentSource Current(){Need(history&&io.current,Code::WrongSource);const auto s=io.current();Need(s&&CurrentValid(*s,history->context),Code::WrongSource);
  Need(!bootstrap||Same(*bootstrap,s->bootstrap),Code::WrongSource);const auto& w=s->snapshot.world;Need(w.sequence>=result.worldSequence&&w.economicRevision>=result.worldEconomicRevision,Code::WrongSource);
  result.worldSequence=w.sequence;result.worldEconomicRevision=w.economicRevision;return *s;}
 bool Terminal()const{return result.phase==Phase::Matched||result.phase==Phase::Failed;}
};
Coordinator::Coordinator(Io io):state_(std::make_unique<State>(std::move(io))){}
Coordinator::~Coordinator()=default;
Code Coordinator::Arm(const clientcheckpoint::Observation& history,const clientreconcile::JournalInventory& inventory,std::uint64_t now)noexcept{auto& s=*state_;if(s.result.phase!=Phase::Idle)return Code::WrongOrder;try{
 s.result.stage="checkpoint";Need(!history.frontier.epoch,Code::EpochHistoryUnavailable);Need(clientcheckpointstore::ValidateObservation(history),Code::InvalidCheckpoint);s.result.stage="journal_inventory";Inventory(inventory);Need(s.io.submit&&s.io.take&&s.io.current,Code::Unavailable);
 s.history=history;s.files=inventory.files;s.trades=history.frontier.trades;s.result.historySegments=1;s.result.historicalContext=history.context;s.result.sourcePrivateRawFingerprint=history.privateReadback.fingerprint;s.result.sourceFrontierFingerprint=history.frontier.fingerprint;s.result.journalInventory=inventory.fingerprints;s.result.expectedReceipts=static_cast<unsigned>(history.frontier.trades.size());
 s.result.stage="authenticated_source";const auto source=s.Current();s.bootstrap=source.bootstrap;s.result.authenticatedSource=Source(source);s.Current();s.lastNow=s.stageStarted=now;s.result.phase=history.frontier.trades.empty()?Phase::NeedStatus:Phase::NeedRecover;s.result.code=Code::Armed;return s.result.code;
 }catch(Code c){return s.Fail(c);}catch(...){return s.Fail(Code::Unavailable);}}
Code Coordinator::ArmHistory(const clientcheckpointstore::History& history,const clientreconcile::JournalInventory& inventory,std::uint64_t now,std::span<const ownerrelease::Record> releases,std::optional<PendingAcceptance> pending)noexcept{auto& s=*state_;if(s.result.phase!=Phase::Idle)return Code::WrongOrder;try{
 s.result.stage="checkpoint_ancestry";Need(!history.records.empty()&&history.records.size()<=clientcheckpointstore::MaxHistoryRecords&&history.totalOrdinal<=clientcheckpointstore::MaxHistoryTrades&&history.historicalFileGenerationOnly&&!history.nativeBytesArchived&&!history.nativeSaveCorrespondence&&!history.crashRecoveryComplete&&!history.serverWalletValidated&&!history.wholeActorReady&&!history.rejoinAuthorized,Code::InvalidCheckpoint);
 std::set<custody::Key> recordIds,quotes;std::uint64_t count=0;
 for(std::size_t segment=0;segment<history.records.size();++segment){const auto& r=history.records[segment];const auto& o=r.observation;const auto fp=clientcheckpointstore::FingerprintObservation(o);Need(fp&&*fp==r.fingerprint&&recordIds.insert(r.receiptId).second&&clientcheckpointstore::ValidateObservation(o)&&r.schema==clientcheckpointstore::Schema(o.frontier)&&r.historicalFileGenerationOnly&&!r.nativeBytesArchived&&!r.nativeSaveCorrespondence&&!r.crashRecoveryComplete&&!r.serverWalletValidated&&!r.wholeActorReady,Code::InvalidCheckpoint);
  if(!segment)Need(!o.frontier.epoch,Code::InvalidCheckpoint);else{Need(o.frontier.epoch.has_value(),Code::InvalidCheckpoint);const auto& anchor=o.frontier.epoch->anchor;const auto& parent=history.records[segment-1];Need(anchor.receipt==parent.receiptId&&anchor.recordFingerprint==parent.fingerprint&&anchor.frontierFingerprint==parent.observation.frontier.fingerprint&&anchor.sourcePrivateFingerprint==parent.observation.privateReadback.fingerprint&&anchor.nativeRow==parent.observation.pendingRow&&anchor.ordinal==count,Code::InvalidCheckpoint);}
  Need(o.frontier.trades.size()<=clientcheckpointstore::MaxHistoryTrades-count,Code::InvalidCheckpoint);for(const auto& t:o.frontier.trades){Need(quotes.insert(t.quote.id).second,Code::InvalidCheckpoint);s.trades.push_back(t);++count;}Need(count==o.frontier.ordinal,Code::InvalidCheckpoint);
 }
 Need(count==history.totalOrdinal&&std::vector<custody::Key>(quotes.begin(),quotes.end())==history.coveredQuotes,Code::InvalidCheckpoint);
 s.result.stage="journal_inventory";Inventory(inventory);Need(inventory.fingerprints==history.journals,Code::InvalidInventory);Need(s.io.submit&&s.io.take&&s.io.current,Code::Unavailable);
 Need(releases.size()<=128&&history.releaseWitnesses.size()<=128,Code::InvalidInventory);for(const auto& r:releases)Need(ownerrelease::Valid(r)&&r.receipt.has_value(),Code::InvalidInventory);s.ownerReleases.assign(releases.begin(),releases.end());s.ancestry=history;s.history=history.records.back().observation;s.files=inventory.files;const auto& leaf=*s.history;s.result.historySegments=static_cast<unsigned>(history.records.size());s.result.historicalContext=leaf.context;s.result.sourcePrivateRawFingerprint=leaf.privateReadback.fingerprint;s.result.sourceFrontierFingerprint=leaf.frontier.fingerprint;s.result.journalInventory=inventory.fingerprints;s.result.expectedReceipts=static_cast<unsigned>(s.trades.size());
 if(pending){const auto& q=pending->quote;const auto& r=pending->receipt;const auto wire=custody::ReceiptJson(r);Need(wire&&clientcustody::ReadReceipt(*wire,q)==r&&r.custodyCommitted&&r.outcome==custody::Outcome::Accepted&&q.context==custody::Context{leaf.context.world,leaf.context.session,leaf.context.player}&&q.incarnation==leaf.context.incarnation&&!quotes.contains(q.id),Code::InvalidCheckpoint);s.pendingAcceptance=std::move(pending);++s.result.expectedReceipts;}
 s.result.stage="authenticated_source";const auto source=s.Current();s.bootstrap=source.bootstrap;s.result.authenticatedSource=Source(source);s.Current();s.lastNow=s.stageStarted=now;s.result.phase=s.result.expectedReceipts?(Phase::NeedRecover):(s.ownerReleases.empty()?Phase::NeedStatus:Phase::NeedOwnerRecover);s.result.code=Code::Armed;return s.result.code;
 }catch(Code c){return s.Fail(c);}catch(...){return s.Fail(Code::Unavailable);}}
Code Coordinator::Tick(std::uint64_t now)noexcept{auto& s=*state_;if(s.result.phase==Phase::Idle||s.Terminal())return s.result.code;try{
 Need(now>=s.lastNow,Code::ClockRegression);s.lastNow=now;Need(now-s.stageStarted<StageTimeoutMs,Code::RequestTimeout);s.result.stage="authenticated_source";auto source=s.Current();const auto phase=s.result.phase;
 if(phase==Phase::NeedSplit||phase==Phase::NeedRecover||phase==Phase::NeedStatus||phase==Phase::NeedClosure||phase==Phase::NeedOwnerRecover){s.result.stage=phase==Phase::NeedRecover?"recover_submit":phase==Phase::NeedClosure?"closure_submit":phase==Phase::NeedOwnerRecover?"owner_release_recover":"status_submit";
  const auto request=phase==Phase::NeedSplit?clientcustody::SplitRequest(s.history->context.incarnation,
    s.result.currentStatus->splits.empty()?0:s.result.currentStatus->splits.back().playerRevision,s.result.currentStatus->revisions.playerRevision):
    phase==Phase::NeedRecover?clientcustody::RecoverRequest(s.result.processedReceipts<s.trades.size()?s.trades[s.result.processedReceipts].quote:s.pendingAcceptance->quote):phase==Phase::NeedClosure
    ?clientcustody::CompanyClosureRequest(s.history->context.incarnation,s.closing.at(s.closingIndex).first,s.closing.at(s.closingIndex).second):phase==Phase::NeedOwnerRecover?clientcustody::RecoverRequest(s.ownerReleases.at(s.ownerReleaseIndex).quote):clientcustody::StatusRequest(s.history->context.incarnation);
  const auto id=s.io.submit(request);if(!id){s.Current();s.result.code=Code::Waiting;return s.result.code;}
  Need(*id>s.lastRequest&&*id<=custody::Max,Code::MalformedResponse);s.lastRequest=*id;s.result.pendingRequestId=*id;s.Current();s.stageStarted=now;s.result.phase=phase==Phase::NeedSplit?Phase::AwaitSplit:phase==Phase::NeedRecover?Phase::AwaitRecover:phase==Phase::NeedClosure?Phase::AwaitClosure:phase==Phase::NeedOwnerRecover?Phase::AwaitOwnerRecover:Phase::AwaitStatus;s.result.code=Code::RequestSubmitted;return s.result.code;
 }
 if(phase==Phase::AwaitSplit||phase==Phase::AwaitRecover||phase==Phase::AwaitStatus||phase==Phase::AwaitClosure||phase==Phase::AwaitOwnerRecover){s.result.stage=phase==Phase::AwaitRecover?"recover_response":phase==Phase::AwaitClosure?"closure_response":phase==Phase::AwaitOwnerRecover?"owner_release_response":"status_response";const auto response=s.io.take(s.result.pendingRequestId);source=s.Current();if(!response){s.result.code=Code::Waiting;return s.result.code;}
  Need(response->requestId==s.result.pendingRequestId&&Same(response->source,*s.bootstrap),Code::WrongSource);Need(response->delivery==game::NativeActionDelivery::Receipt,Code::OutcomeUnknown);Need(response->json.size()<=4096,Code::MalformedResponse);
  if(const auto error=clientcustody::ReadError(response->json))throw *error=="custody_receipt_missing"?Code::ReceiptMissing:Code::HostRejected;
  if(phase==Phase::AwaitSplit){
   auto& status=*s.result.currentStatus;
   const auto row=clientcustody::ReadSplit(response->json,status,status.splits.empty()?0:status.splits.back().playerRevision);
   Need(row&&status.splits.size()<4096,Code::MalformedResponse);
   status.splits.push_back(row->receipt);
   s.result.pendingRequestId=0;s.stageStarted=now;
   s.result.phase=row->more?Phase::NeedSplit:Phase::WaitingWorld;
   s.result.code=Code::ReceiptRecovered;return s.result.code;
  }
  if(phase==Phase::AwaitOwnerRecover){auto record=s.ownerReleases.at(s.ownerReleaseIndex);const auto receipt=clientcustody::ReadReceipt(response->json,record.quote);Need(receipt&&record.receipt&&*receipt==*record.receipt,Code::MalformedResponse);record.receipt=*receipt;s.result.recoveredOwnerReleases.push_back(std::move(record));++s.ownerReleaseIndex;s.result.pendingRequestId=0;s.stageStarted=now;s.result.phase=s.ownerReleaseIndex<s.ownerReleases.size()?Phase::NeedOwnerRecover:Phase::NeedStatus;s.result.code=Code::ReceiptRecovered;return s.result.code;}
  if(phase==Phase::AwaitClosure){const auto& target=s.closing.at(s.closingIndex);const auto closure=clientcustody::ReadCompanyClosure(response->json,s.result.authenticatedSource.context,s.history->context.incarnation,target.first,target.second);
   Need(closure.has_value(),Code::MalformedResponse);s.result.recoveredClosures.push_back(*closure);++s.closingIndex;s.result.pendingRequestId=0;s.stageStarted=now;
   s.result.phase=s.closingIndex<s.closing.size()?Phase::NeedClosure:Phase::WaitingWorld;s.result.code=Code::ReceiptRecovered;return s.result.code;}
  if(phase==Phase::AwaitRecover){const bool extra=s.result.processedReceipts==s.trades.size();Need(!extra||s.pendingAcceptance.has_value(),Code::WrongOrder);const auto& quote=extra?s.pendingAcceptance->quote:s.trades[s.result.processedReceipts].quote;const auto& expected=extra?s.pendingAcceptance->receipt:s.trades[s.result.processedReceipts].receipt;const auto receipt=clientcustody::ReadReceipt(response->json,quote);Need(receipt&&*receipt==expected,Code::MalformedResponse);
   if(extra)s.result.recoveredPendingAcceptance=*receipt;else s.result.recoveredReceipts.push_back(*receipt);++s.result.processedReceipts;s.result.pendingRequestId=0;s.stageStarted=now;s.result.phase=s.result.processedReceipts<s.result.expectedReceipts?Phase::NeedRecover:(s.ownerReleases.empty()?Phase::NeedStatus:Phase::NeedOwnerRecover);s.result.code=Code::ReceiptRecovered;s.Current();return s.result.code;
  }
  const auto status=clientcustody::ReadStatus(response->json,s.result.authenticatedSource.context,s.history->context.incarnation);Need(status.has_value(),Code::MalformedResponse);s.result.currentStatus=*status;s.result.pendingRequestId=0;s.stageStarted=now;s.result.phase=status->hasSplits?Phase::NeedSplit:Phase::WaitingWorld;s.result.code=Code::StatusReceived;
 }
 if(s.result.phase==Phase::WaitingWorld){s.result.stage="current_issuer_map";source=s.Current();Need(s.result.currentStatus.has_value(),Code::WrongOrder);
  // Wait boundedly for the authenticated shared stream to reach the fresh
  // status market revision; never derive issuer IDs from a native save/ordinal.
  if(source.snapshot.world.economicRevision<s.result.currentStatus->revisions.marketRevision){s.result.code=Code::Waiting;return s.result.code;}
  s.result.market=Market(source.snapshot.world);
  if(s.ancestry&&!s.closuresScanned){std::map<custody::Key,std::pair<std::uint64_t,std::uint64_t>> lastAccepted;
   for(const auto& h:s.ancestry->records.front().observation.frontier.opening)
    lastAccepted[h.issuer]={h.generation,h.quantity};
   for(const auto& t:s.trades)if(t.receipt.custodyCommitted)lastAccepted[t.quote.issuer]={t.quote.generation,t.receipt.playerQuantity};
   // A swap may open or close the last holding without an Exchange receipt.
   std::map<custody::Key,std::uint64_t> traded;
   for(const auto& t:s.trades)if(t.receipt.custodyCommitted)traded[t.quote.issuer]=t.receipt.playerRevision;
   for(const auto& x:s.result.currentStatus->splits)if(x.Swap()&&x.playerRevision>traded[x.issuer])
    lastAccepted[x.issuer]={x.generation,x.after};
   // A rejected quote or a fully sold position needs no owner closure record.
   // Keep historical accepted holdings across resume epochs: an earlier closure
   // must still explain its revision even when the latest epoch starts flat.
   for(const auto& [issuer,position]:lastAccepted)if(position.second
    &&std::none_of(s.result.market.begin(),s.result.market.end(),[&](const auto& m){return m.issuer==issuer&&m.generation==position.first;}))s.closing.push_back({issuer,position.first});
   Need(s.closing.size()<=4096,Code::InvalidCheckpoint);s.closuresScanned=true;if(!s.closing.empty()){s.result.phase=Phase::NeedClosure;s.stageStarted=now;return Code::Waiting;}}
  s.result.stage="compare";if(s.pendingAcceptance){Need(s.result.recoveredPendingAcceptance==s.pendingAcceptance->receipt,Code::WrongOrder);s.result.beforePendingAcceptance=clientcustody::BeforeAcceptedStatus(*s.result.currentStatus,s.pendingAcceptance->quote,*s.result.recoveredPendingAcceptance);Need(s.result.beforePendingAcceptance.has_value(),Code::ReconcileMismatch);}
  const auto& comparisonStatus=s.result.beforePendingAcceptance?*s.result.beforePendingAcceptance:*s.result.currentStatus;auto comparison=s.ancestry?clientreconcile::CompareHistory(*s.ancestry,s.result.authenticatedSource,s.files,s.result.recoveredReceipts,comparisonStatus,s.result.market,s.result.recoveredClosures,s.result.recoveredOwnerReleases):clientreconcile::Compare(*s.history,s.result.authenticatedSource,s.files,s.result.recoveredReceipts,*s.result.currentStatus,s.result.market);
  // Before loading, only the saved position cells are known. Find a complete
  // matching prefix without interpreting an offline split as a sale. The
  // loaded native date must independently confirm the prefix before handoff.
  if(s.ancestry&&comparisonStatus.hasSplits&&comparison.hostReceiptsMatched&&
      (comparison.code==clientreconcile::Code::PositionMismatch||comparison.code==clientreconcile::Code::OwnerDecreaseRequired)){
   auto prior=comparisonStatus;
   const auto& fields=s.history->privateReadback.fields;
   const auto held=std::find_if(fields.begin(),fields.end(),[](const auto& f){return f.name=="company_ac"&&f.array;});
   Need(held!=fields.end()&&held->values.size()>=custody::MaxIssuers,Code::InvalidCheckpoint);
   // A committed transfer may outrun the local save. Do this comparison
   // before proposing a release of an incoming share as a native sale.
   if(!s.pendingAcceptance&&clientcustody::UndoLastTransfer(prior)){
    const auto exact=clientreconcile::CompareHistory(*s.ancestry,s.result.authenticatedSource,s.files,
        s.result.recoveredReceipts,prior,s.result.market,s.result.recoveredClosures,s.result.recoveredOwnerReleases);
    if(exact.code==clientreconcile::Code::Matched){
     comparison=exact;s.result.checkpointBeforeTransfer=true;
    }
    prior=comparisonStatus;
   }
   while(!s.result.checkpointBeforeTransfer&&clientcustody::UndoLastSplit(prior)){
    bool same=true;
    for(const auto& p:prior.positions){
     const auto issuer=std::find_if(s.result.market.begin(),s.result.market.end(),[&](const auto& m){return m.issuer==p.issuer&&m.generation==p.generation;});
     if(issuer==s.result.market.end()||issuer->slot>=held->values.size()||
        std::bit_cast<double>(held->values[issuer->slot].bits)!=static_cast<double>(p.quantity)){same=false;break;}
    }
    if(!same)continue;
    const auto exact=clientreconcile::CompareHistory(*s.ancestry,s.result.authenticatedSource,s.files,s.result.recoveredReceipts,
        prior,s.result.market,s.result.recoveredClosures,s.result.recoveredOwnerReleases);
    if(exact.code==clientreconcile::Code::Matched)comparison=exact;
    break;
   }
  }
  const auto after=s.Current();Need(after.snapshot.world==source.snapshot.world,Code::WrongSource);s.result.comparison=comparison;
  if(comparison.code!=clientreconcile::Code::Matched){if(comparison.code==clientreconcile::Code::OwnerDecreaseRequired){s.result.phase=Phase::Failed;s.result.code=Code::ReconcileMismatch;return s.result.code;}const auto code=s.Fail(Code::ReconcileMismatch);s.result.comparison=comparison;return code;}s.result.phase=Phase::Matched;s.result.code=Code::Matched;s.result.stage="complete";return s.result.code;
 }
 return s.result.code;
 }catch(Code c){return s.Fail(c);}catch(...){return s.Fail(Code::Unavailable);}}
const Result& Coordinator::Evidence()const noexcept{return state_->result;}
}
const char* Name(Code c)noexcept{switch(c){
#define C(n) case Code::n:return #n
 C(Idle);C(Armed);C(Waiting);C(RequestSubmitted);C(ReceiptRecovered);C(StatusReceived);C(Matched);C(InvalidCheckpoint);C(InvalidInventory);C(EpochHistoryUnavailable);C(WrongSource);C(OutcomeUnknown);C(ReceiptMissing);C(HostRejected);C(MalformedResponse);C(RequestTimeout);C(ClockRegression);C(ReconcileMismatch);C(WrongThread);C(WrongOrder);C(Unavailable);
#undef C
 }return "Unavailable";}
}
