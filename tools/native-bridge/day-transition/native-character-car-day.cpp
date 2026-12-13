#include "native-character-car-day.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#pragma comment(lib,"bcrypt.lib")

namespace stonks::charactercarday {
using namespace YYTK;using namespace Aurie;
namespace {
struct Failure {Code code;};void Need(bool value,Code code=Code::UnsupportedShape){if(!value)throw Failure{code};}
bool Memory(const void* pointer,std::size_t size){auto at=reinterpret_cast<std::uintptr_t>(pointer);if(!at||size>UINTPTR_MAX-at)return false;
    const auto end=at+size;while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
        const auto access=m.Protect&255;if(access!=PAGE_READONLY&&access!=PAGE_READWRITE&&access!=PAGE_WRITECOPY&&access!=PAGE_EXECUTE_READ&&access!=PAGE_EXECUTE_READWRITE&&access!=PAGE_EXECUTE_WRITECOPY)return false;
        const auto base=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(m.RegionSize>UINTPTR_MAX-base||base+m.RegionSize<=at)return false;at=std::min(end,base+m.RegionSize);}return true;}
bool SameName(const char* actual,const char* bare){const std::string full=std::string("gml_Script_")+bare;return actual&&((Memory(actual,full.size()+1)&&!std::memcmp(actual,full.c_str(),full.size()+1))
    ||(Memory(actual,std::strlen(bare)+1)&&!std::memcmp(actual,bare,std::strlen(bare)+1)));}
enum class Role {Body,Check,Edit,Inventory,Greater,LessEqual,Multiply,Subtract};
struct Pin {const char* name;Role role;unsigned gog,steam,gogBytes,steamBytes;const char* gogHash;const char* steamHash;};
#include "native-character-car-pins.inc"
using Compare=bool(__fastcall*)(RValue*,double);
using Multiply=RValue*(__fastcall*)(RValue*,double,RValue*);
using Subtract=RValue*(__fastcall*)(RValue*,RValue*,RValue*);
double Real(const RValue& value){Need(value.m_Kind==VALUE_REAL&&std::isfinite(value.m_Real));return value.m_Real;}
bool Truth(const RValue& value){Need(value.m_Kind==VALUE_BOOL||value.m_Kind==VALUE_REAL||value.m_Kind==VALUE_INT32);const auto n=value.ToDouble();Need(n==0||n==1);return n==1;}
bool ValidDay(const HostDay& d){using namespace std::chrono;const year_month_day civil{year{d.year},month{d.month},day{d.day}};
    return d.year>=1970&&d.year<=9999&&civil.ok()&&d.unixDay>0&&sys_days{civil}.time_since_epoch().count()==d.unixDay
        &&std::isfinite(d.nativeDate)&&d.nativeDate>=0&&d.nativeDate<=4000000&&d.sequence<=hostopening::MaxExactId&&d.economicRevision<=hostopening::MaxExactId
        &&std::any_of(d.world.begin(),d.world.end(),[](auto b){return b!=0;});}
}
struct NativeCharacterCarDay::Impl {
    YYTKInterface* engine=nullptr;bool steam=false,opted=false,bound=false,running=false,failed=false;DWORD thread=0;
    CInstance* controller=nullptr;YYObjectBase* global=nullptr;std::int64_t id=-1;GenerationIdentity key;HostDay last;std::optional<DayToken> completed;
    PFUNC_YYGMLScript check=nullptr,edit=nullptr,inventory=nullptr;Compare greater=nullptr,lessEqual=nullptr;Multiply multiply=nullptr;Subtract subtract=nullptr;
    RValue Call(const char* name,std::vector<RValue> args){RValue result;Need(AurieSuccess(engine->CallBuiltinEx(result,name,controller,controller,std::move(args))),Code::NativeFailure);return result;}
    RValue Global(const char* name){Need(Truth(Call("variable_global_exists",{RValue(name)})));return Call("variable_global_get",{RValue(name)});}
    RValue Member(const char* name){Need(Truth(Call("variable_instance_exists",{RValue(id),RValue(name)})));return Call("variable_instance_get",{RValue(id),RValue(name)});}
    std::string Text(const RValue& value){Need(value.m_Kind==VALUE_STRING);const auto size=Call("string_byte_length",{value}).ToDouble();Need(std::isfinite(size)&&size>=0&&size<=4096&&std::floor(size)==size);
        const auto text=value.ToString();Need(text.size()==static_cast<std::size_t>(size)&&text.find('\0')==text.npos);return text;}
    std::size_t Size(RValue& value,unsigned max){std::size_t count=0;Need(value.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(value,count))&&count<=max);return count;}
    RValue At(RValue& value,unsigned index){RValue* item=nullptr;Need(AurieSuccess(engine->GetArrayEntry(value,index,item))&&Memory(item,sizeof(*item)));return *item;}
    RValue Script(PFUNC_YYGMLScript routine,std::vector<RValue> args){std::vector<RValue*> pointers;for(auto& arg:args)pointers.push_back(&arg);RValue result;
        routine(controller,controller,result,static_cast<int>(pointers.size()),pointers.data());return result;}
    void Qualify(Result& out){auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
        for(const auto& pin:CarPins){out.fieldName=pin.name;const auto* body=base+(steam?pin.steam:pin.gog);const auto size=steam?pin.steamBytes:pin.gogBytes;Need(Memory(body,size),Code::PinRejected);
            MEMORY_BASIC_INFORMATION m{};Need(VirtualQuery(body,&m,sizeof(m))&&m.Type==MEM_IMAGE&&m.AllocationBase==base,Code::PinRejected);
            std::array<unsigned char,32> hash{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<PUCHAR>(body),size,hash.data(),32)>=0,Code::PinRejected);
            constexpr char hex[]="0123456789abcdef";const auto* expected=steam?pin.steamHash:pin.gogHash;for(unsigned i=0;i<32;++i)Need(expected[2*i]==hex[hash[i]>>4]&&expected[2*i+1]==hex[hash[i]&15],Code::PinRejected);
            if(pin.role==Role::Check||pin.role==Role::Edit||pin.role==Role::Inventory){void* raw=nullptr;const std::string full=std::string("gml_Script_")+pin.name;
                Need(AurieSuccess(engine->GetNamedRoutinePointer(full.c_str(),&raw))&&Memory(raw,sizeof(CScript)),Code::PinRejected);const auto* script=static_cast<const CScript*>(raw);
                Need(SameName(script->m_Name,pin.name)&&Memory(script->m_Functions,sizeof(YYGMLFuncs))&&SameName(script->m_Functions->m_Name,pin.name)
                    &&reinterpret_cast<const void*>(script->m_Functions->m_ScriptFunction)==body,Code::PinRejected);
                if(pin.role==Role::Check)check=script->m_Functions->m_ScriptFunction;else if(pin.role==Role::Edit)edit=script->m_Functions->m_ScriptFunction;else inventory=script->m_Functions->m_ScriptFunction;
            }else if(pin.role==Role::Greater)greater=reinterpret_cast<Compare>(const_cast<unsigned char*>(body));
            else if(pin.role==Role::LessEqual)lessEqual=reinterpret_cast<Compare>(const_cast<unsigned char*>(body));
            else if(pin.role==Role::Multiply)multiply=reinterpret_cast<Multiply>(const_cast<unsigned char*>(body));
            else if(pin.role==Role::Subtract)subtract=reinterpret_cast<Subtract>(const_cast<unsigned char*>(body));
        }Need(check&&edit&&inventory&&greater&&lessEqual&&multiply&&subtract,Code::PinRejected);
    }
    void Identity(CInstance* actual,YYObjectBase* owned,std::int64_t expected,const GenerationIdentity& identity){
        Need(thread&&GetCurrentThreadId()==thread,Code::WrongThread);Need(engine&&actual&&owned&&expected>=100000&&expected<=INT32_MAX&&hostopening::detail::CreationCustody::Valid(identity),Code::WrongBinding);
        if(bound)Need(actual==controller&&owned==global&&expected==id&&identity==key,Code::WrongBinding);
        auto* base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));Need(Memory(actual,0x80)&&*reinterpret_cast<void* const*>(actual)==base+(steam?0x2be3c50:0x2bab510),Code::WrongBinding);
        CInstance* observed=nullptr;Need(AurieSuccess(engine->GetGlobalInstance(&observed))&&reinterpret_cast<void*>(observed)==owned,Code::WrongBinding);
        for(const auto offset:{steam?0x359e980u:0x355a900u,steam?0x359e870u:0x355a7f0u}){void* value=nullptr;Need(Memory(base+offset,8));std::memcpy(&value,base+offset,8);Need(value==owned,Code::WrongBinding);}
        RValue observedId,type;Need(AurieSuccess(engine->GetBuiltin("id",actual,NULL_INDEX,observedId))&&observedId.ToInt64()==expected&&AurieSuccess(engine->GetBuiltin("object_index",actual,NULL_INDEX,type)),Code::WrongBinding);
        controller=actual;global=owned;id=expected;const auto object=Call("asset_get_index",{RValue("o_control")});Need(type.ToInt64()==object.ToInt64()&&Call("instance_number",{object}).ToDouble()==1
            &&Call("instance_find",{object,RValue(0.0)}).ToInt64()==id,Code::WrongBinding);
        Need(Real(Member("onlyload"))<0&&Real(Global("startmode"))==0&&Real(Member("startgame2"))==0&&Real(Member("newday"))==0,Code::WrongBinding);
        for(const auto* marker:{"__stonksmp_full_create_started","__stonksmp_full_create_returned"})Need(Real(Member(marker))==1,Code::WrongBinding);
    }
    void Calendar(const HostDay& d){Need(ValidDay(d),Code::InvalidInput);const auto date=Member("mydatetime");Need(Real(date)==d.nativeDate&&Real(Global("mydata"))==d.nativeDate,Code::WrongBinding);
        Need(Call("date_get_year",{date}).ToInt64()==d.year&&Call("date_get_month",{date}).ToInt64()==d.month&&Call("date_get_day",{date}).ToInt64()==d.day,Code::WrongBinding);}
    struct Snapshot {State state;std::vector<RValue> rows;};
    Snapshot Read(Result& out){Snapshot snapshot;auto& state=snapshot.state;out.fieldName="money";state.cash=Real(Global("money"));out.fieldName="dolg";state.debt=Real(Global("dolg"));
        auto cars=Global("cars");Need(cars.m_Kind==VALUE_REF);Need(Truth(Call("ds_exists",{cars,RValue(1.0)})));const auto count=Call("ds_list_size",{cars}).ToDouble();Need(std::isfinite(count)&&count>=0&&count<=MaxCars&&std::floor(count)==count);
        state.protectiveItem=Truth(Script(inventory,{RValue(33.0)}));
        for(unsigned i=0;i<static_cast<unsigned>(count);++i){out.rowIndex=i;out.fieldName="cars";Car car;car.serialized=Text(Call("ds_list_find_value",{cars,RValue(static_cast<double>(i))}));
            auto row=Script(check,{RValue(static_cast<double>(i))});++out.checkCalls;Need(Size(row,CarFields)==CarFields);
            for(unsigned f=0;f<CarFields;++f)car.fields[f]=Text(At(row,f));out.fieldName="condition";car.condition=Real(Call("real",{At(row,ConditionField)}));Need(car.condition>=0&&car.condition<=1);
            out.fieldName="wear_eligible";const auto eligibility=Real(Call("real",{At(row,EligibleField)}));Need(eligibility==0||eligibility==1);car.eligible=eligibility==1;
            snapshot.rows.push_back(std::move(row));state.cars.push_back(std::move(car));
        }return snapshot;
    }
    void PublishCache(const Snapshot& snapshot,Result& out){out.stage="car_day_initial_row_cache";const auto count=snapshot.rows.size();
        // Exact current supported shape. Native leaves stale extra cache rows
        // after deletions; that larger-cache case is not silently truncated.
        if(Truth(Call("variable_instance_exists",{RValue(id),RValue("mycar")}))){auto prior=Member("mycar");if(prior.m_Kind!=VALUE_UNDEFINED)Need(Size(prior,MaxCars)==count);}
        auto array=Call("array_create",{RValue(static_cast<double>(count))});Need(Size(array,MaxCars)==count);
        for(unsigned i=0;i<count;++i){RValue* item=nullptr;Need(AurieSuccess(engine->GetArrayEntry(array,i,item))&&Memory(item,sizeof(*item)));*item=snapshot.rows[i];}
        out.attempted=true;Call("variable_instance_set",{RValue(id),RValue("mycar"),array});out.cachePublished=true;CheckCache(snapshot);
    }
    void CheckCache(const Snapshot& snapshot){auto cache=Member("mycar");Need(Size(cache,MaxCars)==snapshot.rows.size());for(unsigned i=0;i<snapshot.rows.size();++i){auto row=At(cache,i);Need(Size(row,CarFields)==CarFields);
            for(unsigned f=0;f<CarFields;++f)Need(Text(At(row,f))==snapshot.state.cars[i].fields[f]);}}
    struct Edit {unsigned index=0;RValue value;};
    std::vector<Edit> Plan(const Snapshot& before){std::vector<Edit> plan;RValue modifier(before.state.protectiveItem?0.85:1.0);
        for(unsigned i=0;i<before.rows.size();++i){if(!before.state.cars[i].eligible)continue;auto row=before.rows[i];auto condition=At(row,ConditionField);
            const std::array<bool,5> apply{greater(&condition,0.94),lessEqual(&condition,0.94),lessEqual(&condition,0.8),lessEqual(&condition,0.66),lessEqual(&condition,0.4)};
            constexpr double amount[]{0.0002,0.00027,0.00015,0.00015,0.00015};
            // All five native if-statements use the same initial row. Later
            // matching writes replace, rather than compound, the earlier one.
            for(unsigned f=0;f<apply.size();++f)if(apply[f]){RValue delta,next;Need(multiply(&delta,amount[f],&modifier)==&delta);Need(subtract(&next,&condition,&delta)==&next);const auto number=Real(next);Need(number>=0&&number<=1);plan.push_back({i,std::move(next)});}
        }return plan;
    }
    void Unchanged(const State& before,const State& after){Need(before.cash==after.cash&&before.debt==after.debt&&before.protectiveItem==after.protectiveItem&&before.cars.size()==after.cars.size());}
};
NativeCharacterCarDay::NativeCharacterCarDay(YYTKInterface* engine,bool steam,bool opted):impl_(std::make_unique<Impl>()){impl_->engine=engine;impl_->steam=steam;impl_->opted=opted;}
NativeCharacterCarDay::~NativeCharacterCarDay()=default;
bool NativeCharacterCarDay::BindEngineThread(DWORD thread)noexcept{auto& s=*impl_;if(!s.opted||!s.engine||!thread||GetCurrentThreadId()!=thread||s.running||(s.thread&&s.thread!=thread))return false;s.thread=thread;return true;}
Result NativeCharacterCarDay::Bind(CInstance* actual,YYObjectBase* global,std::int64_t id,const GenerationIdentity& key,const HostDay& baseline)noexcept{
    Result out;auto& s=*impl_;if(!s.opted)return out;if(!s.thread||GetCurrentThreadId()!=s.thread){out.code=Code::WrongThread;return out;}if(s.running){out.code=Code::Busy;return out;}if(s.failed){out.code=Code::Faulted;return out;}if(s.bound){out.code=Code::WrongBinding;return out;}
    s.running=true;struct Exit{bool& active;~Exit(){active=false;}}exit{s.running};
    try{out.stage="car_day_bind_identity";Need(ValidDay(baseline)&&key.world==baseline.world,Code::InvalidInput);s.Identity(actual,global,id,key);s.Calendar(baseline);out.stage="car_day_bind_pins";s.Qualify(out);
        out.stage="car_day_bind_state";auto before=s.Read(out);out.before=before.state;out.beforeCaptured=true;s.PublishCache(before,out);auto after=s.Read(out);out.after=after.state;out.afterCaptured=true;s.Unchanged(out.before,out.after);
        for(unsigned i=0;i<out.before.cars.size();++i)Need(out.before.cars[i].serialized==out.after.cars[i].serialized);s.Identity(actual,global,id,key);s.Calendar(baseline);
        s.key=key;s.last=baseline;s.bound=true;out.code=Code::Bound;out.stage="car_day_bound_zero_wear_cache_only";
    }catch(const Failure& failure){out.code=failure.code;if(out.attempted)s.failed=true;}catch(...){out.code=Code::NativeFailure;if(out.attempted)s.failed=true;}return out;
}
Result NativeCharacterCarDay::RunNextDay(CInstance* actual,YYObjectBase* global,std::int64_t id,const DayToken& token)noexcept{
    Result out;auto& s=*impl_;if(!s.opted)return out;if(!s.thread||GetCurrentThreadId()!=s.thread){out.code=Code::WrongThread;return out;}if(s.running){out.code=Code::Busy;return out;}if(s.failed){out.code=Code::Faulted;return out;}if(!s.bound){out.code=Code::WrongBinding;return out;}
    s.running=true;struct Exit{bool& active;~Exit(){active=false;}}exit{s.running};
    try{out.stage="car_day_identity";s.Identity(actual,global,id,token.owner);Need(ValidDay(token.previous)&&ValidDay(token.current)&&token.owner.world==token.previous.world&&token.current.world==token.previous.world,Code::InvalidInput);s.Calendar(token.current);
        if(s.completed&&token==*s.completed){out.code=Code::Duplicate;out.stage="car_day_duplicate_no_edits";return out;}
        out.stage="car_day_order";Need(token.previous==s.last&&token.current.sequence==token.previous.sequence+1&&token.current.economicRevision>token.previous.economicRevision&&token.current.unixDay==token.previous.unixDay+1,Code::OutOfOrder);
        out.stage="car_day_pins";s.Qualify(out);out.stage="car_day_before_state";auto before=s.Read(out);out.before=before.state;out.beforeCaptured=true;
        out.stage="car_day_plan";auto plan=s.Plan(before);std::vector<double> expected;for(const auto& car:out.before.cars)expected.push_back(car.condition);
        for(const auto& edit:plan){auto formatted=s.Call("string_format",{edit.value,RValue(50.0),RValue(10.0)});expected[edit.index]=Real(s.Call("real",{formatted}));}
        s.PublishCache(before,out);out.stage="car_day_original_edits";for(auto& edit:plan){out.rowIndex=edit.index;out.attempted=true;++out.editCalls;auto result=s.Script(s.edit,{RValue(static_cast<double>(edit.index)),RValue(8.0),edit.value});Need(result.m_Kind==VALUE_UNDEFINED,Code::NativeFailure);}out.returned=true;
        out.stage="car_day_readback";auto after=s.Read(out);out.after=after.state;out.afterCaptured=true;s.Unchanged(out.before,out.after);s.CheckCache(before);
        for(unsigned i=0;i<out.before.cars.size();++i){Need(out.after.cars[i].condition==expected[i]);for(unsigned f=0;f<CarFields;++f)if(f!=ConditionField)Need(out.before.cars[i].fields[f]==out.after.cars[i].fields[f]);
            if(!out.before.cars[i].eligible)Need(out.before.cars[i].serialized==out.after.cars[i].serialized);}
        s.Identity(actual,global,id,token.owner);s.Calendar(token.current);s.last=token.current;s.completed=token;out.code=Code::PartialApplied;out.stage="car_day_condition_wear_only";
    }catch(const Failure& failure){out.code=failure.code;if(out.attempted)s.failed=true;}catch(...){out.code=Code::NativeFailure;if(out.attempted)s.failed=true;}return out;
}
bool NativeCharacterCarDay::CanShutdown()const noexcept{return !impl_->running;}
const char* Name(Code code)noexcept{switch(code){
#define C(n) case Code::n:return #n
 C(Disabled);C(Bound);C(PartialApplied);C(Duplicate);C(WrongThread);C(WrongBinding);C(OutOfOrder);C(InvalidInput);C(UnsupportedShape);C(Busy);C(PinRejected);C(NativeFailure);C(Faulted);
#undef C
 }return "NativeFailure";}
}
