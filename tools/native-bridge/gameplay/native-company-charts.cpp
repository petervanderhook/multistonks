#include "native-company-charts.hpp"
#include "native-stock-split.hpp"
#include <algorithm>
#include <cmath>

namespace stonks::companycharts {
namespace {
using namespace YYTK;
void Need(bool v){if(!v)throw 1;}
double Number(const RValue& v){Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);const auto n=v.ToDouble();Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(clientworld::MaxExact));return n;}
RValue Member(YYTKInterface& e,const RValue& self,const char* key){Need(e.CallBuiltin("variable_instance_exists",{self,RValue(key)}).ToBoolean());return e.CallBuiltin("variable_instance_get",{self,RValue(key)});}
RValue Control(YYTKInterface& e,std::int64_t id,const clientworld::Clock& clock){
 Need(id>=0&&id<=INT32_MAX);const auto object=e.CallBuiltin("asset_get_index",{RValue("o_control")});Need(Number(e.CallBuiltin("instance_number",{object}))==1);auto self=e.CallBuiltin("instance_find",{object,RValue(0)});Need(e.CallBuiltin("instance_exists",{self}).ToBoolean()&&Member(e,self,"id").ToInt64()==id&&Number(Member(e,self,"onlyload"))<0&&Number(Member(e,self,"mydatetime"))==clock.nativeDateTime);return self;
}
void Map(YYTKInterface& e,const RValue& value){Need(e.CallBuiltin("ds_exists",{value,RValue(1.0)}).ToBoolean());}
RValue Field(YYTKInterface& e,const RValue& map,const char* key){Map(e,map);Need(e.CallBuiltin("ds_map_exists",{map,RValue(key)}).ToBoolean());return e.CallBuiltin("ds_map_find_value",{map,RValue(key)});}
void List(YYTKInterface& e,const RValue& value,unsigned size){Need(e.CallBuiltin("ds_exists",{value,RValue(2.0)}).ToBoolean()&&Number(e.CallBuiltin("ds_list_size",{value}))==size);}
RValue Point(YYTKInterface& e,const RValue& list,unsigned index){auto value=e.CallBuiltin("ds_list_find_value",{list,RValue(double(index))});Need(Number(value)>=0);return value;}
struct NativeSeries {RValue map,data,day;};
NativeSeries SeriesAt(YYTKInterface& e,const RValue& chart,const RValue& series,unsigned i){
 auto map=e.CallBuiltin("ds_list_find_value",{series,RValue(double(i))});Map(e,map);Need(Field(e,map,"parent").ToInt64()==chart.ToInt64());auto data=Field(e,map,"data"),day=Field(e,map,"day");List(e,data,Samples);const auto anchor=Number(day);Need(anchor>=-1&&anchor<=4000000&&std::floor(anchor)==anchor);return {map,data,day};
}
RValue Prices(YYTKInterface& e){
 const auto name=RValue("commodity_price");
 Need(e.CallBuiltin("variable_global_exists",{name}).ToBoolean());
 auto prices=e.CallBuiltin("variable_global_get",{name});
 std::size_t size=0;
 Need(prices.m_Kind==VALUE_ARRAY&&Aurie::AurieSuccess(e.GetArraySize(prices,size))&&size==CommodityCount);
 return prices;
}
RValue& Price(YYTKInterface& e,RValue& prices,unsigned index){
 RValue* cell=nullptr;
 Need(index<CommodityCount&&Aurie::AurieSuccess(e.GetArrayEntry(prices,index,cell))&&cell);
 return *cell;
}
RValue Global(YYTKInterface& e,const char* name){
 const auto key=RValue(name);
 Need(e.CallBuiltin("variable_global_exists",{key}).ToBoolean());
 return e.CallBuiltin("variable_global_get",{key});
}
unsigned Counter(const RValue& v){
 const double value=Number(v);
 Need(value>=0&&value<=4000000&&value==std::floor(value));
 return static_cast<unsigned>(value);
}
unsigned Counter(YYTKInterface& e,const char* name){return Counter(Global(e,name));}
template<class Visit>
void VisitIndexWeek(YYTKInterface& e,double today,Visit visit){
 const RValue key("newspaper");
 if(!e.CallBuiltin("variable_global_exists",{key}).ToBoolean())return;
 const auto paper=e.CallBuiltin("variable_global_get",{key});
 auto has=[&](const RValue& entry,const char* field){
  return e.CallBuiltin("variable_struct_exists",{entry,RValue(field)}).ToBoolean();
 };
 auto read=[&](const RValue& entry,const char* field){
  return e.CallBuiltin("variable_struct_get",{entry,RValue(field)});
 };
 if(!e.CallBuiltin("is_struct",{paper}).ToBoolean()||!has(paper,"daily"))return;
 auto daily=read(paper,"daily");
 std::size_t size=0;
 if(daily.m_Kind!=VALUE_ARRAY)return;
 Need(Aurie::AurieSuccess(e.GetArraySize(daily,size)));
 for(std::size_t i=size>8?size-8:0;i<size;++i){
  RValue* entry=nullptr;
  Need(Aurie::AurieSuccess(e.GetArrayEntry(daily,i,entry))&&entry);
  if(!e.CallBuiltin("is_struct",{*entry}).ToBoolean()||!has(*entry,"d")||!has(*entry,"lvl"))continue;
  const auto age=IndexAge(today,Number(read(*entry,"d")));
  if(age)visit(*entry,*age,read(*entry,"lvl"));
 }
}
RValue& ProfileCell(YYTKInterface& e,RValue& column,unsigned slot){
 std::size_t size=0;
 RValue* cell=nullptr;
 Need(column.m_Kind==VALUE_ARRAY&&Aurie::AurieSuccess(e.GetArraySize(column,size))
      &&slot<size&&size<=clientworld::MaxCompanies&&Aurie::AurieSuccess(e.GetArrayEntry(column,slot,cell))&&cell);
 return *cell;
}
// Read only public prices. The journal, player reports and other private
// members of the newspaper never enter the snapshot. Skip unmatched names
// on either side of a liquidation or slot reuse.
template<class Visit>
void VisitPaperPrices(YYTKInterface& e,const RValue& entry,const clientworld::Snapshot& world,Visit visit){
 auto prices=e.CallBuiltin("variable_struct_get",{entry,RValue("p")});
 auto names=e.CallBuiltin("variable_struct_get",{entry,RValue("n")});
 if(prices.m_Kind!=VALUE_ARRAY||names.m_Kind!=VALUE_ARRAY)return;
 std::size_t count=0,n=0;
 Need(Aurie::AurieSuccess(e.GetArraySize(prices,count))&&Aurie::AurieSuccess(e.GetArraySize(names,n)));
 if(!count||count!=n||count>clientworld::MaxCompanies)return;
 for(unsigned i=0;i<count&&i<world.companies.size();++i){
  const auto& name=ProfileCell(e,names,i);
  const auto& issuer=world.companies[i];
  if(!issuer.generation||issuer.name.empty()||name.m_Kind!=VALUE_STRING||name.ToString()!=issuer.name)continue;
  const auto& cell=ProfileCell(e,prices,i);
  if(cell.m_Kind!=VALUE_REAL&&cell.m_Kind!=VALUE_INT32&&cell.m_Kind!=VALUE_INT64)continue;
  const auto price=Number(cell);
  if(price>=0)visit(prices,static_cast<unsigned>(count),i,price);
 }
}
constexpr const char* DepositOffers[]{"procent_deposit_0","procent_deposit_1","procent_deposit_2"};
// Fixed public columns only. Neither keys nor target indices come from a
// peer. Each row follows its validated slot and generation in the world.
struct ResultColumn {const char* name;double IssuerResults::*field;};
constexpr ResultColumn ResultColumns[]{
 {"company_profit",&IssuerResults::profit},
 {"company_profit_effect",&IssuerResults::profitEffect},
 {"company_hype",&IssuerResults::hype},
 {"company_hype_effect",&IssuerResults::hypeEffect},
 {"company_daily_dohod",&IssuerResults::dailyEarnings}
};
enum class Target {List,Map,Commodity,PublicGlobal,DepositOffer,IssuerColumn,StructField};
struct Write {Target kind;RValue target,key,before,after;};
RValue& ProfileTarget(YYTKInterface& e,const Write& w,RValue& column){
 column=e.CallBuiltin("variable_global_get",{w.target});
 return ProfileCell(e,column,Counter(w.key));
}
RValue Get(YYTKInterface& e,const Write& w){
 if(w.kind==Target::StructField)return e.CallBuiltin("variable_struct_get",{w.target,w.key});
 if(w.kind==Target::IssuerColumn){
  RValue column;
  return ProfileTarget(e,w,column);
 }
 if(w.kind==Target::PublicGlobal)return e.CallBuiltin("variable_global_get",{w.key});
 if(w.kind==Target::DepositOffer)return e.CallBuiltin("variable_instance_get",{w.target,w.key});
 if(w.kind==Target::Commodity){
  auto prices=Prices(e);
  return Price(e,prices,static_cast<unsigned>(w.key.ToInt64()));
 }
 return e.CallBuiltin(w.kind==Target::Map?"ds_map_find_value":"ds_list_find_value",{w.target,w.key});
}
void Set(YYTKInterface& e,const Write& w,bool restore){
 const auto& value=restore?w.before:w.after;
 if(w.kind==Target::StructField){
  e.CallBuiltin("variable_struct_set",{w.target,w.key,value});
 }else if(w.kind==Target::IssuerColumn){
  RValue column;
  ProfileTarget(e,w,column)=value;
 }else if(w.kind==Target::PublicGlobal){
  e.CallBuiltin("variable_global_set",{w.key,value});
 }else if(w.kind==Target::DepositOffer){
  e.CallBuiltin("variable_instance_set",{w.target,w.key,value});
 }else if(w.kind==Target::Commodity){
  auto prices=Prices(e);
  Price(e,prices,static_cast<unsigned>(w.key.ToInt64()))=value;
 }else{
  e.CallBuiltin(w.kind==Target::Map?"ds_map_replace":"ds_list_replace",{w.target,w.key,value});
 }
}
RValue ReportField(YYTKInterface& e,const RValue& record,const char* key){
 Need(e.CallBuiltin("is_struct",{record}).ToBoolean());
 return e.CallBuiltin("variable_struct_get",{record,RValue(key)});
}
RValue& ReportAt(YYTKInterface& e,RValue& list,unsigned index){
 RValue* cell=nullptr;
 Need(Aurie::AurieSuccess(e.GetArrayEntry(list,index,cell))&&cell);
 return *cell;
}
// The paper also contains personal outcomes. Inspect only today's typed
// market rows. Never serialize a native struct, free text or variable map.
MarketFeed ReadHeadlines(YYTKInterface& e,const clientworld::Snapshot& world,const std::vector<PaperPrices>& closes)noexcept{try{
 const auto paper=Global(e,"newspaper");
 auto journal=ReportField(e,paper,"journal");
 std::size_t size=0;
 Need(journal.m_Kind==VALUE_ARRAY&&Aurie::AurieSuccess(e.GetArraySize(journal,size)));
 MarketFeed feed;
 const auto today=std::floor(world.clock.nativeDateTime);
 for(std::size_t offset=0;offset<size;++offset){
  if(offset>=64)return {};
  const auto& row=ReportAt(e,journal,static_cast<unsigned>(size-offset-1));
  const auto day=std::floor(Number(ReportField(e,row,"d")));
  if(day<today)break;
  if(day!=today)continue;
  const auto code=ReportField(e,row,"i");
  if(code.m_Kind==VALUE_STRING)continue;
  const double value=Number(code);
  if(value<0||value>65535||std::floor(value)!=value)continue;
  const unsigned id=static_cast<unsigned>(value);
  const auto topic=PublicTopic(id);
  if(topic==Topic::Local||Number(ReportField(e,row,"t"))!=HeadlineTitle(id))continue;
  const double company=Number(ReportField(e,row,"c"));
  unsigned subject=0,factor=0;
  if(topic==Topic::Company||topic==Topic::Split){
   if(company<0||company>=world.companies.size()||std::floor(company)!=company)continue;
   subject=static_cast<unsigned>(company);
   const auto& issuer=world.companies[subject];
   if(topic==Topic::Split){
    const auto split=gameplay::NativeSplit(e,subject,issuer.name,today);
    if(!split||split->id!=id)continue;
    factor=split->factor;
   }
   if(!PriceSupportsHeadline(id,issuer,closes[subject]))continue;
   const auto name=ReportField(e,ReportField(e,row,"v"),factor?"companyname":id==88?"scandal":"companynm");
   if(!issuer.generation||issuer.name.empty()||name.m_Kind!=VALUE_STRING||name.ToString()!=issuer.name)continue;
  }else{
   if(company!=-1)continue;
   if(topic==Topic::Sector){
    subject=Counter(ReportField(e,ReportField(e,row,"v"),"sector_f"));
    if(subject>=8)continue;
   }
  }
  if(feed.items.size()==MarketFeed::Limit)return {};
  feed.items.push_back({id,subject,factor});
 }
 std::reverse(feed.items.begin(),feed.items.end());
 feed.ready=true;
 return feed;
 }catch(...){return {};}}
void ReadRow(YYTKInterface& e,const RValue& record,MonthReport& r){
 auto field=[&](const char* key){return ReportField(e,record,key);};
 r={Counter(field("year")),Counter(field("month")),Number(field("price")),Number(field("stock_value")),
    Number(field("share_count")),Number(field("net_profit"))};
}
void ReadRow(YYTKInterface& e,const RValue& record,YearReport& r){
 auto field=[&](const char* key){return ReportField(e,record,key);};
 r={Counter(field("year")),Number(field("total_profit")),Number(field("yoy_growth")),Number(field("gross_income"))};
}
template<class Slice>
void ReadSlice(YYTKInterface& e,const RValue& info,const char* name,Slice& slice,bool selected,std::uint64_t round){
 auto array=ReportField(e,info,name);
 std::size_t size=0;
 Need(array.m_Kind==VALUE_ARRAY&&Aurie::AurieSuccess(e.GetArraySize(array,size))&&size<=Slice::Max);
 slice.count=static_cast<unsigned>(size);
 if(!size)return;
 auto add=[&](unsigned index){ReadRow(e,ReportAt(e,array,index),slice.rows.emplace_back());};
 if(selected&&size>1){
  const unsigned pages=(slice.count-2)/Slice::Width+1;
  slice.offset=static_cast<unsigned>(round%pages)*Slice::Width;
  for(unsigned i=slice.offset;i<std::min(slice.count-1,slice.offset+Slice::Width);++i)add(i);
 }
 add(slice.count-1);
}
void FillRow(YYTKInterface& e,const RValue& record,const MonthReport& row){
 auto put=[&](const char* key,double value){e.CallBuiltin("variable_struct_set",{record,RValue(key),RValue(value)});};
 put("year",row.year);put("month",row.month);put("price",row.price);put("stock_value",row.stockValue);
 put("share_count",row.shareCount);put("net_profit",row.netProfit);
}
void FillRow(YYTKInterface& e,const RValue& record,const YearReport& row){
 auto put=[&](const char* key,double value){e.CallBuiltin("variable_struct_set",{record,RValue(key),RValue(value)});};
 put("year",row.year);put("total_profit",row.totalProfit);put("yoy_growth",row.growth);put("gross_income",row.grossIncome);
}
// Build a replacement away from the live object. Only attach it through the
// same preflight, readback and rollback as the corresponding market prices.
template<class Row>
void PlanReports(YYTKInterface& e,const RValue& info,const char* name,const ReportHistory<Row>& history,
                 bool checkOlder,std::vector<Write>& plan){
 if(!history.complete)return;
 auto before=ReportField(e,info,name);
 std::size_t size=0;
 Need(before.m_Kind==VALUE_ARRAY&&Aurie::AurieSuccess(e.GetArraySize(before,size)));
 const auto& rows=history.entries;
 bool same=size==rows.size();
 for(unsigned i=0;same&&i<size;++i){
  if(!checkOlder&&i+1<size)continue;
  Row row;ReadRow(e,ReportAt(e,before,i),row);
  same=row==*rows[i];
 }
 if(same)return;
 auto after=e.CallBuiltin("array_create",{RValue(static_cast<double>(rows.size()))});
 Need(after.m_Kind==VALUE_ARRAY&&Aurie::AurieSuccess(e.GetArraySize(after,size))&&size==rows.size());
 const auto& runner=e.GetRunnerInterface();Need(runner.StructCreate!=nullptr);
 for(unsigned i=0;i<size;++i){
  RValue entry;runner.StructCreate(&entry);Need(entry.m_Kind==VALUE_OBJECT&&entry.m_Pointer);
  FillRow(e,entry,*rows[i]);
  ReportAt(e,after,i)=entry;
  Row check;ReadRow(e,ReportAt(e,after,i),check);Need(check==*rows[i]);
 }
 plan.push_back({Target::StructField,info,RValue(name),before,after});
}
bool Equal(const RValue& a,const RValue& b){
 if(a.m_Kind==VALUE_ARRAY||b.m_Kind==VALUE_ARRAY)return a.m_Kind==b.m_Kind&&a.m_Pointer==b.m_Pointer;
 if(a.m_Kind==VALUE_BOOL||b.m_Kind==VALUE_BOOL)return a.m_Kind==b.m_Kind&&a.ToBoolean()==b.ToBoolean();return Number(a)==Number(b);}
}
std::optional<Frame> Read(YYTKInterface& e,DWORD engineThread,std::int64_t controller,const clientworld::Snapshot& world,std::uint64_t ordinal,const char*& stage)noexcept{try{
 stage="controller";
 Need(engineThread&&engineThread==GetCurrentThreadId()&&clientworld::Validate(world));auto self=Control(e,controller,world.clock);
 Frame f;f.world=world;
 const auto count=static_cast<unsigned>(world.companies.size());
 const auto selected=static_cast<unsigned>((ordinal/Pages)%(count+CommodityCount));
 f.page.slot=selected<count?selected:CommodityBase+selected-count;
 f.page.offset=static_cast<unsigned>(ordinal%Pages)*PageSamples;
 auto capture=[&](const char* name,unsigned capacity,unsigned limit,unsigned base){
  auto chart=Member(e,self,name),series=Field(e,chart,"series");List(e,series,capacity);
  for(unsigned i=0;i<limit;++i){
   auto native=SeriesAt(e,chart,series,i);
   Series s;s.slot=base+i;s.generation=base?1:world.companies[i].generation;s.day=Number(native.day);
   for(unsigned k=0;k<2;++k)s.tail[k]=Number(Point(e,native.data,Samples-2+k));
   f.series.push_back(s);
   if(s.slot==f.page.slot)for(unsigned k=f.page.offset;k<std::min(Samples,f.page.offset+PageSamples);++k)
    f.page.values.push_back(Number(Point(e,native.data,k)));
  }
 };
 stage="company_history";capture("chartCompany",clientworld::MaxCompanies,count,0);
 stage="commodity_history";capture("chartCommodity",CommodityCount,CommodityCount,CommodityBase);
 stage="commodity_prices";
 auto prices=Prices(e);
 for(unsigned i=0;i<CommodityCount;++i)f.prices[i]=Number(Price(e,prices,i));
 stage="exchange_rate";f.yenPerDollar=Number(Global(e,"kurs"));
 stage="market_index";
 auto& m=f.market.emplace();
 m.nikkei=Number(Global(e,"nikkei"));
 m.averagePrice=Number(Global(e,"nikkei_price"));
 m.members=Counter(e,"nikkei_number");
 m.level=Number(Global(e,"mikkei_level"));
 m.divisor=Number(Global(e,"mikkei_divisor"));
 stage="index_history";
 auto& levels=m.dailyIndex.emplace();
 auto& paper=m.paper.emplace(count);
 VisitIndexWeek(e,world.clock.nativeDateTime,[&](const RValue& entry,unsigned age,const RValue& level){
  levels[age]=Number(level);
  VisitPaperPrices(e,entry,world,[&](RValue&,unsigned,unsigned slot,double price){
   paper[slot].prices[age]=price;
  });
 });
 m.news=ReadHeadlines(e,world,paper);
 auto& inputs=m.inputs.emplace();
 VisitMarketColumns(inputs,[&](const char* name,auto& values){
  stage=name;
  auto column=Global(e,name);
  std::size_t size=0;
  Need(column.m_Kind==VALUE_ARRAY&&Aurie::AurieSuccess(e.GetArraySize(column,size))&&size==values.size());
  for(unsigned i=0;i<size;++i)values[i]=Number(ProfileCell(e,column,i));
 });
 VisitCpi(inputs,[&](const char* name,double& value){stage=name;value=Number(Global(e,name));});
 stage="issuer_profiles";
 auto sectors=Global(e,"company_field"),years=Global(e,"company_since");
 m.profiles.reserve(count);
 for(unsigned i=0;i<count;++i)
  m.profiles.push_back({Counter(ProfileCell(e,sectors,i)),Counter(ProfileCell(e,years,i))});
 auto& results=m.results.emplace(count);
 for(const auto& spec:ResultColumns){
  stage=spec.name;
  auto column=Global(e,spec.name);
  for(unsigned i=0;i<count;++i)results[i].*spec.field=Number(ProfileCell(e,column,i));
 }
 stage="company_reports";
 auto info=Global(e,"company_info");
 auto& reports=m.reports.emplace();
 reports.slot=static_cast<unsigned>(ordinal%count);
 for(unsigned i=0;i<count;++i){
  auto& pair=reports.issuers.emplace_back();
  const auto& issuer=ProfileCell(e,info,i);
  ReadSlice(e,issuer,"monthly_history",pair.months,i==reports.slot,ordinal/count);
  ReadSlice(e,issuer,"yearly_history",pair.years,i==reports.slot,ordinal/count);
 }
 stage="bank_rates";
 f.bank.base=Number(Global(e,"bank_rate_base"));
 f.bank.rate=Number(Global(e,"bankprocent"));
 f.bank.bondIndex=Number(Global(e,"bonds_mkt_ema"));
 f.bank.days=Counter(e,"bank_rate_days_counter");
 f.bank.nextReview=Counter(e,"bank_rate_next_review");
 stage="deposit_offers";
 for(unsigned i=0;i<f.bank.depositFactors.size();++i)
  f.bank.depositFactors[i]=Number(Member(e,self,DepositOffers[i]));
 stage="validation";Control(e,controller,world.clock);Need(Valid(f));stage="encoding";return f;
 }catch(...){return {};}}
bool NativeMirror::Apply(YYTKInterface& e,std::int64_t controller,const Frame& f,const clientworld::Clock& guestClock)noexcept{
 std::vector<Write> plan;std::size_t attempted=0;try{
 stage_="data";Need(thread_&&thread_==GetCurrentThreadId()&&!faulted_&&assembler_.Merge(f));
 // Merge validates the frame. If preflight fails after a page is merged,
 // force a full repair on retry. Incomplete and absent slots stay unset.
 const auto previous=installed_;installed_={};
 stage_="controller";auto self=Control(e,controller,guestClock);
 auto nextInstalled=installed_;
 const auto count=static_cast<unsigned>(f.world.companies.size());
 // ApplyHost installed the engine-verified guest clock. The authenticated
 // chart frame still carries the original host timestamp and anchors.
 const double today=std::floor(guestClock.nativeDate);
 auto prepare=[&](const char* name,unsigned capacity,unsigned base){
 auto chart=Member(e,self,name),series=Field(e,chart,"series");List(e,series,capacity);
 bool changed=false;
 // Character creation can seed more companies than the shared world has.
 // Clear only unlisted slots, including a guest's temporary daily listing.
 // Keep all writes in the same readback/rollback plan as live prices.
 if(!base)VisitVacantCharts(count,VacantLimit(count,previousCount_,today!=previousDay_),[&](unsigned slot){
  const auto native=SeriesAt(e,chart,series,slot);
  for(unsigned i=0;i<Samples;++i){
   const auto before=Point(e,native.data,i);
   if(Number(before)==0)continue;
   plan.push_back({Target::List,native.data,RValue(double(i)),before,RValue(0.0)});
   changed=true;
  }
 });
 for(const auto& s:f.series){
  if(s.slot<base||s.slot>=base+capacity)continue;
  const auto& history=assembler_.Get(s.slot);if(!history.Complete())continue;
  auto native=SeriesAt(e,chart,series,s.slot-base);const auto day=Number(native.day);
  // A replacement issuer can reuse a slot on the same day. Install its own
  // complete history before switching to incremental page and tail repairs.
  const auto localDay=LocalSeriesDay(history.day,f.world.clock,guestClock);
  Need(localDay>=-1&&localDay<=4000000);
  const bool full=previous[s.slot]!=s.generation||day!=localDay;
  VisitRepairSamples(full,s.slot,f.page,[&](unsigned i){
   auto before=Point(e,native.data,i);
   if(Number(before)!=history.values[i]){
    plan.push_back({Target::List,native.data,RValue(double(i)),before,RValue(history.values[i])});
    changed=true;
   }
  });
  if(day!=localDay){plan.push_back({Target::Map,native.map,RValue("day"),native.day,RValue(localDay)});changed=true;}nextInstalled[s.slot]=s.generation;}
 if(changed){auto dirty=Field(e,chart,"dirty");Need(dirty.m_Kind==VALUE_BOOL);if(!dirty.ToBoolean())plan.push_back({Target::Map,chart,RValue("dirty"),dirty,RValue(true)});}
 };
 stage_="history_preflight";prepare("chartCompany",clientworld::MaxCompanies,0);
 stage_="commodity_history";prepare("chartCommodity",CommodityCount,CommodityBase);
 stage_="commodity_price";auto prices=Prices(e);
 for(unsigned i=0;i<CommodityCount;++i){
  const auto before=Price(e,prices,i);
  if(Number(before)!=f.prices[i])
   plan.push_back({Target::Commodity,{},RValue(double(i)),before,RValue(f.prices[i])});
 }
 stage_="exchange_rate";
 // Only fixed public fields are writable. In particular, bankprocentvzyal
 // and deposit_rate belong to previously accepted private contracts.
 auto quote=[&](const char* name,double value){
  const auto before=Global(e,name);
  if(Number(before)!=value)
   plan.push_back({Target::PublicGlobal,{},RValue(name),before,RValue(value)});
 };
 quote("kurs",f.yenPerDollar);
 if(f.market){
  stage_="market_index";
  const auto& m=*f.market;
  quote("nikkei",m.nikkei);
  quote("nikkei_price",m.averagePrice);
  quote("nikkei_number",m.members);
  quote("mikkei_level",m.level);
  quote("mikkei_divisor",m.divisor);
  stage_="index_history";
  if(m.dailyIndex)VisitIndexWeek(e,guestClock.nativeDateTime,[&](const RValue& entry,unsigned age,const RValue& before){
   const double value=(*m.dailyIndex)[age];
   if(value>0&&Number(before)!=value)
    plan.push_back({Target::StructField,entry,RValue("lvl"),before,RValue(value)});
   if(!m.paper)return;
   // Build a detached copy only on a mismatch. Commit it alongside lvl
   // through the existing transactional preflight, readback and rollback.
   std::optional<RValue> replacement;
   VisitPaperPrices(e,entry,f.world,[&](RValue& prices,unsigned size,unsigned slot,double current){
    const double price=(*m.paper)[slot].prices[age];
    if(price<0||price==current)return;
    if(!replacement){
     replacement=e.CallBuiltin("array_create",{RValue(double(size)),RValue(0.0)});
     for(unsigned j=0;j<size;++j)ProfileCell(e,*replacement,j)=ProfileCell(e,prices,j);
    }
    ProfileCell(e,*replacement,slot)=RValue(price);
    Need(Number(ProfileCell(e,*replacement,slot))==price);
   });
   if(replacement){
    const auto original=e.CallBuiltin("variable_struct_get",{entry,RValue("p")});
    plan.push_back({Target::StructField,entry,RValue("p"),original,*replacement});
   }
  });
  if(m.inputs){
   VisitMarketColumns(*m.inputs,[&](const char* name,const auto& values){
    stage_=name;
    auto column=Global(e,name);
    std::size_t size=0;
    Need(column.m_Kind==VALUE_ARRAY&&Aurie::AurieSuccess(e.GetArraySize(column,size))&&size==values.size());
    for(unsigned i=0;i<size;++i){
     const auto& before=ProfileCell(e,column,i);
     if(Number(before)!=values[i])
      plan.push_back({Target::IssuerColumn,RValue(name),RValue(double(i)),before,RValue(values[i])});
    }
   });
   stage_="cpi";VisitCpi(*m.inputs,quote);
  }
  stage_="issuer_profiles";
  const auto updateColumn=[&](const char* name,auto read){
   auto column=Global(e,name);
   for(unsigned i=0;i<count;++i){
    const auto& before=ProfileCell(e,column,i);
    const double value=read(i);
    if(Number(before)!=value)
     plan.push_back({Target::IssuerColumn,RValue(name),RValue(double(i)),before,RValue(value)});
   }
  };
  updateColumn("company_field",[&](unsigned i){return m.profiles[i].sector;});
  updateColumn("company_since",[&](unsigned i){return m.profiles[i].founded;});
  if(m.results)for(const auto& spec:ResultColumns){
   stage_=spec.name;
   updateColumn(spec.name,[&](unsigned i){return (*m.results)[i].*spec.field;});
  }
  if(m.reports){
   stage_="company_reports";
   auto info=Global(e,"company_info");
   for(unsigned i=0;i<count;++i){
    const auto& issuer=ProfileCell(e,info,i);
    const auto& history=assembler_.ReportsAt(i);
    const bool older=i==m.reports->slot||!previous[i]||*previous[i]!=history.generation;
    PlanReports(e,issuer,"monthly_history",history.months,older,plan);
    PlanReports(e,issuer,"yearly_history",history.years,older,plan);
   }
  }
 }
 stage_="bank_rates";
 quote("bank_rate_base",f.bank.base);
 quote("bankprocent",f.bank.rate);
 quote("bonds_mkt_ema",f.bank.bondIndex);
 quote("bank_rate_days_counter",f.bank.days);
 quote("bank_rate_next_review",f.bank.nextReview);
 stage_="deposit_offers";
 for(unsigned i=0;i<f.bank.depositFactors.size();++i){
  const auto before=Member(e,self,DepositOffers[i]);
  if(Number(before)!=f.bank.depositFactors[i])
   plan.push_back({Target::DepositOffer,self,RValue(DepositOffers[i]),before,RValue(f.bank.depositFactors[i])});
 }
 stage_="target_preflight";Control(e,controller,guestClock);for(const auto& w:plan)Need(Equal(Get(e,w),w.before));
 stage_="write";for(const auto& w:plan){++attempted;Set(e,w,false);}stage_="readback";for(const auto& w:plan)Need(Equal(Get(e,w),w.after));Control(e,controller,guestClock);installed_=nextInstalled;previousCount_=count;previousDay_=today;stage_="complete";return true;
 }catch(...){if(attempted){bool okay=true;for(auto i=attempted;i>0;--i)try{Set(e,plan[i-1],true);}catch(...){okay=false;}for(std::size_t i=0;i<attempted;++i)try{if(!Equal(Get(e,plan[i]),plan[i].before))okay=false;}catch(...){okay=false;}faulted_=true;stage_=okay?"rolled_back":"rollback_failed";}return false;}
}
void NativeMirror::Reset()noexcept{assembler_.Reset();installed_={};previousCount_=CommodityBase;previousDay_=-1;faulted_=false;stage_="idle";}
bool NativeMirror::BindEngineThread(DWORD thread)noexcept{if(!thread||thread!=GetCurrentThreadId()||(thread_&&thread_!=thread))return false;thread_=thread;return true;}
}
