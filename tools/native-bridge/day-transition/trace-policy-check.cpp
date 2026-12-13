#include "trace-argument-policy.hpp"
#include <array>
#include <cstdio>
#include <cstring>
struct Value {void* m_Pointer;unsigned m_Flags;unsigned m_Kind;};
int main() {
    using namespace stonks::timing;
    Value result{nullptr,0,5}, payload{reinterpret_cast<void*>(1),0,2}, second{nullptr,0,5};
    Value* args[]{&payload,&second};
    const auto originalPayload=payload,originalResult=result,originalSecond=second;
    if(CheckTraceArguments(true,result,2,args)!=TraceGuardDecision::InvestmentArray) return 1;
    if(CheckTraceArguments(false,result,2,args)!=TraceGuardDecision::PayloadKind) return 2;
    if(std::memcmp(&payload,&originalPayload,sizeof(Value)) || std::memcmp(&result,&originalResult,sizeof(Value))
        || std::memcmp(&second,&originalSecond,sizeof(Value))) return 3;
    payload.m_Kind=1;
    if(CheckTraceArguments(false,result,2,args)!=TraceGuardDecision::String
        || CheckTraceArguments(true,result,2,args)!=TraceGuardDecision::String) return 4;
    for(unsigned kind=0;kind<32;++kind) {
        payload.m_Kind=kind;
        if(TraceMaySuppress(CheckTraceArguments(true,result,2,args))!=(kind==1 || kind==2)
            || TraceMaySuppress(CheckTraceArguments(false,result,2,args))!=(kind==1)) return 5;
    }
    payload.m_Kind=2;payload.m_Pointer=nullptr;
    if(CheckTraceArguments(true,result,2,args)!=TraceGuardDecision::PayloadKind) return 6;
    payload.m_Pointer=reinterpret_cast<void*>(1);
    if(CheckTraceArguments(true,result,1,args)!=TraceGuardDecision::BadArgumentVector
        || CheckTraceArguments(true,result,2,static_cast<Value**>(nullptr))!=TraceGuardDecision::BadArgumentVector) return 7;
    args[0]=nullptr;
    if(CheckTraceArguments(true,result,2,args)!=TraceGuardDecision::BadArgumentVector) return 8;
    args[0]=&payload;args[1]=nullptr;
    if(CheckTraceArguments(true,result,2,args)!=TraceGuardDecision::BadArgumentVector) return 9;
    args[1]=&second;second.m_Kind=0;
    if(CheckTraceArguments(true,result,2,args)!=TraceGuardDecision::SecondArgumentKind) return 10;
    second.m_Kind=5;result.m_Kind=0;
    if(CheckTraceArguments(true,result,2,args)!=TraceGuardDecision::ResultSlot) return 11;
    result.m_Kind=5;result.m_Pointer=reinterpret_cast<void*>(1);
    if(CheckTraceArguments(true,result,2,args)!=TraceGuardDecision::ResultSlot) return 12;
    result.m_Pointer=nullptr;result.m_Flags=1;
    if(CheckTraceArguments(true,result,2,args)!=TraceGuardDecision::ResultSlot) return 13;
    for(unsigned n=2;n<6;++n) if(TraceMaySuppress(static_cast<TraceGuardDecision>(n))) return 14;
    std::puts("{\"status\":\"PASS\",\"checks\":14,\"nativeGameCalled\":false,\"arrayContentsRead\":false}");
}
