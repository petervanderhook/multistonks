#include "trade-domain.hpp"
#include <algorithm>
#include <limits>

namespace stonks::trade {
namespace {
template<class T>bool Nonzero(const T& v){return std::any_of(v.begin(),v.end(),[](auto b){return b!=0;});}
struct Invalid {};
void Need(bool value){if(!value)throw Invalid{};}
struct Writer {
    std::string bytes;
    void Num(std::uint64_t n,unsigned width=8){for(unsigned i=0;i<width;++i)bytes.push_back(static_cast<char>((n>>(8*i))&255));}
    template<class T>void Fixed(const T& v){bytes.append(reinterpret_cast<const char*>(v.data()),v.size());}
};
struct Reader {
    std::string_view bytes;std::size_t pos=0;
    std::uint64_t Num(unsigned width=8){Need(pos<=bytes.size()&&width<=bytes.size()-pos);std::uint64_t v=0;
        for(unsigned i=0;i<width;++i)v|=static_cast<std::uint64_t>(static_cast<unsigned char>(bytes[pos++]))<<(8*i);return v;}
    template<std::size_t N>std::array<unsigned char,N> Fixed(){Need(pos<=bytes.size()&&N<=bytes.size()-pos);std::array<unsigned char,N> v{};
        std::copy_n(reinterpret_cast<const unsigned char*>(bytes.data()+pos),N,v.begin());pos+=N;return v;}
};
bool SideValid(Side side){return side==Side::Buy||side==Side::Sell;}
// Exact floor(a*b/divisor), with b<=divisor and a/divisor<=Max. Partial
// remainders are below3*Max, so no128-bit/floating monetary arithmetic is used.
std::uint64_t Proportional(std::uint64_t a,std::uint64_t b,std::uint64_t divisor){
    Need(divisor&&b<=divisor&&a<=Max);std::uint64_t result=0,remainder=0;
    for(int bit=52;bit>=0;--bit){result*=2;remainder*=2;if((b>>bit)&1)remainder+=a;result+=remainder/divisor;remainder%=divisor;}
    Need(result<=a);return result;
}
}
bool Valid(const FinancialState& state)noexcept{
    if(!state.incarnation||state.incarnation>Max||state.cash>Max||state.debt>Max||state.positions.size()>MaxPositions)return false;
    for(std::size_t i=0;i<state.positions.size();++i){const auto& p=state.positions[i];
        if(!Nonzero(p.issuer)||!p.quantity||p.quantity>Max||p.costBasis>Max||(i&&!(state.positions[i-1].issuer<p.issuer)))return false;}
    return true;
}
std::optional<std::string> Encode(const FinancialState& state){
    try{Need(Valid(state));Writer w;w.bytes="TFIN1";w.Num(FinancialSchema,1);w.Num(0,1); // no whole-actor/Ready claims
        w.Num(state.incarnation);w.Num(state.cash);w.Num(state.debt);w.Num(state.positions.size(),4);
        for(const auto& p:state.positions){w.Fixed(p.issuer);w.Num(p.quantity);w.Num(p.costBasis);}return w.bytes;
    }catch(...){return {};}
}
std::optional<FinancialState> Decode(std::string_view bytes){
    try{Need(bytes.size()>=35&&bytes.size()<=35+32*MaxPositions&&bytes.starts_with("TFIN1"));Reader r{bytes,5};
        Need(r.Num(1)==FinancialSchema&&r.Num(1)==0);FinancialState state;state.incarnation=r.Num();state.cash=r.Num();state.debt=r.Num();
        auto count=r.Num(4);Need(count<=MaxPositions);for(std::size_t i=0;i<count;++i)state.positions.push_back({r.Fixed<16>(),r.Num(),r.Num()});
        Need(r.pos==bytes.size());auto canonical=Encode(state);Need(canonical&&*canonical==bytes);return state;
    }catch(...){return {};}
}
bool ValidContext(const Context& c)noexcept{return Nonzero(c.session)&&Nonzero(c.world)&&Nonzero(c.player);}
bool ValidIntent(const Intent& i)noexcept{return i.requestId&&i.requestId<=Max&&i.incarnation&&i.incarnation<=Max
    &&i.actorRevision<Max&&i.worldRevision<Max&&i.marketRevision&&i.marketRevision<=Max&&i.issuerRevision&&i.issuerRevision<Max
    &&Nonzero(i.issuer)&&Nonzero(i.quote)&&i.quantity&&i.quantity<=Max&&SideValid(i.side);}
bool ValidQuote(const Quote& q)noexcept{
    return ValidContext(q.context)&&Nonzero(q.id)&&Nonzero(q.issuer)&&Nonzero(q.nativeInputFingerprint)&&q.incarnation&&q.incarnation<=Max
        &&q.actorRevision<Max&&q.worldRevision<Max&&q.marketRevision&&q.marketRevision<=Max&&q.issuerRevision&&q.issuerRevision<Max
        &&q.quantity&&q.quantity<=Max&&q.gross&&q.gross<=Max&&q.fee<=Max&&q.issuedAtMs<=Max&&q.expiresAtMs<=Max
        &&q.expiresAtMs>=q.issuedAtMs&&q.expiresAtMs-q.issuedAtMs<=30000&&SideValid(q.side)
        &&(q.side==Side::Buy?q.fee<=Max-q.gross:q.fee<=q.gross);
}
std::string RequestFrame(const Context& context,const Intent& intent){
    Need(ValidContext(context)&&ValidIntent(intent));Writer w;w.bytes="STONKS-REGULAR-LONG-TRADE-v1";
    w.Fixed(context.session);w.Fixed(context.world);w.Fixed(context.player);
    w.Num(intent.requestId);w.Num(intent.incarnation);w.Num(intent.actorRevision);w.Num(intent.worldRevision);w.Num(intent.marketRevision);w.Num(intent.issuerRevision);
    w.Fixed(intent.issuer);w.Fixed(intent.quote);w.Num(intent.quantity);w.Num(static_cast<unsigned>(intent.side),1);return w.bytes;
}
std::optional<std::string> EncodeQuote(const Quote& q){
    try{Need(ValidQuote(q));Writer w;w.bytes="TQU1";w.Fixed(q.context.session);w.Fixed(q.context.world);w.Fixed(q.context.player);w.Fixed(q.id);w.Fixed(q.issuer);
        for(auto n:{q.incarnation,q.actorRevision,q.worldRevision,q.marketRevision,q.issuerRevision,q.quantity,q.gross,q.fee,q.issuedAtMs,q.expiresAtMs})w.Num(n);
        w.Fixed(q.nativeInputFingerprint);w.Num(static_cast<unsigned>(q.side),1);return w.bytes;
    }catch(...){return {};}
}
std::optional<Quote> DecodeQuote(std::string_view bytes){
    try{Need(bytes.size()==197&&bytes.starts_with("TQU1"));Reader r{bytes,4};Quote q;q.context={r.Fixed<16>(),r.Fixed<16>(),r.Fixed<16>()};q.id=r.Fixed<16>();q.issuer=r.Fixed<16>();
        q.incarnation=r.Num();q.actorRevision=r.Num();q.worldRevision=r.Num();q.marketRevision=r.Num();q.issuerRevision=r.Num();q.quantity=r.Num();q.gross=r.Num();q.fee=r.Num();q.issuedAtMs=r.Num();q.expiresAtMs=r.Num();
        q.nativeInputFingerprint=r.Fixed<32>();q.side=static_cast<Side>(r.Num(1));Need(r.pos==bytes.size());auto canonical=EncodeQuote(q);Need(canonical&&*canonical==bytes);return q;
    }catch(...){return {};}
}
Mutation Apply(const FinancialState& before,const IssuerState& issuer,const Quote& q){
    Mutation result;result.state=before;result.available=issuer.available;
    if(!Valid(before)||!ValidQuote(q)||!Nonzero(issuer.id)||issuer.issued>Max||issuer.ordinaryLongLimit>Max||issuer.outsideOwned>issuer.issued||issuer.available>issuer.issued-issuer.outsideOwned)return result;
    if(before.incarnation!=q.incarnation){result.outcome=Outcome::RetiredCharacter;return result;}
    if(issuer.id!=q.issuer||issuer.revision!=q.issuerRevision){result.outcome=Outcome::StaleIssuer;return result;}
    if(!issuer.active){result.outcome=Outcome::IssuerUnavailable;return result;}
    auto position=std::lower_bound(result.state.positions.begin(),result.state.positions.end(),q.issuer,[](const auto& p,const auto& key){return p.issuer<key;});
    const bool held=position!=result.state.positions.end()&&position->issuer==q.issuer;
    const auto quantity=held?position->quantity:0,basis=held?position->costBasis:0;
    if(quantity>issuer.issued-issuer.outsideOwned){result.outcome=Outcome::InvalidState;return result;}
    if(q.side==Side::Buy){
        const auto debit=q.gross+q.fee;
        if(before.cash<debit){result.outcome=Outcome::InsufficientCash;return result;}
        if(q.quantity>issuer.available||q.quantity>issuer.issued-issuer.outsideOwned-quantity){result.outcome=Outcome::SupplyExceeded;return result;}
        const auto custody=std::min(issuer.issued,issuer.ordinaryLongLimit);
        if(quantity>custody||q.quantity>custody-quantity){result.outcome=Outcome::CustodyExceeded;return result;}
        if(basis>Max-q.gross){result.outcome=Outcome::Overflow;return result;}
        if(!held&&result.state.positions.size()>=MaxPositions){result.outcome=Outcome::Overflow;return result;}
        if(!held)position=result.state.positions.insert(position,{q.issuer,0,0});
        position->quantity+=q.quantity;position->costBasis+=q.gross;result.state.cash-=debit;result.available-=q.quantity;
    }else{
        if(q.quantity>quantity){result.outcome=Outcome::InsufficientShares;return result;}
        const auto credit=q.gross-q.fee;if(before.cash>Max-credit){result.outcome=Outcome::Overflow;return result;}
        if(q.quantity>issuer.issued-issuer.outsideOwned-issuer.available){result.outcome=Outcome::InvalidState;return result;}
        position->costBasis-=Proportional(basis,q.quantity,quantity);position->quantity-=q.quantity;
        if(!position->quantity)result.state.positions.erase(position);
        result.state.cash+=credit;result.available+=q.quantity;
    }
    if(!Valid(result.state))return Mutation{};result.outcome=Outcome::Accepted;return result;
}
const char* Name(Outcome outcome)noexcept{switch(outcome){
#define CASE(n) case Outcome::n:return #n
    CASE(Accepted);CASE(FinancialDisabled);CASE(RetiredCharacter);CASE(StaleActor);CASE(StaleWorld);CASE(StaleIssuer);CASE(QuoteMissing);CASE(QuoteMismatch);CASE(QuoteExpired);CASE(QuoteConsumed);CASE(IssuerUnavailable);CASE(InsufficientCash);CASE(InsufficientShares);CASE(SupplyExceeded);CASE(CustodyExceeded);CASE(Overflow);default:return "InvalidState";
#undef CASE
}}
}
