#include "native-trade-journal.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <set>

namespace stonks::clientjournal {
namespace {
void Need(bool b){if(!b)throw 1;}
template<class T>bool Nonzero(const T& a){return std::any_of(a.begin(),a.end(),[](auto n){return n!=0;});}
constexpr std::array<std::string_view,8> Names{"prepared","reserved","accepting","rejecting","fsa-prepared","fsa-applied","applied","refunded"};
constexpr std::array<std::string_view,9> Arrays{"company_ac","company_ac_average","company_ac_bought_number","company_rashod","company_dohod","company_kupleno","company_checkdays","company_riznycya","company_fsa_floor"};
constexpr std::array<std::string_view,4> Scalars{"money","rashod","dohod","sobivartist"};
bool Contains(const auto& list,std::string_view name){return std::find(list.begin(),list.end(),name)!=list.end();}
bool NumericKind(std::uint64_t kind){return kind==0||kind==7||kind==10;}
double Finite(std::uint64_t bits){const auto n=std::bit_cast<double>(bits);Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(custody::Max));return n;}
std::string Hex(const custody::Key& key){std::string s;constexpr char h[]="0123456789abcdef";for(auto b:key){s+=h[b>>4];s+=h[b&15];}return s;}
struct Reader {
 std::string_view b;std::size_t at=0;
 std::uint64_t U(){Need(at<=b.size()&&b.size()-at>=8);std::uint64_t n=0;for(unsigned i=0;i<8;++i)n|=static_cast<std::uint64_t>(static_cast<unsigned char>(b[at++]))<<(i*8);return n;}
 std::uint64_t Id(bool positive=false){const auto n=U();Need(n<=custody::Max&&(!positive||n));return n;}
 bool Flag(){const auto n=U();Need(n<=1);return n==1;}
 template<std::size_t N>std::array<unsigned char,N> Blob(){Need(at<=b.size()&&b.size()-at>=N);std::array<unsigned char,N>a{};for(auto& c:a)c=static_cast<unsigned char>(b[at++]);Need(Nonzero(a));return a;}
 Number Cell(std::uint64_t kind){Need(NumericKind(kind));const auto bits=U();const auto n=Finite(bits);if(kind!=0){Need(std::floor(n)==n);if(kind==7)Need(n>=INT32_MIN&&n<=INT32_MAX);}return {kind,bits};}
 Value Snapshot(std::uint64_t slot){const auto kind=U();if(kind==2){const auto length=U();Need(length>slot&&length<=256);const auto cellKind=U();return {true,length,Cell(cellKind)};}return {false,0,Cell(kind)};}
};
bool Accepted(const Record& r){return r.receipt&&r.receipt->outcome==custody::Outcome::Accepted;}
bool SameIdentity(const Record& a,const Record& b){return a.quote==b.quote&&a.host==b.host&&a.localCreation==b.localCreation&&a.localRequest==b.localRequest&&a.controller==b.controller&&a.slot==b.slot&&a.localFee==b.localFee&&a.commissionBits==b.commissionBits;}
bool SamePlan(const Record& a,const Record& b){return a.writes==b.writes&&a.receipt==b.receipt&&a.violationBits==b.violationBits;}
void ValidateShape(const Record& r){
 const auto& q=r.quote;Need(Nonzero(q.context.world)&&Nonzero(q.context.session)&&Nonzero(q.context.player)&&Nonzero(q.id)&&Nonzero(q.issuer)&&Nonzero(q.nativeInputFingerprint)&&Nonzero(r.host)&&Nonzero(r.localCreation)&&r.host!=q.context.player&&q.incarnation&&q.generation&&q.quantity&&q.gross&&q.fee==0&&q.expiresAtMs>q.issuedAtMs&&q.playerRevision<custody::Max&&q.worldRevision<custody::Max&&q.issuerRevision<custody::Max&&r.localFee<=q.gross&&q.gross<=custody::Max-r.localFee);
 for(auto n:{q.incarnation,q.generation,q.quantity,q.gross,q.playerRevision,q.worldRevision,q.marketRevision,q.issuerRevision,q.issuedAtMs,q.expiresAtMs,r.localRequest})Need(n<=custody::Max);Need(r.localRequest&&r.controller<=INT32_MAX&&r.slot<custody::MaxIssuers&&(q.side==custody::Side::Buy||q.side==custody::Side::Sell));
 const auto commission=Finite(r.commissionBits);Need(commission>=0&&commission<=1);if(q.side==custody::Side::Buy)Need(r.localFee==0);
 const bool reserving=r.phase==Phase::Prepared||r.phase==Phase::Reserved,planned=r.phase==Phase::Planned;
 Need((reserving||planned)==!r.receipt.has_value());if(reserving)Need(!r.violationBits);
 if(r.receipt){const auto& p=*r.receipt;Need(static_cast<unsigned>(p.outcome)<=static_cast<unsigned>(custody::Outcome::Cancelled));const bool accepted=Accepted(r);Need(accepted!=(r.phase==Phase::Rejecting||r.phase==Phase::Refunded));if(accepted)Need(p.playerRevision==q.playerRevision+1&&p.worldRevision==q.worldRevision+1&&p.issuerRevision==q.issuerRevision+1&&p.marketRevision==q.marketRevision);else Need(!r.violationBits);}
 if(r.violationBits){Need(Finite(*r.violationBits)>=0);Need(Accepted(r)||planned);}
 if(r.phase==Phase::FsaPrepared||r.phase==Phase::FsaApplied)Need(r.violationBits.has_value());
 std::set<std::string> found;
 for(const auto& w:r.writes){Need(found.insert(w.name).second);const bool cache=w.name=="ac_vchera"||w.name=="comp_ac_start";Need(cache==w.instance.has_value());if(cache)Need(*w.instance<=INT32_MAX);Need(cache||Contains(Arrays,w.name)||Contains(Scalars,w.name));const bool array=cache||Contains(Arrays,w.name);Need(w.before.array==array&&w.after.array==array);if(array)Need(w.before.backingLength==w.after.backingLength&&w.before.backingLength>r.slot&&w.before.backingLength<=256);else Need(!w.before.backingLength&&!w.after.backingLength);for(const auto& v:{w.before,w.after}){Need(NumericKind(v.cell.kind));const auto n=Finite(v.cell.bits);if(v.cell.kind!=0)Need(std::floor(n)==n);if(v.cell.kind==7)Need(n>=INT32_MIN&&n<=INT32_MAX);}}
 if(reserving||(!Accepted(r)&&!planned)){
  Need(r.writes.size()==(q.side==custody::Side::Buy?1u:0u));if(!r.writes.empty())Need(r.writes[0].name=="money");
 }else{
  for(unsigned i=0;i<5;++i)Need(found.contains(std::string(Arrays[i])));
  Need(found.contains(q.side==custody::Side::Buy?"rashod":"money"));if(q.side==custody::Side::Sell)Need(found.contains("dohod")&&found.contains("sobivartist"));
  unsigned fsa=0,cache=0;for(unsigned i=5;i<9;++i)fsa+=found.contains(std::string(Arrays[i]));for(const auto* key:{"ac_vchera","comp_ac_start"})cache+=found.contains(key);Need((fsa==0||fsa==4)&&(cache==0||cache==2));
  Need(found.size()==(q.side==custody::Side::Buy?6u:8u)+fsa+cache);
 }
}
}
namespace {
std::optional<Record> DecodeRecord(std::string_view name,std::string_view bytes,bool planned)noexcept{try{
 Need(bytes.size()>=5&&bytes.size()<=8192&&bytes.substr(0,5)==(planned?"NCWP1":"NCWE1"));Reader in{bytes,5};Record r;auto& q=r.quote;
 q.context.world=in.Blob<16>();q.context.session=in.Blob<16>();q.context.player=in.Blob<16>();r.host=in.Blob<16>();r.localCreation=in.Blob<16>();const auto incarnation=in.Id(true);r.localRequest=in.Id(true);r.controller=in.Id();Need(r.controller<=INT32_MAX);q.id=in.Blob<16>();q.issuer=in.Blob<16>();q.nativeInputFingerprint=in.Blob<32>();
 std::array<std::uint64_t*,11> fields{&q.incarnation,&q.generation,&q.quantity,&q.gross,&q.fee,&q.playerRevision,&q.worldRevision,&q.marketRevision,&q.issuerRevision,&q.issuedAtMs,&q.expiresAtMs};for(auto* p:fields)*p=in.Id();Need(q.incarnation==incarnation);const auto side=in.U();Need(side==1||side==2);q.side=static_cast<custody::Side>(side);r.slot=in.Id();Need(r.slot<custody::MaxIssuers);r.localFee=in.Id();r.commissionBits=in.U();Finite(r.commissionBits);const auto count=in.U();Need(count<=14);
 if(planned)r.phase=Phase::Planned;else{const auto prefix=Hex(q.id)+"-";Need(name.starts_with(prefix)&&name.ends_with(".nwe"));const auto phase=name.substr(prefix.size(),name.size()-prefix.size()-4);const auto phaseAt=std::find(Names.begin(),Names.end(),phase);Need(phaseAt!=Names.end());r.phase=static_cast<Phase>(phaseAt-Names.begin());}
 for(std::uint64_t i=0;i<count;++i){const auto n=in.U();Need(n>0&&n<=64&&in.at<=bytes.size()&&n<=bytes.size()-in.at);Write w;w.name=std::string(bytes.substr(in.at,static_cast<std::size_t>(n)));in.at+=static_cast<std::size_t>(n);if(in.Flag())w.instance=in.Id();w.before=in.Snapshot(r.slot);w.after=in.Snapshot(r.slot);r.writes.push_back(std::move(w));}
 if(in.Flag()){r.violationBits=in.U();Finite(*r.violationBits);}if(in.Flag()){LocalReceipt p;p.id=in.Blob<16>();const auto outcome=in.U();Need(outcome<=static_cast<unsigned>(custody::Outcome::Cancelled));p.outcome=static_cast<custody::Outcome>(outcome);p.playerQuantity=in.Id();p.playerRevision=in.Id();p.worldRevision=in.Id();p.marketRevision=in.Id();p.issuerRevision=in.Id();r.receipt=p;}
 Need(in.at==bytes.size());ValidateShape(r);return r;
 }catch(...){return {};}}
}
std::optional<Record> Decode(std::string_view name,std::string_view bytes)noexcept{return DecodeRecord(name,bytes,false);}
std::optional<Record> DecodeAcceptance(std::string_view bytes)noexcept{return DecodeRecord({},bytes,true);}
Chain ValidateChain(std::span<const Record> records)noexcept{try{
 if(records.empty())return {};Need(records.size()<=8);std::array<const Record*,8> by{};for(const auto& r:records){ValidateShape(r);const auto i=static_cast<unsigned>(r.phase);Need(i<by.size()&&!by[i]&&SameIdentity(records.front(),r));by[i]=&r;}
 const auto* terminal=by[6]?by[6]:by[7];Need(!(by[6]&&by[7])&&!(by[2]&&by[3]));if(!terminal)return {};
 const bool accepted=Accepted(*terminal);const auto* plan=by[accepted?2:3];Need(!(accepted?by[3]:by[2]));if(!by[0]||!by[1]||!plan)return {};Need(SamePlan(*by[0],*by[1])&&SamePlan(*plan,*terminal));
 if(terminal->violationBits){if(!by[4]||!by[5])return {};Need(SamePlan(*plan,*by[4])&&SamePlan(*plan,*by[5]));}else Need(!by[4]&&!by[5]);
 Chain result;result.code=Code::TerminalObserved;result.terminal=*terminal;return result;
 }catch(...){Chain result;result.code=Code::Conflict;return result;}}
}
