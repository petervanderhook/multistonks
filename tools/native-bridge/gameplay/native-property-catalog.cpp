#include "native-property-catalog.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <charconv>
#include "action-json.hpp"

namespace stonks::propertycatalog {namespace {
using namespace YYTK;using namespace Aurie;using custody::Key;using custody::Digest;
void Need(bool value){if(!value)throw 1;}
template<class T>bool Nonzero(const T& key){return std::any_of(key.begin(),key.end(),[](auto b){return b!=0;});}
void U(std::string& b,std::uint64_t n){for(unsigned i=0;i<8;++i)b+=static_cast<char>(n>>(i*8));}
void D(std::string& b,double n){Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(custody::Max));U(b,std::bit_cast<std::uint64_t>(n));}
void Fixed(std::string& b,const auto& k){b.append(reinterpret_cast<const char*>(k.data()),k.size());}
void Text(std::string& b,const std::string& value){Need(value.size()<=64);U(b,value.size());b+=value;}
Digest Hash(std::string_view b){Need(b.size()<=65536);Digest out{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(b.data())),static_cast<ULONG>(b.size()),out.data(),32)>=0);return out;}
std::string Hex(const auto& bytes){constexpr char h[]="0123456789abcdef";std::string out;for(const auto byte:bytes){const auto b=static_cast<unsigned char>(byte);out+=h[b>>4];out+=h[b&15];}return out;}
double Number(const RValue& v){Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64||v.m_Kind==VALUE_BOOL);const auto n=v.ToDouble();Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(custody::Max));return n;}
std::uint64_t Integer(const RValue& v){const auto n=Number(v);Need(n>=0&&std::floor(n)==n);return static_cast<std::uint64_t>(n);}
RValue Global(YYTKInterface& e,const char* name){Need(Integer(e.CallBuiltin("variable_global_exists",{RValue(name)}))==1);return e.CallBuiltin("variable_global_get",{RValue(name)});}
std::size_t Size(YYTKInterface& e,RValue& v){Need(v.m_Kind==VALUE_ARRAY);std::size_t n=0;Need(AurieSuccess(e.GetArraySize(v,n))&&n<=4096);return n;}
RValue At(YYTKInterface& e,RValue& v,std::size_t index){RValue* cell=nullptr;Need(AurieSuccess(e.GetArrayEntry(v,index,cell))&&cell);return *cell;}
std::string Sprite(YYTKInterface& e,const RValue& v){Need(v.m_Kind==VALUE_STRING);const auto length=Integer(e.CallBuiltin("string_byte_length",{v}));Need(length>=4&&length<=64);const auto text=v.ToString();Need(text.size()==length&&text.starts_with("spr"));for(const char c:text)Need((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_');return text;}
std::string LotBytes(const Lot& l){std::string b="NPL1";U(b,l.slot);U(b,l.region);U(b,l.type);U(b,l.commercial?1:0);for(const auto n:{l.rooms,l.size,l.image,l.comfort,l.price,l.grade,l.rare,l.multiplier})D(b,n);Text(b,l.sprite);return b;}
bool LotValid(const Lot& l){return l.slot<custody::MaxPropertyOffers&&l.region<custody::PropertyRegions&&l.type<=2&&l.rooms>=0&&l.size>0&&l.image>=0&&l.comfort>=0&&l.price>0&&l.grade>=0&&l.rare>=0&&l.multiplier>=0;}
struct Reader {
 std::string_view bytes;std::size_t at=0;
 std::uint64_t U(){Need(at<=bytes.size()&&bytes.size()-at>=8);std::uint64_t n=0;for(unsigned i=0;i<8;++i)n|=static_cast<std::uint64_t>(static_cast<unsigned char>(bytes[at++]))<<(i*8);return n;}
 std::uint64_t Id(){const auto n=U();Need(n<=custody::Max);return n;}
 double D(){const auto n=std::bit_cast<double>(U());Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(custody::Max));return n;}
 template<std::size_t N>std::array<unsigned char,N> Blob(){Need(at<=bytes.size()&&bytes.size()-at>=N);std::array<unsigned char,N> out{};for(auto& b:out)b=static_cast<unsigned char>(bytes[at++]);Need(Nonzero(out));return out;}
 void Magic(std::string_view value){Need(bytes.substr(at,value.size())==value);at+=value.size();}
 std::string Sprite(){const auto n=Id();Need(n>=4&&n<=64&&at<=bytes.size()&&bytes.size()-at>=n);auto out=std::string(bytes.substr(at,static_cast<std::size_t>(n)));at+=static_cast<std::size_t>(n);Need(out.starts_with("spr"));for(char c:out)Need((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_');return out;}
};
unsigned Digit(char c){if(c>='0'&&c<='9')return c-'0';Need(c>='a'&&c<='f');return c-'a'+10;}
std::string Unhex(std::string_view s){Need(s.size()%2==0&&s.size()<=4096);std::string out;for(std::size_t i=0;i<s.size();i+=2)out+=static_cast<char>((Digit(s[i])<<4)|Digit(s[i+1]));return out;}
template<std::size_t N>std::array<unsigned char,N> KeyOf(std::string_view s){Need(s.size()==N*2);const auto bytes=Unhex(s);Reader in{bytes};return in.Blob<N>();}
namespace aj=gameplay::actionjson;
std::uint64_t UInt(const aj::Object& o,const char* key){const auto n=aj::Integer(o,key);Need(n.has_value());return *n;}
const std::string& Str(const aj::Object& o,const char* key){const auto* s=aj::String(o,key);Need(s!=nullptr);return *s;}
}
std::string KeyHex(const Key& key){return Hex(key);}
#include "native-facilities.inc"
std::optional<Digest> Fingerprint(const Lot& lot)noexcept{try{Need(LotValid(lot));return Hash(LotBytes(lot));}catch(...){return {};}}
std::optional<Digest> Fingerprint(const Catalog& c)noexcept{try{
 Need(c.pools.size()==custody::PropertyRegions*2&&c.lots.size()<=custody::MaxPropertyOffers);std::string bytes="NPC1";
 for(std::size_t i=0;i<c.pools.size();++i){const auto& p=c.pools[i];Need(p.region==i/2&&p.commercial==(i%2==1)&&p.capacity<=custody::Max);U(bytes,p.region);U(bytes,p.commercial?1:0);U(bytes,p.capacity);}
 unsigned previous=0;for(std::size_t i=0;i<c.lots.size();++i){const auto& lot=c.lots[i];Need((!i||lot.slot>previous)&&Fingerprint(lot)==std::optional(lot.fingerprint));Fixed(bytes,lot.fingerprint);previous=lot.slot;}return Hash(bytes);
 }catch(...){return {};}}
std::optional<Catalog> Capture(YYTKInterface& engine,DWORD thread,const char** stage)noexcept{try{
 if(stage)*stage="thread";Need(thread&&thread==GetCurrentThreadId());if(stage)*stage="mydata";Catalog c;c.nativeDate=Number(Global(engine,"mydata"));if(stage)*stage="price_building";c.priceBuilding=Number(Global(engine,"price_building"));Need(c.priceBuilding>0);
 if(stage)*stage="b_sector";
 auto pools=Global(engine,"b_sector");Need(Size(engine,pools)==custody::PropertyRegions);
 for(unsigned region=0;region<custody::PropertyRegions;++region){auto row=At(engine,pools,region);Need(Size(engine,row)==2);for(unsigned kind=0;kind<2;++kind)c.pools.push_back({region,kind==1,Integer(At(engine,row,kind))});}
 constexpr const char* names[]={"building_type","building_bukva","building_rooms","building_size","building_sprite","building_image","building_komfort","building_price","building_com","building_class","building_rare","building_mnozh"};
 std::vector<RValue> columns;for(const auto* name:names){if(stage)*stage=name;columns.push_back(Global(engine,name));}if(stage)*stage="column_capacity";const auto count=Size(engine,columns[0]);Need(count<=custody::MaxPropertyOffers);for(auto& column:columns)Need(Size(engine,column)>=count);if(stage)*stage="lot_values";
 for(unsigned i=0;i<count;++i){const auto price=Number(At(engine,columns[7],i));if(price==0)continue;Lot l;l.slot=i;const auto type=Integer(At(engine,columns[0],i)),region=Integer(At(engine,columns[1],i)),commercial=Integer(At(engine,columns[8],i));Need(type<=2&&region<custody::PropertyRegions&&commercial<=1);l.type=static_cast<unsigned>(type);l.region=static_cast<unsigned>(region);l.commercial=commercial==1;l.rooms=Number(At(engine,columns[2],i));l.size=Number(At(engine,columns[3],i));l.sprite=Sprite(engine,At(engine,columns[4],i));l.image=Number(At(engine,columns[5],i));l.comfort=Number(At(engine,columns[6],i));l.price=price;l.grade=Number(At(engine,columns[9],i));l.rare=Number(At(engine,columns[10],i));l.multiplier=Number(At(engine,columns[11],i));Need(LotValid(l));l.fingerprint=Hash(LotBytes(l));c.lots.push_back(std::move(l));}
 Need(Number(Global(engine,"mydata"))==c.nativeDate);std::string bytes="NPC1";for(const auto& p:c.pools){U(bytes,p.region);U(bytes,p.commercial?1:0);U(bytes,p.capacity);}for(const auto& l:c.lots)Fixed(bytes,l.fingerprint);c.fingerprint=Hash(bytes);if(stage)*stage="captured";return c;
 }catch(...){return {};}}
std::optional<custody::PropertyMarket> Bind(const Key& world,std::uint64_t generation,const Catalog& c)noexcept{try{
 Need(Nonzero(world)&&generation&&generation<=custody::Max&&Nonzero(c.fingerprint)&&c.pools.size()==custody::PropertyRegions*2&&c.lots.size()<=custody::MaxPropertyOffers);custody::PropertyMarket m;m.generation=generation;m.fingerprint=c.fingerprint;m.pools=c.pools;
 for(const auto& l:c.lots){Need(LotValid(l)&&l.fingerprint==Hash(LotBytes(l)));std::string bytes="NPO1";Fixed(bytes,world);U(bytes,generation);U(bytes,l.slot);Fixed(bytes,l.fingerprint);const auto digest=Hash(bytes);Key id{};std::copy_n(digest.begin(),id.size(),id.begin());m.offers.push_back({id,l.slot,l.region,l.commercial,l.fingerprint});}return m;
 }catch(...){return {};}}
std::optional<std::string> Page(const Key& world,const Catalog& c,const custody::PropertyMarket& market,const custody::PropertyAvailability& availability,unsigned page)noexcept{try{
 Need(market.fingerprint==c.fingerprint&&market.offers.size()==c.lots.size()&&availability.generation==market.generation&&availability.available.size()==custody::PropertyRegions*2);const auto pages=std::max<std::size_t>(1,(c.lots.size()+PageSize-1)/PageSize);Need(page<pages);
 std::string bytes="NPCP2";D(bytes,c.nativeDate);D(bytes,c.priceBuilding);U(bytes,c.lots.size());for(std::size_t i=0;i<c.pools.size();++i){Need(availability.available[i]<=c.pools[i].capacity);U(bytes,c.pools[i].capacity);U(bytes,availability.available[i]);}const auto begin=static_cast<std::size_t>(page)*PageSize,end=std::min(c.lots.size(),begin+PageSize);U(bytes,end-begin);
 for(auto i=begin;i<end;++i){const auto& offer=market.offers[i];const auto& lot=c.lots[i];Need(offer.slot==lot.slot&&offer.fingerprint==lot.fingerprint);Fixed(bytes,offer.id);Fixed(bytes,offer.fingerprint);const bool held=std::find(availability.unavailableOffers.begin(),availability.unavailableOffers.end(),offer.id)!=availability.unavailableOffers.end();
  const bool sold=std::find(availability.otherPurchases.begin(),availability.otherPurchases.end(),offer.id)!=availability.otherPurchases.end();
  Need(!sold||held);U(bytes,sold?2:held?1:0);bytes+=LotBytes(lot);}
 const auto encoded=Hex(bytes);Need(encoded.size()<=4096);std::string out="{\"kind\":\"property_catalog\",\"schema\":2,\"world\":\""+Hex(world)+"\",\"generation\":"+std::to_string(market.generation)+",\"page\":"+std::to_string(page)+",\"pages\":"+std::to_string(pages)+",\"fingerprint\":\""+Hex(c.fingerprint)+"\"";
 for(unsigned i=0;i<4;++i){const auto start=std::min<std::size_t>(i*1024,encoded.size());out+=",\"data"+std::to_string(i)+"\":\""+encoded.substr(start,1024)+"\"";}out+='}';Need(out.size()<=4096);return out;
 }catch(...){return {};}}
std::optional<CatalogPage> ReadPage(std::string_view json,const Key& world)noexcept{try{
 const auto o=aj::Parse(json);Need(o&&aj::ExactKeys(*o,{"kind","schema","world","generation","page","pages","fingerprint","data0","data1","data2","data3"})&&Str(*o,"kind")=="property_catalog"&&UInt(*o,"schema")==2);
 CatalogPage p;p.world=KeyOf<16>(Str(*o,"world"));Need(p.world==world);p.generation=UInt(*o,"generation");const auto page=UInt(*o,"page"),pages=UInt(*o,"pages");Need(p.generation&&pages&&pages<=34&&page<pages);p.page=static_cast<unsigned>(page);p.pages=static_cast<unsigned>(pages);p.catalog.fingerprint=KeyOf<32>(Str(*o,"fingerprint"));p.availability.generation=p.generation;
 std::string encoded;bool ended=false;for(unsigned i=0;i<4;++i){const auto& chunk=Str(*o,("data"+std::to_string(i)).c_str());Need(chunk.size()<=1024&&(!ended||chunk.empty()));if(chunk.size()<1024)ended=true;encoded+=chunk;}
 const auto bytes=Unhex(encoded);Reader r{bytes};r.Magic("NPCP2");p.catalog.nativeDate=r.D();p.catalog.priceBuilding=r.D();Need(p.catalog.priceBuilding>0);const auto total=r.Id();Need(total<=custody::MaxPropertyOffers&&p.pages==std::max<std::uint64_t>(1,(total+PageSize-1)/PageSize));p.total=static_cast<unsigned>(total);
 for(unsigned i=0;i<10;++i){const auto capacity=r.Id(),available=r.Id();Need(available<=capacity);p.catalog.pools.push_back({i/2,i%2==1,capacity});p.availability.available.push_back(available);}
 const auto count=r.Id();Need(count==std::min<std::uint64_t>(PageSize,total-std::min<std::uint64_t>(total,page*PageSize)));unsigned previous=0;
 for(unsigned i=0;i<count;++i){custody::PropertyOffer offer;offer.id=r.Blob<16>();offer.fingerprint=r.Blob<32>();const auto unavailable=r.Id();Need(unavailable<=2);r.Magic("NPL1");Lot l;const auto slot=r.Id(),region=r.Id(),type=r.Id(),commercial=r.Id();Need(slot<custody::MaxPropertyOffers&&region<custody::PropertyRegions&&type<=2&&commercial<=1&&(!i||slot>previous));l.slot=static_cast<unsigned>(slot);l.region=static_cast<unsigned>(region);l.type=static_cast<unsigned>(type);l.commercial=commercial==1;
  l.rooms=r.D();l.size=r.D();l.image=r.D();l.comfort=r.D();l.price=r.D();l.grade=r.D();l.rare=r.D();l.multiplier=r.D();l.sprite=r.Sprite();l.fingerprint=offer.fingerprint;Need(Fingerprint(l)==std::optional(l.fingerprint));offer.slot=l.slot;offer.region=l.region;offer.commercial=l.commercial;
  std::string identity="NPO1";Fixed(identity,world);U(identity,p.generation);U(identity,l.slot);Fixed(identity,l.fingerprint);const auto digest=Hash(identity);Need(std::equal(offer.id.begin(),offer.id.end(),digest.begin()));if(unavailable)p.availability.unavailableOffers.push_back(offer.id);if(unavailable==2)p.availability.otherPurchases.push_back(offer.id);p.catalog.lots.push_back(l);p.offers.push_back(offer);previous=l.slot;
 }Need(r.at==bytes.size());return p;
 }catch(...){return {};}}
std::optional<custody::PropertyAllocation> ReadAllocation(std::string_view json,const Key& world,const Key& player,std::uint64_t incarnation)noexcept{try{
 const auto o=aj::Parse(json);Need(o&&aj::ExactKeys(*o,{"kind","schema","world","player","incarnation","id","request","offer","generation","slot","region","commercial","fingerprint","state","release","worldRevision"})&&Str(*o,"kind")=="property_allocation"&&UInt(*o,"schema")==1&&KeyOf<16>(Str(*o,"world"))==world&&KeyOf<16>(Str(*o,"player"))==player&&UInt(*o,"incarnation")==incarnation&&incarnation);
 custody::PropertyAllocation a;a.id=KeyOf<16>(Str(*o,"id"));a.request=KeyOf<16>(Str(*o,"request"));a.offer=KeyOf<16>(Str(*o,"offer"));a.player=player;a.incarnation=incarnation;a.generation=UInt(*o,"generation");const auto slot=UInt(*o,"slot"),region=UInt(*o,"region"),commercial=UInt(*o,"commercial"),state=UInt(*o,"state"),release=UInt(*o,"release");Need(a.generation&&slot<custody::MaxPropertyOffers&&region<5&&commercial<=1&&state<=2&&release<=3&&(state==2)==(release!=0)&&UInt(*o,"worldRevision"));a.slot=static_cast<unsigned>(slot);a.region=static_cast<unsigned>(region);a.commercial=commercial==1;a.fingerprint=KeyOf<32>(Str(*o,"fingerprint"));a.state=static_cast<custody::PropertyState>(state);a.release=static_cast<custody::PropertyRelease>(release);return a;
 }catch(...){return {};}}
}
