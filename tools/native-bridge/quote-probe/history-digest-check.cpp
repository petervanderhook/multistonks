#include "history-digest.hpp"
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using stonks::quoteprobe::detail::HistoryDigest;
using Digest=std::array<unsigned char,32>;
unsigned checks=0;
void Check(bool b){++checks;if(!b)throw std::runtime_error("history digest check failed");}
void Number(std::vector<unsigned char>& bytes,std::uint64_t value){for(unsigned i=0;i<8;++i)bytes.push_back(static_cast<unsigned char>(value>>(8*i)));}
Digest Large(unsigned changed=0,bool swapped=false){
    HistoryDigest digest(2246); // Current native save's history exceeds old2048.
    for(unsigned i=0;i<2246;++i){
        auto value=i;
        if(swapped&&i==2100)value=2101;else if(swapped&&i==2101)value=2100;
        if(changed&&i==2100)value+=changed;
        const std::array<unsigned char,4> row{static_cast<unsigned char>(value),static_cast<unsigned char>(value>>8),0,255};
        Check(digest.Add(row));
    }
    const auto result=digest.Finish();Check(result.has_value());return *result;
}
int main(){try{
    // Independent encoding plus OS one-shot SHA verifies all domain, row
    // count, length and content bytes, rather than comparing two stream runs.
    const std::vector<std::vector<unsigned char>> rows{{1,2,3},{},{4,0,255}};
    const std::string domain="STONKS-QUOTE-HISTORY-v1";
    std::vector<unsigned char> bytes(domain.begin(),domain.end());Number(bytes,rows.size());
    HistoryDigest digest(rows.size());
    for(const auto& row:rows){Number(bytes,row.size());bytes.insert(bytes.end(),row.begin(),row.end());Check(digest.Add(row));}
    Digest expected{};Check(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,bytes.data(),static_cast<ULONG>(bytes.size()),expected.data(),static_cast<ULONG>(expected.size()))>=0);
    const auto observed=digest.Finish();Check(observed&&*observed==expected);Check(!digest.Finish());Check(!digest.Add({}));
    const auto original=Large();Check(original!=Large(1));Check(original!=Large(0,true));Check(original==Large());
    HistoryDigest missing(2);Check(missing.Add({}));Check(!missing.Finish());Check(!missing.Add({}));
    HistoryDigest extra(0);Check(!extra.Add({}));Check(!extra.Finish());
    HistoryDigest tooMany(HistoryDigest::MaxEntries+1);Check(!tooMany.Add({}));Check(!tooMany.Finish());
    HistoryDigest maximum(HistoryDigest::MaxEntries);for(std::size_t i=0;i<HistoryDigest::MaxEntries;++i)Check(maximum.Add({}));Check(maximum.Finish().has_value());
    std::vector<unsigned char> chunk(HistoryDigest::MaxEntryBytes,7);
    HistoryDigest capacity(4);for(unsigned i=0;i<4;++i)Check(capacity.Add(chunk));Check(capacity.Finish().has_value());
    HistoryDigest overflow(5);for(unsigned i=0;i<4;++i)Check(overflow.Add(chunk));Check(!overflow.Add(std::array<unsigned char,1>{0}));Check(!overflow.Finish());
    chunk.push_back(7);HistoryDigest giant(1);Check(!giant.Add(chunk));Check(!giant.Finish());
    const std::array<unsigned char,2> ab{1,2};const std::array<unsigned char,1> a{1},b{2};
    HistoryDigest split(2),joined(2);Check(split.Add(a)&&split.Add(b)&&joined.Add(ab)&&joined.Add({}));Check(split.Finish()!=joined.Finish());
    std::cout<<"PASS "<<checks<<" complete history hashing, late-row mutation/order, length/count and memory boundaries\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
