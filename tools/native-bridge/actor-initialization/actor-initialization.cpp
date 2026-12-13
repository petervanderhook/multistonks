#include "actor-initialization.hpp"
#include <algorithm>
#include <cmath>
namespace stonks::initialization {
namespace {
bool KeyValid(const Key& key){return std::any_of(key.begin(),key.end(),[](auto b){return b!=0;});}
bool Money(double value){return std::isfinite(value)&&value>=0&&value<=static_cast<double>(MaxExact);}
bool Quantity(double value){return Money(value)&&std::floor(value)==value;}
Code Validate(const Selection& selection,const NativeSnapshot& s){
    if(!Money(s.cash)||s.cash<=0||s.cash!=selection.nativeCashBeforeGostart
        ||!std::isfinite(s.commission)||s.commission<=0||s.commission>1
        ||!std::isfinite(s.shortMultiplier)||s.shortMultiplier<=0||s.shortMultiplier>1
        ||!std::isfinite(s.quoteBonus)||s.backingCapacity!=Slots)return Code::InvalidSnapshot;
    if(!s.derivedQuoteInputsVerified||!s.eligibilityVerified)return Code::InvalidSnapshot;
    if(s.debt!=0||s.income!=0||s.spending!=0||s.quoteBonus!=0||!s.ordinaryAccess
        ||s.selectedTraits||s.ownedHouses||s.ownedCars||s.logEntries)return Code::UnsupportedProfile;
    if(s.nativeTimer!=0||s.newgameFirstTurn!=1||s.newday!=1)return Code::Progressed;
    for(std::size_t i=0;i<Slots;++i){
        // Native Create gives ordinary fresh holders zero ownership/cost basis
        // and a 50000 regulatory allowance; traits may change these afterward.
        if(s.holdings[i]!=0||s.average[i]!=0||s.purchased[i]!=0||s.companySpending[i]!=0
            ||s.perkLimit[i]!=0||s.shortOwned[i]!=0||s.borrowed[i]!=0)return Code::UnsupportedProfile;
        if(!Quantity(s.regulatoryLimit[i])||s.regulatoryLimit[i]!=50000)return Code::UnsupportedProfile;
    }
    for(auto stat:s.character)if(!Money(stat))return Code::InvalidSnapshot;
    return Code::Captured;
}
}
NativeSnapshot::NativeSnapshot(){
    for(auto* values:{&holdings,&average,&purchased,&companySpending,&perkLimit,&regulatoryLimit,&shortOwned,&borrowed})values->fill(Unknown);
    character.fill(Unknown);
}
Code FreshInitializer::BeginFresh(const Key& session,const Key& seed,std::uint64_t nonce,const Selection& selection,std::span<const Key> actors){
    if(nonce_||armed_||snapshot_||!minted_.empty())return Code::WrongCreation;
    if(!KeyValid(session)||!KeyValid(seed)||!nonce||nonce>MaxExact)return Code::InvalidSession;
    if(!selection.hostApproved||!selection.ordinary||!selection.noTraits||!selection.noStartingShares||!selection.noCompanyStart
        ||!Money(selection.nativeCashBeforeGostart)||selection.nativeCashBeforeGostart<=0||!selection.configurationRevision||selection.configurationRevision>MaxExact)return Code::InvalidSelection;
    if(actors.empty()||actors.size()>MaxActors)return Code::Capacity;
    for(std::size_t i=0;i<actors.size();++i){if(!KeyValid(actors[i]))return Code::InvalidIdentity;
        for(std::size_t j=0;j<i;++j)if(actors[i]==actors[j])return Code::InvalidIdentity;}
    session_=session;seedId_=seed;nonce_=nonce;selection_=selection;approved_.assign(actors.begin(),actors.end());
    invalidated_=false;armed_=true;return Code::Armed;
}
void FreshInitializer::Invalidate()noexcept{armed_=false;invalidated_=true;}
Code FreshInitializer::Capture(const Completion& event,const NativeSnapshot& snapshot){
    if(invalidated_)return Code::Progressed;
    if(!armed_||snapshot_)return Code::NotArmed;
    if(event.creationNonce!=nonce_||event.configurationRevision!=selection_.configurationRevision)return Code::WrongCreation;
    if(event.hostTick>MaxExact||event.controllerId<0||static_cast<std::uint64_t>(event.controllerId)>MaxExact)return Code::InvalidSnapshot;
    const bool steam=event.edition==Edition::Steam&&event.scriptEntryRva==0x8797e0&&event.eventCallRva==0x87da93;
    const bool gog=event.edition==Edition::Gog&&event.scriptEntryRva==0x87a100&&event.eventCallRva==0x87e3b3;
    if(!steam&&!gog)return Code::WrongBoundary;
    auto result=Validate(selection_,snapshot);if(result!=Code::Captured)return result;
    snapshot_=snapshot;tick_=event.hostTick;armed_=false;return Code::Captured;
}
MintResult FreshInitializer::Mint(const Key& identity){
    if(!snapshot_)return {Code::NotCaptured,{}};
    if(!KeyValid(identity)||std::find(approved_.begin(),approved_.end(),identity)==approved_.end())return {Code::NotApproved,{}};
    auto previous=std::find_if(minted_.begin(),minted_.end(),[&](const ActorRecord& actor){return actor.identity==identity;});
    if(previous!=minted_.end())return {Code::Duplicate,*previous};
    if(invalidated_)return {Code::Progressed,{}};
    if(minted_.size()==MaxActors)return {Code::Capacity,{}};
    ActorRecord actor;actor.session=session_;actor.identity=identity;actor.seedId=seedId_;actor.opening=*snapshot_;
    actor.creationNonce=nonce_;actor.capturedHostTick=tick_;minted_.push_back(actor);return {Code::Minted,std::move(actor)};
}
const char* CodeName(Code code)noexcept{switch(code){
#define C(x) case Code::x:return #x;
 C(Armed) C(Captured) C(Minted) C(Duplicate) C(InvalidSession) C(InvalidSelection) C(InvalidIdentity) C(Capacity) C(NotArmed) C(WrongBoundary) C(WrongCreation) C(Progressed) C(UnsupportedProfile) C(InvalidSnapshot) C(NotCaptured) C(NotApproved)
#undef C
 }return "Unknown";}
}
