#pragma once
#include "../actor-initialization/native-host-opening.hpp"
#include "../actor-retirement/native-retirement.hpp"
#include <array>
#include <memory>
#include <vector>

namespace stonks::characterloanday {
using GenerationIdentity=hostopening::GenerationIdentity;
using Number=retirement::Number;
// Trusted root-owned observations of ONE settled host day, never a wire DTO.
struct HostDay {
    hostopening::Key world{};
    std::uint64_t sequence=0,economicRevision=0;
    double nativeDate=0;int year=0;unsigned month=0,day=0;
    std::int64_t unixDay=0;
    bool operator==(const HostDay&)const=default;
};
struct DayToken {GenerationIdentity owner;HostDay previous,current;bool operator==(const DayToken&)const=default;};
enum class Field:unsigned {Money,Debt,BankRateTaken,AccrualDay,CloseMonthKey,MonthPaid,MonthInterest,Count};
enum class LoanField:unsigned {InitialPrincipal,Principal,Rate,Term,Remaining,Installment,PaidPrincipal,Accrued,Issued,Bills,Overdue,Count};
struct State {
    std::array<Number,static_cast<unsigned>(Field::Count)> globals{};
    std::vector<std::array<Number,static_cast<unsigned>(LoanField::Count)>> loans;
    double principal=0,accrued=0;
};
enum class Code {Disabled,Bound,PartialApplied,Duplicate,WrongThread,WrongBinding,OutOfOrder,
    InvalidInput,UnsupportedMonth,UnsupportedShape,Busy,PinRejected,NativeFailure,Faulted};
struct Result {
    Code code=Code::Disabled;const char* stage="disabled";unsigned originalCalls=0;
    const char* fieldName="none";int nativeKind=-1;unsigned rowIndex=UINT_MAX;
    bool attempted=false,returned=false,beforeCaptured=false,afterCaptured=false;
    State before,after;
    // Same-month loan accrual ONLY. Month close has log/reputation/achievement
    // effects including external progress writes and remains unsupported.
    bool partialFamily=true,wholePrivateDay=false,wholeActorReady=false,financialReady=false,worldContinuation=false;
};
// No hooks, clock setters, callbacks, synthetic actor or economic outputs.
// Root MUST hold completed NativeHostOpening retained-execution custody and
// the actor's Global/static/RNG scope, with only its genuine controller active.
// Bind at the actual current canonical baseline BEFORE importing the next day.
// The owner invokes only the fixed SDK-resolved original loan_daily_tick once.
class NativeCharacterLoanDay {
public:
    NativeCharacterLoanDay(YYTK::YYTKInterface*,bool steam,bool explicitOptIn=false);
    ~NativeCharacterLoanDay();
    bool BindEngineThread(DWORD)noexcept;
    Result Bind(YYTK::CInstance*,YYTK::YYObjectBase*,std::int64_t,const GenerationIdentity&,const HostDay&)noexcept;
    Result RunNextDay(YYTK::CInstance*,YYTK::YYObjectBase*,std::int64_t,const DayToken&)noexcept;
    bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
double Numeric(Number)noexcept;
const char* Name(Code)noexcept;
}
