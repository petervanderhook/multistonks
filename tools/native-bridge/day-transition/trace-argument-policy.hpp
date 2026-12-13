#pragma once
#include <cstddef>
#include <cstdint>
namespace stonks::timing {
// Fixed numeric outcomes only. Native adapter supplies trusted RValue storage;
// never reads a string/array's contents or changes its reference ownership.
enum class TraceGuardDecision : std::uint8_t {
    String, InvestmentArray, BadArgumentVector, PayloadKind, SecondArgumentKind, ResultSlot
};
inline constexpr std::size_t TracePreserveReasonCount=4;
inline constexpr bool TraceMaySuppress(TraceGuardDecision value) noexcept {
    return value==TraceGuardDecision::String || value==TraceGuardDecision::InvestmentArray;
}
template<class Value>
inline TraceGuardDecision CheckTraceArguments(bool exactInvestmentSite,const Value& result,
    int argc,Value** args) noexcept {
    if(argc!=2 || !args || !args[0] || !args[1]) return TraceGuardDecision::BadArgumentVector;
    // Native GameMaker kinds are checked against YYTK constants in the adapter.
    const bool array=exactInvestmentSite && args[0]->m_Kind==2 && args[0]->m_Pointer;
    if(args[0]->m_Kind!=1 && !array) return TraceGuardDecision::PayloadKind;
    if(args[1]->m_Kind!=5) return TraceGuardDecision::SecondArgumentKind;
    if(result.m_Kind!=5 || result.m_Pointer || result.m_Flags) return TraceGuardDecision::ResultSlot;
    return array?TraceGuardDecision::InvestmentArray:TraceGuardDecision::String;
}
}
