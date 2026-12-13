// Included inside custody after Store::Impl. Property and stock retirement
// share one SQLite transaction and one world revision, including crash cuts.
namespace {
constexpr std::size_t MaxPropertyRecords=1000000;
constexpr const char* PropertyColumns="SELECT id,request,offer,player,incarnation,generation,slot,region,commercial,fingerprint,state,release FROM property_allocations ";
PropertyAllocation PropertyRow(Statement& q){
 PropertyAllocation a;a.id=q.K<16>(0);a.request=q.K<16>(1);a.offer=q.K<16>(2);a.player=q.K<16>(3);
 a.incarnation=q.N(4);a.generation=q.N(5);const auto slot=q.N(6),region=q.N(7),commercial=q.N(8),state=q.N(10),release=q.N(11);
 Need(Nonzero(a.id)&&Nonzero(a.request)&&Nonzero(a.offer)&&Nonzero(a.player)&&a.incarnation&&a.generation&&slot<MaxPropertyOffers&&region<PropertyRegions&&commercial<=1&&state<=2&&release<=3);
 a.slot=static_cast<unsigned>(slot);a.region=static_cast<unsigned>(region);a.commercial=commercial==1;a.fingerprint=q.K<32>(9);Need(Nonzero(a.fingerprint));
 a.state=static_cast<PropertyState>(state);a.release=static_cast<PropertyRelease>(release);Need((state==2)==(release!=0));return a;
}
std::optional<PropertyAllocation> PropertyBy(auto& d,bool byRequest,const Key& key){
 const auto sql=std::string(PropertyColumns)+(byRequest?"WHERE request=?1":"WHERE id=?1");Statement q(d.api,d.db,sql.c_str());q.K(1,key);if(!q.Next())return {};auto row=PropertyRow(q);Need(!q.Next());return row;
}
std::uint64_t PropertyUsage(auto& d,unsigned region,bool commercial){
 Statement q(d.api,d.db,"SELECT count(*) FROM property_allocations WHERE region=?1 AND commercial=?2 AND state<2");q.N(1,region);q.N(2,commercial?1:0);Need(q.Next());return q.N(0);
}
bool PropertyInput(const Context& c,std::uint64_t incarnation,const Key& key){return Nonzero(c.world)&&Nonzero(c.session)&&Nonzero(c.player)&&incarnation&&incarnation<=Max&&Nonzero(key);}
bool PropertyOwnedBy(const PropertyAllocation& a,const Context& c,std::uint64_t incarnation){return a.player==c.player&&a.incarnation==incarnation;}
std::optional<PropertyMarket> PropertyMarketRow(auto& d){
 Statement meta(d.api,d.db,"SELECT generation,fingerprint FROM property_catalog WHERE singleton=1");if(!meta.Next())return {};
 PropertyMarket m;m.generation=meta.N(0);m.fingerprint=meta.K<32>(1);Need(m.generation&&Nonzero(m.fingerprint)&&!meta.Next());
 Statement pools(d.api,d.db,"SELECT region,commercial,capacity FROM property_pools ORDER BY region,commercial");
 while(pools.Next()){const auto region=pools.N(0),commercial=pools.N(1);Need(region<PropertyRegions&&commercial<=1&&m.pools.size()<PropertyRegions*2);m.pools.push_back({static_cast<unsigned>(region),commercial==1,pools.N(2)});}
 Need(m.pools.size()==PropertyRegions*2);
 Statement offers(d.api,d.db,"SELECT id,slot,region,commercial,fingerprint FROM property_offers ORDER BY slot");
 while(offers.Next()){const auto slot=offers.N(1),region=offers.N(2),commercial=offers.N(3);Need(slot<MaxPropertyOffers&&region<PropertyRegions&&commercial<=1&&m.offers.size()<MaxPropertyOffers);m.offers.push_back({offers.K<16>(0),static_cast<unsigned>(slot),static_cast<unsigned>(region),commercial==1,offers.K<32>(4)});}
 return m;
}
}
Code Store::PublishPropertyMarket(const Key& world,const Key& host,const PropertyMarket& market){try{
 if(!Nonzero(world)||!Nonzero(host)||!market.generation||market.generation>Max||!Nonzero(market.fingerprint)||market.pools.size()!=PropertyRegions*2||market.offers.size()>MaxPropertyOffers)return Code::InvalidInput;
 for(std::size_t i=0;i<market.pools.size();++i){const auto& p=market.pools[i];if(p.region!=i/2||p.commercial!=(i%2==1)||p.capacity>Max)return Code::InvalidInput;}
 std::vector<Key> ids;unsigned previous=0;for(std::size_t i=0;i<market.offers.size();++i){const auto& o=market.offers[i];if(!Nonzero(o.id)||!Nonzero(o.fingerprint)||o.region>=PropertyRegions||o.slot>=MaxPropertyOffers||(i&&o.slot<=previous)||std::find(ids.begin(),ids.end(),o.id)!=ids.end())return Code::InvalidInput;previous=o.slot;ids.push_back(o.id);}
 auto& d=*impl_;Transaction tx(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world||w->host!=host)return Code::WrongWorld;
 const auto old=PropertyMarketRow(d);if(old){if(market.generation<old->generation)return Code::Stale;if(market.generation==old->generation)return *old==market?Code::Duplicate:Code::Conflict;}
 for(const auto& p:market.pools)if(PropertyUsage(d,p.region,p.commercial)>p.capacity)return Code::Capacity;
 for(const auto& offer:market.offers){Statement reused(d.api,d.db,"SELECT count(*) FROM property_allocations WHERE offer=?1 AND generation<>?2");reused.K(1,offer.id);reused.N(2,market.generation);Need(reused.Next());if(reused.N(0))return Code::Conflict;}
 if(w->revision>=Max)return Code::Capacity;
 Exec(d.api,d.db,"DELETE FROM property_offers;DELETE FROM property_pools;DELETE FROM property_catalog;");
 Statement meta(d.api,d.db,"INSERT INTO property_catalog VALUES(1,?1,?2)");meta.N(1,market.generation);meta.K(2,market.fingerprint);meta.Run();
 for(const auto& p:market.pools){Statement q(d.api,d.db,"INSERT INTO property_pools VALUES(?1,?2,?3)");q.N(1,p.region);q.N(2,p.commercial?1:0);q.N(3,p.capacity);q.Run();}
 for(const auto& o:market.offers){Statement q(d.api,d.db,"INSERT INTO property_offers VALUES(?1,?2,?3,?4,?5)");q.K(1,o.id);q.N(2,o.slot);q.N(3,o.region);q.N(4,o.commercial?1:0);q.K(5,o.fingerprint);q.Run();}
 Need(PropertyMarketRow(d)==std::optional(market));d.WorldRevision(w->revision+1);tx.Commit();return Code::Committed;
 }catch(const DbError& e){return Error(e.code);}catch(...){return Code::StorageFailure;}}
std::optional<PropertyMarket> Store::ReadPropertyMarket(const Key& world){try{
 auto& d=*impl_;ReadTransaction tx(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world)return {};auto result=PropertyMarketRow(d);tx.Commit();return result;
 }catch(...){return {};}}
PropertyResult Store::ReserveProperty(const Context& context,std::uint64_t incarnation,const Key& offer,const Key& request){try{
 if(!PropertyInput(context,incarnation,offer)||!Nonzero(request))return {Code::InvalidInput,{}};
 auto& d=*impl_;Transaction tx(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=context.world)return {Code::WrongWorld,{}};
 if(const auto prior=PropertyBy(d,true,request)){if(!PropertyOwnedBy(*prior,context,incarnation)||prior->offer!=offer)return {Code::Conflict,{}};return {Code::Duplicate,*prior};}
 const auto player=d.PlayerRow(context.player);if(!player)return {Code::UnknownPlayer,{}};if(player->retired||player->incarnation!=incarnation)return {Code::Stale,{}};
 const auto market=PropertyMarketRow(d);if(!market)return {Code::Missing,{}};const auto found=std::find_if(market->offers.begin(),market->offers.end(),[&](const auto& o){return o.id==offer;});if(found==market->offers.end())return {Code::Missing,{}};
 Statement used(d.api,d.db,"SELECT count(*) FROM property_allocations WHERE offer=?1 AND state<2");used.K(1,offer);Need(used.Next());if(used.N(0))return {Code::Conflict,{}};
 const auto& pool=market->pools[found->region*2+(found->commercial?1:0)];if(PropertyUsage(d,pool.region,pool.commercial)>=pool.capacity)return {Code::Capacity,{}};
 if(w->revision>=Max||Scalar(d.api,d.db,"SELECT count(*) FROM property_allocations")>=MaxPropertyRecords)return {Code::Capacity,{}};
 const auto id=Random();Statement insert(d.api,d.db,"INSERT INTO property_allocations VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,0,0)");
 insert.K(1,id);insert.K(2,request);insert.K(3,offer);insert.K(4,context.player);insert.N(5,incarnation);insert.N(6,market->generation);insert.N(7,found->slot);insert.N(8,found->region);insert.N(9,found->commercial?1:0);insert.K(10,found->fingerprint);insert.Run();d.WorldRevision(w->revision+1);
 auto allocation=PropertyBy(d,false,id);Need(allocation&&PropertyOwnedBy(*allocation,context,incarnation)&&allocation->state==PropertyState::Reserved);tx.Commit();return {Code::Committed,std::move(allocation)};
 }catch(const DbError& e){return {Error(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}}
std::optional<PropertyAvailability> Store::ReadPropertyAvailability(const Key& world,const Key& viewer){try{
 auto& d=*impl_;ReadTransaction tx(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=world)return {};const auto market=PropertyMarketRow(d);if(!market)return {};PropertyAvailability out;out.generation=market->generation;
 for(const auto& pool:market->pools){const auto used=PropertyUsage(d,pool.region,pool.commercial);Need(used<=pool.capacity);out.available.push_back(pool.capacity-used);}
 Statement held(d.api,d.db,"SELECT a.offer,a.player,a.state FROM property_allocations a JOIN property_offers o ON o.id=a.offer WHERE a.state<2 ORDER BY o.slot");while(held.Next()){Need(out.unavailableOffers.size()<MaxPropertyOffers);const auto id=held.K<16>(0);out.unavailableOffers.push_back(id);
  if(Nonzero(viewer)&&held.N(2)==1&&held.K<16>(1)!=viewer)out.otherPurchases.push_back(id);
 }tx.Commit();return out;
 }catch(...){return {};}}
PropertyResult Store::ConfirmProperty(const Context& context,std::uint64_t incarnation,const Key& allocation){try{
 if(!PropertyInput(context,incarnation,allocation))return {Code::InvalidInput,{}};auto& d=*impl_;Transaction tx(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=context.world)return {Code::WrongWorld,{}};
 const auto prior=PropertyBy(d,false,allocation);if(!prior)return {Code::Missing,{}};if(!PropertyOwnedBy(*prior,context,incarnation))return {Code::Conflict,{}};if(prior->state==PropertyState::Owned)return {Code::Duplicate,*prior};if(prior->state!=PropertyState::Reserved)return {Code::Conflict,{}};
 const auto p=d.PlayerRow(context.player);if(!p||p->retired||p->incarnation!=incarnation)return {Code::Stale,{}};if(w->revision>=Max)return {Code::Capacity,{}};
 Statement q(d.api,d.db,"UPDATE property_allocations SET state=1 WHERE id=?1 AND state=0");q.K(1,allocation);q.Run();d.WorldRevision(w->revision+1);auto result=PropertyBy(d,false,allocation);Need(result&&result->state==PropertyState::Owned);tx.Commit();return {Code::Committed,std::move(result)};
 }catch(const DbError& e){return {Error(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}}
PropertyResult Store::ReleaseProperty(const Context& context,std::uint64_t incarnation,const Key& allocation,PropertyRelease reason){try{
 if(!PropertyInput(context,incarnation,allocation)||(reason!=PropertyRelease::Cancelled&&reason!=PropertyRelease::Sold))return {Code::InvalidInput,{}};
 auto& d=*impl_;Transaction tx(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=context.world)return {Code::WrongWorld,{}};
 const auto prior=PropertyBy(d,false,allocation);if(!prior)return {Code::Missing,{}};if(!PropertyOwnedBy(*prior,context,incarnation))return {Code::Conflict,{}};if(prior->state==PropertyState::Released)return {Code::Duplicate,*prior};if(reason==PropertyRelease::Cancelled&&prior->state!=PropertyState::Reserved)return {Code::Conflict,{}};
 const auto p=d.PlayerRow(context.player);if(!p||p->retired||p->incarnation!=incarnation)return {Code::Stale,{}};if(w->revision>=Max)return {Code::Capacity,{}};
 Statement q(d.api,d.db,"UPDATE property_allocations SET state=2,release=?2 WHERE id=?1 AND state<2");q.K(1,allocation);q.N(2,static_cast<unsigned>(reason));q.Run();d.WorldRevision(w->revision+1);auto result=PropertyBy(d,false,allocation);Need(result&&result->state==PropertyState::Released);tx.Commit();return {Code::Committed,std::move(result)};
 }catch(const DbError& e){return {Error(e.code),{}};}catch(...){return {Code::StorageFailure,{}};}}
std::optional<std::vector<PropertyAllocation>> Store::ReadProperties(const Context& context,std::uint64_t incarnation){try{
 if(!PropertyInput(context,incarnation,context.player))return {};auto& d=*impl_;ReadTransaction tx(d.api,d.db);const auto w=d.WorldRow();if(!w||w->world!=context.world)return {};
 const auto sql=std::string(PropertyColumns)+"WHERE player=?1 AND incarnation=?2 AND state<2 ORDER BY id";Statement q(d.api,d.db,sql.c_str());q.K(1,context.player);q.N(2,incarnation);std::vector<PropertyAllocation> out;while(q.Next()){Need(out.size()<MaxPropertyRecords);out.push_back(PropertyRow(q));}tx.Commit();return out;
 }catch(...){return {};}}
