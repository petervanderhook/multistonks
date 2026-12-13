#include "client-checkpoint-reconcile.hpp"
#include "private-short-positions.hpp"
#include <Windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <set>

namespace stonks::clientreconcile {
namespace {
using Key=custody::Key;using Phase=clientjournal::Phase;
void Need(bool v,Code c){if(!v)throw c;}
template<class T>bool Nonzero(const T& k){return std::any_of(k.begin(),k.end(),[](auto n){return n!=0;});}
bool Id(std::uint64_t n){return n&&n<=custody::Max;}
std::string Hex(const Key& k){constexpr char h[]="0123456789abcdef";std::string s;for(auto n:k){s+=h[n>>4];s+=h[n&15];}return s;}
const char* PhaseName(Phase p){switch(p){
#define P(n,s) case Phase::n:return s
 P(Prepared,"prepared");P(Reserved,"reserved");P(Accepting,"accepting");P(Rejecting,"rejecting");
 P(FsaPrepared,"fsa-prepared");P(FsaApplied,"fsa-applied");P(Applied,"applied");P(Refunded,"refunded");
#undef P
 }throw Code::JournalMismatch;}
custody::Digest Hash(std::string_view bytes){Need(!bytes.empty()&&bytes.size()<=8192,Code::JournalMismatch);custody::Digest d{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),d.data(),static_cast<ULONG>(d.size()))>=0,Code::Unavailable);return d;}
const clientcheckpoint::Field& Field(const clientcheckpoint::PrivateReadback& p,const char* name){const auto i=std::find_if(p.fields.begin(),p.fields.end(),[&](const auto& f){return f.name==name;});Need(i!=p.fields.end(),Code::InvalidCheckpoint);return *i;}
std::uint64_t Quantity(const clientcheckpoint::Number& n){const auto value=std::bit_cast<double>(n.bits);Need((n.kind==0||n.kind==7||n.kind==10)&&std::isfinite(value)&&value>=0&&value<=static_cast<double>(custody::Max)&&std::floor(value)==value,Code::PositionMismatch);return static_cast<std::uint64_t>(value);}
struct Holding {std::uint64_t generation=0,quantity=0;unsigned slot=0;};
}
Result Compare(const clientcheckpoint::Observation& o,const Source& source,
    std::span<const JournalFile> files,std::span<const custody::Receipt> receipts,
    const clientcustody::Status& current,std::span<const MarketIssuer> market)noexcept{
 Result out;try{
    const auto binding=clientcheckpoint::Bind(o.frontier,o.context.edition);
    const auto fingerprint=clientcheckpoint::Fingerprint(o.privateReadback.fields);
    const auto& facts=o.boundaries;
    Need(binding&&*binding==o.context&&fingerprint&&*fingerprint==o.privateReadback.fingerprint
        &&o.historicalFileGenerationOnly&&!o.nativeSaveCorrespondence&&!o.crashRecoveryComplete&&!o.serverWalletValidated&&!o.wholeActorReady
        &&o.files.fileSetGenerationsMatched&&o.files.nativeRowWitnessBound
        &&o.files.code==savewitness::Code::FileGenerationMatched&&!o.files.reloadProven&&!o.files.checkpointProven&&!o.files.ready
        &&facts.armed&&facts.saveEntered&&facts.saveReturned&&facts.rowBound&&facts.serializationBound&&facts.worldJobBound
        &&facts.worldHandlerReturned&&facts.commitReturned&&facts.indexJobBound&&facts.indexHandlerReturned&&facts.indexQueueIdle
        &&!facts.failed&&facts.failure==savewitness::Code::Accepted,Code::InvalidCheckpoint);
    const auto& c=o.context;
    Need(source.context==custody::Context{c.world,c.session,c.player}&&source.host==c.host
        &&source.incarnation==c.incarnation&&source.configurationRevision==c.configurationRevision
        &&source.creationEpoch==c.creationEpoch&&Id(source.connectionGeneration),Code::WrongSource);
    Need(files.size()<=MaxJournalFiles&&market.size()<=custody::MaxIssuers,Code::Capacity);
    Need(receipts.size()==o.frontier.trades.size(),Code::ReceiptMismatch);
    std::map<std::string,const JournalFile*,std::less<>> byName;std::size_t bytes=0,expectedFiles=0;
    for(const auto& f:files){Need(f.bytes.size()<=8192&&f.bytes.size()<=MaxJournalBytes-bytes,Code::Capacity);bytes+=f.bytes.size();Need(byName.emplace(f.basename,&f).second,Code::JournalMismatch);}
    std::map<Key,Holding> holdings;std::map<unsigned,Key> occupiedSlots;std::uint64_t playerRevision=0;
    for(const auto& h:o.frontier.opening)
        Need(holdings.emplace(h.issuer,Holding{h.generation,h.quantity,h.slot}).second,Code::InvalidCheckpoint);
    for(std::size_t i=0;i<o.frontier.trades.size();++i){const auto& trade=o.frontier.trades[i];const auto& q=trade.quote;const auto& receipt=receipts[i];
        Need(receipt==trade.receipt,Code::ReceiptMismatch);
        Need(q.playerRevision==playerRevision,Code::UncheckpointedHostChange);
        std::vector<clientjournal::Record> chain;chain.reserve(trade.journals.size());
        for(const auto& j:trade.journals){++expectedFiles;const auto name=Hex(q.id)+"-"+PhaseName(j.phase)+".nwe";const auto it=byName.find(name);
            Need(it!=byName.end()&&it->second->bytes.size()==j.byteCount&&Hash(it->second->bytes)==j.fingerprint,Code::JournalMismatch);
            const auto decoded=clientjournal::Decode(name,it->second->bytes);Need(decoded&&decoded->phase==j.phase&&decoded->quote==q
                &&decoded->host==c.host&&decoded->localCreation==c.localCreation&&decoded->localRequest==c.localRequest
                &&decoded->controller==static_cast<std::uint64_t>(c.controller)&&decoded->localFee==trade.localFee,Code::JournalMismatch);
            chain.push_back(*decoded);
        }
        const auto validated=clientjournal::ValidateChain(chain);Need(validated.code==clientjournal::Code::TerminalObserved&&validated.terminal,Code::JournalMismatch);
        const auto& terminal=*validated.terminal;Need(terminal.receipt&&terminal.receipt->id==receipt.id&&terminal.receipt->outcome==receipt.outcome
            &&terminal.receipt->playerQuantity==receipt.playerQuantity&&terminal.receipt->playerRevision==receipt.playerRevision
            &&terminal.receipt->worldRevision==receipt.worldRevision&&terminal.receipt->marketRevision==receipt.marketRevision
            &&terminal.receipt->issuerRevision==receipt.issuerRevision,Code::ReceiptMismatch);
        auto& held=holdings[q.issuer];Need(!held.quantity||held.generation==q.generation,Code::IssuerMismatch);
        Need(!held.quantity||held.slot==terminal.slot,Code::IssuerMismatch);
        if(receipt.custodyCommitted){Need(playerRevision<custody::Max&&receipt.playerRevision==playerRevision+1,Code::ReceiptMismatch);
            if(q.side==custody::Side::Buy){Need(q.quantity<=custody::Max-held.quantity&&receipt.playerQuantity==held.quantity+q.quantity,Code::PositionMismatch);}
            else Need(q.side==custody::Side::Sell&&q.quantity<=held.quantity&&receipt.playerQuantity==held.quantity-q.quantity,Code::PositionMismatch);
            held={q.generation,receipt.playerQuantity,static_cast<unsigned>(terminal.slot)};++playerRevision;
        }else Need(receipt.playerRevision==playerRevision&&receipt.playerQuantity==held.quantity,Code::UncheckpointedHostChange);
    }
    Need(expectedFiles==files.size(),Code::JournalMismatch);out.localJournalHistoryMatched=out.hostReceiptsMatched=true;
    Need(current.context==source.context&&current.revisions.incarnation==c.incarnation&&!current.walletValidated&&!current.nativeApplied&&!current.wholeActorReady,Code::WrongSource);
    Need(current.revisions.playerRevision==playerRevision,Code::UncheckpointedHostChange);
    Need(current.positions.size()<=custody::MaxIssuers&&current.revisions.worldRevision<=custody::Max&&Id(current.revisions.marketRevision),Code::PositionMismatch);
    for(const auto& r:receipts)Need(current.revisions.worldRevision>=r.worldRevision&&current.revisions.marketRevision>=r.marketRevision,Code::UncheckpointedHostChange);
    std::set<Key> seen;for(const auto& p:current.positions){Need(Nonzero(p.issuer)&&Id(p.generation)&&Id(p.quantity)&&seen.insert(p.issuer).second,Code::PositionMismatch);
        const auto it=holdings.find(p.issuer);Need(it!=holdings.end()&&it->second.generation==p.generation&&it->second.quantity==p.quantity,Code::PositionMismatch);}
    std::set<Key> marketIds;std::set<unsigned> marketSlots;
    for(const auto& m:market)Need(m.slot<custody::MaxIssuers&&Nonzero(m.issuer)&&Id(m.generation)&&marketIds.insert(m.issuer).second&&marketSlots.insert(m.slot).second,Code::IssuerMismatch);
    const auto& native=Field(o.privateReadback,"company_ac");Need(native.array&&native.values.size()>=custody::MaxIssuers,Code::InvalidCheckpoint);
    std::vector<std::uint64_t> expected(native.values.size());
    for(const auto& [issuer,h]:holdings)if(h.quantity){Need(seen.contains(issuer)&&h.slot<expected.size()&&occupiedSlots.emplace(h.slot,issuer).second,Code::PositionMismatch);expected[h.slot]=h.quantity;
        Need(std::any_of(market.begin(),market.end(),[&](const auto& m){return m.slot==h.slot&&m.issuer==issuer&&m.generation==h.generation;}),Code::IssuerMismatch);}
    for(std::size_t i=0;i<expected.size();++i)Need(Quantity(native.values[i])==expected[i],Code::PositionMismatch);
    Need(clientcheckpoint::ValidShortPositions(o.privateReadback),Code::UnsupportedFinancialFamily);
    for(const auto* name:{"company_pending_shares","company_pending_own"})for(const auto& n:Field(o.privateReadback,name).values)Need(Quantity(n)==0,Code::UnsupportedFinancialFamily);
    out.currentCustodyMatched=out.heldIssuerBindingsMatched=true;out.code=Code::Matched;return out;
 }catch(Code code){out.code=code;return out;}catch(...){out.code=Code::Unavailable;return out;}
}
const char* Name(Code c)noexcept{switch(c){
#define C(n) case Code::n:return #n
 C(Matched);C(InvalidCheckpoint);C(WrongSource);C(JournalMismatch);C(ReceiptMismatch);C(UncheckpointedHostChange);C(PositionMismatch);C(IssuerMismatch);C(UnsupportedFinancialFamily);C(OwnerDecreaseRequired);C(Capacity);C(Unavailable);
#undef C
 }return "Unavailable";}
}
