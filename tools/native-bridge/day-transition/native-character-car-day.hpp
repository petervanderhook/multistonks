#pragma once
#include "native-character-loan-day.hpp"
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace stonks::charactercarday {
using GenerationIdentity=hostopening::GenerationIdentity;
using HostDay=characterloanday::HostDay;
using DayToken=characterloanday::DayToken;
inline constexpr unsigned CarFields=13,ConditionField=8,EligibleField=11,MaxCars=256;
struct Car {std::string serialized;std::array<std::string,CarFields> fields{};double condition=0;bool eligible=false;};
struct State {std::vector<Car> cars;double cash=0,debt=0;bool protectiveItem=false;};
enum class Code {Disabled,Bound,PartialApplied,Duplicate,WrongThread,WrongBinding,OutOfOrder,InvalidInput,
    UnsupportedShape,Busy,PinRejected,NativeFailure,Faulted};
struct Result {
    Code code=Code::Disabled;const char* stage="disabled";const char* fieldName="none";unsigned rowIndex=UINT_MAX;
    unsigned checkCalls=0,editCalls=0;bool attempted=false,returned=false,cachePublished=false,beforeCaptured=false,afterCaptured=false;
    State before,after;
    // The native daily condition-wear slice only. Cash maintenance, monthly
    // expenses, houses and other private daily settlement are separate work.
    bool partialFamily=true,carWearOnly=true,cashUpkeep=false,wholePrivateDay=false,wholeActorReady=false,financialReady=false,worldContinuation=false;
};
// No hooks or clock writes. Root holds completed retained-execution custody,
// the actor's Global/static/RNG scope, and only its genuine active controller.
// Bind publishes a zero-day initial-row Self.mycar cache without charging wear.
// Each RunNextDay consumes one trusted settled-host-day token at most once.
class NativeCharacterCarDay {
public:
    NativeCharacterCarDay(YYTK::YYTKInterface*,bool steam,bool explicitOptIn=false);
    ~NativeCharacterCarDay();
    bool BindEngineThread(DWORD)noexcept;
    Result Bind(YYTK::CInstance*,YYTK::YYObjectBase*,std::int64_t,const GenerationIdentity&,const HostDay&)noexcept;
    Result RunNextDay(YYTK::CInstance*,YYTK::YYObjectBase*,std::int64_t,const DayToken&)noexcept;
    bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
