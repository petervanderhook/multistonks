#pragma once
#include "actor-inventory-schema.hpp"
#include "host-opening.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <string>
#include <vector>

namespace stonks::actorinventory {
namespace detail {
inline bool Predicate(const YYTK::RValue& v){
    using namespace YYTK;
    switch(v.m_Kind){
    case VALUE_REAL:if(v.m_Real==0||v.m_Real==1)return v.m_Real==1;break;
    case VALUE_INT32:if(v.m_i32==0||v.m_i32==1)return v.m_i32==1;break;
    case VALUE_INT64:if(v.m_i64==0||v.m_i64==1)return v.m_i64==1;break;
    case VALUE_BOOL:{const auto n=v.ToDouble();if(n==0||n==1)return n==1;break;}
    default:break;
    }throw 1;
}
inline bool Numeric(const YYTK::RValue& v){using namespace YYTK;
    return v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64;}
inline bool HandleKind(const YYTK::RValue& v){using namespace YYTK;
    switch(v.m_Kind){
    case VALUE_REF:return true; // opaque native reference; never converted/copied as DATA
    case VALUE_REAL:return std::isfinite(v.m_Real)&&v.m_Real>=0&&v.m_Real<=static_cast<double>(hostopening::MaxExactId)&&std::floor(v.m_Real)==v.m_Real;
    case VALUE_INT32:return v.m_i32>=0;
    case VALUE_INT64:return v.m_i64>=0&&static_cast<std::uint64_t>(v.m_i64)<=hostopening::MaxExactId;
    default:return false;
    }
}
inline bool SameHandle(const YYTK::RValue& a,const YYTK::RValue& b){using namespace YYTK;
    if(a.m_Kind!=b.m_Kind)return false;
    switch(a.m_Kind){
    case VALUE_REAL:return std::bit_cast<std::uint64_t>(a.m_Real)==std::bit_cast<std::uint64_t>(b.m_Real);
    case VALUE_INT32:return a.m_i32==b.m_i32;
    case VALUE_INT64:case VALUE_REF:return a.m_i64==b.m_i64;
    default:return false;
    }
}
inline std::size_t Size(const YYTK::RValue& v){using namespace YYTK;
    switch(v.m_Kind){
    case VALUE_REAL:if(std::isfinite(v.m_Real)&&v.m_Real>=0&&v.m_Real<=MaxObservedEntries&&std::floor(v.m_Real)==v.m_Real)return static_cast<std::size_t>(v.m_Real);break;
    case VALUE_INT32:if(v.m_i32>=0&&static_cast<std::size_t>(v.m_i32)<=MaxObservedEntries)return static_cast<std::size_t>(v.m_i32);break;
    case VALUE_INT64:if(v.m_i64>=0&&static_cast<std::uint64_t>(v.m_i64)<=MaxObservedEntries)return static_cast<std::size_t>(v.m_i64);break;
    default:break;
    }throw 1;
}
// Canonical typed DATA key token only. It never normalizes numeric/string keys,
// serializes native handles, or claims catalog/asset identity. A token orders
// observation rows deterministically and detects duplicate returned keys.
inline std::string KeyToken(const hostopening::Value& v){
    std::string s;auto number=[&](unsigned char tag,std::uint64_t n,unsigned width){s.push_back(static_cast<char>(tag));
        for(unsigned i=0;i<width;++i)s.push_back(static_cast<char>((n>>(i*8))&255));};
    if(auto i32=std::get_if<std::int32_t>(&v.data))number(1,static_cast<std::uint32_t>(*i32),4);
    else if(auto i64=std::get_if<std::int64_t>(&v.data))number(2,static_cast<std::uint64_t>(*i64),8);
    else if(auto real=std::get_if<double>(&v.data)){if(!std::isfinite(*real))throw 1;number(3,std::bit_cast<std::uint64_t>(*real),8);}
    else if(auto text=std::get_if<std::string>(&v.data)){if(text->size()>hostopening::MaxStringBytes)throw 1;s.push_back(4);s+=*text;}
    else throw 1;return s;
}
inline bool ByteLess(const std::string& a,const std::string& b){return std::lexicographical_compare(a.begin(),a.end(),b.begin(),b.end(),
    [](unsigned char x,unsigned char y){return x<y;});}
}

// Integrated only into the Partial after-callback capture. Caller must have the verified original profile and
// owned whole-after-callback capture lease on this engine thread, outside all
// inventory/load/native action callbacks. Reader is the existing AGGREGATE
// Reader: Size/Element use its bounded engine API; Read consumes its SAME node,
// string-byte and depth budgets. No hidden independent data-copy budget exists.
// Only fixed read builtins are used. No native script, mutator, catalog read,
// serialized map parse, missing-key default, truncation or retry is performed.
template<class Reader>
hostopening::Value Observe(YYTK::YYTKInterface& engine,Reader& reader,std::string& stage,std::uint32_t engineThread){
    using namespace YYTK;using hostopening::Value;
    static_assert(MaxObservedEntries<=hostopening::MaxContainerItems);
    stage="inventory_observation_thread";if(!engineThread||GetCurrentThreadId()!=engineThread)throw 1;
    Value::Array entries,unavailable;
    const char* name=Fields[0].name.data();
    stage="inventory_observation_exists";const auto present=detail::Predicate(engine.CallBuiltin("variable_global_exists",{RValue(name)}));
    RValue map;if(present){stage="inventory_observation_get";map=engine.CallBuiltin("variable_global_get",{RValue(name)});}
    if(!present||map.m_Kind==VALUE_UNDEFINED){stage="inventory_observation_unavailable_name";unavailable.push_back(reader.Read(RValue(name),3));}
    else{
        stage="inventory_observation_handle_kind";if(!detail::HandleKind(map))throw 1;
        stage="inventory_observation_map_exists";if(!detail::Predicate(engine.CallBuiltin("ds_exists",{map,RValue(static_cast<double>(NativeDsMapType))})))throw 1;
        stage="inventory_observation_size_before";const auto count=detail::Size(engine.CallBuiltin("ds_map_size",{map}));
        stage="inventory_observation_keys";auto keys=engine.CallBuiltin("ds_map_keys_to_array",{map}); // EXACTLY one argument
        stage="inventory_observation_keys_array";if(keys.m_Kind!=VALUE_ARRAY)throw 1;
        stage="inventory_observation_key_count";if(reader.Size(keys)!=count)throw 1;
        std::vector<std::pair<std::string,Value>> ordered;ordered.reserve(count);
        for(std::size_t i=0;i<count;++i){
            stage="inventory_observation_key";auto key=reader.Element(keys,i);
            const auto keyContext=std::string(" kind=")+std::to_string(static_cast<unsigned>(key.m_Kind));
            stage="inventory_observation_key_kind"+keyContext;
            if(key.m_Kind!=VALUE_STRING&&!detail::Numeric(key))throw 1;
            if(key.m_Kind==VALUE_REAL&&!std::isfinite(key.m_Real))throw 1;
            stage="inventory_observation_key_membership";if(!detail::Predicate(engine.CallBuiltin("ds_map_exists",{map,key})))throw 1;
            stage="inventory_observation_count";auto value=engine.CallBuiltin("ds_map_find_value",{map,key});
            const auto valueContext=std::string(" kind=")+std::to_string(static_cast<unsigned>(value.m_Kind));
            stage="inventory_observation_count_kind"+valueContext;if(!detail::Numeric(value))throw 1;
            stage="inventory_observation_count_nonfinite"+valueContext;if(value.m_Kind==VALUE_REAL&&!std::isfinite(value.m_Real))throw 1;
            stage="inventory_observation_key_data_copy"+keyContext;auto dataKey=reader.Read(key,5);auto token=detail::KeyToken(dataKey);
            stage="inventory_observation_count_data_copy"+valueContext;auto dataValue=reader.Read(value,5);
            Value row;row.data=Value::Object{{"key",std::move(dataKey)},{"count",std::move(dataValue)}};ordered.emplace_back(std::move(token),std::move(row));
        }
        stage="inventory_observation_duplicate_keys";std::sort(ordered.begin(),ordered.end(),[](const auto& a,const auto& b){return detail::ByteLess(a.first,b.first);});
        for(std::size_t i=0;i<ordered.size();++i){if(i&&ordered[i-1].first==ordered[i].first)throw 1;entries.push_back(std::move(ordered[i].second));}
        stage="inventory_observation_exists_after";if(!detail::Predicate(engine.CallBuiltin("variable_global_exists",{RValue(name)})))throw 1;
        stage="inventory_observation_handle_after";auto after=engine.CallBuiltin("variable_global_get",{RValue(name)});
        if(!detail::HandleKind(after)||!detail::SameHandle(map,after))throw 1;
        stage="inventory_observation_map_exists_after";if(!detail::Predicate(engine.CallBuiltin("ds_exists",{after,RValue(static_cast<double>(NativeDsMapType))})))throw 1;
        stage="inventory_observation_size_after";if(detail::Size(engine.CallBuiltin("ds_map_size",{after}))!=count)throw 1;
    }
    Value::Object observation;
    observation.emplace_back("schema",Value{static_cast<std::int32_t>(ObservationSchema)});
    observation.emplace_back("coverage",Value{std::string("Partial")});
    observation.emplace_back("boundary",Value{std::string("after_callbacks_before_native_save")});
    observation.emplace_back("complete",Value{false});observation.emplace_back("ready",Value{false});
    observation.emplace_back("stableCatalogIdentityProved",Value{false});
    observation.emplace_back("entries",Value{std::move(entries)});observation.emplace_back("unavailable",Value{std::move(unavailable)});
    return Value{std::move(observation)};
}
}
