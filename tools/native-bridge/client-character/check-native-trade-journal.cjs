// Generate fixtures from the EXACT NCWE1 production writer, excluding only
// its file I/O. No native runtime, saves, profiles or private payloads are read.
const fs=require('fs'),path=require('path'),assert=require('assert/strict');
const dir=__dirname,root=path.resolve(dir,'..'),out=path.join(root,'build/native-trade-journal');fs.mkdirSync(out,{recursive:true});
const wallet=fs.readFileSync(path.join(dir,'native-client-trade-wallet.cpp'),'utf8');
const start=wallet.indexOf('std::string b="NCWE1"'),end=wallet.indexOf('Need(b.size()<=8192,Code::StorageFailure);',start);
assert(start>=0&&end>start);const writer=wallet.slice(start,end)+'Need(b.size()<=8192,Code::StorageFailure);return b;';
const helpers=['void U64(','void Blob(','void Num('].map(m=>{const at=wallet.indexOf(m);assert(at>=0);return wallet.slice(at,wallet.indexOf('\n',at));}).join('\n');
const kinds=fs.readFileSync(path.join(root,'vendor/YYToolkit/YYTK_Shared_Types.hpp'),'utf8');for(const [name,n]of [['REAL',0],['ARRAY',2],['INT32',7],['INT64',10]])assert(new RegExp(`VALUE_${name}\\s*=\\s*${n}\\b`).test(kinds));
const cpp=String.raw`
#include "`+path.join(dir,'native-trade-journal.hpp').replaceAll('\\','/')+String.raw`"
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
namespace j=stonks::clientjournal;namespace c=stonks::custody;
using Key=c::Key;
enum class Code{StorageFailure};void Need(bool b,Code=Code::StorageFailure){if(!b)throw 1;}
`+helpers+String.raw`
constexpr unsigned VALUE_ARRAY=2,VALUE_REF=15;
struct RValue{unsigned m_Kind=0;double n=0;std::vector<RValue> cells;RValue()=default;RValue(double v,unsigned k=0):m_Kind(k),n(v){}std::int64_t ToInt64()const{return static_cast<std::int64_t>(n);}};
double Number(const RValue& v){return v.n;}std::uint64_t Count(const RValue& v){return static_cast<std::uint64_t>(v.n);}
struct Write{const char* name;RValue before,after;std::optional<RValue> instance={};};
struct Emitter{
 struct{struct{Key remoteHost{4};std::uint64_t incarnation=1;}affinity;struct{Key worldId{5};struct{std::uint64_t requestId=1;}context;}localCreation;std::uint64_t controller=100;}character;
 unsigned slot=0;std::uint64_t fee=0;double commission=.99;std::optional<double>violation;
 std::size_t Size(RValue& v){Need(v.m_Kind==VALUE_ARRAY);return v.cells.size();}RValue* At(RValue& v,std::size_t i){return &v.cells.at(i);}RValue Member(const RValue& v,const char*){return v;}
 std::string Encode(const c::Quote& q,const std::vector<Write>& writes,const c::Receipt* receipt=nullptr){`+writer+String.raw`}
};
unsigned checks=0;void Check(bool b,const char* label){if(!b)throw std::runtime_error(label);++checks;}
c::Quote Quote(){c::Quote q;q.context.world[0]=1;q.context.session[0]=2;q.context.player[0]=3;q.id[0]=6;q.issuer[0]=7;q.nativeInputFingerprint[0]=8;q.incarnation=1;q.generation=1;q.quantity=2;q.gross=100;q.marketRevision=1;q.issuerRevision=1;q.issuedAtMs=1;q.expiresAtMs=2;return q;}
c::Receipt Receipt(const c::Quote& q){c::Receipt r;r.id[0]=9;r.outcome=c::Outcome::Accepted;r.playerQuantity=2;r.playerRevision=q.playerRevision+1;r.worldRevision=q.worldRevision+1;r.marketRevision=q.marketRevision;r.issuerRevision=q.issuerRevision+1;return r;}
std::string Name(const c::Quote&q,const char*phase){std::string s;constexpr char h[]="0123456789abcdef";for(auto b:q.id){s+=h[b>>4];s+=h[b&15];}return s+"-"+phase+".nwe";}
RValue Array(double n,unsigned kind=0){RValue r;r.m_Kind=VALUE_ARRAY;r.cells.resize(30);r.cells[0]=RValue(n,kind);return r;}
std::vector<Write> AcceptPlan(){return {{"rashod",RValue(0),RValue(100)},{"company_ac",Array(0,7),Array(2)},{"company_ac_average",Array(0),Array(50)},{"company_ac_bought_number",Array(0,10),Array(2)},{"company_rashod",Array(0),Array(100)},{"company_dohod",Array(0),Array(0)}};}
j::Record Read(Emitter&e,const c::Quote&q,const char*phase,const std::vector<Write>&w,const c::Receipt*r=nullptr){const auto value=j::Decode(Name(q,phase),e.Encode(q,w,r));Check(value.has_value(),"exact production writer fixture accepted");return *value;}
int main(){try{
 Emitter e;const auto q=Quote();auto receipt=Receipt(q);const std::vector<Write>reserve{{"money",RValue(1000,10),RValue(900)}};const auto plan=AcceptPlan();
 auto p=Read(e,q,"prepared",reserve),r=Read(e,q,"reserved",reserve),a=Read(e,q,"accepting",plan,&receipt),t=Read(e,q,"applied",plan,&receipt);std::vector<j::Record> chain{t,p,a,r};auto result=j::ValidateChain(chain);
 Check(result.code==j::Code::TerminalObserved&&result.terminal&&result.terminal->quote==q,"unordered complete exact quote phase chain recognized");Check(!result.saveCorrespondence&&!result.recoveryAuthorized&&!result.wholeActorReady,"terminal chain never asserts save or recovery authority");Check(t.writes[1].before.cell.kind==7&&t.writes[3].before.cell.kind==10,"native numeric kinds retained including INT32 INT64");Check(p.writes[0].before.cell.bits==std::bit_cast<std::uint64_t>(1000.0),"NCWE1 number bits are double payload not native integer union");
 const auto bytes=e.Encode(q,plan,&receipt),filename=Name(q,"applied");for(std::size_t n=0;n<bytes.size();++n)Check(!j::Decode(filename,std::string_view(bytes).substr(0,n)),"every truncated writer payload rejected");Check(!j::Decode(filename,bytes+"x"),"trailing bytes rejected");Check(!j::Decode("../"+filename,bytes),"path basename rejected");Check(!j::Decode(Name(q,"unknown"),bytes),"unknown phase rejected");auto wrongName=filename;wrongName[0]='f';Check(!j::Decode(wrongName,bytes),"filename quote identity checked");
 for(unsigned kind:{2u,5u,6u,13u,15u}){auto bad=plan;bad[1].before.cells[0].m_Kind=kind;Check(!j::Decode(filename,e.Encode(q,bad,&receipt)),"BOOL REF undefined nested array row rejected");}
 for(double number:{std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN(),static_cast<double>(c::Max)+1}){auto bad=plan;bad[1].before.cells[0].n=number;Check(!j::Decode(filename,e.Encode(q,bad,&receipt)),"nonfinite unsafe numeric rejected");}
 auto bad=plan;bad[1].before.cells[0]=RValue(.5,7);Check(!j::Decode(filename,e.Encode(q,bad,&receipt)),"fractional native integer rejected");bad=plan;bad.push_back(plan.front());Check(!j::Decode(filename,e.Encode(q,bad,&receipt)),"duplicate write rejected");bad=plan;bad[0].name="company_stockprice";Check(!j::Decode(filename,e.Encode(q,bad,&receipt)),"shared market setter name rejected");bad=plan;bad[0].instance=RValue(101);Check(!j::Decode(filename,e.Encode(q,bad,&receipt)),"global field cannot impersonate instance cache");
 Check(j::ValidateChain(std::span<const j::Record>(&t,1)).code==j::Code::Incomplete,"terminal alone never sufficient");auto broken=chain;broken.push_back(p);Check(j::ValidateChain(broken).code==j::Code::Conflict,"duplicate phase conflict");broken=chain;broken[0].quote.context.player[1]=1;Check(j::ValidateChain(broken).code==j::Code::Conflict,"cross player phase conflict");broken=chain;broken[0].quote.incarnation++;Check(j::ValidateChain(broken).code==j::Code::Conflict,"cross incarnation phase conflict");broken=chain;broken[0].writes[0].after.cell.bits=std::bit_cast<std::uint64_t>(101.0);Check(j::ValidateChain(broken).code==j::Code::Conflict,"terminal write plan differs from prepared resolution");broken=chain;broken[0].receipt->id[1]=1;Check(j::ValidateChain(broken).code==j::Code::Conflict,"receipt identity differs from prepared resolution");
 auto rejection=receipt;rejection.outcome=c::Outcome::QuoteExpired;rejection.playerRevision=0;rejection.worldRevision=0;rejection.issuerRevision=1;const std::vector<Write>refund{{"money",RValue(900),RValue(1000)}};auto reject=Read(e,q,"rejecting",refund,&rejection),refunded=Read(e,q,"refunded",refund,&rejection);std::vector<j::Record> declined{p,r,reject,refunded};Check(j::ValidateChain(declined).code==j::Code::TerminalObserved,"durable rejection refund chain remains distinct");
 e.violation=2;auto fa=Read(e,q,"accepting",plan,&receipt),fp=Read(e,q,"fsa-prepared",plan,&receipt),fd=Read(e,q,"fsa-applied",plan,&receipt),ft=Read(e,q,"applied",plan,&receipt);std::vector<j::Record> fsa{p,r,fa,ft};Check(j::ValidateChain(fsa).code==j::Code::Incomplete,"FSA side effect without both phase files remains incomplete");fsa.push_back(fp);fsa.push_back(fd);Check(j::ValidateChain(fsa).code==j::Code::TerminalObserved,"FSA paired phases recognized but never save correspondence");
 std::cout<<checks<<" production-writer journal checks passed; no native save or recovery authorized\n";return 0;
 }catch(const std::exception&x){std::cerr<<"FAIL "<<x.what()<<'\n';return 1;}catch(...){std::cerr<<"FAIL fixture invariant\n";return 1;}}
`;
fs.writeFileSync(path.join(out,'native-trade-journal-check.cpp'),cpp);console.log('Generated fixtures from exact NCWE1 production writer; native numeric kinds checked.');
