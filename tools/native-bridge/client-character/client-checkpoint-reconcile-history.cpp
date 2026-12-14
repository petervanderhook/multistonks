#include "client-checkpoint-reconcile-history.hpp"
#include "private-short-positions.hpp"
#include "../actor-initialization/client-checkpoint-store.hpp"
#include "../gameplay/fresh-issuer-input.hpp"
#include <Windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <set>

namespace stonks::clientreconcile {
namespace {
using Key=custody::Key;using Digest=custody::Digest;using Phase=clientjournal::Phase;
void Need(bool value,Code code){if(!value)throw code;}
template<class T>bool Nonzero(const T& a){return std::any_of(a.begin(),a.end(),[](auto n){return n!=0;});}
bool Id(std::uint64_t n){return n&&n<=custody::Max;}
std::string Hex(const Key& k){constexpr char h[]="0123456789abcdef";std::string s;for(auto n:k){s+=h[n>>4];s+=h[n&15];}return s;}
const char* PhaseName(Phase p){switch(p){
#define P(n,s) case Phase::n:return s
 P(Prepared,"prepared");P(Reserved,"reserved");P(Accepting,"accepting");P(Rejecting,"rejecting");P(FsaPrepared,"fsa-prepared");P(FsaApplied,"fsa-applied");P(Applied,"applied");P(Refunded,"refunded");
#undef P
 }throw Code::JournalMismatch;}
Digest Hash(std::string_view bytes){Need(!bytes.empty()&&bytes.size()<=8192,Code::JournalMismatch);Digest d{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),d.data(),32)>=0,Code::Unavailable);return d;}
bool Origin(const clientcheckpoint::Observation& a,const clientcheckpoint::Observation& b){const auto& x=a.context;const auto& y=b.context;const auto& p=a.frontier.character.localCreation;const auto& q=b.frontier.character.localCreation;
 return x.world==y.world&&x.session==y.session&&x.player==y.player&&x.host==y.host&&x.localCreation==y.localCreation&&x.localSession==y.localSession&&x.localCreator==y.localCreator&&x.incarnation==y.incarnation&&x.configurationRevision==y.configurationRevision&&x.creationEpoch==y.creationEpoch&&x.localRequest==y.localRequest&&x.slot==y.slot&&x.edition==y.edition&&p.context==q.context&&p.worldId==q.worldId&&p.phase==q.phase&&p.nativeAssigned==q.nativeAssigned;
}
const clientcheckpoint::Field& Field(const clientcheckpoint::PrivateReadback& p,const char* name){const auto i=std::find_if(p.fields.begin(),p.fields.end(),[&](const auto& f){return f.name==name;});Need(i!=p.fields.end(),Code::InvalidCheckpoint);return *i;}
std::uint64_t Quantity(const clientcheckpoint::Number& n){const auto value=std::bit_cast<double>(n.bits);Need((n.kind==0||n.kind==7||n.kind==10)&&std::isfinite(value)&&value>=0&&value<=static_cast<double>(custody::Max)&&std::floor(value)==value,Code::PositionMismatch);return static_cast<std::uint64_t>(value);}
struct Holding {std::uint64_t generation=0,quantity=0;unsigned slot=0;};
std::vector<clientwallet::HeldIssuer> Held(const std::map<Key,Holding>& holdings){std::vector<clientwallet::HeldIssuer> out;for(const auto& [issuer,h]:holdings)if(h.quantity)out.push_back({issuer,h.generation,h.quantity,h.slot});return out;}
}
bool OwnerReleaseWitnessMatches(const clientcheckpointstore::History& history,const clientcheckpointstore::Record& record,const ownerrelease::Record& release)noexcept{try{
 Need(!history.records.empty()&&ownerrelease::Valid(release)&&record.receiptId==release.checkpoint&&record.fingerprint==release.checkpointFingerprint,Code::InvalidCheckpoint);
 const auto& o=record.observation;const auto& leaf=history.records.back().observation;const auto fp=clientcheckpointstore::FingerprintObservation(o);
 Need(fp&&*fp==record.fingerprint&&clientcheckpointstore::ValidateObservation(o)&&record.schema==clientcheckpointstore::Schema(o.frontier)
  &&record.historicalFileGenerationOnly&&!record.nativeBytesArchived&&!record.nativeSaveCorrespondence&&!record.crashRecoveryComplete&&!record.serverWalletValidated&&!record.wholeActorReady
  &&Origin(o,leaf)&&o.pendingRow.sequence<=leaf.pendingRow.sequence&&release.quote.context==custody::Context{o.context.world,o.context.session,o.context.player}&&release.quote.incarnation==o.context.incarnation,Code::InvalidCheckpoint);
 const auto& f=o.frontier;bool prefix=false;
 for(const auto& segment:history.records){const auto& parent=segment.observation.frontier;
  if(!clientwallet::SameCharacter(f.character,parent.character)||f.epoch.has_value()!=parent.epoch.has_value()||f.trades.size()>parent.trades.size())continue;
  if(f.epoch&&clientwallet::EncodeEpoch(*f.epoch)!=clientwallet::EncodeEpoch(*parent.epoch))continue;
  prefix=true;for(std::size_t i=0;i<f.trades.size();++i){const auto& a=f.trades[i];const auto& b=parent.trades[i];if(a.quote!=b.quote||a.receipt!=b.receipt||a.localFee!=b.localFee||a.result!=b.result||a.journals!=b.journals){prefix=false;break;}}
  if(prefix)break;
 }
 Need(prefix,Code::InvalidCheckpoint);const auto& cells=Field(o.privateReadback,"company_ac");Need(cells.array&&release.slot<cells.values.size()&&Quantity(cells.values[release.slot])==release.after,Code::PositionMismatch);return true;
 }catch(...){return false;}}
Result CompareHistory(const clientcheckpointstore::History& history,const Source& source,
 std::span<const JournalFile> files,std::span<const custody::Receipt> receipts,
 const clientcustody::Status& current,std::span<const MarketIssuer> market,std::span<const clientcustody::CompanyClosure> authenticatedClosures,std::span<const ownerrelease::Record> authenticatedOwnerReleases)noexcept{
 Result out;try{
  Need(!history.records.empty()&&history.records.size()<=clientcheckpointstore::MaxHistoryRecords&&history.historicalFileGenerationOnly&&!history.nativeBytesArchived&&!history.nativeSaveCorrespondence&&!history.crashRecoveryComplete&&!history.serverWalletValidated&&!history.wholeActorReady&&!history.rejoinAuthorized,Code::InvalidCheckpoint);
  Need(files.size()<=MaxJournalFiles&&market.size()<=custody::MaxIssuers&&receipts.size()<=4096,Code::Capacity);
  const auto& leaf=history.records.back().observation;const auto& c=leaf.context;
  Need(source.context==custody::Context{c.world,c.session,c.player}&&source.host==c.host&&source.incarnation==c.incarnation&&source.configurationRevision==c.configurationRevision&&source.creationEpoch==c.creationEpoch&&Id(source.connectionGeneration),Code::WrongSource);
  std::map<std::string,const JournalFile*,std::less<>> byName;std::size_t bytes=0;
  for(const auto& f:files){Need(!f.bytes.empty()&&f.bytes.size()<=8192&&f.bytes.size()<=MaxJournalBytes-bytes,Code::Capacity);bytes+=f.bytes.size();Need(byName.emplace(f.basename,&f).second,Code::JournalMismatch);}
  std::set<Key> recordIds,quoteIds,epochIds;std::map<std::string,clientwallet::CoveredJournal,std::less<>> expectedFiles;
  std::map<Key,Holding> holdings;std::uint64_t ordinal=0,revision=0,recordedRevision=0;std::size_t receiptIndex=0,closureIndex=0,releaseIndex=0;
  for(const auto& h:history.records.front().observation.frontier.opening)
   Need(holdings.emplace(h.issuer,Holding{h.generation,h.quantity,h.slot}).second,Code::InvalidCheckpoint);
  Need(authenticatedOwnerReleases.size()<=128&&history.releaseWitnesses.size()<=128,Code::Capacity);std::vector<ownerrelease::Record> releases;std::set<Key> releaseQuotes;
  for(const auto& x:authenticatedOwnerReleases){Need(ownerrelease::Valid(x)&&x.receipt&&x.quote.context==source.context&&x.quote.incarnation==c.incarnation&&releaseQuotes.insert(x.quote.id).second,Code::WrongSource);
   const auto matches=[&](const auto& r){return OwnerReleaseWitnessMatches(history,r,x);};
   Need(std::any_of(history.records.begin(),history.records.end(),matches)||std::any_of(history.releaseWitnesses.begin(),history.releaseWitnesses.end(),matches),Code::InvalidCheckpoint);
   Need(x.receipt->worldRevision<=current.revisions.worldRevision&&x.receipt->marketRevision<=current.revisions.marketRevision,Code::WrongSource);if(x.receipt->custodyCommitted)releases.push_back(x);
  }
  std::sort(releases.begin(),releases.end(),[](const auto& a,const auto& b){return a.receipt->worldRevision<b.receipt->worldRevision;});
  Need(authenticatedClosures.size()<=4096,Code::Capacity);auto closures=std::vector<clientcustody::CompanyClosure>(authenticatedClosures.begin(),authenticatedClosures.end());
  std::sort(closures.begin(),closures.end(),[](const auto& a,const auto& b){return a.worldRevision!=b.worldRevision?a.worldRevision<b.worldRevision:a.event<b.event;});
  std::set<Key> closureEvents,closureIssuers;
  for(const auto& x:closures)Need(x.context==source.context&&x.incarnation==c.incarnation&&Nonzero(x.event)&&Nonzero(x.issuer)&&Nonzero(x.fingerprint)
    &&closureEvents.insert(x.event).second&&closureIssuers.insert(x.issuer).second&&companyclosure::Valid(x.fact)&&x.generation==x.fact.generation
    &&Id(x.worldRevision)&&Id(x.marketRevision)&&x.quantity<=x.fact.issued&&x.worldRevision<=current.revisions.worldRevision&&x.marketRevision<=current.revisions.marketRevision,Code::WrongSource);
  const auto applyClosure=[&](){Need(closureIndex<closures.size(),Code::UncheckpointedHostChange);const auto& x=closures[closureIndex++];auto found=holdings.find(x.issuer);
    if(x.merger){const auto& m=*x.merger;const auto& a=m.acquirer;
      Need(companyclosure::ExchangeRatio({x.fact,a,m.issuedAfter}).has_value()&&m.beforeQuantity<=m.afterQuantity&&m.afterQuantity<=m.issuedAfter
        &&m.afterQuantity-m.beforeQuantity<=m.issuedAfter-a.issued&&(!x.quantity?(!m.beforeQuantity&&!m.afterQuantity):true),Code::WrongSource);
      if(x.quantity){const auto input=gameplay::FreshIssuerInput(source.context.world,a.slot,a.generation);Need(input.has_value(),Code::WrongSource);
        const auto digest=Hash(*input);Key acquiring{};std::copy_n(digest.begin(),acquiring.size(),acquiring.begin());Need(Nonzero(acquiring)&&acquiring!=x.issuer,Code::WrongSource);
        auto& held=holdings[acquiring];Need(held.quantity==m.beforeQuantity&&(!held.quantity||(held.generation==a.generation&&held.slot==a.slot)),Code::PositionMismatch);
        held={a.generation,m.afterQuantity,a.slot};}
    }
    if(x.quantity){Need(found!=holdings.end()&&found->second.quantity==x.quantity&&found->second.generation==x.generation&&found->second.slot==x.fact.slot,Code::PositionMismatch);
      Need(revision<custody::Max,Code::Capacity);found->second.quantity=0;++revision;}
    else Need(found==holdings.end()||!found->second.quantity,Code::PositionMismatch);
  };
  const auto applyRelease=[&](){Need(releaseIndex<releases.size(),Code::UncheckpointedHostChange);const auto& x=releases[releaseIndex++];const auto found=holdings.find(x.quote.issuer);
   Need(!quoteIds.contains(x.quote.id)&&found!=holdings.end()&&found->second.generation==x.quote.generation&&found->second.slot==x.slot&&found->second.quantity==x.before,Code::PositionMismatch);
   Need(x.quote.playerRevision==revision&&revision<custody::Max&&x.receipt->playerRevision==revision+1&&x.receipt->playerQuantity==x.after,Code::UncheckpointedHostChange);found->second.quantity=x.after;++revision;
  };
  const auto& splits=current.splits;
  Need(splits.size()<=4096&&current.hasSplits==!splits.empty(),Code::UncheckpointedHostChange);
  for(std::size_t i=0;i<splits.size();++i){
   const auto& x=splits[i];
   Need(x.Valid()&&x.playerRevision<=current.revisions.playerRevision&&x.worldRevision<=current.revisions.worldRevision
       &&x.marketRevision<=current.revisions.marketRevision,Code::WrongSource);
   if(i)Need(x.playerRevision>splits[i-1].playerRevision&&x.worldRevision>=splits[i-1].worldRevision
       &&x.marketRevision>=splits[i-1].marketRevision&&x.day>=splits[i-1].day,Code::WrongSource);
  }
  std::size_t splitIndex=0;
  const auto nextEvent=[&](std::uint64_t limit){
   const auto missing=custody::Max+1;
   const auto close=closureIndex<closures.size()?closures[closureIndex].worldRevision:missing;
   const auto release=releaseIndex<releases.size()?releases[releaseIndex].receipt->worldRevision:missing;
   const auto split=splitIndex<splits.size()?splits[splitIndex].worldRevision:missing;
   const auto next=std::min({close,release,split});
   if(next>limit)return false;
   // Closure transactions dispose positions before scaling surviving issuers.
   if(next==release){Need(next!=close&&next!=split,Code::UncheckpointedHostChange);applyRelease();}
   else if(next==close)applyClosure();
   else{
    const auto& x=splits[splitIndex++];
    if(x.Swap()){
     auto& h=holdings[x.issuer];
     Need(x.playerRevision==revision+1&&h.quantity==x.before&&
          (!h.quantity||(h.generation==x.generation&&h.slot==x.swapSlot)),Code::PositionMismatch);
     h={x.generation,x.after,x.swapSlot};++revision;return true;
    }
    auto h=holdings.find(x.issuer);
    Need(x.playerRevision==revision+1&&h!=holdings.end()&&h->second.generation==x.generation
        &&h->second.quantity==x.before,Code::PositionMismatch);
    h->second.quantity=x.after;++revision;
   }
   return true;
  };
  const auto through=[&](std::uint64_t limit){while(nextEvent(limit)){}};
  for(std::size_t segment=0;segment<history.records.size();++segment){const auto& record=history.records[segment];const auto& o=record.observation;const auto& f=o.frontier;
   const auto fingerprint=clientcheckpointstore::FingerprintObservation(o);
   Need(Nonzero(record.receiptId)&&recordIds.insert(record.receiptId).second&&fingerprint&&*fingerprint==record.fingerprint&&clientcheckpointstore::ValidateObservation(o)&&record.schema==clientcheckpointstore::Schema(f)&&record.historicalFileGenerationOnly&&!record.nativeBytesArchived&&!record.nativeSaveCorrespondence&&!record.crashRecoveryComplete&&!record.serverWalletValidated&&!record.wholeActorReady&&Origin(o,leaf),Code::InvalidCheckpoint);
   if(segment==0)Need(!f.epoch,Code::InvalidCheckpoint);
   else{
    Need(f.epoch.has_value(),Code::InvalidCheckpoint);const auto& e=*f.epoch;const auto& parent=history.records[segment-1];const auto& anchor=e.anchor;
    const auto epochFingerprint=clientwallet::FingerprintEpoch(e);
    while(revision<anchor.playerRevision)Need(nextEvent(custody::Max),Code::UncheckpointedHostChange);
    recordedRevision=anchor.playerRevision;
    Need(epochFingerprint&&*epochFingerprint==e.fingerprint&&epochIds.insert(e.id).second&&e.depth==segment&&clientwallet::SameCharacter(e.character,f.character)
      &&anchor.receipt==parent.receiptId&&anchor.recordFingerprint==parent.fingerprint&&anchor.frontierFingerprint==parent.observation.frontier.fingerprint
      &&anchor.sourcePrivateFingerprint==parent.observation.privateReadback.fingerprint&&Nonzero(anchor.loadedPrivateFingerprint)
      &&anchor.nativeRow==parent.observation.pendingRow&&o.pendingRow.sequence>anchor.nativeRow.sequence&&anchor.ordinal==ordinal&&anchor.playerRevision==revision,Code::InvalidCheckpoint);
    Need(anchor.held==Held(holdings),Code::PositionMismatch);
    std::vector<clientwallet::CoveredJournal> prefix;for(const auto& [name,file]:expectedFiles){(void)name;prefix.push_back(file);}const auto inventory=clientwallet::FingerprintInventory(prefix);
    Need(inventory&&*inventory==e.inventoryFingerprint&&e.journalCount==prefix.size(),Code::JournalMismatch);
   }
   Need(f.trades.size()<=4096-ordinal,Code::Capacity);
   for(const auto& trade:f.trades){const auto& q=trade.quote;Need(!releaseQuotes.contains(q.id)&&quoteIds.insert(q.id).second&&receiptIndex<receipts.size(),Code::ReceiptMismatch);const auto& receipt=receipts[receiptIndex++];
    Need(receipt==trade.receipt,Code::ReceiptMismatch);through(q.worldRevision);Need(q.playerRevision==revision,Code::UncheckpointedHostChange);
    std::vector<clientjournal::Record> chain;chain.reserve(trade.journals.size());
    for(const auto& j:trade.journals){const auto name=Hex(q.id)+"-"+PhaseName(j.phase)+".nwe";const auto it=byName.find(name);
     Need(it!=byName.end()&&it->second->bytes.size()==j.byteCount&&Hash(it->second->bytes)==j.fingerprint&&expectedFiles.emplace(name,clientwallet::CoveredJournal{name,j.byteCount,j.fingerprint}).second,Code::JournalMismatch);
     std::optional<clientjournal::Record> decoded;
     if(f.epoch){const auto wrapped=clientwallet::DecodeEpochJournal(name,it->second->bytes);Need(wrapped&&wrapped->epoch==f.epoch->id&&wrapped->epochFingerprint==f.epoch->fingerprint,Code::JournalMismatch);decoded=wrapped->record;}
     else decoded=clientjournal::Decode(name,it->second->bytes);
     Need(decoded&&decoded->phase==j.phase&&decoded->quote==q&&decoded->host==o.context.host&&decoded->localCreation==o.context.localCreation&&decoded->localRequest==o.context.localRequest
       &&decoded->controller==static_cast<std::uint64_t>(o.context.controller)&&decoded->localFee==trade.localFee&&decoded->slot<custody::MaxIssuers,Code::JournalMismatch);
     chain.push_back(*decoded);
    }
    const auto validated=clientjournal::ValidateChain(chain);Need(validated.code==clientjournal::Code::TerminalObserved&&validated.terminal,Code::JournalMismatch);const auto& terminal=*validated.terminal;
    Need(terminal.receipt&&terminal.receipt->id==receipt.id&&terminal.receipt->outcome==receipt.outcome&&terminal.receipt->playerQuantity==receipt.playerQuantity&&terminal.receipt->playerRevision==receipt.playerRevision&&terminal.receipt->worldRevision==receipt.worldRevision&&terminal.receipt->marketRevision==receipt.marketRevision&&terminal.receipt->issuerRevision==receipt.issuerRevision,Code::ReceiptMismatch);
    through(receipt.worldRevision);auto& held=holdings[q.issuer];Need(!held.quantity||(held.generation==q.generation&&held.slot==terminal.slot),Code::IssuerMismatch);
    if(receipt.custodyCommitted){Need(revision<custody::Max&&receipt.playerRevision==revision+1,Code::ReceiptMismatch);
     if(q.side==custody::Side::Buy)Need(q.quantity<=custody::Max-held.quantity&&receipt.playerQuantity==held.quantity+q.quantity,Code::PositionMismatch);
     else Need(q.side==custody::Side::Sell&&q.quantity<=held.quantity&&receipt.playerQuantity==held.quantity-q.quantity,Code::PositionMismatch);
     held={q.generation,receipt.playerQuantity,static_cast<unsigned>(terminal.slot)};++revision;
    }else Need(receipt.playerRevision==revision&&receipt.playerQuantity==held.quantity,Code::UncheckpointedHostChange);
    recordedRevision=receipt.playerRevision;++ordinal;
   }
   Need(ordinal==f.ordinal&&ordinal==o.context.frontierOrdinal,Code::InvalidCheckpoint);
  }
  Need(receiptIndex==receipts.size()&&expectedFiles.size()==files.size()&&history.totalOrdinal==ordinal&&history.endPlayerRevision==recordedRevision,Code::JournalMismatch);
  std::vector<clientwallet::CoveredJournal> inventory;for(const auto& [name,file]:expectedFiles){(void)name;inventory.push_back(file);}Need(inventory==history.journals,Code::JournalMismatch);
  Need(std::vector<Key>(quoteIds.begin(),quoteIds.end())==history.coveredQuotes,Code::ReceiptMismatch);out.localJournalHistoryMatched=out.hostReceiptsMatched=true;
  Need(current.context==source.context&&current.revisions.incarnation==c.incarnation&&!current.walletValidated&&!current.nativeApplied&&!current.wholeActorReady,Code::WrongSource);
  through(current.revisions.worldRevision);Need(splitIndex==splits.size()&&closureIndex==closures.size()&&releaseIndex==releases.size()&&current.revisions.playerRevision==revision,Code::UncheckpointedHostChange);Need(current.positions.size()<=custody::MaxIssuers&&current.revisions.worldRevision<=custody::Max&&Id(current.revisions.marketRevision),Code::PositionMismatch);
  for(const auto& r:receipts)Need(current.revisions.worldRevision>=r.worldRevision&&current.revisions.marketRevision>=r.marketRevision,Code::UncheckpointedHostChange);
  std::set<Key> seen;for(const auto& p:current.positions){Need(Nonzero(p.issuer)&&Id(p.generation)&&Id(p.quantity)&&seen.insert(p.issuer).second,Code::PositionMismatch);const auto it=holdings.find(p.issuer);Need(it!=holdings.end()&&it->second.generation==p.generation&&it->second.quantity==p.quantity,Code::PositionMismatch);}
  std::set<Key> issuerIds;std::set<unsigned> marketSlots;for(const auto& m:market)Need(m.slot<custody::MaxIssuers&&Nonzero(m.issuer)&&Id(m.generation)&&issuerIds.insert(m.issuer).second&&marketSlots.insert(m.slot).second,Code::IssuerMismatch);
  const auto& native=Field(leaf.privateReadback,"company_ac");Need(native.array&&native.values.size()>=custody::MaxIssuers,Code::InvalidCheckpoint);std::vector<std::uint64_t> expected(native.values.size());std::set<unsigned> heldSlots;
  for(const auto& [issuer,h]:holdings)if(h.quantity){Need(seen.contains(issuer)&&h.slot<expected.size()&&heldSlots.insert(h.slot).second,Code::PositionMismatch);expected[h.slot]=h.quantity;Need(std::any_of(market.begin(),market.end(),[&](const auto& m){return m.slot==h.slot&&m.issuer==issuer&&m.generation==h.generation;}),Code::IssuerMismatch);}
  Need(clientcheckpoint::ValidShortPositions(leaf.privateReadback),Code::UnsupportedFinancialFamily);
    for(const auto* name:{"company_pending_shares","company_pending_own"})for(const auto& n:Field(leaf.privateReadback,name).values)Need(Quantity(n)==0,Code::UnsupportedFinancialFamily);
  for(std::size_t i=0;i<expected.size();++i){const auto quantity=Quantity(native.values[i]);Need(quantity<=expected[i],Code::PositionMismatch);if(quantity<expected[i]){const auto h=std::find_if(holdings.begin(),holdings.end(),[&](const auto& row){return row.second.quantity&&row.second.slot==i;});Need(h!=holdings.end(),Code::PositionMismatch);out.ownerReductions.push_back({static_cast<unsigned>(i),h->first,h->second.generation,expected[i],quantity});}}
  out.currentCustodyMatched=true;out.heldIssuerBindingsMatched=out.ownerReductions.empty();out.code=out.ownerReductions.empty()?Code::Matched:Code::OwnerDecreaseRequired;return out;
 }catch(Code code){out.code=code;return out;}catch(...){out.code=Code::Unavailable;return out;}
}
}
