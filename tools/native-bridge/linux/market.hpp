#pragma once
#include "../gameplay/native-company-charts.hpp"
#include <charconv>
#include <stdexcept>

namespace stonks::linuxclient {
// Return only validated data. The client script chooses all destination fields.
inline std::string MarketData(const companycharts::Frame& source) {
    const auto& frame=source.world;
    std::string out;
    auto number=[&](auto n) {
        char b[64];
        auto result=std::to_chars(b,b+sizeof b,n);
        if (result.ec!=std::errc{}) throw std::runtime_error("number");
        out.append(b,result.ptr);
    };
    auto text=[&](std::string_view s) {
        constexpr char hex[]="0123456789abcdef";
        out+='"';
        for (unsigned char c:s) {
            if (c<32) {
                out+="\\u00";
                out+=hex[c>>4]; out+=hex[c&15];
            } else {
                if (c=='"' || c=='\\') out+='\\';
                out+=c;
            }
        }
        out+='"';
    };
    const auto& clock=frame.clock;
    out="{\"seq\":"; number(frame.sequence);
    out+=",\"year\":"; number(clock.year);
    out+=",\"month\":"; number(clock.month);
    out+=",\"day\":"; number(clock.day);
    out+=",\"weekday\":"; number(clock.weekday);
    out+=",\"fraction\":"; number(clock.nativeDateTime-clock.nativeDate);
    out+=",\"timer\":"; number(clock.timer);
    out+=",\"closed\":"; number(clock.marketClosed);
    out+=",\"market\":"; number(frame.market);
    out+=",\"trend\":"; number(frame.trend);
    out+=",\"cpi\":"; number(frame.cpiRate);
    out+=",\"tax\":"; number(frame.incomeTax);
    out+=",\"yen\":"; number(source.yenPerDollar);
    const auto& bank=source.bank;
    out+=",\"bank\":["; number(bank.base);
    out+=','; number(bank.rate);
    out+=','; number(bank.bondIndex);
    out+=','; number(bank.days);
    out+=','; number(bank.nextReview);
    for (auto factor:bank.depositFactors) { out+=','; number(factor); }
    out+=']';
    if (source.market) {
        const auto& m=*source.market;
        if (m.inputs) {
            out+=",\"inputs\":[";
            bool first=true;
            companycharts::VisitMarketColumns(*m.inputs,[&](const char*,const auto& values) {
                if (!first) out+=',';
                first=false;
                out+='[';
                for (std::size_t i=0;i<values.size();++i) {
                    if (i) out+=',';
                    number(values[i]);
                }
                out+=']';
            });
            companycharts::VisitCpi(*m.inputs,[&](const char*,double value) {
                out+=','; number(value);
            });
            out+=']';
        }
        out+=",\"nikkei\":"; number(m.nikkei);
        out+=",\"average\":"; number(m.averagePrice);
        out+=",\"members\":"; number(m.members);
        out+=",\"level\":"; number(m.level);
        out+=",\"divisor\":"; number(m.divisor);
        out+=",\"week\":[";
        if (m.dailyIndex) {
            for (std::size_t i=0;i<m.dailyIndex->size();++i) {
                if (i) out+=',';
                number((*m.dailyIndex)[i]);
            }
        }
        out+=']';
    }
    out+=",\"companies\":[";
    for (const auto& company:frame.companies) {
        if (company.slot) out+=',';
        out+='['; text(company.name);
        out+=','; number(company.issued);
        out+=','; number(company.capitalization);
        out+=','; number(company.reportedPrice);
        out+=','; number(company.liquidation);
        out+=','; number(company.custodyBase);
        out+=','; number(company.reserves);
        out+=','; number(company.points);
        out+=",[";
        bool first=true;
        for (const auto& cell:company.character) {
            if (!first) out+=',';
            if (cell.text) text(cell.value);
            else number(cell.number);
            first=false;
        }
        out+="],"; number(company.generation);
        const auto& profile=source.market.value().profiles.at(company.slot);
        out+=','; number(profile.sector);
        out+=','; number(profile.founded);
        if (source.market->results) {
            const auto& result=source.market->results->at(company.slot);
            out+=','; number(result.profit);
            out+=','; number(result.profitEffect);
            out+=','; number(result.hype);
            out+=','; number(result.hypeEffect);
            out+=','; number(result.dailyEarnings);
        }
        out+=']';
    }
    out+=']';
    if (source.market->reports) {
        out+=",\"monthly\":[";
        bool first=true;
        for (const auto& reports:source.market->reports->issuers) {
            if (!first) out+=',';
            first=false;
            out+='[';
            if (!reports.months.rows.empty()) {
                const auto& m=reports.months.rows.back();
                number(m.year); out+=','; number(m.month);
                out+=','; number(m.price); out+=','; number(m.stockValue);
                out+=','; number(m.shareCount); out+=','; number(m.netProfit);
            }
            out+=']';
        }
        out+=']';
    }
    out+='}';
    return out;
}
}
