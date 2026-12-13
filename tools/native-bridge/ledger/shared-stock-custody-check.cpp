#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "shared-stock-custody.hpp"
#include "opening-shares.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <barrier>
#include <thread>

namespace c=stonks::custody;
namespace {
unsigned checks=0,serial=0;std::filesystem::path root;
void Check(bool v,const char* label){if(!v)throw std::runtime_error(label);++checks;}
c::Key Id(unsigned n){c::Key k{};k[0]=static_cast<unsigned char>(n);k[1]=static_cast<unsigned char>(n>>8);return k;}
c::Intent Intent(const c::Quote& q){return {q.id,q.issuer,q.incarnation,q.generation,q.quantity,q.playerRevision,q.worldRevision,q.marketRevision,q.issuerRevision,q.side};}
bool Accepted(const c::Result& r){return r.code==c::Code::Committed&&r.receipt&&r.receipt->custodyCommitted&&r.receipt->outcome==c::Outcome::Accepted;}
struct Fixture {
 std::filesystem::path file=root/("case-"+std::to_string(++serial)+".sqlite3");std::unique_ptr<c::Store> store=std::make_unique<c::Store>(file);
 c::Key world=Id(1),host=Id(2),session=Id(3),a=Id(4),b=Id(5),issuer=Id(6);unsigned nextQuote=100;
 Fixture(){Check(store->Configure(world,host)==c::Code::Committed,"configure");Check(store->RegisterPlayer(world,a,1)==c::Code::Committed,"register first");Check(store->RegisterPlayer(world,b,1)==c::Code::Committed,"register second");const c::Issuer i{issuer,1,100,20,true};Check(store->PublishMarket(world,store->ReadWorld()->revision,1,{&i,1})==c::Code::Committed,"publish first market");}
 c::Quote Quote(c::Key player,c::Side side,std::uint64_t quantity){const auto w=store->ReadWorld();const auto p=store->ReadPlayer(world,player);const auto i=store->ReadIssuer(world,issuer);if(!w||!p||!i)throw std::runtime_error("fixture read");c::Quote q;q.context={world,session,player};q.id=Id(++nextQuote);q.issuer=issuer;q.nativeInputFingerprint[0]=1;q.incarnation=p->incarnation;q.generation=i->generation;q.playerRevision=p->revision;q.worldRevision=w->revision;q.marketRevision=w->marketRevision;q.issuerRevision=i->revision;q.quantity=quantity;q.gross=quantity*10;q.fee=1;q.issuedAtMs=100;q.expiresAtMs=200;q.side=side;Check(store->PublishQuote(q,100)==c::Code::Committed,"publish host quote");return q;}
 c::Result Execute(const c::Quote& q,std::uint64_t now=101){return store->Execute(q.context,Intent(q),now);}
};
void FailBuyerWrite(Fixture& f,const c::Quote& sell,const c::Quote& buy);
void DirectSales(){
 auto publish=[](Fixture& f){
  Check(Accepted(f.Execute(f.Quote(f.a,c::Side::Buy,80))),"seller holds remaining float");
  const auto w=f.store->ReadWorld();const auto issuer=f.store->ReadIssuer(f.world,f.issuer);
  Check(w&&issuer&&!issuer->available,"no market float for matched sale");
  c::Quote sell;
  sell.context={f.world,f.session,f.a};sell.id=Id(200);sell.issuer=f.issuer;
  sell.incarnation=sell.generation=1;sell.nativeInputFingerprint[0]=1;
  sell.playerRevision=f.store->ReadPlayer(f.world,f.a)->revision;sell.worldRevision=w->revision;
  sell.marketRevision=w->marketRevision;sell.issuerRevision=issuer->revision;
  sell.quantity=80;sell.gross=13205;sell.side=c::Side::Sell;sell.issuedAtMs=100;sell.expiresAtMs=200;
  auto buy=sell;buy.id=Id(201);buy.context.player=f.b;buy.side=c::Side::Buy;
  buy.playerRevision=f.store->ReadPlayer(f.world,f.b)->revision;
  auto mismatch=buy;++mismatch.gross;
  Check(f.store->PublishSale(sell,mismatch,100)==c::Code::InvalidInput,"different payments blocked");
  auto same=buy;same.context.player=f.a;
  Check(f.store->PublishSale(sell,same,100)==c::Code::InvalidInput,"self sale blocked");
  Check(f.store->PublishSale(sell,buy,100)==c::Code::Committed,"matched sale published");
  Check(f.store->PublishSale(sell,buy,100)==c::Code::Duplicate,"duplicate publication");
  Check(f.store->PublishQuote(sell,100)==c::Code::Conflict,"no standalone conversion");
  return std::pair{sell,buy};
 };
 Fixture f,cut;const auto [sell,buy]=publish(f);publish(cut);
 auto other=buy.context;other.player=f.a;
 Check(f.store->Execute(other,Intent(buy),101).code==c::Code::Conflict,"buyer cannot be impersonated");
 Check(f.Execute(sell).code==c::Code::Busy&&f.Execute(sell).code==c::Code::Busy,"one approval never fills");
 Check(f.store->ReadPlayer(f.world,f.b)->positions.empty(),"no half transfer");
 FailBuyerWrite(f,sell,buy);
 auto result=f.store->Execute(buy.context,Intent(buy),102,true);
 Check(Accepted(result)&&result.receipt->playerQuantity==80,"buyer has all shares");
 const auto prior=f.store->LookupExecuted(sell.context,Intent(sell));
 Check(prior.code==c::Code::Duplicate&&prior.receipt&&!prior.receipt->playerQuantity&&prior.receipt->custodyCommitted
       &&prior.receipt->gross==13205&&prior.receipt->gross==result.receipt->gross
       &&prior.receipt->worldRevision==result.receipt->worldRevision,"one exact transfer with two owner receipts");
 Check(f.store->ReadPlayer(f.world,f.a)->positions.empty()&&!f.store->ReadIssuer(f.world,f.issuer)->available,"supply conserved");
 Check(c::Store::OnlyUnconfirmedStock(f.file,cut.file,f.world,f.session),"checkpoint explains both changed owners");
 f.store=std::make_unique<c::Store>(f.file);
 Check(f.Execute(buy,222).receipt==result.receipt&&f.store->Cancel(sell.context,Intent(sell)).receipt==prior.receipt,
       "reopen cannot undo or duplicate accepted pair");
 Check(f.store->ConfirmStockThrough(result.receipt->worldRevision)&&!c::Store::OnlyUnconfirmedStock(f.file,cut.file,f.world,f.session),
       "confirmed pair cannot roll back");
 for(int type=0;type<4;++type){
  Fixture stale;const auto [s,b]=publish(stale);
  Check(stale.Execute(b).code==c::Code::Busy,"buyer can be first");
  if(type==0)Check(stale.store->Cancel(s.context,Intent(s)).receipt->outcome==c::Outcome::Cancelled,"seller cancellation");
  if(type==1)Check(stale.Execute(s,200).receipt->outcome==c::Outcome::QuoteExpired,"deadline");
  if(type==2){
   Check(Accepted(stale.Execute(stale.Quote(stale.a,c::Side::Sell,1))),"seller used a share");
   Check(stale.Execute(s).receipt->outcome==c::Outcome::StalePlayer,"no oversell");
  }
  if(type==3){
   stale.store=std::make_unique<c::Store>(stale.file);
   Check(stale.Execute(s).code==c::Code::Busy,"approval not inherited across worker restart");
   Check(stale.store->Cancel(b.context,Intent(b)).receipt->outcome==c::Outcome::Cancelled,"buyer cancellation");
  }
  const auto reject=stale.Execute(b),otherReject=stale.Execute(s);
  Check(reject.receipt&&otherReject.receipt&&!reject.receipt->custodyCommitted&&reject.receipt->outcome==otherReject.receipt->outcome
        &&stale.store->ReadPlayer(stale.world,stale.b)->positions.empty(),"pair rejected for both");
 }
}
void UnconfirmedStock(){
 for(auto side:{c::Side::Buy,c::Side::Sell}){
  Fixture live,cut,wrong;
  if(side==c::Side::Sell){
   for(auto* f:{&live,&cut,&wrong})Check(Accepted(f->Execute(f->Quote(f->a,c::Side::Buy,5))),"seed identical positions");
  }
  const auto q=live.Quote(live.a,side,5);
  Check(cut.Quote(cut.a,side,5)==q,"saved quote matches");
  wrong.Quote(wrong.a,side,4);
  const auto result=live.store->Execute(q.context,Intent(q),101,true);
  Check(Accepted(result),"unconfirmed fill");
  const auto allowed=[&]{return c::Store::OnlyUnconfirmedStock(live.file,cut.file,live.world,live.session);};
  Check(allowed(),"only the pending buy or full sale can be discarded");
  Check(!c::Store::OnlyUnconfirmedStock(live.file,wrong.file,live.world,live.session),"changed quote rejected");
  Check(!c::Store::OnlyUnconfirmedStock(live.file,cut.file,live.world,Id(77)),"unrelated session rejected");
  Check(live.store->ConfirmStockThrough(q.worldRevision)&&allowed(),"earlier save cannot release a newer order");
  Check(live.store->ConfirmStockThrough(result.receipt->worldRevision)&&!allowed(),"confirmed fill cannot roll back");
  Check(live.Execute(q).receipt==result.receipt,"confirmation preserves the actual decision");
 }
 Fixture live,cut;
 const auto q=live.Quote(live.a,c::Side::Buy,1);
 cut.Quote(cut.a,c::Side::Buy,1);
 Check(Accepted(live.store->Execute(q.context,Intent(q),101,true)),"first player waiting on save");
 Check(Accepted(live.Execute(live.Quote(live.b,c::Side::Buy,2))),"second player outside pending order");
 Check(!c::Store::OnlyUnconfirmedStock(live.file,cut.file,live.world,live.session),"unrelated position change blocks restore");
}
void OpeningShares(){
 c::OpeningShares lots{};const auto empty=c::EncodeOpeningShares(lots);
 Check(!c::DecodeOpeningShares(empty),"empty opening request refused");
 lots.fill({c::Max,c::Max});const auto full=c::EncodeOpeningShares(lots);
 Check(full.size()<=1024&&c::DecodeOpeningShares(full)==lots,"all opening slots fit the typed action");
 Check(!c::DecodeOpeningShares("0"+full)&&!c::DecodeOpeningShares(full+",")&&
       !c::DecodeOpeningShares(full.substr(1+full.find(',')))&&!c::DecodeOpeningShares("0:1"+empty.substr(3))&&
       !c::DecodeOpeningShares("9007199254740992:1"+empty.substr(3)),"noncanonical, overlong, missing, mismatched and oversized lots rejected");
 Fixture f;const auto first=Id(80),second=Id(81);
 const c::Position basket[]{{f.issuer,1,1},{Id(82),1,1}};
 const auto revision=f.store->ReadWorld()->revision;
 Check(f.store->RegisterPlayer(f.world,first,1,basket)==c::Code::Stale&&
       f.store->ReadWorld()->revision==revision&&!f.store->ReadPlayer(f.world,first)&&
       f.store->ReadIssuer(f.world,f.issuer)->available==80,"unknown issuer rolls back earlier lots and registration");
 const c::Position almost{f.issuer,1,79},last{f.issuer,1,2};
 Check(f.store->RegisterPlayer(f.world,first,1,{&almost,1})==c::Code::Committed&&
       f.store->RegisterPlayer(f.world,second,1,{&last,1})==c::Code::Committed&&
       f.store->ReadPlayer(f.world,second)->positions.at(0).quantity==1&&
       !f.store->ReadIssuer(f.world,f.issuer)->available,"two starting characters cannot overallocate the last share");
 Check(f.store->RegisterPlayer(f.world,first,1,{&last,1})==c::Code::Duplicate&&
       f.store->ReadPlayer(f.world,first)->positions.at(0).quantity==79,"changed retry cannot overwrite initial holdings");
}
struct Sql {
 HMODULE dll=nullptr;void* db=nullptr;int(*open)(const char*,void**,int,const char*)=nullptr;int(*close)(void*)=nullptr;int(*exec)(void*,const char*,int(*)(void*,int,char**,char**),void*,char**)=nullptr;
 explicit Sql(const std::filesystem::path& file){dll=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!dll)throw std::runtime_error("fixture SQLite");open=reinterpret_cast<decltype(open)>(GetProcAddress(dll,"sqlite3_open_v2"));close=reinterpret_cast<decltype(close)>(GetProcAddress(dll,"sqlite3_close_v2"));exec=reinterpret_cast<decltype(exec)>(GetProcAddress(dll,"sqlite3_exec"));const auto p=file.u8string();if(!open||!close||!exec||open(reinterpret_cast<const char*>(p.c_str()),&db,2,nullptr))throw std::runtime_error("fixture SQLite open");}
 ~Sql(){if(db)close(db);if(dll)FreeLibrary(dll);}bool Run(const char* sql){return exec(db,sql,nullptr,nullptr,nullptr)==0;}
};
void FailBuyerWrite(Fixture& f,const c::Quote& sell,const c::Quote& buy){
 Sql sql(f.file);
 // Fail the second receipt after both position writes and the seller receipt.
 Check(sql.Run("CREATE TRIGGER fail_buyer BEFORE INSERT ON receipts WHEN substr(NEW.quote,1,1)=x'C9' "
               "BEGIN SELECT RAISE(ABORT,'buyer receipt'); END;"),"install buyer receipt fault");
 Check(f.store->Execute(buy.context,Intent(buy),102,true).code==c::Code::StorageFailure,"second receipt failed");
 Check(f.store->LookupExecuted(sell.context,Intent(sell)).code==c::Code::Missing
    &&f.store->LookupExecuted(buy.context,Intent(buy)).code==c::Code::Missing,"neither receipt persisted");
 const auto seller=f.store->ReadPlayer(f.world,f.a),buyer=f.store->ReadPlayer(f.world,f.b);
 Check(seller&&buyer&&seller->positions.size()==1&&seller->positions[0].quantity==sell.quantity
    &&buyer->positions.empty()&&seller->revision==sell.playerRevision&&buyer->revision==buy.playerRevision
    &&f.store->ReadWorld()->revision==buy.worldRevision,"both original portfolios and revisions restored");
 Check(sql.Run("DROP TRIGGER fail_buyer"),"remove buyer receipt fault");
}
void Cancellation(){
 Fixture f;const auto q=f.Quote(f.a,c::Side::Buy,10);const auto w=*f.store->ReadWorld();
 auto wrong=q.context;wrong.player=f.b;Check(f.store->Cancel(wrong,Intent(q)).code==c::Code::Conflict,"foreign owner cannot cancel another quote");
 auto changed=Intent(q);++changed.quantity;Check(f.store->Cancel(q.context,changed).code==c::Code::Conflict,"cancel requires exact original semantic intent");
 auto absent=Intent(q);absent.quote=Id(800);Check(f.store->Cancel(q.context,absent).code==c::Code::Missing,"cancel never invents an unpublished quote");
 const auto cancelled=f.store->Cancel(q.context,Intent(q));Check(cancelled.code==c::Code::Committed&&cancelled.receipt&&cancelled.receipt->outcome==c::Outcome::Cancelled&&!cancelled.receipt->custodyCommitted,"undecided quote receives durable cancellation receipt");
 Check(f.store->ReadWorld()->revision==w.revision&&f.store->ReadPlayer(f.world,f.a)->revision==0&&f.store->ReadPlayer(f.world,f.a)->positions.empty()&&f.store->ReadIssuer(f.world,f.issuer)->available==80,"cancel does not alter supply holdings or revisions");
 const auto wire=c::ReceiptJson(*cancelled.receipt);Check(wire&&wire->find("\"code\":\"Cancelled\"")!=std::string::npos,"typed cancellation receipt encodes independently");
 f.store.reset();f.store=std::make_unique<c::Store>(f.file);auto next=q.context;next.session=Id(99);
 const auto delayed=f.store->Execute(next,Intent(q),101);Check(delayed.code==c::Code::Duplicate&&delayed.receipt==cancelled.receipt,"late execute cannot revive cancellation after store reopen and reconnect");
 Check(f.store->Cancel(next,Intent(q)).receipt==cancelled.receipt,"cancel retry returns immutable original receipt");
 const auto acceptedQuote=f.Quote(f.a,c::Side::Buy,10);const auto accepted=f.Execute(acceptedQuote);Check(Accepted(accepted),"execution-before-cancellation setup");
 const auto revision=f.store->ReadWorld()->revision;const auto tooLate=f.store->Cancel(acceptedQuote.context,Intent(acceptedQuote));Check(tooLate.code==c::Code::Duplicate&&tooLate.receipt==accepted.receipt&&f.store->ReadWorld()->revision==revision&&f.store->ReadPlayer(f.world,f.a)->positions[0].quantity==10,"cancel cannot reverse a committed purchase");
 const auto sell=f.Quote(f.a,c::Side::Sell,5);Check(f.store->Cancel(sell.context,Intent(sell)).receipt->outcome==c::Outcome::Cancelled&&f.store->ReadPlayer(f.world,f.a)->positions[0].quantity==10,"cancelled sale preserves the existing position");
 const auto rollback=f.Quote(f.a,c::Side::Buy,1);{Sql sql(f.file);Check(sql.Run("CREATE TRIGGER reject_cancel_receipt BEFORE INSERT ON receipts BEGIN SELECT RAISE(ABORT,'cancel fault'); END;"),"install receipt persistence failure");}
 Check(f.store->Cancel(rollback.context,Intent(rollback)).code==c::Code::StorageFailure&&f.store->LookupExecuted(rollback.context,Intent(rollback)).code==c::Code::Missing,"failed cancellation persistence is not acknowledged as a decision");
}
void CancellationRace(){
 Fixture f;const auto q=f.Quote(f.a,c::Side::Buy,10);const auto initial=f.store->ReadWorld()->revision;
 std::barrier gate(3);c::Result cancel,execute;std::exception_ptr cancelFailure,executeFailure;
 auto run=[&](bool cancelling,c::Result& result,std::exception_ptr& failure){bool started=false;try{c::Store store(f.file);gate.arrive_and_wait();started=true;result=cancelling?store.Cancel(q.context,Intent(q)):store.Execute(q.context,Intent(q),101);}catch(...){failure=std::current_exception();if(!started)gate.arrive_and_drop();}};
 std::thread first(run,true,std::ref(cancel),std::ref(cancelFailure)),second(run,false,std::ref(execute),std::ref(executeFailure));gate.arrive_and_wait();first.join();second.join();
 Check(!cancelFailure&&!executeFailure&&cancel.receipt&&execute.receipt,"independent store connections complete execute/cancel race");
 Check(cancel.receipt==execute.receipt,"racing cancellation and execution return exactly the same durable decision");
 const auto accepted=cancel.receipt->outcome==c::Outcome::Accepted;Check(accepted||cancel.receipt->outcome==c::Outcome::Cancelled,"race has one accepted or cancelled outcome");
 const auto player=f.store->ReadPlayer(f.world,f.a);Check(player&&player->revision==(accepted?1u:0u)&&f.store->ReadWorld()->revision==initial+(accepted?1:0)&&player->positions.size()==(accepted?1u:0u),"race applies shared allocation zero or one times");
 Check(f.Execute(q,1000).receipt==cancel.receipt,"later duplicate cannot change racing decision");
}
void Basic(){Fixture f;Check(f.store->Configure(f.world,f.host)==c::Code::Duplicate,"configure duplicate");Check(f.store->Configure(Id(20),f.host)==c::Code::Conflict,"world immutable");Check(f.store->RegisterPlayer(f.world,f.host,1)==c::Code::InvalidInput,"host not double counted");
 auto buy=f.Quote(f.a,c::Side::Buy,50);auto result=f.Execute(buy);Check(Accepted(result),"buy custody accepted");const auto first=*result.receipt;Check(!first.walletValidated&&!first.nativeApplied&&!first.wholeActorReady,"no wallet/apply/Ready claim");auto issuer=f.store->ReadIssuer(f.world,f.issuer);Check(issuer&&issuer->outsideOwned==20&&issuer->playerOwned==50&&issuer->available==30,"global supply exact");Check(f.store->RegisterPlayer(f.world,f.a,2)==c::Code::Conflict,"new incarnation cannot erase holdings");Check(f.store->RegisterPlayer(f.world,f.a,1)==c::Code::Duplicate,"returning cannot reset holdings");
 result=f.Execute(buy,1000);Check(result.code==c::Code::Duplicate&&result.receipt==first,"retry before TTL/revision checks");auto reconnect=buy.context;reconnect.session=Id(88);result=f.store->Execute(reconnect,Intent(buy),1000);Check(result.code==c::Code::Duplicate&&result.receipt==first,"retry survives new authenticated session");auto changed=Intent(buy);++changed.quantity;Check(f.store->Execute(buy.context,changed,101).code==c::Code::Conflict,"quote reuse changed intent conflicts");auto thief=buy.context;thief.player=f.b;Check(f.store->Execute(thief,Intent(buy),101).code==c::Code::Conflict,"other player cannot retrieve receipt");
 auto tooMany=f.Quote(f.b,c::Side::Buy,31);result=f.Execute(tooMany);Check(result.receipt&&result.receipt->outcome==c::Outcome::SupplyExceeded&&!result.receipt->custodyCommitted,"cannot exceed issued including host");Check(f.Execute(tooMany,1000).code==c::Code::Duplicate,"rejected decision dedup");
 auto sell=f.Quote(f.a,c::Side::Sell,20);result=f.Execute(sell);Check(Accepted(result)&&result.receipt->playerQuantity==30,"sell exact owned shares");auto oversell=f.Quote(f.a,c::Side::Sell,31);result=f.Execute(oversell);Check(result.receipt&&result.receipt->outcome==c::Outcome::InsufficientShares,"oversell rejected");auto other=f.Quote(f.b,c::Side::Buy,50);Check(Accepted(f.Execute(other)),"second player buys remaining supply");issuer=f.store->ReadIssuer(f.world,f.issuer);Check(issuer&&issuer->playerOwned==80&&issuer->outsideOwned==20&&issuer->available==0,"all players plus host exactly100 percent");
 const auto json=c::ReceiptJson(first);Check(json&&json->size()<4096&&json->find("\"walletValidated\":false")!=std::string::npos,"bounded honest receipt JSON");auto falseClaim=first;falseClaim.walletValidated=true;Check(!c::ReceiptJson(falseClaim),"wallet claim rejected by encoder");
 f.store.reset();f.store=std::make_unique<c::Store>(f.file);result=f.store->Execute(reconnect,Intent(buy),5000);Check(result.code==c::Code::Duplicate&&result.receipt==first,"reopen preserves exact receipt");Check(f.store->ReadPlayer(f.world,f.a)->positions[0].quantity==30,"reopen preserves current custody");}
void ReverseSplitCapacity(){
 Fixture f;
 const c::Issuer i{f.issuer,1,100,20,true};
 Check(Accepted(f.Execute(f.Quote(f.a,c::Side::Buy,7))),"first lot");
 Check(Accepted(f.Execute(f.Quote(f.b,c::Side::Buy,73))),"take remaining float");
 f.store.reset();f.store=std::make_unique<c::Store>(f.file);
 const auto w=*f.store->ReadWorld();
 Check(f.store->ReverseSplitFits(f.world,i,5)==false,"two rounded lots need 17 of 16 shares");
 Check(!f.store->ReverseSplitFits(f.world,i,1)&&!f.store->ReverseSplitFits(Id(42),i,5),"invalid call has no decision");
 auto stale=i;stale.issued=101;
 Check(!f.store->ReverseSplitFits(f.world,stale,5),"stale issuer has no decision");
 Check(f.store->ReadWorld()->revision==w.revision&&f.store->ReadIssuer(f.world,i.id)->available==0,"no preflight writes");
 Check(f.store->PublishMarket(f.world,w.revision,w.marketRevision+1,{&i,1})==c::Code::Committed,"market advances unchanged");
 Check(Accepted(f.Execute(f.Quote(f.b,c::Side::Sell,3))),"release enough for rounding");
 Check(f.store->ReverseSplitFits(f.world,i,5)==true,"2+14 fits exactly");
 const auto next=*f.store->ReadWorld();const c::Issuer reduced{i.id,1,20,4,true};
 const c::StockSplit split{i.id,1,100,5,true,29297};
 Check(f.store->PublishMarket(f.world,next.revision,next.marketRevision+1,{&reduced,1},{&split,1})==c::Code::Committed,"later split can commit");
 Check(f.store->ReadIssuer(f.world,i.id)->available==0,"exactly full after rounding");
}
void StockSplits(){
 Fixture f;
 f.store.reset();
 {Sql db(f.file);Check(db.Run("DROP TABLE stock_splits;PRAGMA user_version=6;"),"prior splitless custody v6");}
 f.store=std::make_unique<c::Store>(f.file);
 for(auto player:{f.a,f.b})Check(Accepted(f.Execute(f.Quote(player,c::Side::Buy,player==f.a?7:14))),"pre-split owner");
 auto w=*f.store->ReadWorld();
 const auto player=f.store->ReadPlayer(f.world,f.a)->revision;
 c::Issuer i{f.issuer,1,20,4,true};
 c::StockSplit split{f.issuer,1,100,5,true,29296};
 const auto publish=[&]{return f.store->PublishMarket(f.world,w.revision,w.marketRevision+1,{&i,1},{&split,1});};
 i.outsideOwned=16;Check(publish()==c::Code::Capacity,"rounded positions cannot exceed float");
 i.outsideOwned=4;split.before=99;Check(publish()==c::Code::Conflict,"stale split refused");
 Check(f.store->ReadPlayer(f.world,f.a)->revision==player,"failed split leaves both owners alone");
 split.before=100;
 {Sql db(f.file);Check(db.Run("CREATE TRIGGER split_write_failure BEFORE INSERT ON stock_splits WHEN (SELECT count(*) FROM stock_splits)>0 BEGIN SELECT RAISE(ABORT,'test'); END;"),"interrupt second owner");}
 Check(publish()!=c::Code::Committed&&f.store->ReadWorld()->revision==w.revision&&
    f.store->ReadIssuer(f.world,f.issuer)->playerOwned==21&&f.store->ReadSplits(f.world,f.a,1,0,player)->empty(),"no partial owner adjustment on failure");
 {Sql db(f.file);Check(db.Run("DROP TRIGGER split_write_failure"),"restore split storage");}
 Check(publish()==c::Code::Committed&&publish()==c::Code::Duplicate,"one reverse split");
 Check(f.store->ReadPlayer(f.world,f.a)->positions.at(0).quantity==2&&f.store->ReadPlayer(f.world,f.b)->positions.at(0).quantity==3,"round per owner");
 Check(f.store->ReadIssuer(f.world,f.issuer)->available==11&&f.store->ReadPlayer(f.world,f.a)->revision==player+1,"atomic supply and owner revisions");
 f.store.reset();f.store=std::make_unique<c::Store>(f.file);
 w=*f.store->ReadWorld();
 Check(f.store->MatchCheckpoint(f.world,f.host,w.revision,w.marketRevision,{&i,1})==c::Code::Committed,"split checkpoint reopens");
 split={f.issuer,1,20,5,false,29301};i.issued=100;i.outsideOwned=20;
 Check(publish()==c::Code::Committed&&f.store->ReadIssuer(f.world,f.issuer)->playerOwned==25,"forward split");
 {Sql db(f.file);Check(!db.Run("UPDATE stock_splits SET before_qty=9")&&!db.Run("DELETE FROM stock_splits"),"split receipts immutable");}
 const auto owner=f.store->ReadSplits(f.world,f.a,1,0,player+2);
 Check(owner&&owner->size()==2&&owner->at(0).before==7&&owner->at(0).after==2&&owner->at(1).before==2&&owner->at(1).after==10,"only this owner's immutable split chain");
 const auto tail=f.store->ReadSplits(f.world,f.b,1,player+1,player+2);
 Check(tail&&tail->size()==1&&tail->at(0).before==3&&tail->at(0).after==15,"revision cursor excludes prior split");
 Check(!f.store->ReadSplits(f.world,f.b,2,0,player+2)&&!f.store->ReadSplits(f.world,f.a,1,0,player+3),"wrong incarnation and future revisions refused");
 Check(Accepted(f.Execute(f.Quote(f.b,c::Side::Sell,15))),"sell the adjusted holding");
}
void Market(){Fixture f;auto buy=f.Quote(f.a,c::Side::Buy,10);Check(Accepted(f.Execute(buy)),"market fixture holds");auto w=*f.store->ReadWorld();c::Issuer i{f.issuer,2,100,20,true};Check(f.store->PublishMarket(f.world,w.revision,2,{&i,1})==c::Code::Conflict,"held issuer generation replacement rejected");Check(f.store->PublishMarket(f.world,w.revision,2,{&i,1})==c::Code::Conflict,"conflict leaves market unchanged");
 i={Id(99),1,100,0,true};Check(f.store->PublishMarket(f.world,w.revision,2,{&i,1})==c::Code::Conflict,"held issuer removal rejected");i={f.issuer,1,25,20,true};Check(f.store->PublishMarket(f.world,w.revision,2,{&i,1})==c::Code::Conflict,"supply shrink below custody rejected");i={f.issuer,1,100,95,true};Check(f.store->PublishMarket(f.world,w.revision,2,{&i,1})==c::Code::Conflict,"outside holdings cannot steal custody");Check(f.store->ReadWorld()->revision==w.revision,"failed market updates atomic");
 i={f.issuer,1,100,30,true};Check(f.store->PublishMarket(f.world,w.revision,2,{&i,1})==c::Code::Committed,"valid host outside change");Check(f.store->ReadIssuer(f.world,f.issuer)->available==60,"outside change reflected");Check(f.store->PublishMarket(f.world,0,2,{&i,1})==c::Code::Duplicate,"exact market retry before stale check");i.outsideOwned=31;Check(f.store->PublishMarket(f.world,0,2,{&i,1})==c::Code::Conflict,"market revision cannot change meaning");
 const auto sell=f.Quote(f.a,c::Side::Sell,10);Check(Accepted(f.Execute(sell)),"liquidate ordinary holding");Check(f.store->RegisterPlayer(f.world,f.a,2)==c::Code::Conflict,"zero custody alone cannot authorize replacement");Check(f.store->RetirePlayer(f.world,f.a,1)==c::Code::Committed,"record retirement before replacement");Check(f.store->RegisterPlayer(f.world,f.a,2)==c::Code::Committed,"new incarnation after recorded retirement");Check(f.store->RegisterPlayer(f.world,f.a,1)==c::Code::Stale,"old incarnation cannot reopen");auto retry=f.Execute(buy,1000);Check(retry.code==c::Code::Duplicate&&retry.receipt->incarnation==1,"old incarnation receipt remains exact");
 w=*f.store->ReadWorld();i={f.issuer,2,100,0,true};Check(f.store->PublishMarket(f.world,w.revision,3,{&i,1})==c::Code::Committed,"unheld generation may replace");}
void Quotes(){Fixture f;const auto one=f.Quote(f.a,c::Side::Buy,1);auto changed=one;changed.gross++;Check(f.store->PublishQuote(changed,100)==c::Code::Conflict,"host quote immutable");Check(f.store->PublishQuote(one,100)==c::Code::Duplicate,"exact host quote retry");auto expired=f.Execute(one,201);Check(expired.receipt&&expired.receipt->outcome==c::Outcome::QuoteExpired,"expiry rejected");Check(f.Execute(one,101).code==c::Code::Duplicate,"expired rejection cannot become acceptance");
 auto a=f.Quote(f.a,c::Side::Buy,60),b=f.Quote(f.b,c::Side::Buy,60);c::Store competing(f.file);Check(Accepted(f.Execute(a)),"first competing quote wins");const auto result=competing.Execute(b.context,Intent(b),101);Check(result.receipt&&result.receipt->outcome==c::Outcome::StaleWorld,"other store stale quote cannot oversubscribe");Check(f.store->ReadIssuer(f.world,f.issuer)->playerOwned==60,"competing store supply invariant");
 auto next=f.Quote(f.b,c::Side::Buy,1);auto bad=Intent(next);bad.generation++;Check(f.store->Execute(next.context,bad,101).code==c::Code::Conflict,"generation mismatch rejected");bad=Intent(next);bad.playerRevision++;Check(f.store->Execute(next.context,bad,101).code==c::Code::Conflict,"quote revision mismatch rejected");auto wrong=next.context;wrong.session=Id(88);Check(f.store->Execute(wrong,Intent(next),101).code==c::Code::Conflict,"unexecuted quote bound to original session");wrong=next.context;wrong.world=Id(99);Check(f.store->Execute(wrong,Intent(next),101).code==c::Code::WrongWorld,"wrong world rejected");}
void Rollback(){Fixture f;const auto quote=f.Quote(f.a,c::Side::Buy,10);const auto before=*f.store->ReadWorld();{Sql sql(f.file);Check(sql.Run("BEGIN IMMEDIATE"),"hold concurrent writer fixture");Check(f.Execute(quote).code==c::Code::Busy,"busy execution does not become acceptance");Check(sql.Run("ROLLBACK"),"release concurrent writer fixture");Check(sql.Run("CREATE TRIGGER fixture_receipt_failure BEFORE INSERT ON receipts BEGIN SELECT RAISE(ABORT,'fixture'); END;"),"install rollback fixture");}auto result=f.Execute(quote);Check(result.code==c::Code::StorageFailure&&!result.receipt,"receipt failure propagated");Check(f.store->ReadWorld()->revision==before.revision&&f.store->ReadPlayer(f.world,f.a)->positions.empty()&&f.store->ReadIssuer(f.world,f.issuer)->available==80,"failed receipt rolls back quantity and revisions");{Sql sql(f.file);Check(sql.Run("DROP TRIGGER fixture_receipt_failure"),"release rollback fixture");}Check(Accepted(f.Execute(quote)),"same quote succeeds after failed transaction");{Sql sql(f.file);Check(!sql.Run("UPDATE receipts SET payload=x'00'"),"immutable receipt SQL guard");Check(!sql.Run("DELETE FROM receipts"),"receipt cannot be deleted");Check(sql.Run("DROP TRIGGER receipts_no_update;UPDATE receipts SET payload=x'00'"),"install corrupted receipt fixture");}Check(f.Execute(quote).code==c::Code::StorageFailure,"corrupt receipt never reported duplicate accepted");}
void SharedListing(){
 Fixture f; // 100 issued, 20 outside, current public ceiling 60
 auto remaining=[&](std::uint64_t listed){return f.store->ReadIssuer(f.world,f.issuer)->ForSale(listed);};
 const auto fill=[&](const c::Quote& q,std::uint64_t listed){
  return f.store->Execute(q.context,Intent(q),101,false,listed);
 };
 Check(remaining(60)==40&&remaining(0)==0&&remaining(200)==80,"public listing bounded by physical supply");
 Check(Accepted(fill(f.Quote(f.a,c::Side::Buy,39),60))&&remaining(60)==1,"first owner leaves one listed share");
 const auto tooMany=f.Quote(f.b,c::Side::Buy,2);
 const auto rejected=fill(tooMany,60);
 Check(rejected.receipt&&rejected.receipt->outcome==c::Outcome::SupplyExceeded&&
       !rejected.receipt->custodyCommitted&&remaining(60)==1,"second owner cannot reuse first owner's listing");
 Check(fill(tooMany,90).code==c::Code::Duplicate&&f.store->ReadPlayer(f.world,f.b)->positions.empty(),"replay after expansion never fills a rejected order");
 const auto last=f.Quote(f.b,c::Side::Buy,1),racing=f.Quote(f.a,c::Side::Buy,1);
 Check(Accepted(fill(last,60))&&remaining(60)==0,"second owner buys last listed share");
 const auto missed=fill(racing,60);
 Check(missed.receipt&&!missed.receipt->custodyCommitted&&remaining(60)==0,"two quotes cannot fill last listing twice");
 Check(remaining(50)==0&&f.store->ReadIssuer(f.world,f.issuer)->playerOwned==40,"shrinking listing preserves holdings");
 Check(Accepted(fill(f.Quote(f.a,c::Side::Sell,5),50))&&remaining(50)==0&&remaining(60)==5,"sales remain possible above listing");
 Check(Accepted(fill(f.Quote(f.b,c::Side::Buy,5),60))&&remaining(60)==0,"resold supply shared across players");
 const auto falling=f.Quote(f.a,c::Side::Buy,1);
 const auto shrunk=fill(falling,59);
 Check(remaining(61)==1&&shrunk.receipt&&shrunk.receipt->outcome==c::Outcome::SupplyExceeded,"check current listing at execution");
 Check(Accepted(fill(f.Quote(f.a,c::Side::Buy,40),100))&&remaining(101)==0,"full ownership leaves zero public supply");
}
void ExactBounds(){Fixture f;auto w=*f.store->ReadWorld();c::Issuer issuer{f.issuer,1,c::Max,c::Max-1,true};Check(f.store->PublishMarket(f.world,w.revision,2,{&issuer,1})==c::Code::Committed,"exact maximum native supply");auto quote=f.Quote(f.a,c::Side::Buy,1);quote.id=Id(999);quote.gross=c::Max-1;Check(f.store->PublishQuote(quote,100)==c::Code::Committed,"exact maximum total consideration");Check(Accepted(f.Execute(quote)),"max consideration custody transfer");const auto actual=f.store->ReadIssuer(f.world,f.issuer);Check(actual&&actual->playerOwned==1&&actual->outsideOwned==c::Max-1&&actual->available==0,"integer conservation at exact ceiling");auto overflow=f.Quote(f.b,c::Side::Buy,1);overflow.id=Id(1000);overflow.gross=c::Max;overflow.fee=1;Check(f.store->PublishQuote(overflow,100)==c::Code::InvalidInput,"gross plus fee overflow rejected");const auto rejected=f.Execute(f.Quote(f.b,c::Side::Buy,1));Check(rejected.receipt&&rejected.receipt->outcome==c::Outcome::SupplyExceeded,"one share beyond exact maximum rejected");}
void Recovery(){Fixture f;const auto buy=f.Quote(f.a,c::Side::Buy,10);const auto intent=Intent(buy);const auto initial=*f.store->ReadWorld();
 Check(f.store->LookupExecuted(buy.context,intent).code==c::Code::Missing&&f.store->ReadWorld()->revision==initial.revision&&f.store->ReadPlayer(f.world,f.a)->positions.empty(),"lookup cannot execute a published uncommitted quote");
 auto missing=intent;missing.quote=Id(9000);Check(f.store->LookupExecuted(buy.context,missing).code==c::Code::Missing,"unknown receipt remains missing, never rejection/refund");
 const auto executed=f.Execute(buy);Check(Accepted(executed),"recovery fixture commit");const auto original=*executed.receipt;auto w=*f.store->ReadWorld();c::Issuer blocked{f.issuer,1,25,20,true};
 Check(f.store->PublishMarket(f.world,w.revision,2,{&blocked,1})==c::Code::Conflict,"actual stale supply failure while receipt already committed");
 auto recovered=f.store->LookupExecuted(buy.context,intent);Check(recovered.code==c::Code::Duplicate&&recovered.receipt==original,"committed receipt recovers after native supply rejection");
 blocked={f.issuer,2,100,20,true};Check(f.store->PublishMarket(f.world,w.revision,2,{&blocked,1})==c::Code::Conflict,"actual held generation failure while receipt committed");
 recovered=f.store->LookupExecuted(buy.context,intent);Check(recovered.code==c::Code::Duplicate&&recovered.receipt==original&&f.store->ReadWorld()->revision==w.revision,"generation failure recovery does not mutate economic revision");
 const c::Issuer changed{f.issuer,1,100,30,true};Check(f.store->PublishMarket(f.world,w.revision,2,{&changed,1})==c::Code::Committed,"current market advances independently of old receipt");w=*f.store->ReadWorld();
 auto reconnect=buy.context;reconnect.session=Id(88);recovered=f.store->LookupExecuted(reconnect,intent);Check(recovered.code==c::Code::Duplicate&&recovered.receipt==original&&f.store->ReadWorld()->revision==w.revision&&f.store->ReadPlayer(f.world,f.a)->positions[0].quantity==10,"read-only recovery crosses authenticated reconnect and stale current market without reexecution");
 Check(!recovered.receipt->walletValidated&&!recovered.receipt->nativeApplied&&!recovered.receipt->wholeActorReady,"recovery makes no wallet/apply/actor Ready claim");
 auto wrong=buy.context;wrong.player=f.b;Check(f.store->LookupExecuted(wrong,intent).code==c::Code::Conflict,"another actor cannot recover receipt");wrong=buy.context;wrong.world=Id(90);Check(f.store->LookupExecuted(wrong,intent).code==c::Code::WrongWorld,"another world cannot recover receipt");wrong=buy.context;wrong.session={};Check(f.store->LookupExecuted(wrong,intent).code==c::Code::InvalidInput,"missing authenticated session rejected");
 for(unsigned n=0;n<9;++n){auto altered=intent;switch(n){case 0:altered.incarnation++;break;case 1:altered.issuer=Id(50);break;case 2:altered.generation++;break;case 3:altered.quantity++;break;case 4:altered.side=c::Side::Sell;break;case 5:altered.playerRevision++;break;case 6:altered.worldRevision++;break;case 7:altered.marketRevision++;break;case 8:altered.issuerRevision++;break;}Check(f.store->LookupExecuted(buy.context,altered).code==c::Code::Conflict,"any changed semantic intent conflicts with immutable receipt");}
 {Sql sql(f.file);Check(sql.Run("BEGIN IMMEDIATE"),"concurrent writer held during recovery");recovered=f.store->LookupExecuted(buy.context,intent);Check(recovered.code==c::Code::Duplicate&&recovered.receipt==original,"WAL recovery needs no writer lock");Check(sql.Run("ROLLBACK"),"release concurrent recovery fixture writer");}
 const auto expired=f.Quote(f.b,c::Side::Buy,1);const auto rejection=f.Execute(expired,201);Check(rejection.receipt&&rejection.receipt->outcome==c::Outcome::QuoteExpired,"durable rejection fixture");Check(f.store->LookupExecuted(expired.context,Intent(expired)).receipt==rejection.receipt,"only actual immutable rejection can be recovered for local refund");
 const auto sell=f.Quote(f.a,c::Side::Sell,10);Check(Accepted(f.Execute(sell)),"release custody through actual sale");Check(f.store->RegisterPlayer(f.world,f.a,2)==c::Code::Conflict,"zero custody alone cannot authorize replacement");Check(f.store->RetirePlayer(f.world,f.a,1)==c::Code::Committed,"record retirement before replacement");Check(f.store->RegisterPlayer(f.world,f.a,2)==c::Code::Committed,"new incarnation after recorded retirement");w=*f.store->ReadWorld();const c::Issuer replacement{Id(99),1,100,0,true};Check(f.store->PublishMarket(f.world,w.revision,3,{&replacement,1})==c::Code::Committed,"old issuer removed after native holding disposed");
 recovered=f.store->LookupExecuted(buy.context,intent);Check(recovered.code==c::Code::Duplicate&&recovered.receipt==original,"prior incarnation and removed issuer do not erase an executed decision");
 f.store.reset();f.store=std::make_unique<c::Store>(f.file);const auto beforeReopen=*f.store->ReadWorld();recovered=f.store->LookupExecuted(reconnect,intent);Check(recovered.code==c::Code::Duplicate&&recovered.receipt==original&&f.store->ReadWorld()->revision==beforeReopen.revision&&f.store->ReadPlayer(f.world,f.a)->incarnation==2,"reopen recovery leaves current replacement and economic revision unchanged");
 {Sql sql(f.file);Check(sql.Run("DROP TRIGGER receipts_no_update;UPDATE receipts SET payload=CAST(substr(payload,1,68)||x'63000000000000000000000000000000'||substr(payload,85) AS BLOB)"),"install structurally valid but wrong issuer receipt fixture");}
 Check(f.store->LookupExecuted(buy.context,intent).code==c::Code::StorageFailure,"valid-shaped corrupt receipt identity is not a recovery decision");Check(f.Execute(buy).code==c::Code::StorageFailure,"execution duplicate shares recovery integrity validator");
}
}
void Checkpoint(){Fixture f;const auto world=*f.store->ReadWorld();const c::Issuer issuer{f.issuer,1,100,20,true};
 Check(f.store->MatchCheckpoint(f.world,f.host,world.revision,world.marketRevision,{&issuer,1})==c::Code::Committed,"exact saved custody frontier and complete issuer frame match");
 Check(f.store->MatchCheckpoint(f.world,Id(90),world.revision,world.marketRevision,{&issuer,1})==c::Code::WrongWorld,"foreign host cannot match another world checkpoint");
 auto changed=issuer;changed.outsideOwned++;
 Check(f.store->MatchCheckpoint(f.world,f.host,world.revision,world.marketRevision,{&changed,1})==c::Code::Conflict&&f.store->ReadWorld()->revision==world.revision,"same-revision different native holdings rejected without repairing ledger");
 Check(f.store->RegisterPlayer(f.world,f.a,1)==c::Code::Duplicate&&f.store->ReadWorld()->revision==world.revision,"idempotent reconnect preserves recorded world frontier");
 Check(f.store->RegisterPlayer(f.world,Id(91),1)==c::Code::Committed&&f.store->ReadWorld()->revision==world.revision+1,"new character binding advances shared checkpoint frontier");
 Check(f.store->MatchCheckpoint(f.world,f.host,world.revision,world.marketRevision,{&issuer,1})==c::Code::Conflict,"registration after a save prevents stale checkpoint adoption");
 Check(f.store->RetirePlayer(f.world,f.a,1)==c::Code::Committed,"retirement changes shared frontier before replacement");const auto registered=*f.store->ReadWorld();
 Check(f.store->RegisterPlayer(f.world,f.a,2)==c::Code::Committed&&f.store->ReadWorld()->revision==registered.revision+1,"replacement binding advances shared checkpoint frontier");
 const auto before=*f.store->ReadWorld();const auto buy=f.Quote(f.b,c::Side::Buy,1);Check(Accepted(f.Execute(buy)),"accepted allocation recorded after checkpoint");
 Check(f.store->MatchCheckpoint(f.world,f.host,before.revision,before.marketRevision,{&issuer,1})==c::Code::Conflict,"accepted purchase cannot be discarded by older native world");
 Check(f.store->ReadPlayer(f.world,f.b)->positions.size()==1,"rejected recovery preserves acknowledged purchased holding");
}

void Retirement(){Fixture f;
 const auto buy=f.Quote(f.a,c::Side::Buy,40);Check(Accepted(f.Execute(buy)),"retirement actual managed allocation");
 Check(Accepted(f.Execute(f.Quote(f.b,c::Side::Buy,10))),"other player holds separate shares");
 const auto pending=f.Quote(f.a,c::Side::Buy,1);const auto world=*f.store->ReadWorld();const auto issuer=*f.store->ReadIssuer(f.world,f.issuer);const auto player=*f.store->ReadPlayer(f.world,f.a);
 Check(f.store->RetirePlayer(Id(900),f.a,1)==c::Code::WrongWorld,"retirement wrong world rejected");
 Check(f.store->RetirePlayer(f.world,f.host,1)==c::Code::InvalidInput,"native host outside ownership cannot be retired as managed guest");
 Check(f.store->RetirePlayer(f.world,Id(901),1)==c::Code::UnknownPlayer,"retirement cannot create unknown identity");
 Check(f.store->RetirePlayer(f.world,f.a,2)==c::Code::Stale,"future incarnation cannot retire current actor");
 Check(f.store->RetirePlayer(f.world,f.a,1)==c::Code::Committed,"retirement releases and fences one atomic commit");
 const auto after=*f.store->ReadPlayer(f.world,f.a);const auto market=*f.store->ReadIssuer(f.world,f.issuer);const auto retired=f.store->ReadRetirement(f.world,f.a,1);
 Check(after.retired&&after.positions.empty()&&after.incarnation==1&&after.revision==player.revision+1,"old incarnation retained but fenced and empty");
 Check(market.available==70&&market.playerOwned==10&&market.outsideOwned==20&&market.revision==issuer.revision+1,"released shares return to available supply without changing others");
 Check(f.store->ReadPlayer(f.world,f.b)->positions[0].quantity==10,"other player's holdings unchanged");
 Check(f.store->ReadWorld()->revision==world.revision+1&&f.store->ReadWorld()->marketRevision==world.marketRevision,"retirement advances allocation frontier without inventing market tick");
 Check(retired&&retired->released.size()==1&&retired->released[0].quantity==40&&retired->released[0].issuer==f.issuer&&retired->playerRevision==after.revision&&retired->worldRevision==world.revision+1,"immutable retirement retains exact disposed position and revisions");
 Check(f.store->RegisterPlayer(f.world,f.a,1)==c::Code::Stale,"retired incarnation cannot reregister");
 const auto denied=f.Execute(pending);Check(denied.receipt&&denied.receipt->outcome==c::Outcome::RetiredIncarnation&&!denied.receipt->custodyCommitted,"previously published old quote cannot allocate after retirement");
 Check(f.store->RetirePlayer(f.world,f.a,1)==c::Code::Duplicate&&f.store->ReadWorld()->revision==world.revision+1,"retirement retry cannot release twice or advance frontier");
 Check(f.store->RegisterPlayer(f.world,f.a,3)==c::Code::Conflict,"replacement cannot skip incarnation");
 Check(f.store->RegisterPlayer(f.world,f.a,2)==c::Code::Committed,"exact next incarnation registers after retirement");
 Check(Accepted(f.Execute(f.Quote(f.a,c::Side::Buy,2))),"replacement can acquire fresh shared stock");const auto replaced=*f.store->ReadWorld();
 Check(f.store->RetirePlayer(f.world,f.a,1)==c::Code::Duplicate&&f.store->ReadPlayer(f.world,f.a)->positions[0].quantity==2&&f.store->ReadWorld()->revision==replaced.revision,"late old retirement retry cannot retire or clear replacement");
 Check(f.Execute(buy).code==c::Code::Duplicate,"old accepted trade still recovers immutable decision after retirement");
 f.store.reset();f.store=std::make_unique<c::Store>(f.file);Check(f.store->ReadRetirement(f.world,f.a,1)->released[0].quantity==40&&f.store->ReadPlayer(f.world,f.a)->incarnation==2,"retirement and replacement survive store reopen");
 {Sql sql(f.file);Check(!sql.Run("DELETE FROM retirements"),"retirement history cannot be deleted");Check(!sql.Run("UPDATE retired_positions SET quantity=1"),"retired position history cannot be rewritten");}
}
void RetirementRollback(){Fixture f;Check(Accepted(f.Execute(f.Quote(f.a,c::Side::Buy,20))),"retirement rollback starts with allocated shares");const auto world=*f.store->ReadWorld();const auto player=*f.store->ReadPlayer(f.world,f.a);const auto issuer=*f.store->ReadIssuer(f.world,f.issuer);
 for(const char* trigger:{"CREATE TRIGGER fixture_retire_failure BEFORE DELETE ON positions BEGIN SELECT RAISE(ABORT,'fixture'); END;","CREATE TRIGGER fixture_retire_failure BEFORE UPDATE OF retired ON players BEGIN SELECT RAISE(ABORT,'fixture'); END;"}){
  {Sql sql(f.file);Check(sql.Run(trigger),"inject retirement failure after audit or after release");}
  Check(f.store->RetirePlayer(f.world,f.a,1)==c::Code::StorageFailure,"partial retirement never reports success");
  const auto actual=*f.store->ReadPlayer(f.world,f.a);Check(!actual.retired&&actual.revision==player.revision&&actual.positions[0].quantity==20&&!f.store->ReadRetirement(f.world,f.a,1)&&f.store->ReadWorld()->revision==world.revision&&f.store->ReadIssuer(f.world,f.issuer)->revision==issuer.revision,"failed retirement rolls back fence, released shares, audit and every revision together");
  {Sql sql(f.file);Check(sql.Run("DROP TRIGGER fixture_retire_failure"),"remove failure injection");}
 }
 {Sql sql(f.file);Check(sql.Run("BEGIN IMMEDIATE"),"hold retirement competing writer");Check(f.store->RetirePlayer(f.world,f.a,1)==c::Code::Busy,"busy retirement never masquerades as committed");Check(sql.Run("ROLLBACK"),"release competing writer");}
 Check(f.store->RetirePlayer(f.world,f.a,1)==c::Code::Committed,"same retirement commits after failure without duplicate release");
}
void RetirementUnlisted(){Fixture f;Check(Accepted(f.Execute(f.Quote(f.a,c::Side::Buy,10))),"retirement history fixture allocated");Check(f.store->RetirePlayer(f.world,f.a,1)==c::Code::Committed,"retirement releases old generation before delisting");auto w=*f.store->ReadWorld();const c::Issuer outsideSold{f.issuer,1,100,0,true};Check(f.store->PublishMarket(f.world,w.revision,2,{&outsideSold,1})==c::Code::Committed,"native host has disposed outside old issuer holdings");w=*f.store->ReadWorld();const c::Issuer replacement{Id(222),1,100,0,true};Check(f.store->PublishMarket(f.world,w.revision,3,{&replacement,1})==c::Code::Committed,"historical retirement does not prevent unheld old issuer removal");Check(!f.store->ReadIssuer(f.world,f.issuer)&&f.store->ReadRetirement(f.world,f.a,1)->released[0].issuer==f.issuer,"immutable retired identity survives issuer leaving live registry");}
void RetirementMigration(){Fixture f;Check(Accepted(f.Execute(f.Quote(f.a,c::Side::Buy,10))),"migration preserves existing native-style custody");const auto world=*f.store->ReadWorld();f.store.reset();
 {Sql sql(f.file);Check(sql.Run("DROP TABLE property_allocations;DROP TABLE property_offers;DROP TABLE property_pools;DROP TABLE property_catalog;DROP TRIGGER company_closure_sources_no_update;DROP TRIGGER company_closure_sources_no_delete;DROP TABLE company_closure_sources;DROP TRIGGER company_closures_no_update;DROP TRIGGER company_closures_no_delete;DROP TABLE company_closures;DROP TRIGGER retirements_no_update;DROP TRIGGER retirements_no_delete;DROP TRIGGER retired_positions_no_update;DROP TRIGGER retired_positions_no_delete;DROP TABLE retired_positions;DROP TABLE retirements;ALTER TABLE players DROP COLUMN retired;PRAGMA user_version=1;"),"construct exact legacy schema1 without retirement columns");}
 f.store=std::make_unique<c::Store>(f.file);Check(!f.store->ReadPlayer(f.world,f.a)->retired&&f.store->ReadPlayer(f.world,f.a)->positions[0].quantity==10&&f.store->ReadWorld()->revision==world.revision,"legacy migration preserves holdings and all committed frontiers");
 Check(f.store->RetirePlayer(f.world,f.a,1)==c::Code::Committed,"migrated existing character can retire normally");
}


c::Closure ClosureFor(Fixture& f,unsigned event=700){const auto i=*f.store->ReadIssuer(f.world,f.issuer);c::Closure c;c.event=Id(event);c.issuer=f.issuer;c.generation=i.generation;c.issuerRevision=i.revision;const auto retained=f.store->RetainClosureSource(f.world,f.host,c.event,c.issuer,c.generation,"Synthetic host-source fixture; no native runtime");Check(retained.code==c::Code::Committed&&retained.source.has_value(),"closure fixture source retained before disposition");c.nativeFingerprint=retained.source->fingerprint;return c;}
void CompanyClosure(){Fixture f;const auto buy=f.Quote(f.a,c::Side::Buy,10);Check(Accepted(f.Execute(buy)),"closure first player owns shares");Check(Accepted(f.Execute(f.Quote(f.b,c::Side::Buy,20))),"closure second player owns shares");
 const auto pending=f.Quote(f.a,c::Side::Buy,1);const auto w=*f.store->ReadWorld();const auto a=*f.store->ReadPlayer(f.world,f.a),b=*f.store->ReadPlayer(f.world,f.b);const auto c=ClosureFor(f);
 const c::Issuer after{f.issuer,1,0,0,false};
 Check(f.store->PublishMarket(f.world,w.revision,2,{&after,1})==c::Code::Conflict,"ordinary zero price/supply cannot discard held stock");
 Check(f.store->PublishClosedMarket(f.world,Id(999),w.revision,2,{&after,1},{&c,1})==c::Code::WrongWorld,"closure requires configured host identity");
 auto bad=c;bad.nativeFingerprint={};Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,2,{&after,1},{&bad,1})==c::Code::InvalidInput,"closure cannot infer native fact from zero supply");
 bad=c;bad.generation++;Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,2,{&after,1},{&bad,1})==c::Code::InvalidInput,"closure resulting generation must match source");
 bad=c;bad.issuerRevision++;Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,2,{&after,1},{&bad,1})==c::Code::Conflict,"closure requires exact original issuer revision");
 bad=c;bad.event=Id(799);Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,2,{&after,1},{&bad,1})==c::Code::Missing,"closure cannot discard holdings without its original retained source");
 bad=c;bad.nativeFingerprint[0]^=1;Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,2,{&after,1},{&bad,1})==c::Code::Conflict,"disposition must bind the exact retained native source bytes");
 Check(!f.store->ReadClosure(f.world,c.event)&&f.store->ReadPlayer(f.world,f.a)->positions[0].quantity==10,"rejections preserve positions and produce no disposition");
 Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,2,{&after,1},{&c,1})==c::Code::Committed,"host closure and full resulting market commit atomically");
 const auto record=f.store->ReadClosure(f.world,c.event);Check(record&&record->source==c&&record->worldRevision==w.revision+1&&record->marketRevision==2&&record->positions.size()==2,"immutable source and result retained");
 Check(record->positions[0]==c::ClosedPosition{f.a,1,a.revision+1,10}&&record->positions[1]==c::ClosedPosition{f.b,1,b.revision+1,20},"exact per-player quantities and incarnations retained for original native liquidation");
 Check(f.store->ReadPlayer(f.world,f.a)->positions.empty()&&f.store->ReadPlayer(f.world,f.b)->positions.empty()&&!f.store->ReadPlayer(f.world,f.a)->retired,"closure removes allocations without retiring people");
 Check(f.store->ReadPlayer(f.world,f.a)->revision==a.revision+1&&f.store->ReadPlayer(f.world,f.b)->revision==b.revision+1,"every affected owner revision advances");
 const auto issuer=*f.store->ReadIssuer(f.world,f.issuer);Check(!issuer.active&&!issuer.issued&&!issuer.playerOwned&&!issuer.outsideOwned&&f.store->ReadWorld()->revision==w.revision+1,"closed supply and world frontier agree");
 const auto denied=f.Execute(pending);Check(denied.receipt&&!denied.receipt->custodyCommitted,"preclosure outstanding purchase cannot execute after disposal");Check(f.Execute(buy).receipt->custodyCommitted,"old purchase receipt remains recoverable, not reexecuted");
 const auto current=*f.store->ReadWorld();Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,2,{&after,1},{&c,1})==c::Code::Duplicate&&f.store->ReadWorld()->revision==current.revision,"exact retry cannot dispose twice");
 bad=c;bad.nativeFingerprint[1]=1;Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,2,{&after,1},{&bad,1})==c::Code::Conflict,"event ID cannot substitute another native outcome");
 Check(f.store->RetirePlayer(f.world,f.a,1)==c::Code::Committed&&f.store->RegisterPlayer(f.world,f.a,2)==c::Code::Committed,"replacement may follow closure");
 const c::Issuer next{Id(8),1,100,0,true};Check(f.store->PublishMarket(f.world,f.store->ReadWorld()->revision,3,{&next,1})==c::Code::Committed,"closed issuer may leave registry with immutable history preserved");
 Check(f.store->ReadClosure(f.world,c.event)==record,"removal and replacement do not rewrite closure record");
 const c::Issuer resurrected{f.issuer,1,100,0,true};Check(f.store->PublishMarket(f.world,f.store->ReadWorld()->revision,4,{&resurrected,1})==c::Code::Conflict,"same closed opaque issuer cannot regain supply after leaving registry");
 f.store.reset();f.store=std::make_unique<c::Store>(f.file);const auto reopened=*f.store->ReadWorld();Check(f.store->ReadClosure(f.world,c.event)==record,"reopen preserves exact disposition history");
 Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,2,{&after,1},{&c,1})==c::Code::Duplicate&&f.store->ReadWorld()->revision==reopened.revision&&f.store->ReadPlayer(f.world,f.a)->incarnation==2,"late retry cannot clear replacement or rewind market");
 {Sql sql(f.file);Check(!sql.Run("DELETE FROM company_closures"),"closure records cannot be deleted");Check(!sql.Run("UPDATE company_closures SET payload=x'00'"),"closure records cannot be rewritten");Check(sql.Run("DROP TRIGGER company_closures_no_update;UPDATE company_closures SET payload=x'00'"),"inject corrupt closure storage");}
 Check(!f.store->ReadClosure(f.world,c.event)&&f.store->PublishClosedMarket(f.world,f.host,w.revision,2,{&after,1},{&c,1})==c::Code::StorageFailure,"corrupt history never becomes duplicate success");
}
void CompanyClosureRollback(){Fixture f;Check(Accepted(f.Execute(f.Quote(f.a,c::Side::Buy,10))),"closure rollback starts with managed shares");const auto w=*f.store->ReadWorld();const auto p=*f.store->ReadPlayer(f.world,f.a);const auto c=ClosureFor(f);const c::Issuer after{f.issuer,1,0,0,false};
 for(const char* trigger:{"CREATE TRIGGER fixture_close_failure BEFORE INSERT ON company_closures BEGIN SELECT RAISE(ABORT,'fixture'); END;","CREATE TRIGGER fixture_close_failure BEFORE UPDATE OF revision ON players BEGIN SELECT RAISE(ABORT,'fixture'); END;","CREATE TRIGGER fixture_close_failure BEFORE DELETE ON positions BEGIN SELECT RAISE(ABORT,'fixture'); END;","CREATE TRIGGER fixture_close_failure BEFORE UPDATE OF frame ON world BEGIN SELECT RAISE(ABORT,'fixture'); END;"}){
  {Sql sql(f.file);Check(sql.Run(trigger),"inject closure transaction failure");}
  Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,2,{&after,1},{&c,1})==c::Code::StorageFailure,"partial closure cannot succeed");
  Check(!f.store->ReadClosure(f.world,c.event)&&f.store->ReadWorld()->revision==w.revision&&f.store->ReadPlayer(f.world,f.a)->revision==p.revision&&f.store->ReadPlayer(f.world,f.a)->positions[0].quantity==10&&f.store->ReadIssuer(f.world,f.issuer)->active,"failure rolls back market, history, owner and quantity together");
  {Sql sql(f.file);Check(sql.Run("DROP TRIGGER fixture_close_failure"),"remove closure failure injection");}}
 {Sql sql(f.file);Check(sql.Run("BEGIN IMMEDIATE"),"hold competing closure writer");Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,2,{&after,1},{&c,1})==c::Code::Busy,"busy closure retains original holdings");Check(sql.Run("ROLLBACK"),"release closure writer");}
 Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,2,{&after,1},{&c,1})==c::Code::Committed,"same closure commits after transient failures");c::Store other(f.file);Check(other.PublishClosedMarket(f.world,f.host,w.revision,2,{&after,1},{&c,1})==c::Code::Duplicate,"independent store observes immutable closure decision");
}
void CompanyClosureBatch(){Fixture f;const c::Issuer initial[]{ {f.issuer,1,100,20,true},{Id(7),1,50,0,true} };Check(f.store->PublishMarket(f.world,f.store->ReadWorld()->revision,2,initial)==c::Code::Committed,"two native issuer fixture");Check(Accepted(f.Execute(f.Quote(f.a,c::Side::Buy,10))),"batch first holding");const auto first=f.issuer;f.issuer=Id(7);Check(Accepted(f.Execute(f.Quote(f.a,c::Side::Buy,20))),"same player holds other closing issuer");const auto second=ClosureFor(f,702);f.issuer=first;const auto firstClose=ClosureFor(f,701);const auto w=*f.store->ReadWorld();const auto before=*f.store->ReadPlayer(f.world,f.a);const c::Issuer next{Id(8),1,100,0,true};
 Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,3,{&next,1},{&firstClose,1})==c::Code::Conflict,"uncovered held issuer still prevents publication");Check(!f.store->ReadClosure(f.world,firstClose.event)&&f.store->ReadPlayer(f.world,f.a)->positions.size()==2&&f.store->ReadPlayer(f.world,f.a)->revision==before.revision&&f.store->ReadWorld()->revision==w.revision,"uncovered issuer rolls back earlier disposal and owner revision");
 auto bad=second;bad.issuerRevision++;const c::Closure invalid[]{firstClose,bad};Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,3,{&next,1},invalid)==c::Code::Conflict&&!f.store->ReadClosure(f.world,firstClose.event),"invalid later closure rolls back entire batch");
 const c::Closure repeated[]{firstClose,firstClose};Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,3,{&next,1},repeated)==c::Code::InvalidInput,"duplicate event in batch rejected");bad=firstClose;bad.event=Id(703);const c::Closure repeatedIssuer[]{firstClose,bad};Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,3,{&next,1},repeatedIssuer)==c::Code::InvalidInput,"same issuer cannot dispose twice in batch");
 const c::Closure reversed[]{second,firstClose};Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,3,{&next,1},reversed)==c::Code::Committed,"two retained closures publish together");const auto a=f.store->ReadClosure(f.world,firstClose.event),b=f.store->ReadClosure(f.world,second.event);Check(a&&b&&a->worldRevision==w.revision+1&&b->worldRevision==w.revision+1&&a->positions[0].quantity==10&&b->positions[0].quantity==20&&f.store->ReadPlayer(f.world,f.a)->revision==before.revision+2,"same owner retains each disposition and both revisions in one world commit");
 const c::Closure forward[]{firstClose,second};Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,3,{&next,1},forward)==c::Code::Duplicate,"batch order does not change retry identity");Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,3,{&next,1},{&firstClose,1})==c::Code::Conflict,"partial retry cannot claim original whole batch");Check(!f.store->ReadClosure(Id(999),firstClose.event),"closure read cannot cross worlds");
}
void CompanyClosureMigration(){Fixture f;Check(Accepted(f.Execute(f.Quote(f.a,c::Side::Buy,10))),"schema2 upgrade retains allocated stock");const auto w=*f.store->ReadWorld();f.store.reset();{Sql sql(f.file);Check(sql.Run("DROP TABLE property_allocations;DROP TABLE property_offers;DROP TABLE property_pools;DROP TABLE property_catalog;DROP TRIGGER company_closure_sources_no_update;DROP TRIGGER company_closure_sources_no_delete;DROP TABLE company_closure_sources;DROP TRIGGER company_closures_no_update;DROP TRIGGER company_closures_no_delete;DROP TABLE company_closures;PRAGMA user_version=2;"),"construct exact legacy custody schema2");}
 f.store=std::make_unique<c::Store>(f.file);Check(f.store->ReadWorld()->revision==w.revision&&f.store->ReadPlayer(f.world,f.a)->positions[0].quantity==10,"schema2 upgrade preserves position and frontier");const auto c=ClosureFor(f);const c::Issuer after{f.issuer,1,0,0,false};Check(f.store->PublishClosedMarket(f.world,f.host,w.revision,2,{&after,1},{&c,1})==c::Code::Committed,"upgraded custody can retain a closure");}

void NativeClosureSource(){Fixture f;Check(Accepted(f.Execute(f.Quote(f.a,c::Side::Buy,10))),"source observation starts with genuine managed position fixture");const auto w=*f.store->ReadWorld();const auto player=*f.store->ReadPlayer(f.world,f.a);const auto event=Id(800);const std::string data="bounded native DATA fixture, not game execution";
 auto result=f.store->RetainClosureSource(f.world,f.host,event,f.issuer,1,data);Check(result.code==c::Code::Committed&&result.source&&result.source->observation==data,"native source retained with canonical fingerprint");const auto original=*result.source;
 const auto pending=f.store->PendingClosureSources(f.world);Check(pending&&pending->size()==1&&pending->front()==original,"pending native source is read with verified original identity");Check(!f.store->PendingClosureSources(Id(999)),"pending source lookup cannot cross worlds");Check(!f.store->ReadClosureForIssuer(f.world,f.issuer),"source alone cannot become an issuer disposition");
 Check(f.store->ReadWorld()->revision==w.revision&&f.store->ReadPlayer(f.world,f.a)->revision==player.revision&&f.store->ReadPlayer(f.world,f.a)->positions[0].quantity==10&&!f.store->ReadClosure(f.world,event),"source recording cannot liquidate holdings, alter market or grant a financial decision");
 Check(f.store->RetainClosureSource(f.world,f.host,event,f.issuer,1,data).source==result.source,"exact source retry immutable");Check(f.store->RetainClosureSource(f.world,f.host,event,f.issuer,1,data+"changed").code==c::Code::Conflict,"same event cannot rewrite native source");Check(f.store->RetainClosureSource(f.world,Id(999),event,f.issuer,1,data).code==c::Code::WrongWorld,"source authority mismatch rejected");Check(f.store->RetainClosureSource(f.world,f.host,Id(801),f.issuer,2,data).code==c::Code::Conflict,"source cannot invent another issuer generation");
 for(const auto& bad:{std::string(),std::string(4097,'x'),std::string("x\0x",3)})Check(f.store->RetainClosureSource(f.world,f.host,Id(801),f.issuer,1,bad).code==c::Code::InvalidInput,"empty oversized or embedded-zero source rejected");
 {Sql sql(f.file);Check(sql.Run("BEGIN IMMEDIATE"),"hold native source competing writer");Check(f.store->RetainClosureSource(f.world,f.host,Id(801),f.issuer,1,data).code==c::Code::Busy,"busy source remains caller owned");Check(sql.Run("ROLLBACK"),"release source writer");Check(sql.Run("CREATE TRIGGER fixture_source_failure BEFORE INSERT ON company_closure_sources BEGIN SELECT RAISE(ABORT,'fixture'); END;"),"inject native source disk transaction failure");}
 Check(f.store->RetainClosureSource(f.world,f.host,Id(801),f.issuer,1,data).code==c::Code::StorageFailure&&!f.store->ReadClosureSource(f.world,Id(801)),"failed source insert cannot acknowledge durability");{Sql sql(f.file);Check(sql.Run("DROP TRIGGER fixture_source_failure"),"remove source failure fixture");}
 f.store.reset();f.store=std::make_unique<c::Store>(f.file);Check(f.store->ReadClosureSource(f.world,event)==original&&f.store->RetainClosureSource(f.world,f.host,event,f.issuer,1,data).code==c::Code::Duplicate,"reopen preserves exact native source identity and fingerprint");Check(!f.store->ReadClosureSource(Id(999),event),"source read cannot cross worlds");
 {Sql sql(f.file);Check(!sql.Run("UPDATE company_closure_sources SET observation=x'00'"),"native source cannot be rewritten");Check(!sql.Run("DELETE FROM company_closure_sources"),"native source cannot be deleted");Check(sql.Run("DROP TRIGGER company_closure_sources_no_update;UPDATE company_closure_sources SET observation=x'01'"),"inject corrupt native source storage");}
 Check(!f.store->ReadClosureSource(f.world,event)&&f.store->RetainClosureSource(f.world,f.host,event,f.issuer,1,data).code==c::Code::StorageFailure,"corrupt source cannot be read or acknowledged as duplicate");Check(!f.store->PendingClosureSources(f.world),"corrupt pending source cannot be silently omitted");
}
void NativeClosureSourceMigration(){Fixture f;Check(Accepted(f.Execute(f.Quote(f.a,c::Side::Buy,10))),"schema3 source upgrade keeps actual allocation fixture");const auto w=*f.store->ReadWorld();f.store.reset();{Sql sql(f.file);Check(sql.Run("DROP TABLE property_allocations;DROP TABLE property_offers;DROP TABLE property_pools;DROP TABLE property_catalog;DROP TRIGGER company_closure_sources_no_update;DROP TRIGGER company_closure_sources_no_delete;DROP TABLE company_closure_sources;PRAGMA user_version=3;"),"construct schema3 predecessor");}f.store=std::make_unique<c::Store>(f.file);Check(f.store->ReadWorld()->revision==w.revision&&f.store->ReadPlayer(f.world,f.a)->positions[0].quantity==10,"source migration leaves allocations and revisions untouched");Check(f.store->RetainClosureSource(f.world,f.host,Id(800),f.issuer,1,"native source fixture").code==c::Code::Committed,"upgraded schema3 accepts source retention");}

c::PropertyMarket PropertyMarket(){
 c::PropertyMarket m;m.generation=1;m.fingerprint[0]=1;
 for(unsigned region=0;region<c::PropertyRegions;++region)for(unsigned kind=0;kind<2;++kind)m.pools.push_back({region,kind==1,region==0&&kind==0?1u:0u});
 m.offers={{Id(801),0,0,false,c::Digest{1}},{Id(802),1,0,false,c::Digest{2}}};return m;
}
void Properties(){
 Fixture f;const c::Context a{f.world,f.session,f.a},b{f.world,f.session,f.b};auto m=PropertyMarket();
 const auto catalogRevision=f.store->ReadWorld()->revision;
 Check(f.store->PublishPropertyMarket(f.world,f.host,m)==c::Code::Committed,"host publishes native capacity registry");
 Check(f.store->ReadWorld()->revision==catalogRevision+1,"catalog publication advances the checkpoint world frontier");
 Check(f.store->PublishPropertyMarket(f.world,f.host,m)==c::Code::Duplicate,"same property catalog is immutable retry");
 Check(f.store->ReadWorld()->revision==catalogRevision+1,"catalog retry preserves the checkpoint world frontier");
 const auto initialAvailability=f.store->ReadPropertyAvailability(f.world);
 Check(initialAvailability&&initialAvailability->generation==1&&initialAvailability->available.size()==10&&initialAvailability->available[0]==1&&initialAvailability->unavailableOffers.empty(),"public property availability starts with native regional capacity");
 Check(!f.store->ReadPropertyAvailability(Id(999)),"public property availability rejects another world");
 Check(f.store->PublishPropertyMarket(f.world,f.a,m)==c::Code::WrongWorld,"player cannot publish canonical property market");
 auto changed=m;changed.pools[0].capacity=2;Check(f.store->PublishPropertyMarket(f.world,f.host,changed)==c::Code::Conflict,"same generation cannot change capacity");
 const auto first=f.store->ReserveProperty(a,1,m.offers[0].id,Id(810));Check(first.code==c::Code::Committed&&first.allocation&&first.allocation->state==c::PropertyState::Reserved,"first actor reserves last district unit");
 const auto heldAvailability=f.store->ReadPropertyAvailability(f.world);
 Check(heldAvailability&&heldAvailability->available[0]==0&&heldAvailability->unavailableOffers==std::vector<c::Key>{m.offers[0].id},"pending native purchase removes its offer and regional capacity from public availability");
 Check(f.store->ReadPropertyAvailability(f.world,f.b)->otherPurchases.empty(),"pending reservation is not a sale");
 auto reconnect=a;reconnect.session=Id(99);const auto retry=f.store->ReserveProperty(reconnect,1,m.offers[0].id,Id(810));Check(retry.code==c::Code::Duplicate&&retry.allocation==first.allocation,"reservation survives authenticated reconnect without new unit");
 Check(f.store->ReserveProperty(b,1,m.offers[0].id,Id(811)).code==c::Code::Conflict,"second actor cannot reserve same offer");
 Check(f.store->ReserveProperty(b,1,m.offers[1].id,Id(812)).code==c::Code::Capacity,"different offer cannot exceed same district capacity");
 Check(f.store->ReserveProperty(b,1,m.offers[0].id,Id(810)).code==c::Code::Conflict,"another actor cannot replay request identity");
 Check(f.store->ConfirmProperty(b,1,first.allocation->id).code==c::Code::Conflict,"another actor cannot confirm reservation");
 Check(f.store->ConfirmProperty(a,1,first.allocation->id).code==c::Code::Committed,"owner reports actual native purchase");
 Check(f.store->ReadPropertyAvailability(f.world,f.a)->otherPurchases.empty(),"buyer gets no peer sale animation");
 Check(f.store->ReadPropertyAvailability(f.world,f.b)->otherPurchases==std::vector<c::Key>{m.offers[0].id},"only peer sees the sold listing");
 Check(f.store->ConfirmProperty(a,1,first.allocation->id).code==c::Code::Duplicate,"purchase confirmation retries do not allocate again");
 Check(f.store->ReleaseProperty(a,1,first.allocation->id,c::PropertyRelease::Cancelled).code==c::Code::Conflict,"cancellation cannot erase an owned house");
 Check(f.store->ReleaseProperty(a,1,Id(999),c::PropertyRelease::Sold).code==c::Code::Missing,"starter or gift house cannot return unallocated market supply");
 changed=m;changed.generation=2;changed.fingerprint[0]=2;changed.offers[0].id=Id(820);changed.offers[1].id=Id(821);changed.pools[0].capacity=0;
 Check(f.store->PublishPropertyMarket(f.world,f.host,changed)==c::Code::Capacity,"refresh cannot shrink below existing owned and reserved supply");
 Check(f.store->ReleaseProperty(a,1,first.allocation->id,c::PropertyRelease::Sold).code==c::Code::Committed,"sold market house returns district capacity");
 Check(f.store->ReleaseProperty(a,1,first.allocation->id,c::PropertyRelease::Sold).code==c::Code::Duplicate,"repeated sale cannot create another district unit");
 const auto soldAvailability=f.store->ReadPropertyAvailability(f.world);
 Check(soldAvailability&&soldAvailability->available[0]==1&&soldAvailability->unavailableOffers.empty(),"sale returns exactly one regional unit to public availability");
 const auto second=f.store->ReserveProperty(b,1,m.offers[1].id,Id(813));Check(second.code==c::Code::Committed&&second.allocation,"released unit is available to the other actor");
 Check(f.store->ConfirmProperty(b,1,second.allocation->id).code==c::Code::Committed,"second actor owns returned unit");
 Check(Accepted(f.Execute(f.Quote(f.b,c::Side::Buy,10))),"bankrupt estate fixture also has real managed stock allocation");
 const auto before=*f.store->ReadWorld();
 {Sql sql(f.file);Check(sql.Run("CREATE TRIGGER property_retire_fault BEFORE UPDATE ON property_allocations WHEN NEW.release=3 BEGIN SELECT RAISE(ABORT,'estate failure');END;"),"inject property release failure in retirement transaction");}
 Check(f.store->RetirePlayer(f.world,f.b,1)==c::Code::StorageFailure,"property release failure rejects complete retirement");
 Check(!f.store->ReadPlayer(f.world,f.b)->retired&&f.store->ReadPlayer(f.world,f.b)->positions[0].quantity==10&&f.store->ReadProperties(b,1)->size()==1&&f.store->ReadWorld()->revision==before.revision,"failed property retirement preserves character, shares, house and world revision together");
 {Sql sql(f.file);Check(sql.Run("DROP TRIGGER property_retire_fault"),"remove isolated fault");}
 Check(f.store->RetirePlayer(f.world,f.b,1)==c::Code::Committed,"retirement atomically returns market property and stocks");
 const auto retired=f.store->ReadRetirement(f.world,f.b,1);Check(retired&&retired->releasedProperties==std::vector<c::Key>{second.allocation->id}&&retired->released.size()==1&&f.store->ReadProperties(b,1)->empty(),"immutable retirement reports exact returned market asset");
 Check(f.store->RetirePlayer(f.world,f.b,1)==c::Code::Duplicate&&f.store->ReadWorld()->revision==before.revision+1,"repeated retirement never returns supply twice");
 Check(f.store->RegisterPlayer(f.world,f.b,2)==c::Code::Committed,"replacement retains account with new incarnation");
 Check(f.store->ReserveProperty(b,1,m.offers[0].id,Id(814)).code==c::Code::Stale,"retired incarnation cannot buy another house");
 const auto replacement=f.store->ReserveProperty(b,2,m.offers[0].id,Id(815));Check(replacement.code==c::Code::Committed&&replacement.allocation,"replacement can purchase returned supply");
 f.store.reset();f.store=std::make_unique<c::Store>(f.file);Check(f.store->ReadProperties(b,2)->at(0)==*replacement.allocation&&f.store->ReadPropertyMarket(f.world)==std::optional(m),"property reservation, provenance and catalog survive reopen");
 Check(f.store->ReleaseProperty(b,2,replacement.allocation->id,c::PropertyRelease::Cancelled).code==c::Code::Committed,"unapplied native purchase can cancel only its own reservation");
 changed=m;changed.generation=2;changed.fingerprint[0]=2;Check(f.store->PublishPropertyMarket(f.world,f.host,changed)==c::Code::Conflict,"expired offer identifiers cannot be recycled in another generation");
 changed.offers[0].id=Id(830);changed.offers[1].id=Id(831);Check(f.store->PublishPropertyMarket(f.world,f.host,changed)==c::Code::Committed,"new native offer generation keeps released history and finite capacity");
}
void PropertyMigration(){Fixture f;const auto before=*f.store->ReadWorld();f.store.reset();{Sql sql(f.file);Check(sql.Run("DROP TABLE property_allocations;DROP TABLE property_offers;DROP TABLE property_pools;DROP TABLE property_catalog;PRAGMA user_version=4;"),"construct exact schema4 before property custody");}f.store=std::make_unique<c::Store>(f.file);Check(f.store->ReadWorld()->revision==before.revision&&f.store->ReadPlayer(f.world,f.a)->incarnation==1,"property migration preserves existing world and player revisions");Check(f.store->PublishPropertyMarket(f.world,f.host,PropertyMarket())==c::Code::Committed,"schema4 world accepts canonical native property inventory after migration");}

struct MergerFixture:Fixture {
 c::Key acquirer=Id(7);c::Closure closure;c::World before;c::Player playerA,playerB;c::IssuerState originalSource,originalAcquirer;std::vector<c::Issuer> after;
 MergerFixture(bool fullyOwned=true){const c::Issuer initial[]{{issuer,1,100,20,true},{acquirer,1,50,0,true}};
  Check(store->PublishMarket(world,store->ReadWorld()->revision,2,initial)==c::Code::Committed,"merger two native issuer frame");
  Check(Accepted(Execute(Quote(a,c::Side::Buy,30))),"merger first target holding");Check(Accepted(Execute(Quote(b,c::Side::Buy,50))),"merger second target holding");
  const auto source=issuer;issuer=acquirer;Check(Accepted(Execute(Quote(a,c::Side::Buy,25))),"merger first existing acquirer holding");if(fullyOwned)Check(Accepted(Execute(Quote(b,c::Side::Buy,25))),"merger second existing acquirer holding");issuer=source;
  closure=ClosureFor(*this,900);const auto destination=*store->ReadIssuer(world,acquirer);
  closure.merger=c::Merger{acquirer,1,destination.revision,50,250,{{a,1,30,60},{b,1,50,100}}};
  before=*store->ReadWorld();playerA=*store->ReadPlayer(world,a);playerB=*store->ReadPlayer(world,b);
  originalSource=*store->ReadIssuer(world,issuer);originalAcquirer=*store->ReadIssuer(world,acquirer);
  after={{issuer,1,0,0,false},{acquirer,1,250,40,true}};
 }
 c::Code Commit(){return store->PublishClosedMarket(world,host,before.revision,3,after,{&closure,1});}
 void Unchanged(){const auto x=store->ReadPlayer(world,a),y=store->ReadPlayer(world,b);
  Check(store->ReadWorld()->revision==before.revision&&!store->ReadClosure(world,closure.event),"rejected merger retains world and no result");
  const auto same=[](const auto& a,const auto& b){if(a.positions.size()!=b.positions.size())return false;for(std::size_t i=0;i<a.positions.size();++i)if(a.positions[i].issuer!=b.positions[i].issuer||a.positions[i].generation!=b.positions[i].generation||a.positions[i].quantity!=b.positions[i].quantity)return false;return true;};
  Check(x&&y&&x->revision==playerA.revision&&y->revision==playerB.revision&&same(*x,playerA)&&same(*y,playerB),"rejected merger retains all original positions");
  const auto source=store->ReadIssuer(world,issuer),destination=store->ReadIssuer(world,acquirer);
  Check(source&&destination&&static_cast<const c::Issuer&>(*source)==static_cast<const c::Issuer&>(originalSource)&&source->revision==originalSource.revision
   &&static_cast<const c::Issuer&>(*destination)==static_cast<const c::Issuer&>(originalAcquirer)&&destination->revision==originalAcquirer.revision,"rejected merger retains both issuer registries and revisions");
 }
};
void CompanyMerger(){MergerFixture f;Check(f.Commit()==c::Code::Committed,"merger transfers both existing owners atomically");
 const auto a=*f.store->ReadPlayer(f.world,f.a),b=*f.store->ReadPlayer(f.world,f.b);const auto destination=*f.store->ReadIssuer(f.world,f.acquirer);
 Check(a.positions.size()==1&&a.positions[0].issuer==f.acquirer&&a.positions[0].quantity==85&&b.positions.size()==1&&b.positions[0].quantity==125,"existing acquiring positions receive exchange grants once");
 Check(a.revision==f.playerA.revision+1&&b.revision==f.playerB.revision+1&&destination.playerOwned==210&&destination.outsideOwned==40&&destination.available==0,"100 percent ownership preserved after new issuance");
 const auto record=f.store->ReadClosure(f.world,f.closure.event);Check(record&&record->source==f.closure&&record->positions.size()==2&&record->positions[0].acquirerBefore==25&&record->positions[0].acquirerAfter==85&&record->positions[1].acquirerAfter==125,"immutable merger retains exact source and acquiring before/after quantities");
 Check(f.Commit()==c::Code::Duplicate&&f.store->ReadPlayer(f.world,f.a)->positions[0].quantity==85,"exact merger retry cannot credit shares twice");
 const auto changed=f.closure;++f.closure.merger->grants[0].quantity;Check(f.Commit()==c::Code::Conflict,"changed retry grant rejected");f.closure=changed;
 f.store.reset();f.store=std::make_unique<c::Store>(f.file);Check(f.store->ReadClosure(f.world,f.closure.event)==record&&f.Commit()==c::Code::Duplicate,"merger record and retry survive process reopen");
 const c::Issuer resurrect[]{{f.issuer,1,100,0,true},{f.acquirer,1,250,40,true}};Check(f.store->PublishMarket(f.world,f.store->ReadWorld()->revision,4,resurrect)==c::Code::Conflict,"merged-away generation cannot resurrect");
 f.issuer=f.acquirer;Check(Accepted(f.Execute(f.Quote(f.a,c::Side::Sell,1))),"transferred shares participate in subsequent ordinary sales");
 Check(f.Commit()==c::Code::Duplicate&&f.store->ReadPlayer(f.world,f.a)->positions[0].quantity==84,"old merger retry after later sale does not restore sold shares");
}
void CompanyMergerRejections(){
 for(unsigned n=0;n<12;++n){MergerFixture f;switch(n){
  case 0:++f.closure.merger->grants[0].quantity;break;
  case 1:f.closure.merger->grants.pop_back();break;
  case 2:++f.closure.merger->grants[0].incarnation;break;
  case 3:++f.closure.merger->grants[0].sourceQuantity;break;
  case 4:++f.closure.merger->issuerRevision;break;
  case 5:++f.closure.merger->issuedBefore;break;
  case 6:++f.closure.merger->generation;break;
  case 7:f.closure.merger->acquirer=f.issuer;break;
  case 8:std::swap(f.closure.merger->grants[0],f.closure.merger->grants[1]);break;
  case 9:f.after[1].active=false;break;
  case 10:f.closure.merger->grants[0].player=Id(99);break;
  case 11:f.closure.merger->grants[0].quantity=c::Max;break;
 }
  const auto result=f.Commit();Check(result==c::Code::Conflict||result==c::Code::InvalidInput||result==c::Code::Capacity,"malformed stale or oversubscribed exchange rejected");f.Unchanged();
 }
 {MergerFixture f;f.closure.merger->grants[0].quantity=0;f.closure.merger->grants[1].quantity=0;Check(f.Commit()==c::Code::Committed,"zero-share rounded grants are valid dispositions");Check(f.store->ReadPlayer(f.world,f.a)->positions[0].quantity==25&&f.store->ReadPlayer(f.world,f.b)->positions[0].quantity==25,"zero grants preserve existing acquirer quantities");}
 {MergerFixture f(false);++f.closure.merger->grants[0].quantity;Check(f.Commit()==c::Code::Capacity,"merger cannot consume the acquirer's previously available shares beyond actual new issuance");f.Unchanged();}
 {MergerFixture f(false);Check(f.Commit()==c::Code::Committed,"merger creates a new acquiring position for a target-only owner");const auto b=*f.store->ReadPlayer(f.world,f.b);Check(b.positions.size()==1&&b.positions[0].issuer==f.acquirer&&b.positions[0].quantity==100,"new acquiring position has the exact grant");}
}
void CompanyMergerRollback(){
 for(const auto* trigger:{
  "CREATE TRIGGER merger_fail BEFORE INSERT ON company_closures BEGIN SELECT RAISE(ABORT,'fixture'); END;",
  "CREATE TRIGGER merger_fail BEFORE UPDATE ON issuers BEGIN SELECT RAISE(ABORT,'fixture'); END;",
  "CREATE TRIGGER merger_fail BEFORE UPDATE ON positions BEGIN SELECT RAISE(ABORT,'fixture'); END;",
  "CREATE TRIGGER merger_fail BEFORE INSERT ON positions BEGIN SELECT RAISE(ABORT,'fixture'); END;",
  "CREATE TRIGGER merger_fail BEFORE UPDATE ON players BEGIN SELECT RAISE(ABORT,'fixture'); END;",
  "CREATE TRIGGER merger_fail BEFORE DELETE ON positions BEGIN SELECT RAISE(ABORT,'fixture'); END;",
  "CREATE TRIGGER merger_fail BEFORE UPDATE ON world BEGIN SELECT RAISE(ABORT,'fixture'); END;"}){
  MergerFixture f;{Sql sql(f.file);Check(sql.Run(trigger),"inject merger storage boundary failure");}
  Check(f.Commit()==c::Code::StorageFailure,"merger transaction failure is not acknowledged");f.Unchanged();Check(f.store->ReadIssuer(f.world,f.acquirer)->issued==50,"supply growth rolls back with position transfer");
 }
 MergerFixture f;{Sql sql(f.file);Check(sql.Run("BEGIN IMMEDIATE"),"hold competing merger writer");Check(f.Commit()==c::Code::Busy,"competing writer produces bounded busy result");Check(sql.Run("ROLLBACK"),"release merger writer");}f.Unchanged();Check(f.Commit()==c::Code::Committed,"same merger succeeds after competing writer leaves");
}
void CompanyMergerMaxOwners(){Fixture f;const auto destination=Id(7);const c::Issuer initial[]{{f.issuer,1,100,20,true},{destination,1,1,0,true}};
 Check(f.store->PublishMarket(f.world,f.store->ReadWorld()->revision,2,initial)==c::Code::Committed,"maximum-owner merger registry");
 std::vector<c::Key> owners{f.a,f.b};for(unsigned n=8;n<14;++n){const auto owner=Id(n);Check(f.store->RegisterPlayer(f.world,owner,1)==c::Code::Committed,"register additional merger holder");owners.push_back(owner);}
 Check(f.store->RegisterPlayer(f.world,Id(14),1)==c::Code::Capacity,"reject ninth player");
 for(const auto& owner:owners)Check(Accepted(f.Execute(f.Quote(owner,c::Side::Buy,10))),"maximum-owner actual custody allocation fixture");
 auto closure=ClosureFor(f,901);closure.merger=c::Merger{destination,1,f.store->ReadIssuer(f.world,destination)->revision,1,101,{}};
 for(const auto& owner:owners)closure.merger->grants.push_back({owner,1,10,10});
 const auto before=*f.store->ReadWorld();const c::Issuer after[]{{f.issuer,1,0,0,false},{destination,1,101,20,true}};
 Check(f.store->PublishClosedMarket(f.world,f.host,before.revision,3,after,{&closure,1})==c::Code::Committed,"all supported owners transfer within bounded immutable record");
 const auto record=f.store->ReadClosure(f.world,closure.event);Check(record&&record->positions.size()==c::MaxPlayers,"maximum-owner merger record can be decoded");
 f.store.reset();f.store=std::make_unique<c::Store>(f.file);Check(f.store->ReadClosure(f.world,closure.event)==record,"maximum-owner merger survives reopen");
 for(const auto& owner:owners){const auto player=f.store->ReadPlayer(f.world,owner);Check(player&&player->positions.size()==1&&player->positions[0].issuer==destination&&player->positions[0].quantity==10,"each maximum-owner transfer retained once");}
}
void ShopRecovery(){
 Fixture f;const auto revision=f.store->ReadWorld()->revision;
 f.store.reset();
 {Sql sql(f.file);Check(sql.Run("DROP TABLE shop_claims;PRAGMA user_version=5;"),"construct prior shopless v5");}
 f.store=std::make_unique<c::Store>(f.file);
 const c::ShopBook empty{};auto held=empty;
 held[0]={{f.world,f.session,f.a},1,Id(91),Id(92),false};
 held[43]={{f.world,f.session,f.b},1,Id(93),Id(94),false};
 Check(f.store->ReadShop(f.world)==empty,"v5 upgrade starts empty");
 Check(f.store->SaveShop(f.world,empty,held),"reserve both ends");
 f.store.reset();f.store=std::make_unique<c::Store>(f.file);
 Check(f.store->ReadShop(f.world)==held,"reopen pending claims");
 auto sold=held;sold[0].sold=true;sold[43]={};
 Check(!f.store->SaveShop(f.world,empty,sold),"reject stale competing writer");
 auto invalid=sold;invalid[43]=held[43];invalid[43].owner.player=Id(999);
 Check(!f.store->SaveShop(f.world,held,invalid)&&f.store->ReadShop(f.world)==held,"failed basket rolls back");
 Check(f.store->SaveShop(f.world,held,sold),"settle and release atomically");
 f.store.reset();f.store=std::make_unique<c::Store>(f.file);
 Check(f.store->ReadShop(f.world)==sold&&!f.store->ReadShop(Id(999)),"reopen exact world only");
 Check(f.store->ReadWorld()->revision==revision,"shop does not invalidate host checkpoint");
}
int main(int argc,char** argv){try{if(argc!=2)throw std::runtime_error("fixture directory required");root=std::filesystem::absolute(argv[1]);std::filesystem::create_directories(root);ShopRecovery();SharedListing();DirectSales();UnconfirmedStock();OpeningShares();Cancellation();CancellationRace();Basic();ReverseSplitCapacity();StockSplits();Market();Quotes();Rollback();ExactBounds();Recovery();Checkpoint();Retirement();RetirementRollback();RetirementUnlisted();RetirementMigration();CompanyClosure();CompanyClosureRollback();CompanyClosureBatch();CompanyClosureMigration();NativeClosureSource();NativeClosureSourceMigration();Properties();PropertyMigration();CompanyMerger();CompanyMergerRejections();CompanyMergerRollback();CompanyMergerMaxOwners();std::cout<<"shared stock custody checks PASS "<<checks<<" (synthetic private DBs; no wallet/native authority)\n";return 0;}catch(const std::exception& e){std::cerr<<"custody check failed: "<<e.what()<<'\n';return 1;}catch(...){std::cerr<<"custody check failed\n";return 1;}}
