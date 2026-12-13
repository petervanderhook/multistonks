#include "native-character-loan-day.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <set>
#pragma comment(lib,"bcrypt.lib")

namespace stonks::characterloanday {
using namespace YYTK;using namespace Aurie;
namespace {
struct Failure {Code code;};void Need(bool value,Code code=Code::UnsupportedShape){if(!value)throw Failure{code};}
bool Memory(const void* p,std::size_t n){auto cursor=reinterpret_cast<std::uintptr_t>(p);if(!cursor||cursor>UINTPTR_MAX-n)return false;
    const auto end=cursor+n;while(cursor<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(cursor),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;
        const auto next=reinterpret_cast<std::uintptr_t>(m.BaseAddress)+m.RegionSize;if(next<=cursor)return false;cursor=std::min(next,end);}return true;}
bool SameName(const char* actual,const char* bare){if(!actual)return false;const std::string full=std::string("gml_Script_")+bare;
    return (Memory(actual,full.size()+1)&&!std::memcmp(actual,full.c_str(),full.size()+1))||(Memory(actual,std::strlen(bare)+1)&&!std::memcmp(actual,bare,std::strlen(bare)+1));}
struct Pin {const char* name;unsigned gog,steam,gogBytes,steamBytes;const char* gogHash;const char* steamHash;};
constexpr Pin Pins[]{
 {"loan_daily_tick",0xc6b9a0,0xc7ca70,3549,3549,"58480650dd4594cbeaf824df63b2a4dba421b1a340e9cd3f7364c1cf516284d8","77ff22b163dfd2b59cd40baf64db26e0e38c665c94854e799bf1be545fc8a141"},
 {"loan_reconcile",0xc72530,0xc83600,4082,4082,"d41a4af12925a10bf442be45cda2352ac15d06c118e80dcb2c0e118cd44271a5","1acd7f2ba464ec5a5fb3bf5c0e7664a975f278adb1d1287cdcede89e5d6746b9"},
 {"bonds_today",0x3d83c0,0x3da930,690,690,"cf600cf2bffefa176b4a76c1d810a2cddadefb72f3c60d518c9d1af66f6a6305","213f7d8c2e82ad75c4874e046b514f67b44c512243146498843cf4e7280e4c0c"},
 {"bonds_day_of",0x3d80f0,0x3da660,710,710,"5d06ce8fb367118a508252c21e848487fe89a3b5e0cb88fa5993b73611697ef1","63bd5894448d44be4b0f8ac2454eedf1b28043214836809e7044de237920d354"},
 {"bonds_days_from_civil",0x3d5e40,0x3d83b0,3862,3862,"d6d23e22dd1b7c655cb5f998702ab17e228f00aac1cd7912111b9176832e4d73","89d077086d8449584b4c42bf52e82159adf8348ea8fc7d0da9f0cfd5177bf957"},
 {"bonds_civil_from_days",0x3d6d60,0x3d92d0,5006,5006,"477017286d0c788e0e6f567c648b8a8eeda7d855709588d17479184d68e78262","fbf9de6827f45422db700eed441d8ba5cfff0fd183d36cafefe4b3cf186421df"},
 {"bonds_num",0x3d8680,0x3dabf0,1134,1134,"2506825938b63d68c74bf963326ef22a9cef0b220fadd824a3cb090931051c9c","5e74a8277453ab5953fb94c3b2f02946ad7817dfe04555938fce6414e3e9c880"},
 {"is_finite_real",0xbf3ad0,0xc02fb0,686,686,"a1b444d61fe82a02243acc065149c5ee354df8ed24f652106aa11b08e0d4eebd","c4b0100a418490784b9a1fe06a79c23e6214e35abe3b11453dcd07737e621038"},
 {"loan_month_key",0xc60590,0xc71660,1048,1048,"addc7b0a59e59cbcb9d6af4d12ed6dfb82419409944c6bf391d86a941511d685","7d2b77e195411b9529a219aa0853774ee00e6f2f703c850ec0e3e31735b9fa39"},
 {"loan_accrue",0xc62f70,0xc74040,1257,1257,"f0a3fdb9d3c93f58eddacf809d34dd856dafa6c8ec11890177365f79be97c4c9","a4ad49a830bb04e08e8b3c24341dcb8855582f192707d29fecddfd2ee5c805be"},
 {"loan_days_in_month",0xc609b0,0xc71a80,2385,2385,"fd9c53a05df0ad4139b1af327a5425b2a607a669b40b68f0f34fc39c58114eba","b998308ad2ecd84c43b77c0a789d70aace02f9a9db55375d8427ea6765da40ea"},
 {"loan_sync_dolg",0xc66660,0xc77730,1392,1392,"b7847814877fea004fdf7abc082286ff1890ebeebd039ee276431b620d3bf7a5","9005555ecbcdcf1893af8712a28ca79bc2b42efddb321ef3559aa92f9d8af461"}
};
constexpr const char* Globals[]{"money","dolg","bankprocentvzyal","loan_accr_day","loan_close_key","loan_mpaid","loan_mint"};
constexpr const char* LoanNames[]{"p0","p","r","n","left","inst","ppaid","acc","iss","bills","od"};
constexpr unsigned I(Field field){return static_cast<unsigned>(field);}constexpr unsigned L(LoanField field){return static_cast<unsigned>(field);}
Number CopyNumber(const RValue& value){Need(value.m_Kind==VALUE_REAL&&std::isfinite(value.m_Real));return {static_cast<unsigned>(VALUE_REAL),std::bit_cast<std::uint64_t>(value.m_Real)};}
bool ValidDay(const HostDay& day){using namespace std::chrono;
    if(!std::any_of(day.world.begin(),day.world.end(),[](auto b){return b!=0;})||day.sequence>hostopening::MaxExactId||day.economicRevision>hostopening::MaxExactId
        ||!std::isfinite(day.nativeDate)||day.nativeDate<0||day.nativeDate>4000000||day.year<1970||day.year>9999||day.month<1||day.month>12||day.day<1||day.day>31)return false;
    const year_month_day civil{year{day.year},month{day.month},std::chrono::day{day.day}};
    return civil.ok()&&day.unixDay>0&&sys_days{civil}.time_since_epoch().count()==day.unixDay;
}
double MonthKey(const HostDay& day){return static_cast<double>(day.year*12+static_cast<int>(day.month)-1);}
}
double Numeric(Number value)noexcept{return value.kind==VALUE_REAL?std::bit_cast<double>(value.bits):std::numeric_limits<double>::quiet_NaN();}
struct NativeCharacterLoanDay::Impl {
    YYTKInterface* engine=nullptr;bool steam=false,opted=false,bound=false,running=false,failed=false;DWORD thread=0;
    CInstance* controller=nullptr;YYObjectBase* global=nullptr;std::int64_t id=-1;GenerationIdentity key;HostDay last;
    std::optional<DayToken> completed;
    RValue Call(const char* name,std::vector<RValue> args){RValue value;Need(AurieSuccess(engine->CallBuiltinEx(value,name,controller,controller,std::move(args))),Code::NativeFailure);return value;}
    RValue Global(const char* name){auto exists=Call("variable_global_exists",{RValue(name)});Need(exists.ToBoolean());return Call("variable_global_get",{RValue(name)});}
    RValue Member(const char* name){auto exists=Call("variable_instance_exists",{RValue(id),RValue(name)});Need(exists.ToBoolean());return Call("variable_instance_get",{RValue(id),RValue(name)});}
    double Real(const RValue& value){return Numeric(CopyNumber(value));}
    PFUNC_YYGMLScript Qualify(Result& out){auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));PFUNC_YYGMLScript result=nullptr;
        for(const auto& pin:Pins){out.fieldName=pin.name;const auto* code=base+(steam?pin.steam:pin.gog);const auto size=steam?pin.steamBytes:pin.gogBytes;Need(Memory(code,size),Code::PinRejected);
            std::array<unsigned char,32> digest{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<PUCHAR>(code),size,digest.data(),32)>=0,Code::PinRejected);
            constexpr char hex[]="0123456789abcdef";const auto* expected=steam?pin.steamHash:pin.gogHash;
            for(unsigned i=0;i<32;++i)Need(expected[i*2]==hex[digest[i]>>4]&&expected[i*2+1]==hex[digest[i]&15],Code::PinRejected);
            void* raw=nullptr;const std::string full=std::string("gml_Script_")+pin.name;
            Need(AurieSuccess(engine->GetNamedRoutinePointer(full.c_str(),&raw))&&Memory(raw,sizeof(CScript)),Code::PinRejected);const auto* script=static_cast<const CScript*>(raw);
            Need(SameName(script->m_Name,pin.name)&&Memory(script->m_Functions,sizeof(YYGMLFuncs))&&SameName(script->m_Functions->m_Name,pin.name)
                &&reinterpret_cast<const void*>(script->m_Functions->m_ScriptFunction)==code,Code::PinRejected);
            if(&pin==&Pins[0])result=script->m_Functions->m_ScriptFunction;
        }Need(result,Code::PinRejected);return result;
    }
    void Identity(CInstance* actual,YYObjectBase* owned,std::int64_t expected,const GenerationIdentity& identity){
        Need(thread&&GetCurrentThreadId()==thread,Code::WrongThread);Need(engine&&actual&&owned&&expected>=100000&&expected<=INT32_MAX&&hostopening::detail::CreationCustody::Valid(identity),Code::WrongBinding);
        if(bound)Need(actual==controller&&owned==global&&expected==id&&identity==key,Code::WrongBinding);
        auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));Need(Memory(actual,0x80)&&*reinterpret_cast<void* const*>(actual)==base+(steam?0x2be3c50:0x2bab510),Code::WrongBinding);
        CInstance* observed=nullptr;Need(AurieSuccess(engine->GetGlobalInstance(&observed))&&reinterpret_cast<void*>(observed)==owned,Code::WrongBinding);
        for(const auto offset:{steam?0x359e980u:0x355a900u,steam?0x359e870u:0x355a7f0u}){void* value=nullptr;Need(Memory(base+offset,8));std::memcpy(&value,base+offset,8);Need(value==owned,Code::WrongBinding);}
        RValue observedId,type;Need(AurieSuccess(engine->GetBuiltin("id",actual,NULL_INDEX,observedId))&&observedId.ToInt64()==expected
            &&AurieSuccess(engine->GetBuiltin("object_index",actual,NULL_INDEX,type)),Code::WrongBinding);
        // Call context becomes trusted only after the genuine instance check.
        controller=actual;global=owned;id=expected;
        const auto control=Call("asset_get_index",{RValue("o_control")});Need(type.ToInt64()==control.ToInt64()&&Call("instance_number",{control}).ToDouble()==1
            &&Call("instance_find",{control,RValue(0.0)}).ToInt64()==id,Code::WrongBinding);
        Need(Real(Member("onlyload"))<0&&Real(Global("startmode"))==0&&Real(Member("startgame2"))==0&&Real(Member("newday"))==0,Code::WrongBinding);
        for(const auto* marker:{"__stonksmp_full_create_started","__stonksmp_full_create_returned"})Need(Real(Member(marker))==1,Code::WrongBinding);
    }
    void Calendar(const HostDay& day){Need(ValidDay(day),Code::InvalidInput);const auto date=Member("mydatetime");Need(Real(date)==day.nativeDate&&Real(Global("mydata"))==day.nativeDate,Code::WrongBinding);
        Need(Call("date_get_year",{date}).ToInt64()==day.year&&Call("date_get_month",{date}).ToInt64()==day.month&&Call("date_get_day",{date}).ToInt64()==day.day,Code::WrongBinding);
    }
    State Read(Result& out){State state;for(unsigned i=0;i<I(Field::Count);++i){out.fieldName=Globals[i];out.rowIndex=UINT_MAX;
            const auto value=Global(Globals[i]);out.nativeKind=static_cast<int>(value.m_Kind);state.globals[i]=CopyNumber(value);}
        out.fieldName="loans";
        auto loans=Global("loans");std::size_t count=0;Need(loans.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(loans,count))&&count<=256);
        for(std::size_t i=0;i<count;++i){out.rowIndex=static_cast<unsigned>(i);RValue* row=nullptr;Need(AurieSuccess(engine->GetArrayEntry(loans,i,row))&&Memory(row,sizeof(*row))&&row->m_Kind==VALUE_OBJECT
                &&Memory(row->m_Pointer,0x80)&&*reinterpret_cast<const unsigned*>(static_cast<const unsigned char*>(row->m_Pointer)+0x74)==0);
            auto names=Call("variable_struct_get_names",{*row});std::size_t fields=0;Need(names.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(names,fields))&&fields==L(LoanField::Count));
            std::set<std::string> present;for(std::size_t n=0;n<fields;++n){RValue* field=nullptr;Need(AurieSuccess(engine->GetArrayEntry(names,n,field))&&Memory(field,sizeof(*field))&&field->m_Kind==VALUE_STRING);present.insert(field->ToString());}
            std::array<Number,L(LoanField::Count)> values{};for(unsigned n=0;n<L(LoanField::Count);++n){out.fieldName=LoanNames[n];out.nativeKind=-1;Need(present.contains(LoanNames[n]));RValue* field=nullptr;
                Need(AurieSuccess(engine->GetInstanceMember(*row,LoanNames[n],field))&&Memory(field,sizeof(*field)));out.nativeKind=static_cast<int>(field->m_Kind);values[n]=CopyNumber(*field);}
            for(const auto number:values)Need(Numeric(number)>=0);
            const auto p=Numeric(values[L(LoanField::Principal)]),acc=Numeric(values[L(LoanField::Accrued)]);
            state.principal+=p;state.accrued+=acc;Need(std::isfinite(state.principal)&&std::isfinite(state.accrued));state.loans.push_back(values);
        }return state;
    }
    void Consistent(const State& state){double debt=0;for(const auto& loan:state.loans)debt+=Numeric(loan[L(LoanField::Principal)])+Numeric(loan[L(LoanField::Accrued)]);
        // Exact same ordered REAL p+acc sum used by reconcile/sync_dolg.
        // Equality excludes reconcile's loan_add_debt recovery branch.
        Need(std::isfinite(debt)&&Numeric(state.globals[I(Field::Debt)])==debt);
    }
};
NativeCharacterLoanDay::NativeCharacterLoanDay(YYTKInterface* engine,bool steam,bool opted):impl_(std::make_unique<Impl>()){impl_->engine=engine;impl_->steam=steam;impl_->opted=opted;}
NativeCharacterLoanDay::~NativeCharacterLoanDay()=default;
bool NativeCharacterLoanDay::BindEngineThread(DWORD thread)noexcept{auto& s=*impl_;if(!s.opted||!s.engine||!thread||GetCurrentThreadId()!=thread||s.running||(s.thread&&s.thread!=thread))return false;s.thread=thread;return true;}
Result NativeCharacterLoanDay::Bind(CInstance* actual,YYObjectBase* global,std::int64_t id,const GenerationIdentity& key,const HostDay& baseline)noexcept{
    Result out;auto& s=*impl_;if(!s.opted)return out;if(!s.thread||GetCurrentThreadId()!=s.thread){out.code=Code::WrongThread;return out;}
    if(s.running){out.code=Code::Busy;return out;}if(s.failed){out.code=Code::Faulted;return out;}if(s.bound){out.code=Code::WrongBinding;return out;}
    try{out.stage="loan_day_bind_identity";Need(ValidDay(baseline)&&key.world==baseline.world,Code::InvalidInput);s.Identity(actual,global,id,key);out.stage="loan_day_bind_pins";s.Qualify(out);s.Calendar(baseline);
        out.stage="loan_day_bind_state";out.before=s.Read(out);out.beforeCaptured=true;s.Consistent(out.before);Need(Numeric(out.before.globals[I(Field::AccrualDay)])==baseline.unixDay
            &&Numeric(out.before.globals[I(Field::CloseMonthKey)])==MonthKey(baseline),Code::WrongBinding);
        s.key=key;s.last=baseline;s.bound=true;out.code=Code::Bound;out.stage="loan_day_bound_partial";
    }catch(const Failure& failure){out.code=failure.code;}catch(...){out.code=Code::NativeFailure;}return out;
}
Result NativeCharacterLoanDay::RunNextDay(CInstance* actual,YYObjectBase* global,std::int64_t id,const DayToken& token)noexcept{
    Result out;auto& s=*impl_;if(!s.opted)return out;if(!s.thread||GetCurrentThreadId()!=s.thread){out.code=Code::WrongThread;return out;}
    if(s.running){out.code=Code::Busy;return out;}if(s.failed){out.code=Code::Faulted;return out;}if(!s.bound){out.code=Code::WrongBinding;return out;}
    s.running=true;struct Exit{bool& active;~Exit(){active=false;}}exit{s.running};
    try{out.stage="loan_day_identity";s.Identity(actual,global,id,token.owner);Need(ValidDay(token.previous)&&ValidDay(token.current)&&token.owner.world==token.previous.world&&token.current.world==token.previous.world,Code::InvalidInput);
        s.Calendar(token.current);out.stage="loan_day_before_state";out.before=s.Read(out);out.beforeCaptured=true;
        if(s.completed&&token==*s.completed){out.after=out.before;out.afterCaptured=true;out.code=Code::Duplicate;out.stage="loan_day_duplicate_no_original";return out;}
        out.stage="loan_day_order";Need(token.previous==s.last&&token.current.sequence==token.previous.sequence+1
            &&token.current.economicRevision>token.previous.economicRevision&&token.current.unixDay==token.previous.unixDay+1,Code::OutOfOrder);
        Need(token.current.year==token.previous.year&&token.current.month==token.previous.month,Code::UnsupportedMonth);
        s.Consistent(out.before);Need(Numeric(out.before.globals[I(Field::AccrualDay)])==token.previous.unixDay
            &&Numeric(out.before.globals[I(Field::CloseMonthKey)])==MonthKey(token.current),Code::WrongBinding);
        out.stage="loan_day_pins";const auto original=s.Qualify(out);out.stage="loan_day_original";
        RValue result;out.attempted=true;out.originalCalls=1;original(actual,actual,result,0,nullptr);out.returned=true;Need(result.m_Kind==VALUE_UNDEFINED,Code::NativeFailure);
        out.stage="loan_day_readback";s.Identity(actual,global,id,token.owner);s.Calendar(token.current);out.after=s.Read(out);out.afterCaptured=true;s.Consistent(out.after);
        Need(Numeric(out.after.globals[I(Field::AccrualDay)])==token.current.unixDay
            &&out.after.globals[I(Field::CloseMonthKey)]==out.before.globals[I(Field::CloseMonthKey)]&&out.after.loans.size()==out.before.loans.size());
        for(const auto field:{Field::Money,Field::BankRateTaken,Field::MonthPaid,Field::MonthInterest})Need(out.after.globals[I(field)]==out.before.globals[I(field)]);
        for(std::size_t i=0;i<out.before.loans.size();++i)for(unsigned f=0;f<L(LoanField::Count);++f)if(f!=L(LoanField::Accrued))Need(out.after.loans[i][f]==out.before.loans[i][f]);
        s.last=token.current;s.completed=token;out.code=Code::PartialApplied;out.stage="loan_day_same_month_accrual_only";
    }catch(const Failure& failure){out.code=failure.code;if(out.attempted)s.failed=true;}catch(...){out.code=Code::NativeFailure;if(out.attempted)s.failed=true;}return out;
}
bool NativeCharacterLoanDay::CanShutdown()const noexcept{return !impl_->running;}
const char* Name(Code code)noexcept{switch(code){
#define C(n) case Code::n:return #n
 C(Disabled);C(Bound);C(PartialApplied);C(Duplicate);C(WrongThread);C(WrongBinding);C(OutOfOrder);C(InvalidInput);C(UnsupportedMonth);C(UnsupportedShape);C(Busy);C(PinRejected);C(NativeFailure);C(Faulted);
#undef C
 }return "NativeFailure";}
}
