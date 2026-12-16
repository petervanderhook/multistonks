#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include "stock-swap.hpp"
#include <chrono>
#include <algorithm>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>

namespace stonks::custody {
namespace {
template<class T>bool Nonzero(const T& v){return std::any_of(v.begin(),v.end(),[](auto b){return b!=0;});}
struct Invalid{};void Need(bool v){if(!v)throw Invalid{};}
bool ValidSide(Side s){return s==Side::Buy||s==Side::Sell;}
bool ValidContext(const Context& c){return Nonzero(c.world)&&Nonzero(c.session)&&Nonzero(c.player);}
bool ValidIntent(const Intent& i){return Nonzero(i.quote)&&Nonzero(i.issuer)&&i.incarnation&&i.incarnation<=Max&&i.generation&&i.generation<=Max&&i.quantity&&i.quantity<=Max
 &&i.playerRevision<Max&&i.worldRevision<Max&&i.marketRevision&&i.marketRevision<=Max&&i.issuerRevision&&i.issuerRevision<Max&&ValidSide(i.side);}
bool ValidQuote(const Quote& q){return ValidContext(q.context)&&Nonzero(q.id)&&Nonzero(q.issuer)&&Nonzero(q.nativeInputFingerprint)&&q.incarnation&&q.incarnation<=Max&&q.generation&&q.generation<=Max
 &&q.playerRevision<Max&&q.worldRevision<Max&&q.marketRevision&&q.marketRevision<=Max&&q.issuerRevision&&q.issuerRevision<Max&&q.quantity&&q.quantity<=Max&&q.gross&&q.gross<=Max&&q.fee<=Max
 &&q.issuedAtMs<=q.expiresAtMs&&q.expiresAtMs<=Max&&q.expiresAtMs-q.issuedAtMs<=30000&&ValidSide(q.side)&&(q.side==Side::Buy?q.fee<=Max-q.gross:q.fee<=q.gross);}
Digest Hash(std::string_view s){Digest d{};Need(s.size()<=512*1024);if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(s.data())),static_cast<ULONG>(s.size()),d.data(),static_cast<ULONG>(d.size()))<0)throw std::runtime_error("Custody hash unavailable");return d;}
Key Random(){Key k{};if(BCryptGenRandom(nullptr,k.data(),static_cast<ULONG>(k.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0||!Nonzero(k))throw std::runtime_error("Custody receipt unavailable");return k;}
struct Writer {
 std::string s;void N(std::uint64_t n){for(unsigned i=0;i<8;++i)s.push_back(static_cast<char>((n>>(8*i))&255));}
 template<class T>void K(const T& k){s.append(reinterpret_cast<const char*>(k.data()),k.size());}
};
struct Reader {
 std::string_view s;std::size_t p=4;std::uint64_t N(){Need(p<=s.size()&&s.size()-p>=8);std::uint64_t n=0;for(unsigned i=0;i<8;++i)n|=static_cast<std::uint64_t>(static_cast<unsigned char>(s[p++]))<<(8*i);Need(n<=Max);return n;}
 template<std::size_t S>std::array<unsigned char,S>K(){Need(p<=s.size()&&s.size()-p>=S);std::array<unsigned char,S> k{};std::memcpy(k.data(),s.data()+p,S);p+=S;return k;}
};
std::string QuoteBytes(const Quote& q){Need(ValidQuote(q));Writer w;w.s="SCQ1";w.K(q.context.world);w.K(q.context.session);w.K(q.context.player);w.K(q.id);w.K(q.issuer);w.K(q.nativeInputFingerprint);
 for(auto n:{q.incarnation,q.generation,q.playerRevision,q.worldRevision,q.marketRevision,q.issuerRevision,q.quantity,q.gross,q.fee,q.issuedAtMs,q.expiresAtMs,static_cast<std::uint64_t>(q.side)})w.N(n);return w.s;}
Quote ReadQuote(std::string_view bytes){Need(bytes.starts_with("SCQ1"));Reader r{bytes};Quote q;q.context={r.K<16>(),r.K<16>(),r.K<16>()};q.id=r.K<16>();q.issuer=r.K<16>();q.nativeInputFingerprint=r.K<32>();
 q.incarnation=r.N();q.generation=r.N();q.playerRevision=r.N();q.worldRevision=r.N();q.marketRevision=r.N();q.issuerRevision=r.N();q.quantity=r.N();q.gross=r.N();q.fee=r.N();q.issuedAtMs=r.N();q.expiresAtMs=r.N();q.side=static_cast<Side>(r.N());Need(r.p==bytes.size()&&QuoteBytes(q)==bytes);return q;}
std::string IntentBytes(const Context& c,const Intent& i){Need(ValidContext(c)&&ValidIntent(i));Writer w;w.s="SCI1";w.K(c.world);w.K(c.player);w.K(i.quote);w.K(i.issuer);
 for(auto n:{i.incarnation,i.generation,i.quantity,i.playerRevision,i.worldRevision,i.marketRevision,i.issuerRevision,static_cast<std::uint64_t>(i.side)})w.N(n);return w.s;}
bool Matches(const Quote& q,const Context& c,const Intent& i){return q.context==c&&q.id==i.quote&&q.issuer==i.issuer&&q.incarnation==i.incarnation&&q.generation==i.generation&&q.quantity==i.quantity&&q.side==i.side
 &&q.playerRevision==i.playerRevision&&q.worldRevision==i.worldRevision&&q.marketRevision==i.marketRevision&&q.issuerRevision==i.issuerRevision;}
bool ValidReceipt(const Receipt& r){return Nonzero(r.id)&&Nonzero(r.world)&&Nonzero(r.player)&&Nonzero(r.quote)&&Nonzero(r.issuer)&&r.incarnation&&r.incarnation<=Max&&r.generation&&r.generation<=Max
 &&r.quantity&&r.quantity<=Max&&r.gross&&r.gross<=Max&&r.fee<=Max&&r.playerQuantity<=Max&&r.playerRevision<=Max&&r.worldRevision<=Max&&r.marketRevision&&r.marketRevision<=Max&&r.issuerRevision<=Max
 &&ValidSide(r.side)&&static_cast<unsigned>(r.outcome)<=static_cast<unsigned>(Outcome::Cancelled)&&r.custodyCommitted==(r.outcome==Outcome::Accepted)&&!r.walletValidated&&!r.nativeApplied&&!r.wholeActorReady;}
std::string ReceiptBytes(const Receipt& r){Need(ValidReceipt(r));Writer w;w.s="SCR1";for(const auto* k:{&r.id,&r.world,&r.player,&r.quote,&r.issuer})w.K(*k);
 for(auto n:{r.incarnation,r.generation,r.quantity,r.gross,r.fee,r.playerQuantity,r.playerRevision,r.worldRevision,r.marketRevision,r.issuerRevision,static_cast<std::uint64_t>(r.side),static_cast<std::uint64_t>(r.outcome),static_cast<std::uint64_t>(r.custodyCommitted)})w.N(n);w.N(0);return w.s;}
Receipt ReadReceipt(std::string_view bytes){Need(bytes.starts_with("SCR1"));Reader r{bytes};Receipt a;a.id=r.K<16>();a.world=r.K<16>();a.player=r.K<16>();a.quote=r.K<16>();a.issuer=r.K<16>();
 a.incarnation=r.N();a.generation=r.N();a.quantity=r.N();a.gross=r.N();a.fee=r.N();a.playerQuantity=r.N();a.playerRevision=r.N();a.worldRevision=r.N();a.marketRevision=r.N();a.issuerRevision=r.N();a.side=static_cast<Side>(r.N());a.outcome=static_cast<Outcome>(r.N());const auto accepted=r.N();Need(accepted<=1);a.custodyCommitted=accepted==1;Need(r.N()==0&&r.p==bytes.size()&&ReceiptBytes(a)==bytes);return a;}
std::string MarketBytes(std::uint64_t revision,std::span<const Issuer> items){Need(revision&&revision<=Max&&!items.empty()&&items.size()<=MaxIssuers);Writer w;w.s="SCM1";w.N(revision);w.N(items.size());Key previous{};
 for(const auto& i:items){Need(Nonzero(i.id)&&previous<i.id&&i.generation&&i.generation<=Max&&i.issued<=Max&&i.outsideOwned<=i.issued);w.K(i.id);w.N(i.generation);w.N(i.issued);w.N(i.outsideOwned);w.N(i.active?1:0);previous=i.id;}return w.s;}
bool ValidClosure(const Closure& c){
 if(!Nonzero(c.event)||!Nonzero(c.issuer)||!Nonzero(c.nativeFingerprint)||!c.generation||c.generation>Max||!c.issuerRevision||c.issuerRevision>=Max)return false;
 if(!c.merger)return true;const auto& m=*c.merger;
 if(!Nonzero(m.acquirer)||m.acquirer==c.issuer||!m.generation||m.generation>Max||!m.issuerRevision||m.issuerRevision>=Max||!m.issuedBefore||m.issuedBefore>m.issuedAfter||m.issuedAfter>Max||m.grants.size()>MaxPlayers)return false;
 Key previous{};for(const auto& g:m.grants){if(!Nonzero(g.player)||g.player<=previous||!g.incarnation||g.incarnation>Max||!g.sourceQuantity||g.sourceQuantity>Max||g.quantity>Max)return false;previous=g.player;}return true;
}
void ClosureBytes(Writer& w,const Closure& c,bool extended=false){Need(ValidClosure(c));w.K(c.event);w.K(c.issuer);w.K(c.nativeFingerprint);w.N(c.generation);w.N(c.issuerRevision);
 if(!extended){Need(!c.merger);return;}w.N(c.merger?1:0);if(!c.merger)return;const auto& m=*c.merger;
 w.K(m.acquirer);for(const auto n:{m.generation,m.issuerRevision,m.issuedBefore,m.issuedAfter})w.N(n);w.N(m.grants.size());
 for(const auto& g:m.grants){w.K(g.player);w.N(g.incarnation);w.N(g.sourceQuantity);w.N(g.quantity);}
}
std::string ClosureBytes(const ClosureRecord& c){Need(Nonzero(c.world)&&c.worldRevision&&c.worldRevision<=Max&&c.marketRevision&&c.marketRevision<=Max&&c.positions.size()<=MaxPlayers);
 const bool extended=c.source.merger.has_value();Writer w;w.s=extended?"SCC2":"SCC1";w.K(c.world);ClosureBytes(w,c.source,extended);w.N(c.worldRevision);w.N(c.marketRevision);w.N(c.positions.size());Key previous{};
 if(extended)Need(c.positions.size()==c.source.merger->grants.size());
 for(const auto& p:c.positions){Need(previous<p.player&&Nonzero(p.player)&&p.incarnation&&p.incarnation<=Max&&p.playerRevision&&p.playerRevision<=Max&&p.quantity&&p.quantity<=Max);w.K(p.player);w.N(p.incarnation);w.N(p.playerRevision);w.N(p.quantity);
  if(extended){const auto& grants=c.source.merger->grants;const auto g=std::find_if(grants.begin(),grants.end(),[&](const auto& g){return g.player==p.player;});
   Need(g!=grants.end()&&g->incarnation==p.incarnation&&g->sourceQuantity==p.quantity&&p.acquirerBefore<=Max&&p.acquirerAfter<=Max&&p.acquirerAfter>=p.acquirerBefore&&p.acquirerAfter-p.acquirerBefore==g->quantity);w.N(p.acquirerBefore);w.N(p.acquirerAfter);
  }else Need(!p.acquirerBefore&&!p.acquirerAfter);previous=p.player;}Need(w.s.size()<=24576);return w.s;}
ClosureRecord ReadClosureBytes(std::string_view bytes){const bool extended=bytes.starts_with("SCC2");Need(extended||bytes.starts_with("SCC1"));Reader r{bytes};ClosureRecord c;c.world=r.K<16>();c.source.event=r.K<16>();c.source.issuer=r.K<16>();c.source.nativeFingerprint=r.K<32>();c.source.generation=r.N();c.source.issuerRevision=r.N();
 if(extended){Need(r.N()==1);Merger m;m.acquirer=r.K<16>();m.generation=r.N();m.issuerRevision=r.N();m.issuedBefore=r.N();m.issuedAfter=r.N();const auto count=r.N();Need(count<=MaxPlayers);for(std::uint64_t i=0;i<count;++i)m.grants.push_back({r.K<16>(),r.N(),r.N(),r.N()});c.source.merger=std::move(m);}
 c.worldRevision=r.N();c.marketRevision=r.N();const auto count=r.N();Need(count<=MaxPlayers);
 for(std::uint64_t i=0;i<count;++i){ClosedPosition p{r.K<16>(),r.N(),r.N(),r.N()};if(extended){p.acquirerBefore=r.N();p.acquirerAfter=r.N();}c.positions.push_back(p);}Need(r.p==bytes.size()&&ClosureBytes(c)==bytes);return c;}
Digest SourceDigest(const Key& world,const Key& host,const ClosureSource& c){Need(Nonzero(c.event)&&Nonzero(c.issuer)&&c.generation&&c.generation<=Max&&!c.observation.empty()&&c.observation.size()<=4096&&c.observation.find('\0')==std::string::npos);
 Writer w;w.s="SCNS1";w.K(world);w.K(host);w.K(c.event);w.K(c.issuer);w.N(c.generation);w.s+=c.observation;return Hash(w.s);}
std::string Hex(const Key& k){static constexpr char h[]="0123456789abcdef";std::string s;for(auto b:k){s+=h[b>>4];s+=h[b&15];}return s;}
struct sqlite3;struct sqlite3_stmt;struct DbError{int code;};
Code Error(int n){return (n&255)==5||(n&255)==6?Code::Busy:Code::StorageFailure;}
struct Api {
 HMODULE module=nullptr;int(*open)(const char*,sqlite3**,int,const char*)=nullptr;int(*close)(sqlite3*)=nullptr;
 int(*exec)(sqlite3*,const char*,int(*)(void*,int,char**,char**),void*,char**)=nullptr;
 int(*prepare)(sqlite3*,const char*,int,sqlite3_stmt**,const char**)=nullptr;int(*step)(sqlite3_stmt*)=nullptr;int(*finalize)(sqlite3_stmt*)=nullptr;
 int(*bindBlob)(sqlite3_stmt*,int,const void*,int,void(*)(void*))=nullptr;int(*bindInt)(sqlite3_stmt*,int,std::int64_t)=nullptr;
 const void*(*columnBlob)(sqlite3_stmt*,int)=nullptr;int(*columnBytes)(sqlite3_stmt*,int)=nullptr;int(*columnType)(sqlite3_stmt*,int)=nullptr;std::int64_t(*columnInt)(sqlite3_stmt*,int)=nullptr;
 int(*busy)(sqlite3*,int)=nullptr;int(*limit)(sqlite3*,int,int)=nullptr;
 template<class T>void Load(T& f,const char* n){f=reinterpret_cast<T>(GetProcAddress(module,n));if(!f)throw std::runtime_error("System custody SQLite API unavailable");}
 Api(){module=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!module)throw std::runtime_error("System custody SQLite unavailable");try{
 Load(open,"sqlite3_open_v2");Load(close,"sqlite3_close_v2");Load(exec,"sqlite3_exec");Load(prepare,"sqlite3_prepare_v2");Load(step,"sqlite3_step");Load(finalize,"sqlite3_finalize");Load(bindBlob,"sqlite3_bind_blob");Load(bindInt,"sqlite3_bind_int64");Load(columnBlob,"sqlite3_column_blob");Load(columnBytes,"sqlite3_column_bytes");Load(columnType,"sqlite3_column_type");Load(columnInt,"sqlite3_column_int64");Load(busy,"sqlite3_busy_timeout");Load(limit,"sqlite3_limit");}catch(...){FreeLibrary(module);module=nullptr;throw;}}
 ~Api(){if(module)FreeLibrary(module);}
};
void Exec(Api& a,sqlite3* db,const char* sql){const auto n=a.exec(db,sql,nullptr,nullptr,nullptr);if(n)throw DbError{n};}
struct Statement {
 Api& a;sqlite3_stmt* s=nullptr;Statement(Api& api,sqlite3* db,const char* sql):a(api){const auto n=a.prepare(db,sql,-1,&s,nullptr);if(n){if(s)a.finalize(s);throw DbError{n};}}
 ~Statement(){a.finalize(s);}void N(int i,std::uint64_t n){Need(n<=Max);const auto rc=a.bindInt(s,i,static_cast<std::int64_t>(n));if(rc)throw DbError{rc};}
 void B(int i,std::string_view b){Need(b.size()<=24576);const auto rc=a.bindBlob(s,i,b.data(),static_cast<int>(b.size()),reinterpret_cast<void(*)(void*)>(static_cast<std::intptr_t>(-1)));if(rc)throw DbError{rc};}
 template<class T>void K(int i,const T& k){B(i,{reinterpret_cast<const char*>(k.data()),k.size()});}
 bool Next(){const auto n=a.step(s);if(n==100)return true;if(n==101)return false;throw DbError{n};}void Run(){Need(!Next());}
 std::uint64_t N(int i){Need(a.columnType(s,i)==1);const auto n=a.columnInt(s,i);Need(n>=0&&static_cast<std::uint64_t>(n)<=Max);return static_cast<std::uint64_t>(n);}
 std::string B(int i,std::size_t max){Need(a.columnType(s,i)==4);const auto size=a.columnBytes(s,i);const auto* p=static_cast<const char*>(a.columnBlob(s,i));Need(size>0&&static_cast<std::size_t>(size)<=max&&p);return {p,static_cast<std::size_t>(size)};}
 template<std::size_t S>std::array<unsigned char,S>K(int i){const auto b=B(i,S);Need(b.size()==S);std::array<unsigned char,S> k{};std::memcpy(k.data(),b.data(),S);return k;}
};
struct Transaction {Api& a;sqlite3* db;bool done=false;Transaction(Api& x,sqlite3* d):a(x),db(d){Exec(a,db,"BEGIN IMMEDIATE");}~Transaction(){if(!done)try{Exec(a,db,"ROLLBACK");}catch(...){}}void Commit(){Exec(a,db,"COMMIT");done=true;}};
struct ReadTransaction {Api& a;sqlite3* db;bool done=false;ReadTransaction(Api& x,sqlite3* d):a(x),db(d){Exec(a,db,"BEGIN");}~ReadTransaction(){if(!done)try{Exec(a,db,"ROLLBACK");}catch(...){}}void Commit(){Exec(a,db,"COMMIT");done=true;}};
std::uint64_t Scalar(Api& a,sqlite3* db,const char* sql){Statement q(a,db,sql);Need(q.Next());return q.N(0);}
// Identical immutable payload under two different IDs. Neither ID can be
// executed as a standalone public-market order, even on a cold reopen.
struct Sale {
 Quote sell,buy;
 bool Valid()const{
  return ValidQuote(sell)&&ValidQuote(buy)&&sell.side==Side::Sell&&buy.side==Side::Buy
   &&sell.context.world==buy.context.world&&sell.context.session==buy.context.session
   &&sell.context.player!=buy.context.player&&sell.id!=buy.id
   &&sell.issuer==buy.issuer&&sell.generation==buy.generation
   &&sell.quantity==buy.quantity&&sell.gross==buy.gross&&!sell.fee&&!buy.fee
   &&sell.worldRevision==buy.worldRevision&&sell.marketRevision==buy.marketRevision
   &&sell.issuerRevision==buy.issuerRevision&&sell.issuedAtMs==buy.issuedAtMs&&sell.expiresAtMs==buy.expiresAtMs;
 }
 std::string Bytes()const{Need(Valid());return "SCP1"+QuoteBytes(sell)+QuoteBytes(buy);}
 static Sale Read(std::string_view bytes){
  Need(bytes.starts_with("SCP1")&&bytes.size()>4);
  const auto size=(bytes.size()-4)/2;
  Sale value{ReadQuote(bytes.substr(4,size)),ReadQuote(bytes.substr(4+size))};
  Need(value.Valid());return value;
 }
 Quote For(const Key& id)const{Need(id==sell.id||id==buy.id);return id==sell.id?sell:buy;}
};
Intent ExactIntent(const Quote& q){
 return {q.id,q.issuer,q.incarnation,q.generation,q.quantity,q.playerRevision,q.worldRevision,q.marketRevision,q.issuerRevision,q.side};
}
std::uint64_t Owned(const Player& player,const Quote& q){
 for(const auto& p:player.positions)if(p.issuer==q.issuer&&p.generation==q.generation)return p.quantity;
 return 0;
}
}
struct Store::Impl {
 Api api;sqlite3* db=nullptr;
 // Only live execution approvals are volatile. The actual reservation
 // remains in the owner's journal until it gets its individual receipt.
 std::map<Key,Key> saleReady;
 Result SettleSale(const Sale&,const Intent&,const World&,std::uint64_t,bool cancel,bool awaitSave);
 explicit Impl(const std::filesystem::path& path,bool readOnly=false){if(!path.is_absolute())throw std::runtime_error("Custody path must be absolute");const auto p=path.u8string();const auto opened=api.open(reinterpret_cast<const char*>(p.c_str()),&db,(readOnly?1:2|4)|0x10000,nullptr);if(opened){if(db)api.close(db);db=nullptr;throw std::runtime_error("Custody store unavailable");}
 if(readOnly){try{
  Exec(api,db,"PRAGMA trusted_schema=OFF;PRAGMA query_only=ON;");
  const auto schema=Scalar(api,db,"PRAGMA user_version");
  Need(Scalar(api,db,"PRAGMA application_id")==0x53435331&&(schema>=5&&schema<=7));
  return;
 }catch(...){api.close(db);db=nullptr;throw;}}
 try{api.busy(db,25);api.limit(db,0,32768);Exec(api,db,"PRAGMA foreign_keys=ON; PRAGMA trusted_schema=OFF; PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL;");const auto app=Scalar(api,db,"PRAGMA application_id"),schema=Scalar(api,db,"PRAGMA user_version");if(!app){Need(!schema&&Scalar(api,db,"SELECT count(*) FROM sqlite_master WHERE name NOT LIKE 'sqlite_%'")==0);Transaction t(api,db);Exec(api,db,
 "CREATE TABLE world(singleton INTEGER PRIMARY KEY CHECK(singleton=1),id BLOB NOT NULL CHECK(length(id)=16),host BLOB NOT NULL CHECK(length(host)=16),revision INTEGER NOT NULL CHECK(typeof(revision)='integer' AND revision BETWEEN 0 AND 9007199254740991),market_revision INTEGER NOT NULL CHECK(typeof(market_revision)='integer' AND market_revision BETWEEN 0 AND 9007199254740991),frame BLOB);"
 "CREATE TABLE players(id BLOB PRIMARY KEY CHECK(length(id)=16),incarnation INTEGER NOT NULL CHECK(typeof(incarnation)='integer' AND incarnation BETWEEN 1 AND 9007199254740991),revision INTEGER NOT NULL CHECK(typeof(revision)='integer' AND revision BETWEEN 0 AND 9007199254740991)) WITHOUT ROWID;"
 "CREATE TABLE issuers(id BLOB PRIMARY KEY CHECK(length(id)=16),generation INTEGER NOT NULL CHECK(typeof(generation)='integer' AND generation BETWEEN 1 AND 9007199254740991),revision INTEGER NOT NULL CHECK(typeof(revision)='integer' AND revision BETWEEN 1 AND 9007199254740991),issued INTEGER NOT NULL CHECK(typeof(issued)='integer' AND issued BETWEEN 0 AND 9007199254740991),outside INTEGER NOT NULL CHECK(typeof(outside)='integer' AND outside BETWEEN 0 AND issued),active INTEGER NOT NULL CHECK(active IN(0,1))) WITHOUT ROWID;"
 "CREATE TABLE positions(player BLOB NOT NULL REFERENCES players(id),issuer BLOB NOT NULL REFERENCES issuers(id),generation INTEGER NOT NULL CHECK(typeof(generation)='integer' AND generation BETWEEN 1 AND 9007199254740991),quantity INTEGER NOT NULL CHECK(typeof(quantity)='integer' AND quantity BETWEEN 1 AND 9007199254740991),PRIMARY KEY(player,issuer)) WITHOUT ROWID;"
 "CREATE TABLE quotes(id BLOB PRIMARY KEY CHECK(length(id)=16),payload BLOB NOT NULL CHECK(length(payload) BETWEEN 1 AND 1024)) WITHOUT ROWID;"
 "CREATE TABLE receipts(quote BLOB PRIMARY KEY REFERENCES quotes(id),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32),payload BLOB NOT NULL CHECK(length(payload) BETWEEN 1 AND 1024)) WITHOUT ROWID;"
 "CREATE TRIGGER quotes_no_update BEFORE UPDATE ON quotes BEGIN SELECT RAISE(ABORT,'Immutable custody quote'); END;CREATE TRIGGER quotes_no_delete BEFORE DELETE ON quotes BEGIN SELECT RAISE(ABORT,'Immutable custody quote'); END;"
 "CREATE TRIGGER receipts_no_update BEFORE UPDATE ON receipts BEGIN SELECT RAISE(ABORT,'Immutable custody receipt'); END;CREATE TRIGGER receipts_no_delete BEFORE DELETE ON receipts BEGIN SELECT RAISE(ABORT,'Immutable custody receipt'); END;"
 "PRAGMA application_id=0x53435331;PRAGMA user_version=1;");t.Commit();}else Need(app==0x53435331&&(schema>=1&&schema<=7));
 if(schema<2){Transaction t(api,db);Exec(api,db,
 "ALTER TABLE players ADD COLUMN retired INTEGER NOT NULL DEFAULT 0 CHECK(retired IN(0,1));"
 "CREATE TABLE retirements(player BLOB NOT NULL REFERENCES players(id),incarnation INTEGER NOT NULL CHECK(incarnation BETWEEN 1 AND 9007199254740991),player_revision INTEGER NOT NULL CHECK(player_revision BETWEEN 1 AND 9007199254740991),world_revision INTEGER NOT NULL CHECK(world_revision BETWEEN 1 AND 9007199254740991),PRIMARY KEY(player,incarnation)) WITHOUT ROWID;"
 "CREATE TABLE retired_positions(player BLOB NOT NULL,incarnation INTEGER NOT NULL,issuer BLOB NOT NULL CHECK(length(issuer)=16),generation INTEGER NOT NULL CHECK(generation BETWEEN 1 AND 9007199254740991),quantity INTEGER NOT NULL CHECK(quantity BETWEEN 1 AND 9007199254740991),PRIMARY KEY(player,incarnation,issuer),FOREIGN KEY(player,incarnation) REFERENCES retirements(player,incarnation)) WITHOUT ROWID;"
 "CREATE TRIGGER retirements_no_update BEFORE UPDATE ON retirements BEGIN SELECT RAISE(ABORT,'Immutable custody retirement'); END;CREATE TRIGGER retirements_no_delete BEFORE DELETE ON retirements BEGIN SELECT RAISE(ABORT,'Immutable custody retirement'); END;"
 "CREATE TRIGGER retired_positions_no_update BEFORE UPDATE ON retired_positions BEGIN SELECT RAISE(ABORT,'Immutable retired position'); END;CREATE TRIGGER retired_positions_no_delete BEFORE DELETE ON retired_positions BEGIN SELECT RAISE(ABORT,'Immutable retired position'); END;"
 "PRAGMA user_version=2;");t.Commit();}
 if(schema<3){Transaction t(api,db);Exec(api,db,
 "CREATE TABLE company_closures(event BLOB PRIMARY KEY CHECK(length(event)=16),issuer BLOB NOT NULL UNIQUE CHECK(length(issuer)=16),request BLOB NOT NULL CHECK(length(request)=32),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32),payload BLOB NOT NULL CHECK(length(payload) BETWEEN 1 AND 24576)) WITHOUT ROWID;"
 "CREATE TRIGGER company_closures_no_update BEFORE UPDATE ON company_closures BEGIN SELECT RAISE(ABORT,'Immutable company closure'); END;CREATE TRIGGER company_closures_no_delete BEFORE DELETE ON company_closures BEGIN SELECT RAISE(ABORT,'Immutable company closure'); END;"
 "PRAGMA user_version=3;");t.Commit();}
 if(schema<4){Transaction t(api,db);Exec(api,db,
 "CREATE TABLE company_closure_sources(event BLOB PRIMARY KEY CHECK(length(event)=16),issuer BLOB NOT NULL CHECK(length(issuer)=16),generation INTEGER NOT NULL CHECK(generation BETWEEN 1 AND 9007199254740991),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32),observation BLOB NOT NULL CHECK(length(observation) BETWEEN 1 AND 4096)) WITHOUT ROWID;"
 "CREATE TRIGGER company_closure_sources_no_update BEFORE UPDATE ON company_closure_sources BEGIN SELECT RAISE(ABORT,'Immutable native company source'); END;CREATE TRIGGER company_closure_sources_no_delete BEFORE DELETE ON company_closure_sources BEGIN SELECT RAISE(ABORT,'Immutable native company source'); END;"
 "PRAGMA user_version=4;");t.Commit();}
 if(schema<5){Transaction t(api,db);Exec(api,db,
 "CREATE TABLE property_catalog(singleton INTEGER PRIMARY KEY CHECK(singleton=1),generation INTEGER NOT NULL CHECK(generation BETWEEN 1 AND 9007199254740991),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32));"
 "CREATE TABLE property_pools(region INTEGER NOT NULL CHECK(region BETWEEN 0 AND 4),commercial INTEGER NOT NULL CHECK(commercial IN(0,1)),capacity INTEGER NOT NULL CHECK(capacity BETWEEN 0 AND 9007199254740991),PRIMARY KEY(region,commercial)) WITHOUT ROWID;"
 "CREATE TABLE property_offers(id BLOB PRIMARY KEY CHECK(length(id)=16),slot INTEGER UNIQUE NOT NULL CHECK(slot BETWEEN 0 AND 199),region INTEGER NOT NULL CHECK(region BETWEEN 0 AND 4),commercial INTEGER NOT NULL CHECK(commercial IN(0,1)),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32)) WITHOUT ROWID;"
 "CREATE TABLE property_allocations(id BLOB PRIMARY KEY CHECK(length(id)=16),request BLOB UNIQUE NOT NULL CHECK(length(request)=16),offer BLOB NOT NULL CHECK(length(offer)=16),player BLOB NOT NULL REFERENCES players(id),incarnation INTEGER NOT NULL CHECK(incarnation BETWEEN 1 AND 9007199254740991),generation INTEGER NOT NULL CHECK(generation BETWEEN 1 AND 9007199254740991),slot INTEGER NOT NULL CHECK(slot BETWEEN 0 AND 199),region INTEGER NOT NULL CHECK(region BETWEEN 0 AND 4),commercial INTEGER NOT NULL CHECK(commercial IN(0,1)),fingerprint BLOB NOT NULL CHECK(length(fingerprint)=32),state INTEGER NOT NULL CHECK(state BETWEEN 0 AND 2),release INTEGER NOT NULL CHECK(release BETWEEN 0 AND 3),CHECK((state=2 AND release>0) OR (state<2 AND release=0))) WITHOUT ROWID;"
 "CREATE UNIQUE INDEX property_one_active_offer ON property_allocations(offer) WHERE state<2;CREATE INDEX property_pool_usage ON property_allocations(region,commercial,state);CREATE INDEX property_owner ON property_allocations(player,incarnation,state);"
 "PRAGMA user_version=5;");t.Commit();}
 if(schema<6){Transaction t(api,db);Exec(api,db,
 "CREATE TABLE IF NOT EXISTS shop_claims(slot INTEGER PRIMARY KEY CHECK(slot BETWEEN 0 AND 43),session BLOB NOT NULL CHECK(length(session)=16),"
 "player BLOB NOT NULL REFERENCES players(id),incarnation INTEGER NOT NULL CHECK(incarnation BETWEEN 1 AND 9007199254740991),"
 "request BLOB NOT NULL CHECK(length(request)=16),listing BLOB NOT NULL CHECK(length(listing)=16),sold INTEGER NOT NULL CHECK(sold IN(0,1)));"
 "PRAGMA user_version=6;");t.Commit();}
 if(schema<7){Transaction t(api,db);Exec(api,db,
 "CREATE TABLE IF NOT EXISTS stock_splits("
 "player BLOB NOT NULL REFERENCES players(id),incarnation INTEGER NOT NULL,player_revision INTEGER NOT NULL,"
 "world_revision INTEGER NOT NULL,market_revision INTEGER NOT NULL,day INTEGER NOT NULL CHECK(day BETWEEN 1 AND 4000000),"
 "issuer BLOB NOT NULL CHECK(length(issuer)=16),generation INTEGER NOT NULL,factor INTEGER NOT NULL CHECK(factor BETWEEN 2 AND 100),"
 "reverse INTEGER NOT NULL CHECK(reverse IN (0,1)),before_qty INTEGER NOT NULL CHECK(before_qty>0),after_qty INTEGER NOT NULL CHECK(after_qty>0),"
 "PRIMARY KEY(player,incarnation,player_revision),UNIQUE(player,incarnation,issuer,day));"
 "CREATE TRIGGER IF NOT EXISTS stock_splits_no_update BEFORE UPDATE ON stock_splits BEGIN SELECT RAISE(ABORT,'Immutable split'); END;"
 "CREATE TRIGGER IF NOT EXISTS stock_splits_no_delete BEFORE DELETE ON stock_splits BEGIN SELECT RAISE(ABORT,'Immutable split'); END;"
 "PRAGMA user_version=7;");t.Commit();}
 Exec(api,db,"CREATE TABLE IF NOT EXISTS stock_transfers("
   "player BLOB NOT NULL REFERENCES players(id),incarnation INTEGER NOT NULL,player_revision INTEGER NOT NULL,"
   "world_revision INTEGER NOT NULL,market_revision INTEGER NOT NULL,day INTEGER NOT NULL,"
   "issuer BLOB NOT NULL,generation INTEGER NOT NULL,slot INTEGER NOT NULL CHECK(slot BETWEEN 0 AND 29),"
   "before_qty INTEGER NOT NULL CHECK(before_qty>=0),after_qty INTEGER NOT NULL CHECK(after_qty>=0),"
   "PRIMARY KEY(player,incarnation,player_revision));");
 Exec(api,db,"CREATE TABLE IF NOT EXISTS player_trades("
   "id BLOB PRIMARY KEY CHECK(length(id)=16),world_revision INTEGER NOT NULL UNIQUE,day INTEGER NOT NULL,"
   "a BLOB NOT NULL REFERENCES players(id),inc_a INTEGER NOT NULL,b BLOB NOT NULL REFERENCES players(id),inc_b INTEGER NOT NULL,"
   "terms BLOB NOT NULL CHECK(length(terms) BETWEEN 1 AND 1024),assets BLOB CHECK(length(assets) BETWEEN 1 AND 8192)) WITHOUT ROWID;"
   "CREATE INDEX IF NOT EXISTS trades_a ON player_trades(a,inc_a,world_revision);"
   "CREATE INDEX IF NOT EXISTS trades_b ON player_trades(b,inc_b,world_revision);");
 }catch(...){api.close(db);db=nullptr;throw;}}
 ~Impl(){if(db)api.close(db);}
 std::optional<World> WorldRow(){Statement q(api,db,"SELECT id,host,revision,market_revision FROM world WHERE singleton=1");if(!q.Next())return {};World w{q.K<16>(0),q.K<16>(1),q.N(2),q.N(3)};Need(Nonzero(w.world)&&Nonzero(w.host));return w;}
 std::optional<Player> PlayerRow(const Key& player){Statement q(api,db,"SELECT incarnation,revision,retired FROM players WHERE id=?1");q.K(1,player);if(!q.Next())return {};Player p{q.N(0),q.N(1),{},q.N(2)!=0};Statement rows(api,db,"SELECT issuer,generation,quantity FROM positions WHERE player=?1 ORDER BY issuer");rows.K(1,player);while(rows.Next()){Need(p.positions.size()<MaxIssuers);p.positions.push_back({rows.K<16>(0),rows.N(1),rows.N(2)});}Need(!p.retired||p.positions.empty());return p;}
 std::optional<IssuerState> IssuerRow(const Key& id){Statement q(api,db,"SELECT generation,revision,issued,outside,active FROM issuers WHERE id=?1");q.K(1,id);if(!q.Next())return {};IssuerState i;i.id=id;i.generation=q.N(0);i.revision=q.N(1);i.issued=q.N(2);i.outsideOwned=q.N(3);const auto active=q.N(4);Need(active<=1);i.active=active==1;
 Statement total(api,db,"SELECT COALESCE(SUM(quantity),0),COALESCE(SUM(CASE WHEN generation!=?2 THEN quantity ELSE 0 END),0) FROM positions WHERE issuer=?1");total.K(1,id);total.N(2,i.generation);Need(total.Next());i.playerOwned=total.N(0);Need(total.N(1)==0&&i.outsideOwned<=i.issued&&i.playerOwned<=i.issued-i.outsideOwned);i.available=i.issued-i.outsideOwned-i.playerOwned;return i;}
 void WorldRevision(std::uint64_t revision){Statement q(api,db,"UPDATE world SET revision=?1 WHERE singleton=1");q.N(1,revision);q.Run();}
 std::optional<ClosureRecord> ClosureRow(const Key& event){try{Statement q(api,db,"SELECT issuer,fingerprint,payload FROM company_closures WHERE event=?1");q.K(1,event);if(!q.Next())return {};
  const auto bytes=q.B(2,24576);Need(Hash(bytes)==q.K<32>(1));auto c=ReadClosureBytes(bytes);Need(c.source.event==event&&c.source.issuer==q.K<16>(0));return c;
  }catch(const Invalid&){throw std::runtime_error("Corrupt company closure");}}
 std::optional<ClosureSource> SourceRow(const Key& event){try{Statement q(api,db,"SELECT issuer,generation,fingerprint,observation FROM company_closure_sources WHERE event=?1");q.K(1,event);if(!q.Next())return {};
  const auto w=WorldRow();Need(w.has_value());ClosureSource c{event,q.K<16>(0),q.N(1),q.K<32>(2),q.B(3,4096)};Need(SourceDigest(w->world,w->host,c)==c.fingerprint);return c;
  }catch(const Invalid&){throw std::runtime_error("Corrupt native company source");}}
 // Keep the player revisions and every position in the same transaction as
 // the new supply. This includes absent players. A split cannot mint shares
 // beyond the post-split float even if several tiny positions round up.
 Code ScalePositions(const StockSplit& split,const IssuerState& old,const Issuer& next,std::uint64_t worldRevision,std::uint64_t marketRevision){
  if(!split.day||split.day>4000000)return Code::InvalidInput;
  if(!old.active||!next.active||split.generation!=old.generation||next.generation!=old.generation||
     split.before!=old.issued||!split.before||!next.issued||split.Scale(split.before)!=next.issued||
     old.issued==next.issued)return Code::Conflict;
  struct Adjustment {Key player;std::uint64_t count,revision,incarnation,before;};
  std::vector<Adjustment> changes;
  Statement rows(api,db,"SELECT p.player,p.quantity,a.revision,a.retired,a.incarnation FROM positions p JOIN players a ON a.id=p.player WHERE p.issuer=?1 ORDER BY p.player");
  rows.K(1,split.issuer);
  auto free=next.issued-next.outsideOwned;
  while(rows.Next()){
   Need(changes.size()<MaxPlayers&&rows.N(3)==0);
   const auto count=split.Scale(rows.N(1));
   if(!count||count>free||rows.N(2)>=Max)return Code::Capacity;
   changes.push_back({rows.K<16>(0),count,rows.N(2)+1,rows.N(4),rows.N(1)});
   free-=count;
  }
  for(const auto& a:changes){
   Statement evidence(api,db,"INSERT INTO stock_splits VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12)");
   evidence.K(1,a.player);evidence.N(2,a.incarnation);evidence.N(3,a.revision);
   evidence.N(4,worldRevision);evidence.N(5,marketRevision);evidence.N(6,split.day);
   evidence.K(7,split.issuer);evidence.N(8,split.generation);evidence.N(9,split.factor);
   evidence.N(10,split.reverse?1:0);evidence.N(11,a.before);evidence.N(12,a.count);evidence.Run();
   Statement position(api,db,"UPDATE positions SET quantity=?3 WHERE player=?1 AND issuer=?2");
   position.K(1,a.player);position.K(2,split.issuer);position.N(3,a.count);position.Run();
   Statement owner(api,db,"UPDATE players SET revision=?2 WHERE id=?1");
   owner.K(1,a.player);owner.N(2,a.revision);owner.Run();
  }
  return Code::Committed;
 }
 // Caller owns BEGIN IMMEDIATE and commits only after any closure records and
 // position dispositions succeed. Ordinary publication uses this exact path.
 Code Publish(std::uint64_t expected,std::uint64_t marketRevision,const std::vector<Issuer>& items,const std::string& frame,std::span<const StockSplit> splits){const auto w=WorldRow();Need(w.has_value());
  if(w->marketRevision==marketRevision){Statement q(api,db,"SELECT frame FROM world WHERE singleton=1");Need(q.Next());return q.B(0,8192)==frame?Code::Duplicate:Code::Conflict;}
  if(w->revision!=expected||marketRevision<w->marketRevision)return Code::Stale;if(w->revision>=Max)return Code::InvalidInput;
  if(splits.size()>items.size())return Code::InvalidInput;
  for(std::size_t n=0;n<splits.size();++n){
   const auto& s=splits[n];
   if(std::none_of(items.begin(),items.end(),[&](const auto& i){return i.id==s.issuer;}))return Code::Conflict;
   for(std::size_t k=0;k<n;++k)if(splits[k].issuer==s.issuer)return Code::InvalidInput;
  }
  // An opaque generation once closed must never regain supply, even after it
  // leaves the live registry. A genuinely new native issuer has a new ID.
  for(const auto& i:items){Statement closed(api,db,"SELECT event FROM company_closures WHERE issuer=?1");closed.K(1,i.id);if(closed.Next()){
    const auto record=ClosureRow(closed.K<16>(0));Need(record.has_value());if(i.active||i.issued||i.outsideOwned||i.generation!=record->source.generation)return Code::Conflict;}}
  std::vector<Key> old;Statement rows(api,db,"SELECT id FROM issuers");while(rows.Next()){Need(old.size()<MaxIssuers);old.push_back(rows.K<16>(0));}
  for(const auto& id:old){const auto found=std::find_if(items.begin(),items.end(),[&](const auto& i){return i.id==id;});if(found==items.end()){const auto previous=IssuerRow(id);Need(previous.has_value());if(previous->playerOwned)return Code::Conflict;Statement q(api,db,"DELETE FROM issuers WHERE id=?1");q.K(1,id);q.Run();}}
  for(const auto& i:items){const auto previous=IssuerRow(i.id);std::uint64_t revision=1;
   const auto split=std::find_if(splits.begin(),splits.end(),[&](const auto& s){return s.issuer==i.id;});
   if(split!=splits.end()){
    if(!previous)return Code::Conflict;
    const auto applied=ScalePositions(*split,*previous,i,w->revision+1,marketRevision);
    if(applied!=Code::Committed)return applied;
   }else if(previous&&previous->playerOwned>i.issued-i.outsideOwned)return Code::Conflict;
   if(previous){if(previous->generation!=i.generation&&previous->playerOwned)return Code::Conflict;
   const auto& oldIssuer=static_cast<const Issuer&>(*previous);revision=previous->revision;if(oldIssuer!=i){if(revision>=Max)return Code::InvalidInput;++revision;}}
   Statement q(api,db,"INSERT INTO issuers VALUES(?1,?2,?3,?4,?5,?6) ON CONFLICT(id) DO UPDATE SET generation=excluded.generation,revision=excluded.revision,issued=excluded.issued,outside=excluded.outside,active=excluded.active");q.K(1,i.id);q.N(2,i.generation);q.N(3,revision);q.N(4,i.issued);q.N(5,i.outsideOwned);q.N(6,i.active?1:0);q.Run();}
  Statement update(api,db,"UPDATE world SET revision=?1,market_revision=?2,frame=?3 WHERE singleton=1");update.N(1,w->revision+1);update.N(2,marketRevision);update.B(3,frame);update.Run();return Code::Committed;
 }
 Result Executed(const Context& c,const Intent& intent){
  Statement prior(api,db,"SELECT fingerprint,payload FROM receipts WHERE quote=?1");prior.K(1,intent.quote);if(!prior.Next())return {Code::Missing,{}};
  if(prior.K<32>(0)!=Hash(IntentBytes(c,intent)))return {Code::Conflict,{}};
  auto receipt=ReadReceipt(prior.B(1,1024));Statement original(api,db,"SELECT payload FROM quotes WHERE id=?1");original.K(1,intent.quote);Need(original.Next());
  const auto payload=original.B(0,1024);
  const auto quote=payload.starts_with("SCP1")?Sale::Read(payload).For(intent.quote):ReadQuote(payload);
  // Session is delivery ownership, excluded from the durable semantic key.
  // The adapter authenticates the CURRENT session; original quote data and
  // all result economics remain immutable across a reconnect/current market.
  Need(Matches(quote,{c.world,quote.context.session,c.player},intent)
   &&receipt.world==c.world&&receipt.player==c.player&&receipt.quote==intent.quote
   &&receipt.issuer==intent.issuer&&receipt.incarnation==intent.incarnation&&receipt.generation==intent.generation
   &&receipt.quantity==intent.quantity&&receipt.side==intent.side&&receipt.gross==quote.gross&&receipt.fee==quote.fee);
  if(receipt.custodyCommitted)Need(receipt.playerRevision==quote.playerRevision+1&&receipt.worldRevision==quote.worldRevision+1
   &&receipt.issuerRevision==quote.issuerRevision+1&&receipt.marketRevision==quote.marketRevision);
  return {Code::Duplicate,receipt};
 }
};
Store::Store(const std::filesystem::path& p):impl_(std::make_unique<Impl>(p)){}Store::~Store()=default;
Code Store::Configure(const Key& world,const Key& host){try{if(!Nonzero(world)||!Nonzero(host))return Code::InvalidInput;auto& d=*impl_;Transaction t(d.api,d.db);if(auto w=d.WorldRow())return w->world==world&&w->host==host?Code::Duplicate:Code::Conflict;Statement q(d.api,d.db,"INSERT INTO world VALUES(1,?1,?2,0,0,NULL)");q.K(1,world);q.K(2,host);q.Run();t.Commit();return Code::Committed;}catch(const DbError& e){return Error(e.code);}catch(...){return Code::StorageFailure;}}
std::optional<World> Store::ReadWorld(){try{return impl_->WorldRow();}catch(...){return {};}}
std::optional<ShopBook> Store::ReadShop(const Key& world){try{
 const auto w=impl_->WorldRow();Need(w&&w->world==world);
 Statement q(impl_->api,impl_->db,"SELECT slot,session,player,incarnation,request,listing,sold FROM shop_claims");
 ShopBook rows{};
 while(q.Next()){
  const auto slot=q.N(0);Need(slot<rows.size()&&q.N(6)<=1);
  auto& r=rows[slot];Need(!r.incarnation);
  r={{world,q.K<16>(1),q.K<16>(2)},q.N(3),q.K<16>(4),q.K<16>(5),q.N(6)==1};
  Need(Nonzero(r.owner.session)&&Nonzero(r.owner.player)&&r.incarnation&&Nonzero(r.order)&&Nonzero(r.listing));
 }
 return rows;
}catch(...){return {};}}
bool Store::SaveShop(const Key& world,const ShopBook& expected,const ShopBook& next){try{
 // Shop checkouts have their own compare-and-swap boundary. They must not
 // invalidate the market revision used to resume a native world checkpoint.
 auto& a=impl_->api;auto* db=impl_->db;Transaction tx(a,db);
 Need(ReadShop(world)==expected);
 for(unsigned i=0;i<next.size();++i){
  const auto& r=next[i];if(expected[i]==r)continue;
  if(r==ShopClaim{}){
   Statement q(a,db,"DELETE FROM shop_claims WHERE slot=?1");q.N(1,i);q.Run();continue;
  }
  Need(r.owner.world==world&&Nonzero(r.owner.session)&&Nonzero(r.owner.player)&&r.incarnation&&Nonzero(r.order)&&Nonzero(r.listing));
  Statement q(a,db,"INSERT OR REPLACE INTO shop_claims(slot,session,player,incarnation,request,listing,sold) VALUES(?1,?2,?3,?4,?5,?6,?7)");
  q.N(1,i);q.K(2,r.owner.session);q.K(3,r.owner.player);q.N(4,r.incarnation);q.K(5,r.order);q.K(6,r.listing);q.N(7,r.sold);q.Run();
 }
 Need(ReadShop(world)==next);
 tx.Commit();return true;
}catch(...){return false;}}
std::optional<Retirement> Store::ReadRetirement(const Key& world,const Key& player,std::uint64_t incarnation){try{
 if(!Nonzero(world)||!Nonzero(player)||!incarnation||incarnation>Max)return {};
 auto& d=*impl_;ReadTransaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world)return {};
 Statement q(d.api,d.db,"SELECT player_revision,world_revision FROM retirements WHERE player=?1 AND incarnation=?2");q.K(1,player);q.N(2,incarnation);if(!q.Next())return {};
 Retirement out{incarnation,q.N(0),q.N(1),{}};Need(out.playerRevision&&out.worldRevision&&out.worldRevision<=w->revision);
 Statement rows(d.api,d.db,"SELECT issuer,generation,quantity FROM retired_positions WHERE player=?1 AND incarnation=?2 ORDER BY issuer");rows.K(1,player);rows.N(2,incarnation);
 while(rows.Next()){Need(out.released.size()<MaxIssuers);out.released.push_back({rows.K<16>(0),rows.N(1),rows.N(2)});}Statement properties(d.api,d.db,"SELECT id FROM property_allocations WHERE player=?1 AND incarnation=?2 AND state=2 AND release=3 ORDER BY id");properties.K(1,player);properties.N(2,incarnation);while(properties.Next()){Need(out.releasedProperties.size()<1000000);out.releasedProperties.push_back(properties.K<16>(0));}t.Commit();return out;
 }catch(...){return {};}}
Code Store::RetirePlayer(const Key& world,const Key& player,std::uint64_t incarnation){try{
 if(!Nonzero(world)||!Nonzero(player)||!incarnation||incarnation>Max)return Code::InvalidInput;
 auto& d=*impl_;Transaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world)return Code::WrongWorld;if(player==w->host)return Code::InvalidInput;
 Statement prior(d.api,d.db,"SELECT player_revision,world_revision FROM retirements WHERE player=?1 AND incarnation=?2");prior.K(1,player);prior.N(2,incarnation);
 if(prior.Next()){Need(prior.N(0)&&prior.N(1)&&prior.N(1)<=w->revision);return Code::Duplicate;}
 const auto p=d.PlayerRow(player);if(!p)return Code::UnknownPlayer;if(p->incarnation!=incarnation)return Code::Stale;if(p->retired)return Code::StorageFailure;
 if(p->revision>=Max||w->revision>=Max)return Code::Capacity;
 for(const auto& position:p->positions){const auto issuer=d.IssuerRow(position.issuer);Need(issuer&&issuer->generation==position.generation);if(issuer->revision>=Max)return Code::Capacity;}
 Statement record(d.api,d.db,"INSERT INTO retirements VALUES(?1,?2,?3,?4)");record.K(1,player);record.N(2,incarnation);record.N(3,p->revision+1);record.N(4,w->revision+1);record.Run();
 Statement history(d.api,d.db,"INSERT INTO retired_positions SELECT player,?2,issuer,generation,quantity FROM positions WHERE player=?1");history.K(1,player);history.N(2,incarnation);history.Run();
 Statement release(d.api,d.db,"DELETE FROM positions WHERE player=?1");release.K(1,player);release.Run();
 for(const auto& position:p->positions){Statement issuer(d.api,d.db,"UPDATE issuers SET revision=revision+1 WHERE id=?1");issuer.K(1,position.issuer);issuer.Run();Need(d.IssuerRow(position.issuer).has_value());}
 Statement properties(d.api,d.db,"UPDATE property_allocations SET state=2,release=3 WHERE player=?1 AND incarnation=?2 AND state<2");properties.K(1,player);properties.N(2,incarnation);properties.Run();
 Statement clearShop(d.api,d.db,"DELETE FROM shop_claims WHERE player=?1 AND incarnation=?2 AND sold=0");clearShop.K(1,player);clearShop.N(2,p->incarnation);clearShop.Run();
 Statement fence(d.api,d.db,"UPDATE players SET retired=1,revision=?2 WHERE id=?1");fence.K(1,player);fence.N(2,p->revision+1);fence.Run();d.WorldRevision(w->revision+1);
 const auto after=d.PlayerRow(player);Need(after&&after->retired&&after->positions.empty());t.Commit();return Code::Committed;
 }catch(const DbError& e){return Error(e.code);}catch(...){return Code::StorageFailure;}}
Code Store::MatchCheckpoint(const Key& world,const Key& host,std::uint64_t revision,std::uint64_t market,std::span<const Issuer> input){try{
 if(!Nonzero(world)||!Nonzero(host)||revision>Max||!market||market>Max)return Code::InvalidInput;
 auto items=std::vector<Issuer>(input.begin(),input.end());std::sort(items.begin(),items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
 const auto frame=MarketBytes(market,items);auto& d=*impl_;Transaction t(d.api,d.db);const auto current=d.WorldRow();
 if(!current)return Code::Missing;if(current->world!=world||current->host!=host)return Code::WrongWorld;
 if(current->revision!=revision||current->marketRevision!=market)return Code::Conflict;
 Statement q(d.api,d.db,"SELECT frame FROM world WHERE singleton=1");Need(q.Next());
 return q.B(0,8192)==frame?Code::Committed:Code::Conflict;
 }catch(const Invalid&){return Code::InvalidInput;}catch(const DbError& e){return Error(e.code);}catch(...){return Code::StorageFailure;}}
std::optional<std::vector<SplitReceipt>> Store::ReadSplits(const Key& world,const Key& player,std::uint64_t incarnation,
    std::uint64_t after,std::uint64_t through){try{
 if(!incarnation||after>through||through>Max)return {};
 auto& d=*impl_;ReadTransaction t(d.api,d.db);const auto w=d.WorldRow();
 if(!w||w->world!=world)return {};
 const auto owner=d.PlayerRow(player);
 if(!owner||owner->retired||owner->incarnation!=incarnation||owner->revision<through)return {};
 const bool transfers=Scalar(d.api,d.db,"SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name='stock_transfers'")!=0;
 std::string sql="SELECT issuer,generation,player_revision,world_revision,market_revision,day,factor,reverse,before_qty,after_qty,30 "
    "FROM stock_splits WHERE player=?1 AND incarnation=?2 AND player_revision>?3 AND player_revision<=?4 ";
 if(transfers)sql+="UNION ALL SELECT issuer,generation,player_revision,world_revision,market_revision,day,0,0,before_qty,after_qty,slot "
    "FROM stock_transfers WHERE player=?1 AND incarnation=?2 AND player_revision>?3 AND player_revision<=?4 ";
 sql+="ORDER BY player_revision LIMIT 12";
 Statement rows(d.api,d.db,sql.c_str());
 rows.K(1,player);rows.N(2,incarnation);rows.N(3,after);rows.N(4,through);
 std::vector<SplitReceipt> result;
 while(rows.Next()){
  Need(rows.N(6)<=100&&rows.N(7)<=1);
  SplitReceipt r{rows.K<16>(0),rows.N(1),rows.N(2),rows.N(3),rows.N(4),rows.N(5),
       static_cast<unsigned>(rows.N(6)),rows.N(7)!=0,rows.N(8),rows.N(9),static_cast<unsigned>(rows.N(10))};
  Need(r.Valid()&&r.playerRevision>after&&r.playerRevision<=through&&r.worldRevision<=w->revision&&r.marketRevision<=w->marketRevision);
  after=r.playerRevision;result.push_back(r);
 }
 t.Commit();return result;
 }catch(...){return {};}}
std::optional<Player> Store::ReadPlayer(const Key& world,const Key& player){try{auto& d=*impl_;Transaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world)return {};auto result=d.PlayerRow(player);t.Commit();return result;}catch(...){return {};}}
std::optional<bool> Store::ReverseSplitFits(const Key& world,const Issuer& current,unsigned factor){try{
 if(!Nonzero(world)||!Nonzero(current.id)||!current.active||factor<2||factor>100)return {};
 auto& d=*impl_;ReadTransaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world)return {};
 const auto source=d.IssuerRow(current.id);if(!source||static_cast<const Issuer&>(*source)!=current)return {};
 const StockSplit split{current.id,current.generation,current.issued,factor,true};
 auto free=split.Scale(current.issued)-split.Scale(current.outsideOwned);
 std::uint64_t held=0;unsigned owners=0;bool fits=true;
 Statement q(d.api,d.db,"SELECT quantity,generation FROM positions WHERE issuer=?1");q.K(1,current.id);
 while(q.Next()){
  const auto lot=q.N(0);Need(++owners<=MaxPlayers&&lot&&lot<=current.issued-held&&q.N(1)==current.generation);
  held+=lot;const auto rounded=split.Scale(lot);
  if(rounded>free)fits=false;else free-=rounded;
 }
 Need(held==source->playerOwned);t.Commit();return fits;
 }catch(...){return {};}}
std::optional<std::vector<MergerGrant>> Store::ReadMergerHolders(const Key& world,const Key& issuer){try{
 if(!Nonzero(world)||!Nonzero(issuer))return {};auto& d=*impl_;ReadTransaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world)return {};
 const auto source=d.IssuerRow(issuer);if(!source||!source->active)return {};std::vector<MergerGrant> result;std::uint64_t total=0;
 Statement q(d.api,d.db,"SELECT p.player,a.incarnation,p.generation,p.quantity,a.retired FROM positions p JOIN players a ON a.id=p.player WHERE p.issuer=?1 ORDER BY p.player");q.K(1,issuer);
 while(q.Next()){Need(result.size()<MaxPlayers&&q.N(2)==source->generation&&q.N(4)==0&&q.N(3)>0&&q.N(3)<=Max-total);total+=q.N(3);result.push_back({q.K<16>(0),q.N(1),q.N(3),0});}
 Need(total==source->playerOwned);t.Commit();return result;
 }catch(...){return {};}}
std::optional<IssuerState> Store::ReadIssuer(const Key& world,const Key& issuer){try{auto& d=*impl_;Transaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world)return {};auto result=d.IssuerRow(issuer);t.Commit();return result;}catch(...){return {};}}
Code Store::RegisterPlayer(const Key& world,const Key& player,std::uint64_t incarnation,std::span<const Position> opening){try{if(!Nonzero(world)||!Nonzero(player)||!incarnation||incarnation>Max||opening.size()>MaxIssuers)return Code::InvalidInput;auto& d=*impl_;Transaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world)return Code::WrongWorld;if(player==w->host)return Code::InvalidInput;
 if(const auto p=d.PlayerRow(player)){if(p->incarnation==incarnation)return p->retired?Code::Stale:Code::Duplicate;if(p->incarnation>incarnation)return Code::Stale;if(!p->retired||!p->positions.empty()||p->incarnation>=Max||incarnation!=p->incarnation+1)return Code::Conflict;Statement q(d.api,d.db,"UPDATE players SET incarnation=?2,revision=0,retired=0 WHERE id=?1");q.K(1,player);q.N(2,incarnation);q.Run();}
 else{if(incarnation!=1)return Code::InvalidInput;if(Scalar(d.api,d.db,"SELECT count(*) FROM players")>=MaxPlayers)return Code::Capacity;Statement q(d.api,d.db,"INSERT INTO players(id,incarnation,revision,retired) VALUES(?1,?2,0,0)");q.K(1,player);q.N(2,incarnation);q.Run();}
 // An initial portfolio belongs to revision zero. There is no trade or
 // wallet receipt. Every changed issuer still invalidates outstanding quotes.
 std::set<Key> seen;
 for(const auto& request:opening){
  if(!Nonzero(request.issuer)||!seen.insert(request.issuer).second||!request.generation||
     request.generation>Max||!request.quantity||request.quantity>Max)return Code::InvalidInput;
  const auto issuer=d.IssuerRow(request.issuer);
  if(!issuer||!issuer->active||issuer->generation!=request.generation)return Code::Stale;
  const auto quantity=(std::min)(request.quantity,issuer->available);
  if(!quantity)continue;
  Need(issuer->revision<Max);
  Statement add(d.api,d.db,"INSERT INTO positions(player,issuer,generation,quantity) VALUES(?1,?2,?3,?4)");
  add.K(1,player);add.K(2,request.issuer);add.N(3,request.generation);add.N(4,quantity);add.Run();
  Statement update(d.api,d.db,"UPDATE issuers SET revision=revision+1 WHERE id=?1");
  update.K(1,request.issuer);update.Run();
  const auto filled=d.IssuerRow(request.issuer);
  Need(filled&&filled->available==issuer->available-quantity);
 }
 Need(w->revision<Max);Statement revision(d.api,d.db,"UPDATE world SET revision=?1 WHERE singleton=1");revision.N(1,w->revision+1);revision.Run();t.Commit();return Code::Committed;
 }catch(const DbError& e){return Error(e.code);}catch(...){return Code::StorageFailure;}}
Code Store::PublishMarket(const Key& world,std::uint64_t expected,std::uint64_t marketRevision,std::span<const Issuer> input,std::span<const StockSplit> splits){try{
 if(input.empty()||input.size()>MaxIssuers)return Code::InvalidInput;
 auto items=std::vector<Issuer>(input.begin(),input.end());std::sort(items.begin(),items.end(),[](const auto& a,const auto& b){return a.id<b.id;});const auto frame=MarketBytes(marketRevision,items);
 auto& d=*impl_;Transaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world)return Code::WrongWorld;
 const auto result=d.Publish(expected,marketRevision,items,frame,splits);if(result==Code::Committed)t.Commit();return result;
 }catch(const Invalid&){return Code::InvalidInput;}catch(const DbError& e){return Error(e.code);}catch(...){return Code::StorageFailure;}}
std::optional<ClosureRecord> Store::ReadClosure(const Key& world,const Key& event){try{
 if(!Nonzero(world)||!Nonzero(event))return {};auto& d=*impl_;ReadTransaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world)return {};
 auto c=d.ClosureRow(event);if(c)Need(c->world==world&&c->worldRevision<=w->revision&&c->marketRevision<=w->marketRevision);t.Commit();return c;
 }catch(...){return {};}}
std::optional<ClosureRecord> Store::ReadClosureForIssuer(const Key& world,const Key& issuer){try{
 if(!Nonzero(world)||!Nonzero(issuer))return {};auto& d=*impl_;ReadTransaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world)return {};
 Statement q(d.api,d.db,"SELECT event FROM company_closures WHERE issuer=?1");q.K(1,issuer);if(!q.Next())return {};
 auto c=d.ClosureRow(q.K<16>(0));Need(c&&c->world==world&&c->source.issuer==issuer&&c->worldRevision<=w->revision&&c->marketRevision<=w->marketRevision);t.Commit();return c;
 }catch(...){return {};}}
std::optional<std::vector<ClosureSource>> Store::PendingClosureSources(const Key& world){try{
 if(!Nonzero(world))return {};auto& d=*impl_;ReadTransaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world)return {};
 Statement q(d.api,d.db,"SELECT s.event FROM company_closure_sources s LEFT JOIN company_closures c ON s.event=c.event WHERE c.event IS NULL ORDER BY s.event LIMIT 33");
 std::vector<ClosureSource> out;while(q.Next()){Need(out.size()<32);auto s=d.SourceRow(q.K<16>(0));Need(s.has_value());out.push_back(std::move(*s));}t.Commit();return out;
 }catch(...){return {};}}
Code Store::PublishClosedMarket(const Key& world,const Key& host,std::uint64_t expected,std::uint64_t marketRevision,std::span<const Issuer> input,std::span<const Closure> events,std::span<const StockSplit> splits){try{
 if(!Nonzero(world)||!Nonzero(host)||expected>=Max||!marketRevision||marketRevision>Max||input.empty()||input.size()>MaxIssuers||events.empty()||events.size()>MaxIssuers)return Code::InvalidInput;
 auto items=std::vector<Issuer>(input.begin(),input.end());std::sort(items.begin(),items.end(),[](const auto& a,const auto& b){return a.id<b.id;});const auto frame=MarketBytes(marketRevision,items);
 auto ordered=std::vector<Closure>(events.begin(),events.end());std::sort(ordered.begin(),ordered.end(),[](const auto& a,const auto& b){return a.event<b.event;});
 const bool extended=std::any_of(ordered.begin(),ordered.end(),[](const auto& c){return c.merger.has_value();});
 Writer request;request.s=extended?"SCCQ2":"SCCQ1";request.K(world);request.K(host);request.N(expected);request.s+=frame;request.N(ordered.size());
 for(std::size_t n=0;n<ordered.size();++n){const auto& c=ordered[n];if(!ValidClosure(c)||(n&&ordered[n-1].event==c.event))return Code::InvalidInput;
  for(std::size_t j=0;j<n;++j)if(ordered[j].issuer==c.issuer)return Code::InvalidInput;
  const auto after=std::find_if(items.begin(),items.end(),[&](const auto& i){return i.id==c.issuer;});if(after!=items.end()&&(after->active||after->issued||after->outsideOwned||after->generation!=c.generation))return Code::InvalidInput;
  if(c.merger){const auto& m=*c.merger;const auto acquired=std::find_if(items.begin(),items.end(),[&](const auto& i){return i.id==m.acquirer;});
   if(acquired==items.end()||!acquired->active||acquired->generation!=m.generation||acquired->issued!=m.issuedAfter)return Code::InvalidInput;
   // Causal chains need their own ordered native contract. Do not reinterpret
   // unordered same-batch chains as independent exchanges.
   for(const auto& other:ordered)if(other.issuer==m.acquirer||(&other!=&c&&other.merger&&other.merger->acquirer==m.acquirer))return Code::InvalidInput;
  }
  ClosureBytes(request,c,extended);}
 const auto fingerprint=Hash(request.s);auto& d=*impl_;Transaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world||w->host!=host)return Code::WrongWorld;
 unsigned priorCount=0;for(const auto& c:ordered){Statement prior(d.api,d.db,"SELECT request FROM company_closures WHERE event=?1");prior.K(1,c.event);if(prior.Next()){
   const auto saved=d.ClosureRow(c.event);Need(saved.has_value());if(prior.K<32>(0)!=fingerprint||saved->world!=world||saved->source!=c||saved->worldRevision!=expected+1||saved->marketRevision!=marketRevision)return Code::Conflict;++priorCount;}}
 if(priorCount)return priorCount==ordered.size()?Code::Duplicate:Code::Conflict;
 if(w->revision!=expected||marketRevision<=w->marketRevision)return Code::Stale;
 // New dispositions require the original host-local source to be durable
 // first. Existing immutable decisions above still recover after migration.
 for(const auto& c:ordered){const auto original=d.SourceRow(c.event);if(!original)return Code::Missing;
  if(original->issuer!=c.issuer||original->generation!=c.generation||original->fingerprint!=c.nativeFingerprint)return Code::Conflict;}
 for(const auto& c:ordered){Statement closed(d.api,d.db,"SELECT event FROM company_closures WHERE issuer=?1");closed.K(1,c.issuer);if(closed.Next())return Code::Conflict;
  const auto issuer=d.IssuerRow(c.issuer);if(!issuer||!issuer->active||issuer->generation!=c.generation||issuer->revision!=c.issuerRevision)return Code::Conflict;
  std::optional<IssuerState> acquirer;const Issuer* acquired=nullptr;
  if(c.merger){const auto& m=*c.merger;acquirer=d.IssuerRow(m.acquirer);
   acquired=&*std::find_if(items.begin(),items.end(),[&](const auto& i){return i.id==m.acquirer;});
   if(!acquirer||!acquirer->active||acquirer->generation!=m.generation||acquirer->revision!=m.issuerRevision||acquirer->issued!=m.issuedBefore)return Code::Conflict;
  }
  ClosureRecord record{world,c,expected+1,marketRevision,{}};
  Statement positions(d.api,d.db,"SELECT p.player,p.generation,p.quantity,a.incarnation,a.revision,a.retired FROM positions p JOIN players a ON a.id=p.player WHERE p.issuer=?1 ORDER BY p.player");positions.K(1,c.issuer);
  std::uint64_t total=0,granted=0;while(positions.Next()){Need(record.positions.size()<MaxPlayers&&positions.N(1)==c.generation&&positions.N(5)==0);const auto quantity=positions.N(2),revision=positions.N(4);if(revision>=Max)return Code::Capacity;Need(quantity&&quantity<=Max-total);total+=quantity;
   ClosedPosition p{positions.K<16>(0),positions.N(3),revision+1,quantity};
   if(c.merger){const auto& m=*c.merger;const auto index=record.positions.size();if(index>=m.grants.size())return Code::Conflict;const auto& g=m.grants[index];
    if(g.player!=p.player||g.incarnation!=p.incarnation||g.sourceQuantity!=p.quantity)return Code::Conflict;
    Statement existing(d.api,d.db,"SELECT generation,quantity FROM positions WHERE player=?1 AND issuer=?2");existing.K(1,p.player);existing.K(2,m.acquirer);
    if(existing.Next()){if(existing.N(0)!=m.generation)return Code::Conflict;p.acquirerBefore=existing.N(1);}
    if(g.quantity>Max-p.acquirerBefore||g.quantity>Max-granted)return Code::Capacity;p.acquirerAfter=p.acquirerBefore+g.quantity;granted+=g.quantity;
   }
   record.positions.push_back(p);}Need(total==issuer->playerOwned);
  if(c.merger){if(c.merger->grants.size()!=record.positions.size())return Code::Conflict;
   if(acquired->outsideOwned>acquired->issued||acquirer->playerOwned>acquired->issued-acquired->outsideOwned||granted>acquired->issued-acquired->outsideOwned-acquirer->playerOwned)return Code::Capacity;
   const auto issued=c.merger->issuedAfter-c.merger->issuedBefore;
   if(acquired->outsideOwned<acquirer->outsideOwned||acquired->outsideOwned-acquirer->outsideOwned>issued||granted>issued-(acquired->outsideOwned-acquirer->outsideOwned))return Code::Capacity;
  }
  // Retain exact quantities/incarnations BEFORE removing live allocations.
  // No cash/short mutation or financial-completion claim is made by custody.
  const auto payload=ClosureBytes(record);Statement insert(d.api,d.db,"INSERT INTO company_closures VALUES(?1,?2,?3,?4,?5)");insert.K(1,c.event);insert.K(2,c.issuer);insert.K(3,fingerprint);insert.K(4,Hash(payload));insert.B(5,payload);insert.Run();
  if(c.merger){
   // Grow the native supply before assigning its new shares. IssuerRow keeps
   // its capacity invariant even during the surrounding uncommitted batch.
   Statement supply(d.api,d.db,"UPDATE issuers SET revision=?2,issued=?3,outside=?4 WHERE id=?1");supply.K(1,c.merger->acquirer);supply.N(2,acquirer->revision+1);supply.N(3,acquired->issued);supply.N(4,acquired->outsideOwned);supply.Run();
   for(const auto& p:record.positions)if(p.acquirerAfter){Statement transfer(d.api,d.db,"INSERT INTO positions(player,issuer,generation,quantity) VALUES(?1,?2,?3,?4) ON CONFLICT(player,issuer) DO UPDATE SET generation=excluded.generation,quantity=excluded.quantity");
    transfer.K(1,p.player);transfer.K(2,c.merger->acquirer);transfer.N(3,c.merger->generation);transfer.N(4,p.acquirerAfter);transfer.Run();}
  }
  for(const auto& p:record.positions){Statement owner(d.api,d.db,"UPDATE players SET revision=?2 WHERE id=?1");owner.K(1,p.player);owner.N(2,p.playerRevision);owner.Run();}
  Statement release(d.api,d.db,"DELETE FROM positions WHERE issuer=?1");release.K(1,c.issuer);release.Run();
 }
 const auto result=d.Publish(expected,marketRevision,items,frame,splits);if(result==Code::Committed)t.Commit();return result;
 }catch(const Invalid&){return Code::InvalidInput;}catch(const DbError& e){return Error(e.code);}catch(...){return Code::StorageFailure;}}
std::optional<ClosureSource> Store::ReadClosureSource(const Key& world,const Key& event){try{if(!Nonzero(world)||!Nonzero(event))return {};auto& d=*impl_;ReadTransaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world)return {};auto c=d.SourceRow(event);t.Commit();return c;}catch(...){return {};}}
ClosureSourceResult Store::RetainClosureSource(const Key& world,const Key& host,const Key& event,const Key& issuer,std::uint64_t generation,std::string_view observation){try{
 if(!Nonzero(world)||!Nonzero(host)||observation.empty()||observation.size()>4096)return {Code::InvalidInput,{}};
 ClosureSource c{event,issuer,generation,{},std::string(observation)};c.fingerprint=SourceDigest(world,host,c);auto& d=*impl_;Transaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world||w->host!=host)return {Code::WrongWorld,{}};
 if(auto old=d.SourceRow(event))return *old==c?ClosureSourceResult{Code::Duplicate,old}:ClosureSourceResult{Code::Conflict,{}};
 const auto original=d.IssuerRow(issuer);if(!original||original->generation!=generation||!original->active)return {Code::Conflict,{}};
 if(Scalar(d.api,d.db,"SELECT count(*) FROM company_closure_sources")>=4096)return {Code::Capacity,{}};
 Statement insert(d.api,d.db,"INSERT INTO company_closure_sources VALUES(?1,?2,?3,?4,?5)");insert.K(1,event);insert.K(2,issuer);insert.N(3,generation);insert.K(4,c.fingerprint);insert.B(5,c.observation);insert.Run();t.Commit();return {Code::Committed,c};
 }catch(const Invalid&){return {Code::InvalidInput,{}};}catch(const DbError& e){return {Error(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}}
Code Store::PublishQuote(const Quote& q,std::uint64_t now){try{if(!ValidQuote(q)||now>Max||now<q.issuedAtMs||now>q.expiresAtMs)return Code::InvalidInput;const auto payload=QuoteBytes(q);auto& d=*impl_;Transaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=q.context.world)return Code::WrongWorld;
 Statement prior(d.api,d.db,"SELECT payload FROM quotes WHERE id=?1");prior.K(1,q.id);if(prior.Next())return prior.B(0,1024)==payload?Code::Duplicate:Code::Conflict;
 const auto p=d.PlayerRow(q.context.player);if(!p)return Code::UnknownPlayer;const auto i=d.IssuerRow(q.issuer);if(p->retired||!i||p->incarnation!=q.incarnation||p->revision!=q.playerRevision||w->revision!=q.worldRevision||w->marketRevision!=q.marketRevision||i->generation!=q.generation||i->revision!=q.issuerRevision)return Code::Stale;
 Statement insert(d.api,d.db,"INSERT INTO quotes VALUES(?1,?2)");insert.K(1,q.id);insert.B(2,payload);insert.Run();t.Commit();return Code::Committed;
 }catch(const Invalid&){return Code::InvalidInput;}catch(const DbError& e){return Error(e.code);}catch(...){return Code::StorageFailure;}}
namespace {
// The first payment falls one calendar month after acceptance. Preserve the
// original day of month, clipping to the last day of shorter months.
unsigned PaidMonths(std::uint64_t start,std::uint64_t today){
 using namespace std::chrono;
 if(today<=start)return 0;
 const auto epoch=sys_days{1899y/12/30};
 const year_month_day first{epoch+days{static_cast<int>(start)}};
 const year_month_day now{epoch+days{static_cast<int>(today)}};
 const auto elapsed=(now.year()/now.month())-(first.year()/first.month());
 const auto lastDay=(now.year()/now.month()/last).day();
 return static_cast<unsigned>(elapsed.count())-(now.day()<std::min(first.day(),lastDay)?1u:0u);
}

// Settlement is a pure projection of durable trades. No mutable "paid"
// flag can get out of step with a save, even when a client misses months.
SwapBalance BalanceAt(Api& api,sqlite3* db,const Key& player,std::uint64_t incarnation,std::uint64_t today){
 Statement rows(api,db,"SELECT day,terms,a FROM player_trades WHERE (a=?1 AND inc_a=?2) OR (b=?1 AND inc_b=?2)");
 rows.K(1,player);rows.N(2,incarnation);
 SwapBalance out;
 std::uint64_t paid=0,credits=0;
 while(rows.Next()){
  const auto start=rows.N(0);
  Need(start&&start<=4000000);
  const auto terms=ParseSwapRows(rows.B(1,1024));
  Need(!terms.empty());
  const bool first=rows.K<16>(2)==player;
  for(const auto& leg:terms){
   if(leg.slot!=SwapCash&&leg.slot!=SwapMonthly)continue;
   const auto total=leg.quantity*leg.generation;
   if(first==leg.give){
    Need(total<=Max-paid);paid+=total;
   }else{
    Need(total<=Max-credits);credits+=total;
    if(leg.slot==SwapMonthly){
     const auto mature=leg.quantity*std::min<std::uint64_t>(leg.generation,PaidMonths(start,today));
     out.received+=mature;
     out.pending+=total-mature;
    }
   }
  }
 }
 out.net=static_cast<std::int64_t>(credits-out.pending)-static_cast<std::int64_t>(paid);
 return out;
}
}

std::optional<SwapBalance> Store::SwapEffects(const Key& world,const Key& player,
                                             std::uint64_t incarnation,std::uint64_t day){
 try{
  if(!day||day>4000000||!incarnation||!Nonzero(player))return {};
  auto& d=*impl_;ReadTransaction tx(d.api,d.db);
  const auto w=d.WorldRow();if(!w||w->world!=world)return {};
  const auto result=BalanceAt(d.api,d.db,player,incarnation,day);
  tx.Commit();return result;
 }catch(...){return {};}
}
std::optional<std::vector<SwapAssetRecord>> Store::SwapAssetHistory(const Key& world,const Key& player,
                                            std::uint64_t incarnation,std::uint64_t after){
 try{
  if(!incarnation||!Nonzero(player))return {};
  auto& d=*impl_;ReadTransaction tx(d.api,d.db);
  const auto w=d.WorldRow();if(!w||w->world!=world)return {};
  Statement rows(d.api,d.db,"SELECT world_revision,terms,assets,a,id FROM player_trades WHERE "
     "((a=?1 AND inc_a=?2) OR (b=?1 AND inc_b=?2)) AND world_revision>?3 "
     "ORDER BY world_revision LIMIT 10");
  rows.K(1,player);rows.N(2,incarnation);rows.N(3,after);
  std::vector<SwapAssetRecord> result;
  while(rows.Next()){
   const auto terms=ParseSwapRows(rows.B(1,1024));
   Need(!terms.empty());
   const bool invert=rows.K<16>(3)!=player;
   result.push_back({rows.N(0),SwapRows(terms,invert),terms.back().slot>=SwapCar?rows.B(2,8192):std::string{},invert,rows.K<16>(4)});
  }
  tx.Commit();return result;
 }catch(...){return {};}
}

// Both authenticated parties approved exactly these legs and revisions.
// All transfers commit in one transaction. Only actual stock legs consume
// a stock revision, so checkpoint history remains contiguous.
Code Store::SwapShares(const Key& world,const SwapParty& a,const SwapParty& b,
                       std::span<const SwapLeg> legs,std::uint64_t day,const Key& tradeId,std::string_view assets){
 try{
  if(a.player==b.player||legs.size()<2||legs.size()>SwapLimit||!day||day>4000000||assets.size()>8192)return Code::InvalidInput;
  const auto terms=SwapRows(legs);
  if(ParseSwapRows(terms).empty()||((legs.back().slot>=SwapCar)!=!assets.empty()))return Code::InvalidInput;
  const bool mixed=!legs.back().Stock();
  if(mixed&&!Nonzero(tradeId))return Code::InvalidInput;
  auto& d=*impl_;Transaction tx(d.api,d.db);
  const auto w=d.WorldRow();if(!w||w->world!=world)return Code::WrongWorld;
  if(w->revision>=Max||!w->marketRevision)return Code::Capacity;
  const auto left=d.PlayerRow(a.player),right=d.PlayerRow(b.player);
  auto current=[&](const auto& owner,const auto& party){
   return owner&&!owner->retired&&owner->incarnation==party.incarnation&&owner->revision==party.revision&&party.revision<=Max-legs.size();
  };
  if(!current(left,a)||!current(right,b))return Code::Stale;
  if(Nonzero(tradeId)){
   Statement prior(d.api,d.db,"SELECT 1 FROM player_trades WHERE id=?1");
   prior.K(1,tradeId);if(prior.Next())return Code::Conflict;
   Statement put(d.api,d.db,"INSERT INTO player_trades VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9)");
   put.K(1,tradeId);put.N(2,w->revision+1);put.N(3,day);
   put.K(4,a.player);put.N(5,a.incarnation);put.K(6,b.player);put.N(7,b.incarnation);
   put.B(8,terms);if(!assets.empty())put.B(9,assets);
   put.Run();
   for(const auto* party:{&a,&b})BalanceAt(d.api,d.db,party->player,party->incarnation,day);
  }
  std::set<Key> ids;
  std::uint64_t index=0;
  for(const auto& leg:legs){
   if(!leg.Stock())continue;
   if(!ids.insert(leg.issuer).second)return Code::InvalidInput;
   ++index;
   const auto issuer=d.IssuerRow(leg.issuer);
   if(!issuer||!issuer->active||issuer->generation!=leg.generation||issuer->revision>=Max)return Code::Stale;
   for(const auto* party:{&a,&b}){
    const auto& owner=party==&a?*left:*right;
    std::uint64_t before=0;
    for(const auto& p:owner.positions)if(p.issuer==leg.issuer){Need(p.generation==leg.generation);before=p.quantity;}
    const bool debit=(party==&a)==leg.give;
    if(debit?before<leg.quantity:leg.quantity>issuer->issued-before)return Code::Capacity;
    const auto after=debit?before-leg.quantity:before+leg.quantity;
    Statement row(d.api,d.db,"INSERT INTO stock_transfers VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11)");
    row.K(1,party->player);row.N(2,party->incarnation);row.N(3,party->revision+index);
    row.N(4,w->revision+1);row.N(5,w->marketRevision);row.N(6,day);
    row.K(7,leg.issuer);row.N(8,leg.generation);row.N(9,leg.slot);row.N(10,before);row.N(11,after);row.Run();
    if(after){
     Statement put(d.api,d.db,"INSERT INTO positions VALUES(?1,?2,?3,?4) ON CONFLICT(player,issuer) DO UPDATE SET quantity=excluded.quantity");
     put.K(1,party->player);put.K(2,leg.issuer);put.N(3,leg.generation);put.N(4,after);put.Run();
    }else{
     Statement drop(d.api,d.db,"DELETE FROM positions WHERE player=?1 AND issuer=?2");
     drop.K(1,party->player);drop.K(2,leg.issuer);drop.Run();
    }
   }
   Statement bump(d.api,d.db,"UPDATE issuers SET revision=revision+1 WHERE id=?1");bump.K(1,leg.issuer);bump.Run();
   Need(d.IssuerRow(leg.issuer)->playerOwned==issuer->playerOwned);
  }
  for(const auto* p:{&a,&b}){
   Statement advance(d.api,d.db,"UPDATE players SET revision=?2 WHERE id=?1");
   advance.K(1,p->player);advance.N(2,p->revision+index);advance.Run();
  }
  d.WorldRevision(w->revision+1);tx.Commit();return Code::Committed;
 }catch(const DbError& error){return Error(error.code);}catch(...){return Code::StorageFailure;}
}
#include "direct-sale.inc"
Result Store::LookupExecuted(const Context& c,const Intent& intent){try{
 if(!ValidContext(c)||!ValidIntent(intent))return {Code::InvalidInput,{}};auto& d=*impl_;ReadTransaction t(d.api,d.db);
 const auto world=d.WorldRow();if(!world||world->world!=c.world)return {Code::WrongWorld,{}};
 auto result=d.Executed(c,intent);t.Commit();return result;
 }catch(const DbError& e){return {Error(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}}
Result Store::Cancel(const Context& c,const Intent& intent){try{
 if(!ValidContext(c)||!ValidIntent(intent))return {Code::InvalidInput,{}};
 auto& d=*impl_;Transaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=c.world)return {Code::WrongWorld,{}};
 const auto prior=d.Executed(c,intent);if(prior.code!=Code::Missing)return prior;
 Statement query(d.api,d.db,"SELECT payload FROM quotes WHERE id=?1");query.K(1,intent.quote);if(!query.Next())return {Code::Missing,{}};
 const auto bytes=query.B(0,1024);
 if(bytes.starts_with("SCP1")){
  const auto pair=Sale::Read(bytes);
  if(!Matches(pair.For(intent.quote),c,intent))return {Code::Conflict,{}};
  const auto result=d.SettleSale(pair,intent,*w,0,true,false);t.Commit();return result;
 }
 const auto q=ReadQuote(bytes);if(!Matches(q,c,intent))return {Code::Conflict,{}};
 const auto p=d.PlayerRow(c.player);const auto i=d.IssuerRow(q.issuer);
 Receipt r;r.id=Random();r.world=c.world;r.player=c.player;r.quote=q.id;r.issuer=q.issuer;
 r.incarnation=q.incarnation;r.generation=q.generation;r.quantity=q.quantity;r.gross=q.gross;r.fee=q.fee;r.side=q.side;
 r.worldRevision=w->revision;r.marketRevision=w->marketRevision;r.issuerRevision=i?i->revision:0;r.playerRevision=p?p->revision:0;
 if(p){const auto held=std::find_if(p->positions.begin(),p->positions.end(),[&](const auto& pos){return pos.issuer==q.issuer&&pos.generation==q.generation;});if(held!=p->positions.end())r.playerQuantity=held->quantity;}
 r.outcome=Outcome::Cancelled;const auto payload=ReceiptBytes(r);const auto fingerprint=Hash(IntentBytes(c,intent));
 Statement save(d.api,d.db,"INSERT INTO receipts VALUES(?1,?2,?3)");save.K(1,q.id);save.K(2,fingerprint);save.B(3,payload);save.Run();t.Commit();
 return {Code::Committed,r};
 }catch(const Invalid&){return {Code::StorageFailure,{}};}catch(const DbError& e){return {Error(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}}
Result Store::Execute(const Context& c,const Intent& intent,std::uint64_t now,bool awaitWorldSave,std::uint64_t listed){try{if(!ValidContext(c)||!ValidIntent(intent)||now>Max)return {Code::InvalidInput,{}};const auto fingerprint=Hash(IntentBytes(c,intent));auto& d=*impl_;Transaction t(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=c.world)return {Code::WrongWorld,{}};
 const auto old=d.Executed(c,intent);if(old.code!=Code::Missing)return old;
 Statement query(d.api,d.db,"SELECT payload FROM quotes WHERE id=?1");query.K(1,intent.quote);if(!query.Next())return {Code::Missing,{}};
 const auto bytes=query.B(0,1024);
 if(bytes.starts_with("SCP1")){
  const auto pair=Sale::Read(bytes);
  if(!Matches(pair.For(intent.quote),c,intent))return {Code::Conflict,{}};
  const auto result=d.SettleSale(pair,intent,*w,now,false,awaitWorldSave);t.Commit();return result;
 }
 const auto q=ReadQuote(bytes);if(!Matches(q,c,intent))return {Code::Conflict,{}};
 const auto p=d.PlayerRow(c.player);const auto i=d.IssuerRow(q.issuer);Receipt r;r.id=Random();r.world=c.world;r.player=c.player;r.quote=q.id;r.issuer=q.issuer;r.incarnation=q.incarnation;r.generation=q.generation;r.quantity=q.quantity;r.gross=q.gross;r.fee=q.fee;r.side=q.side;r.worldRevision=w->revision;r.marketRevision=w->marketRevision;r.issuerRevision=i?i->revision:0;r.playerRevision=p?p->revision:0;
 if(p){const auto held=std::find_if(p->positions.begin(),p->positions.end(),[&](const auto& pos){return pos.issuer==q.issuer&&pos.generation==q.generation;});if(held!=p->positions.end())r.playerQuantity=held->quantity;}
 auto outcome=Outcome::Accepted;
 if(!p)outcome=Outcome::UnknownPlayer;else if(p->retired||p->incarnation!=q.incarnation)outcome=Outcome::RetiredIncarnation;
 else if(now<q.issuedAtMs||now>q.expiresAtMs)outcome=Outcome::QuoteExpired;else if(p->revision!=q.playerRevision)outcome=Outcome::StalePlayer;else if(w->revision!=q.worldRevision)outcome=Outcome::StaleWorld;
 else if(w->marketRevision!=q.marketRevision)outcome=Outcome::StaleMarket;else if(!i||i->generation!=q.generation||i->revision!=q.issuerRevision)outcome=Outcome::StaleIssuer;else if(!i->active)outcome=Outcome::IssuerUnavailable;
 else if(q.side==Side::Buy&&q.quantity>i->ForSale(listed))outcome=Outcome::SupplyExceeded;else if(q.side==Side::Sell&&q.quantity>r.playerQuantity)outcome=Outcome::InsufficientShares;
 else if(w->revision>=Max||p->revision>=Max||i->revision>=Max)outcome=Outcome::Overflow;
 r.outcome=outcome;r.custodyCommitted=outcome==Outcome::Accepted;
 if(r.custodyCommitted){r.playerQuantity=q.side==Side::Buy?r.playerQuantity+q.quantity:r.playerQuantity-q.quantity;++r.playerRevision;++r.worldRevision;++r.issuerRevision;
 if(r.playerQuantity){Statement set(d.api,d.db,"INSERT INTO positions VALUES(?1,?2,?3,?4) ON CONFLICT(player,issuer) DO UPDATE SET generation=excluded.generation,quantity=excluded.quantity");set.K(1,c.player);set.K(2,q.issuer);set.N(3,q.generation);set.N(4,r.playerQuantity);set.Run();}else{Statement erase(d.api,d.db,"DELETE FROM positions WHERE player=?1 AND issuer=?2");erase.K(1,c.player);erase.K(2,q.issuer);erase.Run();}
 Statement player(d.api,d.db,"UPDATE players SET revision=?2 WHERE id=?1");player.K(1,c.player);player.N(2,r.playerRevision);player.Run();Statement issuer(d.api,d.db,"UPDATE issuers SET revision=?2 WHERE id=?1");issuer.K(1,q.issuer);issuer.N(2,r.issuerRevision);issuer.Run();d.WorldRevision(r.worldRevision);const auto invariant=d.IssuerRow(q.issuer);Need(invariant&&invariant->outsideOwned+invariant->playerOwned<=invariant->issued);}
 const auto payload=ReceiptBytes(r);Statement save(d.api,d.db,"INSERT INTO receipts VALUES(?1,?2,?3)");save.K(1,q.id);save.K(2,fingerprint);save.B(3,payload);save.Run();
 if(awaitWorldSave&&r.custodyCommitted){
  // Same transaction as positions + receipt. A crash cannot leave just
  // one half of the evidence that this fill was waiting on publication.
  Exec(d.api,d.db,"CREATE TABLE IF NOT EXISTS pending_stock_save(revision INTEGER PRIMARY KEY,quote BLOB UNIQUE NOT NULL REFERENCES receipts(quote));");
  Statement mark(d.api,d.db,"INSERT INTO pending_stock_save VALUES(?1,?2)");
  mark.N(1,r.worldRevision);mark.K(2,r.quote);mark.Run();
 }
 t.Commit();return {Code::Committed,r};
 }catch(const Invalid&){return {Code::StorageFailure,{}};}catch(const DbError& e){return {Error(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}}
std::optional<std::string> ReceiptJson(const Receipt& r){try{Need(ValidReceipt(r));return "{\"kind\":\"stock_custody_receipt\",\"schema\":1,\"receipt\":\""+Hex(r.id)+"\",\"world\":\""+Hex(r.world)+"\",\"player\":\""+Hex(r.player)+"\",\"quote\":\""+Hex(r.quote)+"\",\"issuer\":\""+Hex(r.issuer)+"\",\"incarnation\":"+std::to_string(r.incarnation)+",\"generation\":"+std::to_string(r.generation)+",\"side\":\""+(r.side==Side::Buy?"buy":"sell")+"\",\"quantity\":"+std::to_string(r.quantity)+",\"gross\":"+std::to_string(r.gross)+",\"fee\":"+std::to_string(r.fee)+",\"playerQuantity\":"+std::to_string(r.playerQuantity)+",\"playerRevision\":"+std::to_string(r.playerRevision)+",\"worldRevision\":"+std::to_string(r.worldRevision)+",\"marketRevision\":"+std::to_string(r.marketRevision)+",\"issuerRevision\":"+std::to_string(r.issuerRevision)+",\"code\":\""+Name(r.outcome)+"\",\"custodyCommitted\":"+(r.custodyCommitted?"true":"false")+",\"walletValidated\":false,\"nativeApplied\":false,\"wholeActorReady\":false}";}catch(...){return {};}}
bool Store::ConfirmStockThrough(std::uint64_t savedRevision) noexcept{try{
 auto& d=*impl_;
 if(!Scalar(d.api,d.db,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name='pending_stock_save'"))return true;
 Statement clear(d.api,d.db,"DELETE FROM pending_stock_save WHERE revision<=?1");
 clear.N(1,savedRevision);clear.Run();return true;
}catch(...){return false;}}
bool Store::OnlyUnconfirmedStock(const std::filesystem::path& live,const std::filesystem::path& saved,
                               const Key& world,const Key& session) noexcept{try{
 Impl current(live,true),base(saved,true);
 ReadTransaction a(current.api,current.db),b(base.api,base.db);
 const auto now=current.WorldRow(),cut=base.WorldRow();
 Need(now&&cut&&now->world==world&&cut->world==world&&now->host==cut->host&&now->revision>cut->revision);
 // Compare the complete roster, including players with zero positions.
 // Replay only the small unsent suffix in memory. Neither database changes.
 struct Holdings {
  std::uint64_t incarnation,revision,retired;
  std::map<Key,std::pair<std::uint64_t,std::uint64_t>> lots;
  bool operator==(const Holdings&)const=default;
 };
 const auto roster=[](Impl& db){
  std::map<Key,Holdings> out;
  Statement players(db.api,db.db,"SELECT id,incarnation,revision,retired FROM players");
  while(players.Next()){
   Need(out.size()<MaxPlayers);
   Need(out.emplace(players.K<16>(0),Holdings{players.N(1),players.N(2),players.N(3),{}}).second);
  }
  Statement positions(db.api,db.db,"SELECT player,issuer,generation,quantity FROM positions");
  while(positions.Next()){
   auto& lots=out.at(positions.K<16>(0)).lots;
   Need(lots.size()<MaxIssuers&&positions.N(3)>0);
   Need(lots.emplace(positions.K<16>(1),std::pair{positions.N(2),positions.N(3)}).second);
  }
  return out;
 };
 auto expected=roster(base);
 Statement pending(current.api,current.db,"SELECT revision,quote FROM pending_stock_save ORDER BY revision");
 auto frontier=cut->revision;
 unsigned count=0;
 while(pending.Next()){
  Need(++count<=MaxPlayers);
  const auto id=pending.K<16>(1);
  const auto original=[&](Impl& db,const Key& key){
   Statement row(db.api,db.db,"SELECT payload FROM quotes WHERE id=?1");
   row.K(1,key);Need(row.Next());return row.B(0,1024);
  };
  const auto bytes=original(base,id);
  Need(bytes==original(current,id));
  const auto replay=[&](const Quote& q){
   Need(q.context.world==world&&q.context.session==session);
   const auto intent=ExactIntent(q);
   Need(base.Executed(q.context,intent).code==Code::Missing);
   const auto result=current.Executed(q.context,intent);
   Need(result.code==Code::Duplicate&&result.receipt&&result.receipt->custodyCommitted);
   const auto& receipt=*result.receipt;
   Need(receipt.worldRevision==pending.N(0)&&receipt.worldRevision>frontier&&receipt.worldRevision<=now->revision);
   auto& p=expected.at(q.context.player);
   Need(!p.retired&&p.incarnation==q.incarnation&&p.revision==q.playerRevision);
   auto& [generation,qty]=p.lots[q.issuer];
   Need(!qty||generation==q.generation);
   generation=q.generation;
   if(q.side==Side::Buy){Need(qty<=Max-q.quantity);qty+=q.quantity;}
   else{Need(qty>=q.quantity);qty-=q.quantity;}
   Need(qty==receipt.playerQuantity);
   if(!qty)p.lots.erase(q.issuer);
   p.revision=receipt.playerRevision;
  };
  if(bytes.starts_with("SCP1")){
   const auto sale=Sale::Read(bytes);
   Need(id==sale.sell.id&&original(base,sale.buy.id)==bytes&&original(current,sale.buy.id)==bytes);
   replay(sale.sell);replay(sale.buy);
  }else{
   const auto q=ReadQuote(bytes);Need(q.id==id);replay(q);
  }
  frontier=pending.N(0);
 }
 return count&&expected==roster(current);
}catch(...){return false;}}
const char* Name(Code c)noexcept{switch(c){
#define C(n) case Code::n:return #n
 C(Committed);C(Duplicate);C(Missing);C(Conflict);C(InvalidInput);C(WrongWorld);C(UnknownPlayer);C(Stale);C(Capacity);C(Busy);default:return "StorageFailure";
#undef C
}}
const char* Name(Outcome c)noexcept{switch(c){
#define C(n) case Outcome::n:return #n
 C(Accepted);C(UnknownPlayer);C(RetiredIncarnation);C(QuoteMissing);C(QuoteMismatch);C(QuoteExpired);C(StalePlayer);C(StaleWorld);C(StaleMarket);C(StaleIssuer);C(IssuerUnavailable);C(InsufficientShares);C(SupplyExceeded);C(Cancelled);default:return "Overflow";
#undef C
}}
#include "shared-property-custody.inc"

}
