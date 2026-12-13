#include "private-asset-opening.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
namespace a=stonks::assetopening;namespace h=stonks::hostopening;
namespace {
unsigned checks=0;void Check(bool b,const char* s){++checks;if(!b)throw std::runtime_error(s);}
std::string Row(unsigned n){std::string out="_";for(unsigned i=1;i<n;++i){out+="raw"+std::to_string(i);out+='_';}return out;}
std::vector<std::string> Tokens(const h::Value& v){const auto& s=std::get<std::string>(v.data);std::vector<std::string> out;std::size_t start=0;for(;;){auto p=s.find('_',start);out.push_back(s.substr(start,p==s.npos?s.npos:p-start));if(p==s.npos)break;start=p+1;}return out;}
a::Input Base(){a::Input in;
 // Actual constructor shapes, including the empty house field6. Source
 // values here are deterministic fixtures, not runtime captures or grants.
 in.houses={h::Value{std::string("_0_0_1_9_spraparto__4_8_8_4000000_0_1_0_0_0_0.5_")},h::Value{Row(17)}};
 in.cars={h::Value{std::string("_0_1_Noname_sprcarnorm2_0_35_1_0.7_341111_0_0__")},h::Value{Row(13)}};
 in.richParentsHouseValue=a::PriceDependency{h::Value{std::int32_t(123456)},"123456"};return in;}
a::Result Apply(const a::Input& in,std::initializer_list<const char*> ids){std::vector<std::string> selected;for(auto id:ids)selected.emplace_back(id);return a::Apply(in,selected);}
}
int main(){try{
 auto base=Base();const auto originalHouses=base.houses,originalCars=base.cars;
 auto unchanged=Apply(base,{"bookworm"});Check(unchanged.code==a::Code::Applied&&unchanged.draft.has_value(),"unrelated known selection leaves private assets exact");
 Check(unchanged.draft->houses==base.houses&&unchanged.draft->cars==base.cars,"all exact source field bytes preserved");
 Check(unchanged.draft->nativeDerivedCachesPending&&!unchanged.draft->wholeActorReady&&!unchanged.draft->spendable,"recipe never grants actor/caches/readiness");
 auto rich=Apply(base,{"rich_parents"});Check(rich.code==a::Code::Applied&&rich.draft->richParentsApplied,"rich parents applies");auto before=Tokens(base.houses.front()),after=Tokens(rich.draft->houses.front());
 for(unsigned i=0;i<after.size();++i){std::string expected=before[i];switch(i){case 2:expected="1";break;case 3:expected="2";break;case 4:expected="18";break;case 7:expected="40";break;case 8:expected="15";break;case 9:expected="123456";break;default:break;}Check(after[i]==expected,"only six proved house fields edited");}
 Check(std::get<std::string>(rich.draft->houses.front().data)=="_0_1_2_18_spraparto__40_15_123456_4000000_0_1_0_0_0_0.5_","native framed house preserves the empty field and independent field10");
 Check(rich.draft->houses[1]==base.houses[1]&&rich.draft->cars==base.cars,"other inventory occurrences stay owned");
 Check(rich.draft->houseOrigins[0].baseOrdinal==0&&!rich.draft->houseOrigins[0].driverAdded,"house source identity provenance retained");
 auto homeless=Apply(base,{"homeless"});Check(homeless.code==a::Code::Applied&&homeless.draft->houses.size()==1&&homeless.draft->houses[0]==base.houses[1],"homeless removes first owned occurrence only");
 Check(homeless.draft->houseOrigins[0].baseOrdinal==1&&homeless.draft->cars==base.cars,"remaining source ordinal is not renumbered into an identity");
 auto driver=Apply(base,{"driver"});Check(driver.code==a::Code::Applied&&driver.draft->cars.size()==3&&driver.draft->driverApplied,"driver adds exactly one row");
 for(unsigned i=0;i<2;++i){auto f=Tokens(driver.draft->cars[i]),old=Tokens(base.cars[i]);for(unsigned j=0;j<f.size();++j)Check(f[j]==(j==11?std::string(49,' ')+"0.0000000000":old[j]),"old car ownership and other raw fields retained");Check(driver.draft->carOrigins[i].baseOrdinal==i,"old car source remains exact");}
 auto added=Tokens(driver.draft->cars.back());Check(added.size()==14&&added.front().empty()&&added.back().empty(),"native driver row exact boundaries");
 Check(added[3]=="Noname"&&added[4]=="sprcarnorm2"&&added[6]=="35"&&added[8]=="0.7"&&added[9]=="341111", "native literal fields not guessed catalog/model lookup");
 Check(added[11]==std::string(49,' ')+"1.0000000000"&&added[12].empty(),"only new car selected");
 Check(added.front().empty()&&added.back().empty()&&std::get<std::string>(driver.draft->cars.back().data).ends_with("__"),"first edit normalizes the native Driver literal to twelve data slots with framing");
 Check(!driver.draft->carOrigins.back().baseOrdinal&&driver.draft->carOrigins.back().driverAdded,"new occurrence distinct from all base rows; no invented durable ID");
 auto combined=Apply(base,{"driver","homeless","rich_parents"});Check(combined.code==a::Code::Applied&&combined.draft->houses==homeless.draft->houses&&combined.draft->cars==driver.draft->cars,"native order rich parents then homeless then driver independent of submitted order");
 Check(base.houses==originalHouses&&base.cars==originalCars,"input trees never mutated");
 auto again=Apply(base,{"driver"});Check(again.draft->cars==driver.draft->cars&&again.draft->carOrigins==driver.draft->carOrigins,"pure retry produces exact same DATA without RNG/grant");
 Check(Apply(base,{"ceo"}).code==a::Code::UnsupportedSharedCompany,"CEO not manufactured as ordinary private asset grant");
 Check(Apply(base,{}).code==a::Code::InvalidSelection&&Apply(base,{"driver","driver"}).code==a::Code::InvalidSelection&&Apply(base,{"invented"}).code==a::Code::InvalidSelection,"invalid selection no draft");
 auto missing=base;missing.richParentsHouseValue.reset();Check(Apply(missing,{"rich_parents"}).code==a::Code::MissingPriceDependency,"actual world price required only for relevant branch");Check(Apply(missing,{"driver"}).code==a::Code::Applied,"driver does not require unrelated price");
 for(const h::Value bad:{h::Value{true},h::Value{std::string("123456")},h::Value{std::numeric_limits<double>::infinity()},h::Value{std::numeric_limits<std::int64_t>::max()}}){auto in=base;in.richParentsHouseValue->numeric=bad;Check(Apply(in,{"rich_parents"}).code==a::Code::InvalidPriceDependency,"wrong/nonfinite/imprecise price rejected");}
 for(const std::string text:{"123455","123456_0","123456x","NaN"," 123456","","1e9999"}){auto in=base;in.richParentsHouseValue->nativeText=text;Check(Apply(in,{"rich_parents"}).code==a::Code::InvalidPriceDependency,"token mismatch/unsupported encoding rejected, no coercion");}
 for(const auto bad:{h::Value{std::int32_t(0)},h::Value{std::string("too_few")},h::Value{std::string("\xc0\xaf",2)},h::Value{std::string("nul\0row",7)}}){auto in=base;in.cars[0]=bad;auto result=Apply(in,{"driver"});Check(result.code==a::Code::InvalidRows&&!result.draft,"invalid rows fail atomically");}
 for(bool house:{false,true})for(bool leading:{false,true}){auto in=base;auto& row=house?in.houses.front():in.cars.front();auto& text=std::get<std::string>(row.data);if(leading)text.erase(text.begin());else while(text.ends_with('_'))text.pop_back();const auto actual=Apply(in,house?std::initializer_list<const char*>{"rich_parents"}:std::initializer_list<const char*>{"driver"});Check(actual.code==a::Code::InvalidRows&&!actual.draft,"missing native framing cannot pass as an exact private asset recipe");}
 auto limit=base;limit.cars=h::Value::Array(a::MaxRows,h::Value{Row(13)});Check(Apply(limit,{"driver"}).code==a::Code::Limit,"new car cannot truncate a full bounded inventory");
 auto absent=base;absent.houses.clear();Check(Apply(absent,{"rich_parents"}).code==a::Code::InvalidRows&&Apply(absent,{"homeless"}).code==a::Code::InvalidRows,"missing first house not fabricated");
 auto empty=base;empty.cars.clear();Check(Apply(empty,{"driver"}).draft->cars.size()==1,"empty owned car list supports actual native append");
 std::cout<<"PASS "<<checks<<" private asset detached recipe checks; no native calls, grants or Ready\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
