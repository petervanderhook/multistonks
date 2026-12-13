#include "starting-cash.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

namespace stonks::onboarding {
namespace {
bool KeyValid(const Key& key) { return std::any_of(key.begin(),key.end(),[](auto b){return b!=0;}); }
int Days(int year,int month) {
    constexpr int days[]{31,28,31,30,31,30,31,31,30,31,30,31};
    return days[month-1]+(month==2 && year%4==0 && (year%100!=0 || year%400==0));
}
bool ConfigValid(const Config& c) {
    return KeyValid(c.world) && ValidDate(c.start) && c.start.year<9999
        && c.baseCash>0 && c.baseCash<=MaxMoney && c.ruleRevision==RuleRevision;
}
std::optional<Market> Canonical(const Market& m) {
    if (!ValidDate(m.date) || m.revision>MaxMoney || m.companies.empty() || m.companies.size()>30) return {};
    Market copy=m;
    for (const auto& p:copy.companies)
        if (!KeyValid(p.company) || !std::isfinite(p.unitPrice) || p.unitPrice<=0
            || p.unitPrice>static_cast<double>(MaxMoney)) return {};
    std::sort(copy.companies.begin(),copy.companies.end(),[](const auto& a,const auto& b){return a.company<b.company;});
    for (std::size_t i=1;i<copy.companies.size();++i)
        if (copy.companies[i-1].company==copy.companies[i].company) return {};
    return copy;
}
bool Valid(const Policy& p) {
    if (!ConfigValid(p.config)) return false;
    const auto boundary=MonthBoundary(p.config.start);
    if (p.latest) {
        auto m=Canonical(*p.latest);
        if (!m || *m!=*p.latest || m->date<p.config.start) return false;
    }
    if (p.reference) {
        auto r=Canonical(*p.reference);
        if (!r || *r!=*p.reference || r->date!=boundary || !p.latest
            || p.latest->date<boundary || p.latest->revision<r->revision
            || (p.latest->revision==r->revision && *p.latest!=*r)) return false;
    } else if (p.latest && p.latest->date>=boundary) return false;
    return true;
}
// Exact nonnegative integers in units of 2^-1074 (the smallest binary64
// subnormal). At most30 prices <=2^53, times cash <=2^53 and count <=30
// require fewer than1200 bits. 2048 bits leaves a checked fixed bound.
struct Big {
    std::array<std::uint32_t,64> words{};
    int Compare(const Big& b) const {
        for (std::size_t i=words.size();i-->0;) if(words[i]!=b.words[i]) return words[i]<b.words[i]?-1:1;
        return 0;
    }
    bool Add(const Big& b) {
        std::uint64_t carry=0;
        for(std::size_t i=0;i<words.size();++i) {auto n=static_cast<std::uint64_t>(words[i])+b.words[i]+carry;words[i]=static_cast<std::uint32_t>(n);carry=n>>32;}
        return carry==0;
    }
    bool Shift(unsigned bits) {
        Big next;
        const auto whole=bits/32,part=bits%32;
        for(std::size_t i=0;i<words.size();++i) if(words[i]) {
            if(i+whole>=words.size()) return false;
            next.words[i+whole]|=words[i]<<part;
            if(part) {auto high=words[i]>>(32-part);if(high) {if(i+whole+1>=words.size())return false;next.words[i+whole+1]|=high;}}
        }
        *this=next;return true;
    }
    bool Multiply(std::uint64_t by) {
        Big low=*this,high=*this;
        auto small=[](Big& n,std::uint32_t v) {
            std::uint64_t carry=0;
            for(auto& word:n.words){auto x=static_cast<std::uint64_t>(word)*v+carry;word=static_cast<std::uint32_t>(x);carry=x>>32;}
            return carry==0;
        };
        if(!small(low,static_cast<std::uint32_t>(by)) || !small(high,static_cast<std::uint32_t>(by>>32))
            || !high.Shift(32) || !low.Add(high))return false;
        *this=low;return true;
    }
    void Subtract(const Big& b) { // caller proves *this>=b
        std::uint64_t borrow=0;
        for(std::size_t i=0;i<words.size();++i){auto sub=static_cast<std::uint64_t>(b.words[i])+borrow;auto old=words[i];words[i]=static_cast<std::uint32_t>(static_cast<std::uint64_t>(old)-sub);borrow=old<sub;}
    }
};
std::optional<Big> Sum(const Market& market) {
    Big total;
    for(const auto& price:market.companies) {
        const auto raw=std::bit_cast<std::uint64_t>(price.unitPrice);
        const auto exponent=static_cast<unsigned>((raw>>52)&2047);
        auto significand=raw&0x000fffffffffffffULL;
        if(exponent)significand|=1ULL<<52;
        Big n;n.words[0]=static_cast<std::uint32_t>(significand);n.words[1]=static_cast<std::uint32_t>(significand>>32);
        if(!n.Shift(exponent?exponent-1:0) || !total.Add(n))return {};
    }
    return total;
}
void Put(std::string& b,std::uint64_t n,unsigned bytes) {for(unsigned i=0;i<bytes;++i)b+=static_cast<char>((n>>(i*8))&255);}
void PutDate(std::string& b,Date d){Put(b,d.year,2);Put(b,d.month,1);Put(b,d.day,1);}
void PutMarket(std::string& b,const std::optional<Market>& market) {
    Put(b,market.has_value(),1);if(!market)return;
    Put(b,market->revision,8);PutDate(b,market->date);Put(b,market->companies.size(),1);
    for(const auto& row:market->companies){b.append(reinterpret_cast<const char*>(row.company.data()),16);Put(b,std::bit_cast<std::uint64_t>(row.unitPrice),8);}
}
struct Reader {
    std::string_view bytes;std::size_t pos=0;bool good=true;
    std::uint64_t Get(unsigned n){if(n>bytes.size()-pos){good=false;return 0;}std::uint64_t v=0;for(unsigned i=0;i<n;++i)v|=static_cast<std::uint64_t>(static_cast<unsigned char>(bytes[pos++]))<<(i*8);return v;}
    Key Id(){Key k{};for(auto& b:k)b=static_cast<unsigned char>(Get(1));return k;}
    Date Day(){Date d;d.year=static_cast<int>(Get(2));d.month=static_cast<int>(Get(1));d.day=static_cast<int>(Get(1));return d;}
    std::optional<Market> Mark(){auto exists=Get(1);if(exists>1){good=false;return {};}if(!exists)return {};Market m;m.revision=Get(8);m.date=Day();auto count=Get(1);if(!count||count>30){good=false;return {};}for(std::size_t i=0;i<count;++i){auto id=Id();auto price=std::bit_cast<double>(Get(8));m.companies.push_back({id,price});}return m;}
};
}
bool ValidDate(Date d) noexcept {return d.year>=1&&d.year<=9999&&d.month>=1&&d.month<=12&&d.day>=1&&d.day<=Days(d.year,d.month);}
Date MonthBoundary(Date d) noexcept {if(!ValidDate(d)||d.year==9999)return {};if(++d.month==13){d.month=1;++d.year;}d.day=std::min(d.day,Days(d.year,d.month));return d;}
std::optional<Policy> Configure(const Config& config){if(!ConfigValid(config))return {};return Policy{config,{},{}};}
Code Observe(Policy& policy,const Market& market) {
    if(!Valid(policy))return Code::InvalidPolicy;
    auto next=Canonical(market);if(!next)return Code::InvalidMarket;
    if(next->date<policy.config.start)return Code::InvalidDate;
    if(policy.latest) {
        if(next->revision==policy.latest->revision)return *next==*policy.latest?Code::Duplicate:Code::StaleMarket;
        if(next->revision<policy.latest->revision || next->date<=policy.latest->date)return Code::StaleMarket;
    }
    const auto boundary=MonthBoundary(policy.config.start);
    if(!policy.reference && next->date>boundary)return Code::ReferenceMissing;
    if(!policy.reference && next->date==boundary)policy.reference=*next;
    policy.latest=std::move(next);return Code::Accepted;
}
Grant StartingCash(const Policy& policy) {
    if(!Valid(policy))return {};
    if(!policy.reference)return {Code::Accepted,policy.config.baseCash,false};
    auto numerator=Sum(*policy.latest),denominator=Sum(*policy.reference);
    if(!numerator||!denominator || !numerator->Multiply(policy.config.baseCash)
        || !numerator->Multiply(policy.reference->companies.size()) || !denominator->Multiply(policy.latest->companies.size()))return {Code::Overflow};
    // Binary search the exact floor. Compare bounded products instead of
    // converting either mean to double or overflowing an intermediate int64.
    std::uint64_t lo=0,hi=MaxMoney;
    while(lo<hi){auto mid=lo+(hi-lo+1)/2;auto trial=*denominator;if(!trial.Multiply(mid))return {Code::Overflow};if(trial.Compare(*numerator)<=0)lo=mid;else hi=mid-1;}
    auto floorProduct=*denominator;if(!floorProduct.Multiply(lo))return {Code::Overflow};
    auto remainder=*numerator;remainder.Subtract(floorProduct);if(!remainder.Multiply(2))return {Code::Overflow};
    if(remainder.Compare(*denominator)>=0){if(lo==MaxMoney)return {Code::Overflow};++lo;}
    return {Code::Accepted,lo,true};
}
std::optional<std::string> Encode(const Policy& policy) {
    if(!Valid(policy))return {};std::string b="SCG1";
    b.append(reinterpret_cast<const char*>(policy.config.world.data()),16);PutDate(b,policy.config.start);
    Put(b,policy.config.baseCash,8);Put(b,policy.config.ruleRevision,4);PutMarket(b,policy.reference);PutMarket(b,policy.latest);return b;
}
std::optional<Policy> Decode(std::string_view bytes) {
    if(bytes.size()<38||bytes.size()>1504||bytes.substr(0,4)!="SCG1")return {};
    Reader r{bytes,4};Policy p;p.config.world=r.Id();p.config.start=r.Day();p.config.baseCash=r.Get(8);p.config.ruleRevision=static_cast<unsigned>(r.Get(4));p.reference=r.Mark();p.latest=r.Mark();
    if(!r.good||r.pos!=bytes.size()||!Valid(p))return {};return p;
}
const char* CodeName(Code c)noexcept {switch(c){case Code::Accepted:return "Accepted";case Code::Duplicate:return "Duplicate";case Code::InvalidConfig:return "InvalidConfig";case Code::InvalidDate:return "InvalidDate";case Code::InvalidMarket:return "InvalidMarket";case Code::StaleMarket:return "StaleMarket";case Code::ReferenceMissing:return "ReferenceMissing";case Code::Overflow:return "Overflow";default:return "InvalidPolicy";}}
}
