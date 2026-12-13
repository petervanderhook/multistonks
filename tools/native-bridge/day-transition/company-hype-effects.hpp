#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace stonks::companyhype {
// Detached arithmetic only. This does not supply a native issuer, calendar,
// RNG stream, mutation lease, or permission to execute any original routine.
struct Number {
 unsigned nativeKind=0;std::uint64_t bits=0;
 bool operator==(const Number&)const=default;
};
Number Real(double)noexcept;
struct State {Number effect,hype;bool operator==(const State&)const=default;};
struct Entry {
 // The ORIGINAL actor-dependent entry condition is modeled for differential
 // comparison only. A future actor-independent world driver must supply its
 // separately proven calendar policy; this model cannot grant that policy.
 Number holyday,partTimeWorkDays,weekday,companyPrice;
};
enum class Branch:unsigned {PositiveEffect,NegativeEffect};
struct Sample {Branch branch=Branch::PositiveEffect;std::uint32_t word=0;};
struct Draw {Branch branch=Branch::PositiveEffect;std::uint32_t word=0;double low=0,high=0,value=0;};
enum class Code {Applied,Skipped,UnsupportedKind,InvalidInput,WrongFpControl,
 MissingSample,WrongSampleOrder,UnexpectedSample,NonfiniteResult};
struct Result {
 Code code=Code::InvalidInput;std::optional<State> after;
 std::array<Draw,2> draws{};unsigned consumed=0;
 bool completeCompanyDay=false,worldContinuation=false,nativeMutation=false;
};
// Exact thread SSE control bits (masks, rounding, DAZ/FTZ); status flags omitted.
// Merely observing/copying these bits does not authorize a native invocation.
std::uint32_t CurrentFpControl()noexcept;
// Finite REAL inputs only; effect magnitude <=2^52 bounds native round's signed
// integer conversion. Other RValue arithmetic/coercion remains unsupported.
// suppliedFpControl must equal this thread's actual control with all exceptions
// masked. The implementation never sets FP controls, calls RNG, or mutates args.
Result Transform(const Entry&,const State&,std::span<const Sample>,
                 std::uint32_t suppliedFpControl)noexcept;
}
