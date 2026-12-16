#pragma once
#include "native-client-world.hpp"
#include <bitset>
#include <cmath>

namespace stonks::companycharts {
constexpr unsigned Samples=365,PageSamples=92,Pages=(Samples+PageSamples-1)/PageSamples;
constexpr unsigned LegacyPageSamples=128;
// Commodity identities are permanent. Reserve their own slots so a company
// listing or delisting never reinterprets an in-flight history page.
constexpr unsigned CommodityBase=clientworld::MaxCompanies,CommodityCount=6;
constexpr unsigned SeriesCount=CommodityBase+CommodityCount;
// The native renderer draws all fixed slots, even beyond numberofcompany.
// A delisted company still inside the roster keeps its host history.
template<class Visit>
void VisitVacantCharts(unsigned count,unsigned previousCount,Visit visit){
    for(unsigned i=count;i<previousCount&&i<CommodityBase;++i)visit(i);
}
// A local daily settlement can seed a new listing before the shared roster
// is restored. Recheck the first free slot even when the final count is unchanged.
inline unsigned VacantLimit(unsigned count,unsigned previousCount,bool newDay){
    return newDay&&count>=previousCount&&count<CommodityBase?count+1:previousCount;
}
constexpr std::size_t MaxWireBytes=65516;
struct Series {
    unsigned slot=0;std::uint64_t generation=0;double day=-1;
    std::array<double,2> tail{};
    bool operator==(const Series&)const=default;
};
struct Page {
    unsigned slot=0,offset=0;std::vector<double> values;
    bool operator==(const Page&)const=default;
};
// Series anchors are integral native dates. Keep the assembler in host days,
// but install each point at the same age relative to the guest's controller.
// Preserve -1, the engine's uninitialized chart sentinel.
inline double LocalSeriesDay(double day,const clientworld::Clock& host,const clientworld::Clock& guest)noexcept{
    return day<0?day:day+(std::floor(guest.nativeDate)-std::floor(host.nativeDate));
}
// Validated frames carry one historical page and two current samples per
// issuer. Revisit the whole chart on first install or a changed native anchor.
template<class Visit>
void VisitRepairSamples(bool full,unsigned slot,const Page& page,Visit visit){
    constexpr unsigned tail=Samples-2;
    if(!full&&page.slot==slot){
        const unsigned end=page.offset+static_cast<unsigned>(page.values.size());
        for(unsigned i=page.offset;i<end&&i<tail;++i)visit(i);
    }
    for(unsigned i=full?0:tail;i<Samples;++i)visit(i);
}
// Public terms for new offers. The private loan, negotiated APR and accrued
// interest, deposit principal and contracted yield stay with the character.
struct BankTerms {
    double base=0, rate=0, bondIndex=0;
    unsigned days=0,nextReview=0;
    std::array<double,3> depositFactors{};
    bool operator==(const BankTerms&)const=default;
};
struct IssuerProfile {
    unsigned sector=0,founded=0;
    bool operator==(const IssuerProfile&)const=default;
};
// The Exchange compares against a dated newspaper entry. Never send the
// newspaper itself, which also contains the character's private records.
using IndexWeek=std::array<double,8>; // today through seven days ago, 0 means absent
inline std::optional<unsigned> IndexAge(double now,double recorded)noexcept{
    const double days=std::floor(now)-std::floor(recorded);
    if(!(days>=0&&days<IndexWeek{}.size()))return {};
    return static_cast<unsigned>(days);
}
// A price is applicable only when the dated row still names the issuer in
// this slot. -1 means missing or replaced. Zero is a real observed price.
struct PaperPrices {
    std::array<double,8> prices{-1,-1,-1,-1,-1,-1,-1,-1};
    bool operator==(const PaperPrices&)const=default;
};
struct IssuerResults {
    double profit=0,profitEffect=0,hype=0,hypeEffect=0,dailyEarnings=0;
    bool operator==(const IssuerResults&)const=default;
};
// Reports are bound to company generations by the enclosing frame. The last
// row of each nonempty history travels every tick. Older rows rotate in one
// bounded page per frame, independent of how long the world has been running.
struct MonthReport {
    unsigned year=0,month=0;
    double price=0,stockValue=0,shareCount=0,netProfit=0;
    bool operator==(const MonthReport&)const=default;
};
struct YearReport {
    unsigned year=0;
    double totalProfit=0,growth=0,grossIncome=0;
    bool operator==(const YearReport&)const=default;
};
template<class Row,unsigned Limit,unsigned PageSize>
struct ReportSlice {
    static constexpr unsigned Max=Limit,Width=PageSize;
    unsigned count=0,offset=0;
    std::vector<Row> rows;
    bool operator==(const ReportSlice&)const=default;
};
struct ReportPair {
    ReportSlice<MonthReport,4096,12> months;
    ReportSlice<YearReport,512,2> years;
    bool operator==(const ReportPair&)const=default;
};
struct Reports {
    unsigned slot=0;
    std::vector<ReportPair> issuers;
    bool operator==(const Reports&)const=default;
};
template<class Row>
struct ReportHistory {
    std::vector<std::optional<Row>> entries;
    bool complete=false;
    template<class Slice> void Merge(const Slice& slice){
        if(slice.count<entries.size())entries.clear();
        entries.resize(slice.count);
        if(!entries.empty()){
            for(unsigned i=0;i+1<slice.rows.size();++i)entries[slice.offset+i]=slice.rows[i];
            entries.back()=slice.rows.back();
        }
        complete=true;
        unsigned previous=0;
        for(const auto& row:entries){
            if(!row){complete=false;break;}
            unsigned date=row->year*12;
            if constexpr(requires{row->month;})date+=row->month;
            if(date<=previous){complete=false;break;}
            previous=date;
        }
    }
};
struct IssuerHistory {
    std::uint64_t generation=0;
    ReportHistory<MonthReport> months;
    ReportHistory<YearReport> years;
};
// Inputs used by the native daily price and sector calculations. The
// character's commodity_player inventory is intentionally absent.
struct MarketInputs {
    std::array<double,CommodityCount> startingPrice{},coefficient{},target{},ema1{},ema2{},fear{},fearTarget{};
    std::array<double,8> sectorFactor{};
    std::array<double,11> sectorProfit{},sectorHype{};
    double cpi=1,cpiYearStart=1,cpiMonth=0,cpiYearMonth=0;
    bool operator==(const MarketInputs&)const=default;
};
// A fixed order and spelling shared by the encoder, decoder and native mirror.
// No remote field names, array sizes or offsets are accepted.
template<class Inputs,class Visit> void VisitMarketColumns(Inputs& m,Visit visit){
    visit("commodity_start_price",m.startingPrice);
    visit("commodity_koef",m.coefficient);
    visit("commodity_koef_target",m.target);
    visit("commodity_koef_ema1",m.ema1);
    visit("commodity_koef_ema2",m.ema2);
    visit("commodity_fear",m.fear);
    visit("commodity_fear_target",m.fearTarget);
    visit("sector_commodity_koef",m.sectorFactor);
    visit("field_profit",m.sectorProfit);
    visit("field_hype",m.sectorHype);
}
template<class Inputs,class Visit> void VisitCpi(Inputs& m,Visit visit){
    visit("cpi",m.cpi);
    visit("cpi_year_start",m.cpiYearStart);
    visit("cpi_month",m.cpiMonth);
    visit("cpi_year_month",m.cpiYearMonth);
}
// A public bulletin is just an audited template and a roster/sector index.
// No text, script, callback, personal journal fields or host sequence IDs.
struct Headline {
    unsigned id=0,subject=0,factor=0;
    bool operator==(const Headline&)const=default;
};
enum class Topic { Local, Company, Sector, Yen, Split };
constexpr Topic PublicTopic(unsigned id){
    if(id==88||id==143||id==144||id==146||(id>=227&&id<=236))return Topic::Company;
    if(id>=1310&&id<=1332)return Topic::Sector;
    if(id>=4158&&id<=4163)return Topic::Split;
    if(id>=3984&&id<=3989)return Topic::Yen;
    return Topic::Local;
}
constexpr unsigned HeadlineTitle(unsigned id){
    return id==143?142:(id==88||id==144)?87:id==146?145:76;
}
// Only match a directional claim against the shared per-share quote and
// the last comparable close for this issuer. A news story never moves a price.
inline char QuoteDirection(const clientworld::Company& issuer,const PaperPrices& history){
    if(!issuer.issued||issuer.liquidation==1||issuer.capitalization<=0)return '?';
    for(unsigned age=1;age<history.prices.size();++age){
        const double previous=history.prices[age];
        if(previous<=0)continue;
        const double delta=std::round(issuer.capitalization/static_cast<double>(issuer.issued))-std::round(previous);
        return delta>0?'+':delta<0?'-':'=';
    }
    return '?';
}
inline bool PriceSupportsHeadline(unsigned id,const clientworld::Company& issuer,const PaperPrices& history){
    const char direction=QuoteDirection(issuer,history);
    switch(id){
    case 88: return direction=='+'||direction=='-';
    case 143: case 231: return direction=='+';
    case 144: case 146: case 229: case 232: case 236: return direction=='-';
    default: return true;
    }
}
struct MarketFeed {
    static constexpr unsigned Limit=16;
    bool ready=false;
    std::vector<Headline> items;
    bool operator==(const MarketFeed&)const=default;
};
struct PublicMarket {
    double nikkei=0,averagePrice=0,level=0,divisor=1;
    unsigned members=0;
    // Same slot order and issuer generations as the enclosing world.
    std::vector<IssuerProfile> profiles;
    std::optional<IndexWeek> dailyIndex; // absent on archived v4 days
    std::optional<std::vector<IssuerResults>> results; // absent on archived v3-v5 days
    std::optional<Reports> reports; // absent on v6 and older archived pages
    std::optional<MarketInputs> inputs; // absent on archived v7 and older pages
    std::optional<std::vector<PaperPrices>> paper; // absent on v8 and older pages
    std::optional<MarketFeed> news; // absent on v9 and older pages
    bool operator==(const PublicMarket&)const=default;
};
// A transport extension only. The durable v5 world/checkpoint bytes are unchanged.
struct Frame {
    clientworld::Snapshot world;
    std::vector<Series> series;
    Page page;
    std::array<double,CommodityCount> prices{};
    double yenPerDollar=0;
    BankTerms bank;
    std::optional<PublicMarket> market; // absent only on archived v3 days
};
bool Valid(const Frame&)noexcept;
std::optional<std::string> Encode(const Frame&)noexcept;
std::optional<Frame> Decode(std::string_view)noexcept;
std::optional<Frame> DecodeArchived(std::string_view)noexcept;
struct History {
    std::uint64_t generation=0;double day=-1;std::array<double,Samples> values{};
    std::bitset<Samples> known;bool Complete()const noexcept{return known.all();}
};
// Detached DATA only: shift known observations by their actual native day;
// missing history stays unknown until an authenticated host page supplies it.
class Assembler {
public:
    bool Merge(const Frame&)noexcept;
    const IssuerHistory& ReportsAt(unsigned slot)const{return reports_.at(slot);}
    const History& Get(unsigned slot)const{return history_.at(slot);}
    void Reset()noexcept;
private:
    clientworld::Key world_{},session_{};std::uint64_t sequence_=0;
    std::array<History,SeriesCount> history_{};
    std::array<IssuerHistory,clientworld::MaxCompanies> reports_{};
};
// Registration can outlast a full rotation of price pages. Keep history
// detached until a verified controller binds. The queue may deliver its
// last pending frame again on that first bind, so keep it one frame back.
class PendingHistory {
public:
    void Observe(const clientworld::Context&,const Frame&);
    void Transfer(const clientworld::Context&,std::uint64_t firstSequence,Assembler&);
private:
    clientworld::Context context_{};
    Assembler history_;
    std::optional<Frame> last_;
};
#ifdef _WIN32
std::optional<Frame> Read(YYTK::YYTKInterface&,DWORD engineThread,std::int64_t controller,
    const clientworld::Snapshot&,std::uint64_t pageOrdinal,const char*& stage)noexcept;
// Sole engine thread, after authenticated shared ApplyHost, outside originals.
// Fixed company and commodity maps only. No packet names, scripts or handles.
class NativeMirror {
public:
    void Begin(PendingHistory& pending,const clientworld::Context& context,std::uint64_t firstSequence){
        Reset();
        pending.Transfer(context,firstSequence,assembler_);
    }
    bool BindEngineThread(DWORD)noexcept;
    bool Apply(YYTK::YYTKInterface&,std::int64_t controller,const Frame&,const clientworld::Clock& guestClock)noexcept;
    // A successful Apply can still be waiting on historical pages. Only
    // count series actually installed and read back for this generation.
    bool HistoryInstalled(const Frame& frame)const noexcept{
        if(frame.series.size()!=frame.world.companies.size()+CommodityCount)return false;
        for(const auto& s:frame.series){
            if(s.slot>=installed_.size()||installed_[s.slot]!=s.generation)return false;
            if(s.slot<CommodityBase&&frame.market&&frame.market->reports){
                const auto& h=assembler_.ReportsAt(s.slot);
                if(h.generation!=s.generation||!h.months.complete||!h.years.complete)return false;
            }
        }
        return true;
    }
    void Reset()noexcept;
    const char* Stage()const noexcept{return stage_;}
private:
    Assembler assembler_;std::array<std::optional<std::uint64_t>,SeriesCount> installed_{};
    unsigned previousCount_=CommodityBase;
    double previousDay_=-1;
    const char* stage_="idle";bool faulted_=false;DWORD thread_=0;
};
#endif
}
