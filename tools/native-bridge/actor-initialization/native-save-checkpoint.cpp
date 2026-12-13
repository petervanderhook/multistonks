#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "native-save-checkpoint.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace stonks::checkpoint {
namespace {
constexpr auto MaxId=hostopening::MaxExactId;
bool KeyValid(const Key& key){return std::any_of(key.begin(),key.end(),[](auto c){return c!=0;});}
bool Id(std::uint64_t n){return n>0&&n<=MaxId;}
bool Slot(std::string_view s){if(s.size()<10||s.size()>12||s.substr(0,9)!="saveslot_"||(s.size()>10&&s[9]=='0'))return false;
    return std::all_of(s.begin()+9,s.end(),[](unsigned char c){return c>='0'&&c<='9';});}
void Count(unsigned& n){if(n<std::numeric_limits<unsigned>::max())++n;}
bool Good(const AsyncFields& f){return f.status&&std::isfinite(*f.status)&&*f.status==1.0&&f.errorCode&&std::isfinite(*f.errorCode)&&*f.errorCode==0.0;}
bool Bad(const AsyncFields& f){return (f.status&&std::isfinite(*f.status)&&*f.status!=1.0)||(f.errorCode&&std::isfinite(*f.errorCode)&&*f.errorCode!=0.0);}
bool Terminal(Code c){return c==Code::Failed||c==Code::Invalidated;}
}
std::optional<Pins> NativePins(hostopening::Edition edition)noexcept{
    if(edition==hostopening::Edition::Steam)return Pins{0x876910,0xcdd430,0x87ac6c,0x87abc8,
        0x1fd0dd0,0xcb8b70,0x1fd1de2,0xcba3d0,0x1fd1d96,
        0xcafa10,0xcba100,0x1fd3ab4,0xcb0822,0x1c1c940,0xce77d9};
    if(edition==hostopening::Edition::Gog)return Pins{0x869330,0xccc360,0x86d68c,0x86d5e8,
        0x1f9f550,0xca7aa0,0x1fa0562,0xca9300,0x1fa0516,
        0xc9e940,0xca9030,0x1fa2234,0xc9f752,0x1be97a0,0xcd6709};return {};
}
NativeSaveCheckpoint::NativeSaveCheckpoint(std::uint32_t thread)noexcept:thread_(thread){}
Code NativeSaveCheckpoint::Accepted()noexcept{Count(facts_.acceptedEvents);return Code::Accepted;}
Code NativeSaveCheckpoint::Duplicate()noexcept{Count(facts_.duplicateEvents);return Code::Duplicate;}
Code NativeSaveCheckpoint::Fail(Failure failure,Code code)noexcept{if(facts_.failure==Failure::None)facts_.failure=failure;return code;}
Code NativeSaveCheckpoint::Check(const Stamp& s)noexcept{
    if(!thread_||GetCurrentThreadId()!=thread_)return Code::WrongThread;
    if(!context_)return Code::WrongOrder;
    const auto& c=*context_;
    if(s.world!=c.world||s.session!=c.session||s.host!=c.host||s.creationEpoch!=c.creationEpoch||s.controllerId!=c.controllerId||s.slot!=c.slot){Count(facts_.foreignEvents);return Code::IgnoredForeign;}
    if(invalidated_)return Code::Invalidated;
    if(facts_.failure!=Failure::None)return Code::Failed;
    return Code::Accepted;
}
Code NativeSaveCheckpoint::Arm(const Context& c){
    if(!thread_||GetCurrentThreadId()!=thread_)return Code::WrongThread;
    if(context_)return *context_==c?Duplicate():Code::WrongOrder;
    auto pins=NativePins(c.edition);
    if(!pins||!KeyValid(c.world)||!KeyValid(c.session)||!KeyValid(c.host)||!Id(c.creationEpoch)
        ||c.controllerId<0||static_cast<std::uint64_t>(c.controllerId)>MaxId||!Slot(c.slot))return Code::InvalidInput;
    try{context_=c;pins_=*pins;facts_.armed=true;return Accepted();}catch(...){return Code::Capacity;}
}
Code NativeSaveCheckpoint::BeforeGostart(const Stamp& s,std::uint64_t invocation,std::uint64_t entry)noexcept{
    auto code=Check(s);if(code!=Code::Accepted)return code;
    if(!Id(invocation))return Fail(Failure::InvalidEvidence,Code::InvalidInput);
    if(entry!=pins_.gostartEntry)return Fail(Failure::InvalidEvidence,Code::WrongBoundary);
    if(gostart_)return Fail(Failure::NestedInvocation,Code::WrongOrder);
    if(facts_.gostartReturned)return Fail(Failure::ConflictingReplay,Code::WrongOrder);
    gostart_=invocation;return Accepted();
}
Code NativeSaveCheckpoint::AfterCreationCallbacks(const Stamp& s,std::uint64_t caller)noexcept{
    auto code=Check(s);if(code!=Code::Accepted)return code;
    if(caller!=pins_.afterCreationReturn)return Fail(Failure::InvalidEvidence,Code::WrongBoundary);
    if(!gostart_||save_)return Fail(Failure::InvalidEvidence,Code::WrongOrder);
    if(facts_.creationCallbacksReturned)return Duplicate();facts_.creationCallbacksReturned=true;return Accepted();
}
Code NativeSaveCheckpoint::BeforeNativeSave(const Stamp& s,std::uint64_t invocation,std::uint64_t entry,std::uint64_t caller)noexcept{
    auto code=Check(s);if(code!=Code::Accepted)return code;
    if(!Id(invocation))return Fail(Failure::InvalidEvidence,Code::InvalidInput);
    if(entry!=pins_.saveEntry||caller!=pins_.creationSaveReturn)return Fail(Failure::InvalidEvidence,Code::WrongBoundary);
    if(!gostart_||!facts_.creationCallbacksReturned||save_||worldId_)return Fail(Failure::InvalidEvidence,Code::WrongOrder);
    save_=invocation;return Accepted();
}
Code NativeSaveCheckpoint::WorldGroupReturned(const Stamp& s,std::uint64_t caller,std::uint64_t group)noexcept{
    auto code=Check(s);if(code!=Code::Accepted)return code;
    if(caller!=pins_.worldGroupEndReturn)return Fail(Failure::InvalidEvidence,Code::WrongBoundary);
    if(!save_||!gostart_||worldGroup_)return Fail(Failure::InvalidEvidence,Code::WrongOrder);
    if(group>MaxId)return Fail(Failure::InvalidEvidence,Code::InvalidInput);worldGroup_=group;return Accepted();
}
Code NativeSaveCheckpoint::AfterNativeSave(const Stamp& s,std::uint64_t invocation,std::uint64_t group)noexcept{
    auto code=Check(s);if(code!=Code::Accepted&&!Terminal(code))return code;
    if(!save_||save_!=invocation)return Terminal(code)?code:Fail(Failure::InvalidEvidence,Code::WrongOrder);
    save_=0;if(Terminal(code))return code;
    if(group>MaxId)return Fail(Failure::InvalidEvidence,Code::InvalidInput);
    if(!worldGroup_||group!=*worldGroup_)return Fail(Failure::InvalidEvidence,Code::MissingProof);
    worldId_=group;facts_.worldJobBound=true;return Accepted();
}
Code NativeSaveCheckpoint::AfterGostart(const Stamp& s,std::uint64_t invocation)noexcept{
    auto code=Check(s);if(code!=Code::Accepted&&!Terminal(code))return code;
    if(!gostart_||gostart_!=invocation)return Terminal(code)?code:Fail(Failure::InvalidEvidence,Code::WrongOrder);
    gostart_=0;if(Terminal(code))return code;
    if(save_||!facts_.worldJobBound||!facts_.creationCallbacksReturned)return Fail(Failure::InvalidEvidence,Code::WrongOrder);
    facts_.gostartReturned=true;return Accepted();
}
Code NativeSaveCheckpoint::BeforeAsync(const Stamp& s,std::uint64_t invocation,std::uint64_t entry,const AsyncFields& fields)noexcept{
    auto code=Check(s);if(code!=Code::Accepted)return code;
    if(!Id(invocation)||fields.id>MaxId)return Fail(Failure::InvalidEvidence,Code::InvalidInput);
    if(entry!=pins_.asyncEntry)return Fail(Failure::InvalidEvidence,Code::WrongBoundary);
    AsyncKind kind=AsyncKind::None;
    if(worldId_&&fields.id==*worldId_){if(facts_.worldHandlerReturned)return Good(fields)?Duplicate():Fail(Failure::ConflictingReplay);kind=AsyncKind::World;}
    else if(indexId_&&fields.id==*indexId_){if(facts_.indexHandlerReturned)return Good(fields)?Duplicate():Fail(Failure::ConflictingReplay);kind=AsyncKind::Index;}
    else{
        for(unsigned i=0;i<indexCount_;++i)if(indexHistory_[i]==fields.id&&indexFinished_[i])return Good(fields)?Duplicate():Fail(Failure::ConflictingReplay);
        Count(facts_.foreignEvents);return Code::IgnoredForeign;
    }
    if(async_)return Fail(Failure::NestedInvocation,Code::WrongOrder);
    async_=invocation;asyncJob_=fields.id;asyncKind_=kind;asyncFieldsGood_=Good(fields);asyncFieldsFailure_=Bad(fields);
    return asyncFieldsGood_||asyncFieldsFailure_?Accepted():Code::MissingProof;
}
Code NativeSaveCheckpoint::BeforeWorldDisposition(const Stamp& s,std::uint64_t invocation,bool commit,std::uint64_t entry,std::uint64_t caller)noexcept{
    auto code=Check(s);if(code!=Code::Accepted)return code;
    if(!Id(invocation))return Fail(Failure::InvalidEvidence,Code::InvalidInput);
    if(entry!=(commit?pins_.worldCommitEntry:pins_.worldDiscardEntry)||caller!=(commit?pins_.worldCommitReturn:pins_.worldDiscardReturn))return Fail(Failure::InvalidEvidence,Code::WrongBoundary);
    if(!async_||asyncKind_!=AsyncKind::World||disposition_)return Fail(Failure::InvalidEvidence,Code::WrongOrder);
    if(commit&&!asyncFieldsGood_)return Fail(Failure::InvalidEvidence);
    disposition_=invocation;commit_=commit;return Accepted();
}
Code NativeSaveCheckpoint::AfterWorldDisposition(const Stamp& s,std::uint64_t invocation)noexcept{
    auto code=Check(s);if(code!=Code::Accepted&&!Terminal(code))return code;
    if(!disposition_||disposition_!=invocation)return Terminal(code)?code:Fail(Failure::InvalidEvidence,Code::WrongOrder);
    disposition_=0;if(Terminal(code))return code;
    if(!commit_)return Fail(Failure::WorldDiscarded);facts_.worldCommitReturned=true;return Accepted();
}
Code NativeSaveCheckpoint::BeforeIndexSave(const Stamp& s,std::uint64_t invocation,std::uint64_t entry,std::uint64_t caller,std::int64_t previous)noexcept{
    auto code=Check(s);if(code!=Code::Accepted)return code;
    if(!Id(invocation)||previous< -1||(previous>=0&&static_cast<std::uint64_t>(previous)>MaxId))return Fail(Failure::InvalidEvidence,Code::InvalidInput);
    if(entry!=pins_.indexEntry)return Fail(Failure::InvalidEvidence,Code::WrongBoundary);
    const bool fromCommit=disposition_&&commit_&&asyncKind_==AsyncKind::World&&caller==pins_.indexFromCommitReturn;
    const bool fromIndex=async_&&asyncKind_==AsyncKind::Index&&asyncFieldsGood_&&facts_.worldCommitReturned&&caller==pins_.indexFromAsyncReturn;
    if(!fromCommit&&!fromIndex)return Fail(Failure::InvalidEvidence,Code::WrongBoundary);
    if(index_)return Fail(Failure::NestedInvocation,Code::WrongOrder);
    index_=invocation;previousIndex_=previous;indexGroup_.reset();return Accepted();
}
Code NativeSaveCheckpoint::IndexGroupReturned(const Stamp& s,std::uint64_t caller,std::uint64_t group)noexcept{
    auto code=Check(s);if(code!=Code::Accepted)return code;
    if(caller!=pins_.indexGroupEndReturn)return Fail(Failure::InvalidEvidence,Code::WrongBoundary);
    if(!index_||previousIndex_!=-1||indexGroup_)return Fail(Failure::InvalidEvidence,Code::WrongOrder);
    if(group>MaxId)return Fail(Failure::InvalidEvidence,Code::InvalidInput);indexGroup_=group;return Accepted();
}
Code NativeSaveCheckpoint::AfterIndexSave(const Stamp& s,std::uint64_t invocation,std::int64_t after)noexcept{
    auto code=Check(s);if(code!=Code::Accepted&&!Terminal(code))return code;
    if(!index_||index_!=invocation)return Terminal(code)?code:Fail(Failure::InvalidEvidence,Code::WrongOrder);
    index_=0;if(Terminal(code))return code;
    if(previousIndex_>=0&&!indexGroup_){facts_.indexSubmissionDeferred=true;return Code::MissingProof;}
    if(!indexGroup_||after<0||static_cast<std::uint64_t>(after)!=*indexGroup_)return Fail(Failure::InvalidEvidence,Code::MissingProof);
    if((worldId_&&*worldId_==*indexGroup_)||std::find(indexHistory_.begin(),indexHistory_.begin()+indexCount_,*indexGroup_)!=indexHistory_.begin()+indexCount_)return Fail(Failure::ConflictingReplay);
    if(indexCount_==indexHistory_.size())return Fail(Failure::InvalidEvidence,Code::Capacity);
    indexHistory_[indexCount_++]=*indexGroup_;indexId_=*indexGroup_;facts_.indexJobBound=true;
    facts_.indexFieldsAccepted=false;facts_.indexHandlerReturned=false;facts_.indexQueueIdleObserved=false;return Accepted();
}
Code NativeSaveCheckpoint::AfterAsync(const Stamp& s,std::uint64_t invocation,std::int64_t indexAfter,bool pending,bool switchPending)noexcept{
    auto code=Check(s);if(code!=Code::Accepted&&!Terminal(code))return code;
    if(!async_||async_!=invocation)return Terminal(code)?code:Fail(Failure::InvalidEvidence,Code::WrongOrder);
    const auto kind=asyncKind_;const auto job=asyncJob_;async_=0;asyncKind_=AsyncKind::None;
    if(Terminal(code))return code;
    if(disposition_||index_)return Fail(Failure::InvalidEvidence,Code::WrongOrder);
    if(asyncFieldsFailure_)return Fail(kind==AsyncKind::World?Failure::WorldAsyncFailure:Failure::IndexAsyncFailure);
    if(!asyncFieldsGood_)return Fail(Failure::InvalidEvidence,Code::MissingProof);
    if(kind==AsyncKind::World){if(!facts_.worldCommitReturned)return Fail(Failure::InvalidEvidence,Code::MissingProof);facts_.worldHandlerReturned=true;return Accepted();}
    for(unsigned i=0;i<indexCount_;++i)if(indexHistory_[i]==job)indexFinished_[i]=true;
    if(indexId_&&*indexId_==job){facts_.indexFieldsAccepted=true;facts_.indexHandlerReturned=true;
        facts_.indexQueueIdleObserved=indexAfter==-1&&!pending&&!switchPending;}
    return Accepted();
}
Code NativeSaveCheckpoint::BeforeAlarm1(const Stamp& s,std::uint64_t invocation,std::uint64_t entry)noexcept{
    auto code=Check(s);if(code!=Code::Accepted)return code;
    if(!Id(invocation))return Fail(Failure::InvalidEvidence,Code::InvalidInput);
    if(entry!=pins_.alarm1Entry)return Fail(Failure::InvalidEvidence,Code::WrongBoundary);
    if(!facts_.gostartReturned||!facts_.creationCallbacksReturned){Count(facts_.foreignEvents);return Code::IgnoredForeign;}
    if(alarm_)return Fail(Failure::NestedInvocation,Code::WrongOrder);
    if(facts_.alarm1Returned)return Duplicate();alarm_=invocation;facts_.alarm1Entered=true;return Accepted();
}
Code NativeSaveCheckpoint::AfterAlarm1(const Stamp& s,std::uint64_t invocation)noexcept{
    auto code=Check(s);if(code!=Code::Accepted&&!Terminal(code))return code;
    if(!alarm_||alarm_!=invocation)return Terminal(code)?code:Fail(Failure::InvalidEvidence,Code::WrongOrder);
    alarm_=0;if(Terminal(code))return code;facts_.alarm1Returned=true;return Accepted();
}
void NativeSaveCheckpoint::Invalidate()noexcept{
    if(thread_&&GetCurrentThreadId()==thread_){invalidated_=true;if(facts_.failure==Failure::None)facts_.failure=Failure::Invalidated;}
}
bool NativeSaveCheckpoint::CanRelease()const noexcept{return !gostart_&&!save_&&!async_&&!disposition_&&!index_&&!alarm_;}
Stage NativeSaveCheckpoint::CurrentStage()const noexcept{
    if(invalidated_)return Stage::Invalidated;if(facts_.failure!=Failure::None)return Stage::Failed;if(!facts_.armed)return Stage::Idle;
    if(!facts_.worldJobBound||!facts_.gostartReturned)return Stage::Observing;
    if(!facts_.worldHandlerReturned)return Stage::AwaitingWorldResult;
    if(!facts_.indexJobBound)return Stage::AwaitingIndexJob;
    if(!facts_.indexHandlerReturned||!facts_.indexFieldsAccepted||!facts_.indexQueueIdleObserved)return Stage::AwaitingIndexResult;
    if(!facts_.alarm1Returned)return Stage::AwaitingAlarmReturn;
    return Stage::ObservedBoundariesNotCheckpoint;
}
const char* StageName(Stage s)noexcept{switch(s){case Stage::Idle:return "idle";case Stage::Observing:return "observing_creation";case Stage::AwaitingWorldResult:return "awaiting_world_result";case Stage::AwaitingIndexJob:return "awaiting_index_job_origin";case Stage::AwaitingIndexResult:return "awaiting_index_result_and_idle";case Stage::AwaitingAlarmReturn:return "awaiting_whole_alarm1_return";case Stage::ObservedBoundariesNotCheckpoint:return "observed_boundaries_not_checkpoint";case Stage::Invalidated:return "invalidated";default:return "failed";}}
const char* CodeName(Code c)noexcept{switch(c){case Code::Accepted:return "Accepted";case Code::Duplicate:return "Duplicate";case Code::IgnoredForeign:return "IgnoredForeign";case Code::WrongThread:return "WrongThread";case Code::InvalidInput:return "InvalidInput";case Code::WrongBoundary:return "WrongBoundary";case Code::WrongOrder:return "WrongOrder";case Code::MissingProof:return "MissingProof";case Code::Invalidated:return "Invalidated";case Code::Capacity:return "Capacity";default:return "Failed";}}
}
