#include "opening-codec.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <string_view>
#include <utility>
namespace stonks::initialization {
namespace {
bool KeyValid(const Key& key){return std::any_of(key.begin(),key.end(),[](auto byte){return byte!=0;});}
bool Amount(double value){return std::isfinite(value)&&value>=0&&value<=static_cast<double>(MaxExact);}
bool Count(std::uint64_t value){return value<=MaxExact;}
bool Valid(const ActorRecord& record){
    if(!record.approved||!record.initialized||record.spendable||record.revision!=0||!record.creationNonce
        ||!Count(record.creationNonce)||!Count(record.capturedHostTick)||!KeyValid(record.session)||!KeyValid(record.identity)||!KeyValid(record.seedId))return false;
    const auto& s=record.opening;
    if(!Amount(s.cash)||s.cash<=0||s.debt!=0||s.income!=0||s.spending!=0
        ||!std::isfinite(s.commission)||s.commission<=0||s.commission>1
        ||!std::isfinite(s.shortMultiplier)||s.shortMultiplier<=0||s.shortMultiplier>1
        ||s.quoteBonus!=0||s.nativeTimer!=0||s.newgameFirstTurn!=1||s.newday!=1
        ||s.backingCapacity!=Slots||s.selectedTraits||s.ownedHouses||s.ownedCars||s.logEntries
        ||!s.derivedQuoteInputsVerified||!s.eligibilityVerified||!s.ordinaryAccess)return false;
    for(const auto* values:{&s.holdings,&s.average,&s.purchased,&s.companySpending,&s.perkLimit,&s.shortOwned,&s.borrowed})
        for(double value:*values)if(value!=0)return false; // includes NaN/infinity rejection
    for(double value:s.regulatoryLimit)if(value!=50000)return false;
    for(double value:s.character)if(!Amount(value))return false;
    return true;
}
struct Bad {};
struct Json {
    std::string text;
    void Add(std::string_view value){if(value.size()>MaxOpeningBytes-text.size())throw Bad{};text.append(value);}
    void Integer(std::uint64_t value){char buffer[32];auto converted=std::to_chars(buffer,buffer+sizeof(buffer),value);if(converted.ec!=std::errc{})throw Bad{};Add({buffer,static_cast<std::size_t>(converted.ptr-buffer)});}
    void Number(double value){
        if(!std::isfinite(value))throw Bad{};char buffer[64];
        auto converted=std::to_chars(buffer,buffer+sizeof(buffer),value,std::chars_format::general,std::numeric_limits<double>::max_digits10);
        if(converted.ec!=std::errc{})throw Bad{};Add({buffer,static_cast<std::size_t>(converted.ptr-buffer)});
    }
    void Hex(const Key& key){constexpr char digits[]="0123456789abcdef";char buffer[32];for(std::size_t i=0;i<key.size();++i){buffer[2*i]=digits[key[i]>>4];buffer[2*i+1]=digits[key[i]&15];}Add("\"");Add({buffer,sizeof(buffer)});Add("\"");}
    template<std::size_t N>void Array(const std::array<double,N>& values){Add("[");for(std::size_t i=0;i<N;++i){if(i)Add(",");Number(values[i]);}Add("]");}
};
}
std::optional<std::string> EncodeOpening(const ActorRecord& record){
    if(!Valid(record))return std::nullopt;
    try{
        Json json;json.text.reserve(4096);const auto& s=record.opening;
        json.Add("{\"schema\":1,\"state\":\"initialized_nonspendable\",\"session\":");json.Hex(record.session);
        json.Add(",\"identity\":");json.Hex(record.identity);json.Add(",\"seed\":");json.Hex(record.seedId);
        json.Add(",\"revision\":");json.Integer(record.revision);json.Add(",\"creationNonce\":");json.Integer(record.creationNonce);
        json.Add(",\"capturedHostTick\":");json.Integer(record.capturedHostTick);
        json.Add(",\"approved\":true,\"initialized\":true,\"spendable\":false,\"opening\":{");
        json.Add("\"cash\":");json.Number(s.cash);json.Add(",\"debt\":");json.Number(s.debt);json.Add(",\"income\":");json.Number(s.income);json.Add(",\"spending\":");json.Number(s.spending);
        json.Add(",\"commission\":");json.Number(s.commission);json.Add(",\"shortMultiplier\":");json.Number(s.shortMultiplier);json.Add(",\"quoteBonus\":");json.Number(s.quoteBonus);
        json.Add(",\"nativeTimer\":");json.Number(s.nativeTimer);json.Add(",\"newgameFirstTurn\":");json.Number(s.newgameFirstTurn);json.Add(",\"newday\":");json.Number(s.newday);
        json.Add(",\"holdings\":");json.Array(s.holdings);json.Add(",\"average\":");json.Array(s.average);json.Add(",\"purchased\":");json.Array(s.purchased);
        json.Add(",\"companySpending\":");json.Array(s.companySpending);json.Add(",\"perkLimit\":");json.Array(s.perkLimit);json.Add(",\"regulatoryLimit\":");json.Array(s.regulatoryLimit);
        json.Add(",\"shortOwned\":");json.Array(s.shortOwned);json.Add(",\"borrowed\":");json.Array(s.borrowed);json.Add(",\"character\":");json.Array(s.character);
        json.Add(",\"backingCapacity\":");json.Integer(s.backingCapacity);json.Add(",\"selectedTraits\":");json.Integer(s.selectedTraits);
        json.Add(",\"ownedHouses\":");json.Integer(s.ownedHouses);json.Add(",\"ownedCars\":");json.Integer(s.ownedCars);json.Add(",\"logEntries\":");json.Integer(s.logEntries);
        json.Add(",\"derivedQuoteInputsVerified\":true,\"eligibilityVerified\":true,\"ordinaryAccess\":true}}");
        return std::move(json.text);
    }catch(...){return std::nullopt;}
}
}
