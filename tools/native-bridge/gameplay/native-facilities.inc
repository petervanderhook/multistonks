// Included by native-property-catalog.cpp to share its bounded binary codec.
namespace {
constexpr const char* CarSprites[]{
 "sprcarshatchback","sprcarspickup","sprcarsvan2","sprcarnorm3","sprcarnorm2",
 "sprcarnorm1","sprcarlimusin","sprcarsvan1","sprcarscabriolet","sprcarsallsus"};
constexpr const char* CarColumns[]{
 "cars_price","cars_condition","cars_komfort","cars_image","cars_sprite",
 "cars_name_model","cars_name_brand","cars_type","cars_buyed"};
constexpr const char* ArtColumns[]{
 "art_market_price","art_market_base_price","art_market_rarity","art_market_frame",
 "art_market_available","art_market_special","art_market_sprite"};
void ValidFacilities(const Facilities& f){
 Need(f.day>0&&f.day<4000000&&f.carPrice>0&&f.artPrice>0);
 for(const auto& v:f.cars){
  Need(v.price>0&&v.price<=1000000&&v.condition>=0&&v.condition<=1&&v.comfort>=0&&v.comfort<=1000000);
  Need(v.image<=100&&v.sprite<std::size(CarSprites)&&v.brand<8&&v.type<=5&&v.sold<=1);
  Need(!v.model.empty()&&v.model.size()<=24);
  for(char ch:v.model)Need((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')
    ||ch==' '||ch=='.'||ch=='-'||ch=='_');
 }
 for(const auto& v:f.art)Need(v.price>0&&v.base>0&&v.rarity<4&&v.frame<=88&&v.available<=1&&v.special<=1);
}
std::string ArtSprite(unsigned rarity){return "spr_art_"+std::to_string(rarity);}
unsigned Small(const RValue& value){
 const auto n=Integer(value);Need(n<=255);return static_cast<unsigned>(n);
}
template<std::size_t N>
auto Columns(YYTKInterface& e,const char* const (&names)[N],std::size_t count,const char*& stage){
 std::array<RValue,N> columns;
 for(unsigned i=0;i<N;++i){stage=names[i];columns[i]=Global(e,names[i]);Need(Size(e,columns[i])==count);}
 return columns;
}
}
std::optional<Facilities> CaptureFacilities(YYTKInterface& e,DWORD thread,const char*& stage)noexcept{try{
 stage="thread";Need(thread&&thread==GetCurrentThreadId());
 Facilities f;
 stage="mydata";f.day=Number(Global(e,"mydata"));
 stage="price_cars";f.carPrice=Number(Global(e,"price_cars"));
 stage="art_price";f.artPrice=Number(Global(e,"art_price"));
 auto cars=Columns(e,CarColumns,f.cars.size(),stage);
 for(unsigned i=0;i<f.cars.size();++i){
  auto field=[&](unsigned col){stage=CarColumns[col];return At(e,cars[col],i);};
  auto& v=f.cars[i];v.price=Number(field(0));v.condition=Number(field(1));v.comfort=Number(field(2));
  v.image=Small(field(3));
  const auto sprite=Sprite(e,field(4));
  const auto it=std::find(std::begin(CarSprites),std::end(CarSprites),sprite);
  Need(it!=std::end(CarSprites));v.sprite=static_cast<unsigned>(it-std::begin(CarSprites));
  auto model=field(5);Need(model.m_Kind==VALUE_STRING);
  v.model=model.ToString();
  v.brand=Small(field(6));v.type=Small(field(7));v.sold=Small(field(8));
 }
 auto art=Columns(e,ArtColumns,f.art.size(),stage);
 for(unsigned i=0;i<f.art.size();++i){
  auto field=[&](unsigned col){stage=ArtColumns[col];return At(e,art[col],i);};
  auto& v=f.art[i];v.price=Number(field(0));v.base=Number(field(1));
  v.rarity=Small(field(2));v.frame=Small(field(3));v.available=Small(field(4));v.special=Small(field(5));
  Need(Sprite(e,field(6))==ArtSprite(v.rarity));
 }
 stage="terms";ValidFacilities(f);Need(Number(Global(e,"mydata"))==f.day);return f;
 }catch(...){return {};}}
std::optional<std::string> FacilitiesPage(const Key& world,const Facilities& f)noexcept{try{
 Need(Nonzero(world));ValidFacilities(f);
 std::string bytes="NSH1";D(bytes,f.day);D(bytes,f.carPrice);D(bytes,f.artPrice);
 for(const auto& v:f.cars){
  D(bytes,v.price);D(bytes,v.condition);D(bytes,v.comfort);
  for(unsigned n:{v.image,v.sprite,v.brand,v.type,v.sold})bytes+=static_cast<char>(n);
  bytes+=static_cast<char>(v.model.size());bytes+=v.model;
 }
 for(const auto& v:f.art){
  D(bytes,v.price);D(bytes,v.base);
  for(unsigned n:{v.rarity,v.frame,v.available,v.special})bytes+=static_cast<char>(n);
 }
 const auto hex=Hex(bytes);Need(hex.size()<=4096);
 std::string out="{\"kind\":\"facility_catalog\",\"world\":\""+Hex(world)+"\"";
 for(unsigned i=0;i<4;++i)out+=",\"data"+std::to_string(i)+"\":\""+hex.substr(std::min<std::size_t>(i*1024,hex.size()),1024)+"\"";
 out+="}";Need(out.size()<=aj::MaxBytes);return out;
 }catch(...){return {};}}
std::optional<Facilities> ReadFacilities(std::string_view json,const Key& world,double day)noexcept{try{
 const auto o=aj::Parse(json);
 Need(o&&aj::ExactKeys(*o,{"kind","world","data0","data1","data2","data3"})
    &&Str(*o,"kind")=="facility_catalog"&&KeyOf<16>(Str(*o,"world"))==world);
 std::string encoded;
 for(const auto* key:{"data0","data1","data2","data3"})encoded+=Str(*o,key);
 const auto bytes=Unhex(encoded);Reader r{bytes};r.Magic("NSH1");
 auto byte=[&]()->unsigned{Need(r.at<bytes.size());return static_cast<unsigned char>(bytes[r.at++]);};
 Facilities f;
 f.day=r.D();Need(f.day==day);f.carPrice=r.D();f.artPrice=r.D();
 for(auto& v:f.cars){
  v.price=r.D();v.condition=r.D();v.comfort=r.D();
  v.image=byte();v.sprite=byte();v.brand=byte();v.type=byte();v.sold=byte();
  const auto n=byte();Need(n<=24&&n<=bytes.size()-r.at);v.model=bytes.substr(r.at,n);r.at+=n;
 }
 for(auto& v:f.art){
  v.price=r.D();v.base=r.D();
  v.rarity=byte();v.frame=byte();v.available=byte();v.special=byte();
 }
 Need(r.at==bytes.size()&&FacilitiesPage(world,f)==json);return f;
 }catch(...){return {};}}
namespace {
// Bind each sale to the world, shop, slot and actual offer. Art prices move
// during the life of a single listing, so use its base price and artwork.
Key OfferIdentity(const Key& world,const Facilities& f,unsigned slot){
 std::string b="SHOP1";Fixed(b,world);U(b,slot);
 if(slot<f.cars.size()){
  const auto& v=f.cars[slot];
  D(b,v.price);D(b,v.condition);D(b,v.comfort);
  U(b,v.image);U(b,v.sprite);U(b,v.brand);U(b,v.type);Text(b,v.model);
 }else{
  const auto& a=f.art.at(slot-f.cars.size());
  D(b,a.base);U(b,a.rarity);U(b,a.frame);U(b,a.special);
 }
 const auto digest=Hash(b);Key key{};std::copy_n(digest.begin(),key.size(),key.begin());return key;
}
}
std::optional<Key> ShopQuote(const Key& world,const Facilities& f,ShopMask mask)noexcept{try{
 Need(Nonzero(world)&&mask&&(mask>>44)==0);ValidFacilities(f);
 const bool car=(mask&0xffffff)!=0;
 Need(!car||(mask&(mask-1))==0);
 std::string terms="BUY1";D(terms,car?f.carPrice:f.artPrice);
 for(unsigned i=0;i<44;++i)if(mask&(ShopMask{1}<<i)){
  Fixed(terms,OfferIdentity(world,f,i));
  if(car)Need(!f.cars[i].sold);
  else{const auto& a=f.art[i-24];Need(a.available);D(terms,a.price);}
 }
 const auto digest=Hash(terms);Key key{};std::copy_n(digest.begin(),key.size(),key.begin());return key;
 }catch(...){return {};}}
bool ShopReservations::Reserve(const custody::Context& owner,std::uint64_t incarnation,const Key& order,
 const Facilities& f,ShopMask mask,const Key& quote)noexcept{try{
 Need(Nonzero(owner.session)&&Nonzero(owner.player)&&incarnation&&Nonzero(order));
 Need(ShopQuote(owner.world,f,mask)==quote);
 // The host processes requests on its engine thread. Validate the entire
 // basket before writing any slot. A slow receipt must never time out a
 // purchase which might already have taken effect on the owner's machine.
 auto next=holds;
 for(unsigned i=0;i<holds.size();++i){
  const auto& h=holds[i];
  Need(h.order!=order);
  if(!(mask&(ShopMask{1}<<i)))continue;
  const auto listing=OfferIdentity(owner.world,f,i);
  Need(h.listing!=listing);
  next[i]={owner,incarnation,order,listing};
 }
 holds=next;return true;
 }catch(...){return false;}}
void ShopReservations::Finish(const custody::Context& owner,std::uint64_t incarnation,const Key& order,ShopMask purchased,bool restoring)noexcept{
 // Only one order per character can await a receipt. A verified reload
 // resolves it from the native save, even across a new host session.
 for(unsigned i=0;i<holds.size();++i){
  auto& h=holds[i];
  if(h.sold||h.owner.world!=owner.world||h.owner.player!=owner.player||h.incarnation!=incarnation)continue;
  if(!restoring&&(h.owner.session!=owner.session||h.order!=order))continue;
  if(h.order==order&&(purchased&(ShopMask{1}<<i)))h.sold=true;
  else h={};
 }
}
std::optional<Facilities> ShopReservations::WithSales(const Key& world,const Facilities& source)const noexcept{try{
 Facilities f=source;
 for(unsigned i=0;i<holds.size();++i){
  const auto& h=holds[i];
  if(!h.sold||h.owner.world!=world||h.listing!=OfferIdentity(world,f,i))continue;
  if(i<f.cars.size())f.cars[i].sold=1;
  else f.art[i-f.cars.size()].available=0;
 }
 return f;
 }catch(...){return {};}}
std::optional<std::string> SoldOffers(const Key& world,const Facilities& f)noexcept{try{
 Need(Nonzero(world));ValidFacilities(f);
 std::string bytes;
 for(unsigned i=0;i<f.cars.size()+f.art.size();++i){
  if(i<f.cars.size()?f.cars[i].sold:!f.art[i-f.cars.size()].available){
   bytes+=static_cast<char>(i);Fixed(bytes,OfferIdentity(world,f,i));
  }
 }
 return Hex(bytes);
 }catch(...){return {};}}
std::optional<Facilities> MergeSales(const Key& world,const Facilities& f,std::string_view report)noexcept{try{
 Need(Nonzero(world));ValidFacilities(f);
 const auto count=f.cars.size()+f.art.size();
 Need(report.size()<=count*34&&report.size()%34==0);
 const auto bytes=Unhex(report);Reader r{bytes};
 Facilities after=f;unsigned next=0;
 while(r.at<bytes.size()){
  const auto slot=static_cast<unsigned char>(bytes[r.at++]);
  Need(slot>=next&&slot<count);next=slot+1;
  const auto key=r.Blob<16>();
  if(key!=OfferIdentity(world,f,slot))continue; // slot has already rotated
  if(slot<f.cars.size())after.cars[slot].sold=1;
  else after.art[slot-f.cars.size()].available=0;
 }
 return after;
 }catch(...){return {};}}
bool ApplyFacilities(YYTKInterface& e,DWORD thread,Facilities f,const char*& stage)noexcept{try{
 const auto local=CaptureFacilities(e,thread,stage);
 if(!local)return false;
 stage="date";Need(local->day==f.day);
 stage="validation";ValidFacilities(f);
 // A daily quote update cannot relist an item the local native player bought.
 // Only carry the flag across an identical offer, never a reused slot.
 for(unsigned i=0;i<f.cars.size();++i){
  auto original=local->cars[i];const auto sold=original.sold;
  original.sold=f.cars[i].sold;
  if(sold&&original==f.cars[i])f.cars[i].sold=1;
 }
 for(unsigned i=0;i<f.art.size();++i){
  const auto& a=local->art[i];auto& b=f.art[i];
  if(!a.available&&a.rarity==b.rarity&&a.frame==b.frame&&a.base==b.base&&a.special==b.special)b.available=0;
 }
 if(*local==f)return true;
 struct Write {RValue name,before,after;};
 std::vector<Write> writes;writes.reserve(18);
 auto add=[&](const char* name,const RValue& after){
  writes.push_back({RValue(name),Global(e,name),after});
 };
 // Prepare detached replacements before touching a native global. Retain the
 // original arrays for rollback, and never accept a field name from a packet.
 auto build=[&](const auto& names,const auto& offers,auto row){
  std::vector<RValue> arrays;
  for(std::size_t j=0;j<std::size(names);++j)
   arrays.push_back(e.CallBuiltin("array_create",{RValue(static_cast<double>(offers.size())),RValue(0.0)}));
  for(unsigned i=0;i<offers.size();++i){
   const auto values=row(offers[i]);Need(values.size()==arrays.size());
   for(unsigned j=0;j<values.size();++j){
    RValue* cell=nullptr;Need(AurieSuccess(e.GetArrayEntry(arrays[j],i,cell))&&cell);*cell=values[j];
   }
  }
  for(unsigned j=0;j<arrays.size();++j)add(names[j],arrays[j]);
 };
 stage="prepare";
 if(f.cars!=local->cars)build(CarColumns,f.cars,[](const CarOffer& v){
  return std::array{RValue(v.price),RValue(v.condition),RValue(v.comfort),RValue(double(v.image)),
   RValue(CarSprites[v.sprite]),RValue(v.model),RValue(double(v.brand)),RValue(double(v.type)),RValue(double(v.sold))};
 });
 if(f.art!=local->art)build(ArtColumns,f.art,[](const ArtOffer& v){
  return std::array{RValue(v.price),RValue(v.base),RValue(double(v.rarity)),RValue(double(v.frame)),
   RValue(double(v.available)),RValue(double(v.special)),RValue(ArtSprite(v.rarity))};
 });
 if(f.carPrice!=local->carPrice)add("price_cars",RValue(f.carPrice));
 if(f.artPrice!=local->artPrice)add("art_price",RValue(f.artPrice));
 stage="apply";std::size_t begun=0;
 try{
  for(const auto& w:writes){++begun;e.CallBuiltin("variable_global_set",{w.name,w.after});}
  const char* verify=nullptr;Need(CaptureFacilities(e,thread,verify)==f);
 }catch(...){
  while(begun){const auto& w=writes[--begun];e.CallBuiltin("variable_global_set",{w.name,w.before});}
  return false;
 }
 return true;
 }catch(...){return false;}}
