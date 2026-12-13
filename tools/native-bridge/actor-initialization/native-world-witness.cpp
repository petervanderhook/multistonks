#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "native-world-witness.hpp"
#include <algorithm>
#include <cmath>
#include <charconv>

namespace stonks::worldwitness {
namespace {
bool Id(std::uint64_t n){return n>0&&n<=hostopening::MaxExactId;}
bool JobId(std::uint64_t n){return n<=hostopening::MaxExactId;}
bool Provenance(const hostopening::Provenance& p){
    const auto pins=checkpoint::NativePins(p.edition);
    return pins&&Id(p.requestId)&&p.mappingRevision==2&&p.fieldSchemaRevision==1
        &&std::any_of(p.selectionFingerprint.begin(),p.selectionFingerprint.end(),[](auto n){return n!=0;})
        &&p.gostartEntryRva==pins->gostartEntry&&p.afterCreationReturnRva==pins->afterCreationReturn
        &&p.nativeSaveCallRva==pins->creationSaveReturn-5;
}
bool Word(std::string_view s,std::size_t maximum){return !s.empty()&&s.size()<=maximum&&std::all_of(s.begin(),s.end(),[](unsigned char c){
    return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-';});}
bool Row(const IndexRow& r,const savewitness::Context& c){
    if(r.slot!=c.slot||!Word(r.prefix,32)||r.index>hostopening::MaxExactId||r.sequence>hostopening::MaxExactId)return false;
    const auto prefix=r.slot+"/";
    if(!r.relativeMainPath.starts_with(prefix)||!r.relativeMainPath.ends_with(".save"))return false;
    const auto name=std::string_view(r.relativeMainPath).substr(prefix.size(),r.relativeMainPath.size()-prefix.size()-5);
    return Word(name,96);
}
bool SamePath(std::wstring_view a,std::wstring_view b){return a.size()==b.size()&&CompareStringOrdinal(a.data(),static_cast<int>(a.size()),b.data(),static_cast<int>(b.size()),TRUE)==CSTR_EQUAL;}
std::optional<std::wstring> Wide(std::string_view s){
    if(s.empty()||s.size()>savewitness::MaxPathBytes||s.find('\0')!=s.npos)return {};
    const auto n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);if(n<=0)return {};
    std::wstring out(n,L'\0');if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),out.data(),n)!=n)return {};
    std::replace(out.begin(),out.end(),L'/',L'\\');return out;
}
bool Good(const checkpoint::AsyncFields& f){return f.status&&std::isfinite(*f.status)&&*f.status==1.0
    &&f.errorCode&&std::isfinite(*f.errorCode)&&*f.errorCode==0.0;}
bool Committed(const CommittedIndexRow& actual,const IndexRow& expected){
    const auto stem=expected.prefix+"_"+std::to_string(expected.index);
    // Conservative exact decimal subset. No native number/string coercion or
    // filename normalization equivalence is inferred from other formats.
    if(expected.relativeMainPath!=expected.slot+"/"+stem+".save"||actual.sectionKey!=expected.slot||actual.sequenceKey!=stem+"_seq"
        ||actual.rawSequenceValue.empty()||actual.rawSequenceValue.size()>40)return false;
    std::uint64_t value=0;const auto& s=actual.rawSequenceValue;const auto dot=s.find('.');
    const auto integer=std::string_view(s).substr(0,dot);const auto parsed=std::from_chars(integer.data(),integer.data()+integer.size(),value);
    if(parsed.ec!=std::errc{}||parsed.ptr!=integer.data()+integer.size()||value!=expected.sequence||(integer.size()>1&&integer.front()=='0'))return false;
    if(dot==s.npos)return true;const auto fraction=std::string_view(s).substr(dot+1);
    return !fraction.empty()&&std::all_of(fraction.begin(),fraction.end(),[](auto c){return c=='0';});
}
}
NativeWorldSaveWitness::NativeWorldSaveWitness(std::uint32_t t,savewitness::NativeSaveWitness& s,const hostopening::Provenance& p)noexcept:thread_(t),source_(s),sealedProvenance_(p){}
Code NativeWorldSaveWitness::Fail(Code c)noexcept{if(failure_==Code::Accepted)failure_=c;result_.code=failure_;result_.fileSetGenerationsMatched=false;return failure_;}
Code NativeWorldSaveWitness::Arm(const Submission& s)noexcept{
    if(!thread_||GetCurrentThreadId()!=thread_)return Code::WrongThread;
    if(failure_!=Code::Accepted)return failure_;
    if(submission_)return *submission_==s?Code::Duplicate:Fail(Code::ConflictingEvidence);
    try{
        std::lock_guard lock(source_.mutex_);const auto checked=source_.CheckEngine(s.ticket);if(checked!=Code::Accepted)return checked;
        const auto pins=checkpoint::NativePins(s.context.edition);
        const auto& p=s.openingProvenance;const auto& c=s.context;
        if(!pins||!source_.context_||*source_.context_!=c||!Provenance(p)||p!=sealedProvenance_||p.world!=c.world||p.session!=c.session||p.host!=c.host
            ||p.creationEpoch!=c.creationEpoch||p.controllerId!=c.controllerId||p.edition!=c.edition||!JobId(s.worldJobId)
            ||s.saveIdAfter!=s.worldJobId||!Row(s.pendingRow,s.context))return Code::InvalidInput;
        if(s.worldGroupReturnRva!=pins->worldGroupEndReturn)return Code::WrongBoundary;
        submission_=s;result_.ticket=s.ticket;result_.worldJobId=s.worldJobId;result_.code=Code::Accepted;return Code::Accepted;
    }catch(...){return Fail(Code::Capacity);}
}
Code NativeWorldSaveWitness::BindCommittedIndex(const CommitIndex& c)noexcept{
    if(!thread_||GetCurrentThreadId()!=thread_)return Code::WrongThread;
    if(failure_!=Code::Accepted)return failure_;if(!submission_)return Code::WrongOrder;
    if(commit_)return *commit_==c?Code::Duplicate:Fail(Code::ConflictingEvidence);
    try{
        const auto pins=*checkpoint::NativePins(submission_->context.edition);
        if(c.commitEntryRva!=pins.worldCommitEntry||c.commitCallerReturnRva!=pins.worldCommitReturn||c.indexCallerReturnRva!=pins.indexFromCommitReturn)return Fail(Code::WrongBoundary);
        if(c.worldJobId!=submission_->worldJobId||!JobId(c.indexJobId)||c.indexJobId==c.worldJobId
            ||c.pendingBeforeCommit!=submission_->pendingRow||!Committed(c.committedBeforeIndex,submission_->pendingRow))return Fail(Code::ConflictingEvidence);
        std::lock_guard lock(source_.mutex_);const auto code=source_.CheckEngine(submission_->ticket);if(code!=Code::Accepted)return code;
        const auto end=source_.jobs_.begin()+source_.jobCount_;
        if(!source_.jobCount_||source_.latest_!=c.indexJobId||std::find(source_.jobs_.begin(),end,c.indexJobId)==end)return Fail(Code::ConflictingEvidence);
        commit_=c;result_.indexJobId=c.indexJobId;result_.nativeRowWitnessBound=true;return Code::Accepted;
    }catch(...){return Fail(Code::Capacity);}
}
Result NativeWorldSaveWitness::Evidence()const noexcept{
    if(!thread_||GetCurrentThreadId()!=thread_)return Result{Code::WrongThread};
    if(!submission_)return result_;
    std::lock_guard lock(source_.mutex_);const auto code=source_.CheckEngine(submission_->ticket);
    if(code!=Code::Accepted){auto r=result_;r.code=code;r.fileSetGenerationsMatched=false;return r;}
    if(result_.fileSetGenerationsMatched&&(!source_.matched_||source_.latest_!=result_.indexJobId||source_.used_!=verifiedWrites_)){
        auto r=result_;r.code=Code::ConflictingEvidence;r.fileSetGenerationsMatched=false;return r;
    }
    return result_;
}
Result NativeWorldSaveWitness::Verify(const Completion& completion)noexcept{
    if(!thread_||GetCurrentThreadId()!=thread_)return Result{Code::WrongThread};
    if(failure_!=Code::Accepted)return result_;
    if(!submission_||!commit_){auto r=result_;r.code=Code::WrongOrder;return r;}
    if(completion.world.id!=submission_->worldJobId){auto r=result_;r.code=Code::IgnoredForeign;r.fileSetGenerationsMatched=false;return r;}
    if(!Good(completion.world)||!completion.wholeWorldHandlerReturned||!completion.wholeCommitReturned||!completion.wholeAlarm1Returned){Fail(Code::MissingCompletion);return result_;}
    try{
        std::unique_lock lock(source_.mutex_);auto code=source_.CheckEngine(submission_->ticket);
        if(code!=Code::Accepted){Fail(code);return result_;}
        if(source_.latest_!=commit_->indexJobId){Fail(Code::ConflictingEvidence);return result_;}
        if(!source_.matched_){auto r=result_;r.code=Code::Pending;r.fileSetGenerationsMatched=false;return r;}
        auto relative=Wide(submission_->pendingRow.relativeMainPath);if(!relative){Fail(Code::PathRejected);return result_;}
        const std::array<std::wstring,3> expected{source_.root_+L"\\"+*relative,source_.root_+L"\\settings.ini",source_.expectedPath_};
        using Captured=savewitness::NativeSaveWitness::Pending;
        std::array<Captured,3> selected{};std::array<unsigned,3> counts{};
        unsigned worldMembers=0;const auto writeCount=source_.used_;
        for(const auto& p:source_.pending_)if(p.used){
            if(!p.hashReady||!p.pathReady||!p.ended){auto r=result_;r.code=Code::Pending;r.fileSetGenerationsMatched=false;return r;}
            const auto path=Wide({p.path.data(),p.pathLength});if(!path){Fail(Code::PathRejected);return result_;}
            if(p.job==submission_->worldJobId){
                ++worldMembers;int role=SamePath(*path,expected[0])?0:SamePath(*path,expected[1])?1:-1;
                if(role<0){Fail(Code::PathRejected);return result_;}++counts[role];selected[role]=p;
            }else{
                // Earlier INDEX retries may exist, but no other WORLD/unknown
                // write can silently replace this file set during observation.
                const auto end=source_.jobs_.begin()+source_.jobCount_;
                if(std::find(source_.jobs_.begin(),end,p.job)==end){
                    // Independent original profile-achievement save; never adopt
                    // it as a WORLD/INDEX member or relax protected-file ownership.
                    if(SamePath(*path,source_.root_+L"\\stonks.9800"))continue;
                    Fail(Code::ConflictingEvidence);return result_;
                }
                if(!SamePath(*path,expected[2])){Fail(Code::ConflictingEvidence);return result_;}
                if(p.job==commit_->indexJobId){++counts[2];selected[2]=p;}
            }
        }
        if(worldMembers!=2||counts[0]!=1||counts[1]!=1||counts[2]!=1){Fail(Code::ConflictingEvidence);return result_;}
        for(const auto& p:selected)if(!p.nativeSuccess){Fail(Code::NativeWriteFailure);return result_;}
        lock.unlock();
        // Two read-only passes bound mutation exposure without denying native
        // writers. This is still historical generation evidence, NOT an atomic
        // cross-file checkpoint or a replacement for actual reload validation.
        for(unsigned pass=0;pass<2;++pass)for(unsigned i=0;i<selected.size();++i){const auto& p=selected[i];
            code=savewitness::NativeSaveWitness::ReadCapturedFile({p.path.data(),p.pathLength},expected[i],p.length,p.sha);
            if(code!=Code::FileGenerationMatched){lock.lock();Fail(code);return result_;}
        }
        lock.lock();code=source_.CheckEngine(submission_->ticket);
        if(code!=Code::Accepted){Fail(code);return result_;}
        if(source_.used_!=writeCount||source_.latest_!=commit_->indexJobId||!source_.matched_){Fail(Code::ConflictingEvidence);return result_;}
        result_.main={selected[0].length,selected[0].sha};result_.settings={selected[1].length,selected[1].sha};result_.index={selected[2].length,selected[2].sha};
        verifiedWrites_=writeCount;result_.code=Code::FileGenerationMatched;result_.fileSetGenerationsMatched=true;return result_;
    }catch(...){Fail(Code::ReadbackFailure);return result_;}
}
}
