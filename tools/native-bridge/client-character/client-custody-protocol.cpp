#include "client-custody-protocol.hpp"
#include "../gameplay/action-json.hpp"
#include <algorithm>
#include <map>
#include <set>
#include <variant>

namespace stonks::clientcustody {
namespace {
namespace aj=gameplay::actionjson;
using Positions=std::vector<custody::Position>;
using Value=std::variant<std::string,std::uint64_t,bool,Positions>;
using Object=std::map<std::string,Value,std::less<>>;
void Need(bool v){if(!v)throw 1;}
template<class T>bool Nonzero(const T& key){return std::any_of(key.begin(),key.end(),[](auto b){return b!=0;});}
std::string Hex(const auto& key){constexpr char h[]="0123456789abcdef";std::string out;for(auto b:key){out+=h[b>>4];out+=h[b&15];}return out;}
class Flat {
    std::string_view text;std::size_t at=0;
    void Space(){while(at<text.size()&&(text[at]==' '||text[at]=='\r'||text[at]=='\n'||text[at]=='\t'))++at;}
    std::string_view Token(){Space();Need(at<text.size());const auto start=at;
        if(text[at]=='"'){++at;bool escaped=false;for(;at<text.size();++at){const char c=text[at];if(!escaped&&c=='"'){++at;return text.substr(start,at-start);}if(!escaped&&c=='\\')escaped=true;else escaped=false;}throw 1;}
        while(at<text.size()&&text[at]!=','&&text[at]!='}'&&text[at]!=' '&&text[at]!='\r'&&text[at]!='\n'&&text[at]!='\t')++at;
        Need(at>start);return text.substr(start,at-start);
    }
    static Value Decode(std::string_view token){if(token=="true")return true;if(token=="false")return false;
        const auto parsed=aj::Parse("{\"v\":"+std::string(token)+"}");Need(parsed&&parsed->size()==1);
        if(const auto* s=aj::String(*parsed,"v"))return *s;
        const auto n=aj::Integer(*parsed,"v");Need(n.has_value());return *n;
    }
    Positions PositionArray(){
        Space();Need(at<text.size()&&text[at++]=='[');Space();Positions out;
        if(at<text.size()&&text[at]==']'){++at;return out;}
        for(;;){Space();Need(out.size()<custody::MaxIssuers&&at<text.size()&&text[at]=='{');
            const auto start=at++;bool quoted=false,escaped=false;
            for(;at<text.size();++at){const char c=text[at];
                if(quoted){if(!escaped&&c=='"')quoted=false;if(!escaped&&c=='\\')escaped=true;else escaped=false;}
                else if(c=='"')quoted=true;else if(c=='}')break;
            }
            Need(at<text.size());++at;const auto row=aj::Parse(text.substr(start,at-start));
            Need(row&&aj::ExactKeys(*row,{"issuer","generation","quantity"}));
            const auto* issuer=aj::String(*row,"issuer");const auto generation=aj::Integer(*row,"generation"),quantity=aj::Integer(*row,"quantity");
            Need(issuer&&issuer->size()==32&&generation&&*generation&&quantity&&*quantity);
            custody::Key id{};auto digit=[](char c)->unsigned{if(c>='0'&&c<='9')return c-'0';Need(c>='a'&&c<='f');return c-'a'+10;};
            for(std::size_t i=0;i<id.size();++i)id[i]=static_cast<unsigned char>((digit((*issuer)[i*2])<<4)|digit((*issuer)[i*2+1]));
            Need(Nonzero(id)&&std::none_of(out.begin(),out.end(),[&](const auto& p){return p.issuer==id;}));
            out.push_back({id,*generation,*quantity});Space();Need(at<text.size());
            if(text[at]==']'){++at;return out;}Need(text[at++]==',');
        }
    }
public:
    explicit Flat(std::string_view s):text(s){}
    Object Parse(){Need(!text.empty()&&text.size()<=aj::MaxBytes);Space();Need(at<text.size()&&text[at++]=='{');Object out;Space();
        Need(at<text.size()&&text[at]!='}');for(;;){const auto name=Decode(Token());Need(std::holds_alternative<std::string>(name));Space();Need(at<text.size()&&text[at++]==':');
            Space();auto value=std::get<std::string>(name)=="positions"?Value(PositionArray()):Decode(Token());Need(out.size()<32&&out.emplace(std::get<std::string>(name),std::move(value)).second);Space();Need(at<text.size());
            if(text[at]=='}'){++at;Space();Need(at==text.size());return out;}Need(text[at++]==',');}
    }
};
bool Keys(const Object& o,std::initializer_list<std::string_view> names){if(o.size()!=names.size())return false;for(auto n:names)if(!o.contains(n))return false;return true;}
const std::string& S(const Object& o,const char* n){const auto i=o.find(n);Need(i!=o.end()&&std::holds_alternative<std::string>(i->second));return std::get<std::string>(i->second);}
std::uint64_t U(const Object& o,const char* n){const auto i=o.find(n);Need(i!=o.end()&&std::holds_alternative<std::uint64_t>(i->second));return std::get<std::uint64_t>(i->second);}
bool B(const Object& o,const char* n){const auto i=o.find(n);Need(i!=o.end()&&std::holds_alternative<bool>(i->second));return std::get<bool>(i->second);}
void Caps(const Object& o){Need(!B(o,"walletValidated")&&!B(o,"nativeApplied")&&!B(o,"wholeActorReady"));}
template<class T>T Unhex(std::string_view s){T result{};Need(s.size()==result.size()*2);auto digit=[](char c)->unsigned{if(c>='0'&&c<='9')return static_cast<unsigned>(c-'0');Need(c>='a'&&c<='f');return static_cast<unsigned>(c-'a'+10);};
    for(std::size_t i=0;i<result.size();++i)result[i]=static_cast<unsigned char>(digit(s[i*2])*16+digit(s[i*2+1]));Need(Nonzero(result));return result;}
custody::Side Side(const Object& o){const auto& s=S(o,"side");Need(s=="buy"||s=="sell");return s=="buy"?custody::Side::Buy:custody::Side::Sell;}
custody::Outcome Outcome(std::string_view s){
    for(auto value:{custody::Outcome::Accepted,custody::Outcome::UnknownPlayer,custody::Outcome::RetiredIncarnation,custody::Outcome::QuoteMissing,custody::Outcome::QuoteMismatch,
        custody::Outcome::QuoteExpired,custody::Outcome::StalePlayer,custody::Outcome::StaleWorld,custody::Outcome::StaleMarket,custody::Outcome::StaleIssuer,
        custody::Outcome::IssuerUnavailable,custody::Outcome::InsufficientShares,custody::Outcome::SupplyExceeded,custody::Outcome::Overflow,custody::Outcome::Cancelled})if(s==custody::Name(value))return value;
    throw 1;
}
void ValidContext(const custody::Context& c){Need(Nonzero(c.world)&&Nonzero(c.session)&&Nonzero(c.player));}
}
std::optional<Registration> ReadRegistration(std::string_view text,const custody::Context& context,std::uint64_t incarnation)noexcept{try{
    ValidContext(context);const auto o=Flat(text).Parse();Need(Keys(o,{"ok","kind","schema","world","player","incarnation","playerRevision","worldRevision","marketRevision","custodyRegistered","walletValidated","nativeApplied","wholeActorReady"}));
    Need(B(o,"ok")&&B(o,"custodyRegistered")&&S(o,"kind")=="client_local_character"&&U(o,"schema")==1);Caps(o);
    Need(Unhex<custody::Key>(S(o,"world"))==context.world&&Unhex<custody::Key>(S(o,"player"))==context.player&&incarnation&&U(o,"incarnation")==incarnation);
    return Registration{incarnation,U(o,"playerRevision"),U(o,"worldRevision"),U(o,"marketRevision")};
}catch(...){return {};}}
std::optional<Status> ReadStatus(std::string_view text,const custody::Context& context,std::uint64_t incarnation)noexcept{try{
    ValidContext(context);auto o=Flat(text).Parse();
    const bool hasSplits=o.contains("hasSplits");
    if(hasSplits){Need(B(o,"hasSplits"));o.erase("hasSplits");}
    Need(Keys(o,{"ok","kind","schema","world","player","incarnation","playerRevision","worldRevision","marketRevision","custodyRegistered","walletValidated","nativeApplied","wholeActorReady","positions"}));
    Need(B(o,"ok")&&B(o,"custodyRegistered")&&S(o,"kind")=="custody_status"&&U(o,"schema")==1);Caps(o);
    Need(Unhex<custody::Key>(S(o,"world"))==context.world&&Unhex<custody::Key>(S(o,"player"))==context.player&&incarnation&&incarnation<=custody::Max&&U(o,"incarnation")==incarnation);
    const auto p=o.find("positions");Need(p!=o.end()&&std::holds_alternative<Positions>(p->second));
    Status result{context,{incarnation,U(o,"playerRevision"),U(o,"worldRevision"),U(o,"marketRevision")},std::get<Positions>(p->second)};
    result.hasSplits=hasSplits;
    Need(result.revisions.marketRevision>0&&(!hasSplits||result.revisions.playerRevision>0));return result;
}catch(...){return {};}}
std::string SplitRequest(std::uint64_t incarnation,std::uint64_t after,std::uint64_t through){
    Need(incarnation&&incarnation<=custody::Max&&after<through&&through<=custody::Max);
    return "{\"kind\":\"custody_split\",\"incarnation\":"+std::to_string(incarnation)
        +",\"after\":"+std::to_string(after)+",\"through\":"+std::to_string(through)+"}";
}
std::optional<SplitReply> ReadSplit(std::string_view text,const Status& status,std::uint64_t after)noexcept{try{
    ValidContext(status.context);const auto& rev=status.revisions;auto o=Flat(text).Parse();
    const bool transfer=o.contains("swapSlot");
    unsigned slot=custody::MaxIssuers;
    if(transfer){Need(U(o,"swapSlot")<custody::MaxIssuers);slot=static_cast<unsigned>(U(o,"swapSlot"));o.erase("swapSlot");}
    Need(status.hasSplits&&Keys(o,{"kind","schema","world","player","incarnation","after","through","issuer","generation",
        "playerRevision","worldRevision","marketRevision","day","factor","reverse","before","quantity","more"}));
    Need(S(o,"kind")=="custody_split"&&U(o,"schema")==1&&Unhex<custody::Key>(S(o,"world"))==status.context.world
        &&Unhex<custody::Key>(S(o,"player"))==status.context.player&&U(o,"incarnation")==rev.incarnation
        &&U(o,"after")==after&&U(o,"through")==rev.playerRevision&&U(o,"factor")<=100);
    custody::SplitReceipt r{Unhex<custody::Key>(S(o,"issuer")),U(o,"generation"),U(o,"playerRevision"),
        U(o,"worldRevision"),U(o,"marketRevision"),U(o,"day"),static_cast<unsigned>(U(o,"factor")),
        B(o,"reverse"),U(o,"before"),U(o,"quantity"),slot};
    const auto more=B(o,"more");
    Need(r.Valid()&&r.playerRevision>after&&r.playerRevision<=rev.playerRevision&&(!more||r.playerRevision<rev.playerRevision)
        &&r.worldRevision<=rev.worldRevision&&r.marketRevision<=rev.marketRevision);
    return SplitReply{r,more};
}catch(...){return {};}}
std::optional<custody::Quote> ReadQuote(std::string_view text,const custody::Context& context)noexcept{try{
    ValidContext(context);const auto o=Flat(text).Parse();Need(Keys(o,{"ok","kind","schema","quote","issuer","generation","side","quantity","incarnation","playerRevision","worldRevision","marketRevision","issuerRevision","gross","fee","issuedAtMs","expiresAtMs","nativeInputFingerprint","settlementPolicy","walletValidated","nativeApplied","wholeActorReady"}));
    Need(B(o,"ok")&&S(o,"kind")=="custody_quote"&&U(o,"schema")==1&&S(o,"settlementPolicy")=="whole_yen_v1");Caps(o);
    custody::Quote q;q.context=context;q.id=Unhex<custody::Key>(S(o,"quote"));q.issuer=Unhex<custody::Key>(S(o,"issuer"));q.nativeInputFingerprint=Unhex<custody::Digest>(S(o,"nativeInputFingerprint"));
    q.side=Side(o);q.generation=U(o,"generation");q.quantity=U(o,"quantity");q.incarnation=U(o,"incarnation");q.playerRevision=U(o,"playerRevision");q.worldRevision=U(o,"worldRevision");q.marketRevision=U(o,"marketRevision");q.issuerRevision=U(o,"issuerRevision");q.gross=U(o,"gross");q.fee=U(o,"fee");q.issuedAtMs=U(o,"issuedAtMs");q.expiresAtMs=U(o,"expiresAtMs");
    Need(q.generation&&q.quantity&&q.incarnation&&q.gross&&!q.fee&&q.marketRevision&&q.issuerRevision
        &&q.playerRevision<custody::Max&&q.worldRevision<custody::Max&&q.issuerRevision<custody::Max
        &&q.expiresAtMs>q.issuedAtMs&&q.expiresAtMs-q.issuedAtMs<=30000);return q;
}catch(...){return {};}}
std::optional<custody::Receipt> ReadReceipt(std::string_view text,const custody::Quote& quote)noexcept{try{
    const auto o=Flat(text).Parse();Need(Keys(o,{"kind","schema","receipt","world","player","quote","issuer","incarnation","generation","side","quantity","gross","fee","playerQuantity","playerRevision","worldRevision","marketRevision","issuerRevision","code","custodyCommitted","walletValidated","nativeApplied","wholeActorReady"}));
    Need(S(o,"kind")=="stock_custody_receipt"&&U(o,"schema")==1);Caps(o);custody::Receipt r;
    r.id=Unhex<custody::Key>(S(o,"receipt"));r.world=Unhex<custody::Key>(S(o,"world"));r.player=Unhex<custody::Key>(S(o,"player"));r.quote=Unhex<custody::Key>(S(o,"quote"));r.issuer=Unhex<custody::Key>(S(o,"issuer"));
    r.incarnation=U(o,"incarnation");r.generation=U(o,"generation");r.side=Side(o);r.quantity=U(o,"quantity");r.gross=U(o,"gross");r.fee=U(o,"fee");r.playerQuantity=U(o,"playerQuantity");r.playerRevision=U(o,"playerRevision");r.worldRevision=U(o,"worldRevision");r.marketRevision=U(o,"marketRevision");r.issuerRevision=U(o,"issuerRevision");r.outcome=Outcome(S(o,"code"));r.custodyCommitted=B(o,"custodyCommitted");
    Need(r.world==quote.context.world&&r.player==quote.context.player&&r.quote==quote.id&&r.issuer==quote.issuer&&r.incarnation==quote.incarnation&&r.generation==quote.generation&&r.side==quote.side&&r.quantity==quote.quantity);
    Need(r.custodyCommitted==(r.outcome==custody::Outcome::Accepted)&&r.gross==quote.gross&&r.fee==quote.fee);return r;
}catch(...){return {};}}
std::optional<std::string> ReadError(std::string_view text)noexcept{try{const auto o=Flat(text).Parse();Need(Keys(o,{"ok","code"})&&!B(o,"ok"));const auto& code=S(o,"code");Need(!code.empty()&&code.size()<=64);for(auto c:code)Need((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_');return code;}catch(...){return {};}}
std::string RegisterRequest(std::uint64_t configuration,std::uint64_t incarnation){Need(configuration&&configuration<=custody::Max&&incarnation&&incarnation<=custody::Max);return "{\"kind\":\"client_local_character\",\"configurationRevision\":"+std::to_string(configuration)+",\"incarnation\":"+std::to_string(incarnation)+"}";}
std::string QuoteRequest(const custody::Key& issuer,custody::Side side,std::uint64_t quantity,std::uint64_t incarnation,std::uint64_t revision,std::uint64_t market){Need(Nonzero(issuer)&&quantity&&quantity<=custody::Max&&incarnation&&incarnation<=custody::Max&&revision<=custody::Max&&market&&market<=custody::Max&&(side==custody::Side::Buy||side==custody::Side::Sell));
    return "{\"kind\":\"custody_quote\",\"issuer\":\""+Hex(issuer)+"\",\"side\":\""+(side==custody::Side::Buy?"buy":"sell")+"\",\"quantity\":"+std::to_string(quantity)+",\"incarnation\":"+std::to_string(incarnation)+",\"playerRevision\":"+std::to_string(revision)+",\"marketRevision\":"+std::to_string(market)+"}";}
std::string StatusRequest(std::uint64_t incarnation){Need(incarnation&&incarnation<=custody::Max);return "{\"kind\":\"custody_status\",\"incarnation\":"+std::to_string(incarnation)+"}";}
static std::string IntentRequest(const custody::Quote& q,const char* kind){ValidContext(q.context);Need(Nonzero(q.id)&&Nonzero(q.issuer)&&q.incarnation&&q.incarnation<=custody::Max
    &&q.quantity&&q.quantity<=custody::Max&&q.generation&&q.generation<=custody::Max
    &&q.playerRevision<custody::Max&&q.worldRevision<custody::Max&&q.marketRevision&&q.marketRevision<=custody::Max&&q.issuerRevision&&q.issuerRevision<custody::Max
    &&(q.side==custody::Side::Buy||q.side==custody::Side::Sell));
    return "{\"kind\":\""+std::string(kind)+"\",\"quote\":\""+Hex(q.id)+"\",\"issuer\":\""+Hex(q.issuer)+"\",\"generation\":"+std::to_string(q.generation)+",\"side\":\""+(q.side==custody::Side::Buy?"buy":"sell")+"\",\"quantity\":"+std::to_string(q.quantity)+",\"incarnation\":"+std::to_string(q.incarnation)+",\"playerRevision\":"+std::to_string(q.playerRevision)+",\"worldRevision\":"+std::to_string(q.worldRevision)+",\"marketRevision\":"+std::to_string(q.marketRevision)+",\"issuerRevision\":"+std::to_string(q.issuerRevision)+"}";}
std::string OfferRequest(const custody::Key& issuer,std::uint64_t quantity,std::uint64_t total,
    std::uint64_t incarnation,std::uint64_t revision,std::uint64_t market){
    Need(quantity<=1000000000&&total&&total<=1000000000000000ULL);
    auto request=QuoteRequest(issuer,custody::Side::Buy,quantity,incarnation,revision,market);
    request.pop_back();
    return request+",\"offerTotal\":"+std::to_string(total)+"}";
}
std::string ExecuteRequest(const custody::Quote& q){return IntentRequest(q,"custody_execute");}
std::string RecoverRequest(const custody::Quote& q){return IntentRequest(q,"custody_recover");}
std::string CancelRequest(const custody::Quote& q){return IntentRequest(q,"custody_cancel");}
std::optional<Status> BeforeAcceptedStatus(const Status& actual,const custody::Quote& q,const custody::Receipt& r)noexcept{try{
 const auto wire=custody::ReceiptJson(r);Need(wire&&ReadReceipt(*wire,q)==r&&r.outcome==custody::Outcome::Accepted&&r.custodyCommitted);
 Need(q.playerRevision<custody::Max&&q.worldRevision<custody::Max&&q.issuerRevision<custody::Max
  &&r.playerRevision==q.playerRevision+1&&r.worldRevision==q.worldRevision+1&&r.issuerRevision==q.issuerRevision+1&&r.marketRevision==q.marketRevision);
 Need(actual.context==q.context&&actual.revisions.incarnation==q.incarnation&&actual.revisions.playerRevision==r.playerRevision
  &&actual.revisions.worldRevision>=r.worldRevision&&actual.revisions.marketRevision>=r.marketRevision
  &&!actual.walletValidated&&!actual.nativeApplied&&!actual.wholeActorReady&&actual.positions.size()<=custody::MaxIssuers);
 Status before=actual;std::set<custody::Key> seen;for(const auto& p:before.positions)Need(Nonzero(p.issuer)&&p.generation&&p.quantity&&p.quantity<=custody::Max&&seen.insert(p.issuer).second);
 auto found=std::find_if(before.positions.begin(),before.positions.end(),[&](const auto& p){return p.issuer==q.issuer;});
 Need((found==before.positions.end()?0:found->quantity)==r.playerQuantity&&(found==before.positions.end()||found->generation==q.generation));
 std::uint64_t prior=0;if(q.side==custody::Side::Buy){Need(r.playerQuantity>=q.quantity);prior=r.playerQuantity-q.quantity;}
 else{Need(q.side==custody::Side::Sell&&q.quantity<=custody::Max-r.playerQuantity);prior=r.playerQuantity+q.quantity;}
 if(found!=before.positions.end()){if(prior)found->quantity=prior;else before.positions.erase(found);}else if(prior){Need(before.positions.size()<custody::MaxIssuers);before.positions.push_back({q.issuer,q.generation,prior});}
 before.revisions.playerRevision=q.playerRevision;return before;
 }catch(...){return {};}}
std::string CompanyClosureRequest(std::uint64_t incarnation,const custody::Key& issuer,std::uint64_t generation){Need(incarnation&&incarnation<=custody::Max&&generation&&generation<=custody::Max&&Nonzero(issuer));
 return "{\"kind\":\"custody_closure\",\"incarnation\":"+std::to_string(incarnation)+",\"issuer\":\""+Hex(issuer)+"\",\"generation\":"+std::to_string(generation)+"}";}
std::optional<CompanyClosure> ReadCompanyClosure(std::string_view bytes,const custody::Context& context,std::uint64_t incarnation,const custody::Key& issuer,std::uint64_t generation)noexcept{try{
 ValidContext(context);const auto o=Flat(bytes).Parse();const bool merger=S(o,"kind")=="custody_merger";
 Need(merger?Keys(o,{"kind","schema","world","player","incarnation","event","issuer","generation","fingerprint","worldRevision","marketRevision","quantity","fact","acquirerFact","acquirerIssuedAfter","acquirerBefore","acquirerAfter"})
     :Keys(o,{"kind","schema","world","player","incarnation","event","issuer","generation","fingerprint","worldRevision","marketRevision","quantity","fact"}));
 const bool delisted=S(o,"kind")=="custody_delisting";
 Need((merger||delisted||S(o,"kind")=="custody_closure")&&U(o,"schema")==1&&Unhex<custody::Key>(S(o,"world"))==context.world&&Unhex<custody::Key>(S(o,"player"))==context.player
  &&U(o,"incarnation")==incarnation&&U(o,"generation")==generation&&Unhex<custody::Key>(S(o,"issuer"))==issuer);
 const auto fact=companyclosure::Decode(S(o,"fact"));Need(fact&&fact->delisted==delisted&&fact->generation==generation);
 CompanyClosure c;c.context=context;c.event=Unhex<custody::Key>(S(o,"event"));c.issuer=issuer;c.fingerprint=Unhex<custody::Digest>(S(o,"fingerprint"));c.incarnation=incarnation;c.generation=generation;
 c.worldRevision=U(o,"worldRevision");c.marketRevision=U(o,"marketRevision");c.quantity=U(o,"quantity");c.fact=*fact;Need(c.worldRevision&&c.marketRevision&&c.quantity<=fact->issued);
 if(merger){const auto a=companyclosure::Decode(S(o,"acquirerFact"));Need(a.has_value());
  CompanyClosure::Merger m{*a,U(o,"acquirerIssuedAfter"),U(o,"acquirerBefore"),U(o,"acquirerAfter")};
  Need(companyclosure::ExchangeRatio({*fact,*a,m.issuedAfter}).has_value()&&m.beforeQuantity<=m.afterQuantity&&m.afterQuantity<=m.issuedAfter
      &&m.afterQuantity-m.beforeQuantity<=m.issuedAfter-a->issued&&(!c.quantity?(!m.beforeQuantity&&!m.afterQuantity):true));c.merger=std::move(m);
 }return c;
 }catch(...){return {};}}
}
