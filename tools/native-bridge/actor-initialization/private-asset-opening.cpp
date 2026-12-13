#include "private-asset-opening.hpp"
#include "character-selection.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <set>

namespace stonks::assetopening {
namespace {
struct Failure {Code code;};
void Need(bool yes,Code code=Code::InvalidRows){if(!yes)throw Failure{code};}
bool Utf8(std::string_view s){
 for(std::size_t i=0;i<s.size();){auto c=static_cast<unsigned char>(s[i++]);if(c<128){if(!c)return false;continue;}
  unsigned n=0;std::uint32_t v=0,minimum=0;
  if(c>=194&&c<=223){n=1;v=c&31;minimum=128;}else if(c>=224&&c<=239){n=2;v=c&15;minimum=2048;}else if(c>=240&&c<=244){n=3;v=c&7;minimum=65536;}else return false;
  if(n>s.size()-i)return false;while(n--){c=static_cast<unsigned char>(s[i++]);if((c&192)!=128)return false;v=(v<<6)|(c&63);}
  if(v<minimum||v>0x10ffff||(v>=0xd800&&v<=0xdfff))return false;
 }return true;
}
using Tokens=std::vector<std::string>;
Tokens Split(const std::string& s,std::size_t count){
 Need(!s.empty()&&s.size()<=MaxRowBytes&&Utf8(s));Tokens out;std::size_t start=0;
 for(;;){const auto end=s.find('_',start);Need(out.size()<=count);out.push_back(s.substr(start,end==s.npos?s.npos:end-start));if(end==s.npos)break;start=end+1;}
 // Native editors keep the leading framing slot in their index space and
 // rebuild with a trailing separator. editcar's source Driver literal has
 // one fewer empty data slot before its first native edit; admit that exact
 // framed shape too. Unframed rows do not share its manual parser semantics.
 Need(out.front().empty()&&out.back().empty());
 Need(out.size()==count+1||(count==13&&out.size()==count));return out;
}
std::string Join(const Tokens& parts){std::string out;for(std::size_t i=0;i<parts.size();++i){if(i)out+='_';out+=parts[i];}Need(out.size()<=MaxRowBytes,Code::Limit);return out;}
void ReadRows(const h::Value::Array& values,std::size_t fields,std::vector<Origin>& origins,std::size_t& bytes){
 Need(values.size()<=MaxRows,Code::Limit);origins.reserve(values.size());
 for(std::size_t i=0;i<values.size();++i){const auto* text=std::get_if<std::string>(&values[i].data);Need(text!=nullptr);(void)Split(*text,fields);
  Need(text->size()<=MaxRows*MaxRowBytes-bytes,Code::Limit);bytes+=text->size();origins.push_back({i,false});}
}
std::string Price(const PriceDependency& p){
 double actual=0;
 if(const auto* n=std::get_if<double>(&p.numeric.data))actual=*n;
 else if(const auto* n32=std::get_if<std::int32_t>(&p.numeric.data))actual=*n32;
 else if(const auto* n64=std::get_if<std::int64_t>(&p.numeric.data)){
  Need(*n64>=-static_cast<std::int64_t>(h::MaxExactId)&&*n64<=static_cast<std::int64_t>(h::MaxExactId),Code::InvalidPriceDependency);actual=static_cast<double>(*n64);
 }else throw Failure{Code::InvalidPriceDependency};
 Need(std::isfinite(actual)&&!p.nativeText.empty()&&p.nativeText.size()<=64,Code::InvalidPriceDependency);
 double decoded=0;const auto parsed=std::from_chars(p.nativeText.data(),p.nativeText.data()+p.nativeText.size(),decoded,std::chars_format::general);
 Need(parsed.ec==std::errc{}&&parsed.ptr==p.nativeText.data()+p.nativeText.size()&&std::isfinite(decoded)&&decoded==actual,Code::InvalidPriceDependency);
 return p.nativeText; // actual native string witness; never synthesize a price
}
void SetHouse(h::Value& row,const std::string& price){
 auto fields=Split(std::get<std::string>(row.data),17);
 fields[2]="1";fields[3]="2";fields[4]="18";fields[7]="40";fields[8]="15";fields[9]=price;
 row.data=Join(fields);
}
void CarSelection(h::Value& row,bool selected){
 auto fields=Split(std::get<std::string>(row.data),13);
 // Original editcar numeric replacement uses string_format(value,50,10).
 // The width counts the integer portion, so 0/1 need forty-nine spaces.
 // Only exactly representable native operands 0 and 1 are emitted here.
 fields[11]=std::string(49,' ')+(selected?"1.0000000000":"0.0000000000");
 // Native editcar reconstructs all thirteen fields with a trailing separator.
 if(fields.size()==13)fields.emplace_back();row.data=Join(fields);
}
}
Result Apply(const Input& input,std::span<const std::string> selected)noexcept{
 try{
  Need(!selected.empty()&&selected.size()<=3,Code::InvalidSelection);std::set<std::string_view> ids;
  for(const auto& id:selected){Need(std::find(characterselection::NativePerkIds.begin(),characterselection::NativePerkIds.end(),id)!=characterselection::NativePerkIds.end()&&ids.insert(id).second,Code::InvalidSelection);}
  if(ids.contains("ceo"))return {Code::UnsupportedSharedCompany,{}};
  Draft d;d.houses=input.houses;d.cars=input.cars;std::size_t bytes=0;
  ReadRows(d.houses,17,d.houseOrigins,bytes);ReadRows(d.cars,13,d.carOrigins,bytes);
  if(ids.contains("rich_parents")){
   Need(!d.houses.empty());Need(input.richParentsHouseValue.has_value(),Code::MissingPriceDependency);
   SetHouse(d.houses.front(),Price(*input.richParentsHouseValue));d.richParentsApplied=true;
  }
  if(ids.contains("homeless")){
   Need(!d.houses.empty());d.houses.erase(d.houses.begin());d.houseOrigins.erase(d.houseOrigins.begin());d.homelessApplied=true;
  }
  if(ids.contains("driver")){
   Need(d.cars.size()<MaxRows,Code::Limit);
   // Gostart literal pieces and string_format("35",3,8), before editcar.
   // Native STRING input remains "35"; it is not coerced to a real.
   d.cars.push_back(h::Value{std::string("_0_1_Noname_sprcarnorm2_0_35_1_0.7_341111_0_0_")});
   d.carOrigins.push_back({std::nullopt,true});for(auto& row:d.cars)CarSelection(row,false);CarSelection(d.cars.back(),true);d.driverApplied=true;
  }
  bytes=0;for(const auto* rows:{&d.houses,&d.cars})for(const auto& row:*rows){const auto& s=std::get<std::string>(row.data);Need(s.size()<=MaxRows*MaxRowBytes-bytes,Code::Limit);bytes+=s.size();}
  return {Code::Applied,std::move(d)};
 }catch(const Failure& f){return {f.code,{}};}catch(...){return {Code::InvalidRows,{}};}
}
const char* Name(Code c)noexcept{switch(c){
#define C(n) case Code::n:return #n
 C(Applied);C(InvalidSelection);C(UnsupportedSharedCompany);C(MissingPriceDependency);C(InvalidPriceDependency);C(InvalidRows);C(Limit);
#undef C
 }return "InvalidRows";}
}
