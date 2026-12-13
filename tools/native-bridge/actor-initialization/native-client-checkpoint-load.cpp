#include "../session-limits.hpp"
#include "native-client-checkpoint-load.hpp"
#include "client-checkpoint-store.hpp"
#include "native-client-checkpoint-canonical.hpp"
#include "native-client-checkpoint-restored.hpp"
#include <algorithm>
#include <bit>
#include <bcrypt.h>
#include <cmath>
#include <cstring>
#include <limits>

namespace stonks::clientcheckpointload {
namespace {
using namespace YYTK;using namespace Aurie;
void Need(bool yes){if(!yes)throw 1;}
bool Id(std::uint64_t n){return n&&n<=hostopening::MaxExactId;}
bool Rules(const clientcharacter::JoinWorld& a,const clientcharacter::JoinWorld& b){const auto& x=a.nativeRules;const auto& y=b.nativeRules;
 return x.difficulty==y.difficulty&&x.cashPreset==y.cashPreset&&x.companyCount==y.companyCount&&x.dividendsOption==y.dividendsOption&&x.luckOption==y.luckOption&&x.playerLimit==y.playerLimit&&x.clockRate==0.6&&y.clockRate==0.6&&!x.explicitSeed&&!y.explicitSeed;}
bool Affinity(const cc::Context& c,const creation::Record& ticket,unsigned slot,const clientcharacter::JoinWorld& join){const auto& a=join.authority;const auto& r=join.nativeRules;const auto& t=ticket.context;
 return slot<16&&c.slot=="saveslot_"+std::to_string(slot)&&t.slotKey==c.slot&&a.remoteWorld==c.world&&a.session==c.session&&a.player==c.player&&a.remoteHost==c.host
  &&a.incarnation==c.incarnation&&a.configurationRevision==c.configurationRevision&&a.creationEpoch==c.creationEpoch&&Id(a.connectionGeneration)&&a.playerLimit>=2&&a.playerLimit<=stonks::PlayerCapacity
  &&ticket.worldId==c.localCreation&&t.session==c.localSession&&t.host==c.localCreator&&t.host==a.player&&t.requestId==c.localRequest&&ticket.nativeAssigned&&ticket.phase==creation::Phase::CharacterSelecting&&t.mappingRevision==2
  &&t.requestedDifficulty==r.difficulty&&t.cashPreset==r.cashPreset&&t.companyCount==r.companyCount&&t.dividendsOption==r.dividendsOption&&t.luckOption==r.luckOption&&t.playerLimit==r.playerLimit&&a.playerLimit==r.playerLimit&&t.clockRate==0.6&&r.clockRate==0.6&&!r.explicitSeed;
}
bool Readback(const cc::PrivateReadback& value){const auto hash=cc::Fingerprint(value.fields);return hash&&*hash==value.fingerprint;}
void Detail(Result& result,unsigned field,unsigned index,Difference difference){if(result.mismatches.size()<MaxMismatchDetails)result.mismatches.push_back({field,index,difference});}
Result Compare(const cc::PrivateReadback& expected,const cc::PrivateReadback& actual,Result result){Need(Readback(expected)&&Readback(actual));result.observed=actual;result.financialReadbackObserved=true;
 result.comparedFields=static_cast<unsigned>(expected.fields.size());
 for(unsigned field=0;field<expected.fields.size();++field){const auto& a=expected.fields[field].values;const auto& b=actual.fields[field].values;bool bad=false;const auto common=std::min(a.size(),b.size());
  if(a.size()!=b.size()){bad=true;result.mismatchedCells+=static_cast<unsigned>(std::max(a.size(),b.size())-common);Detail(result,field,static_cast<unsigned>(common),Difference::Length);}
  for(unsigned i=0;i<common;++i){++result.comparedCells;if(a[i]!=b[i]){bad=true;++result.mismatchedCells;Detail(result,field,i,a[i].kind!=b[i].kind?Difference::Kind:Difference::Bits);}}
  if(bad)++result.mismatchedFields;
 }
 result.financialReadbackMatched=!result.mismatchedFields;result.code=result.financialReadbackMatched?Code::FinancialMatched:Code::FinancialMismatch;return result;
}
Result Seed(const Result& initial,ObservationStage stage){Result out;out.loadLease=initial.loadLease;out.currentConnectionGeneration=initial.currentConnectionGeneration;out.currentController=initial.currentController;out.comparisonMode=initial.comparisonMode;out.stage=stage;out.sourcePrivateRawFingerprint=initial.sourcePrivateRawFingerprint;out.canonicalExpectedFingerprint=initial.canonicalExpectedFingerprint;out.restoredExpectedFingerprint=initial.restoredExpectedFingerprint;return out;}
bool CanonicalMatches(const cc::Observation& source,const clientcheckpointcanonical::Result& actual){namespace c=clientcheckpointcanonical;
 if(actual.code!=c::Code::PreparedSerializedSubset||actual.sourceContext!=source.context||actual.sourcePrivateRawFingerprint!=source.privateReadback.fingerprint
  ||!actual.financialSubsetOnly||actual.all21ExpectedAvailable||actual.nativeSaveCorrespondence||actual.crashRecoveryComplete||actual.serverWalletValidated||actual.wholeActorReady
  ||actual.iniCells!=158||actual.jsonArrays!=6||actual.transientZeroOnly.size()!=2)return false;
 const auto hash=c::detail::SerializedFingerprint(actual.serializedExpected);if(!hash||*hash!=actual.serializedFingerprint)return false;
 for(unsigned i=0;i<2;++i){const auto& field=source.privateReadback.fields[19+i];const auto& transient=actual.transientZeroOnly[i];
  if(transient.name!=field.name||transient.storedLength!=field.values.size()||transient.serialized||transient.expectedAvailable
   ||!std::all_of(field.values.begin(),field.values.end(),[](const auto& n){return std::bit_cast<double>(n.bits)==0;}))return false;}
 return true;
}
Result CompareCanonical(const clientcheckpointcanonical::Result& expected,const cc::PrivateReadback& actual,Result result,const clientcheckpointrestored::Result* restored=nullptr){Need(Readback(actual));result.observed=actual;result.financialReadbackObserved=true;result.comparedFields=21;result.serializedComparedFields=restored?0:19;result.restoredComparedFields=restored?19:0;result.transientZeroComparedFields=2;
 for(unsigned field=0;field<21;++field){const auto& b=actual.fields[field].values;bool bad=false;
  if(field<19){const auto& a=(restored?restored->restoredExpected:expected.serializedExpected)[field].values;const auto common=std::min(a.size(),b.size());
   if(a.size()!=b.size()){bad=true;result.mismatchedCells+=static_cast<unsigned>(std::max(a.size(),b.size())-common);Detail(result,field,static_cast<unsigned>(common),Difference::Length);}
   for(unsigned i=0;i<common;++i){++result.comparedCells;if(a[i]!=b[i]){bad=true;++result.mismatchedCells;Detail(result,field,i,a[i].kind!=b[i].kind?Difference::Kind:Difference::Bits);}}
  }else{const auto length=expected.transientZeroOnly[field-19].storedLength;if(length!=b.size()){bad=true;result.mismatchedCells+=static_cast<unsigned>(std::max(length,b.size())-std::min(length,b.size()));Detail(result,field,static_cast<unsigned>(std::min(length,b.size())),Difference::Length);}
   for(unsigned i=0;i<b.size();++i){++result.comparedCells;if(std::bit_cast<double>(b[i].bits)!=0){bad=true;++result.mismatchedCells;Detail(result,field,i,Difference::TransientNonzero);}}}
  if(bad)++result.mismatchedFields;
 }
 result.financialReadbackMatched=!result.mismatchedFields;if(result.stage==ObservationStage::WalletHandoff)result.code=result.financialReadbackMatched?Code::WalletHandoffMatched:Code::WalletHandoffMismatch;
 else if(result.stage==ObservationStage::PostWarmup)result.code=result.financialReadbackMatched?Code::PostWarmupMatched:Code::PostWarmupMismatch;
 else if(restored)result.code=result.financialReadbackMatched?Code::RestoredFinancialMatched:Code::RestoredFinancialMismatch;
 else result.code=result.financialReadbackMatched?Code::CanonicalFinancialMatched:Code::CanonicalFinancialMismatch;return result;
}
bool Memory(const void* pointer,std::size_t bytes){auto p=reinterpret_cast<std::uintptr_t>(pointer);if(!p||bytes>std::numeric_limits<std::uintptr_t>::max()-p)return false;const auto end=p+bytes;
 while(p<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(p),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;const auto protect=m.Protect&255;
  if(protect!=PAGE_READONLY&&protect!=PAGE_READWRITE&&protect!=PAGE_WRITECOPY&&protect!=PAGE_EXECUTE_READ&&protect!=PAGE_EXECUTE_READWRITE&&protect!=PAGE_EXECUTE_WRITECOPY)return false;
  const auto start=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(m.RegionSize>std::numeric_limits<std::uintptr_t>::max()-start)return false;const auto next=start+m.RegionSize;if(next<=p)return false;p=next;}return true;}
double Numeric(const RValue& v){Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);if(v.m_Kind==VALUE_INT64)Need(v.m_i64>=-static_cast<std::int64_t>(hostopening::MaxExactId)&&v.m_i64<=static_cast<std::int64_t>(hostopening::MaxExactId));const auto n=v.ToDouble();Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(hostopening::MaxExactId));return n;}
bool Flag(const RValue& v){const auto n=v.m_Kind==VALUE_BOOL?v.ToDouble():Numeric(v);Need(n==0||n==1);return n==1;}
std::int64_t Identity(const RValue& v){if(v.m_Kind==VALUE_REF){const auto n=v.ToInt64();Need(n>=0&&n<=INT32_MAX);return n;}const auto n=Numeric(v);Need(n>=0&&n<=INT32_MAX&&std::floor(n)==n);return static_cast<std::int64_t>(n);}
RValue Global(YYTKInterface& e,const char* name){Need(Flag(e.CallBuiltin("variable_global_exists",{RValue(name)})));return e.CallBuiltin("variable_global_get",{RValue(name)});}
RValue Member(YYTKInterface& e,const RValue& self,const char* name){Need(Flag(e.CallBuiltin("variable_instance_exists",{self,RValue(name)})));return e.CallBuiltin("variable_instance_get",{self,RValue(name)});}
std::string Slot(YYTKInterface& e){auto slot=Global(e,"current_save_slot");Need(slot.m_Kind==VALUE_STRING);const auto length=Numeric(e.CallBuiltin("string_byte_length",{slot}));Need(length>=1&&length<=12&&std::floor(length)==length);const auto n=static_cast<std::size_t>(length);const auto* text=slot.ToCString();Need(Memory(text,n+1)&&text[n]==0&&!std::memchr(text,0,n));return {text,n};}
std::int64_t Control(YYTKInterface& e){const auto type=e.CallBuiltin("asset_get_index",{RValue("o_control")});const auto typeId=Identity(type);const auto count=Numeric(e.CallBuiltin("instance_number",{type}));Need(count==1);
 const auto self=e.CallBuiltin("instance_find",{type,RValue(0.0)});Need(Flag(e.CallBuiltin("instance_exists",{self})));Need(Identity(Member(e,self,"object_index"))==typeId);return Identity(Member(e,self,"id"));}
cc::PrivateReadback Capture(YYTKInterface& e){cc::PrivateReadback out;const auto cell=[](const RValue& value){return cc::Number{static_cast<std::uint64_t>(value.m_Kind),std::bit_cast<std::uint64_t>(Numeric(value))};};
 for(const auto* name:cc::ScalarNames)out.fields.push_back({name,false,{cell(Global(e,name))}});
 for(const auto* name:cc::ArrayNames){auto array=Global(e,name);std::size_t n=0;Need(array.m_Kind==VALUE_ARRAY&&AurieSuccess(e.GetArraySize(array,n))&&n>0&&n<=256);cc::Field field{name,true,{}};field.values.reserve(n);
  for(std::size_t i=0;i<n;++i){RValue* value=nullptr;Need(AurieSuccess(e.GetArrayEntry(array,i,value))&&Memory(value,sizeof(*value)));field.values.push_back(cell(*value));}out.fields.push_back(std::move(field));}
 const auto hash=cc::Fingerprint(out.fields);Need(hash.has_value());out.fingerprint=*hash;return out;}
bool Current(detail::Sequence& sequence,const std::optional<clientcharacter::JoinWorld>& join){
 if(!join){sequence.Fail(Code::Unavailable);return false;}const auto& expected=sequence.Joined();if(!expected){sequence.Fail(Code::WrongOrder);return false;}
 if(join->authority.session!=expected->authority.session){sequence.Fail(Code::CrossSessionUnavailable);return false;}
 if(join->authority!=expected->authority||!Rules(*join,*expected)){sequence.Fail(Code::WrongBinding);return false;}return true;
}
bool AlarmBoundary(CCode* code,bool steam){constexpr char name[]="gml_Object_o_control_Alarm_1";if(!Memory(code,sizeof(*code))||!Memory(code->m_Functions,sizeof(YYGMLFuncs)))return false;
 const auto* text=code->GetName();const auto* entry=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr))+(steam?0x1c8d210:0x1c8d590);
 if(!Memory(text,sizeof(name))||std::memcmp(text,name,sizeof(name))||reinterpret_cast<const void*>(code->m_Functions->m_CodeFunction)!=entry||!Memory(entry,76432))return false;
 MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(entry,&m,sizeof(m))||m.Type!=MEM_IMAGE||m.AllocationBase!=GetModuleHandleW(nullptr))return false;
 cc::Digest hash{};if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<PUCHAR>(entry),76432,hash.data(),32)<0)return false;
 const char* expected=steam?"1f698fa7f828adfad52eff9e5eabcdd6470923a05a4f827b74470ad2c4e86db1":"f335ed2308108a1df03be7212af18ab0529e30a466b6fb1241f82745a6fe9a4a";constexpr char hex[]="0123456789abcdef";
 for(unsigned i=0;i<32;++i)if(expected[2*i]!=hex[hash[i]>>4]||expected[2*i+1]!=hex[hash[i]&15])return false;return true;
}
}
namespace detail {
std::uint64_t LoadEntry(hostopening::Edition edition)noexcept{switch(edition){case hostopening::Edition::Gog:return 0x9830c0;case hostopening::Edition::Steam:return 0x9827a0;}return 0;}
bool SameTicket(const creation::Record& a,const creation::Record& b)noexcept{return a.context==b.context&&a.worldId==b.worldId&&a.phase==b.phase&&a.nativeAssigned==b.nativeAssigned;}
Sequence::Sequence(hostopening::Edition edition)noexcept:edition_(edition){}
void Sequence::Fail(Code code)noexcept{alarmActive_=false;if(phase_==Phase::Compared){if(canonical_||ownerNative_){postWarmupAttempted_=true;postWarmupMatched_=false;walletHandoffAttempted_=true;}return;}if(phase_==Phase::Failed)return;result_.code=code;result_.financialReadbackMatched=false;result_.financialReadbackObserved=false;result_.observed.reset();phase_=Phase::Failed;}
bool Sequence::CurrentJoin(const clientcharacter::JoinWorld& join)noexcept{if(!joined_||!historical_)return false;if(join.authority.session!=historical_->session){Fail(Code::CrossSessionUnavailable);return false;}if(join.authority!=joined_->authority||!Rules(join,*joined_)){Fail(Code::WrongBinding);return false;}return true;}
Code Sequence::Arm(const cc::Observation& history,const creation::Record& ticket,unsigned slot,std::uint64_t lease,std::string_view base,const clientcharacter::JoinWorld& join)noexcept{
 if(phase_!=Phase::Idle)return Code::WrongOrder;try{
  if(join.authority.session!=history.context.session)return Code::CrossSessionUnavailable;
  Need(LoadEntry(edition_)&&history.context.edition==edition_&&Id(lease)&&clientcheckpointstore::ValidateObservation(history)&&SameTicket(ticket,history.frontier.character.localCreation)&&Affinity(history.context,ticket,slot,join));
  const auto& path=history.pendingRow.relativeMainPath;Need(path.ends_with(".save")&&path.size()>5&&path.size()<=240&&base==std::string_view(path).substr(0,path.size()-5));
  joined_=join;historical_=history.context;expected_=history.privateReadback;slot_=history.context.slot;base_=base;result_.loadLease=lease;result_.currentConnectionGeneration=join.authority.connectionGeneration;result_.sourcePrivateRawFingerprint=history.privateReadback.fingerprint;result_.code=Code::Armed;phase_=Phase::Armed;return result_.code;
 }catch(...){return Code::InvalidInput;}}
Code Sequence::ArmCanonical(const cc::Observation& history,const clientcheckpointcanonical::Result& actual,const creation::Record& ticket,unsigned slot,std::uint64_t lease,std::string_view base,const clientcharacter::JoinWorld& join)noexcept{
 if(phase_!=Phase::Idle)return Code::WrongOrder;try{Need(clientcheckpointstore::ValidateObservation(history)&&CanonicalMatches(history,actual));auto copy=std::make_shared<const clientcheckpointcanonical::Result>(actual);const auto code=Arm(history,ticket,slot,lease,base,join);
  if(code==Code::Armed){canonical_=std::move(copy);result_.comparisonMode=ComparisonMode::NativeSerializedSubset;result_.canonicalExpectedFingerprint=actual.serializedFingerprint;}return code;
 }catch(...){return Code::InvalidInput;}}
Code Sequence::ArmRestored(const cc::Observation& history,const clientcheckpointrestored::Result& actual,const creation::Record& ticket,unsigned slot,std::uint64_t lease,std::string_view base,const clientcharacter::JoinWorld& join)noexcept{
 if(phase_!=Phase::Idle)return Code::WrongOrder;try{Need(clientcheckpointrestored::detail::Matches(history,actual));auto copy=std::make_shared<const clientcheckpointrestored::Result>(actual);const auto code=ArmCanonical(history,actual.serializedSource,ticket,slot,lease,base,join);
  if(code==Code::Armed){restored_=std::move(copy);result_.comparisonMode=ComparisonMode::NativeRestoredSubset;result_.restoredExpectedFingerprint=actual.restoredFingerprint;}return code;
 }catch(...){return Code::InvalidInput;}}
Code Sequence::ArmOwnerNative(const cc::Observation& history,const clientwallet::OwnerNativeSave& source,const creation::Record& ticket,unsigned slot,std::uint64_t lease,std::string_view base,const clientcharacter::JoinWorld& join)noexcept{
 if(phase_!=Phase::Idle)return Code::WrongOrder;try{
  Need(clientwallet::ValidOwnerNativeSave(source,history.pendingRow)&&source.row.relativeMainPath==std::string(base)+".save");
  const auto& parent=history.pendingRow.relativeMainPath;
  const auto code=Arm(history,ticket,slot,lease,std::string_view(parent).substr(0,parent.size()-5),join);
  if(code==Code::Armed){ownerNative_=source;base_=base;expected_={};result_.comparisonMode=ComparisonMode::OwnerSelectedNative;}return code;
 }catch(...){return Code::InvalidInput;}}
Code Sequence::ObserveNativeLoad(std::uint64_t lease,std::uint64_t entry,std::string_view base,std::int64_t controller,std::string_view slot,const clientcharacter::JoinWorld& join)noexcept{
 if(phase_!=Phase::Armed){if(phase_==Phase::LoadBound)Fail(Code::WrongOrder);return Code::WrongOrder;}if(!CurrentJoin(join))return result_.code;
 if(lease!=result_.loadLease||entry!=LoadEntry(edition_)){Fail(Code::WrongBoundary);return result_.code;}
 if(base!=base_||slot!=slot_||controller<0||controller>INT32_MAX){Fail(Code::WrongBinding);return result_.code;}
 controller_=controller;result_.currentController=controller;result_.code=Code::LoadBound;phase_=Phase::LoadBound;return result_.code;
}
Result Sequence::AfterOriginalCallbacksReturned(std::uint64_t lease,std::int64_t controller,std::string_view slot,const clientcharacter::JoinWorld& join,const cc::PrivateReadback& actual)noexcept{
 if(phase_!=Phase::LoadBound){if(phase_==Phase::Idle||phase_==Phase::Armed)Fail(Code::WrongOrder);Result out;out.code=Code::WrongOrder;return out;}if(!CurrentJoin(join))return result_;
 if(lease!=result_.loadLease){Fail(Code::WrongBoundary);return result_;}if(controller!=controller_||slot!=slot_){Fail(Code::WrongBinding);return result_;}
 try{if(!Readback(actual)){Fail(Code::NativeShape);return result_;}if(ownerNative_){expected_=actual;result_.observed=actual;result_.financialReadbackObserved=true;result_.code=Code::OwnerNativeRestored;}
 else result_=canonical_?CompareCanonical(*canonical_,actual,result_,restored_.get()):Compare(expected_,actual,result_);phase_=Phase::Compared;return result_;}catch(...){Fail(Code::Unavailable);return result_;}
}
bool Sequence::WantsWarmupAlarm1()const noexcept{return (restored_||ownerNative_)&&CanObservePostWarmup()&&!alarmAttempted_;}
Code Sequence::BeforeWarmupAlarm1(std::uint64_t lease,std::uint64_t entry,std::int64_t controller,std::string_view slot,const clientcharacter::JoinWorld& join,const cc::PrivateReadback& before)noexcept{
 if(!WantsWarmupAlarm1())return Code::WrongOrder;alarmAttempted_=true;
 try{Need(lease==result_.loadLease&&entry==(edition_==hostopening::Edition::Steam?0x1c8d210u:0x1c8d590u)&&controller==controller_&&slot==slot_&&CurrentJoin(join));
  Need(Readback(before)&&result_.observed&&before==*result_.observed);
  if(ownerNative_){auto projected=expected_;auto& fields=projected.fields;
   Need(fields.size()==21&&fields[8].values.size()==30&&fields[10].values.size()==30&&fields[11].values.size()==30);
   for(unsigned i=0;i<30;++i){const auto& cell=fields[8].values[i];const auto held=std::bit_cast<double>(cell.bits);Need(cell.kind==0&&std::isfinite(held)&&held>=0&&held<=static_cast<double>(hostopening::MaxExactId)&&std::floor(held)==held);
    if(held==0){fields[10].values[i]={0,0};fields[11].values[i]={0,0};}}
   const auto hash=cc::Fingerprint(fields);Need(hash.has_value());projected.fingerprint=*hash;ownerPostAlarm_=std::move(projected);alarmActive_=true;return Code::PostAlarm1Bound;}
  auto projected=std::make_shared<clientcheckpointrestored::Result>(*restored_);
  auto& fields=projected->restoredExpected;Need(fields.size()==19&&fields[8].values.size()==30&&fields[10].values.size()==30&&fields[11].values.size()==30);
  for(unsigned i=0;i<30;++i){const auto& cell=fields[8].values[i];const auto held=std::bit_cast<double>(cell.bits);Need(cell.kind==0&&std::isfinite(held)&&held>=0&&held<=static_cast<double>(hostopening::MaxExactId)&&std::floor(held)==held);
   // Exact REAL zero is the only supported <1 branch. Fractional/negative/
   // epsilon-adjacent holdings are unavailable, never guessed or rounded.
   if(held==0){fields[10].values[i]={0,0};fields[11].values[i]={0,0};}}
  const auto hash=clientcheckpointrestored::detail::RestoredFingerprint(fields);Need(hash.has_value());projected->restoredFingerprint=*hash;postAlarm_=std::move(projected);alarmActive_=true;return Code::PostAlarm1Bound;
 }catch(...){postAlarm_.reset();Fail(Code::WrongBoundary);return Code::WrongBoundary;}
}
Code Sequence::AfterWarmupAlarm1(std::uint64_t lease,std::uint64_t entry,std::int64_t controller,std::string_view slot,const clientcharacter::JoinWorld& join)noexcept{
 if(!alarmActive_)return Code::WrongOrder;alarmActive_=false;
 if(lease!=result_.loadLease||entry!=(edition_==hostopening::Edition::Steam?0x1c8d210u:0x1c8d590u)||controller!=controller_||slot!=slot_||!CurrentJoin(join)){postAlarm_.reset();Fail(Code::WrongBoundary);return Code::WrongBoundary;}
 return Code::PostAlarm1Observed;
}
bool Sequence::CanObservePostWarmup()const noexcept{return (canonical_||ownerNative_)&&!alarmActive_&&phase_==Phase::Compared&&(result_.code==Code::CanonicalFinancialMatched||result_.code==Code::RestoredFinancialMatched||result_.code==Code::OwnerNativeRestored)&&(ownerNative_||result_.financialReadbackMatched)&&!postWarmupAttempted_;}
Result Sequence::RejectPostWarmup(Code code)noexcept{auto out=Seed(result_,ObservationStage::PostWarmup);if(!CanObservePostWarmup()){out.code=Code::WrongOrder;return out;}postWarmupAttempted_=true;out.code=code;return out;}
Result Sequence::ObservePostWarmup(std::uint64_t lease,std::int64_t controller,std::string_view slot,const clientcharacter::JoinWorld& join,const cc::PrivateReadback& actual)noexcept{
 if(!CanObservePostWarmup()){auto out=Seed(result_,ObservationStage::PostWarmup);out.code=Code::WrongOrder;return out;}auto out=RejectPostWarmup(Code::Unavailable);
 if(lease!=result_.loadLease){out.code=Code::WrongBoundary;return out;}if(!joined_||!historical_){out.code=Code::WrongOrder;return out;}
 if(join.authority.session!=historical_->session){out.code=Code::CrossSessionUnavailable;return out;}if(join.authority!=joined_->authority||!Rules(join,*joined_)||controller!=controller_||slot!=slot_){out.code=Code::WrongBinding;return out;}
 try{if(!Readback(actual)){out.code=Code::NativeShape;return out;}if(ownerNative_){if(!ownerPostAlarm_){out.code=Code::WrongOrder;return out;}auto compared=Compare(*ownerPostAlarm_,actual,std::move(out));compared.code=compared.financialReadbackMatched?Code::OwnerNativeWarmupMatched:Code::OwnerNativeWarmupMismatch;postWarmupMatched_=compared.financialReadbackMatched;return compared;}out.warmupAlarm1Observed=bool(postAlarm_);if(postAlarm_)out.postAlarmExpectedFingerprint=postAlarm_->restoredFingerprint;auto compared=CompareCanonical(*canonical_,actual,std::move(out),postAlarm_?postAlarm_.get():restored_.get());postWarmupMatched_=compared.code==Code::PostWarmupMatched;return compared;}catch(...){out.observed.reset();out.financialReadbackObserved=false;out.financialReadbackMatched=false;out.code=Code::Unavailable;return out;}
}
bool Sequence::CanObserveWalletHandoff()const noexcept{return (canonical_||ownerNative_)&&phase_==Phase::Compared&&(result_.code==Code::CanonicalFinancialMatched||result_.code==Code::RestoredFinancialMatched||result_.code==Code::OwnerNativeRestored)&&(ownerNative_||result_.financialReadbackMatched)&&postWarmupMatched_&&!walletHandoffAttempted_;}
Result Sequence::RejectWalletHandoff(Code code)noexcept{auto out=Seed(result_,ObservationStage::WalletHandoff);if(!CanObserveWalletHandoff()){out.code=Code::WrongOrder;return out;}walletHandoffAttempted_=true;out.code=code;return out;}
Result Sequence::ObserveWalletHandoff(std::uint64_t lease,std::int64_t controller,std::string_view slot,const clientcharacter::JoinWorld& join,const cc::PrivateReadback& actual)noexcept{
 if(!CanObserveWalletHandoff()){auto out=Seed(result_,ObservationStage::WalletHandoff);out.code=Code::WrongOrder;return out;}auto out=RejectWalletHandoff(Code::Unavailable);
 if(lease!=result_.loadLease){out.code=Code::WrongBoundary;return out;}if(!joined_||!historical_){out.code=Code::WrongOrder;return out;}
 if(join.authority.session!=historical_->session){out.code=Code::CrossSessionUnavailable;return out;}if(join.authority!=joined_->authority||!Rules(join,*joined_)||controller!=controller_||slot!=slot_){out.code=Code::WrongBinding;return out;}
 try{if(!Readback(actual)){out.code=Code::NativeShape;return out;}if(ownerNative_){if(!ownerPostAlarm_){out.code=Code::WrongOrder;return out;}auto compared=Compare(*ownerPostAlarm_,actual,std::move(out));compared.code=compared.financialReadbackMatched?Code::OwnerNativeHandoffMatched:Code::OwnerNativeHandoffMismatch;return compared;}out.warmupAlarm1Observed=bool(postAlarm_);if(postAlarm_)out.postAlarmExpectedFingerprint=postAlarm_->restoredFingerprint;return CompareCanonical(*canonical_,actual,std::move(out),postAlarm_?postAlarm_.get():restored_.get());}catch(...){out.observed.reset();out.financialReadbackObserved=false;out.financialReadbackMatched=false;out.code=Code::Unavailable;return out;}
}
}
NativeClientCheckpointLoad::NativeClientCheckpointLoad(YYTKInterface* engine,bool steam,Callbacks callbacks):engine_(engine),callbacks_(std::move(callbacks)),sequence_(steam?hostopening::Edition::Steam:hostopening::Edition::Gog),steam_(steam){}
bool NativeClientCheckpointLoad::Thread()const noexcept{return engine_&&thread_&&GetCurrentThreadId()==thread_;}
bool NativeClientCheckpointLoad::BindEngineThread(DWORD thread)noexcept{if(!engine_||!callbacks_.joinedWorld||!thread||thread!=GetCurrentThreadId()||running_||(thread_&&thread_!=thread))return false;thread_=thread;return true;}
Code NativeClientCheckpointLoad::Arm(const cc::Observation& history,const creation::Record& ticket,unsigned slot,std::uint64_t lease,std::string_view base)noexcept{
 if(!Thread())return Code::WrongThread;if(running_)return Code::WrongOrder;running_=true;struct Done{bool& flag;~Done(){flag=false;}}done{running_};try{const auto join=callbacks_.joinedWorld?callbacks_.joinedWorld():std::nullopt;if(!join)return Code::Unavailable;return sequence_.Arm(history,ticket,slot,lease,base,*join);}catch(...){return Code::Unavailable;}}
Code NativeClientCheckpointLoad::ArmCanonical(const cc::Observation& history,const clientcheckpointcanonical::Result& expected,const creation::Record& ticket,unsigned slot,std::uint64_t lease,std::string_view base)noexcept{
 if(!Thread())return Code::WrongThread;if(running_)return Code::WrongOrder;running_=true;struct Done{bool& flag;~Done(){flag=false;}}done{running_};try{const auto join=callbacks_.joinedWorld?callbacks_.joinedWorld():std::nullopt;if(!join)return Code::Unavailable;return sequence_.ArmCanonical(history,expected,ticket,slot,lease,base,*join);}catch(...){return Code::Unavailable;}}
Code NativeClientCheckpointLoad::ArmRestored(const cc::Observation& history,const clientcheckpointrestored::Result& expected,const creation::Record& ticket,unsigned slot,std::uint64_t lease,std::string_view base)noexcept{
 if(!Thread())return Code::WrongThread;if(running_)return Code::WrongOrder;running_=true;struct Done{bool& flag;~Done(){flag=false;}}done{running_};try{const auto join=callbacks_.joinedWorld?callbacks_.joinedWorld():std::nullopt;if(!join)return Code::Unavailable;return sequence_.ArmRestored(history,expected,ticket,slot,lease,base,*join);}catch(...){return Code::Unavailable;}}
Code NativeClientCheckpointLoad::ArmOwnerNative(const cc::Observation& history,const clientwallet::OwnerNativeSave& source,const creation::Record& ticket,unsigned slot,std::uint64_t lease,std::string_view base)noexcept{
 if(!Thread())return Code::WrongThread;if(running_)return Code::WrongOrder;running_=true;struct Done{bool& flag;~Done(){flag=false;}}done{running_};try{const auto join=callbacks_.joinedWorld?callbacks_.joinedWorld():std::nullopt;if(!join)return Code::Unavailable;return sequence_.ArmOwnerNative(history,source,ticket,slot,lease,base,*join);}catch(...){return Code::Unavailable;}}
Code NativeClientCheckpointLoad::ObserveNativeLoad(std::uint64_t lease,std::uint64_t entry,std::string_view base,std::int64_t actual)noexcept{
 if(!Thread())return Code::WrongThread;if(running_||sequence_.CurrentPhase()!=Phase::Armed){if(sequence_.CurrentPhase()==Phase::LoadBound)sequence_.Fail(Code::WrongOrder);return Code::WrongOrder;}running_=true;struct Done{bool& flag;~Done(){flag=false;}}done{running_};try{const auto join=callbacks_.joinedWorld?callbacks_.joinedWorld():std::nullopt;if(!Current(sequence_,join))return sequence_.Evidence().code;Need(Control(*engine_)==actual);const auto slot=Slot(*engine_);
  return sequence_.ObserveNativeLoad(lease,entry,base,actual,slot,*join);
 }catch(...){sequence_.Fail(Code::NativeShape);return Code::NativeShape;}}
Result NativeClientCheckpointLoad::AfterOriginalAfterSaveLoadReturned(std::uint64_t lease,std::int64_t actual)noexcept{
 if(!Thread()){Result out;out.code=Code::WrongThread;return out;}if(running_||sequence_.CurrentPhase()!=Phase::LoadBound){sequence_.Fail(Code::WrongOrder);Result out;out.code=Code::WrongOrder;return out;}if(lease!=sequence_.Evidence().loadLease){sequence_.Fail(Code::WrongBoundary);return sequence_.Evidence();}if(actual!=sequence_.Evidence().currentController){sequence_.Fail(Code::WrongBinding);return sequence_.Evidence();}running_=true;struct Done{bool& flag;~Done(){flag=false;}}done{running_};
 try{const auto before=callbacks_.joinedWorld?callbacks_.joinedWorld():std::nullopt;if(!Current(sequence_,before))return sequence_.Evidence();Need(Control(*engine_)==actual);const auto slot=Slot(*engine_);if(!sequence_.SlotMatches(slot)){sequence_.Fail(Code::WrongBinding);return sequence_.Evidence();}const auto readback=Capture(*engine_);const auto after=callbacks_.joinedWorld?callbacks_.joinedWorld():std::nullopt;
  if(!Current(sequence_,after))return sequence_.Evidence();Need(Control(*engine_)==actual&&Slot(*engine_)==slot);return sequence_.AfterOriginalCallbacksReturned(lease,actual,slot,*after,readback);
 }catch(...){sequence_.Fail(Code::NativeShape);return sequence_.Evidence();}}
Result NativeClientCheckpointLoad::ObservePostWarmup(std::uint64_t lease,std::int64_t actual)noexcept{
 Result out;out.stage=ObservationStage::PostWarmup;if(!Thread()){out.code=Code::WrongThread;return out;}if(running_||!sequence_.CanObservePostWarmup()){out.code=Code::WrongOrder;return out;}
 if(lease!=sequence_.Evidence().loadLease)return sequence_.RejectPostWarmup(Code::WrongBoundary);if(actual!=sequence_.Evidence().currentController)return sequence_.RejectPostWarmup(Code::WrongBinding);
 running_=true;struct Done{bool& flag;~Done(){flag=false;}}done{running_};try{const auto before=callbacks_.joinedWorld?callbacks_.joinedWorld():std::nullopt;
  if(!before)return sequence_.RejectPostWarmup(Code::Unavailable);const auto& joined=sequence_.Joined();Need(joined.has_value());if(before->authority.session!=joined->authority.session)return sequence_.RejectPostWarmup(Code::CrossSessionUnavailable);if(before->authority!=joined->authority||!Rules(*before,*joined))return sequence_.RejectPostWarmup(Code::WrongBinding);
  Need(Control(*engine_)==actual);const auto slot=Slot(*engine_);if(!sequence_.SlotMatches(slot))return sequence_.RejectPostWarmup(Code::WrongBinding);const auto readback=Capture(*engine_);const auto after=callbacks_.joinedWorld?callbacks_.joinedWorld():std::nullopt;
  if(!after)return sequence_.RejectPostWarmup(Code::Unavailable);if(after->authority.session!=joined->authority.session)return sequence_.RejectPostWarmup(Code::CrossSessionUnavailable);if(after->authority!=before->authority||!Rules(*after,*before)||Control(*engine_)!=actual||Slot(*engine_)!=slot)return sequence_.RejectPostWarmup(Code::WrongBinding);
  return sequence_.ObservePostWarmup(lease,actual,slot,*after,readback);
 }catch(...){return sequence_.RejectPostWarmup(Code::NativeShape);}}
Result NativeClientCheckpointLoad::ObserveWalletHandoff(std::uint64_t lease,std::int64_t actual)noexcept{
 Result out;out.stage=ObservationStage::WalletHandoff;if(!Thread()){out.code=Code::WrongThread;return out;}if(running_||!sequence_.CanObserveWalletHandoff()){out.code=Code::WrongOrder;return out;}
 if(lease!=sequence_.Evidence().loadLease)return sequence_.RejectWalletHandoff(Code::WrongBoundary);if(actual!=sequence_.Evidence().currentController)return sequence_.RejectWalletHandoff(Code::WrongBinding);
 running_=true;struct Done{bool& flag;~Done(){flag=false;}}done{running_};try{const auto before=callbacks_.joinedWorld?callbacks_.joinedWorld():std::nullopt;
  if(!before)return sequence_.RejectWalletHandoff(Code::Unavailable);const auto& joined=sequence_.Joined();Need(joined.has_value());if(before->authority.session!=joined->authority.session)return sequence_.RejectWalletHandoff(Code::CrossSessionUnavailable);if(before->authority!=joined->authority||!Rules(*before,*joined))return sequence_.RejectWalletHandoff(Code::WrongBinding);
  Need(Control(*engine_)==actual);const auto slot=Slot(*engine_);if(!sequence_.SlotMatches(slot))return sequence_.RejectWalletHandoff(Code::WrongBinding);const auto readback=Capture(*engine_);const auto after=callbacks_.joinedWorld?callbacks_.joinedWorld():std::nullopt;
  if(!after)return sequence_.RejectWalletHandoff(Code::Unavailable);if(after->authority.session!=joined->authority.session)return sequence_.RejectWalletHandoff(Code::CrossSessionUnavailable);if(after->authority!=before->authority||!Rules(*after,*before)||Control(*engine_)!=actual||Slot(*engine_)!=slot)return sequence_.RejectWalletHandoff(Code::WrongBinding);
  const auto result=sequence_.ObserveWalletHandoff(lease,actual,slot,*after,readback);walletHandoffMatched_=result.code==Code::WalletHandoffMatched;return result;
 }catch(...){return sequence_.RejectWalletHandoff(Code::NativeShape);}}
Result NativeClientCheckpointLoad::ObserveRepairedSave(std::uint64_t lease,const cc::Observation& saved)noexcept{
 Result out;out.stage=ObservationStage::RepairedSaveHandoff;if(!Thread()){out.code=Code::WrongThread;return out;}
 if(running_||!walletHandoffMatched_||lease!=sequence_.Evidence().loadLease){out.code=Code::WrongOrder;return out;}
 running_=true;struct Done{bool& flag;~Done(){flag=false;}}done{running_};try{
  const auto before=callbacks_.joinedWorld?callbacks_.joinedWorld():std::nullopt;Need(Current(sequence_,before));const auto& c=saved.context;const auto& a=before->authority;
  const auto binding=cc::Bind(saved.frontier,steam_?hostopening::Edition::Steam:hostopening::Edition::Gog);
  Need(binding&&*binding==c&&c.world==a.remoteWorld&&c.session==a.session&&c.player==a.player&&c.host==a.remoteHost&&c.incarnation==a.incarnation
   &&c.configurationRevision==a.configurationRevision&&c.creationEpoch==a.creationEpoch&&c.connectionGeneration==a.connectionGeneration&&Control(*engine_)==c.controller&&Slot(*engine_)==c.slot&&sequence_.SlotMatches(c.slot));
  const auto actual=Capture(*engine_);const auto after=callbacks_.joinedWorld?callbacks_.joinedWorld():std::nullopt;Need(Current(sequence_,after)&&after->authority==before->authority&&Control(*engine_)==c.controller&&Slot(*engine_)==c.slot);
  out.loadLease=lease;out.currentController=c.controller;out.currentConnectionGeneration=c.connectionGeneration;out.sourcePrivateRawFingerprint=saved.privateReadback.fingerprint;
  out=Compare(saved.privateReadback,actual,std::move(out));out.code=out.financialReadbackMatched?Code::WalletHandoffMatched:Code::WalletHandoffMismatch;return out;
 }catch(...){out.code=Code::NativeShape;return out;}}
bool NativeClientCheckpointLoad::WantsWarmupAlarm1()const noexcept{return Thread()&&!running_&&sequence_.WantsWarmupAlarm1();}
bool NativeClientCheckpointLoad::BeforeWarmupAlarm1(std::uint64_t lease,CInstance* self,CCode* code)noexcept{
 if(!WantsWarmupAlarm1())return false;running_=true;struct Done{bool& flag;~Done(){flag=false;}}done{running_};
 try{Need(self&&AlarmBoundary(code,steam_));RValue id;Need(AurieSuccess(engine_->GetBuiltin("id",self,NULL_INDEX,id)));const auto actual=Identity(id);Need(Control(*engine_)==actual);
  const auto before=callbacks_.joinedWorld();Need(Current(sequence_,before));const auto slot=Slot(*engine_);const auto readback=Capture(*engine_);const auto after=callbacks_.joinedWorld();Need(Current(sequence_,after)&&before->authority==after->authority&&Rules(*before,*after)&&Control(*engine_)==actual&&Slot(*engine_)==slot);
  Need(sequence_.BeforeWarmupAlarm1(lease,steam_?0x1c8d210:0x1c8d590,actual,slot,*after,readback)==Code::PostAlarm1Bound);alarmSelf_=self;alarmCode_=code;return true;
 }catch(...){sequence_.Fail(Code::WrongBoundary);alarmSelf_=nullptr;alarmCode_=nullptr;return false;}}
bool NativeClientCheckpointLoad::AfterWarmupAlarm1(std::uint64_t lease,CInstance* self,CCode* code)noexcept{
 if(!Thread()||running_||!alarmSelf_)return false;running_=true;struct Done{bool& flag;~Done(){flag=false;}}done{running_};
 try{Need(self==alarmSelf_&&code==alarmCode_&&AlarmBoundary(code,steam_));RValue id;Need(AurieSuccess(engine_->GetBuiltin("id",self,NULL_INDEX,id)));const auto actual=Identity(id);Need(Control(*engine_)==actual);const auto join=callbacks_.joinedWorld();Need(Current(sequence_,join));const auto slot=Slot(*engine_);
  Need(sequence_.AfterWarmupAlarm1(lease,steam_?0x1c8d210:0x1c8d590,actual,slot,*join)==Code::PostAlarm1Observed);alarmSelf_=nullptr;alarmCode_=nullptr;return true;
 }catch(...){sequence_.Fail(Code::WrongBoundary);alarmSelf_=nullptr;alarmCode_=nullptr;return false;}}
void NativeClientCheckpointLoad::OriginalAborted()noexcept{if(Thread())sequence_.Fail();}
Phase NativeClientCheckpointLoad::CurrentPhase()const noexcept{return Thread()?sequence_.CurrentPhase():Phase::Failed;}
Result NativeClientCheckpointLoad::Evidence()const noexcept{try{if(Thread())return sequence_.Evidence();}catch(...){}return {};}
const char* Name(Code code)noexcept{switch(code){
#define C(n) case Code::n:return #n
 C(OwnerNativeRestored);C(OwnerNativeWarmupMatched);C(OwnerNativeWarmupMismatch);C(OwnerNativeHandoffMatched);C(OwnerNativeHandoffMismatch);
 C(Armed);C(LoadBound);C(FinancialMatched);C(FinancialMismatch);C(InvalidInput);C(WrongThread);C(WrongOrder);C(WrongBoundary);C(WrongBinding);C(CrossSessionUnavailable);C(NativeShape);C(OriginalAborted);C(Unavailable);C(CanonicalFinancialMatched);C(CanonicalFinancialMismatch);C(PostWarmupMatched);C(PostWarmupMismatch);C(WalletHandoffMatched);C(WalletHandoffMismatch);C(RestoredFinancialMatched);C(RestoredFinancialMismatch);C(PostAlarm1Bound);C(PostAlarm1Observed);
#undef C
 }return "Unavailable";}
}
