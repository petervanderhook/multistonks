// Included inside stonks::custody with the store's transaction helpers.
Code Store::PublishSale(const Quote& seller,const Quote& buyer,std::uint64_t now){
 try{
  const Sale sale{seller,buyer};
  if(!sale.Valid()||now<seller.issuedAtMs||now>=seller.expiresAtMs)return Code::InvalidInput;
  auto& d=*impl_;Transaction transaction(d.api,d.db);
  const auto world=d.WorldRow();
  if(!world||world->world!=seller.context.world)return Code::WrongWorld;
  const auto bytes=sale.Bytes();
  unsigned existing=0;
  for(auto id:{seller.id,buyer.id}){
   Statement prior(d.api,d.db,"SELECT payload FROM quotes WHERE id=?1");prior.K(1,id);
   if(prior.Next()){if(prior.B(0,1024)!=bytes)return Code::Conflict;++existing;}
  }
  if(existing)return existing==2?Code::Duplicate:Code::Conflict;
  const auto issuer=d.IssuerRow(seller.issuer);
  if(!issuer||!issuer->active||issuer->generation!=seller.generation||issuer->revision!=seller.issuerRevision
     ||world->revision!=seller.worldRevision||world->marketRevision!=seller.marketRevision)return Code::Stale;
  for(const auto* q:{&seller,&buyer}){
   const auto owner=d.PlayerRow(q->context.player);
   if(!owner)return Code::UnknownPlayer;
   if(owner->retired||owner->incarnation!=q->incarnation||owner->revision!=q->playerRevision)return Code::Stale;
   if(q->side==Side::Sell&&Owned(*owner,*q)<q->quantity)return Code::Capacity;
   Statement put(d.api,d.db,"INSERT INTO quotes VALUES(?1,?2)");
   put.K(1,q->id);put.B(2,bytes);put.Run();
  }
  transaction.Commit();return Code::Committed;
 }catch(const DbError& error){return Error(error.code);}catch(...){return Code::StorageFailure;}
}

// Called under the same BEGIN IMMEDIATE as the authenticated caller's
// exact-intent check. Replays take the existing single-owner receipt path.
Result Store::Impl::SettleSale(const Sale& sale,const Intent& intent,const World& world,
                              std::uint64_t now,bool cancel,bool awaitSave){
 const auto& sell=sale.sell;
 const auto& buy=sale.buy;
 const auto& self=intent.quote==sell.id?sell:buy;
 const auto& peer=intent.quote==sell.id?buy:sell;
 Statement other(api,db,"SELECT payload FROM quotes WHERE id=?1");other.K(1,peer.id);
 Need(other.Next()&&other.B(0,1024)==sale.Bytes()&&Executed(peer.context,ExactIntent(peer)).code==Code::Missing);
 const auto issuer=IssuerRow(sell.issuer);
 const auto seller=PlayerRow(sell.context.player),buyer=PlayerRow(buy.context.player);
 auto outcome=Outcome::Accepted;
 if(cancel)outcome=Outcome::Cancelled;
 else if(now<sell.issuedAtMs||now>=sell.expiresAtMs)outcome=Outcome::QuoteExpired;
 else if(!seller||!buyer)outcome=Outcome::UnknownPlayer;
 else if(seller->retired||buyer->retired||seller->incarnation!=sell.incarnation||buyer->incarnation!=buy.incarnation)
  outcome=Outcome::RetiredIncarnation;
 else if(seller->revision!=sell.playerRevision||buyer->revision!=buy.playerRevision)outcome=Outcome::StalePlayer;
 else if(!issuer||!issuer->active||issuer->generation!=sell.generation||issuer->revision!=sell.issuerRevision)
  outcome=Outcome::StaleIssuer;
 else if(world.marketRevision!=sell.marketRevision)outcome=Outcome::StaleMarket;
 else if(world.revision!=sell.worldRevision)outcome=Outcome::StaleWorld;
 else if(Owned(*seller,sell)<sell.quantity)outcome=Outcome::InsufficientShares;
 else if(Owned(*buyer,buy)>Max-buy.quantity)outcome=Outcome::Overflow;

 const bool transfer=outcome==Outcome::Accepted;
 if(transfer){
  const auto vote=saleReady.find(peer.context.player);
  if(vote==saleReady.end()||vote->second!=peer.id){
   saleReady[self.context.player]=self.id;
   return {Code::Busy,{}};
  }
 }
 Receipt answer;
 for(const auto* q:{&sell,&buy}){
  const auto& owner=q==&sell?seller:buyer;
  const auto& player=q->context.player;
  Receipt r;
  r.id=Random();r.world=world.world;r.player=player;r.quote=q->id;r.issuer=q->issuer;
  r.incarnation=q->incarnation;r.generation=q->generation;r.quantity=q->quantity;
  r.gross=q->gross;r.side=q->side;r.outcome=outcome;r.custodyCommitted=transfer;
  r.playerQuantity=owner?Owned(*owner,*q):0;
  r.playerRevision=owner?owner->revision:0;r.worldRevision=world.revision;
  r.marketRevision=world.marketRevision;r.issuerRevision=issuer?issuer->revision:0;
  if(transfer){
   ++r.playerRevision;++r.worldRevision;++r.issuerRevision;
   if(q==&sell)r.playerQuantity-=q->quantity;else r.playerQuantity+=q->quantity;
   if(r.playerQuantity){
    Statement set(api,db,"INSERT INTO positions VALUES(?1,?2,?3,?4) ON CONFLICT(player,issuer) DO UPDATE SET quantity=excluded.quantity");
    set.K(1,player);set.K(2,r.issuer);set.N(3,r.generation);set.N(4,r.playerQuantity);set.Run();
   }else{
    Statement remove(api,db,"DELETE FROM positions WHERE player=?1 AND issuer=?2");
    remove.K(1,player);remove.K(2,r.issuer);remove.Run();
   }
   Statement advance(api,db,"UPDATE players SET revision=?2 WHERE id=?1");
   advance.K(1,player);advance.N(2,r.playerRevision);advance.Run();
  }
  Statement save(api,db,"INSERT INTO receipts VALUES(?1,?2,?3)");
  save.K(1,q->id);save.K(2,Hash(IntentBytes(q->context,ExactIntent(*q))));save.B(3,ReceiptBytes(r));save.Run();
  if(q==&self)answer=r;
 }
 if(transfer){
  Statement advance(api,db,"UPDATE issuers SET revision=?2 WHERE id=?1");
  advance.K(1,sell.issuer);advance.N(2,answer.issuerRevision);advance.Run();
  WorldRevision(answer.worldRevision);
  const auto after=IssuerRow(sell.issuer);
  Need(after&&after->playerOwned==issuer->playerOwned&&after->available==issuer->available);
  if(awaitSave){
   // One world revision, one checkpoint marker, two owner receipts.
   Exec(api,db,"CREATE TABLE IF NOT EXISTS pending_stock_save(revision INTEGER PRIMARY KEY,quote BLOB UNIQUE NOT NULL REFERENCES receipts(quote));");
   Statement mark(api,db,"INSERT INTO pending_stock_save VALUES(?1,?2)");
   mark.N(1,answer.worldRevision);mark.K(2,sell.id);mark.Run();
  }
 }
 for(const auto* q:{&sell,&buy}){
  const auto entry=saleReady.find(q->context.player);
  if(entry!=saleReady.end()&&entry->second==q->id)saleReady.erase(entry);
 }
 return {Code::Committed,answer};
}
