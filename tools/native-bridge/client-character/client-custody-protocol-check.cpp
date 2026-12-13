#include "client-custody-protocol.hpp"
#include "../gameplay/action-json.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace p=stonks::clientcustody;namespace c=stonks::custody;namespace aj=stonks::gameplay::actionjson;
namespace {
unsigned checks=0,failed=0;
void Check(bool ok,const char* label){++checks;if(!ok){++failed;std::cerr<<"FAIL "<<label<<'\n';}}
c::Key Id(unsigned n){c::Key k{};k[0]=static_cast<unsigned char>(n);k[1]=static_cast<unsigned char>(n>>8);return k;}
std::string Hex(const auto& k){constexpr char h[]="0123456789abcdef";std::string s;for(auto b:k){s+=h[b>>4];s+=h[b&15];}return s;}
std::string Replace(std::string s,std::string_view before,std::string_view after){const auto at=s.find(before);if(at==s.npos)throw std::runtime_error("fixture replacement absent");s.replace(at,before.size(),after);return s;}
std::string Extra(std::string s,std::string_view field){s.insert(s.size()-1,","+std::string(field));return s;}
std::string Registration(const c::Context& context){return "{\"ok\":true,\"kind\":\"client_local_character\",\"schema\":1,\"world\":\""+Hex(context.world)+"\",\"player\":\""+Hex(context.player)+"\",\"incarnation\":1,\"playerRevision\":0,\"worldRevision\":1,\"marketRevision\":1,\"custodyRegistered\":true,\"walletValidated\":false,\"nativeApplied\":false,\"wholeActorReady\":false}";}
std::string Quote(const c::Quote& q){return "{\"ok\":true,\"kind\":\"custody_quote\",\"schema\":1,\"quote\":\""+Hex(q.id)+"\",\"issuer\":\""+Hex(q.issuer)+"\",\"generation\":"+std::to_string(q.generation)+",\"side\":\""+(q.side==c::Side::Buy?"buy":"sell")+"\",\"quantity\":"+std::to_string(q.quantity)+",\"incarnation\":"+std::to_string(q.incarnation)+",\"playerRevision\":"+std::to_string(q.playerRevision)+",\"worldRevision\":"+std::to_string(q.worldRevision)+",\"marketRevision\":"+std::to_string(q.marketRevision)+",\"issuerRevision\":"+std::to_string(q.issuerRevision)+",\"gross\":"+std::to_string(q.gross)+",\"fee\":0,\"issuedAtMs\":"+std::to_string(q.issuedAtMs)+",\"expiresAtMs\":"+std::to_string(q.expiresAtMs)+",\"nativeInputFingerprint\":\""+Hex(q.nativeInputFingerprint)+"\",\"settlementPolicy\":\"whole_yen_v1\",\"walletValidated\":false,\"nativeApplied\":false,\"wholeActorReady\":false}";}
void StatusCases(const c::Context& context){
 const auto base=Extra(Replace(Registration(context),"client_local_character","custody_status"),"\"positions\":[]");
 {
  auto status=p::ReadStatus(base,context,1).value();status.hasSplits=true;status.revisions={1,8,26,14};
  const auto wire="{\"kind\":\"custody_split\",\"schema\":1,\"world\":\""+Hex(context.world)+"\",\"player\":\""+Hex(context.player)+
    "\",\"incarnation\":1,\"after\":2,\"through\":8,\"issuer\":\""+Hex(Id(45))+
    "\",\"generation\":1,\"playerRevision\":3,\"worldRevision\":12,\"marketRevision\":10,\"day\":29301,\"factor\":5,\"reverse\":true,\"before\":14,\"quantity\":3,\"more\":true}";
  const auto row=p::ReadSplit(wire,status,2);
  Check(row&&row->more&&row->receipt.after==3&&row->receipt.before==14,"exact owner-only split witness");
  Check(!p::ReadSplit(wire,status,3)&&!p::ReadSplit(Replace(wire,Hex(context.player),Hex(Id(81))),status,2),"wrong cursor and player");
  Check(!p::ReadSplit(Replace(wire,"\"quantity\":3","\"quantity\":4"),status,2)&&!p::ReadSplit(Extra(wire,"\"script\":1"),status,2),"invalid adjusted quantity and extra field");
  Check(!p::ReadSplit(Replace(wire,"\"factor\":5","\"factor\":4294967301"),status,2),"ratio narrowing rejected");
 }
 const auto empty=p::ReadStatus(base,context,1);Check(empty&&empty->positions.empty()&&empty->context==context,"empty custody status binds trusted context");
 const auto row="{\"issuer\":\""+Hex(Id(45))+"\",\"generation\":1,\"quantity\":10}";
 const auto populated=Replace(base,"[]","["+row+"]");const auto parsed=p::ReadStatus(populated,context,1);
 Check(parsed&&parsed->positions.size()==1&&parsed->positions[0].issuer==Id(45)&&parsed->positions[0].quantity==10&&!parsed->walletValidated&&!parsed->nativeApplied&&!parsed->wholeActorReady,"typed status positions do not confer wallet authority");
 auto wrong=context;wrong.world=Id(90);Check(!p::ReadStatus(populated,wrong,1),"status cross world rejected");wrong=context;wrong.player=Id(91);Check(!p::ReadStatus(populated,wrong,1),"status cross player rejected");Check(!p::ReadStatus(populated,context,2),"status cross incarnation rejected");
 Check(!p::ReadStatus(Replace(populated,"\"marketRevision\":1","\"marketRevision\":0"),context,1),"status zero market revision rejected");
 Check(!p::ReadStatus(Replace(populated,"\"quantity\":10","\"quantity\":0"),context,1),"status zero holding rejected");Check(!p::ReadStatus(Replace(populated,"\"generation\":1","\"generation\":0"),context,1),"status zero issuer generation rejected");
 for(const auto* v:{"true","null","[]","{}","\"10\"","-1","1.5","NaN","9007199254740992"})Check(!p::ReadStatus(Replace(populated,"\"quantity\":10",std::string("\"quantity\":")+v),context,1),"status share count type/overflow strict");
 Check(!p::ReadStatus(Replace(base,"[]","["+row+","+row+"]"),context,1),"status duplicate issuer rejected");Check(!p::ReadStatus(Replace(base,"[]","["+row+",]"),context,1),"status trailing comma rejected");
 Check(!p::ReadStatus(Replace(base,"[]","["+Extra(row,"\"cash\":1")+"]"),context,1),"status nested extra private field rejected");
 Check(!p::ReadStatus(Replace(base,"[]","["+Extra(row,"\"quantit\\u0079\":10")+"]"),context,1),"status escaped duplicate row key rejected");
 for(const auto* name:{"walletValidated","nativeApplied","wholeActorReady"})Check(!p::ReadStatus(Replace(populated,std::string("\"")+name+"\":false",std::string("\"")+name+"\":true"),context,1),"status financial capability cannot be asserted");
 std::string rows;for(unsigned n=1;n<=30;++n){if(n>1)rows+=',';rows+="{\"issuer\":\""+Hex(Id(n))+"\",\"generation\":1,\"quantity\":1}";}const auto full=Replace(base,"[]","["+rows+"]");const auto maximum=p::ReadStatus(full,context,1);Check(full.size()<=4096&&maximum&&maximum->positions.size()==30,"full native issuer count accepted");
 rows+=","+Replace(row,Hex(Id(45)),Hex(Id(60)));Check(!p::ReadStatus(Replace(base,"[]","["+rows+"]"),context,1),"status issuer capacity bounded");
 Check(!p::ReadStatus(Extra(populated,"\"positions\":[]"),context,1),"status duplicate positions rejected");Check(!p::ReadRegistration(populated,context,1),"status cannot masquerade as registration");
 Check(aj::Parse(p::StatusRequest(1)).has_value(),"status request fixed grammar");for(const auto n:{0ULL,9007199254740992ULL}){bool rejected=false;try{p::StatusRequest(n);}catch(...){rejected=true;}Check(rejected,"status request incarnation bounded");}
 auto q=c::Quote{};q.context=context;q.id=Id(70);q.issuer=Id(71);q.incarnation=q.generation=q.quantity=q.marketRevision=q.issuerRevision=1;
 const auto execute=aj::Parse(p::ExecuteRequest(q)),recovery=aj::Parse(p::RecoverRequest(q));
 Check(execute&&recovery&&aj::String(*recovery,"kind")&&*aj::String(*recovery,"kind")=="custody_recover","recovery uses distinct read-only action");
 if(execute&&recovery){auto expected=*execute;expected["kind"]=std::string("custody_recover");Check(*recovery==expected,"recovery carries only the exact immutable intent fields");}
}
void RegistrationCases(const c::Context& context){const auto text=Registration(context);const auto parsed=p::ReadRegistration(text,context,1);Check(parsed&&parsed->incarnation==1&&parsed->playerRevision==0&&parsed->worldRevision==1&&parsed->marketRevision==1,"registration valid exact fields");
 auto other=context;other.world=Id(88);Check(!p::ReadRegistration(text,other,1),"registration cross world");other=context;other.player=Id(89);Check(!p::ReadRegistration(text,other,1),"registration cross player");Check(!p::ReadRegistration(text,context,2),"registration cross incarnation");other=context;other.session={};Check(!p::ReadRegistration(text,other,1),"registration zero trusted session");
 for(const auto* value:{"1","\"true\"","null","[]","{}"})Check(!p::ReadRegistration(Replace(text,"\"custodyRegistered\":true",std::string("\"custodyRegistered\":")+value),context,1),"registration bool strict");
 Check(!p::ReadRegistration(Replace(text,"\"incarnation\":1","\"incarnation\":true"),context,1),"numeric bool not integer");Check(!p::ReadRegistration(Replace(text,"\"schema\":1","\"schema\":2"),context,1),"registration schema strict");Check(!p::ReadRegistration(Extra(text,"\"cash\":1000000"),context,1),"registration unknown state field");
 Check(!p::ReadRegistration(Extra(text,"\"incarn\\u0061tion\":1"),context,1),"registration escaped duplicate decoded key");Check(!p::ReadRegistration(Replace(text,"\"wholeActorReady\":false","\"wholeActorReady\":true"),context,1),"registration no whole Ready");
 Check(!p::ReadRegistration(Replace(text,"\"worldRevision\":1","\"worldRevision\":9007199254740992"),context,1),"registration overflow");Check(!p::ReadRegistration(text+" trailing",context,1),"registration trailing payload");Check(!p::ReadRegistration(std::string(4097,' ')+text,context,1),"registration byte bound");
 Check(p::ReadRegistration(Replace(text,"\"incarnation\":1","\"incarnation\":1.0"),context,1).has_value(),"GML exact decimal numeric representation");}
void QuoteCases(const c::Quote& q){const auto text=Quote(q);auto parsed=p::ReadQuote(text,q.context);Check(parsed&&*parsed==q,"full22-key quote exact roundtrip");
 for(const auto* value:{"true","null","[]","{}","\"ref 100001\"","\"1000\"","-1","NaN","1.5","9007199254740992","9.007199254740992e15"})Check(!p::ReadQuote(Replace(text,"\"gross\":1000",std::string("\"gross\":")+value),q.context),"quote integer strict wrongtypes and overflow");
 Check(!p::ReadQuote(Replace(text,"whole_yen_v1","host_commission_v1"),q.context),"quote settlement policy strict");Check(!p::ReadQuote(Replace(text,"\"fee\":0","\"fee\":1"),q.context),"quote host fee mustzero");
 Check(!p::ReadQuote(Replace(text,"\"side\":\"buy\"","\"side\":\"short\""),q.context),"quote only regular long");Check(!p::ReadQuote(Replace(text,"\"quantity\":10","\"quantity\":0"),q.context),"quote zero quantity");Check(!p::ReadQuote(Replace(text,"\"generation\":1","\"generation\":0"),q.context),"quote zero generation");
 Check(!p::ReadQuote(Replace(text,"\"gross\":1000","\"gross\":0"),q.context),"quote zero gross invalid domain");Check(!p::ReadQuote(Replace(text,"\"expiresAtMs\":200","\"expiresAtMs\":30101"),q.context),"quote TTL above30sec invalid domain");Check(p::ReadQuote(Replace(text,"\"expiresAtMs\":200","\"expiresAtMs\":30100"),q.context).has_value(),"quote TTL30sec domain boundary");
 for(const auto* name:{"walletValidated","nativeApplied","wholeActorReady"})Check(!p::ReadQuote(Replace(text,std::string("\"")+name+"\":false",std::string("\"")+name+"\":true"),q.context),"quote no false authority flags");
 Check(!p::ReadQuote(Extra(text,"\"world\":\""+Hex(Id(99))+"\""),q.context),"quote cannot inject world binding");Check(!p::ReadQuote(Extra(text,"\"q\\u0075antity\":10"),q.context),"quote escaped duplicate decoded key");Check(!p::ReadQuote(Replace(text,"\"kind\":\"custody_quote\"","\"kind\":\"custody_quote\\u0000\""),q.context),"quote escaped NUL");
 Check(!p::ReadQuote(Replace(text,"\"kind\":\"custody_quote\"","\"kind\":\"\\ud800\""),q.context),"quote unpaired surrogate");auto badUtf=Replace(text,"custody_quote",std::string(1,static_cast<char>(0xff)));Check(!p::ReadQuote(badUtf,q.context),"quote malformed UTF8");
 Check(p::ReadQuote(Replace(text,"\"gross\":1000","\"gross\":1e3"),q.context).has_value(),"quote exact scientific integer");
 Check(!p::ReadQuote(Replace(text,"\"playerRevision\":0","\"playerRevision\":9007199254740991"),q.context),"quote no exhausted player revision");Check(!p::ReadQuote(Replace(text,"\"worldRevision\":"+std::to_string(q.worldRevision),"\"worldRevision\":9007199254740991"),q.context),"quote no exhausted world revision");Check(!p::ReadQuote(Replace(text,"\"issuerRevision\":1","\"issuerRevision\":9007199254740991"),q.context),"quote no exhausted issuer revision");}
void ReceiptCases(const c::Quote& q,const c::Receipt& accepted,const c::Quote& rejectedQuote,const c::Receipt& rejected){const auto good=*c::ReceiptJson(accepted);const auto no=*c::ReceiptJson(rejected);const auto parsed=p::ReadReceipt(good,q),parsedNo=p::ReadReceipt(no,rejectedQuote);Check(parsed&&*parsed==accepted,"actualStore accepted ReceiptJson exact");Check(parsedNo&&*parsedNo==rejected,"actualStore durable rejection ReceiptJson exact");
 auto other=q;other.context.world=Id(88);Check(!p::ReadReceipt(good,other),"receipt cross world");other=q;other.context.player=Id(88);Check(!p::ReadReceipt(good,other),"receipt cross player");other=q;other.id=Id(88);Check(!p::ReadReceipt(good,other),"receipt cross quote");other=q;other.issuer=Id(88);Check(!p::ReadReceipt(good,other),"receipt cross issuer");other=q;other.incarnation++;Check(!p::ReadReceipt(good,other),"receipt cross incarnation");other=q;other.generation++;Check(!p::ReadReceipt(good,other),"receipt cross issuer generation");
 Check(!p::ReadReceipt(Replace(good,"\"custodyCommitted\":true","\"custodyCommitted\":1"),q),"receipt commitment bool strict");Check(!p::ReadReceipt(Replace(good,"\"custodyCommitted\":true","\"custodyCommitted\":false"),q),"receipt accepted commitment consistency");Check(!p::ReadReceipt(Replace(no,"\"custodyCommitted\":false","\"custodyCommitted\":true"),rejectedQuote),"receipt rejected commitment consistency");
 Check(!p::ReadReceipt(Replace(good,"\"code\":\"Accepted\"","\"code\":\"InventedSuccess\""),q),"receipt unknown outcome");Check(!p::ReadReceipt(Extra(good,"\"callback\":\"gostart\""),q),"receipt unknown executable field");Check(!p::ReadReceipt(Extra(good,"\"gro\\u0073s\":1000"),q),"receipt escaped duplicate key");
 Check(!p::ReadReceipt(Replace(good,"\"gross\":1000","\"gross\":1001"),q),"accepted receipt gross mismatch");Check(!p::ReadReceipt(Replace(no,"\"gross\":1000","\"gross\":1001"),rejectedQuote),"rejected receipt gross mismatch");Check(!p::ReadReceipt(Replace(no,"\"fee\":0","\"fee\":1"),rejectedQuote),"rejected receipt fee mismatch");
 for(const auto* value:{"true","\"ref 100001\"","null","{}","[]","9007199254740992"})Check(!p::ReadReceipt(Replace(good,"\"playerQuantity\":10",std::string("\"playerQuantity\":")+value),q),"receipt numeric kinds strict");
 for(const auto outcome:{c::Outcome::UnknownPlayer,c::Outcome::RetiredIncarnation,c::Outcome::QuoteMissing,c::Outcome::QuoteMismatch,c::Outcome::QuoteExpired,c::Outcome::StalePlayer,c::Outcome::StaleWorld,c::Outcome::StaleMarket,c::Outcome::StaleIssuer,c::Outcome::IssuerUnavailable,c::Outcome::InsufficientShares,c::Outcome::SupplyExceeded,c::Outcome::Overflow,c::Outcome::Cancelled}){auto sample=rejected;sample.outcome=outcome;const auto encoded=c::ReceiptJson(sample);Check(encoded&&p::ReadReceipt(*encoded,rejectedQuote).has_value(),"all fixed durable rejection outcomes");}}
void Requests(const c::Quote& quote){const auto registration=aj::Parse(p::RegisterRequest(1,1));Check(registration&&aj::ExactKeys(*registration,{"kind","configurationRevision","incarnation"}),"registration request exact allowlist");const auto request=aj::Parse(p::QuoteRequest(quote.issuer,quote.side,quote.quantity,quote.incarnation,quote.playerRevision,quote.marketRevision));Check(request&&aj::ExactKeys(*request,{"kind","issuer","side","quantity","incarnation","playerRevision","marketRevision"}),"quote request exact allowlist");const auto execute=aj::Parse(p::ExecuteRequest(quote));Check(execute&&aj::ExactKeys(*execute,{"kind","quote","issuer","generation","side","quantity","incarnation","playerRevision","worldRevision","marketRevision","issuerRevision"}),"execute request no client financial DATA");
 const auto offer=aj::Parse(p::OfferRequest(quote.issuer,3,4100,1,2,3));
 Check(offer&&aj::ExactKeys(*offer,{"kind","issuer","side","quantity","incarnation","playerRevision","marketRevision","offerTotal"})
       &&aj::Integer(*offer,"offerTotal")==4100&&aj::Integer(*offer,"quantity")==3
       &&aj::String(*offer,"side")&&*aj::String(*offer,"side")=="buy","news offer binds quantity and private total on buys only");
 for(const auto total:{0ULL,1000000000000001ULL}){
  bool rejected=false;try{p::OfferRequest(quote.issuer,3,total,1,2,3);}catch(...){rejected=true;}
  Check(rejected,"invalid news total rejected");
 }
 bool threw=false;try{p::RegisterRequest(0,1);}catch(...){threw=true;}Check(threw,"invalid registration builder rejects");auto overflow=quote;overflow.quantity=c::Max+1;threw=false;try{p::ExecuteRequest(overflow);}catch(...){threw=true;}Check(threw,"execute builder quantity overflow rejects");}
void Errors(){Check(p::ReadError("{\"ok\":false,\"code\":\"custody_quote_unavailable\"}").has_value(),"fixed lower error accepted");for(const auto* bad:{"{\"ok\":0,\"code\":\"error\"}","{\"ok\":true,\"code\":\"error\"}","{\"ok\":false,\"code\":\"../path\"}","{\"ok\":false,\"code\":\"error\",\"extra\":1}","{\"ok\":false,\"code\":\"error\",\"co\\u0064e\":\"error\"}"})Check(!p::ReadError(bad),"error strict fixed shape");}
}
void MergerCases(const c::Context& context){namespace cc=stonks::companyclosure;
 cc::Bankruptcy target{2,2,100,1,30000.25,100000,5000,0.1,0.8,"Target"};
 cc::Bankruptcy acquiring{1,3,100,2,30000.25,200000,10000,0.2,0.9,"Acquirer"};cc::Merger fact{target,acquiring,150};
 const auto encoded=cc::EncodeMerger(fact);Check(!encoded.empty()&&cc::DecodeMerger(encoded)==fact,"typed merger public facts round trip canonically");
 for(const auto& bad:{encoded+"x",encoded+":0",std::string("NCM1:"),Replace(encoded,":150",":0150")})Check(!cc::DecodeMerger(bad),"malformed merger source cannot qualify");
 auto invalid=fact;invalid.acquirer.slot=invalid.target.slot;Check(cc::EncodeMerger(invalid).empty(),"self-merger rejected");invalid=fact;invalid.acquirer.date+=1;Check(cc::EncodeMerger(invalid).empty(),"merger input dates must agree");invalid=fact;invalid.acquirer.stockValue=0;Check(cc::EncodeMerger(invalid).empty(),"zero acquiring unit price rejected");
 c::ClosureSource source;source.generation=2;source.observation="{\"originalReturned\":true,\"mergerFact\":\""+encoded+"\"}";Check(cc::MergerFromSource(source)==fact,"retained source classifies typed merger");source.generation=3;Check(!cc::MergerFromSource(source),"merger source generation bound");
 const auto round=[](double n)->std::optional<std::uint64_t>{if(!std::isfinite(n)||n<0||n>static_cast<double>(c::Max))return {};return static_cast<std::uint64_t>(std::round(n));};
 const c::MergerGrant rows[]{{Id(1),1,20,0},{Id(2),1,80,0}};const auto plan=cc::PlanMergerGrants(fact,rows,50,round);
 Check(plan&&(*plan)[0].quantity==10&&(*plan)[1].quantity==40,"original positive ratio applied to each managed holding");
 Check(!cc::PlanMergerGrants(fact,rows,51,round),"planner cannot exceed actual new issuance budget");
 auto wrong=fact;wrong.issuedAfter=149;Check(!cc::PlanMergerGrants(wrong,rows,49,round),"native aggregate issuance must agree with exact round callback");
 auto fractional=fact;fractional.target.issued=5;fractional.target.stockValue=300;fractional.issuedAfter=103;std::vector<c::MergerGrant> small;
 for(unsigned i=1;i<=5;++i)small.push_back({Id(i),1,1,0});const auto capped=cc::PlanMergerGrants(fractional,small,3,round);
 Check(capped&&(*capped)[0].quantity==0&&(*capped)[1].quantity==0&&(*capped)[2].quantity==1&&(*capped)[3].quantity==1&&(*capped)[4].quantity==1,"rounding excess deterministically preserves 100 percent cap");
 auto duplicate=small;duplicate[1].player=duplicate[0].player;Check(!cc::PlanMergerGrants(fractional,duplicate,3,round),"duplicate managed owner rejected");
 const auto message="{\"kind\":\"custody_merger\",\"schema\":1,\"world\":\""+Hex(context.world)+"\",\"player\":\""+Hex(context.player)+"\",\"incarnation\":1,\"event\":\""+Hex(Id(40))+"\",\"issuer\":\""+Hex(Id(41))+"\",\"generation\":2,\"fingerprint\":\""+std::string(64,'1')+"\",\"worldRevision\":9,\"marketRevision\":7,\"quantity\":20,\"fact\":\""+cc::Encode(target)+"\",\"acquirerFact\":\""+cc::Encode(acquiring)+"\",\"acquirerIssuedAfter\":150,\"acquirerBefore\":4,\"acquirerAfter\":14}";
 const auto read=p::ReadCompanyClosure(message,context,1,Id(41),2);Check(read&&read->merger&&read->quantity==20&&read->merger->afterQuantity==14,"merger wire has fixed owner-only acquisition DATA");
 Check(!p::ReadCompanyClosure(Replace(message,"custody_merger","custody_closure"),context,1,Id(41),2),"merger cannot impersonate bankruptcy response");
 Check(!p::ReadCompanyClosure(Replace(message,"\"acquirerAfter\":14","\"acquirerAfter\":3"),context,1,Id(41),2),"negative acquiring grant rejected");
 Check(!p::ReadCompanyClosure(Replace(message,"\"acquirerAfter\":14","\"acquirerAfter\":100"),context,1,Id(41),2),"wire grant cannot exceed actual issuance");
 Check(!p::ReadCompanyClosure(Extra(message,"\"script\":\"delete_company\""),context,1,Id(41),2),"merger cannot carry executable selector");
 Check(!p::ReadCompanyClosure(message,context,2,Id(41),2),"merger cannot target another incarnation");
 auto noHolding=Replace(message,"\"quantity\":20","\"quantity\":0");noHolding=Replace(noHolding,"\"acquirerBefore\":4","\"acquirerBefore\":0");noHolding=Replace(noHolding,"\"acquirerAfter\":14","\"acquirerAfter\":0");Check(p::ReadCompanyClosure(noHolding,context,1,Id(41),2).has_value(),"unaffected target holder receives no fabricated acquiring quantity");
}
void ClosureCases(const c::Context& context){namespace cc=stonks::companyclosure;
 cc::Bankruptcy f;f.slot=1;f.generation=2;f.issued=100;f.field=1;f.date=29258.0;f.capitalization=1000000;f.stockValue=1000000;f.profit=-0.2;f.hype=1.2;f.name="Native Company";
 const auto encoded=cc::Encode(f);Check(!encoded.empty()&&cc::Decode(encoded)==f,"native public bankruptcy facts roundtrip exactly");
 auto bad=f;bad.capitalization=0;Check(cc::Encode(bad).empty(),"zero capitalization cannot stand for recovery terms");bad=f;bad.name=std::string("x\0y",3);Check(cc::Encode(bad).empty(),"embedded zero name rejected");
 bad=f;bad.name=std::string(384,'x');Check(cc::Decode(cc::Encode(bad))==bad,"maximum native company name remains bounded");
 for(const auto& text:{encoded+"00",std::string("0")+encoded,Replace(encoded,"4e434231","4e434232")})Check(!cc::Decode(text),"trailing odd or unknown native fact encoding rejected");
 const auto issuer=Id(81);c::Digest digest{};digest[0]=1;
 const auto wire="{\"kind\":\"custody_closure\",\"schema\":1,\"world\":\""+Hex(context.world)+"\",\"player\":\""+Hex(context.player)+"\",\"incarnation\":1,\"event\":\""+Hex(Id(82))+"\",\"issuer\":\""+Hex(issuer)+"\",\"generation\":2,\"fingerprint\":\""+Hex(digest)+"\",\"worldRevision\":7,\"marketRevision\":5,\"quantity\":10,\"fact\":\""+encoded+"\"}";
 const auto parsed=p::ReadCompanyClosure(wire,context,1,issuer,2);Check(parsed&&parsed->quantity==10&&parsed->fact==f,"owner filtered closure response binds native public facts");
 auto gone=f;gone.delisted=true;gone.field=0;gone.capitalization=gone.stockValue=gone.profit=gone.hype=0;
 const auto burn=cc::Encode(gone);Check(!burn.empty()&&cc::Decode(burn)==gone,"terminal zero-value delisting");
 const auto alternate=Replace(wire,encoded,burn);
 const auto release=p::ReadCompanyClosure(Replace(alternate,"custody_closure","custody_delisting"),context,1,issuer,2);
 Check(release&&release->fact==gone&&!release->merger&&release->quantity==10,"owner receives delisting only");
 Check(!p::ReadCompanyClosure(alternate,context,1,issuer,2)&&!p::ReadCompanyClosure(Replace(wire,"custody_closure","custody_delisting"),context,1,issuer,2),"no crossover with equity recovery");
 c::ClosureSource record;record.generation=2;record.observation="{\"schema\":1,\"delistingFact\":\""+burn+"\"}";
 Check(cc::FromSource(record)==gone,"delisting source roundtrip");
 record.observation=Replace(record.observation,"delistingFact","bankruptcyFact");
 Check(!cc::FromSource(record),"wrong source classification");
 gone.stockValue=1;Check(cc::Encode(gone).empty(),"live quote cannot be written off");
 auto foreign=context;foreign.player=Id(99);Check(!p::ReadCompanyClosure(wire,foreign,1,issuer,2),"closure cannot target another player");foreign=context;foreign.world=Id(98);Check(!p::ReadCompanyClosure(wire,foreign,1,issuer,2),"closure cannot target another world");
 Check(!p::ReadCompanyClosure(wire,context,2,issuer,2)&&!p::ReadCompanyClosure(wire,context,1,Id(83),2)&&!p::ReadCompanyClosure(wire,context,1,issuer,3),"incarnation issuer and generation are bound");
 Check(!p::ReadCompanyClosure(Replace(wire,"\"quantity\":10","\"quantity\":101"),context,1,issuer,2),"owner quantity cannot exceed public supply");
 Check(!p::ReadCompanyClosure(Extra(wire,"\"script\":\"money_add\""),context,1,issuer,2),"executable metadata rejected");
 Check(!p::ReadCompanyClosure(Extra(wire,"\"quantity\":10"),context,1,issuer,2),"duplicate closure field rejected");
 const auto request=aj::Parse(p::CompanyClosureRequest(1,issuer,2));Check(request&&aj::ExactKeys(*request,{"kind","incarnation","issuer","generation"}),"closure lookup request is fixed read-only DATA");
 c::ClosureSource source;source.generation=2;source.observation="{\"originalReturned\":true,\"bankruptcyFact\":\""+encoded+"\"}";Check(cc::FromSource(source)==f,"typed facts retained in source suffix");source.generation=3;Check(!cc::FromSource(source),"source generation mismatch rejects classification");
}
int main(int argc,char** argv){try{if(argc!=2)throw std::runtime_error("fixture directory required");const auto root=std::filesystem::absolute(argv[1]);std::filesystem::create_directories(root);c::Store store(root/"protocol.sqlite3");const auto world=Id(1),host=Id(2),player=Id(3),issuer=Id(4);c::Context context{world,Id(5),player};ClosureCases(context);MergerCases(context);if(store.Configure(world,host)!=c::Code::Committed||store.RegisterPlayer(world,player,1)!=c::Code::Committed)throw std::runtime_error("fixture identity");c::Issuer supply{issuer,1,100,0,true};if(store.PublishMarket(world,store.ReadWorld()->revision,1,{&supply,1})!=c::Code::Committed)throw std::runtime_error("fixture market");
 c::Quote quote;quote.context=context;quote.id=Id(6);quote.issuer=issuer;quote.nativeInputFingerprint[0]=9;quote.incarnation=quote.generation=quote.marketRevision=quote.issuerRevision=1;quote.worldRevision=store.ReadWorld()->revision;quote.quantity=10;quote.gross=1000;quote.issuedAtMs=100;quote.expiresAtMs=200;if(store.PublishQuote(quote,100)!=c::Code::Committed)throw std::runtime_error("fixture quote");const auto accepted=store.Execute(context,{quote.id,quote.issuer,1,1,10,0,quote.worldRevision,1,1,c::Side::Buy},101);if(!accepted.receipt||!accepted.receipt->custodyCommitted)throw std::runtime_error("fixture accept");
 auto rejectedQuote=quote;rejectedQuote.id=Id(7);rejectedQuote.playerRevision=1;rejectedQuote.worldRevision=store.ReadWorld()->revision;rejectedQuote.issuerRevision=2;if(store.PublishQuote(rejectedQuote,100)!=c::Code::Committed)throw std::runtime_error("fixture rejected quote");const auto rejected=store.Execute(context,{rejectedQuote.id,rejectedQuote.issuer,1,1,10,1,rejectedQuote.worldRevision,1,2,c::Side::Buy},201);if(!rejected.receipt||rejected.receipt->outcome!=c::Outcome::QuoteExpired)throw std::runtime_error("fixture rejection");
 StatusCases(context);RegistrationCases(context);QuoteCases(quote);ReceiptCases(quote,*accepted.receipt,rejectedQuote,*rejected.receipt);Requests(quote);Errors();
 {const auto& receipt=*accepted.receipt;p::Status live{context,{1,receipt.playerRevision,receipt.worldRevision,receipt.marketRevision},{{issuer,1,10}}};
  const auto before=p::BeforeAcceptedStatus(live,quote,receipt);Check(before&&before->revisions.playerRevision==0&&before->positions.empty(),"accepted purchase has an explicit pretrade comparison view");
  Check(live.positions.size()==1&&live.positions[0].quantity==10&&live.revisions.playerRevision==1,"projection never mutates real host status");
  for(unsigned i=0;i<8;++i){auto bad=live;switch(i){case 0:bad.context.player=Id(90);break;case 1:bad.context.world=Id(91);break;case 2:bad.context.session=Id(92);break;case 3:++bad.revisions.incarnation;break;case 4:++bad.revisions.playerRevision;break;case 5:--bad.positions[0].quantity;break;case 6:++bad.positions[0].generation;break;case 7:bad.wholeActorReady=true;break;}Check(!p::BeforeAcceptedStatus(bad,quote,receipt),"crossed or later character state cannot borrow pretrade comparison");}
  Check(!p::BeforeAcceptedStatus(live,rejectedQuote,*rejected.receipt),"rejected receipt never creates an accepted-order projection");
  auto sale=quote;sale.id=Id(93);sale.side=c::Side::Sell;sale.playerRevision=1;sale.worldRevision=receipt.worldRevision;sale.issuerRevision=2;
  auto sold=receipt;sold.id=Id(94);sold.quote=sale.id;sold.side=c::Side::Sell;sold.playerQuantity=0;sold.playerRevision=2;sold.worldRevision=sale.worldRevision+1;sold.issuerRevision=3;
  p::Status flat{context,{1,2,sold.worldRevision,sold.marketRevision},{}};const auto old=p::BeforeAcceptedStatus(flat,sale,sold);
  Check(old&&old->revisions.playerRevision==1&&old->positions.size()==1&&old->positions[0].quantity==10,"full sale comparison restores only its exact prior issuer quantity");
 }
 // A real stale rejection can report issuerRevision0 after an UNHELD issuer
 // disappears. Do not mistake this current-state witness for a malformed
 // accepted quote or force rejected receipt revisions to their old quote.
 const c::Issuer extra{Id(22),1,100,0,true};const c::Issuer registry[]={supply,extra};Check(store.PublishMarket(world,store.ReadWorld()->revision,2,registry)==c::Code::Committed,"publish second unheld issuer fixture");auto removed=quote;removed.id=Id(23);removed.issuer=extra.id;removed.playerRevision=1;removed.worldRevision=store.ReadWorld()->revision;removed.marketRevision=2;removed.issuerRevision=1;Check(store.PublishQuote(removed,100)==c::Code::Committed,"quote soon removed issuer fixture");Check(store.PublishMarket(world,store.ReadWorld()->revision,3,{&supply,1})==c::Code::Committed,"remove unheld issuer fixture");const c::Intent removedIntent{removed.id,removed.issuer,1,1,10,1,removed.worldRevision,2,1,c::Side::Buy};const auto removedResult=store.Execute(context,removedIntent,101);Check(removedResult.receipt&&removedResult.receipt->issuerRevision==0&&!removedResult.receipt->custodyCommitted,"actual rejected removed issuer has zero revision");if(removedResult.receipt){const auto encoded=c::ReceiptJson(*removedResult.receipt);Check(encoded&&p::ReadReceipt(*encoded,removed).has_value(),"actual zero issuer revision rejection parses");}
 std::cout<<"client custody protocol checks "<<(failed?"FAILED ":"PASS ")<<checks<<" failures="<<failed<<" (actual custody receipts; no engine/native state)\n";return failed?1:0;
 }catch(const std::exception& e){std::cerr<<"protocol fixture failed: "<<e.what()<<'\n';return 1;}catch(...){std::cerr<<"protocol fixture failed\n";return 1;}}
