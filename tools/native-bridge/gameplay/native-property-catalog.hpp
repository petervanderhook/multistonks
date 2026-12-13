#pragma once
#include "../ledger/shared-stock-custody.hpp"
#include <YYToolkit/YYTK_Shared.hpp>

namespace stonks::propertycatalog {
// Only public offers. Personal cars, collections and player modifiers stay local.
struct CarOffer {
 double price=0,condition=0,comfort=0;
 unsigned image=0,sprite=0,brand=0,type=0,sold=0;
 std::string model;
 bool operator==(const CarOffer&)const=default;
};
struct ArtOffer {
 double price=0,base=0;
 unsigned rarity=0,frame=0,available=0,special=0;
 bool operator==(const ArtOffer&)const=default;
};
struct Facilities {
 double day=0,carPrice=0,artPrice=0;
 std::array<CarOffer,24> cars{};
 std::array<ArtOffer,20> art{};
 bool operator==(const Facilities&)const=default;
};
std::optional<Facilities> CaptureFacilities(YYTK::YYTKInterface&,DWORD,const char*& stage)noexcept;
std::optional<std::string> FacilitiesPage(const custody::Key&,const Facilities&)noexcept;
std::optional<Facilities> ReadFacilities(std::string_view,const custody::Key&,double day)noexcept;
bool ApplyFacilities(YYTK::YYTKInterface&,DWORD,Facilities,const char*& stage)noexcept;
// A compact report of unavailable public slots. It cannot convey a character,
// a price, a native handle or a replacement row.
std::optional<std::string> SoldOffers(const custody::Key&,const Facilities&)noexcept;
std::optional<Facilities> MergeSales(const custody::Key&,const Facilities&,std::string_view report)noexcept;
// Bits 0..23 are cars, 24..43 are art. A single request represents one
// vehicle or an exact basket of artworks, including the native Buy all list.
using ShopMask=std::uint64_t;
std::optional<custody::Key> ShopQuote(const custody::Key&,const Facilities&,ShopMask)noexcept;
class ShopReservations {
 custody::ShopBook holds{};
public:
 ShopReservations()=default;
 explicit ShopReservations(const custody::ShopBook& saved):holds(saved){}
 const custody::ShopBook& Rows()const noexcept{return holds;}
 bool Reserve(const custody::Context&,std::uint64_t,const custody::Key& order,const Facilities&,ShopMask,const custody::Key& quote)noexcept;
 void Finish(const custody::Context&,std::uint64_t,const custody::Key& order,ShopMask purchased=0,bool restoring=false)noexcept;
 std::optional<Facilities> WithSales(const custody::Key& world,const Facilities&)const noexcept;
};
constexpr unsigned PageSize=6;
struct Lot {
 unsigned slot=0,region=0,type=0;bool commercial=false;
 double rooms=0,size=0,image=0,comfort=0,price=0,grade=0,rare=0,multiplier=0;
 std::string sprite;custody::Digest fingerprint{};
};
struct Catalog {
 double nativeDate=0,priceBuilding=0;custody::Digest fingerprint{};
 std::vector<custody::PropertyPool> pools;std::vector<Lot> lots;
};
struct CatalogPage {
 custody::Key world{};std::uint64_t generation=0;unsigned page=0,pages=0,total=0;
 Catalog catalog;std::vector<custody::PropertyOffer> offers;custody::PropertyAvailability availability;
};
std::optional<custody::Digest> Fingerprint(const Lot&)noexcept;
std::optional<custody::Digest> Fingerprint(const Catalog&)noexcept;
// Fixed globals, detached native DATA, engine thread only. Caller separately
// establishes trusted host authority and a quiescent native controller.
std::optional<Catalog> Capture(YYTK::YYTKInterface&,DWORD engineThread,const char** stage=nullptr)noexcept;
std::optional<custody::PropertyMarket> Bind(const custody::Key& world,std::uint64_t generation,const Catalog&)noexcept;
// Bounded private action response. It includes public listings/capacity only,
// never houses, cash, pointers, callbacks, native IDs or user-provided names.
std::optional<std::string> Page(const custody::Key& world,const Catalog&,const custody::PropertyMarket&,const custody::PropertyAvailability&,unsigned page)noexcept;
// Authenticate the connection before decoding. Fixed DATA only, including four
// bounded chunks so the existing action parser's string limit stays intact.
std::optional<CatalogPage> ReadPage(std::string_view,const custody::Key& expectedWorld)noexcept;
std::optional<custody::PropertyAllocation> ReadAllocation(std::string_view,const custody::Key& world,const custody::Key& player,std::uint64_t incarnation)noexcept;
std::string KeyHex(const custody::Key&);
}
