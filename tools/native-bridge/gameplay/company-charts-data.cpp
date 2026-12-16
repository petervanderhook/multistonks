#include "native-company-charts.hpp"
#include <algorithm>
#include <bit>
#ifdef _WIN32
#include <wincrypt.h>
#pragma comment(lib,"crypt32.lib")
#else
#include <mbedtls/base64.h>
#endif
#include <cmath>

namespace stonks::companycharts {
namespace {
constexpr std::string_view Prefix="{\"kind\":\"native_company_charts_v10\",\"world\":";
constexpr std::string_view PaperPage="{\"kind\":\"native_company_charts_v9\",\"world\":";
constexpr std::string_view InputsPage="{\"kind\":\"native_company_charts_v8\",\"world\":";
constexpr std::string_view ReportsPage="{\"kind\":\"native_company_charts_v7\",\"world\":";
constexpr std::string_view Daily="{\"kind\":\"native_company_charts_v6\",\"world\":";
constexpr std::string_view IndexPage="{\"kind\":\"native_company_charts_v5\",\"world\":";
constexpr std::string_view Profiles="{\"kind\":\"native_company_charts_v4\",\"world\":";
constexpr std::string_view Previous="{\"kind\":\"native_company_charts_v3\",\"world\":";
constexpr std::string_view Middle=",\"charts\":[";
void Need(bool v){if(!v)throw 1;}
bool Point(double v){return std::isfinite(v)&&v>=0&&v<=static_cast<double>(clientworld::MaxExact);}
// Three bytes for sector and year leave space for five exact doubles per
// company in the existing two chunks, even with a maximum-sized world.
constexpr std::size_t MaxRaw=8+40*SeriesCount+56+64+24+8*LegacyPageSamples+40+64+43*clientworld::MaxCompanies;
static_assert(MaxRaw<=2*2040);
static_assert(clientworld::MaxEncodedBytes+Prefix.size()+Middle.size()+2*MaxRaw+7<=MaxWireBytes);
void N(std::string& b,std::uint64_t v){for(unsigned i=0;i<8;++i)b+=static_cast<char>((v>>(i*8))&255);}
void D(std::string& b,double v){N(b,std::bit_cast<std::uint64_t>(v));}
struct Reader {std::string_view b;std::size_t p=0;
 std::uint64_t N(){Need(b.size()-p>=8);std::uint64_t v=0;for(unsigned i=0;i<8;++i)v|=std::uint64_t(static_cast<unsigned char>(b[p++]))<<(i*8);return v;}
 unsigned Byte(){Need(p<b.size());return static_cast<unsigned char>(b[p++]);}
 unsigned Short(){const unsigned low=Byte();return low+(Byte()<<8);}
 unsigned U(){const auto n=N();Need(n<=UINT32_MAX);return static_cast<unsigned>(n);}
 double D(){return std::bit_cast<double>(N());}
};
// Base64 fits the existing JSON string and frame limits. Legacy
// hexadecimal pages remain byte-for-byte canonical for archived day replay.
constexpr std::size_t MaxReportsRaw=MaxRaw-16*SeriesCount+65*clientworld::MaxCompanies+5+12*35+2*26;
// v8 replaces each integral chart day with a four-byte day+1 and
// sends 365 samples over four pages, leaving room for all 76 doubles.
constexpr std::size_t MaxInputsRaw=MaxReportsRaw-4*SeriesCount-8*(LegacyPageSamples-PageSamples)+8*(7*CommodityCount+8+2*11+4);
static_assert(MaxInputsRaw>=MaxReportsRaw&&MaxInputsRaw<=2*3060);
static_assert(clientworld::MaxEncodedBytes+Prefix.size()+Middle.size()+4*((MaxInputsRaw+2)/3)+7<=MaxWireBytes);
// v9 keeps the exact v5 payload but packs it as base64, leaving space for
// every dated public price without increasing the packet or string limits.
constexpr std::size_t MaxPaperRaw=MaxInputsRaw+8*8*clientworld::MaxCompanies+1+4*MarketFeed::Limit;
constexpr std::size_t MaxWorldRaw=clientworld::MaxEncodedBytes/2;
static_assert(MaxPaperRaw<=3*3060&&MaxWorldRaw<=10*3060);
static_assert(4*((MaxPaperRaw+2)/3+(MaxWorldRaw+2)/3)+Prefix.size()+Middle.size()+13*3+4<=MaxWireBytes);
std::string Base64(std::string_view raw){
 Need(raw.size()<=MaxWorldRaw);
 std::string out(4*((raw.size()+2)/3)+1,'\0');
#ifdef _WIN32
 DWORD size=static_cast<DWORD>(out.size());
 Need(CryptBinaryToStringA(reinterpret_cast<const BYTE*>(raw.data()),static_cast<DWORD>(raw.size()),
      CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,out.data(),&size)!=0);
#else
 std::size_t size=0;
 Need(mbedtls_base64_encode(reinterpret_cast<unsigned char*>(out.data()),out.size(),&size,
      reinterpret_cast<const unsigned char*>(raw.data()),raw.size())==0);
#endif
 Need(size+1==out.size());out.resize(size);return out;
}
std::string Unbase64(std::string_view text){
 Need(!text.empty()&&text.size()<=4080&&text.size()%4==0);
 std::string out(3060,'\0');
#ifdef _WIN32
 DWORD size=static_cast<DWORD>(out.size());
 Need(CryptStringToBinaryA(text.data(),static_cast<DWORD>(text.size()),CRYPT_STRING_BASE64|CRYPT_STRING_STRICT,
      reinterpret_cast<BYTE*>(out.data()),&size,nullptr,nullptr)!=0);
#else
 std::size_t size=0;
 Need(mbedtls_base64_decode(reinterpret_cast<unsigned char*>(out.data()),out.size(),&size,
      reinterpret_cast<const unsigned char*>(text.data()),text.size())==0);
#endif
 out.resize(size);return out;
}
void AppendChunks(std::string& out,std::string_view raw){
 const auto encoded=Base64(raw);
 for(std::size_t p=0;p<encoded.size();p+=4080){
  if(p)out+=',';
  out+='"';out+=encoded.substr(p,4080);out+='"';
 }
}
std::optional<clientworld::Snapshot> CompactWorld(std::string_view block){
 Need(block.size()>=4&&block.front()=='['&&block.back()==']');
 block.remove_prefix(1);block.remove_suffix(1);
 std::string raw;
 unsigned chunks=0;
 while(!block.empty()){
  Need(++chunks<=10&&block.front()=='"');
  block.remove_prefix(1);
  const auto end=block.find('"');Need(end!=block.npos);
  raw+=Unbase64(block.substr(0,end));
  Need(raw.size()<=MaxWorldRaw);
  block.remove_prefix(end+1);
  if(block.empty())break;
  Need(block.size()>1&&block.front()==',');block.remove_prefix(1);
 }
 return clientworld::DecodePayload(raw);
}
void Short(std::string& b,unsigned v){Need(v<=65535);b+=static_cast<char>(v&255);b+=static_cast<char>(v>>8);}
bool ValidRow(const MonthReport& r){
 return r.year&&r.year<=9999&&r.month&&r.month<=12&&Point(r.price)&&Point(r.stockValue)
     &&Point(r.shareCount)&&std::floor(r.shareCount)==r.shareCount&&Point(std::abs(r.netProfit));
}
bool ValidRow(const YearReport& r){
 return r.year&&r.year<=9999&&Point(std::abs(r.totalProfit))&&Point(std::abs(r.growth))&&Point(std::abs(r.grossIncome));
}
template<class Slice> unsigned Older(const Slice& s,bool selected){
 if(!selected||s.count<2)return 0;
 return std::min(Slice::Width,s.count-1-s.offset);
}
template<class Slice> bool ValidSlice(const Slice& s,bool selected,unsigned today){
 if(s.count>Slice::Max||s.offset%Slice::Width||(!selected&&s.offset)
     ||(s.offset&&s.offset+1>=s.count)||s.rows.size()!=Older(s,selected)+(s.count?1:0))return false;
 unsigned previous=0;
 for(const auto& row:s.rows){
  if(!ValidRow(row))return false;
  unsigned date=row.year*12;
  if constexpr(requires{row.month;})date+=row.month;
  if(date<=previous||date>today)return false;
  previous=date;
 }
 return true;
}
void Put(std::string& b,const MonthReport& r){
 Short(b,r.year);b+=static_cast<char>(r.month);
 D(b,r.price);D(b,r.stockValue);D(b,r.shareCount);D(b,r.netProfit);
}
void Put(std::string& b,const YearReport& r){
 Short(b,r.year);D(b,r.totalProfit);D(b,r.growth);D(b,r.grossIncome);
}
void GetRow(Reader& r,MonthReport& v){v={r.Short(),r.Byte(),r.D(),r.D(),r.D(),r.D()};}
void GetRow(Reader& r,YearReport& v){v={r.Short(),r.D(),r.D(),r.D()};}
void WriteReports(std::string& raw,const Reports& reports){
 raw+=static_cast<char>(reports.slot);
 for(unsigned i=0;i<reports.issuers.size();++i){
  auto put=[&](const auto& s){
   Short(raw,s.count);if(i==reports.slot)Short(raw,s.offset);
   for(const auto& row:s.rows)Put(raw,row);
  };
  put(reports.issuers[i].months);put(reports.issuers[i].years);
 }
}
void ReadReports(Reader& r,Reports& reports,std::size_t count){
 reports.slot=r.Byte();Need(reports.slot<count);reports.issuers.resize(count);
 for(unsigned i=0;i<count;++i){
  auto read=[&](auto& s){
   s.count=r.Short();Need(s.count<=s.Max);
   if(i==reports.slot)s.offset=r.Short();
   Need(!s.offset||s.offset+1<s.count);
   s.rows.resize(Older(s,i==reports.slot)+(s.count?1:0));
   for(auto& row:s.rows)GetRow(r,row);
  };
  read(reports.issuers[i].months);read(reports.issuers[i].years);
 }
}
}
bool Valid(const Frame& f)noexcept{
 const auto count=f.world.companies.size();
 const unsigned pageSize=f.market&&f.market->inputs?PageSamples:LegacyPageSamples;
 if(!clientworld::Validate(f.world)||f.series.size()!=count+CommodityCount||f.page.offset>=Samples||f.page.offset%pageSize)return false;
 if(f.page.values.size()!=std::min(pageSize,Samples-f.page.offset))return false;
 if(!Point(f.yenPerDollar)||f.yenPerDollar==0)return false;
 if(f.market){
  const auto& m=*f.market;
  if(!Point(m.nikkei)||!Point(m.averagePrice)||!Point(m.level)||!Point(m.divisor)
     ||m.divisor<1e-12||m.members>count||m.profiles.size()!=count)return false;
  for(const auto& profile:m.profiles)
   if(profile.sector>=8||profile.founded>9999)return false;
  if(m.dailyIndex)for(double level:*m.dailyIndex)if(!Point(level))return false;
  if(m.news){
   if(!m.paper||m.news->items.size()>MarketFeed::Limit||(!m.news->ready&&!m.news->items.empty()))return false;
   std::bitset<clientworld::MaxCompanies> splitSlots;
   for(const auto& item:m.news->items){
    if(PublicTopic(item.id)==Topic::Split){
     if(item.subject>=count||splitSlots.test(item.subject)||item.factor<2||item.factor>100||!f.world.companies[item.subject].issued)return false;
     splitSlots.set(item.subject);
    }else if(item.factor)return false;
    switch(PublicTopic(item.id)){
     case Topic::Split:
     case Topic::Company:
      if(item.subject>=count||!f.world.companies[item.subject].generation||f.world.companies[item.subject].name.empty())return false;
      break;
     case Topic::Sector:if(item.subject>=8)return false;break;
     case Topic::Yen:if(item.subject!=0)return false;break;
     default:return false;
    }
   }
  }
  if(m.paper){
   if(!m.inputs||m.paper->size()!=count)return false;
   for(const auto& issuer:*m.paper)for(double price:issuer.prices)
    if(price!=-1&&!Point(price))return false;
  }
  if(m.inputs){
   const auto& a=*m.inputs;
   if(!m.reports||!Point(a.cpi)||!Point(a.cpiYearStart)||a.cpi==0||a.cpiYearStart==0)return false;
   for(double month:{a.cpiMonth,a.cpiYearMonth})
    if(!Point(month)||month>120000||month!=std::floor(month))return false;
   bool valid=true;
   VisitMarketColumns(a,[&](const char*,const auto& values){
    for(double v:values)if(!Point(std::abs(v)))valid=false;
   });
   if(!valid)return false;
   for(double v:a.startingPrice)if(v<=0)return false;
  }
  if(m.reports){
   const auto& reports=*m.reports;
   if(!m.results||reports.slot>=count||reports.issuers.size()!=count)return false;
   const unsigned today=12*f.world.clock.year+f.world.clock.month;
   for(unsigned i=0;i<count;++i){
    const auto& pair=reports.issuers[i];
    if(!ValidSlice(pair.months,reports.slot==i,today)||!ValidSlice(pair.years,reports.slot==i,today))return false;
   }
  }
  if(m.results){
   if(!m.dailyIndex||m.results->size()!=count)return false;
   for(const auto& row:*m.results)
    for(double value:{row.profit,row.profitEffect,row.hype,row.hypeEffect,row.dailyEarnings})
     if(!Point(std::abs(value)))return false;
  }
 }
 const auto& b=f.bank;
 if(!Point(b.base)||b.base>1||!Point(b.rate)||b.rate>1||!Point(b.bondIndex)
    ||b.days>4000000||b.nextReview>4000000)return false;
 for(double factor:b.depositFactors)if(!Point(factor)||factor==0||factor>4)return false;
 for(double price:f.prices)if(!Point(price)||price==0)return false;
 const Series* paged=nullptr;
 for(std::size_t i=0;i<f.series.size();++i){
  const auto& s=f.series[i];
  const auto slot=i<count?i:CommodityBase+i-count;
  const auto generation=i<count?f.world.companies[i].generation:1;
  if(s.slot!=slot||s.generation!=generation||!std::isfinite(s.day)||s.day< -1||s.day>4000000||std::floor(s.day)!=s.day||s.day>std::floor(f.world.clock.nativeDateTime)||!Point(s.tail[0])||!Point(s.tail[1]))return false;
  if(s.slot==f.page.slot)paged=&s;
 }
 if(!paged)return false;
 for(double v:f.page.values)if(!Point(v))return false;
 const auto& tail=paged->tail;for(unsigned i=0;i<2;++i){const auto k=Samples-2+i;if(k>=f.page.offset&&k<f.page.offset+f.page.values.size()&&f.page.values[k-f.page.offset]!=tail[i])return false;}
 return true;
}
static std::optional<std::string> Canonical(const Frame& f)noexcept{try{
 Need(Valid(f));
 const bool paper=f.market&&f.market->paper;
 const auto world=paper?clientworld::EncodePayload(f.world):clientworld::Encode(f.world);Need(world.has_value());std::string raw;
 const bool reports=f.market&&f.market->reports;
 const bool live=reports&&f.market->inputs;
 N(raw,f.series.size());
 // Slot and generation are already bound by the enclosing roster.
 for(const auto& s:f.series){
  if(!reports){N(raw,s.slot);N(raw,s.generation);}
  if(live){
   const unsigned day=static_cast<unsigned>(s.day+1);
   Short(raw,day&65535);Short(raw,day>>16);
  }else D(raw,s.day);
  for(double v:s.tail)D(raw,v);
 }
 for(double price:f.prices)D(raw,price);
 D(raw,f.yenPerDollar);
 D(raw,f.bank.base);D(raw,f.bank.rate);D(raw,f.bank.bondIndex);
 N(raw,f.bank.days);N(raw,f.bank.nextReview);
 for(double factor:f.bank.depositFactors)D(raw,factor);
 N(raw,f.page.slot);N(raw,f.page.offset);N(raw,f.page.values.size());for(double v:f.page.values)D(raw,v);
 if(f.market){
  const auto& m=*f.market;
  D(raw,m.nikkei);D(raw,m.averagePrice);D(raw,m.level);D(raw,m.divisor);N(raw,m.members);
  for(const auto& profile:m.profiles){
   if(m.results){
    raw+=static_cast<char>(profile.sector);
    raw+=static_cast<char>(profile.founded&255);
    raw+=static_cast<char>(profile.founded>>8);
   }else{N(raw,profile.sector);N(raw,profile.founded);}
  }
  if(m.dailyIndex)for(double level:*m.dailyIndex)D(raw,level);
  if(m.results)for(const auto& row:*m.results){
   D(raw,row.profit);D(raw,row.profitEffect);D(raw,row.hype);D(raw,row.hypeEffect);D(raw,row.dailyEarnings);
  }
 }
 if(reports){
  WriteReports(raw,*f.market->reports);
  if(live){
   VisitMarketColumns(*f.market->inputs,[&](const char*,const auto& values){for(double v:values)D(raw,v);});
   VisitCpi(*f.market->inputs,[&](const char*,double value){D(raw,value);});
  }
  std::string out(f.market->news?Prefix:paper?PaperPage:live?InputsPage:ReportsPage);
  if(paper){
   for(const auto& issuer:*f.market->paper)for(double price:issuer.prices)D(raw,price);
   if(f.market->news){
    const auto& feed=*f.market->news;
    raw+=static_cast<char>(feed.ready?feed.items.size():255u);
    for(auto item:feed.items){Short(raw,item.id);raw+=static_cast<char>(item.subject);if(item.factor)raw+=static_cast<char>(item.factor);}
   }
   out+='[';AppendChunks(out,*world);out+=']';
  }else out+=*world;
  out+=Middle;
  AppendChunks(out,raw);
  out+="]}";Need(out.size()<=MaxWireBytes);return out;
 }
 std::string out(!f.market?Previous:f.market->results?Daily:f.market->dailyIndex?IndexPage:Profiles);
 out+=*world;out+=Middle;constexpr char hex[]="0123456789abcdef";for(std::size_t p=0;p<raw.size();p+=2040){if(p)out+=',';out+='"';for(auto c:std::string_view(raw).substr(p,2040)){auto b=static_cast<unsigned char>(c);out+=hex[b>>4];out+=hex[b&15];}out+='"';}out+="]}";Need(out.size()<=MaxWireBytes);return out;
 }catch(...){return {};}}
std::optional<std::string> Encode(const Frame& f)noexcept{
 if(!f.market||!f.market->news)return {};
 return Canonical(f);
}
std::optional<Frame> Decode(std::string_view bytes)noexcept{
 if(!bytes.starts_with(Prefix))return {};
 return DecodeArchived(bytes);
}
std::optional<Frame> DecodeArchived(std::string_view bytes)noexcept{try{
 const auto prefix=bytes.starts_with(Previous)?Previous:bytes.starts_with(Profiles)?Profiles:bytes.starts_with(IndexPage)?IndexPage:bytes.starts_with(Daily)?Daily:bytes.starts_with(ReportsPage)?ReportsPage:bytes.starts_with(InputsPage)?InputsPage:bytes.starts_with(PaperPage)?PaperPage:Prefix;
 const bool paper=prefix==Prefix||prefix==PaperPage;
 const bool inputsPage=paper||prefix==InputsPage;
 const bool reports=inputsPage||prefix==ReportsPage;
 Need(bytes.size()<=MaxWireBytes&&bytes.starts_with(prefix)&&bytes.ends_with("]}"));const auto split=bytes.find(Middle,prefix.size());Need(split!=bytes.npos);const auto worldBytes=bytes.substr(prefix.size(),split-prefix.size());
 const auto world=paper?CompactWorld(worldBytes):clientworld::Decode(worldBytes);Need(world.has_value());Frame f;f.world=*world;std::string raw;auto p=split+Middle.size();unsigned chunks=0;auto digit=[](char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;};
 while(p<bytes.size()-2){Need(++chunks<=(paper?3u:2u)&&bytes[p++]=='"');const auto start=p;while(p<bytes.size()&&bytes[p]!='"')++p;Need(p<bytes.size()&&p>start&&p-start<=4080&&(p-start)%2==0);if(reports)raw+=Unbase64(bytes.substr(start,p-start));
 else for(auto i=start;i<p;i+=2){const auto a=digit(bytes[i]),b=digit(bytes[i+1]);Need(a>=0&&b>=0);raw+=static_cast<char>((a<<4)|b);}++p;if(p==bytes.size()-2)break;Need(bytes[p++]==',');}
 Need(p==bytes.size()-2);Reader r{raw};const auto n=r.U();Need(n==f.world.companies.size()+CommodityCount);for(unsigned i=0;i<n;++i){Series s;
  if(reports){
   const auto size=static_cast<unsigned>(f.world.companies.size());
   s.slot=i<size?i:CommodityBase+i-size;s.generation=i<size?f.world.companies[i].generation:1;
  }else{s.slot=r.U();s.generation=r.N();}
  if(inputsPage){
   const unsigned low=r.Short();
   s.day=double(low+(r.Short()<<16))-1;
  }else s.day=r.D();
  for(auto& v:s.tail)v=r.D();
  f.series.push_back(s);}for(auto& price:f.prices)price=r.D();f.yenPerDollar=r.D();
 f.bank.base=r.D();f.bank.rate=r.D();f.bank.bondIndex=r.D();
 f.bank.days=r.U();f.bank.nextReview=r.U();
 for(double& factor:f.bank.depositFactors)factor=r.D();
 f.page.slot=r.U();f.page.offset=r.U();const auto count=r.U();Need(count<=(inputsPage?PageSamples:LegacyPageSamples));for(unsigned i=0;i<count;++i)f.page.values.push_back(r.D());
 if(prefix!=Previous){
  auto& m=f.market.emplace();
  m.nikkei=r.D();m.averagePrice=r.D();m.level=r.D();m.divisor=r.D();m.members=r.U();
  for(std::size_t i=0;i<f.world.companies.size();++i){
   if(reports||prefix==Daily){
    const unsigned sector=r.Byte(),low=r.Byte(),high=r.Byte();
    m.profiles.push_back({sector,low+(high<<8)});
   }else m.profiles.push_back({r.U(),r.U()});
  }
  if(reports||prefix==Daily||prefix==IndexPage)for(double& level:m.dailyIndex.emplace())level=r.D();
  if(reports||prefix==Daily){
   auto& rows=m.results.emplace();
   for(std::size_t i=0;i<f.world.companies.size();++i)
    rows.push_back({r.D(),r.D(),r.D(),r.D(),r.D()});
  }
  if(reports)ReadReports(r,m.reports.emplace(),f.world.companies.size());
  if(inputsPage){
   auto& inputs=m.inputs.emplace();
   VisitMarketColumns(inputs,[&](const char*,auto& values){for(auto& v:values)v=r.D();});
   VisitCpi(inputs,[&](const char*,double& v){v=r.D();});
   if(paper)for(auto& issuer:m.paper.emplace(f.world.companies.size()))for(double& price:issuer.prices)price=r.D();
   if(prefix==Prefix){
    auto& feed=m.news.emplace();
    const auto length=r.Byte();
    feed.ready=length!=255;
    if(feed.ready){
     Need(length<=MarketFeed::Limit);
     for(unsigned j=0;j<length;++j){
      Headline item{r.Short(),r.Byte()};
      if(PublicTopic(item.id)==Topic::Split)item.factor=r.Byte();
      feed.items.push_back(item);
     }
    }
   }
  }
 }
 Need(r.p==raw.size()&&Valid(f)&&Canonical(f)==bytes);return f;
 }catch(...){return {};}}
bool Assembler::Merge(const Frame& f)noexcept{try{
 if(!Valid(f))return false;if(world_==f.world.world&&session_==f.world.session&&f.world.sequence<=sequence_)return false;
 auto next=history_;if(world_!=f.world.world||session_!=f.world.session)next={};
 for(const auto& s:f.series){auto& h=next[s.slot];if(h.generation!=s.generation){h={};h.generation=s.generation;h.day=s.day;}else if(s.day<h.day)return false;
  if(s.day!=h.day){const auto delta=s.day-h.day;if(delta>=Samples||h.day<0){h.known.reset();}else{const auto shift=static_cast<unsigned>(delta);for(unsigned i=0;i<Samples-shift;++i){h.values[i]=h.values[i+shift];h.known[i]=h.known[i+shift];}for(unsigned i=Samples-shift;i<Samples;++i)h.known[i]=false;}h.day=s.day;}
  for(unsigned i=0;i<2;++i){h.values[Samples-2+i]=s.tail[i];h.known[Samples-2+i]=true;}}
 auto& h=next[f.page.slot];for(unsigned i=0;i<f.page.values.size();++i){h.values[f.page.offset+i]=f.page.values[i];h.known[f.page.offset+i]=true;}if(world_!=f.world.world||session_!=f.world.session)reports_={};
 if(f.market&&f.market->reports){
  const auto& rows=f.market->reports->issuers;
  for(unsigned i=0;i<rows.size();++i){
   auto& reports=reports_[i];
   if(reports.generation!=f.series[i].generation){reports={};reports.generation=f.series[i].generation;}
   reports.months.Merge(rows[i].months);reports.years.Merge(rows[i].years);
  }
 }
 history_=std::move(next);world_=f.world.world;session_=f.world.session;sequence_=f.world.sequence;return true;
 }catch(...){return false;}}
void Assembler::Reset()noexcept{world_={};session_={};sequence_=0;history_={};reports_={};}
void PendingHistory::Observe(const clientworld::Context& context,const Frame& frame){
 if(!context.connectionGeneration||context.world!=frame.world.world||context.session!=frame.world.session)return;
 if(context!=context_){
  context_=context;
  history_.Reset();
  last_.reset();
 }
 if(last_&&frame.world.sequence<=last_->world.sequence)return;
 if(!Valid(frame))return;
 if(last_&&!history_.Merge(*last_))history_.Reset();
 last_=frame;
}
void PendingHistory::Transfer(const clientworld::Context& context,std::uint64_t firstSequence,Assembler& target){
 if(last_&&context==context_&&last_->world.sequence<=firstSequence){
  if(last_->world.sequence==firstSequence||history_.Merge(*last_))target=history_;
 }
 last_.reset();
 history_.Reset();
 context_={};
}
}
