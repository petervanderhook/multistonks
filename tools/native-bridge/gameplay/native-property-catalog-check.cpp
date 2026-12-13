#include "native-property-catalog.hpp"
#include "action-json.hpp"
#include <iostream>
#include <stdexcept>
#include <limits>
namespace pc=stonks::propertycatalog;namespace c=stonks::custody;
unsigned checks=0;void Check(bool b,const char* why){if(!b)throw std::runtime_error(why);++checks;}
int main(){try{
 c::Key world{},other{};world[0]=1;other[0]=2;pc::Catalog catalog;catalog.nativeDate=29222;catalog.priceBuilding=591860;
 pc::Facilities shops;shops.day=29222;shops.carPrice=2864126;shops.artPrice=1000000;
 for(auto& v:shops.cars)v={1.0123456789,.75,193.1,100,9,7,5,0,std::string(24,'x')};
 for(auto& v:shops.art)v={1068007000,1047000000,3,88,1,0};
 shops.cars.back().sold=1;shops.art.back().available=0;shops.art.back().special=1;
 const auto pageBytes=pc::FacilitiesPage(world,shops);
 Check(pageBytes&&pageBytes->size()<=4096,"maximum Facilities terms fit one bounded action");
 Check(pc::ReadFacilities(*pageBytes,world,shops.day)==shops,"all vehicle and art terms survive transfer");
 Check(!pc::ReadFacilities(*pageBytes,other,shops.day),"reject wrong-world listings");
 Check(!pc::ReadFacilities(*pageBytes,world,shops.day+1),"reject prior day listings");
 auto broken=*pageBytes;broken.erase(broken.size()-4,2);
 Check(!pc::ReadFacilities(broken,world,shops.day),"reject partial art tail");
 broken=*pageBytes;broken[broken.size()-3]='2';
 Check(!pc::ReadFacilities(broken,world,shops.day),"reject invalid native availability data");
 auto badShop=shops;badShop.cars.back().sprite=10;
 Check(!pc::FacilitiesPage(world,badShop),"reject unrecognized vehicle artwork");
 badShop=shops;badShop.cars[0].model="a\\b";
 Check(!pc::FacilitiesPage(world,badShop),"reject arbitrary model content");
 badShop=shops;badShop.art[0].price=std::numeric_limits<double>::infinity();
 Check(!pc::FacilitiesPage(world,badShop),"reject infinite art quote");
 const auto sales=pc::SoldOffers(world,shops);
 auto open=shops;open.cars.back().sold=0;open.art.back().available=1;
 {
  pc::ShopReservations holds;
  c::Key a{},b{},id{},id2{};a[0]=3;b[0]=4;id[0]=5;id2[0]=6;
  const c::Context one{world,other,a},two{world,other,b};
  const auto car=pc::ShopQuote(world,open,1).value();
  Check(holds.Reserve(one,1,id,open,1,car),"first vehicle grant");
  Check(!holds.Reserve(two,1,id2,open,1,car),"deny overlapping vehicle");
  {
   auto interrupted=holds;
   interrupted.Finish(one,1,id,0);
   Check(interrupted.Reserve(two,1,id2,open,1,car),"lost grant released for another buyer");
   const auto replacement=interrupted.Rows();
   interrupted.Finish(one,1,id,0);
   Check(interrupted.Rows()==replacement,"late cancellation cannot release the next buyer's hold");
   interrupted.Finish(two,1,id2,1);
   const auto paid=interrupted.Rows();
   interrupted.Finish(two,1,id2,1);
   interrupted.Finish(two,1,id2,0);
   const auto offers=interrupted.WithSales(world,open);
   Check(interrupted.Rows()==paid&&offers&&offers->cars[0].sold,"settlement retry and late cancellation preserve sale");
  }
  holds.Finish(two,1,id);holds.Finish(one,2,id);
  Check(!holds.Reserve(two,1,id2,open,1,car),"wrong player and incarnation cannot release");
  auto rotated=open;rotated.cars[0].model="different";
  Check(!holds.Reserve(two,1,id2,rotated,1,car),"stale car confirmation");
  Check(holds.Reserve(two,1,id2,rotated,1,*pc::ShopQuote(world,rotated,1)),"fresh replacement vehicle");
  holds.Finish(one,1,id);
  Check(!holds.Reserve(one,1,id,rotated,1,*pc::ShopQuote(world,rotated,1)),"old release cannot unlock replacement");
  holds.Finish(two,1,id2);
  constexpr auto first=1ull<<24,last=1ull<<43;
  const auto basket=*pc::ShopQuote(world,open,first|last);
  Check(!pc::ShopQuote(world,open,0)&&!pc::ShopQuote(world,open,3)&&!pc::ShopQuote(world,open,1|last)&&!pc::ShopQuote(world,open,1ull<<44),"reject invalid baskets");
  Check(!pc::ShopQuote(world,shops,last),"reject sold art");
  Check(holds.Reserve(one,1,id,open,last,*pc::ShopQuote(world,open,last)),"single art grant");
  Check(!holds.Reserve(two,1,id2,open,first|last,basket),"buy all loses to single");
  Check(holds.Reserve(two,1,id2,open,first,*pc::ShopQuote(world,open,first)),"failed basket holds no other slot");
  holds.Finish(two,1,id2);holds.Finish(one,1,id);
  auto repriced=open;repriced.art.back().price+=1;
  Check(!holds.Reserve(two,1,id2,repriced,first|last,basket),"reject stale art prices");
  Check(holds.Reserve(two,1,id2,open,first|last,basket),"buy all grants whole basket");
  {
   auto partial=holds;
   partial.Finish(two,1,id2,first);
   Check(partial.Reserve(one,1,id,open,last,*pc::ShopQuote(world,open,last)),"release unpaid basket rows");
   const auto after=partial.Rows();
   partial.Finish(two,1,id2,first);
   const auto offers=partial.WithSales(world,open);
   Check(partial.Rows()==after&&offers&&!offers->art.front().available&&offers->art.back().available,
      "repeated settlement keeps the exact saved subset and next buyer's hold");
  }
  Check(!holds.Reserve(one,1,id,repriced,last,*pc::ShopQuote(world,repriced,last)),"price update cannot unlock same painting");
  pc::ShopReservations resumed(holds.Rows());
  auto returning=two;returning.session[0]=17;
  resumed.Finish(returning,1,id2,first);
  Check(resumed.Rows()==holds.Rows(),"old session receipt cannot resolve a hold");
  resumed.Finish(one,1,id2,first,true);
  Check(resumed.Rows()==holds.Rows(),"another player's restore cannot release a hold");
  resumed.Finish(returning,1,id2,first,true);
  auto applied=open;applied.art.front().available=0;
  Check(resumed.WithSales(world,open)==applied,"verified partial basket restores only items actually bought");
  resumed.Finish(returning,1,{},0,true);
  Check(resumed.WithSales(world,open)==applied,"later restore cannot reopen a completed purchase");
  Check(resumed.Reserve(one,1,id,open,last,*pc::ShopQuote(world,open,last)),"unbought basket slot immediately available");
  Check(!resumed.Reserve(two,1,id2,open,first,*pc::ShopQuote(world,open,first)),"checkpoint rollback cannot sell again");
  auto fresh=open;fresh.art.front().frame=12;
  Check(resumed.WithSales(world,fresh)==fresh,"recovered sale cannot mark a replacement sold");
  resumed.Finish(one,1,{},0,true);
  Check(resumed.Reserve(two,1,id,open,last,*pc::ShopQuote(world,open,last)),"rejoin before payment releases reservation");
 }
 Check(sales&&sales->size()==68&&pc::MergeSales(world,open,*sales)==shops,"apply both sold offers");
 Check(pc::MergeSales(world,shops,*sales)==shops,"second report does not repeat a sale");
 Check(pc::MergeSales(other,open,*sales)==open,"no cross-world sale");
 Check(pc::MergeSales(world,shops,"")==shops,"peer cannot reopen sold inventory");
 auto refresh=open;refresh.art.back().price+=1000;refresh.cars.back().model="new";
 auto expected=refresh;expected.art.back().available=0;
 Check(pc::MergeSales(world,refresh,*sales)==expected,"hold matching artwork at new quote but skip reused car slot");
 refresh.art.back().frame=1;
 Check(pc::MergeSales(world,refresh,*sales)==refresh,"replacement frame stays available");
 Check(!pc::MergeSales(world,open,*sales+*sales),"reject duplicate and unordered slots");
 Check(!pc::MergeSales(world,open,sales->substr(1)),"reject truncated sales");
 Check(!pc::MergeSales(world,open,"ff"+sales->substr(2)),"reject invalid slot before access");
 auto allSold=shops;
 for(auto& car:allSold.cars)car.sold=1;
 for(auto& art:allSold.art)art.available=0;
 const auto all=pc::SoldOffers(world,allSold);
 Check(all&&all->size()==1496&&pc::MergeSales(world,open,*all)==allSold,"bounded full-catalog report");
 for(unsigned i=0;i<10;++i)catalog.pools.push_back({i/2,i%2==1,100});
 for(unsigned i=0;i<200;++i){pc::Lot lot;lot.slot=i;lot.region=i%5;lot.type=i%3;lot.commercial=i%2==1;lot.rooms=2;lot.size=18;lot.image=1;lot.comfort=40;lot.price=15;lot.grade=1;lot.rare=0;lot.multiplier=1;lot.sprite="spr"+std::string(61,'a');const auto digest=pc::Fingerprint(lot);Check(digest.has_value(),"finite bounded lot fingerprint");lot.fingerprint=*digest;catalog.lots.push_back(lot);}
 catalog.fingerprint=*pc::Fingerprint(catalog);const auto market=pc::Bind(world,1,catalog);Check(market&&market->offers.size()==200,"bind complete 200-lot native catalog");
 c::PropertyAvailability availability;availability.generation=1;availability.available.assign(10,99);availability.unavailableOffers.push_back(market->offers[0].id);availability.otherPurchases=availability.unavailableOffers;pc::Catalog assembled;std::vector<c::PropertyOffer> offers;
 for(unsigned page=0;page<34;++page){const auto wire=pc::Page(world,catalog,*market,availability,page);Check(wire&&wire->size()<=4096,"worst-case six-lot response stays in action envelope");Check(stonks::gameplay::actionjson::Parse(*wire).has_value(),"each encoded chunk respects existing string limit");const auto decoded=pc::ReadPage(*wire,world);Check(decoded&&decoded->page==page&&decoded->pages==34&&decoded->total==200,"decode exact page envelope and native DATA");Check(!pc::ReadPage(*wire,other),"catalog cannot cross world affinity");
  if(!page){assembled=decoded->catalog;Check(decoded->availability.unavailableOffers==std::vector<c::Key>{market->offers[0].id},"public availability binds correct offer");Check(decoded->availability.otherPurchases==availability.otherPurchases,"peer purchase survives catalog paging");}else assembled.lots.insert(assembled.lots.end(),decoded->catalog.lots.begin(),decoded->catalog.lots.end());offers.insert(offers.end(),decoded->offers.begin(),decoded->offers.end());
  auto tampered=*wire;const auto at=tampered.find("NPCP2");(void)at;const auto data=tampered.find("\"data0\":\"");Check(data!=std::string::npos,"fixed chunk key present");tampered[data+9]='z';Check(!pc::ReadPage(tampered,world),"reject malformed binary hex before native access");
 }
 Check(assembled.lots.size()==200&&pc::Fingerprint(assembled)==std::optional(catalog.fingerprint)&&offers==market->offers,"complete page assembly retains original catalog and offer identities");
 Check(!pc::Page(world,catalog,*market,availability,34),"reject out-of-range page");
 auto invalid=catalog.lots[0];invalid.price=std::numeric_limits<double>::infinity();Check(!pc::Fingerprint(invalid),"nonfinite prices rejected");
 std::cout<<"property catalog protocol checks PASS "<<checks<<" (DATA only; no native purchase proof)\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}catch(...){std::cerr<<"property protocol check failed\n";return 1;}}
