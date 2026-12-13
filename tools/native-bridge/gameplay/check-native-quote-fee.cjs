// Extract the production helpers and actual quote calculation. No native calls.
const fs=require('fs'),path=require('path'),assert=require('assert/strict');
const source=fs.readFileSync(path.join(__dirname,'native-gameplay.cpp'),'utf8');
const wallet=fs.readFileSync(path.join(__dirname,'../client-character/native-client-trade-wallet.cpp'),'utf8');
function extract(text,signature){const start=text.indexOf(signature);assert(start>=0,signature);let at=text.indexOf('{',start),depth=1;const begin=at++;for(;depth;at++){assert(at<text.length);if(text[at]==='{')depth++;if(text[at]==='}')depth--;}return text.slice(start,at);}
const quoteStart=source.indexOf('q.side=side=="buy"?trade::Side::Buy:trade::Side::Sell;');
assert(quoteStart>=0);const quoteEnd=source.indexOf('q.issuedAtMs=',quoteStart);assert(quoteEnd>quoteStart);
const calculation=source.slice(quoteStart,quoteEnd);
assert(calculation.includes('NativeUInt(engine->CallBuiltin("round",{RValue(value)}))'));
assert(source.includes('static constexpr bool FinancialFactoryAvailable=false;'));
const custody=source.slice(source.indexOf('// rounded once to displayed whole yen.'),source.indexOf('std::optional<std::string> Action('));
assert(custody.includes('q.gross=RoundedMoney(observed->unitPrice*static_cast<double>(quantity));q.fee=0;'));
const out=path.join(__dirname,'build/quote-fee');fs.mkdirSync(out,{recursive:true});
const cpp=String.raw`
#include "../../../ledger/trade-domain.hpp"
#include "../../../ledger/shared-stock-custody.hpp"
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>
namespace trade=stonks::trade;namespace custody=stonks::custody;
unsigned checks=0;void Check(bool b,const char* s){++checks;if(!b)throw std::runtime_error(s);}
void Need(bool b){if(!b)throw 1;}
template<class F>bool Throws(F f){try{f();return false;}catch(...){return true;}}
enum Kind{VALUE_REAL,VALUE_INT32,VALUE_INT64,VALUE_BOOL,VALUE_STRING,VALUE_REF};
struct RValue{Kind m_Kind=VALUE_REAL;double m_Real=0;std::int32_t m_i32=0;std::int64_t m_i64=0;explicit RValue(double x=0):m_Real(x){}std::int64_t ToInt64()const{return m_i64;}};
`+[extract(source,'std::uint64_t Money('),extract(source,'std::uint64_t NativeUInt('),extract(source,'std::uint64_t RoundedMoney('),extract(source,'std::uint64_t RegularLongFee('),extract(wallet,'std::optional<std::uint64_t> LocalFee(')].join('\n')+String.raw`
struct Engine{unsigned calls=0;double input=0;RValue result;bool fail=false;
 RValue CallBuiltin(const char* name,std::initializer_list<RValue> args){Check(std::string(name)=="round"&&args.size()==1,"actual callsite uses native round with one argument");++calls;input=args.begin()->m_Real;if(fail)throw 1;return result;}};
struct Observation{double unitPrice=1,commission=.99;};
struct Quote{trade::Side side=trade::Side::Buy;std::uint64_t gross=0,fee=0;};
Quote Calculate(Engine* engine,Observation* observed,std::string side,std::uint64_t quantity){Quote q;
`+calculation+String.raw`
 return q;}
int main(){try{
 Engine e;Observation o{18276,.9877098834235221};e.fail=true;auto q=Calculate(&e,&o,"buy",1);Check(q.gross==18276&&q.fee==0&&e.calls==0,"Buy regression: no 18051 fee or round call");
 e.fail=false;e.result=RValue(18854);o.unitPrice=19089;q=Calculate(&e,&o,"sell",1);Check(q.gross==19089&&q.fee==235&&q.gross-q.fee==18854&&e.calls==1,"Sale regression: retained proceeds rather than fee rate");Check(e.input==19089*o.commission,"native round receives gross times retained fraction");
 o={100.25,.5};e.result=RValue(100);q=Calculate(&e,&o,"sell",2);Check(q.gross==201&&q.fee==101,"gross policy retained and net rounding distinct from fee rounding");Check(e.input==100.5,"rounded whole gross is the retained-fraction input");
 e.result.m_Kind=VALUE_INT32;e.result.m_i32=101;q=Calculate(&e,&o,"sell",2);Check(q.fee==100,"native INT32 integral round output accepted");e.result.m_Kind=VALUE_INT64;e.result.m_i64=101;q=Calculate(&e,&o,"sell",2);Check(q.fee==100,"native INT64 integral round output accepted");
 for(auto kind:{VALUE_BOOL,VALUE_STRING,VALUE_REF}){e.result.m_Kind=kind;Check(Throws([&]{Calculate(&e,&o,"sell",2);}),"wrong-kind round output rejected");}
 for(double bad:{-1.,.5,202.,static_cast<double>(INFINITY),static_cast<double>(NAN)}){e.result=RValue(bad);Check(Throws([&]{Calculate(&e,&o,"sell",2);}),"invalid net cannot publish quote");}
 e.fail=true;Check(Throws([&]{Calculate(&e,&o,"sell",2);}),"native round failure cannot publish quote");
 const auto rounded=[](double x){return std::nearbyint(x);};
 for(auto gross:{1ULL,2ULL,600ULL,19089ULL,9007199254740991ULL})for(double retained:{0.,.5,.92,.9877098834235221,1.})for(auto side:{trade::Side::Buy,trade::Side::Sell}){
  auto actual=RegularLongFee(gross,retained,side,rounded);auto expected=LocalFee(gross,retained,side==trade::Side::Buy?custody::Side::Buy:custody::Side::Sell,rounded);Check(expected&&actual==*expected,"authoritative calculation matches proven wallet fee semantics");}
 Check(RegularLongFee(1,.5,trade::Side::Sell,rounded)==1,"round net first: ties-even result differs from rounding fee");
 Check(RegularLongFee(600,0,trade::Side::Sell,rounded)==600&&RegularLongFee(600,1,trade::Side::Sell,rounded)==0,"retained endpoint semantics");
 for(double bad:{-.01,1.01,static_cast<double>(INFINITY),static_cast<double>(NAN)})Check(Throws([&]{RegularLongFee(600,bad,trade::Side::Sell,rounded);}),"invalid retained fraction rejected");
 Check(Throws([&]{RegularLongFee(0,.99,trade::Side::Buy,rounded);}),"zero gross rejected");Check(Throws([&]{RegularLongFee(trade::Max+1,.99,trade::Side::Buy,rounded);}),"overflow gross rejected");Check(Throws([&]{RegularLongFee(600,.99,static_cast<trade::Side>(99),rounded);}),"unknown side rejected");Check(Throws([&]{RegularLongFee(600,.99,trade::Side::Sell,{});}),"missing rounding provider rejected");
 std::cout<<"PASS "<<checks<<" extracted production quote-fee checks; no native execution or authority grants\n";return 0;
 }catch(const std::exception& ex){std::cerr<<"FAIL "<<ex.what()<<"\n";return 1;}catch(...){std::cerr<<"FAIL unexpected production rejection\n";return 1;}}
`;
fs.writeFileSync(path.join(out,'quote-fee-check.cpp'),cpp);
console.log('PASS quote callsite/native-round, dormant factory and custody-zero-fee source guards; fixture generated');
