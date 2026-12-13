#include "native-company-charts.hpp"
#include "../transport/worker/wire.hpp"
#include <iostream>
#include <wincrypt.h>
#include <bit>
#include <limits>
#include <stdexcept>
namespace c=stonks::companycharts;
namespace {unsigned checks=0;void Check(bool v,const char* message){++checks;if(!v)throw std::runtime_error(message);}
c::Frame Fixture(unsigned companies=30){c::Frame f;auto& w=f.world;w.world[0]=1;w.session[0]=2;w.sequence=1;w.economicRevision=1;w.clock={29221,29221.5,50,1980,1,1,3,12};
 for(unsigned i=0;i<companies;++i){w.companies.push_back({i,1,100000,1000000,10,0,"Company "+std::to_string(i),50000,123456,42,{{false,1,{}}}});f.series.push_back({i,1,29221,{1000.0+i*100+363,1000.0+i*100+364}});}
 for(unsigned i=0;i<c::CommodityCount;++i){
  const auto slot=c::CommodityBase+i;
  f.prices[i]=250+i;
  f.series.push_back({slot,1,29221,{1000.0+slot*100+363,1000.0+slot*100+364}});
 }
 f.yenPerDollar=152.25;
 auto& market=f.market.emplace();
 auto& inputs=market.inputs.emplace();
 unsigned col=0;
 c::VisitMarketColumns(inputs,[&](const char*,auto& values){
  ++col;
  for(unsigned i=0;i<values.size();++i)values[i]=col*100+i+0.375;
 });
 inputs.sectorProfit[7]=-10;inputs.sectorHype[0]=-5;inputs.fear[5]=-0.2;
 inputs.cpi=1.014;inputs.cpiMonth=23761;inputs.cpiYearMonth=23761;
 market.nikkei=10612.34;market.level=10612.34;market.divisor=1.1216896847081634;
 market.averagePrice=4401879272.58;market.members=companies;
 market.dailyIndex=c::IndexWeek{10612.34,10510.2,10510.2,10471,10490,0,10398,10278};
 auto& results=market.results.emplace();
 market.reports.emplace().issuers.resize(companies);
 market.news=c::MarketFeed{true,{{229,0},{1312,7},{3987,0}}};
 auto& paper=market.paper.emplace(companies);
 for(unsigned i=0;i<companies;++i)paper[i].prices={0,9988.1+i,200.42,1223,876,-1,123.5,4830.3703624023055};
 for(unsigned i=0;i<companies;++i){
  market.profiles.push_back({i%8,1889+i});
  results.push_back({-0.1432837567263458+i,0,0.9280486519368909,-2,-79499945.0+i});
 }
 f.bank={0.1003275,0.100402,12684.055,194,421,{1.0299,1.065,1.14}};
 f.page={0,0,{}};for(unsigned i=0;i<c::PageSamples;++i)f.page.values.push_back(1000.0+i);return f;}
void Page(c::Frame& f,unsigned slot,unsigned part){f.page={slot,part*c::PageSamples,{}};for(unsigned k=f.page.offset;k<std::min(c::Samples,f.page.offset+c::PageSamples);++k)f.page.values.push_back(1000.0+slot*100+k);}
}
int main(){try{
 {
  // A closed Saturday and Sunday carry Friday's close, then Monday trades.
  // Keep the genuine host observations even if midnight is on a different
  // UTC date for the local GameMaker controller.
  auto f=Fixture(13);
  c::Assembler history;
  auto& host=f.world.clock;
  host.nativeDate=29224+7.0/24;
  host.nativeDateTime=host.nativeDate;
  host.day=4;host.weekday=5;host.hour=0;
  for(auto& series:f.series)series.day=29224;
  for(unsigned part=0;part<c::Pages;++part){
   Page(f,0,part);
   ++f.world.sequence;
   Check(history.Merge(f),"Friday full history");
  }
  for(unsigned step=1;step<=3;++step){
   ++host.nativeDate;++host.nativeDateTime;++host.day;
   host.weekday=(host.weekday+1)%7;
   host.marketClosed=step<3;
   ++f.world.sequence;
   for(auto& series:f.series){
    ++series.day;
    series.tail[0]=series.tail[1];
    if(!host.marketClosed)series.tail[1]-=17;
   }
   Page(f,1,0);
   Check(history.Merge(f),"closed and reopened days merge");
   const auto& h=history.Get(0);
   Check(h.Complete()&&h.day==29224+step,"host series stays on host days");
   auto guest=host;
   for(int hours:{7,8,-9}){
    guest.nativeDate=guest.nativeDateTime=h.day+hours/24.0;
    const auto day=std::floor(guest.nativeDate);
    Check(c::LocalSeriesDay(h.day,host,guest)==day&&c::LocalSeriesDay(h.day-2,host,guest)==day-2,
          "native local chart preserves sample ages across time zones");
    Check(c::LocalSeriesDay(-1,host,guest)==-1,"uninitialized chart has no date");
    Check(c::LocalSeriesDay(day,guest,host)==h.day,"both UTC date directions");
   }
  }
  const auto& values=history.Get(0).values;
  Check(values[361]==1364&&values[362]==1364&&values[363]==1364&&values[364]==1347,
        "weekend and Monday retain actual prices without smoothing");
 }
 {
  namespace net=stonks::transport;
  for(const auto edition:{net::Adapter::Steam,net::Adapter::Gog}){
   const net::wire::Header hello{net::MessageType::Hello,net::Role::Guest,edition,0};
   net::wire::Header decoded{};
   const auto legacy=net::wire::Encode(hello,{},net::ProtocolVersion,12);
   const auto current=net::wire::Encode(hello);
   Check(net::wire::Decode(std::span(legacy).subspan(4),decoded)==net::Reason::ProtocolMismatch,"reject old market schema at handshake");
   Check(net::wire::Decode(std::span(current).subspan(4),decoded)==net::Reason::None&&decoded.adapter==edition,"current market schema handshake");
  }
 }
 {
  auto market=Fixture(1);
  const auto bytes=c::Encode(market);
  Check(bytes&&c::Decode(*bytes)&&c::Decode(*bytes)->market==market.market,"exact market and sector data roundtrip");
  Check(c::IndexAge(29221.29167,29221.0)==0u&&c::IndexAge(29221.0,29220.95)==1u
        &&c::IndexAge(29221.9,29214.1)==7u,"index history matches by calendar day");
  Check(!c::IndexAge(29221,29222)&&!c::IndexAge(29221,29213.9)
        &&!c::IndexAge(29221,std::numeric_limits<double>::quiet_NaN()),"skip unmatched newspaper dates");
  // Older one-company, single-chunk pages end before the appended data.
  auto broken=*bytes;broken.erase(broken.size()-7,4);
  Check(!c::Decode(broken),"truncated current market rejected");
  broken=*bytes;broken[broken.size()-5]='%';
  Check(!c::Decode(broken),"malformed current market rejected");
  // Reconstruct an archived v8 frame from its shared binary market prefix.
  auto block=bytes->substr(bytes->find("\"charts\":[\"")+11);
  block.resize(block.size()-3);
  DWORD rawSize=3060;std::string raw(rawSize,'\0');
  Check(CryptStringToBinaryA(block.data(),static_cast<DWORD>(block.size()),CRYPT_STRING_BASE64,
       reinterpret_cast<BYTE*>(raw.data()),&rawSize,nullptr,nullptr)&&rawSize>74,"unpack v10 market page");
  raw.resize(rawSize-10); // count and three typed records
  DWORD nineSize=4081;std::string nine(nineSize,'\0');
  Check(CryptBinaryToStringA(reinterpret_cast<const BYTE*>(raw.data()),static_cast<DWORD>(raw.size()),
       CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,nine.data(),&nineSize)!=0,"pack archived v9 market");
  nine.resize(nineSize);
  auto v9bytes=bytes->substr(0,bytes->find("\"charts\":[\"")+11)+nine+"\"]}";
  v9bytes.replace(v9bytes.find("charts_v10"),10,"charts_v9");
  const auto v9=c::DecodeArchived(v9bytes);
  Check(v9&&v9->market&&!v9->market->news&&v9->market->paper==market.market->paper
        &&!c::Decode(v9bytes)&&!c::Encode(*v9),"v9 remains replay only");
  raw.resize(raw.size()-64);
  DWORD size=4081;std::string oldPage(size,'\0');
  Check(CryptBinaryToStringA(reinterpret_cast<const BYTE*>(raw.data()),static_cast<DWORD>(raw.size()),
       CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,oldPage.data(),&size)!=0,"pack archived v8 market page");
  oldPage.resize(size);
  auto v8bytes="{\"kind\":\"native_company_charts_v8\",\"world\":"+*stonks::clientworld::Encode(market.world)
      +",\"charts\":[\""+oldPage+"\"]}";
  auto v8=c::DecodeArchived(v8bytes);
  Check(v8&&v8->market&&!v8->market->paper&&v8->market->inputs==market.market->inputs
        &&v8->world==market.world&&!c::Decode(v8bytes)&&!c::Encode(*v8),"v8 is readable only as history");
  auto corrupt=*bytes;
  corrupt[corrupt.find("\"world\":[\"")+10]='%';
  Check(!c::Decode(corrupt),"reject corrupted compact world");
  // Independent one-company v6 writer for the archived format.
  std::string old="{\"kind\":\"native_company_charts_v6\",\"world\":";
  old+=*stonks::clientworld::Encode(market.world);old+=",\"charts\":[\"";
  std::string v7raw;
  auto number=[&](std::uint64_t n,bool includeV7=true){
   if(includeV7)for(unsigned i=0;i<8;++i)v7raw+=static_cast<char>(n>>(8*i));
   constexpr char hex[]="0123456789abcdef";
   for(unsigned j=0;j<8;++j){old+=hex[(n>>4)&15];old+=hex[n&15];n>>=8;}
  };
  auto real=[&](double value){number(std::bit_cast<std::uint64_t>(value));};
  number(market.series.size());
  for(const auto& s:market.series){number(s.slot,false);number(s.generation,false);real(s.day);for(auto v:s.tail)real(v);}
  for(auto v:market.prices)real(v);
  real(market.yenPerDollar);real(market.bank.base);real(market.bank.rate);real(market.bank.bondIndex);
  number(market.bank.days);number(market.bank.nextReview);for(auto v:market.bank.depositFactors)real(v);
  auto legacyPage=market.page;
  for(unsigned i=c::PageSamples;i<c::LegacyPageSamples;++i)legacyPage.values.push_back(1000.0+i);
  number(0);number(0);number(legacyPage.values.size());for(auto v:legacyPage.values)real(v);
  const auto& index=*market.market;
  real(index.nikkei);real(index.averagePrice);real(index.level);real(index.divisor);number(1);old+="006107";v7raw.append("\x00\x61\x07",3);
  for(auto v:*index.dailyIndex)real(v);
  auto row=index.results->front();
  real(row.profit);real(row.profitEffect);real(row.hype);real(row.hypeEffect);real(row.dailyEarnings);
  old+="\"]}";
  // v7 keeps the original double calendar days and 128-value pages.
  // Empty history has one slot byte and four 16-bit counts/offsets.
  v7raw.append(9,'\0');
  DWORD chars=0;
  const auto writeV7=[&](char* dest){return CryptBinaryToStringA(
      reinterpret_cast<const BYTE*>(v7raw.data()),static_cast<DWORD>(v7raw.size()),
      CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,dest,&chars)!=0;};
  Check(writeV7(nullptr)&&chars>1,"v7 archive size");
  std::string encoded(chars,'\0');
  Check(writeV7(encoded.data()),"v7 archive data");
  encoded.resize(chars);
  auto v7bytes="{\"kind\":\"native_company_charts_v7\",\"world\":"+*stonks::clientworld::Encode(market.world)
      +",\"charts\":[\""+encoded+"\"]}";
  auto v7=c::DecodeArchived(v7bytes);
  Check(v7&&v7->market&&v7->market->reports==index.reports&&!v7->market->inputs&&v7->page==legacyPage
        &&!c::Decode(v7bytes)&&!c::Encode(*v7),"v7 issuer history replay only");
  auto v6=c::DecodeArchived(old);
  Check(v6&&v6->market&&!v6->market->reports&&v6->market->results==index.results
        &&!c::Decode(old)&&!c::Encode(*v6),"v6 daily earnings replay only");
  old.erase(old.size()-3-5*16,5*16);
  // Restore legacy uint64 fields for sector 0 and year 1889 (0x761).
  old.replace(old.size()-3-8*16-6,6,"00000000000000006107000000000000");
  old.replace(old.find("native_company_charts_v6"),24,"native_company_charts_v5");
  auto v5=c::DecodeArchived(old);
  Check(v5&&v5->market&&!v5->market->results&&v5->market->dailyIndex==market.market->dailyIndex
        &&v5->market->profiles==market.market->profiles&&!c::Decode(old)&&!c::Encode(*v5),"v5 market replay only");
  old.erase(old.size()-3-8*16,8*16);
  old.replace(old.find("native_company_charts_v5"),24,"native_company_charts_v4");
  auto v4=c::DecodeArchived(old);
  Check(v4&&v4->market&&!v4->market->dailyIndex&&v4->market->profiles==market.market->profiles
        &&!c::Decode(old)&&!c::Encode(*v4),"v4 market replay only");
  old.erase(old.size()-3-7*16,7*16);
  old.replace(old.find("native_company_charts_v4"),24,"native_company_charts_v3");
  auto restored=c::DecodeArchived(old);
  Check(restored&&!restored->market&&restored->world==market.world&&restored->bank==market.bank
        &&restored->page==legacyPage,"older archived market remains replayable");
  Check(!c::Decode(old)&&!c::Encode(*restored),"archived pages cannot enter live stream");
  for(unsigned i=0;i<33;++i){
   auto bad=market;auto& m=*bad.market;
   switch(i){
    case 0:m.members=2;break;
    case 1:m.divisor=0;break;
    case 2:m.nikkei=std::numeric_limits<double>::infinity();break;
    case 3:m.averagePrice=-1;break;
    case 4:m.level=std::numeric_limits<double>::quiet_NaN();break;
    case 5:m.profiles.clear();break;
    case 6:m.profiles[0].sector=8;break;
    case 7:m.profiles[0].founded=10000;break;
    case 8:(*m.dailyIndex)[7]=-1;break;
    case 9:(*m.dailyIndex)[0]=std::numeric_limits<double>::infinity();break;
    case 10:m.results->clear();break;
    case 11:m.results->push_back({});break;
    case 12:m.results->front().profit=std::numeric_limits<double>::quiet_NaN();break;
    case 13:m.results->front().profitEffect=std::numeric_limits<double>::infinity();break;
    case 14:m.results->front().hype=-std::numeric_limits<double>::infinity();break;
    case 15:m.results->front().hypeEffect=1e20;break;
    case 16:m.results->front().dailyEarnings=-1e20;break;
    case 17:m.inputs->startingPrice[5]=0;break;
    case 18:m.inputs->sectorHype[10]=std::numeric_limits<double>::infinity();break;
    case 19:m.inputs->ema2[4]=std::numeric_limits<double>::quiet_NaN();break;
    case 20:m.inputs->cpiMonth=2.5;break;
    case 21:m.inputs->cpiYearStart=-1;break;
    case 22:m.inputs.reset();break;
    case 26:m.news->items[0].id=1520;break; // private fine
    case 27:m.news->items[0].subject=1;break;
    case 28:m.news->items[1].subject=8;break;
    case 29:m.news->items[2].subject=1;break;
    case 30:m.news->items.push_back({3990,0});break; // tutorial
    case 31:m.news->ready=false;break;
    case 32:m.news->items.resize(17,{143,0});break;
    case 23:m.paper->clear();break;
    case 24:m.paper->front().prices[7]=-2;break;
    case 25:m.paper->front().prices[0]=std::numeric_limits<double>::quiet_NaN();break;
   }
   Check(!c::Valid(bad)&&!c::Encode(bad),"malformed index or issuer fields rejected");
  }
 }
 {
  auto frame=Fixture();
  auto& reports=*frame.market->reports;
  for(auto& pair:reports.issuers){
   pair.months={14,0,{{1980,1,100,90,120,-10}}};
   pair.years={3,0,{{1979,10,0,20}}};
  }
  auto& part=reports.issuers.front();
  for(unsigned i=12;i>0;--i)part.months.rows.insert(part.months.rows.begin(),{1978+(i+10)/12,(i+10)%12+1,100,90,120,-10});
  part.years.rows.insert(part.years.rows.begin(),{{1977,-2,0,1},{1978,8,-2.3,4}});
  const auto wire=c::Encode(frame);
  Check(wire&&c::Decode(*wire)&&c::Decode(*wire)->market==frame.market,"full month and year report page");
  c::Assembler reportsCache;
  Check(reportsCache.Merge(frame)&&!reportsCache.ReportsAt(0).months.complete
       &&reportsCache.ReportsAt(0).years.complete,"partial month history never treated as a complete table");
  ++frame.world.sequence;
  part.months.offset=12;part.months.rows={{1979,12,100,90,120,0},{1980,1,100,90,120,-10}};
  Check(reportsCache.Merge(frame)&&reportsCache.ReportsAt(0).months.complete,"month gap filled by next page");
  ++frame.world.sequence;frame.world.companies[0].generation=2;frame.series[0].generation=2;
  Check(reportsCache.Merge(frame)&&!reportsCache.ReportsAt(0).months.complete,"issuer replacement discards old report history");
  for(unsigned i=0;i<8;++i){
   auto bad=frame;auto& report=*bad.market->reports;auto& first=report.issuers[0];
   switch(i){
    case 0:report.slot=30;break;
    case 1:first.months.count=65535;break;
    case 2:first.months.offset=13;break;
    case 3:first.months.rows.back().month=2;break;
    case 4:first.months.rows.back().netProfit=std::numeric_limits<double>::quiet_NaN();break;
    case 5:first.years.rows.back().year=1977;break;
    case 6:first.years.rows.back().growth=1e30;break;
    case 7:report.issuers.back().months.rows.clear();break;
   }
   Check(!c::Valid(bad)&&!c::Encode(bad),"reject malformed report pages");
  }
 }
 for(unsigned scenario=0;scenario<6;++scenario){
  c::PendingHistory pending;
  auto input=Fixture(13);
  stonks::clientworld::Context source{input.world.world,input.world.session,42};
  for(unsigned part=0;part<c::Pages;++part){
   Page(input,0,part);
   ++input.world.sequence;
   pending.Observe(source,input);
   pending.Observe(source,input); // repeated delivery during perk selection
  }
  auto bind=source;
  if(scenario==1){++input.world.sequence;Page(input,1,0);}
  if(scenario==2)++bind.connectionGeneration;
  if(scenario==3){++bind.session[0];input.world.session=bind.session;}
  if(scenario==4)--input.world.sequence;
  if(scenario==5){++input.world.sequence;input.world.companies[0].generation=2;input.series[0].generation=2;}
  c::Assembler active;
  pending.Transfer(bind,input.world.sequence,active);
  Check(active.Merge(input),"first controller frame accepted exactly once");
  Check(active.Get(0).Complete()==(scenario<=1),"only same connection, session, issuer and ordered history carry over");
  Check(!active.Merge(input),"prefetch never disables replay check");
  c::Assembler second;
  pending.Transfer(source,input.world.sequence+1,second);
  Check(!second.Get(0).known.any(),"registration cache consumed once");
 }
 for(unsigned part=0;part<c::Pages;++part){
  auto input=Fixture();Page(input,1,part);
  for(bool full:{false,true})for(unsigned slot:{0u,1u}){
   std::array<unsigned,c::Samples> counts{};
   c::VisitRepairSamples(full,slot,input.page,[&](unsigned i){++counts.at(i);});
   for(unsigned i=0;i<c::Samples;++i){
    const bool expected=full||i>=c::Samples-2||(slot==1&&i/c::PageSamples==part);
    Check(counts[i]==unsigned(expected),"repair covers page and tail exactly once");
   }
  }
 }
 {
  auto partialWorld=Fixture(13);
  std::bitset<c::SeriesCount> cleared;
  auto clear=[&](unsigned slot){cleared.set(slot);};
  c::VisitVacantCharts(13,c::CommodityBase,clear);
  for(unsigned i=0;i<c::SeriesCount;++i)
   Check(cleared[i]==(i>=13&&i<c::CommodityBase),"clear only unlisted chart slots on first bind");
  cleared.reset();
  c::VisitVacantCharts(13,13,clear);
  c::VisitVacantCharts(14,13,clear);
  Check(cleared.none(),"no repeated clearing or clearing on new listing");
  c::VisitVacantCharts(13,14,clear);
  Check(cleared.count()==1&&cleared[13],"roster shrink clears only newly vacant slot");
  Check(c::VacantLimit(12,12,true)==13&&c::VacantLimit(12,12,false)==12
       &&c::VacantLimit(12,16,true)==16&&c::VacantLimit(30,30,true)==30,"daily temporary listing repair");
  Page(partialWorld,c::CommodityBase+5,2);
  const auto encoded=c::Encode(partialWorld);
  Check(encoded&&c::Decode(*encoded)&&c::Decode(*encoded)->prices==partialWorld.prices&&c::Decode(*encoded)->yenPerDollar==152.25,"commodity quote roundtrip with sparse company slots");
  auto bad=partialWorld;bad.page.slot=13;Check(!c::Valid(bad),"no page for vacant listing");
  Check(c::Decode(*encoded)->bank==partialWorld.bank,"public loan and deposit terms roundtrip");
  for(unsigned i=0;i<8;++i){
   auto broken=partialWorld;
   switch(i){
    case 0:broken.bank.base=-0.01;break;
    case 1:broken.bank.rate=std::numeric_limits<double>::quiet_NaN();break;
    case 2:broken.bank.bondIndex=std::numeric_limits<double>::infinity();break;
    case 3:broken.bank.days=4000001;break;
    case 4:broken.bank.nextReview=UINT32_MAX;break;
    case 5:broken.bank.depositFactors[0]=0;break;
    case 6:broken.bank.depositFactors[1]=5;break;
    case 7:broken.bank.depositFactors[2]=std::numeric_limits<double>::quiet_NaN();break;
   }
   Check(!c::Encode(broken),"invalid public bank terms blocked");
  }
  bad=partialWorld;bad.series.back().generation=2;Check(!c::Valid(bad),"fixed commodity generation");
  bad=partialWorld;bad.prices[2]=0;Check(!c::Valid(bad),"zero commodity price");
  bad=partialWorld;bad.prices[4]=std::numeric_limits<double>::infinity();Check(!c::Valid(bad),"nonfinite commodity price");
  bad=partialWorld;bad.yenPerDollar=-1;Check(!c::Valid(bad),"negative exchange rate");
  bad=partialWorld;bad.series.pop_back();Check(!c::Valid(bad),"missing commodity");
 }
 auto f=Fixture();Check(c::Valid(f),"fixed chart data valid");auto bytes=c::Encode(f);Check(bytes&&bytes->size()<=c::MaxWireBytes,"bounded chart envelope");auto decoded=c::Decode(*bytes);Check(decoded&&c::Encode(*decoded)==bytes&&decoded->world==f.world&&decoded->market==f.market,"exact chart and unchanged v5 world roundtrip");
 const auto legacy=stonks::clientworld::Encode(f.world);Check(legacy&&stonks::clientworld::Decode(*legacy)==f.world&&!c::Decode(*legacy),"extension does not alter or impersonate durable world v5");
 {auto split=f;
  auto& items=split.market->news->items;
  items.push_back({4163,0,5});
  const auto page=c::Encode(split);Check(page&&c::Decode(*page)&&c::Decode(*page)->market==split.market,"split ratio carried without free text");
  items.push_back({4158,0,2});Check(!c::Encode(split),"two splits on same slot rejected");items.pop_back();
  for(unsigned ratio:{0u,1u,101u}){items.back().factor=ratio;Check(!c::Encode(split),"invalid split ratio");}
  items.back()={229,0,5};Check(!c::Encode(split),"ordinary announcement cannot change holdings");
 }
 {auto unavailable=f;unavailable.market->news=c::MarketFeed{};
  const auto page=c::Encode(unavailable);Check(page&&c::Decode(*page)->market==unavailable.market,"unavailable feed remains distinct from no events");}
 {auto maximum=f;maximum.market->news->items.resize(c::MarketFeed::Limit,{1331,7});for(auto& x:maximum.world.companies){x.name=std::string(stonks::clientworld::MaxNameBytes,'x');x.character.resize(stonks::clientworld::MaxCharacterCells);}const auto encoded=c::Encode(maximum);Check(encoded&&encoded->size()<=c::MaxWireBytes&&c::Decode(*encoded).has_value(),"maximum numeric world and chart page fit existing 64KiB transport");}
 c::Assembler a;for(unsigned slot=0;slot<c::SeriesCount;++slot)for(unsigned part=0;part<c::Pages;++part){Page(f,slot,part);++f.world.sequence;Check(a.Merge(f),"ordered history page accepted");Check(a.Get(slot).Complete()==(part+1==c::Pages),"missing baseline never fabricated");}for(unsigned slot=0;slot<c::SeriesCount;++slot)for(unsigned k=0;k<c::Samples;++k)Check(a.Get(slot).values[k]==1000.0+slot*100+k,"all original host history points preserved");Check(!a.Merge(f),"duplicate source cannot reapply page");
 ++f.world.sequence;for(auto& s:f.series){++s.day;s.tail={s.tail[1],s.tail[1]+1};}f.world.clock.nativeDate+=1;f.world.clock.nativeDateTime+=1;f.world.clock.day=2;f.world.clock.weekday=4;Page(f,0,0);for(auto& x:f.page.values)++x;
 Check(a.Merge(f),"new actual native day shifts assembler");for(unsigned slot=1;slot<c::SeriesCount;++slot){Check(a.Get(slot).Complete(),"two authentic tail observations fill new day");Check(a.Get(slot).values[0]==1000+slot*100+1,"history shifts by native day, not packet count");Check(a.Get(slot).values.back()==1000+slot*100+365,"today sample from host only");}
 {auto bad=f;bad.world.sequence++;bad.series[0].day-=2;Check(!a.Merge(bad),"same issuer history cannot rewind");}
 {auto next=f;next.world.sequence++;next.world.companies[0].generation=2;next.series[0].generation=2;Check(a.Merge(next)&&!a.Get(0).Complete(),"issuer replacement discards previous issuer baseline");}
 {auto next=f;next.world.sequence=1;next.world.session[1]=7;Check(a.Merge(next)&&!a.Get(1).Complete(),"new authenticated session starts a separate baseline");}
 for(unsigned kind=0;kind<8;++kind){auto bad=f;switch(kind){case 0:bad.series[0].tail[0]=std::numeric_limits<double>::quiet_NaN();break;case 1:bad.page.offset=1;break;case 2:bad.page.values.push_back(1);break;case 3:bad.series[0].generation++;break;case 4:bad.page.slot=c::SeriesCount;break;case 5:bad.page.values[0]=-1;break;case 6:bad.series[0].day=4000001;break;case 7:bad.series[0].slot=1;break;}Check(!c::Valid(bad)&&!c::Encode(bad),"malformed chart data rejected before engine writes");}
 {auto bad=*bytes;bad+=' ';Check(!c::Decode(bad),"noncanonical trailing bytes rejected");bad=*bytes;bad.replace(bad.find("native_company_charts_v10"),25,"native_company_charts_v2");Check(!c::DecodeArchived(bad),"frames without public bank terms rejected");}
 std::cout<<checks<<" company chart checks passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<": "<<e.what()<<'\n';return 1;}}
