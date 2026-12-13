#include "native-client-trade-wallet.hpp"
#include "native-character-journals.hpp"
#include "../gameplay/private-fsa-fill.hpp"
#include "../gameplay/native-market-availability.hpp"
#include "../gameplay/native-exact-exchange.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cwctype>
#include <cstring>
#include <limits>
#include <vector>

namespace stonks::clientwallet {
using namespace YYTK;using namespace Aurie;
namespace {
constexpr std::size_t MaxRows=256,MaxCompleted=4096;
struct Failure{Code code;};void Need(bool b,Code c=Code::UnsupportedShape){if(!b)throw Failure{c};}
template<class T>bool Nonzero(const T& a){return std::any_of(a.begin(),a.end(),[](auto b){return b!=0;});}
double Number(const RValue& v){Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);const auto n=v.ToDouble();Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(custody::Max));return n;}
std::uint64_t Count(const RValue& v){const auto n=Number(v);Need(n>=0&&std::floor(n)==n);return static_cast<std::uint64_t>(n);}
bool Truth(const RValue& v){if(v.m_Kind==VALUE_BOOL){Need(v.m_Real==0||v.m_Real==1);return v.m_Real==1;}return Count(v)==1;}
bool Valid(const custody::Quote& q){return Nonzero(q.context.world)&&Nonzero(q.context.session)&&Nonzero(q.context.player)&&Nonzero(q.id)&&Nonzero(q.issuer)&&Nonzero(q.nativeInputFingerprint)
 &&q.incarnation&&q.incarnation<=custody::Max&&q.generation&&q.generation<=custody::Max&&q.quantity&&q.quantity<=custody::Max&&q.gross&&q.gross<=custody::Max&&q.fee==0
 &&q.expiresAtMs<=custody::Max&&q.issuedAtMs<=custody::Max&&q.playerRevision<custody::Max&&q.worldRevision<custody::Max&&q.marketRevision<=custody::Max&&q.issuerRevision<custody::Max
 &&q.expiresAtMs>q.issuedAtMs&&(q.side==custody::Side::Buy||q.side==custody::Side::Sell);}
bool ReceiptMatches(const custody::Quote& q,const custody::Receipt& r){return Nonzero(r.id)&&static_cast<unsigned>(r.outcome)<=static_cast<unsigned>(custody::Outcome::Cancelled)&&r.world==q.context.world&&r.player==q.context.player&&r.quote==q.id&&r.issuer==q.issuer
 &&r.incarnation==q.incarnation&&r.generation==q.generation&&r.quantity==q.quantity&&r.gross==q.gross&&r.fee==0&&r.side==q.side
 &&r.playerQuantity<=custody::Max&&r.playerRevision<=custody::Max&&r.worldRevision<=custody::Max&&r.marketRevision<=custody::Max&&r.issuerRevision<=custody::Max
 &&!r.walletValidated&&!r.nativeApplied&&!r.wholeActorReady&&(r.outcome==custody::Outcome::Accepted)==r.custodyCommitted
 &&(!r.custodyCommitted||(r.playerRevision==q.playerRevision+1&&r.worldRevision==q.worldRevision+1&&r.issuerRevision==q.issuerRevision+1&&r.marketRevision==q.marketRevision));}
std::wstring Hex(const Key& k){constexpr wchar_t hex[]=L"0123456789abcdef";std::wstring s;for(auto b:k){s+=hex[b>>4];s+=hex[b&15];}return s;}
struct Handle{HANDLE h=INVALID_HANDLE_VALUE;Handle()=default;explicit Handle(HANDLE x):h(x){}~Handle(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;Handle(Handle&& x)noexcept:h(x.h){x.h=INVALID_HANDLE_VALUE;}};
std::wstring Lower(std::wstring s){std::transform(s.begin(),s.end(),s.begin(),[](wchar_t c){return static_cast<wchar_t>(towlower(c));});while(s.size()>7&&(s.back()==L'\\'||s.back()==L'/'))s.pop_back();return s;}
std::wstring Final(HANDLE h){std::wstring s(32768,L'\0');auto n=GetFinalPathNameByHandleW(h,s.data(),static_cast<DWORD>(s.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);Need(n&&n<s.size(),Code::StorageFailure);s.resize(n);return Lower(std::move(s));}
bool Dir(HANDLE h){BY_HANDLE_FILE_INFORMATION i{};return GetFileInformationByHandle(h,&i)&&(i.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&!(i.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT);}
std::vector<Handle> PinRoot(const std::filesystem::path& root){Need(root.is_absolute()&&root==root.lexically_normal()&&root.native().size()<=240&&root.root_name().native().size()==2,Code::StorageFailure);
 std::vector<Handle> pins;auto path=root.root_path();std::vector<std::filesystem::path> all{path};for(const auto& component:root.relative_path()){const auto c=Lower(component.native());Need(!c.empty()&&c!=L"."&&c!=L".."&&c!=L"stonks_9800"&&!c.starts_with(L"saveslot_"),Code::StorageFailure);path/=component;all.push_back(path);}Need(all.size()>1,Code::StorageFailure);
 for(const auto& p:all){Handle h(CreateFileW((L"\\\\?\\"+p.native()).c_str(),FILE_LIST_DIRECTORY|FILE_TRAVERSE|FILE_READ_ATTRIBUTES,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));Need(h.h!=INVALID_HANDLE_VALUE&&Dir(h.h)&&Final(h.h)==Lower(L"\\\\?\\"+p.native()),Code::StorageFailure);pins.push_back(std::move(h));}return pins;}
void U64(std::string& b,std::uint64_t n){for(unsigned i=0;i<8;++i)b+=static_cast<char>(n>>(8*i));}
void Blob(std::string& b,const auto& a){b.append(reinterpret_cast<const char*>(a.data()),a.size());}
void Num(std::string& b,double n){U64(b,std::bit_cast<std::uint64_t>(n));}
struct Write{const char* name;RValue before,after;std::optional<RValue> instance={};};
struct Terminal{custody::Quote quote;custody::Receipt receipt;Code code;std::uint64_t fee;};
custody::Digest Digest(std::string_view bytes){Need(bytes.size()<=65536);custody::Digest hash{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),hash.data(),static_cast<ULONG>(hash.size()))>=0,Code::StorageFailure);return hash;}
void Text(std::string& bytes,std::string_view text){Need(text.size()<=1024);U64(bytes,text.size());bytes+=text;}
custody::Digest FrontierDigest(const custody::Digest& previous,const clientcharacter::LocalCharacter& character,const CompletedTrade& trade,std::uint64_t ordinal){
 std::string b="NCWF1";Blob(b,previous);U64(b,ordinal);const auto& a=character.affinity;Blob(b,a.remoteWorld);Blob(b,a.session);Blob(b,a.player);Blob(b,a.remoteHost);
 for(auto n:{a.configurationRevision,a.creationEpoch,a.incarnation,a.connectionGeneration})U64(b,n);U64(b,a.playerLimit);U64(b,static_cast<std::uint64_t>(character.controller));Blob(b,character.localCreation.worldId);
 const auto& c=character.localCreation.context;Blob(b,c.session);Blob(b,c.host);U64(b,c.requestId);Text(b,c.slotKey);Text(b,c.playerName);Text(b,c.gameName);U64(b,c.mappingRevision);for(auto n:{c.requestedDifficulty,c.cashPreset,c.companyCount,c.dividendsOption,c.luckOption,c.playerLimit})U64(b,n);Num(b,c.clockRate);Num(b,c.startingCash);for(auto n:c.nativeRules)U64(b,n);U64(b,static_cast<unsigned>(character.localCreation.phase));U64(b,character.localCreation.nativeAssigned?1:0);
 const auto& q=trade.quote;Blob(b,q.context.world);Blob(b,q.context.session);Blob(b,q.context.player);Blob(b,q.id);Blob(b,q.issuer);Blob(b,q.nativeInputFingerprint);for(auto n:{q.incarnation,q.generation,q.playerRevision,q.worldRevision,q.marketRevision,q.issuerRevision,q.quantity,q.gross,q.fee,q.issuedAtMs,q.expiresAtMs})U64(b,n);U64(b,static_cast<unsigned>(q.side));
 const auto& r=trade.receipt;Blob(b,r.id);Blob(b,r.world);Blob(b,r.player);Blob(b,r.quote);Blob(b,r.issuer);for(auto n:{r.incarnation,r.generation,r.quantity,r.gross,r.fee,r.playerQuantity,r.playerRevision,r.worldRevision,r.marketRevision,r.issuerRevision})U64(b,n);U64(b,static_cast<unsigned>(r.side));U64(b,static_cast<unsigned>(r.outcome));U64(b,r.custodyCommitted?1:0);U64(b,r.walletValidated?1:0);U64(b,r.nativeApplied?1:0);U64(b,r.wholeActorReady?1:0);
 U64(b,trade.localFee);U64(b,static_cast<unsigned>(trade.result));U64(b,trade.journals.size());for(const auto& j:trade.journals){U64(b,static_cast<unsigned>(j.phase));U64(b,j.byteCount);Blob(b,j.fingerprint);}return Digest(b);
}
// These are private long-position and income/expense records. Shared issued,
// price, liquidity, graph and player price-impact fields are never setters.
constexpr std::array<const char*,5> Arrays{"company_ac","company_ac_average","company_ac_bought_number","company_rashod","company_dohod"};
constexpr std::array<const char*,4> FsaArrays{"company_kupleno","company_checkdays","company_riznycya","company_fsa_floor"};
constexpr std::array<const char*,2> UiHoldingCaches{"ac_vchera","comp_ac_start"};
// Native regular-long figa charges Buy fillPrice*quantity unchanged, but
// multiplies Sale proceeds by kommisia (the retained fraction, not a fee rate).
// whole_yen_v1 rounds the resulting net proceeds once at our debit boundary.
std::optional<std::uint64_t> LocalFee(std::uint64_t gross,double retained,custody::Side side,const std::function<double(double)>& round)noexcept{try{
 if(!gross||gross>custody::Max||!std::isfinite(retained)||retained<0||retained>1||!round)return {};
 if(side==custody::Side::Buy)return 0;if(side!=custody::Side::Sell)return {};
 const auto net=round(static_cast<double>(gross)*retained);if(!std::isfinite(net)||net<0||net>static_cast<double>(gross)||std::floor(net)!=net)return {};
 return gross-static_cast<std::uint64_t>(net);
 }catch(...){return {};}}
std::optional<std::array<double,5>> LongAccounting(const std::array<double,5>& before,custody::Side side,std::uint64_t quantity,std::uint64_t gross,std::uint64_t fee)noexcept{
 if(!quantity||quantity>custody::Max||!gross||gross>custody::Max||fee>custody::Max-gross)return {};for(auto n:before)if(!std::isfinite(n)||n<0||n>static_cast<double>(custody::Max))return {};if(std::floor(before[0])!=before[0])return {};const auto basis=before[0]*before[1];if(!std::isfinite(basis)||basis>static_cast<double>(custody::Max))return {};
 auto after=before;const auto q=static_cast<double>(quantity);if(side==custody::Side::Buy){after[0]+=q;if(after[0]>static_cast<double>(custody::Max))return {};const auto total=basis+static_cast<double>(gross+fee);if(total>static_cast<double>(custody::Max))return {};after[1]=total/after[0];after[2]+=q;after[3]+=static_cast<double>(gross+fee);}else if(side==custody::Side::Sell){if(q>before[0]||fee>gross)return {};after[0]-=q;if(after[0]==0)after[1]=0;after[4]+=static_cast<double>(gross-fee);}else return {};for(auto n:after)if(!std::isfinite(n)||n<0||n>static_cast<double>(custody::Max))return {};return after;
}
bool QuoteForCharacter(const custody::Quote& q,const clientcharacter::LocalCharacter& c){return Valid(q)&&q.context.world==c.affinity.remoteWorld&&q.context.session==c.affinity.session&&q.context.player==c.affinity.player&&q.incarnation==c.affinity.incarnation;}
bool WorldForQuote(const clientworld::Snapshot& frame,const custody::Quote& q,const clientcharacter::LocalCharacter& c){return QuoteForCharacter(q,c)&&frame.schema==clientworld::Schema&&frame.sequence>0&&frame.world==q.context.world&&frame.session==q.context.session&&frame.clock.weekday<=6&&frame.clock.marketClosed<=1&&std::isfinite(frame.clock.nativeDateTime);}
bool Memory(const void* p,std::size_t n){const auto a=reinterpret_cast<std::uintptr_t>(p);if(!p||!n||n>UINTPTR_MAX-a)return false;auto at=a;const auto end=a+n;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;const auto k=m.Protect&255;if(k!=PAGE_READONLY&&k!=PAGE_READWRITE&&k!=PAGE_WRITECOPY&&k!=PAGE_EXECUTE_READ&&k!=PAGE_EXECUTE_READWRITE&&k!=PAGE_EXECUTE_WRITECOPY)return false;const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(base>at||m.RegionSize>UINTPTR_MAX-base||base+m.RegionSize<=at)return false;at=std::min(end,base+m.RegionSize);}return true;}
bool HashPin(bool steam,std::uint32_t gog,std::uint32_t st,std::size_t count,const char* gogHash,const char* steamHash){const auto* p=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+(steam?st:gog);if(!Memory(p,count))return false;std::array<unsigned char,32> digest{};if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<PUCHAR>(p),static_cast<ULONG>(count),digest.data(),32)<0)return false;constexpr char hex[]="0123456789abcdef";std::string actual;for(auto b:digest){actual+=hex[b>>4];actual+=hex[b&15];}return actual==(steam?steamHash:gogHash);}
bool Pins(bool steam){return HashPin(steam,0x1ae3560,0x1b16680,0x8d4a,"50e70863ce638e6fca8d163f02f13aecbbdc6706d6c20840a99f15abc6f274cd","ddb54db24ec6476deb013c5705da61b9a0b79e14717d2d2afdf4e843114e0d6c")
 &&HashPin(steam,0xbed390,0xbfc870,0xad3,"693d8abfc76b85c0babc3ad08c6315cee643ec6b798e05107b24ef9cd14a28e2","6c227da7d03c58686025cd23087329dfcb1eacfe0a785459e72445f15ed0b679")
 &&HashPin(steam,0x1ad40a0,0x1b071c0,0x866,"825991e4035108471a484a83b94bad3d025cfdb8c8b7f4fe1ee413bfda23bca3","d8966c36b2d90e3e0e35984fab7ca1f5e5d71b3d7a595f117df9363dd045e9d2")
 &&HashPin(steam,0x4fc280,0x4fe7f0,0x564,"43ce0dd582513618d664c1734438f68882c51d3f627fe40aca83a5786d2bb827","df594d8ad8d07ce11ad5d6a75f9018cac7abdcf15e401150c8f89343adc56690")
 &&HashPin(steam,0x753410,0x7569a0,0x21b0,"528f84a418742cdc25798e516894f51a67c2b20191e285e6d165ab2d1e1cb97d","358e1da148923914c13fcf6b28e5c1b4286130c06ec82711bbd46807b42e0bb1");}
}
struct NativeClientTradeWallet::Impl {
 std::filesystem::path journalBase;
 YYTKInterface* engine;bool steam;Callbacks callbacks;DWORD thread=0;bool bound=false,running=false,recovery=false,frontierAvailable=false;const char* stage="input";
 clientcharacter::LocalCharacter character;std::vector<Handle> pins;std::optional<custody::Quote> pending;unsigned slot=0;
 std::uint64_t fee=0;double commission=0,oldUiHeld=0;std::array<double,Arrays.size()> portfolio{};std::vector<Terminal> completed;std::optional<double> violation;
 std::vector<JournalEvidence> activeEvidence;std::vector<clientjournal::Record> activeRecords;
 // Keep the checked plan as plain data. Native arrays created by Clone
 // may be collected while the game waits for a remote receipt.
 std::optional<clientjournal::Record> acceptance;
 std::optional<std::string> acceptanceBytes;
 std::vector<CompletedTrade> completedTrades;custody::Digest frontierFingerprint{};
 std::optional<EpochData> epoch;std::vector<custody::Key> coveredQuotes;
 RValue Global(const char* name){Need(Truth(engine->CallBuiltin("variable_global_exists",{RValue(name)})));return engine->CallBuiltin("variable_global_get",{RValue(name)});}
 RValue Member(const RValue& self,const char* name){Need(Truth(engine->CallBuiltin("variable_instance_exists",{self,RValue(name)})));return engine->CallBuiltin("variable_instance_get",{self,RValue(name)});}
 std::optional<RValue> Exchange(){const auto found=gameplay::FindExactNativeExchange(*engine);Need(found.valid,Code::WrongBinding);return found.instance;}
 RValue Read(const Write& w){return w.instance?Member(*w.instance,w.name):Global(w.name);}
 void Set(const Write& w,const RValue& value){if(w.instance)engine->CallBuiltin("variable_instance_set",{*w.instance,RValue(w.name),value});else engine->CallBuiltin("variable_global_set",{RValue(w.name),value});}
 void Same(){Need(bound&&thread==GetCurrentThreadId(),Code::WrongThread);Need(static_cast<bool>(callbacks.currentCharacter),Code::WrongBinding);auto actual=callbacks.currentCharacter();Need(actual.has_value(),Code::Unavailable);Need(actual->nativeCharacterPresent&&actual->nativeSaveListed&&actual->controller==character.controller&&actual->affinity==character.affinity
   &&actual->localCreation.worldId==character.localCreation.worldId&&actual->localCreation.context==character.localCreation.context,Code::WrongBinding);
  const auto asset=engine->CallBuiltin("asset_get_index",{RValue("o_control")});Need(Count(engine->CallBuiltin("instance_number",{asset}))==1,Code::WrongBinding);auto self=engine->CallBuiltin("instance_find",{asset,RValue(0)});Need(Truth(engine->CallBuiltin("instance_exists",{self})),Code::WrongBinding);
  auto id=Member(self,"id"),type=Member(self,"object_index");Need((id.m_Kind==VALUE_REF||Number(id)>=0)&&(type.m_Kind==VALUE_REF||Number(type)>=0),Code::WrongBinding);Need(id.ToInt64()==character.controller&&type.ToInt64()==asset.ToInt64(),Code::WrongBinding);
  Need(Number(Member(self,"onlyload"))<0&&Count(Global("stonks_mp_native_world_ready"))==1&&Count(Global("startmode"))==0,Code::WrongBinding);
  auto current=Global("current_save_slot");Need(current.m_Kind==VALUE_STRING&&character.localCreation.context.slotKey==current.ToCString(),Code::WrongBinding);
 }
 void NewReservationAvailable(const custody::Quote& q,bool newsOffer){
  stage="reserve_current_world";Need(static_cast<bool>(callbacks.currentWorld),Code::Unavailable);const auto frame=callbacks.currentWorld();Need(frame&&WorldForQuote(*frame,q,character),Code::WrongBinding);Same();
  const auto asset=engine->CallBuiltin("asset_get_index",{RValue("o_control")});const auto self=engine->CallBuiltin("instance_find",{asset,RValue(0)});
  stage="reserve_current_date";const auto date=Number(Member(self,"mydatetime"));Need(date==frame->clock.nativeDateTime,Code::WrongBinding);Need(Count(engine->CallBuiltin("date_get_weekday",{RValue(date)}))==frame->clock.weekday,Code::WrongBinding);
  if(newsOffer){
   // The seller's fixed quote does not require an open Exchange window.
   stage="reserve_offer_ban";Need(q.side==custody::Side::Buy&&Number(Global("insader_zaborona"))!=1,Code::Unavailable);
   return;
  }
  stage="reserve_market_closed";Need(frame->clock.marketClosed==0,Code::Unavailable);
  stage="reserve_personal_work";const auto work=gameplay::NativeWorkUnavailable(Global("parttimework_days"),frame->clock.weekday);Need(work.has_value());Need(!*work,Code::Unavailable);
  // Recheck the actual private ban at the same final pre-debit boundary.
  stage="reserve_personal_trading_ban";Need(Number(Global("insader_zaborona"))!=1,Code::Unavailable);
  stage="reserve_native_exchange_cutoff";const auto exchange=Exchange();Need(exchange.has_value(),Code::Unavailable);
  const auto exchangeId=Member(*exchange,"id");Need((exchangeId.m_Kind==VALUE_REF||Count(exchangeId)<=INT32_MAX)&&exchangeId.ToInt64()>=0&&exchangeId.ToInt64()<=INT32_MAX,Code::WrongBinding);
  const auto cutoff=gameplay::NativeExchangeCutoff(Member(*exchange,"timeout"),Global("diff_limits"),Member(self,"timer"));Need(cutoff.has_value());Need(!*cutoff,Code::Unavailable);
 }
 std::size_t Size(RValue& v){std::size_t n=0;Need(v.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(v,n))&&n<=MaxRows);return n;}
 RValue* At(RValue& v,std::size_t i){RValue* out=nullptr;Need(AurieSuccess(engine->GetArrayEntry(v,i,out))&&out);return out;}
 RValue Clone(RValue& a){auto n=Size(a);auto b=engine->CallBuiltin("array_create",{RValue(static_cast<double>(n)),RValue(0.0)});Need(Size(b)==n);for(std::size_t i=0;i<n;++i){auto* v=At(a,i);Number(*v);*At(b,i)=*v;}return b;}
 double PersonalLimit(const RValue& exchange){Need(Pins(steam),Code::WrongBinding);const auto method=Member(exchange,"get_stock_allowed_limit");Need(Truth(engine->CallBuiltin("is_method",{method})),Code::WrongBinding);auto index=engine->CallBuiltin("method_get_index",{method});std::uint64_t raw=0;std::memcpy(&raw,&index,sizeof(raw));Need(index.m_Kind==VALUE_REF&&(raw&0xffffffff00000000ULL)==0x0100000500000000ULL,Code::WrongBinding);const auto id=raw&0xffffffffULL;Need(id>=100000&&id<=INT_MAX,Code::WrongBinding);CScript* script=nullptr;Need(AurieSuccess(engine->GetScriptData(static_cast<int>(id)-100000,script))&&Memory(script,sizeof(CScript))&&Memory(script->m_Functions,sizeof(YYGMLFuncs)),Code::WrongBinding);Need(reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction)==reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+(steam?0x1b071c0:0x1ad40a0),Code::WrongBinding);
  const auto actualSelf=engine->CallBuiltin("method_get_self",{method});Need(actualSelf.m_Kind==VALUE_REF||Count(actualSelf)<=INT32_MAX,Code::WrongBinding);const auto expected=Member(exchange,"id");Need(expected.m_Kind==VALUE_REF||Count(expected)<=INT32_MAX,Code::WrongBinding);Need(actualSelf.ToInt64()==expected.ToInt64(),Code::WrongBinding);
  std::array<RValue,3> before;constexpr std::array<const char*,3> names{"company_number_a","company_limit_kil","company_limit_kil_perk"};for(std::size_t i=0;i<3;++i){auto a=Global(names[i]);before[i]=Clone(a);}auto args=engine->CallBuiltin("array_create",{RValue(1),RValue(static_cast<double>(slot))});Need(Size(args)==1);const auto result=engine->CallBuiltin("method_call",{method,args});const auto limit=Number(result);Need(limit>=0);for(std::size_t i=0;i<3;++i)Need(Equal(Global(names[i]),before[i]),Code::NativeFailure);Same();return limit;
 }
 bool Equal(RValue a,RValue b){if(a.m_Kind!=b.m_Kind)return false;if(a.m_Kind!=VALUE_ARRAY)return std::bit_cast<std::uint64_t>(Number(a))==std::bit_cast<std::uint64_t>(Number(b));auto n=Size(a);if(Size(b)!=n)return false;for(std::size_t i=0;i<n;++i){auto* x=At(a,i);auto* y=At(b,i);if(x->m_Kind!=y->m_Kind||std::bit_cast<std::uint64_t>(Number(*x))!=std::bit_cast<std::uint64_t>(Number(*y)))return false;}return true;}
 std::string EncodeJournal(const custody::Quote& q,const std::vector<Write>& writes,const custody::Receipt* receipt=nullptr){Need(!pins.empty()&&Dir(pins.back().h),Code::StorageFailure);std::string b="NCWE1";Blob(b,q.context.world);Blob(b,q.context.session);Blob(b,q.context.player);Blob(b,character.affinity.remoteHost);Blob(b,character.localCreation.worldId);U64(b,character.affinity.incarnation);U64(b,character.localCreation.context.requestId);U64(b,static_cast<std::uint64_t>(character.controller));Blob(b,q.id);Blob(b,q.issuer);Blob(b,q.nativeInputFingerprint);
  for(auto v:{q.incarnation,q.generation,q.quantity,q.gross,q.fee,q.playerRevision,q.worldRevision,q.marketRevision,q.issuerRevision,q.issuedAtMs,q.expiresAtMs})U64(b,v);U64(b,static_cast<unsigned>(q.side));U64(b,slot);U64(b,fee);Num(b,commission);U64(b,writes.size());
  // A trade journal stores only this issuer's typed numeric rows, not a copy
  // of every position. Complete arrays remain detached in memory for checked
  // in-process rollback. This file is NOT a restorable native actor/save.
  for(const auto& w:writes){const std::string name=w.name;U64(b,name.size());b+=name;U64(b,w.instance?1:0);if(w.instance){auto id=Member(*w.instance,"id");Need(id.m_Kind==VALUE_REF||Count(id)<=INT32_MAX);const auto n=id.ToInt64();Need(n>=0&&n<=INT32_MAX);U64(b,static_cast<std::uint64_t>(n));}for(auto value:{w.before,w.after}){U64(b,static_cast<unsigned>(value.m_Kind));if(value.m_Kind==VALUE_ARRAY){const auto n=Size(value);Need(n>slot);U64(b,n);auto* v=At(value,slot);U64(b,static_cast<unsigned>(v->m_Kind));Num(b,Number(*v));}else Num(b,Number(value));}}
  U64(b,violation?1:0);if(violation)Num(b,*violation);U64(b,receipt?1:0);if(receipt){Blob(b,receipt->id);U64(b,static_cast<unsigned>(receipt->outcome));U64(b,receipt->playerQuantity);U64(b,receipt->playerRevision);U64(b,receipt->worldRevision);U64(b,receipt->marketRevision);U64(b,receipt->issuerRevision);}Need(b.size()<=8192,Code::StorageFailure);return b;
 }
 void Journal(const custody::Quote& q,const char* phase,const std::vector<Write>& writes,const custody::Receipt* receipt=nullptr){Need(!pins.empty()&&Dir(pins.back().h),Code::StorageFailure);auto b=EncodeJournal(q,writes,receipt);
  std::wstring suffix;while(*phase)suffix+=static_cast<wchar_t>(*phase++);const auto filename=Hex(q.id)+L"-"+suffix+L".nwe";std::string basename;for(const auto c:filename)basename+=static_cast<char>(c);auto decoded=clientjournal::Decode(basename,b);Need(decoded&&decoded->quote==q,Code::StorageFailure);if(epoch){const auto wrapped=WrapEpochJournal(b,*epoch);Need(wrapped.has_value(),Code::StorageFailure);b=*wrapped;const auto actual=DecodeEpochJournal(basename,b);Need(actual&&actual->epoch==epoch->id&&actual->epochFingerprint==epoch->fingerprint&&actual->record==*decoded,Code::StorageFailure);}const auto fingerprint=Digest(b);Need(activeRecords.size()<8&&activeEvidence.size()==activeRecords.size(),Code::StorageFailure);
  // Once a phase-file creation is attempted, any exception must preserve an
  // ambiguous journal failure even when pending has not yet been assigned.
  struct JournalWrite{Impl& state;bool done=false;~JournalWrite(){if(!done){state.recovery=true;state.frontierAvailable=false;}}} attempt{*this};
  const auto target=callbacks.journalRoot/filename;Handle file(CreateFileW((L"\\\\?\\"+target.native()).c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_WRITE_THROUGH,nullptr));Need(file.h!=INVALID_HANDLE_VALUE,Code::StorageFailure);
  BY_HANDLE_FILE_INFORMATION i{};Need(GetFileInformationByHandle(file.h,&i)&&!(i.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&i.nNumberOfLinks==1&&Final(file.h)==Final(pins.back().h)+L"\\"+filename,Code::StorageFailure);DWORD n=0;Need(WriteFile(file.h,b.data(),static_cast<DWORD>(b.size()),&n,nullptr)&&n==b.size()&&FlushFileBuffers(file.h),Code::StorageFailure);LARGE_INTEGER zero{};Need(SetFilePointerEx(file.h,zero,nullptr,FILE_BEGIN),Code::StorageFailure);std::string read(b.size(),'\0');Need(ReadFile(file.h,read.data(),static_cast<DWORD>(read.size()),&n,nullptr)&&n==read.size()&&read==b,Code::StorageFailure);
  activeRecords.push_back(*decoded);activeEvidence.push_back({decoded->phase,static_cast<std::uint64_t>(b.size()),fingerprint});attempt.done=true;
 }
 void Apply(std::vector<Write>& writes){frontierAvailable=false;Same();for(const auto& w:writes)Need(Equal(Read(w),w.before),Code::Conflict);std::size_t attempted=0;
  try{for(const auto& w:writes){++attempted;Set(w,w.after);}for(const auto& w:writes)Need(Equal(Read(w),w.after),Code::NativeFailure);Same();}
  catch(...){bool restored=true;for(std::size_t i=attempted;i>0;--i)try{Set(writes[i-1],writes[i-1].before);}catch(...){restored=false;}for(std::size_t i=0;i<attempted;++i)try{if(!Equal(Read(writes[i]),writes[i].before))restored=false;}catch(...){restored=false;}recovery=true;Need(restored,Code::RecoveryPending);throw;}
 }
 // Names belong to the caller's journal record for this synchronous use.
 std::vector<Write> Materialize(const std::vector<clientjournal::Write>& source){std::vector<Write> out;std::vector<std::string_view> names;
  for(const auto& w:source){Need(!w.instance&&std::find(names.begin(),names.end(),w.name)==names.end(),Code::WrongBinding);names.push_back(w.name);
   const bool array=std::any_of(Arrays.begin(),Arrays.end(),[&](const auto* n){return w.name==n;})||std::any_of(FsaArrays.begin(),FsaArrays.end(),[&](const auto* n){return w.name==n;});
   Need(array||w.name=="money"||w.name=="rashod"||w.name=="dohod"||w.name=="sobivartist",Code::WrongBinding);
   Need(w.before.array==array&&w.after.array==array&&w.after.cell.kind==VALUE_REAL,Code::WrongBinding);
   auto actual=Global(w.name.c_str());const auto expected=std::bit_cast<double>(w.before.cell.bits),next=std::bit_cast<double>(w.after.cell.bits);
   Need(std::isfinite(expected)&&std::isfinite(next)&&std::abs(expected)<=static_cast<double>(custody::Max)&&std::abs(next)<=static_cast<double>(custody::Max),Code::InvalidInput);
   if(array){Need(Size(actual)==w.before.backingLength&&w.before.backingLength==w.after.backingLength&&w.before.backingLength>slot,Code::Conflict);
    Need(std::bit_cast<std::uint64_t>(Number(*At(actual,slot)))==w.before.cell.bits,Code::Conflict);auto old=Clone(actual),after=Clone(actual);*At(after,slot)=RValue(next);out.push_back({w.name.c_str(),old,after});}
   else{Need(std::bit_cast<std::uint64_t>(Number(actual))==w.before.cell.bits,Code::Conflict);out.push_back({w.name.c_str(),actual,RValue(next)});}
  }return out;
 }
 std::vector<Write> AcceptedWrites(const custody::Quote& q,bool newsOffer){
  std::vector<Write> writes;const auto cash=Global("money");const auto balance=Number(cash);
  stage="accepted_issuer_binding";Need(callbacks.issuerCurrent&&callbacks.issuerCurrent(q,slot),Code::WrongBinding);std::array<RValue,Arrays.size()> before;std::array<RValue,Arrays.size()> after;for(std::size_t i=0;i<Arrays.size();++i){auto actual=Global(Arrays[i]);before[i]=Clone(actual);Need(Size(before[i])>slot&&Number(*At(before[i],slot))==portfolio[i],Code::Conflict);after[i]=Clone(before[i]);}
  const auto quantity=static_cast<double>(q.quantity);const auto accounting=LongAccounting(portfolio,q.side,q.quantity,q.gross,fee);Need(accounting.has_value());const auto values=*accounting;
  stage="accepted_position_preflight";
  if(q.side==custody::Side::Buy){const auto expenses=Global("rashod");const auto next=Number(expenses)+static_cast<double>(q.gross+fee);Need(std::isfinite(next)&&std::abs(next)<=static_cast<double>(custody::Max));writes.push_back({"rashod",expenses,RValue(next)});}
  else{const auto proceeds=static_cast<double>(q.gross-fee),credit=balance+proceeds;Need(std::isfinite(credit)&&credit<=static_cast<double>(custody::Max));writes.push_back({"money",cash,RValue(credit)});const auto income=Global("dohod"),basis=Global("sobivartist");const auto nextIncome=Number(income)+proceeds,nextBasis=Number(basis)+portfolio[1]*quantity;Need(std::isfinite(nextIncome)&&std::abs(nextIncome)<=static_cast<double>(custody::Max)&&std::isfinite(nextBasis)&&std::abs(nextBasis)<=static_cast<double>(custody::Max));writes.push_back({"dohod",income,RValue(nextIncome)});writes.push_back({"sobivartist",basis,RValue(nextBasis)});}
  for(std::size_t i=0;i<Arrays.size();++i){Need(std::isfinite(values[i])&&values[i]>=0&&values[i]<=static_cast<double>(custody::Max));*At(after[i],slot)=RValue(values[i]);writes.push_back({Arrays[i],before[i],after[i]});}
  // A fixed News contract has no Exchange basket or intraday trading delta.
  if(newsOffer)return writes;
  stage="accepted_fsa_plan";std::array<RValue,4> fsaBefore;std::array<double,4> fsaValues{};for(std::size_t i=0;i<4;++i){auto actual=Global(FsaArrays[i]);fsaBefore[i]=Clone(actual);Need(Size(fsaBefore[i])>slot);fsaValues[i]=Number(*At(fsaBefore[i],slot));}
  const auto plan=privatefsa::PlanFill({fsaValues[0],fsaValues[1],fsaValues[2],fsaValues[3]},values[0]-oldUiHeld,static_cast<double>(Count(Global("diff_fsa"))),[&](double n){return Number(engine->CallBuiltin("round",{RValue(n)}));});Need(plan.has_value());violation=plan->violationIntensity;
  if(plan->touched){const std::array<double,4> result{plan->after.kupleno,plan->after.checkdays,plan->after.riznycya,plan->after.floor};for(std::size_t i=0;i<4;++i){auto a=Clone(fsaBefore[i]);*At(a,slot)=RValue(result[i]);writes.push_back({FsaArrays[i],fsaBefore[i],a});}}
  return writes;
 }
 void Porush(double intensity){Need(std::isfinite(intensity)&&intensity>=0&&intensity<=static_cast<double>(custody::Max)&&Pins(steam),Code::WrongBinding);CInstance* global=nullptr;Need(AurieSuccess(engine->GetGlobalInstance(&global))&&global,Code::NativeFailure);void* pointer=nullptr;Need(AurieSuccess(engine->GetNamedRoutinePointer("gml_Script_porushennya",&pointer))&&Memory(pointer,sizeof(CScript)),Code::WrongBinding);const auto* script=static_cast<CScript*>(pointer);const auto entry=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+(steam?0xbfc870:0xbed390);Need(Memory(script->m_Functions,sizeof(YYGMLFuncs))&&reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction)==entry,Code::WrongBinding);RValue output;Need(AurieSuccess(engine->CallGameScriptEx(output,"gml_Script_porushennya",global,global,{RValue(intensity)})),Code::NativeFailure);Need(output.m_Kind==VALUE_UNDEFINED,Code::NativeFailure);}
 void Complete(const custody::Quote& q,const custody::Receipt& receipt,Code result){
  Same();
  Need(result==Code::Applied||result==Code::Refunded,Code::Conflict);Need(activeRecords.size()==activeEvidence.size()&&completed.size()==completedTrades.size(),Code::Conflict);
  const auto chain=clientjournal::ValidateChain(activeRecords);Need(chain.code==clientjournal::Code::TerminalObserved&&chain.terminal&&chain.terminal->quote==q&&chain.terminal->receipt&&chain.terminal->receipt->id==receipt.id,Code::StorageFailure);
  CompletedTrade trade{q,receipt,fee,result,activeEvidence};auto fingerprint=FrontierDigest(completedTrades.empty()?custody::Digest{}:frontierFingerprint,character,trade,completedTrades.size()+1);if(epoch){const auto legacy=FrontierDigest({},character,trade,completedTrades.size()+1);const auto next=EpochStep(*epoch,frontierFingerprint,legacy,completedTrades.size()+1);Need(next.has_value(),Code::StorageFailure);fingerprint=*next;}
  completed.push_back({q,receipt,result,fee});completedTrades.push_back(std::move(trade));frontierFingerprint=fingerprint;
  pending.reset();frontierAvailable=true;
 }
 Result Status(Code c)const{Result r;r.code=c;r.stage=stage;r.localFee=fee;r.escrowPending=pending.has_value();r.recoveryPending=recovery;r.applied=c==Code::Applied;r.refunded=c==Code::Refunded;return r;}
 bool BoundQuote(const custody::Quote& q)const{return QuoteForCharacter(q,character);}
};
bool PrepareCharacterJournalRoot(const std::filesystem::path& base,std::uint64_t incarnation)noexcept{try{
 const auto root=clientjournal::RootForIncarnation(base,incarnation);if(!root)return false;
 const auto basePins=PinRoot(base);if(incarnation>1)std::filesystem::create_directory(*root);
 const auto pins=PinRoot(*root);return !basePins.empty()&&!pins.empty();
}catch(...){return false;}}
NativeClientTradeWallet::NativeClientTradeWallet(YYTKInterface* e,bool steam,Callbacks cb):impl_(std::make_unique<Impl>()){impl_->engine=e;impl_->steam=steam;impl_->journalBase=cb.journalRoot;impl_->callbacks=std::move(cb);}
NativeClientTradeWallet::~NativeClientTradeWallet()=default;
bool NativeClientTradeWallet::Bind(DWORD t,const clientcharacter::LocalCharacter& c)noexcept{auto& s=*impl_;try{Need(s.engine&&!s.bound&&!s.running&&t&&t==GetCurrentThreadId()&&c.nativeCharacterPresent&&c.nativeSaveListed&&c.controller>=0&&c.controller<=INT32_MAX&&Nonzero(c.affinity.remoteWorld)&&Nonzero(c.affinity.session)&&Nonzero(c.affinity.player)&&c.affinity.incarnation,Code::WrongBinding);s.character=c;s.thread=t;const auto journal=clientjournal::RootForIncarnation(s.journalBase,c.affinity.incarnation);Need(journal.has_value(),Code::WrongBinding);s.callbacks.journalRoot=*journal;if(c.affinity.incarnation>1){const auto basePins=PinRoot(s.journalBase);std::filesystem::create_directory(*journal);}s.pins=PinRoot(s.callbacks.journalRoot);
 for(const auto& entry:std::filesystem::directory_iterator(s.callbacks.journalRoot))if(entry.path().extension()==L".nwe"){s.recovery=true;return false;}Need(Pins(s.steam),Code::WrongBinding);s.completed.reserve(MaxCompleted);s.completedTrades.reserve(MaxCompleted);s.activeRecords.reserve(8);s.activeEvidence.reserve(8);s.bound=true;s.Same();const auto initial=InitialFrontier(c);Need(initial.has_value(),Code::WrongBinding);s.frontierFingerprint=*initial;s.frontierAvailable=true;return true;}catch(...){s.bound=false;return false;}}
bool NativeClientTradeWallet::BindResumed(DWORD t,const clientcharacter::LocalCharacter& c,const ResumeEpoch& epoch)noexcept{auto& s=*impl_;try{
 Need(s.engine&&!s.bound&&!s.running&&!s.recovery&&t&&t==GetCurrentThreadId()&&SameCharacter(c,epoch.Data().character),Code::WrongBinding);const auto journal=clientjournal::RootForIncarnation(s.journalBase,c.affinity.incarnation);Need(journal.has_value(),Code::WrongBinding);s.callbacks.journalRoot=*journal;const auto fp=FingerprintEpoch(epoch.Data());Need(fp&&*fp==epoch.Data().fingerprint,Code::WrongBinding);const auto inventory=FingerprintInventory(epoch.Journals());Need(inventory&&*inventory==epoch.Data().inventoryFingerprint&&epoch.Journals().size()==epoch.Data().journalCount,Code::WrongBinding);const auto encodedRoot=std::filesystem::path(std::u8string(epoch.Data().journalRoot.begin(),epoch.Data().journalRoot.end()));Need(Lower(encodedRoot.native())==Lower(s.callbacks.journalRoot.native()),Code::WrongBinding);
 s.thread=t;s.character=c;s.pins=PinRoot(s.callbacks.journalRoot);std::vector<CoveredJournal> actual;std::uint64_t total=0;
 for(const auto& entry:std::filesystem::directory_iterator(s.callbacks.journalRoot)){if(Lower(entry.path().extension().native())!=L".nwe")continue;Need(actual.size()<MaxHistoryJournals,Code::StorageFailure);const auto wide=entry.path().filename().native();Need(wide.size()<=64,Code::StorageFailure);std::string name;for(const auto ch:wide){Need(ch<128,Code::StorageFailure);name+=static_cast<char>(ch);}const auto expected=std::find_if(epoch.Journals().begin(),epoch.Journals().end(),[&](const auto& j){return j.basename==name;});Need(expected!=epoch.Journals().end(),Code::RecoveryPending);Handle file(CreateFileW((L"\\\\?\\"+entry.path().native()).c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));Need(file.h!=INVALID_HANDLE_VALUE,Code::StorageFailure);BY_HANDLE_FILE_INFORMATION info{};LARGE_INTEGER size{};Need(GetFileInformationByHandle(file.h,&info)&&!(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&info.nNumberOfLinks==1&&GetFileSizeEx(file.h,&size)&&size.QuadPart>0&&size.QuadPart<=8192&&static_cast<std::uint64_t>(size.QuadPart)==expected->byteCount&&Final(file.h)==Final(s.pins.back().h)+L"\\"+Lower(wide),Code::StorageFailure);std::string bytes(static_cast<std::size_t>(size.QuadPart),'\0');DWORD read=0;Need(ReadFile(file.h,bytes.data(),static_cast<DWORD>(bytes.size()),&read,nullptr)&&read==bytes.size()&&Digest(bytes)==expected->fingerprint,Code::RecoveryPending);Need(total<=32*1024*1024-bytes.size(),Code::StorageFailure);total+=bytes.size();actual.push_back(*expected);}
 std::sort(actual.begin(),actual.end(),[](const auto& a,const auto& b){return a.basename<b.basename;});Need(actual==epoch.Journals()&&Pins(s.steam),Code::RecoveryPending);s.epoch=epoch.Data();s.coveredQuotes=epoch.CoveredQuotes();s.frontierFingerprint=s.epoch->fingerprint;s.frontierAvailable=true;s.completed.reserve(MaxCompleted);s.completedTrades.reserve(MaxCompleted);s.activeRecords.reserve(8);s.activeEvidence.reserve(8);s.bound=true;s.Same();return true;
 }catch(...){s.bound=false;s.recovery=true;s.frontierAvailable=false;return false;}}
Result NativeClientTradeWallet::Reserve(const custody::Quote& q,unsigned nativeSlot,bool newsOffer)noexcept{auto& s=*impl_;if(!s.thread||GetCurrentThreadId()!=s.thread){Result r;r.code=Code::WrongThread;return r;}if(s.running)return s.Status(Code::Conflict);s.running=true;struct Exit{bool& r;~Exit(){r=false;}}exit{s.running};try{Need(!s.recovery,Code::RecoveryPending);s.Same();Need(s.BoundQuote(q)&&nativeSlot<custody::MaxIssuers&&s.callbacks.issuerCurrent&&s.callbacks.issuerCurrent(q,nativeSlot),Code::WrongBinding);
 if(s.pending)return s.Status(*s.pending==q?Code::Pending:Code::Conflict);Need(std::find(s.coveredQuotes.begin(),s.coveredQuotes.end(),q.id)==s.coveredQuotes.end(),Code::Conflict);for(const auto& done:s.completed)if(done.quote.id==q.id){auto r=s.Status(done.quote==q?Code::Duplicate:Code::Conflict);r.localFee=done.fee;if(done.quote==q){r.applied=done.code==Code::Applied;r.refunded=done.code==Code::Refunded;}return r;}Need(s.completed.size()+(s.epoch?s.epoch->anchor.ordinal:0)<MaxCompleted,Code::Unavailable);
 // Native o_birza.Create bans exactly numeric1, not every positive value.
 s.stage="reserve_personal_trading_ban";Need(Number(s.Global("insader_zaborona"))!=1);
 s.stage="reserve_commission";s.slot=nativeSlot;s.violation.reset();s.commission=Number(s.Global("kommisia"));const auto fee=LocalFee(q.gross,s.commission,q.side,[&](double n){return Number(s.engine->CallBuiltin("round",{RValue(n)}));});Need(fee.has_value());s.fee=*fee;Need(q.gross<=custody::Max-s.fee,Code::InvalidInput);
 for(std::size_t i=0;i<Arrays.size();++i){auto a=s.Global(Arrays[i]);Need(s.Size(a)>s.slot);s.portfolio[i]=Number(*s.At(a,s.slot));Need(s.portfolio[i]>=0);}Need(std::floor(s.portfolio[0])==s.portfolio[0]);
 // A covering purchase is still a regular long order. Borrowed shares
 // never increase the quantity available to a sale or the host ledger.
 auto shorted=s.Global("company_short");Need(s.Size(shorted)>s.slot);
 const auto openShort=Number(*s.At(shorted,s.slot));Need(openShort>=0&&std::floor(openShort)==openShort);
 if(newsOffer){
  Need(q.side==custody::Side::Buy&&q.quantity<=1000000000&&q.gross<=1000000000000000ULL&&s.fee==0,Code::WrongBinding);
 }else{
 s.stage="reserve_native_stock_cache";const auto exchange=s.Exchange();Need(exchange.has_value(),Code::WrongBinding);auto cache=s.Member(*exchange,"ac_vchera");Need(s.Size(cache)>s.slot);s.oldUiHeld=Number(*s.At(cache,s.slot));Need(s.oldUiHeld>=0);if(q.side==custody::Side::Buy){s.stage="reserve_native_personal_limit";const auto limit=s.PersonalLimit(*exchange);Need(s.portfolio[0]+static_cast<double>(q.quantity)<=std::floor(limit),Code::PersonalLimit);}
 s.stage="reserve_fsa_shape";const auto fsa=Count(s.Global("diff_fsa"));Need(fsa<=1);for(const auto* name:FsaArrays){auto a=s.Global(name);Need(s.Size(a)>s.slot);Number(*s.At(a,s.slot));}
 }
 s.stage="reserve_accounting_preflight";Need(LongAccounting(s.portfolio,q.side,q.quantity,q.gross,s.fee).has_value());for(const auto* name:{"rashod","dohod","sobivartist"})Number(s.Global(name));
 // Native expenses can take cash below zero while assets remain available.
 // Buys still require the full debit below; selling does not debit cash.
 const auto cash=s.Global("money");const auto balance=Number(cash);std::vector<Write> writes;
 if(q.side==custody::Side::Buy){const auto debit=static_cast<double>(q.gross+s.fee);Need(balance>=debit,Code::InsufficientCash);writes.push_back({"money",cash,RValue(balance-debit)});}else{Need(s.portfolio[0]>=static_cast<double>(q.quantity),Code::InsufficientShares);Need(s.fee<=q.gross,Code::InvalidInput);}
 // Durable PREPARED precedes any native write. A crash at any subsequent
 // point is intentionally RecoveryPending; no blind replay/refund on restart.
 s.NewReservationAvailable(q,newsOffer);s.frontierAvailable=false;s.activeRecords.clear();s.activeEvidence.clear();s.acceptance.reset();s.acceptanceBytes.reset();
 s.stage="reserve_prepared_journal";s.Journal(q,"prepared",writes);s.pending=q;s.stage="reserve_native_escrow";s.Apply(writes);s.stage="reserve_committed_journal";s.Journal(q,"reserved",writes);s.stage="reserve_acceptance_plan";auto plan=s.EncodeJournal(q,s.AcceptedWrites(q,newsOffer));plan.replace(0,5,"NCWP1");auto decoded=clientjournal::DecodeAcceptance(plan);Need(decoded&&decoded->quote==q,Code::StorageFailure);s.acceptance=std::move(decoded);s.acceptanceBytes=std::move(plan);s.stage="reserved";return s.Status(Code::Reserved);
 }catch(const Failure& f){if(s.pending&&f.code!=Code::Unavailable)s.recovery=true;return s.Status(f.code);}catch(...){if(s.pending)s.recovery=true;return s.Status(Code::NativeFailure);}}
Result NativeClientTradeWallet::ReserveRecovered(const AcceptedReplay& grant)noexcept{auto& s=*impl_;if(!s.thread||GetCurrentThreadId()!=s.thread){Result r;r.code=Code::WrongThread;return r;}if(s.running)return s.Status(Code::Conflict);s.running=true;struct Exit{bool& r;~Exit(){r=false;}}exit{s.running};try{
 const auto& input=grant.inputs_;const auto& q=input.quote;const auto& before=input.prepared;const auto& plan=input.acceptance;
 Need(!s.recovery&&!s.pending&&s.completed.empty()&&s.epoch&&s.epoch->id==input.epoch&&s.epoch->fingerprint==input.epochFingerprint
  &&s.epoch->anchor.sourcePrivateFingerprint==input.sourcePrivateFingerprint&&s.epoch->anchor.loadedPrivateFingerprint==input.loadedPrivateFingerprint,Code::WrongBinding);
 s.Same();Need(s.BoundQuote(q)&&ReceiptMatches(q,input.receipt)&&input.receipt.custodyCommitted&&input.receipt.outcome==custody::Outcome::Accepted,Code::WrongBinding);
 Need(before.phase==clientjournal::Phase::Prepared&&plan.phase==clientjournal::Phase::Planned&&!before.receipt&&!plan.receipt&&before.quote==q&&plan.quote==q
  &&before.host==s.character.affinity.remoteHost&&before.localCreation==s.character.localCreation.worldId&&before.localRequest==s.character.localCreation.context.requestId
  &&plan.host==before.host&&plan.localCreation==before.localCreation&&plan.localRequest==before.localRequest&&plan.slot==before.slot&&plan.localFee==before.localFee&&plan.commissionBits==before.commissionBits,Code::WrongBinding);
 Need(std::find(s.coveredQuotes.begin(),s.coveredQuotes.end(),q.id)==s.coveredQuotes.end()&&before.slot<custody::MaxIssuers,Code::Conflict);
 s.slot=static_cast<unsigned>(before.slot);s.fee=before.localFee;s.commission=std::bit_cast<double>(before.commissionBits);s.violation.reset();
 Need(Number(s.Global("kommisia"))==s.commission&&s.callbacks.issuerCurrent&&s.callbacks.issuerCurrent(q,s.slot),Code::WrongBinding);
 auto reserve=s.Materialize(before.writes);
 s.frontierAvailable=false;s.activeRecords.clear();s.activeEvidence.clear();s.stage="replay_reserve_prepared";s.Journal(q,"prepared",reserve);s.pending=q;s.Apply(reserve);s.Journal(q,"reserved",reserve);
 // Validate the reconstructed escrow now and re-read it when resolving.
 s.Materialize(plan.writes);
 s.acceptance=plan;
 if(plan.violationBits)s.violation=std::bit_cast<double>(*plan.violationBits);s.stage="replay_reserved";return s.Status(Code::Reserved);
 }catch(const Failure& f){if(s.pending)s.recovery=true;return s.Status(f.code);}catch(...){if(s.pending)s.recovery=true;return s.Status(Code::NativeFailure);}}
Result NativeClientTradeWallet::Resolve(const custody::Quote& q,const custody::Receipt& receipt)noexcept{auto& s=*impl_;if(!s.thread||GetCurrentThreadId()!=s.thread){Result r;r.code=Code::WrongThread;return r;}if(s.running)return s.Status(Code::Conflict);s.running=true;struct Exit{bool& r;~Exit(){r=false;}}exit{s.running};try{Need(!s.recovery,Code::RecoveryPending);if(!s.BoundQuote(q)||!ReceiptMatches(q,receipt))return s.Status(Code::InvalidInput);
 for(const auto& done:s.completed)if(done.quote.id==q.id){const auto same=done.quote==q&&done.receipt==receipt;auto r=s.Status(same?Code::Duplicate:Code::Conflict);r.localFee=done.fee;if(same){r.applied=done.code==Code::Applied;r.refunded=done.code==Code::Refunded;}return r;}
 if(!s.pending||*s.pending!=q)return s.Status(Code::Conflict);s.Same();std::vector<Write> writes;const auto cash=s.Global("money");const auto balance=Number(cash);const auto accepted=receipt.outcome==custody::Outcome::Accepted;
 if(!accepted){s.violation.reset();if(q.side==custody::Side::Buy){const auto refunded=balance+static_cast<double>(q.gross+s.fee);Need(std::isfinite(refunded)&&refunded<=static_cast<double>(custody::Max),Code::InvalidInput);writes.push_back({"money",cash,RValue(refunded)});}}
 else{
  s.stage="resolution_plan";
  Need(s.acceptance&&s.acceptance->quote==q&&s.acceptance->slot==s.slot,Code::RecoveryPending);
  writes=s.Materialize(s.acceptance->writes);
  s.stage="resolution_quantity";
  const auto held=std::find_if(writes.begin(),writes.end(),[](const auto& w){return std::string_view(w.name)=="company_ac";});
  Need(held!=writes.end()&&Number(*s.At(held->after,s.slot))==static_cast<double>(receipt.playerQuantity),Code::Conflict);
  Need(s.callbacks.issuerCurrent&&s.callbacks.issuerCurrent(q,s.slot),Code::WrongBinding);
  // UI instances are resolved afresh; no native pointer enters the durable plan.
  if(const auto exchange=s.Exchange())for(const auto* name:UiHoldingCaches){auto a=s.Member(*exchange,name);Need(s.Size(a)>s.slot);auto b=s.Clone(a);*s.At(b,s.slot)=RValue(static_cast<double>(receipt.playerQuantity));writes.push_back({name,a,b,*exchange});}
 }
 s.stage="resolution_prepared_journal";s.Journal(q,accepted?"accepting":"rejecting",writes,&receipt);s.stage="resolution_private_writes";s.Apply(writes);if(accepted&&s.violation){s.stage="resolution_fsa_journal";s.Journal(q,"fsa-prepared",writes,&receipt);s.stage="resolution_native_fsa";s.Porush(*s.violation);s.stage="resolution_fsa_committed";s.Journal(q,"fsa-applied",writes,&receipt);}s.stage="resolution_committed_journal";s.Journal(q,accepted?"applied":"refunded",writes,&receipt);s.Complete(q,receipt,accepted?Code::Applied:Code::Refunded);s.stage=accepted?"applied":"refunded";return s.Status(accepted?Code::Applied:Code::Refunded);
 }catch(const Failure& f){if(s.pending&&f.code!=Code::Unavailable)s.recovery=true;return s.Status(f.code);}catch(...){if(s.pending)s.recovery=true;return s.Status(Code::NativeFailure);}}
std::optional<std::string> NativeClientTradeWallet::AcceptancePlan()const noexcept{try{const auto& s=*impl_;if(!s.thread||GetCurrentThreadId()!=s.thread||s.running||s.recovery||!s.pending||!s.acceptanceBytes)return {};return s.acceptanceBytes;}catch(...){return {};}}
std::optional<custody::Quote> NativeClientTradeWallet::Pending()const{if(!impl_->thread||GetCurrentThreadId()!=impl_->thread)return {};return impl_->pending;}
std::optional<CompletedFrontier> NativeClientTradeWallet::CompletedForCheckpoint()const noexcept{auto& s=*impl_;try{
 if(!s.thread||GetCurrentThreadId()!=s.thread||!s.bound||s.running||s.pending||s.recovery||!s.frontierAvailable||s.completed.size()!=s.completedTrades.size()||!Nonzero(s.frontierFingerprint))return {};
 s.Same();CompletedFrontier result;result.character=s.character;result.ordinal=s.completedTrades.size()+(s.epoch?s.epoch->anchor.ordinal:0);result.fingerprint=s.frontierFingerprint;result.trades=s.completedTrades;result.epoch=s.epoch;return result;
 }catch(...){return {};}}
bool NativeClientTradeWallet::BlocksNativeTrading()const noexcept{if(impl_->thread&&GetCurrentThreadId()!=impl_->thread)return true;return impl_->pending.has_value()||impl_->recovery;}
bool NativeClientTradeWallet::RecoveryPending()const noexcept{if(impl_->thread&&GetCurrentThreadId()!=impl_->thread)return true;return impl_->recovery;}
bool NativeClientTradeWallet::CanShutdown()const noexcept{if(impl_->thread&&GetCurrentThreadId()!=impl_->thread)return false;return !impl_->running;}
const char* Name(Code c)noexcept{switch(c){
#define C(n) case Code::n:return #n
 C(Reserved);C(Applied);C(Refunded);C(Duplicate);C(Pending);C(InvalidInput);C(WrongBinding);C(InsufficientCash);C(InsufficientShares);C(PersonalLimit);C(UnsupportedShape);C(Conflict);C(StorageFailure);C(NativeFailure);C(RecoveryPending);C(WrongThread);C(Unavailable);
#undef C
 }return "Unavailable";}
}
