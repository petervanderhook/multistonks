#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <bcrypt.h>
#include "client-checkpoint-store.hpp"
#include "../client-character/private-short-positions.hpp"
#include "../gameplay/fresh-issuer-input.hpp"
#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <type_traits>

namespace stonks::clientcheckpointstore {
namespace {
using Observation=clientcheckpoint::Observation;
constexpr std::size_t MaxPayload=4*1024*1024,MaxRecords=4096,MaxTotalBytes=256*1024*1024;
constexpr auto MaxId=hostopening::MaxExactId;
struct Invalid{};void Require(bool b){if(!b)throw Invalid{};}
template<class T>bool Nonzero(const T& k){return std::any_of(k.begin(),k.end(),[](auto n){return n!=0;});}
Digest Hash(std::string_view b){Require(b.size()<=MaxPayload);Digest d{};if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(b.data())),static_cast<ULONG>(b.size()),d.data(),static_cast<ULONG>(d.size()))<0)throw std::runtime_error("Checkpoint metadata hash unavailable");return d;}
Key NewReceipt(){Key k{};if(BCryptGenRandom(nullptr,k.data(),static_cast<ULONG>(k.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0||!Nonzero(k))throw std::runtime_error("Checkpoint metadata receipt unavailable");return k;}
bool Utf8(std::string_view s,std::size_t max){return s.size()<=max&&s.find('\0')==s.npos&&(s.empty()||MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0)>0);}
bool Sequence(std::string_view s,std::uint64_t expected){if(s.empty()||s.size()>40)return false;const auto dot=s.find('.');const auto whole=s.substr(0,dot);std::uint64_t n=0;const auto p=std::from_chars(whole.data(),whole.data()+whole.size(),n);if(whole.empty()||(whole.size()>1&&whole.front()=='0')||p.ec!=std::errc{}||p.ptr!=whole.data()+whole.size()||n!=expected)return false;if(dot==s.npos)return true;const auto fraction=s.substr(dot+1);return !fraction.empty()&&std::all_of(fraction.begin(),fraction.end(),[](char c){return c=='0';});}
struct Writer {
 std::string bytes="CCKS1";
 template<class T>void N(T& v){if constexpr(std::is_signed_v<T>)Require(v>=0);const auto n=static_cast<std::uint64_t>(v);Require(bytes.size()+8<=MaxPayload);for(unsigned i=0;i<8;++i)bytes+=static_cast<char>(n>>(i*8));}
 void B(bool& v){std::uint64_t n=v?1:0;N(n);}
 void D(double& v){auto n=std::bit_cast<std::uint64_t>(v);N(n);}
 template<class T>void F(T& a){Require(bytes.size()+a.size()<=MaxPayload);bytes.append(reinterpret_cast<const char*>(a.data()),a.size());}
 void S(std::string& s){Require(Utf8(s,2048));auto n=s.size();N(n);Require(bytes.size()+n<=MaxPayload);bytes+=s;}
 template<class T,class Fn>void V(std::vector<T>& v,std::size_t max,Fn fn){Require(v.size()<=max);auto n=v.size();N(n);for(auto& e:v)fn(*this,e);}
};
struct Reader {
 std::string_view bytes;std::size_t pos=5;
 template<class T>void N(T& v){Require(pos<=bytes.size()&&bytes.size()-pos>=8);std::uint64_t n=0;for(unsigned i=0;i<8;++i)n|=static_cast<std::uint64_t>(static_cast<unsigned char>(bytes[pos++]))<<(i*8);
  if constexpr(std::is_enum_v<T>)Require(n<=static_cast<std::uint64_t>(std::numeric_limits<std::underlying_type_t<T>>::max()));else Require(n<=static_cast<std::uint64_t>(std::numeric_limits<T>::max()));v=static_cast<T>(n);}
 void B(bool& v){std::uint64_t n=0;N(n);Require(n<=1);v=n==1;}
 void D(double& v){std::uint64_t n=0;N(n);v=std::bit_cast<double>(n);}
 template<class T>void F(T& a){Require(pos<=bytes.size()&&a.size()<=bytes.size()-pos);std::memcpy(a.data(),bytes.data()+pos,a.size());pos+=a.size();}
 void S(std::string& s){std::uint64_t n=0;N(n);Require(n<=2048&&pos<=bytes.size()&&n<=bytes.size()-pos);s=std::string(bytes.substr(pos,static_cast<std::size_t>(n)));pos+=static_cast<std::size_t>(n);Require(Utf8(s,2048));}
 template<class T,class Fn>void V(std::vector<T>& v,std::size_t max,Fn fn){std::uint64_t n=0;N(n);Require(n<=max);v.resize(static_cast<std::size_t>(n));for(auto& e:v)fn(*this,e);}
};
template<class A>void Context(A& a,clientcheckpoint::Context& c){a.F(c.world);a.F(c.session);a.F(c.player);a.F(c.host);a.F(c.localCreation);a.F(c.localSession);a.F(c.localCreator);a.N(c.incarnation);a.N(c.configurationRevision);a.N(c.creationEpoch);a.N(c.connectionGeneration);a.N(c.localRequest);a.N(c.frontierOrdinal);a.F(c.frontierFingerprint);a.N(c.controller);a.S(c.slot);a.N(c.edition);}
template<class A>void Creation(A& a,creation::Record& r){auto& c=r.context;a.N(c.mappingRevision);a.F(c.session);a.F(c.host);a.N(c.requestId);a.S(c.slotKey);a.S(c.playerName);a.S(c.gameName);a.N(c.requestedDifficulty);a.N(c.cashPreset);a.N(c.companyCount);a.N(c.dividendsOption);a.N(c.luckOption);a.N(c.playerLimit);a.D(c.clockRate);a.D(c.startingCash);for(auto& n:c.nativeRules)a.N(n);a.F(r.worldId);a.N(r.phase);a.B(r.nativeAssigned);}
template<class A>void Quote(A& a,custody::Quote& q){a.F(q.context.world);a.F(q.context.session);a.F(q.context.player);a.F(q.id);a.F(q.issuer);a.F(q.nativeInputFingerprint);a.N(q.incarnation);a.N(q.generation);a.N(q.playerRevision);a.N(q.worldRevision);a.N(q.marketRevision);a.N(q.issuerRevision);a.N(q.quantity);a.N(q.gross);a.N(q.fee);a.N(q.issuedAtMs);a.N(q.expiresAtMs);a.N(q.side);}
template<class A>void Receipt(A& a,custody::Receipt& r){a.F(r.id);a.F(r.world);a.F(r.player);a.F(r.quote);a.F(r.issuer);a.N(r.incarnation);a.N(r.generation);a.N(r.quantity);a.N(r.gross);a.N(r.fee);a.N(r.playerQuantity);a.N(r.playerRevision);a.N(r.worldRevision);a.N(r.marketRevision);a.N(r.issuerRevision);a.N(r.side);a.N(r.outcome);a.B(r.custodyCommitted);a.B(r.walletValidated);a.B(r.nativeApplied);a.B(r.wholeActorReady);}
template<class A>void Trade(A& a,clientwallet::CompletedTrade& t){Quote(a,t.quote);Receipt(a,t.receipt);a.N(t.localFee);a.N(t.result);a.V(t.journals,6,[](auto& x,auto& j){x.N(j.phase);x.N(j.byteCount);x.F(j.fingerprint);});}
template<class A>void Frontier(A& a,clientwallet::CompletedFrontier& f){auto& n=f.character;auto& c=n.affinity;a.F(c.session);a.F(c.remoteWorld);a.F(c.player);a.F(c.remoteHost);a.N(c.configurationRevision);a.N(c.creationEpoch);a.N(c.incarnation);a.N(c.connectionGeneration);a.N(c.playerLimit);Creation(a,n.localCreation);a.N(n.controller);a.B(n.nativeCharacterPresent);a.B(n.nativeSaveListed);a.B(n.serverActorReady);a.B(n.serverFinancialAuthority);a.N(f.ordinal);a.F(f.fingerprint);a.V(f.trades,4096,[](auto& x,auto& t){Trade(x,t);});a.B(f.nativeSaveCorrespondence);a.B(f.crashRecoveryComplete);a.B(f.serverWalletValidated);a.B(f.wholeActorReady);}
template<class A>void Private(A& a,clientcheckpoint::PrivateReadback& p){a.V(p.fields,21,[](auto& x,auto& f){x.S(f.name);x.B(f.array);x.V(f.values,256,[](auto& y,auto& n){y.N(n.kind);y.N(n.bits);});});a.F(p.fingerprint);}
template<class A>void Row(A& a,worldwitness::IndexRow& r){a.S(r.slot);a.S(r.prefix);a.S(r.relativeMainPath);a.N(r.index);a.N(r.sequence);}
template<class A>void Commit(A& a,worldwitness::CommitIndex& c){a.N(c.worldJobId);a.N(c.indexJobId);a.N(c.commitEntryRva);a.N(c.commitCallerReturnRva);a.N(c.indexCallerReturnRva);Row(a,c.pendingBeforeCommit);a.S(c.committedBeforeIndex.sectionKey);a.S(c.committedBeforeIndex.sequenceKey);a.S(c.committedBeforeIndex.rawSequenceValue);}
template<class A>void Files(A& a,worldwitness::Result& r){a.N(r.code);a.F(r.ticket.generation);a.N(r.worldJobId);a.N(r.indexJobId);for(auto* f:{&r.main,&r.settings,&r.index}){a.N(f->byteCount);a.F(f->expectedSha256);}a.B(r.nativeRowWitnessBound);a.B(r.fileSetGenerationsMatched);a.B(r.diskIndexRowDecoded);a.B(r.reloadProven);a.B(r.checkpointProven);a.B(r.ready);}
template<class A>void Facts(A& a,clientcheckpoint::Facts& f){a.B(f.armed);a.B(f.saveEntered);a.B(f.saveReturned);a.B(f.rowBound);a.B(f.serializationBound);a.B(f.worldJobBound);a.B(f.worldHandlerReturned);a.B(f.commitReturned);a.B(f.indexJobBound);a.B(f.indexHandlerReturned);a.B(f.indexQueueIdle);a.N(f.saveCallerReturnRva);a.N(f.prebufferCallerReturnRva);a.N(f.serializedCallerReturnRva);a.B(f.failed);a.N(f.failure);}
template<class A>void Payload(A& a,Observation& o,bool v2){std::uint64_t schema=v2?2:1;a.N(schema);Require(schema==(v2?2u:1u));Context(a,o.context);Frontier(a,o.frontier);if(v2){if constexpr(std::is_same_v<A,Writer>){Require(o.frontier.epoch.has_value());const auto blob=clientwallet::EncodeEpoch(*o.frontier.epoch);Require(blob.has_value());auto n=blob->size();a.N(n);Require(a.bytes.size()+n<=MaxPayload);a.bytes+=*blob;a.F(o.frontier.epoch->fingerprint);}else{std::uint64_t n=0;a.N(n);Require(n<=65536&&a.pos<=a.bytes.size()&&n<=a.bytes.size()-a.pos);auto epoch=clientwallet::DecodeEpoch(a.bytes.substr(a.pos,static_cast<std::size_t>(n)));Require(epoch.has_value());a.pos+=static_cast<std::size_t>(n);Digest hash{};a.F(hash);Require(hash==epoch->fingerprint);o.frontier.epoch=std::move(*epoch);}}Private(a,o.privateReadback);a.F(o.ticket.generation);Row(a,o.pendingRow);Commit(a,o.commit);Files(a,o.files);Facts(a,o.boundaries);a.B(o.historicalFileGenerationOnly);a.B(o.nativeSaveCorrespondence);a.B(o.crashRecoveryComplete);a.B(o.serverWalletValidated);a.B(o.wholeActorReady);}

// Exact NCWF1 serializer used by the actual wallet, independently reproduced
// here so disk records cannot substitute content under a frontier fingerprint.
void U(std::string& b,std::uint64_t n){for(unsigned i=0;i<8;++i)b+=static_cast<char>(n>>(i*8));}
template<class T>void Fixed(std::string& b,const T& k){b.append(reinterpret_cast<const char*>(k.data()),k.size());}
void Text(std::string& b,std::string_view s){Require(Utf8(s,1024));U(b,s.size());b+=s;}
Digest Step(const Digest& previous,const clientcharacter::LocalCharacter& character,const clientwallet::CompletedTrade& t,std::uint64_t ordinal){std::string b="NCWF1";Fixed(b,previous);U(b,ordinal);const auto& a=character.affinity;Fixed(b,a.remoteWorld);Fixed(b,a.session);Fixed(b,a.player);Fixed(b,a.remoteHost);for(auto n:{a.configurationRevision,a.creationEpoch,a.incarnation,a.connectionGeneration})U(b,n);U(b,a.playerLimit);U(b,static_cast<std::uint64_t>(character.controller));Fixed(b,character.localCreation.worldId);const auto& c=character.localCreation.context;Fixed(b,c.session);Fixed(b,c.host);U(b,c.requestId);Text(b,c.slotKey);Text(b,c.playerName);Text(b,c.gameName);U(b,c.mappingRevision);for(auto n:{c.requestedDifficulty,c.cashPreset,c.companyCount,c.dividendsOption,c.luckOption,c.playerLimit})U(b,n);U(b,std::bit_cast<std::uint64_t>(c.clockRate));U(b,std::bit_cast<std::uint64_t>(c.startingCash));for(auto n:c.nativeRules)U(b,n);U(b,static_cast<unsigned>(character.localCreation.phase));U(b,character.localCreation.nativeAssigned?1:0);
 const auto& q=t.quote;Fixed(b,q.context.world);Fixed(b,q.context.session);Fixed(b,q.context.player);Fixed(b,q.id);Fixed(b,q.issuer);Fixed(b,q.nativeInputFingerprint);for(auto n:{q.incarnation,q.generation,q.playerRevision,q.worldRevision,q.marketRevision,q.issuerRevision,q.quantity,q.gross,q.fee,q.issuedAtMs,q.expiresAtMs})U(b,n);U(b,static_cast<unsigned>(q.side));const auto& r=t.receipt;Fixed(b,r.id);Fixed(b,r.world);Fixed(b,r.player);Fixed(b,r.quote);Fixed(b,r.issuer);for(auto n:{r.incarnation,r.generation,r.quantity,r.gross,r.fee,r.playerQuantity,r.playerRevision,r.worldRevision,r.marketRevision,r.issuerRevision})U(b,n);U(b,static_cast<unsigned>(r.side));U(b,static_cast<unsigned>(r.outcome));U(b,r.custodyCommitted?1:0);U(b,r.walletValidated?1:0);U(b,r.nativeApplied?1:0);U(b,r.wholeActorReady?1:0);U(b,t.localFee);U(b,static_cast<unsigned>(t.result));U(b,t.journals.size());for(const auto& j:t.journals){U(b,static_cast<unsigned>(j.phase));U(b,j.byteCount);Fixed(b,j.fingerprint);}return Hash(b);}
Digest Prefix(const clientwallet::CompletedFrontier& f,std::size_t count){const auto base=f.epoch?f.epoch->anchor.ordinal:0;Require(count>=base&&count-base<=f.trades.size()&&count<=4096);Digest d=f.epoch?f.epoch->fingerprint:Digest{};for(std::size_t i=0;i<count-base;++i){if(f.epoch){const auto next=clientwallet::EpochStep(*f.epoch,d,Step({},f.character,f.trades[i],i+1),i+1);Require(next.has_value());d=*next;}else d=Step(d,f.character,f.trades[i],i+1);}if(!f.epoch&&count==0){const auto initial=clientwallet::InitialFrontier(f.character);Require(initial.has_value());return *initial;}return d;}
void Validate(const Observation& o){
 if(!o.frontier.opening.empty()){
  Require(!o.frontier.epoch&&o.frontier.opening.size()<=custody::MaxIssuers);
  unsigned next=0;
  for(const auto& h:o.frontier.opening){
   Require(h.slot>=next&&h.slot<custody::MaxIssuers&&h.quantity&&h.quantity<=MaxId);
   const auto input=gameplay::FreshIssuerInput(o.context.world,h.slot,h.generation);
   Require(input.has_value());const auto id=Hash(*input);
   Require(std::equal(h.issuer.begin(),h.issuer.end(),id.begin()));next=h.slot+1;
  }
 }
 Require(o.historicalFileGenerationOnly&&!o.nativeSaveCorrespondence&&!o.crashRecoveryComplete&&!o.serverWalletValidated&&!o.wholeActorReady);const auto bound=clientcheckpoint::Bind(o.frontier,o.context.edition);Require(bound&&*bound==o.context&&Prefix(o.frontier,static_cast<std::size_t>(o.frontier.ordinal))==o.context.frontierFingerprint);const auto privateHash=clientcheckpoint::Fingerprint(o.privateReadback.fields);Require(privateHash&&*privateHash==o.privateReadback.fingerprint);
 const auto& c=o.context;const auto& r=o.pendingRow;const auto& k=o.commit;const auto& w=o.files;const auto pins=checkpoint::NativePins(c.edition);Require(pins.has_value());Require(Nonzero(o.ticket.generation)&&o.ticket==w.ticket&&r.slot==c.slot&&(r.prefix=="auto"||r.prefix=="manual"||r.prefix=="quick")&&r.index<=MaxId&&r.sequence<=MaxId);const auto stem=r.prefix+"_"+std::to_string(r.index);Require(r.relativeMainPath==c.slot+"/"+stem+".save"&&r.relativeMainPath.size()<=240);
 Require(k.pendingBeforeCommit==r&&k.worldJobId<=MaxId&&k.indexJobId<=MaxId&&k.worldJobId!=k.indexJobId&&k.worldJobId==w.worldJobId&&k.indexJobId==w.indexJobId);Require(k.commitEntryRva==pins->worldCommitEntry&&k.commitCallerReturnRva==pins->worldCommitReturn&&k.indexCallerReturnRva==pins->indexFromCommitReturn);Require(k.committedBeforeIndex.sectionKey==r.slot&&k.committedBeforeIndex.sequenceKey==stem+"_seq"&&Sequence(k.committedBeforeIndex.rawSequenceValue,r.sequence));
 Require(w.code==savewitness::Code::FileGenerationMatched&&w.nativeRowWitnessBound&&w.fileSetGenerationsMatched&&!w.diskIndexRowDecoded&&!w.reloadProven&&!w.checkpointProven&&!w.ready);for(const auto* f:{&w.main,&w.settings,&w.index})Require(f->byteCount&&f->byteCount<=savewitness::MaxPayload&&Nonzero(f->expectedSha256));const auto& f=o.boundaries;Require(f.armed&&f.saveEntered&&f.saveReturned&&f.rowBound&&f.serializationBound&&f.worldJobBound&&f.worldHandlerReturned&&f.commitReturned&&f.indexJobBound&&f.indexHandlerReturned&&f.indexQueueIdle&&!f.failed&&f.failure==savewitness::Code::Accepted);Require(f.saveCallerReturnRva&&f.saveCallerReturnRva<=MaxId&&f.saveCallerReturnRva!=pins->creationSaveReturn&&f.prebufferCallerReturnRva==(c.edition==hostopening::Edition::Gog?0xcf0b9a:0xcf081a)&&f.serializedCallerReturnRva==pins->worldGroupEndReturn);
 const auto& local=o.frontier.character.localCreation.context;Require(local.nativeRules.size()==14&&local.requestId<=MaxId&&std::isfinite(local.clockRate)&&std::isfinite(local.startingCash));
 for(const auto& t:o.frontier.trades){const auto& q=t.quote;const auto& receipt=t.receipt;Require(Nonzero(receipt.id)&&(q.side==custody::Side::Buy||q.side==custody::Side::Sell)&&q.generation&&q.quantity&&q.gross&&q.fee==0&&q.issuedAtMs<=q.expiresAtMs&&static_cast<unsigned>(receipt.outcome)<=static_cast<unsigned>(custody::Outcome::Cancelled));for(auto n:{q.incarnation,q.generation,q.playerRevision,q.worldRevision,q.marketRevision,q.issuerRevision,q.quantity,q.gross,q.fee,q.issuedAtMs,q.expiresAtMs,receipt.incarnation,receipt.generation,receipt.quantity,receipt.gross,receipt.fee,receipt.playerQuantity,receipt.playerRevision,receipt.worldRevision,receipt.marketRevision,receipt.issuerRevision,t.localFee})Require(n<=MaxId);}
}
template<class A>void Opening(A& a,clientwallet::CompletedFrontier& f){
 a.V(f.opening,custody::MaxIssuers,[](auto& archive,auto& h){
  archive.F(h.issuer);archive.N(h.generation);archive.N(h.quantity);archive.N(h.slot);
 });
 Require(!f.opening.empty());
}
std::string Encode(const Observation& o){
 Validate(o);auto copy=o;Writer a;const auto version=Schema(o.frontier);
 if(version==2)a.bytes="CCKS2";
 if(version==3)a.bytes="CCKS3";
 Payload(a,copy,version==2);
 if(version==3)Opening(a,copy.frontier);
 Require(a.bytes.size()<=MaxPayload);return a.bytes;
}
Observation Decode(std::string_view bytes){
 Require(bytes.size()>=13&&bytes.size()<=MaxPayload&&(bytes.starts_with("CCKS1")||bytes.starts_with("CCKS2")||bytes.starts_with("CCKS3")));
 Reader a{bytes};Observation o;Payload(a,o,bytes.starts_with("CCKS2"));
 if(bytes.starts_with("CCKS3"))Opening(a,o.frontier);
 Require(a.pos==bytes.size());Validate(o);Require(Encode(o)==bytes);return o;
}
std::string Origin(const Observation& o){Writer a;a.bytes="CCKO1";auto c=o.context;a.F(c.world);a.F(c.player);a.F(c.host);a.F(c.localCreation);a.F(c.localSession);a.F(c.localCreator);a.N(c.incarnation);a.N(c.configurationRevision);a.N(c.creationEpoch);a.N(c.localRequest);a.S(c.slot);a.N(c.edition);auto local=o.frontier.character.localCreation;Creation(a,local);return a.bytes;}
}
bool ValidateObservation(const Observation& o)noexcept{try{(void)Encode(o);return true;}catch(...){return false;}}
std::optional<Digest> FingerprintObservation(const Observation& o)noexcept{try{return Hash(Encode(o));}catch(...){return {};}}
}

namespace stonks::clientcheckpointstore {
namespace {
struct sqlite3;struct sqlite3_stmt;struct DbError {int code;};
Code Failure(int c){return (c&255)==5||(c&255)==6?Code::Busy:Code::StorageFailure;}
struct Api {
    HMODULE module=nullptr;
    int (*open)(const char*,sqlite3**,int,const char*)=nullptr;int (*close)(sqlite3*)=nullptr;
    int (*exec)(sqlite3*,const char*,int (*)(void*,int,char**,char**),void*,char**)=nullptr;
    int (*prepare)(sqlite3*,const char*,int,sqlite3_stmt**,const char**)=nullptr;int (*step)(sqlite3_stmt*)=nullptr;int (*finalize)(sqlite3_stmt*)=nullptr;
    int (*bindBlob)(sqlite3_stmt*,int,const void*,int,void (*)(void*))=nullptr;int (*bindInt)(sqlite3_stmt*,int,std::int64_t)=nullptr;
    const void* (*columnBlob)(sqlite3_stmt*,int)=nullptr;int (*columnBytes)(sqlite3_stmt*,int)=nullptr;int (*columnType)(sqlite3_stmt*,int)=nullptr;
    std::int64_t (*columnInt)(sqlite3_stmt*,int)=nullptr;int (*busyTimeout)(sqlite3*,int)=nullptr;int (*limit)(sqlite3*,int,int)=nullptr;
    template<class T>void Load(T& p,const char* n){p=reinterpret_cast<T>(GetProcAddress(module,n));if(!p)throw std::runtime_error("System SQLite API unavailable");}
    Api(){module=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!module)throw std::runtime_error("System SQLite unavailable");
        try{Load(open,"sqlite3_open_v2");Load(close,"sqlite3_close_v2");Load(exec,"sqlite3_exec");Load(prepare,"sqlite3_prepare_v2");Load(step,"sqlite3_step");Load(finalize,"sqlite3_finalize");
            Load(bindBlob,"sqlite3_bind_blob");Load(bindInt,"sqlite3_bind_int64");Load(columnBlob,"sqlite3_column_blob");Load(columnBytes,"sqlite3_column_bytes");Load(columnType,"sqlite3_column_type");
            Load(columnInt,"sqlite3_column_int64");Load(busyTimeout,"sqlite3_busy_timeout");Load(limit,"sqlite3_limit");}catch(...){FreeLibrary(module);module=nullptr;throw;}}
    ~Api(){if(module)FreeLibrary(module);}
};
struct Statement {
    Api& api;sqlite3_stmt* value=nullptr;
    Statement(Api& a,sqlite3* d,const char* sql):api(a){int r=api.prepare(d,sql,-1,&value,nullptr);if(r){if(value)api.finalize(value);throw DbError{r};}}
    ~Statement(){if(value)api.finalize(value);}
    void Blob(int n,std::string_view b){int r=api.bindBlob(value,n,b.data(),static_cast<int>(b.size()),reinterpret_cast<void (*)(void*)>(static_cast<std::intptr_t>(-1)));if(r)throw DbError{r};}
    template<class T>void Fixed(int n,const T& a){Blob(n,{reinterpret_cast<const char*>(a.data()),a.size()});}
    void Integer(int n,std::uint64_t v){Require(v<=MaxId);int r=api.bindInt(value,n,static_cast<std::int64_t>(v));if(r)throw DbError{r};}
    bool Next(){int r=api.step(value);if(r==100)return true;if(r!=101)throw DbError{r};return false;}
    void Run(){if(Next())throw DbError{20};}
    std::uint64_t Number(int n){auto v=api.columnInt(value,n);Require(api.columnType(value,n)==1&&v>=0&&static_cast<std::uint64_t>(v)<=MaxId);return static_cast<std::uint64_t>(v);}
    std::string Bytes(int n,std::size_t max){int len=api.columnBytes(value,n);auto p=static_cast<const char*>(api.columnBlob(value,n));Require(api.columnType(value,n)==4&&len>0&&static_cast<std::size_t>(len)<=max&&p);return {p,static_cast<std::size_t>(len)};}
    template<std::size_t N>std::array<unsigned char,N> Id(int n){auto s=Bytes(n,N);Require(s.size()==N);std::array<unsigned char,N> a{};std::memcpy(a.data(),s.data(),N);return a;}
};
void Exec(Api& api,sqlite3* db,const char* sql){int r=api.exec(db,sql,nullptr,nullptr,nullptr);if(r)throw DbError{r};}
std::uint64_t Scalar(Api& api,sqlite3* db,const char* sql){Statement q(api,db,sql);Require(q.Next());return q.Number(0);}
struct Transaction {
    Api& api;sqlite3* db;bool committed=false;
    Transaction(Api& a,sqlite3* d,bool readOnly=false):api(a),db(d){Exec(api,db,readOnly?"BEGIN":"BEGIN IMMEDIATE");}
    ~Transaction(){if(!committed)try{Exec(api,db,"ROLLBACK");}catch(...){}}
    void Commit(){Exec(api,db,"COMMIT");committed=true;}
};
bool Under(const std::filesystem::path& a,const std::filesystem::path& b){auto x=a.begin(),y=b.begin();for(;y!=b.end();++x,++y){if(x==a.end())return false;
    auto xs=x->wstring(),ys=y->wstring();if(CompareStringOrdinal(xs.data(),static_cast<int>(xs.size()),ys.data(),static_cast<int>(ys.size()),TRUE)!=CSTR_EQUAL)return false;}return true;}
void NoReparse(const std::filesystem::path& p){std::filesystem::path walked;for(const auto& part:p){walked/=part;auto a=GetFileAttributesW(walked.c_str());
    if(a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_REPARSE_POINT))throw std::runtime_error("Client checkpoint store reparse path rejected");}}
void RegularFile(const std::filesystem::path& p){const auto attributes=GetFileAttributesW(p.c_str());if(attributes==INVALID_FILE_ATTRIBUTES){Require(GetLastError()==ERROR_FILE_NOT_FOUND||GetLastError()==ERROR_PATH_NOT_FOUND);return;}HANDLE h=CreateFileW(p.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);if(h==INVALID_HANDLE_VALUE)throw std::runtime_error("Checkpoint DB metadata inaccessible");struct Close{HANDLE h;~Close(){CloseHandle(h);}}close{h};BY_HANDLE_FILE_INFORMATION info{};std::array<wchar_t,4096> text{};const auto n=GetFinalPathNameByHandleW(h,text.data(),static_cast<DWORD>(text.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);Require(GetFileInformationByHandle(h,&info)&&!(info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))&&info.nNumberOfLinks==1&&n&&n<text.size());std::wstring_view actual(text.data(),n);if(actual.starts_with(L"\\\\?\\"))actual.remove_prefix(4);const auto expected=p.native();Require(actual.size()==expected.size()&&CompareStringOrdinal(actual.data(),static_cast<int>(actual.size()),expected.data(),static_cast<int>(expected.size()),TRUE)==CSTR_EQUAL);}
constexpr const char* Columns="SELECT receipt,fingerprint,payload,world,player,incarnation,ordinal,frontier,local_creation,sequence FROM observations ";
}
struct Store::Impl {
 Api api;sqlite3* db=nullptr;std::filesystem::path file,nativeRoot;HANDLE rootPin=INVALID_HANDLE_VALUE;
 Impl(const std::filesystem::path& root,const std::filesystem::path& native){
  if(root.empty()||native.empty()||!root.is_absolute()||!native.is_absolute()||root!=root.lexically_normal()||native!=native.lexically_normal())throw std::runtime_error("Checkpoint roots must be fixed absolute paths");NoReparse(root);NoReparse(native);const auto resolved=std::filesystem::weakly_canonical(root),profile=std::filesystem::weakly_canonical(native);if(Under(resolved,profile)||Under(profile,resolved)||!std::filesystem::is_directory(profile))throw std::runtime_error("Checkpoint metadata must be separate from existing native game directory");for(const auto& part:resolved){auto name=part.wstring();std::transform(name.begin(),name.end(),name.begin(),[](wchar_t c){return c>=L'A'&&c<=L'Z'?static_cast<wchar_t>(c+32):c;});if(name.starts_with(L"saveslot_"))throw std::runtime_error("Checkpoint metadata cannot live inside a native slot");}
  nativeRoot=profile;std::filesystem::create_directories(resolved);NoReparse(resolved);rootPin=CreateFileW(resolved.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);if(rootPin==INVALID_HANDLE_VALUE)throw std::runtime_error("Checkpoint private root unavailable");
  try{file=resolved/L"client-checkpoint.sqlite3";Guard();const auto bytes=file.u8string();if(api.open(reinterpret_cast<const char*>(bytes.c_str()),&db,0x2|0x4|0x10000,nullptr)!=0)throw std::runtime_error("Checkpoint DB open failed");api.busyTimeout(db,100);api.limit(db,0,static_cast<int>(MaxPayload+8192));Exec(api,db,"PRAGMA synchronous=FULL; PRAGMA trusted_schema=OFF;");Transaction schema(api,db);const auto app=Scalar(api,db,"PRAGMA application_id"),version=Scalar(api,db,"PRAGMA user_version");
   if(!app){Require(!version&&Scalar(api,db,"SELECT count(*) FROM sqlite_master WHERE name NOT LIKE 'sqlite_%'")==0);Exec(api,db,
    "CREATE TABLE roots(singleton INTEGER PRIMARY KEY CHECK(singleton=1),native_root BLOB NOT NULL CHECK(length(native_root) BETWEEN 1 AND 8192));"
    "CREATE TABLE origins(world BLOB NOT NULL CHECK(length(world)=16),player BLOB NOT NULL CHECK(length(player)=16),incarnation INTEGER NOT NULL CHECK(incarnation BETWEEN 1 AND 9007199254740991),payload BLOB NOT NULL CHECK(length(payload) BETWEEN 1 AND 8192),PRIMARY KEY(world,player,incarnation)) WITHOUT ROWID;"
    "CREATE TABLE observations(receipt BLOB PRIMARY KEY NOT NULL CHECK(length(receipt)=16),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32),payload BLOB NOT NULL CHECK(length(payload) BETWEEN 1 AND 4194304),world BLOB NOT NULL CHECK(length(world)=16),player BLOB NOT NULL CHECK(length(player)=16),incarnation INTEGER NOT NULL CHECK(incarnation BETWEEN 1 AND 9007199254740991),ordinal INTEGER NOT NULL CHECK(ordinal BETWEEN 1 AND 9007199254740991),frontier BLOB NOT NULL CHECK(length(frontier)=32),local_creation BLOB NOT NULL CHECK(length(local_creation)=16),sequence INTEGER NOT NULL CHECK(sequence BETWEEN 0 AND 9007199254740991),UNIQUE(world,player,incarnation,sequence)) WITHOUT ROWID;"
    "CREATE TRIGGER roots_no_update BEFORE UPDATE ON roots BEGIN SELECT RAISE(ABORT,'Immutable profile root'); END;CREATE TRIGGER roots_no_delete BEFORE DELETE ON roots BEGIN SELECT RAISE(ABORT,'Immutable profile root'); END;"
    "CREATE TRIGGER origin_no_update BEFORE UPDATE ON origins BEGIN SELECT RAISE(ABORT,'Immutable actor origin'); END;CREATE TRIGGER origin_no_delete BEFORE DELETE ON origins BEGIN SELECT RAISE(ABORT,'Immutable actor origin'); END;"
    "CREATE TRIGGER checkpoint_no_update BEFORE UPDATE ON observations BEGIN SELECT RAISE(ABORT,'Immutable checkpoint metadata'); END;CREATE TRIGGER checkpoint_no_delete BEFORE DELETE ON observations BEGIN SELECT RAISE(ABORT,'Immutable checkpoint metadata'); END;"
    "PRAGMA application_id=0x43434b31; PRAGMA user_version=1;");const auto nativeBytes=profile.u8string();Statement insert(api,db,"INSERT INTO roots VALUES(1,?1)");insert.Blob(1,{reinterpret_cast<const char*>(nativeBytes.data()),nativeBytes.size()});insert.Run();
   }else Require(app==0x43434b31&&(version==1||version==2||version==3||version==4));
   if(version<2)Exec(api,db,"CREATE TABLE epochs(id BLOB PRIMARY KEY NOT NULL CHECK(length(id)=16),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32),binding BLOB UNIQUE NOT NULL CHECK(length(binding)=32),parent_receipt BLOB NOT NULL CHECK(length(parent_receipt)=16),payload BLOB NOT NULL CHECK(length(payload) BETWEEN 1 AND 65536)) WITHOUT ROWID;CREATE TRIGGER epoch_no_update BEFORE UPDATE ON epochs BEGIN SELECT RAISE(ABORT,'Immutable wallet epoch');END;CREATE TRIGGER epoch_no_delete BEFORE DELETE ON epochs BEGIN SELECT RAISE(ABORT,'Immutable wallet epoch');END;PRAGMA user_version=2;");
   if(version<3)Exec(api,db,"CREATE TABLE recovery_heads(world BLOB NOT NULL CHECK(length(world)=16),player BLOB NOT NULL CHECK(length(player)=16),incarnation INTEGER NOT NULL CHECK(incarnation BETWEEN 1 AND 9007199254740991),generation BLOB NOT NULL CHECK(length(generation)=16),receipt BLOB NOT NULL CHECK(length(receipt)=16),PRIMARY KEY(world,player,incarnation)) WITHOUT ROWID;CREATE TABLE recovery_selections(generation BLOB NOT NULL CHECK(length(generation)=16),parent BLOB NOT NULL CHECK(length(parent)=16),previous BLOB NOT NULL CHECK(length(previous)=16),PRIMARY KEY(generation,parent,previous)) WITHOUT ROWID;CREATE TRIGGER recovery_no_update BEFORE UPDATE ON recovery_selections BEGIN SELECT RAISE(ABORT,'Immutable recovery selection');END;CREATE TRIGGER recovery_no_delete BEFORE DELETE ON recovery_selections BEGIN SELECT RAISE(ABORT,'Immutable recovery selection');END;PRAGMA user_version=3;");
   // Keep existing immutable payloads byte-for-byte; allow the real empty
   // trade history at ordinal zero. The enclosing schema transaction is atomic.
   if(version<4)Exec(api,db,
    "CREATE TABLE observations_v4(receipt BLOB PRIMARY KEY NOT NULL CHECK(length(receipt)=16),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32),payload BLOB NOT NULL CHECK(length(payload) BETWEEN 1 AND 4194304),world BLOB NOT NULL CHECK(length(world)=16),player BLOB NOT NULL CHECK(length(player)=16),incarnation INTEGER NOT NULL CHECK(incarnation BETWEEN 1 AND 9007199254740991),ordinal INTEGER NOT NULL CHECK(ordinal BETWEEN 0 AND 9007199254740991),frontier BLOB NOT NULL CHECK(length(frontier)=32),local_creation BLOB NOT NULL CHECK(length(local_creation)=16),sequence INTEGER NOT NULL CHECK(sequence BETWEEN 0 AND 9007199254740991),UNIQUE(world,player,incarnation,sequence)) WITHOUT ROWID;"
    "INSERT INTO observations_v4 SELECT * FROM observations;DROP TABLE observations;ALTER TABLE observations_v4 RENAME TO observations;"
    "CREATE TRIGGER checkpoint_no_update BEFORE UPDATE ON observations BEGIN SELECT RAISE(ABORT,'Immutable checkpoint metadata'); END;CREATE TRIGGER checkpoint_no_delete BEFORE DELETE ON observations BEGIN SELECT RAISE(ABORT,'Immutable checkpoint metadata'); END;PRAGMA user_version=4;");
   const auto nativeBytes=profile.u8string();Statement check(api,db,"SELECT native_root FROM roots WHERE singleton=1");Require(check.Next()&&check.Bytes(0,8192)==std::string(reinterpret_cast<const char*>(nativeBytes.data()),nativeBytes.size())&&!check.Next());schema.Commit();Exec(api,db,"PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL; PRAGMA wal_autocheckpoint=64;");Require(Scalar(api,db,"PRAGMA synchronous")==2);Guard();
  }catch(...){if(db)api.close(db);db=nullptr;CloseHandle(rootPin);rootPin=INVALID_HANDLE_VALUE;throw;}
 }
 ~Impl(){if(db)api.close(db);if(rootPin!=INVALID_HANDLE_VALUE)CloseHandle(rootPin);}
 void Guard(){for(const auto& p:{file,std::filesystem::path(file.native()+L"-wal"),std::filesystem::path(file.native()+L"-shm")}){NoReparse(p);RegularFile(p);}}
 Record Parent(const clientwallet::EpochData& e,unsigned depth){Require(depth<clientwallet::MaxEpochDepth);Statement epoch(api,db,"SELECT payload,fingerprint,parent_receipt FROM epochs WHERE id=?1");epoch.Fixed(1,e.id);Require(epoch.Next());const auto bytes=epoch.Bytes(0,65536);const auto encoded=clientwallet::EncodeEpoch(e);Require(encoded&&*encoded==bytes&&Hash(bytes)==e.fingerprint&&epoch.Id<32>(1)==e.fingerprint&&epoch.Id<16>(2)==e.anchor.receipt&&!epoch.Next());const auto sql=std::string(Columns)+"WHERE receipt=?1";Statement q(api,db,sql.c_str());q.Fixed(1,e.anchor.receipt);Require(q.Next());auto parent=Read(q,depth+1);Require(!q.Next()&&parent.fingerprint==e.anchor.recordFingerprint&&parent.observation.pendingRow==e.anchor.nativeRow&&parent.observation.context.frontierOrdinal==e.anchor.ordinal&&parent.observation.context.frontierFingerprint==e.anchor.frontierFingerprint&&parent.observation.privateReadback.fingerprint==e.anchor.sourcePrivateFingerprint&&e.depth==(parent.observation.frontier.epoch?parent.observation.frontier.epoch->depth+1:1));return parent;}
 void CheckEpoch(const Observation& o,unsigned depth){if(!o.frontier.epoch)return;const auto& e=*o.frontier.epoch;const auto parent=Parent(e,depth);Require(Origin(o)==Origin(parent.observation)&&o.context.session==parent.observation.context.session&&clientwallet::SameCharacter(o.frontier.character,e.character)&&o.pendingRow.sequence>e.anchor.nativeRow.sequence&&(!e.ownerNativeSave||o.pendingRow.sequence>e.ownerNativeSave->row.sequence));}
 Record Read(Statement& q,unsigned depth=0){Record r;r.receiptId=q.Id<16>(0);r.fingerprint=q.Id<32>(1);const auto bytes=q.Bytes(2,MaxPayload);Require(Nonzero(r.receiptId)&&Hash(bytes)==r.fingerprint);r.observation=Decode(bytes);r.schema=Schema(r.observation.frontier);const auto& c=r.observation.context;Require(q.Id<16>(3)==c.world&&q.Id<16>(4)==c.player&&q.Number(5)==c.incarnation&&q.Number(6)==c.frontierOrdinal&&q.Id<32>(7)==c.frontierFingerprint&&q.Id<16>(8)==c.localCreation&&q.Number(9)==r.observation.pendingRow.sequence);Statement origin(api,db,"SELECT payload FROM origins WHERE world=?1 AND player=?2 AND incarnation=?3");origin.Fixed(1,c.world);origin.Fixed(2,c.player);origin.Integer(3,c.incarnation);Require(origin.Next()&&origin.Bytes(0,8192)==Origin(r.observation)&&!origin.Next());CheckEpoch(r.observation,depth);return r;}
 std::optional<Record> Current(const clientcheckpoint::Context& c){
  Statement head(api,db,"SELECT receipt,generation FROM recovery_heads WHERE world=?1 AND player=?2 AND incarnation=?3");head.Fixed(1,c.world);head.Fixed(2,c.player);head.Integer(3,c.incarnation);
  if(head.Next()){const auto receipt=head.Id<16>(0),generation=head.Id<16>(1);Require(Nonzero(receipt)&&Nonzero(generation)&&!head.Next());const auto sql=std::string(Columns)+"WHERE receipt=?1";Statement selected(api,db,sql.c_str());selected.Fixed(1,receipt);Require(selected.Next());auto record=Read(selected);Require(!selected.Next()&&record.observation.context.world==c.world&&record.observation.context.player==c.player&&record.observation.context.incarnation==c.incarnation);return record;}
  const auto sql=std::string(Columns)+"WHERE world=?1 AND player=?2 AND incarnation=?3 ORDER BY sequence DESC LIMIT 1";Statement latest(api,db,sql.c_str());latest.Fixed(1,c.world);latest.Fixed(2,c.player);latest.Integer(3,c.incarnation);if(!latest.Next())return {};auto record=Read(latest);Require(!latest.Next());return record;
 }
 struct History {std::vector<clientwallet::CoveredJournal> journals;std::vector<Key> quotes;std::map<Key,std::pair<std::uint64_t,std::uint64_t>> held;std::map<Key,std::uint64_t> positionRevisions;std::uint64_t playerRevision=0;};
 History Collect(Record parent){std::vector<Record> chain;for(unsigned depth=0;;++depth){Require(depth<=clientwallet::MaxEpochDepth);chain.push_back(parent);if(!parent.observation.frontier.epoch)break;parent=Parent(*parent.observation.frontier.epoch,0);}std::reverse(chain.begin(),chain.end());History out;
  for(const auto& h:chain.front().observation.frontier.opening)Require(out.held.emplace(h.issuer,std::pair{h.generation,h.quantity}).second);
  std::set<Key> quotes;std::map<std::string,clientwallet::CoveredJournal,std::less<>> files;std::uint64_t ordinal=0;
  for(const auto& r:chain){const auto& frontier=r.observation.frontier;if(frontier.epoch){Require(frontier.epoch->anchor.ordinal==ordinal&&frontier.epoch->anchor.playerRevision>=out.playerRevision);out.playerRevision=frontier.epoch->anchor.playerRevision;out.held.clear();out.positionRevisions.clear();for(const auto& h:frontier.epoch->anchor.held)Require(out.held.emplace(h.issuer,std::pair{h.generation,h.quantity}).second);}for(const auto& t:frontier.trades){const auto& q=t.quote;const auto& receipt=t.receipt;Require(quotes.insert(q.id).second&&q.playerRevision>=out.playerRevision);const bool continuous=q.playerRevision==out.playerRevision;out.playerRevision=q.playerRevision;auto& position=out.held[q.issuer];Require(!position.second||position.first==q.generation);if(receipt.custodyCommitted){Require(out.playerRevision<MaxId&&receipt.playerRevision==out.playerRevision+1);if(continuous){if(q.side==custody::Side::Buy){Require(q.quantity<=MaxId-position.second&&receipt.playerQuantity==position.second+q.quantity);}else Require(q.side==custody::Side::Sell&&q.quantity<=position.second&&receipt.playerQuantity==position.second-q.quantity);}position.second=receipt.playerQuantity;position.first=q.generation;out.positionRevisions[q.issuer]=receipt.worldRevision;++out.playerRevision;}else{Require(receipt.playerRevision>=out.playerRevision);out.playerRevision=receipt.playerRevision;position.second=receipt.playerQuantity;}Require(receipt.playerQuantity==position.second);std::string hex;constexpr char digits[]="0123456789abcdef";for(auto v:q.id){hex+=digits[v>>4];hex+=digits[v&15];}for(const auto& j:t.journals){const char* phase=nullptr;switch(j.phase){case clientjournal::Phase::Prepared:phase="prepared";break;case clientjournal::Phase::Reserved:phase="reserved";break;case clientjournal::Phase::Accepting:phase="accepting";break;case clientjournal::Phase::Rejecting:phase="rejecting";break;case clientjournal::Phase::FsaPrepared:phase="fsa-prepared";break;case clientjournal::Phase::FsaApplied:phase="fsa-applied";break;case clientjournal::Phase::Applied:phase="applied";break;case clientjournal::Phase::Refunded:phase="refunded";break;}Require(phase);const auto name=hex+"-"+phase+".nwe";Require(files.emplace(name,clientwallet::CoveredJournal{name,j.byteCount,j.fingerprint}).second);}++ordinal;}Require(ordinal==frontier.ordinal);}
  Require(files.size()<=clientwallet::MaxHistoryJournals);for(auto& [name,j]:files){(void)name;out.journals.push_back(std::move(j));}out.quotes.assign(quotes.begin(),quotes.end());Require(clientwallet::FingerprintInventory(out.journals).has_value());return out;
 }
};
Store::Store(const std::filesystem::path& r,const std::filesystem::path& n):impl_(std::make_unique<Impl>(r,n)){}
Store::~Store()=default;
EpochResult Store::BeginResumeEpoch(const clientwallet::ResumeProof& proof){try{
 auto& s=*impl_;s.Guard();Transaction tx(s.api,s.db);const auto& input=proof.inputs_;if(!Nonzero(input.parentReceipt)||!Nonzero(input.parentFingerprint)||!Nonzero(input.sourcePrivateFingerprint)||!Nonzero(input.loadedPrivateFingerprint))return {Code::InvalidInput,{}};const auto sql=std::string(Columns)+"WHERE receipt=?1";Statement query(s.api,s.db,sql.c_str());query.Fixed(1,input.parentReceipt);if(!query.Next())return {Code::Missing,{}};const auto parent=s.Read(query);Require(!query.Next());if(parent.fingerprint!=input.parentFingerprint||parent.observation.privateReadback.fingerprint!=input.sourcePrivateFingerprint)return {Code::Conflict,{}};
 const auto& old=parent.observation.frontier.character;const auto& current=input.current;const auto& a=current.affinity;const auto& b=old.affinity;
 if(a.remoteWorld!=b.remoteWorld||a.session!=b.session||a.player!=b.player||a.remoteHost!=b.remoteHost||a.incarnation!=b.incarnation||a.configurationRevision!=b.configurationRevision||a.creationEpoch!=b.creationEpoch||a.playerLimit!=b.playerLimit||!a.connectionGeneration||a.connectionGeneration>MaxId||current.localCreation.context!=old.localCreation.context||current.localCreation.worldId!=old.localCreation.worldId||current.localCreation.phase!=old.localCreation.phase||current.localCreation.nativeAssigned!=old.localCreation.nativeAssigned)return {Code::Conflict,{}};
 const auto currentParent=s.Current(parent.observation.context);Require(currentParent.has_value());if(currentParent->receiptId!=parent.receiptId)return {Code::Conflict,{}};
 auto history=s.Collect(parent);if(history.journals!=input.actualVerifiedJournalInventory)return {Code::Conflict,{}};
 // Collect is a local immutable history reader, not an authority for gaps in
 // custody revisions. The sealed native rejoin proof is created only after
 // authenticated trade/closure replay and exact saved-position comparison.
 // Independently bind those closure facts and the cleared saved native cells
 // here before advancing the new epoch beyond the last trade-only revision.
 Require(input.authenticatedClosures.size()<=4096);std::set<Key> closureEvents,closureIssuers;std::uint64_t released=0;
 for(const auto& x:input.authenticatedClosures){Require(x.context==custody::Context{b.remoteWorld,b.session,b.player}&&x.incarnation==b.incarnation
   &&Nonzero(x.event)&&Nonzero(x.issuer)&&Nonzero(x.fingerprint)&&closureEvents.insert(x.event).second&&closureIssuers.insert(x.issuer).second
   &&companyclosure::Valid(x.fact)&&x.generation==x.fact.generation&&x.quantity<=x.fact.issued&&x.worldRevision&&x.marketRevision);
  if(x.merger){const auto& m=*x.merger;Require(companyclosure::ExchangeRatio({x.fact,m.acquirer,m.issuedAfter}).has_value()
    &&m.beforeQuantity<=m.afterQuantity&&m.afterQuantity<=m.issuedAfter&&m.afterQuantity-m.beforeQuantity<=m.issuedAfter-m.acquirer.issued
    &&(!x.quantity?(!m.beforeQuantity&&!m.afterQuantity):true));}
  const auto field=std::find_if(parent.observation.privateReadback.fields.begin(),parent.observation.privateReadback.fields.end(),[](const auto& f){return f.name=="company_ac";});
  Require(field!=parent.observation.privateReadback.fields.end()&&field->array&&x.fact.slot<field->values.size());const auto& cell=field->values[x.fact.slot];
  const auto replacement=std::find_if(input.authenticatedHeldIssuers.begin(),input.authenticatedHeldIssuers.end(),[&](const auto& h){return h.slot==x.fact.slot&&h.issuer!=x.issuer&&h.generation!=x.generation;});
  const auto expected=replacement==input.authenticatedHeldIssuers.end()?0:replacement->quantity;
  Require((cell.kind==0||cell.kind==7||cell.kind==10)&&std::bit_cast<double>(cell.bits)==static_cast<double>(expected));
  const auto position=history.held.find(x.issuer);if(position!=history.held.end()&&position->second.second){Require(x.quantity&&position->second==std::pair{x.generation,x.quantity});
   if(x.merger){const auto& m=*x.merger;const auto& acquiringFact=m.acquirer;const auto bytes=gameplay::FreshIssuerInput(b.remoteWorld,acquiringFact.slot,acquiringFact.generation);Require(bytes.has_value());
    const auto digest=Hash(*bytes);Key acquiring{};std::copy_n(digest.begin(),acquiring.size(),acquiring.begin());Require(Nonzero(acquiring)&&acquiring!=x.issuer);
    // A subsequent acquiring-company trade already records its post-merger
    // quantity. Otherwise reproduce the authenticated exchange exactly once.
    if(history.positionRevisions[acquiring]<x.worldRevision){auto& holding=history.held[acquiring];Require(holding.second==m.beforeQuantity&&(!holding.second||holding.first==acquiringFact.generation));holding={acquiringFact.generation,m.afterQuantity};}
   }
   position->second.second=0;++released;}
 }
 Require(input.authenticatedOwnerReleases.size()<=128);std::set<Key> releaseQuotes;
 for(const auto& x:input.authenticatedOwnerReleases){Require(ownerrelease::Valid(x)&&x.receipt&&x.quote.context==custody::Context{b.remoteWorld,b.session,b.player}&&x.quote.incarnation==b.incarnation&&releaseQuotes.insert(x.quote.id).second);
  const auto sourceSql=std::string(Columns)+"WHERE receipt=?1";Statement sourceQuery(s.api,s.db,sourceSql.c_str());sourceQuery.Fixed(1,x.checkpoint);Require(sourceQuery.Next());const auto sourceRecord=s.Read(sourceQuery);Require(!sourceQuery.Next()&&sourceRecord.fingerprint==x.checkpointFingerprint);
  const auto& sc=sourceRecord.observation.context;Require(sc.world==b.remoteWorld&&sc.session==b.session&&sc.player==b.player&&sc.incarnation==b.incarnation);
  const auto cells=std::find_if(sourceRecord.observation.privateReadback.fields.begin(),sourceRecord.observation.privateReadback.fields.end(),[](const auto& f){return f.name=="company_ac";});Require(cells!=sourceRecord.observation.privateReadback.fields.end()&&cells->array&&x.slot<cells->values.size());const auto& cell=cells->values[x.slot];Require((cell.kind==0||cell.kind==7||cell.kind==10)&&std::bit_cast<double>(cell.bits)==static_cast<double>(x.after));
  if(x.receipt->custodyCommitted)++released;
 }
 Require(input.authenticatedSplits.size()<=4096);
 std::uint64_t priorSplit=0;
 for(const auto& x:input.authenticatedSplits){
  Require(x.Valid()&&x.playerRevision>priorSplit&&x.playerRevision<=input.authenticatedPlayerRevision);
  priorSplit=x.playerRevision;
  if(x.playerRevision>history.playerRevision)++released;
 }
 if(input.authenticatedPlayerRevision<history.playerRevision||input.authenticatedPlayerRevision-history.playerRevision>released)return {Code::Conflict,{}};
 if(!input.authenticatedOwnerReleases.empty()||!input.authenticatedSplits.empty()){
  // The sealed load owner has independently replayed every authenticated
  // release, split, merger and trade in revision order, then matched ALL native saved cells.
  // Collect remains a structural journal reader; a later trade may already
  // cover a release revision without carrying its per-issuer decrement.
  history.held.clear();for(const auto& h:input.authenticatedHeldIssuers)Require(history.held.emplace(h.issuer,std::pair{h.generation,h.quantity}).second);
 }
 history.playerRevision=input.authenticatedPlayerRevision;
 std::map<Key,clientwallet::HeldIssuer> held;std::set<unsigned> slots;Key previous{};for(const auto& h:input.authenticatedHeldIssuers){if(!Nonzero(h.issuer)||!(previous<h.issuer)||!h.generation||!h.quantity||h.slot>=30||!slots.insert(h.slot).second)return {Code::Conflict,{}};const auto found=history.held.find(h.issuer);if(found==history.held.end()||found->second!=std::pair{h.generation,h.quantity})return {Code::Conflict,{}};held.emplace(h.issuer,h);previous=h.issuer;}
 for(const auto& [issuer,position]:history.held)if(position.second&&!held.contains(issuer))return {Code::Conflict,{}};
 const auto field=[&](const char* name)->const clientcheckpoint::Field&{const auto& values=parent.observation.privateReadback.fields;const auto i=std::find_if(values.begin(),values.end(),[&](const auto& f){return f.name==name;});Require(i!=values.end()&&i->array);return *i;};
 const auto quantity=[](const clientcheckpoint::Number& value){const auto n=std::bit_cast<double>(value.bits);Require(std::isfinite(n)&&n>=0&&n<=static_cast<double>(MaxId)&&std::floor(n)==n);return static_cast<std::uint64_t>(n);};const auto& native=field("company_ac");Require(native.values.size()>=30);for(std::size_t slot=0;slot<native.values.size();++slot){std::uint64_t expected=0;for(const auto& [issuer,h]:held){(void)issuer;if(h.slot==slot)expected=h.quantity;}if(quantity(native.values[slot])!=expected)return {Code::Conflict,{}};}
 if(!clientcheckpoint::ValidShortPositions(parent.observation.privateReadback))return {Code::Conflict,{}};
 for(const auto* name:{"company_pending_shares","company_pending_own"})for(const auto& value:field(name).values)if(quantity(value)!=0)return {Code::Conflict,{}};
 if(!input.journalRoot.is_absolute()||input.journalRoot!=input.journalRoot.lexically_normal()||Under(input.journalRoot,s.nativeRoot)||Under(s.nativeRoot,input.journalRoot))return {Code::InvalidInput,{}};
 if(input.ownerNativeSave){
  if(!clientwallet::ValidOwnerNativeSave(*input.ownerNativeSave,parent.observation.pendingRow)||!input.ownerNativeNoPending
   )return {Code::Conflict,{}};
  for(unsigned slot=0;slot<30;++slot){std::uint64_t expected=0;for(const auto& h:input.authenticatedHeldIssuers)if(h.slot==slot)expected=h.quantity;
   if(input.ownerNativeHeld[slot]!=expected)return {Code::Conflict,{}};}
 }
 clientwallet::EpochData e;if(input.ownerNativeSave){e.format=4;e.ownerNativeSave=input.ownerNativeSave;}e.id=NewReceipt();e.character=current;e.anchor.receipt=parent.receiptId;e.anchor.recordFingerprint=parent.fingerprint;e.anchor.frontierFingerprint=parent.observation.context.frontierFingerprint;e.anchor.sourcePrivateFingerprint=input.sourcePrivateFingerprint;e.anchor.loadedPrivateFingerprint=input.loadedPrivateFingerprint;e.anchor.nativeRow=parent.observation.pendingRow;e.anchor.ordinal=parent.observation.context.frontierOrdinal;e.anchor.playerRevision=history.playerRevision;e.anchor.held=input.authenticatedHeldIssuers;e.depth=parent.observation.frontier.epoch?parent.observation.frontier.epoch->depth+1:1;e.journalCount=history.journals.size();e.inventoryFingerprint=*clientwallet::FingerprintInventory(history.journals);const auto path=input.journalRoot.u8string();e.journalRoot.assign(reinterpret_cast<const char*>(path.data()),path.size());
 const auto fingerprint=clientwallet::FingerprintEpoch(e);if(!fingerprint)return {Code::InvalidInput,{}};e.fingerprint=*fingerprint;const auto bytes=*clientwallet::EncodeEpoch(e);auto identity=e;identity.id=Key{1};const auto binding=clientwallet::FingerprintEpoch(identity);Require(binding.has_value());
 Statement oldEpoch(s.api,s.db,"SELECT payload,fingerprint FROM epochs WHERE binding=?1");oldEpoch.Fixed(1,*binding);if(oldEpoch.Next()){const auto previousBytes=oldEpoch.Bytes(0,65536);auto previousEpoch=clientwallet::DecodeEpoch(previousBytes);Require(previousEpoch&&oldEpoch.Id<32>(1)==previousEpoch->fingerprint&&!oldEpoch.Next());identity=*previousEpoch;identity.id=Key{1};Require(clientwallet::FingerprintEpoch(identity)==binding);return {Code::Duplicate,clientwallet::ResumeEpoch(std::move(*previousEpoch),history.journals,history.quotes)};}
 if(Scalar(s.api,s.db,"SELECT count(*) FROM epochs")>=MaxRecords)return {Code::Capacity,{}};Statement insert(s.api,s.db,"INSERT INTO epochs(id,fingerprint,binding,parent_receipt,payload) VALUES(?1,?2,?3,?4,?5)");insert.Fixed(1,e.id);insert.Fixed(2,e.fingerprint);insert.Fixed(3,*binding);insert.Fixed(4,e.anchor.receipt);insert.Blob(5,bytes);insert.Run();
 const auto readback=[&](){Statement read(s.api,s.db,"SELECT payload,fingerprint,binding,parent_receipt FROM epochs WHERE id=?1");read.Fixed(1,e.id);Require(read.Next()&&read.Bytes(0,65536)==bytes&&read.Id<32>(1)==e.fingerprint&&read.Id<32>(2)==*binding&&read.Id<16>(3)==e.anchor.receipt&&!read.Next());};readback();tx.Commit();s.Guard();readback();return {Code::Stored,clientwallet::ResumeEpoch(std::move(e),history.journals,history.quotes)};
 }catch(const Invalid&){return {Code::Corrupt,{}};}catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}}
Result Store::Prepare(const Observation& o){std::string bytes,origin;Digest fingerprint{};try{bytes=Encode(o);origin=Origin(o);Require(origin.size()<=8192);fingerprint=Hash(bytes);}catch(const Invalid&){return {Code::InvalidInput,{}};}catch(...){return {Code::StorageFailure,{}};}
 try{auto& s=*impl_;s.Guard();Transaction tx(s.api,s.db);s.CheckEpoch(o,0);const auto& c=o.context;Statement oldOrigin(s.api,s.db,"SELECT payload FROM origins WHERE world=?1 AND player=?2 AND incarnation=?3");oldOrigin.Fixed(1,c.world);oldOrigin.Fixed(2,c.player);oldOrigin.Integer(3,c.incarnation);const bool hasOrigin=oldOrigin.Next();if(hasOrigin&&(oldOrigin.Bytes(0,8192)!=origin||oldOrigin.Next()))return {Code::Conflict,{}};
  auto sql=std::string(Columns)+"WHERE world=?1 AND player=?2 AND incarnation=?3 AND sequence=?4";Statement previous(s.api,s.db,sql.c_str());previous.Fixed(1,c.world);previous.Fixed(2,c.player);previous.Integer(3,c.incarnation);previous.Integer(4,o.pendingRow.sequence);if(previous.Next()){auto record=s.Read(previous);const bool same=record.fingerprint==fingerprint&&Encode(record.observation)==bytes;return {same?Code::Duplicate:Code::Conflict,std::move(record)};}
  if(const auto current=s.Current(c)){const auto& prior=*current;if(o.pendingRow.sequence<=prior.observation.pendingRow.sequence||c.frontierOrdinal<prior.observation.context.frontierOrdinal)return {Code::Conflict,{}};const auto& old=prior.observation.frontier;bool extends=false;if(o.frontier.epoch){const auto& epoch=*o.frontier.epoch;if(old.epoch&&old.epoch->id==epoch.id)extends=Prefix(o.frontier,static_cast<std::size_t>(old.ordinal))==old.fingerprint;else extends=epoch.anchor.receipt==prior.receiptId&&epoch.anchor.recordFingerprint==prior.fingerprint&&epoch.anchor.ordinal==old.ordinal;}else if(!old.epoch)extends=old.opening==o.frontier.opening&&Prefix(o.frontier,static_cast<std::size_t>(old.ordinal))==old.fingerprint;if(!extends)return {Code::Conflict,{}};}
  if(Scalar(s.api,s.db,"SELECT count(*) FROM observations")>=MaxRecords||Scalar(s.api,s.db,"SELECT coalesce(sum(length(payload)),0) FROM observations")>MaxTotalBytes-bytes.size())return {Code::Capacity,{}};
  if(!hasOrigin){Statement write(s.api,s.db,"INSERT INTO origins(world,player,incarnation,payload) VALUES(?1,?2,?3,?4)");write.Fixed(1,c.world);write.Fixed(2,c.player);write.Integer(3,c.incarnation);write.Blob(4,origin);write.Run();}
  const auto receipt=NewReceipt();Statement write(s.api,s.db,"INSERT INTO observations(receipt,fingerprint,payload,world,player,incarnation,ordinal,frontier,local_creation,sequence) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10)");write.Fixed(1,receipt);write.Fixed(2,fingerprint);write.Blob(3,bytes);write.Fixed(4,c.world);write.Fixed(5,c.player);write.Integer(6,c.incarnation);write.Integer(7,c.frontierOrdinal);write.Fixed(8,c.frontierFingerprint);write.Fixed(9,c.localCreation);write.Integer(10,o.pendingRow.sequence);write.Run();
  Statement advance(s.api,s.db,"UPDATE recovery_heads SET receipt=?4 WHERE world=?1 AND player=?2 AND incarnation=?3");advance.Fixed(1,c.world);advance.Fixed(2,c.player);advance.Integer(3,c.incarnation);advance.Fixed(4,receipt);advance.Run();
  // Read/decode/hash before commit. FULL synchronous commit supplies SQLite's
  // flush contract; verify the row again afterward. An ambiguous failure
  // retains the immutable committed row for an exact subsequent retry.
  sql=std::string(Columns)+"WHERE receipt=?1";{Statement check(s.api,s.db,sql.c_str());check.Fixed(1,receipt);Require(check.Next());const auto r=s.Read(check);Require(r.fingerprint==fingerprint&&Encode(r.observation)==bytes&&!check.Next());}tx.Commit();s.Guard();Statement check(s.api,s.db,sql.c_str());check.Fixed(1,receipt);Require(check.Next());auto record=s.Read(check);Require(record.fingerprint==fingerprint&&Encode(record.observation)==bytes&&!check.Next());return {Code::Stored,std::move(record)};
 }catch(const Invalid&){return {Code::Corrupt,{}};}catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}}
Result Store::LookupResourceHead(const Key& world,const Key& player,std::uint64_t incarnation){
 if(!Nonzero(world)||!Nonzero(player)||!incarnation||incarnation>MaxId)return {Code::InvalidInput,{}};
 try{auto& s=*impl_;s.Guard();Transaction snapshot(s.api,s.db,true);clientcheckpoint::Context key;key.world=world;key.player=player;key.incarnation=incarnation;
  const auto record=s.Current(key);snapshot.Commit();s.Guard();return {record?Code::Stored:Code::Missing,record};
 }catch(const Invalid&){return {Code::Corrupt,{}};}catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}}
Result Store::LookupReceipt(const Key& key){if(!Nonzero(key))return {Code::InvalidInput,{}};try{auto& s=*impl_;s.Guard();const auto sql=std::string(Columns)+"WHERE receipt=?1";Statement q(s.api,s.db,sql.c_str());q.Fixed(1,key);if(!q.Next())return {Code::Missing,{}};auto r=s.Read(q);Require(!q.Next());return {Code::Stored,std::move(r)};}catch(const Invalid&){return {Code::Corrupt,{}};}catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}}
Code Store::CheckResumeParent(const Key& key){if(!Nonzero(key))return Code::InvalidInput;try{
 auto& s=*impl_;s.Guard();Transaction snapshot(s.api,s.db,true);const auto sql=std::string(Columns)+"WHERE receipt=?1";Statement selected(s.api,s.db,sql.c_str());selected.Fixed(1,key);if(!selected.Next())return Code::Missing;const auto parent=s.Read(selected);Require(!selected.Next());
 const auto current=s.Current(parent.observation.context);Require(current.has_value());snapshot.Commit();s.Guard();return current->receiptId==key?Code::Stored:Code::Conflict;
 }catch(const Invalid&){return Code::Corrupt;}catch(const DbError& e){return Failure(e.code);}catch(...){return Code::StorageFailure;}}
namespace {
bool SameHeldInventory(const std::map<Key,std::pair<std::uint64_t,std::uint64_t>>& a,const std::map<Key,std::pair<std::uint64_t,std::uint64_t>>& b){
 const auto includes=[](const auto& first,const auto& second){for(const auto& [issuer,position]:first){if(!position.second)continue;const auto found=second.find(issuer);if(found==second.end()||found->second!=position)return false;}return true;};
 return includes(a,b)&&includes(b,a);
}
}
Code Store::SelectExplicitResumeParent(const Key& key,const std::vector<clientwallet::CoveredJournal>& inventory){
 if(!Nonzero(key))return Code::InvalidInput;
 try{std::string intent="explicit-native-resume-v1";Fixed(intent,key);const auto digest=Hash(intent);Key selection{};std::copy_n(digest.begin(),selection.size(),selection.begin());return SelectRecoveryParent(key,selection,inventory);}
 catch(...){return Code::StorageFailure;}
}
Code Store::SelectRecoveryParent(const Key& key,const Key& generation,const std::vector<clientwallet::CoveredJournal>& inventory){if(!Nonzero(key)||!Nonzero(generation))return Code::InvalidInput;try{
 auto& s=*impl_;s.Guard();Transaction tx(s.api,s.db);const auto sql=std::string(Columns)+"WHERE receipt=?1";Statement selected(s.api,s.db,sql.c_str());selected.Fixed(1,key);if(!selected.Next())return Code::Missing;const auto parent=s.Read(selected);Require(!selected.Next());const auto current=s.Current(parent.observation.context);Require(current.has_value());
 if(Origin(parent.observation)!=Origin(current->observation)||parent.observation.context.session!=current->observation.context.session||parent.observation.context.frontierOrdinal!=current->observation.context.frontierOrdinal||parent.observation.pendingRow.sequence>current->observation.pendingRow.sequence)return Code::Conflict;
 // A completed no-trade reconnect changes its epoch fingerprint and can drop
 // zero-quantity map entries. Compare the fully verified shared-action history
 // and effective positions, not that incidental resume identity. Any trade,
 // closure/release revision, changed journal or held generation still denies.
 const auto history=s.Collect(parent),later=s.Collect(*current);if(history.journals!=inventory||later.journals!=inventory||history.quotes!=later.quotes||!SameHeldInventory(history.held,later.held)||history.playerRevision!=later.playerRevision)return Code::Conflict;
 if(Scalar(s.api,s.db,"SELECT count(*) FROM recovery_selections")>=MaxRecords)return Code::Capacity;
 Statement audit(s.api,s.db,"INSERT OR IGNORE INTO recovery_selections VALUES(?1,?2,?3)");audit.Fixed(1,generation);audit.Fixed(2,key);audit.Fixed(3,current->receiptId);audit.Run();
 const auto& c=parent.observation.context;Statement head(s.api,s.db,"INSERT INTO recovery_heads VALUES(?1,?2,?3,?4,?5) ON CONFLICT(world,player,incarnation) DO UPDATE SET generation=excluded.generation,receipt=excluded.receipt");head.Fixed(1,c.world);head.Fixed(2,c.player);head.Integer(3,c.incarnation);head.Fixed(4,generation);head.Fixed(5,key);head.Run();tx.Commit();s.Guard();return Code::Stored;
 }catch(const Invalid&){return Code::Corrupt;}catch(const DbError& e){return Failure(e.code);}catch(...){return Code::StorageFailure;}}
Result Store::LookupFrontier(const Key& world,const Key& player,std::uint64_t incarnation,std::uint64_t ordinal){if(!Nonzero(world)||!Nonzero(player)||!incarnation||incarnation>MaxId||ordinal>MaxId)return {Code::InvalidInput,{}};try{auto& s=*impl_;s.Guard();const auto sql=std::string(Columns)+"WHERE world=?1 AND player=?2 AND incarnation=?3 AND ordinal=?4";Statement q(s.api,s.db,sql.c_str());q.Fixed(1,world);q.Fixed(2,player);q.Integer(3,incarnation);q.Integer(4,ordinal);if(!q.Next())return {Code::Missing,{}};auto r=s.Read(q);if(q.Next())return {Code::Conflict,{}};return {Code::Stored,std::move(r)};}catch(const Invalid&){return {Code::Corrupt,{}};}catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}}
Result Store::LookupNativeRow(const Key& world,const Key& player,std::uint64_t incarnation,const worldwitness::IndexRow& row){
 if(!Nonzero(world)||!Nonzero(player)||!incarnation||incarnation>MaxId||row.sequence>MaxId||row.index>MaxId)return {Code::InvalidInput,{}};
 if(!row.slot.starts_with("saveslot_"))return {Code::InvalidInput,{}};const auto digits=std::string_view(row.slot).substr(9);unsigned slot=16;const auto parsed=std::from_chars(digits.data(),digits.data()+digits.size(),slot);if(digits.empty()||parsed.ec!=std::errc{}||parsed.ptr!=digits.data()+digits.size()||slot>=16||digits!=std::to_string(slot)||(row.prefix!="auto"&&row.prefix!="manual"&&row.prefix!="quick")||row.relativeMainPath!=row.slot+"/"+row.prefix+"_"+std::to_string(row.index)+".save")return {Code::InvalidInput,{}};
 try{auto& s=*impl_;s.Guard();const auto sql=std::string(Columns)+"WHERE world=?1 AND player=?2 AND incarnation=?3 AND sequence=?4";Statement q(s.api,s.db,sql.c_str());q.Fixed(1,world);q.Fixed(2,player);q.Integer(3,incarnation);q.Integer(4,row.sequence);if(!q.Next())return {Code::Missing,{}};auto r=s.Read(q);Require(!q.Next());if(r.observation.pendingRow!=row)return {Code::Conflict,{}};return {Code::Stored,std::move(r)};}catch(const Invalid&){return {Code::Corrupt,{}};}catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}}
HistoryResult Store::ResolveHistory(const Key& receipt){if(!Nonzero(receipt))return {Code::InvalidInput,{}};try{
 auto& s=*impl_;s.Guard();Transaction snapshot(s.api,s.db,true);const auto sql=std::string(Columns)+"WHERE receipt=?1";Statement query(s.api,s.db,sql.c_str());query.Fixed(1,receipt);if(!query.Next())return {Code::Missing,{}};const auto leaf=s.Read(query);Require(!query.Next());History out;Record current=leaf;std::set<Key> seen;
 for(;;){if(out.records.size()>=MaxHistoryRecords)return {Code::Capacity,{}};Require(seen.insert(current.receiptId).second&&Origin(current.observation)==Origin(leaf.observation)&&current.observation.context.session==leaf.observation.context.session);out.records.push_back(current);if(!current.observation.frontier.epoch)break;current=s.Parent(*current.observation.frontier.epoch,0);}
 std::reverse(out.records.begin(),out.records.end());Require(!out.records.empty()&&out.records.back().receiptId==receipt&&!out.records.front().observation.frontier.epoch);std::uint64_t ordinal=0;
 for(std::size_t i=0;i<out.records.size();++i){const auto& r=out.records[i];if(i){Require(r.observation.frontier.epoch.has_value());const auto& anchor=r.observation.frontier.epoch->anchor;const auto& parent=out.records[i-1];Require(anchor.receipt==parent.receiptId&&anchor.recordFingerprint==parent.fingerprint&&anchor.nativeRow==parent.observation.pendingRow&&anchor.ordinal==ordinal&&anchor.sourcePrivateFingerprint==parent.observation.privateReadback.fingerprint);}const auto count=r.observation.frontier.trades.size();if(count>MaxHistoryTrades-ordinal)return {Code::Capacity,{}};ordinal+=count;Require(ordinal==r.observation.context.frontierOrdinal);}
 const auto collected=s.Collect(leaf);out.journals=collected.journals;out.coveredQuotes=collected.quotes;out.endPlayerRevision=collected.playerRevision;out.totalOrdinal=ordinal;Require(out.totalOrdinal==leaf.observation.context.frontierOrdinal&&out.coveredQuotes.size()==ordinal);snapshot.Commit();s.Guard();return {Code::Stored,std::move(out)};
 }catch(const Invalid&){return {Code::Corrupt,{}};}catch(const DbError& e){return {Failure(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}}
const char* Name(Code code)noexcept{switch(code){case Code::Stored:return "stored";case Code::Duplicate:return "duplicate";case Code::Missing:return "missing";case Code::Conflict:return "conflict";case Code::InvalidInput:return "invalid_input";case Code::Capacity:return "capacity";case Code::Busy:return "busy";case Code::Corrupt:return "corrupt";default:return "storage_failure";}}
}
