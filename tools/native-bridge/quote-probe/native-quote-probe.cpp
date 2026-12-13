#include "native-quote-probe.hpp"
#include "chart-resource-graph.hpp"
#include "history-digest.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

namespace stonks::quoteprobe {
using namespace YYTK;
using namespace Aurie;
namespace {
struct ProbeFailure { const char* reason; }; // internal fixed literals only
constexpr std::array requiredBuiltins {
    "variable_global_exists", "variable_global_get", "variable_instance_exists",
    "variable_instance_get", "asset_get_index", "instance_find", "instance_exists",
    "is_struct", "variable_struct_get_names", "variable_struct_get", "ds_exists",
    "ds_list_size", "ds_list_find_value", "ds_map_size", "ds_map_find_first",
    "ds_map_find_next", "ds_map_find_value", "ds_map_is_map", "ds_map_is_list", "string"
};
bool Executable(void* address) {
    MEMORY_BASIC_INFORMATION page{};
    if (!address || !VirtualQuery(address, &page, sizeof(page)) || page.State != MEM_COMMIT
        || (page.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    const auto access = page.Protect & 255;
    return access == PAGE_EXECUTE || access == PAGE_EXECUTE_READ
        || access == PAGE_EXECUTE_READWRITE || access == PAGE_EXECUTE_WRITECOPY;
}
bool Readable(const void* address,std::size_t bytes){
    const auto start=reinterpret_cast<std::uintptr_t>(address);if(!start||bytes>std::numeric_limits<std::uintptr_t>::max()-start)return false;
    auto cursor=start;const auto end=start+bytes;
    while(cursor<end){MEMORY_BASIC_INFORMATION page{};if(!VirtualQuery(reinterpret_cast<const void*>(cursor),&page,sizeof(page))||page.State!=MEM_COMMIT||(page.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
        const auto next=reinterpret_cast<std::uintptr_t>(page.BaseAddress)+page.RegionSize;if(next<=cursor)return false;cursor=std::min(next,end);}
    return true;
}
bool NativeName(const char* value,const char* full,const char* shortName){
    for(const auto* name:{full,shortName}){const auto size=std::strlen(name);if(Readable(value,size+1)&&value[size]==0&&std::memcmp(value,name,size)==0)return true;}return false;
}
std::uint32_t ResolveRegularFill(YYTKInterface* engine){
    void* raw=nullptr;if(!AurieSuccess(engine->GetNamedRoutinePointer("gml_Script_player_fill_price",&raw))||!Readable(raw,sizeof(CScript)))throw ProbeFailure{"quote_script_missing"};
    const auto* script=static_cast<CScript*>(raw);
    if(!NativeName(script->m_Name,"gml_Script_player_fill_price","player_fill_price")||!Readable(script->m_Functions,sizeof(YYGMLFuncs))
        ||!NativeName(script->m_Functions->m_Name,"gml_Script_player_fill_price","player_fill_price"))throw ProbeFailure{"quote_script_identity"};
    const auto base=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));const auto address=reinterpret_cast<std::uintptr_t>(script->m_Functions->m_ScriptFunction);
    if(address!=base+0x19ca8b0&&address!=base+0x19ca530)throw ProbeFailure{"quote_script_pin"};
    MEMORY_BASIC_INFORMATION page{};const auto* function=reinterpret_cast<const unsigned char*>(address);
    constexpr std::array<unsigned char,16> prologue{0x48,0x89,0x54,0x24,0x10,0x48,0x89,0x4c,0x24,0x08,0x55,0x53,0x56,0x57,0x41,0x54};
    if(!Executable(reinterpret_cast<void*>(address))||!VirtualQuery(function,&page,sizeof(page))||reinterpret_cast<std::uintptr_t>(page.AllocationBase)!=base
        ||!Readable(function,prologue.size())||std::memcmp(function,prologue.data(),prologue.size()))throw ProbeFailure{"quote_native_entry_changed"};
    return static_cast<std::uint32_t>(address-base);
}
constexpr std::size_t Capacity = 30, MaxArray = 4096, MaxList = 2048;
constexpr std::size_t MaxNodes = 65536, MaxBytes = 8 * 1024 * 1024;
constexpr double MaxExact = 9007199254740991.0;
// ds_type_list=2 is verified in the pinned GOG add_log ds_exists argument,
// native RValue constant VA14345f9b0. No other DS kind is traversed here.
constexpr double ListType = 2;
// chart_series_length validates its series map using VA143458c50 == 1.
constexpr double MapType = 1;

bool Number(const RValue& v) {
    return v.m_Kind == VALUE_REAL || v.m_Kind == VALUE_INT32
        || v.m_Kind == VALUE_INT64 || v.m_Kind == VALUE_BOOL;
}
double Finite(const RValue& v) {
    if (!Number(v) || !std::isfinite(v.ToDouble())) throw ProbeFailure{"number"};
    return v.ToDouble();
}
double StrictFinite(const RValue& value){
    if(value.m_Kind!=VALUE_REAL&&value.m_Kind!=VALUE_INT32&&value.m_Kind!=VALUE_INT64)throw ProbeFailure{"strict_numeric_kind"};
    const auto number=value.ToDouble();if(!std::isfinite(number))throw ProbeFailure{"strict_numeric_nonfinite"};return number;
}
bool Exists(YYTKInterface* engine, const char* name) {
    return engine->CallBuiltin("variable_global_exists", {RValue(name)}).ToBoolean();
}
RValue Global(YYTKInterface* engine, const char* name) {
    if (!Exists(engine, name)) throw ProbeFailure{"missing_global"};
    return engine->CallBuiltin("variable_global_get", {RValue(name)});
}
bool MemberExists(YYTKInterface* engine, const RValue& instance, const char* name) {
    return engine->CallBuiltin("variable_instance_exists", {instance, RValue(name)}).ToBoolean();
}
RValue Member(YYTKInterface* engine, const RValue& instance, const char* name) {
    if (!MemberExists(engine, instance, name)) throw ProbeFailure{"missing_member"};
    return engine->CallBuiltin("variable_instance_get", {instance, RValue(name)});
}
std::size_t ArraySize(YYTKInterface* engine, RValue& value) {
    std::size_t size = 0;
    if (value.m_Kind != VALUE_ARRAY || !AurieSuccess(engine->GetArraySize(value, size))
        || size > MaxArray) throw ProbeFailure{"array_shape"};
    return size;
}
RValue Entry(YYTKInterface* engine, RValue& value, std::size_t index) {
    RValue* entry = nullptr;
    if (!AurieSuccess(engine->GetArrayEntry(value, index, entry)) || !entry)
        throw ProbeFailure{"array_entry"};
    return *entry;
}
int InstanceNumber(const RValue& value) {
    if (value.m_Kind == VALUE_REF) {
        const auto id = value.ToInt64(); // trusted runner id result only
        if (id >= 0 && id <= std::numeric_limits<int>::max()) return static_cast<int>(id);
    } else if (Number(value)) {
        const auto id = Finite(value);
        if (id >= 0 && id <= std::numeric_limits<int>::max() && std::floor(id) == id)
            return static_cast<int>(id);
    }
    throw ProbeFailure{"controller_id"};
}
RValue Controller(YYTKInterface* engine) {
    if (Finite(Global(engine, "stonks_mp_native_world_ready")) != 1)
        throw ProbeFailure{"world_not_ready"};
    const auto asset = engine->CallBuiltin("asset_get_index", {RValue("o_control")});
    const auto found = engine->CallBuiltin("instance_find", {asset, RValue(0)});
    if (!engine->CallBuiltin("instance_exists", {found}).ToBoolean()
        || Finite(Member(engine, found, "onlyload")) >= 0)
        throw ProbeFailure{"controller_not_ready"};
    return found;
}

// Owned byte snapshots, not shallow RValue/DS-handle copies. Nothing here is
// logged, persisted, transmitted, restored, or exposed through the public API.
struct Snapshot {
    std::vector<unsigned char> bytes;
    std::vector<std::pair<std::size_t, const char*>> fields;
    int* unsupportedKind = nullptr;
    std::array<std::size_t, 5>* graphStats = nullptr;
    detail::ResourceGraph resources{MaxNodes};
    std::size_t nodes = 0;
    std::size_t maps = 0, lists = 0, aliases = 0;
    void Progress(unsigned depth) {
        if (!graphStats) return;
        auto& stats = *graphStats;
        stats[0] = std::max(stats[0], nodes);
        stats[1] = std::max(stats[1], static_cast<std::size_t>(depth));
        stats[2] = std::max(stats[2], maps);
        stats[3] = std::max(stats[3], lists);
        stats[4] = std::max(stats[4], aliases);
    }
    detail::ChartKind ReferenceKind(YYTKInterface* engine, const RValue& value) {
        if (value.m_Kind != VALUE_REF) throw ProbeFailure{"chart_reference_kind"};
        const auto formatted = engine->CallBuiltin("string", {value});
        if (formatted.m_Kind != VALUE_STRING) throw ProbeFailure{"chart_reference_format"};
        const auto text = formatted.ToString();
        const auto kind = detail::ClassifyReferenceText(text);
        if (!kind) {
            if (unsupportedKind) *unsupportedKind = static_cast<int>(value.m_Kind);
            throw ProbeFailure{"chart_reference_type_unsupported"};
        }
        return *kind;
    }
    bool VisitResource(const RValue& value, detail::ChartKind kind, unsigned depth) {
        std::uint64_t identity = 0;
        if (value.m_Kind == VALUE_REF || value.m_Kind == VALUE_INT64)
            identity = static_cast<std::uint64_t>(value.m_i64);
        else if (value.m_Kind == VALUE_INT32) identity = static_cast<std::uint32_t>(value.m_i32);
        else identity = std::bit_cast<std::uint64_t>(value.m_Real);
        const auto visit = resources.Observe({kind, static_cast<std::uint32_t>(value.m_Kind), identity});
        if (!visit) throw ProbeFailure{"chart_resource_node_bound"};
        Pod(visit->id); Pod(visit->fresh);
        if (!visit->fresh) ++aliases;
        else if (kind == detail::ChartKind::Map) ++maps;
        else ++lists;
        Progress(depth);
        return visit->fresh;
    }
    void Raw(const void* data, std::size_t size) {
        if (size > MaxBytes || bytes.size() > MaxBytes - size)
            throw ProbeFailure{"snapshot_bound"};
        const auto* p = static_cast<const unsigned char*>(data);
        bytes.insert(bytes.end(), p, p + size);
    }
    template<class T> void Pod(const T& value) { Raw(&value, sizeof(value)); }
    void Label(const char* text) {
        fields.emplace_back(bytes.size(), text); // fixed source-code labels only
        const auto length = std::strlen(text); Pod(length); Raw(text, length);
    }
    const char* Difference(const Snapshot& other) const {
        if (fields.size() != other.fields.size()) return "boundary_shape";
        for (std::size_t i = 0; i < fields.size(); ++i) {
            if (std::strcmp(fields[i].second, other.fields[i].second)) return "boundary_shape";
            const auto begin = fields[i].first, there = other.fields[i].first;
            const auto end = i + 1 < fields.size() ? fields[i + 1].first : bytes.size();
            const auto otherEnd = i + 1 < fields.size() ? other.fields[i + 1].first : other.bytes.size();
            if (end - begin != otherEnd - there
                || !std::equal(bytes.begin() + begin, bytes.begin() + end, other.bytes.begin() + there))
                return fields[i].second;
        }
        return nullptr;
    }
    void ResourceIdentity(YYTKInterface* engine, const RValue& value, double type) {
        if (value.m_Kind == VALUE_REF) {
            const auto kind = ReferenceKind(engine, value);
            if (static_cast<double>(kind) != type) throw ProbeFailure{"chart_resource_kind_mismatch"};
            const auto id = value.ToInt64(); // trusted DS resource result only
            if (id < 0 || id > std::numeric_limits<int>::max())
                throw ProbeFailure{"typed_DS_resource_bound"};
            Pod(value.m_Kind); Pod(value.m_i64);
        } else {
            const auto id = Finite(value);
            if (id < 0 || id > std::numeric_limits<int>::max() || std::floor(id) != id)
                throw ProbeFailure{"DS_resource_bound"};
            Pod(value.m_Kind);
            if (value.m_Kind == VALUE_INT64) Pod(value.m_i64);
            else if (value.m_Kind == VALUE_INT32) Pod(value.m_i32);
            else Pod(std::bit_cast<std::uint64_t>(value.m_Real));
        }
        if (!engine->CallBuiltin("ds_exists", {value, RValue(type)}).ToBoolean())
            throw ProbeFailure{"DS_resource_absent"};
        Pod(type);
    }
    void ChartList(YYTKInterface* engine, const RValue& handle, unsigned depth) {
        if (++nodes > MaxNodes) throw ProbeFailure{"snapshot_node_bound"};
        Progress(depth);
        ResourceIdentity(engine, handle, ListType);
        if (!VisitResource(handle, detail::ChartKind::List, depth)) return;
        if (depth > 8) throw ProbeFailure{"chart_list_depth_bound"};
        const auto count = Finite(engine->CallBuiltin("ds_list_size", {handle}));
        if (count < 0 || count > MaxList || std::floor(count) != count)
            throw ProbeFailure{"chart_list_bound"};
        const auto size = static_cast<std::size_t>(count); Pod(size);
        for (std::size_t i = 0; i < size; ++i)
            Value(engine, engine->CallBuiltin("ds_list_find_value", {handle, RValue(static_cast<double>(i))}),
                depth + 1, true);
    }
    void ChartMap(YYTKInterface* engine, const RValue& handle, unsigned depth) {
        if (++nodes > MaxNodes) throw ProbeFailure{"snapshot_node_bound"};
        Progress(depth);
        ResourceIdentity(engine, handle, MapType);
        if (!VisitResource(handle, detail::ChartKind::Map, depth)) return;
        if (depth > 8) throw ProbeFailure{"chart_map_depth_bound"};
        const auto count = Finite(engine->CallBuiltin("ds_map_size", {handle}));
        if (count < 0 || count > 256 || std::floor(count) != count)
            throw ProbeFailure{"chart_map_bound"};
        const auto size = static_cast<std::size_t>(count);
        std::vector<std::string> keys; keys.reserve(size);
        if (size) {
            auto key = engine->CallBuiltin("ds_map_find_first", {handle});
            for (std::size_t i = 0; i < size; ++i) {
                if (key.m_Kind != VALUE_STRING) throw ProbeFailure{"chart_map_key_type"};
                auto text = key.ToString();
                if (text.size() > 256 || text.find('\0') != std::string::npos)
                    throw ProbeFailure{"chart_map_key_bound"};
                keys.push_back(std::move(text));
                if (i + 1 < size) key = engine->CallBuiltin("ds_map_find_next", {handle, key});
            }
        }
        std::sort(keys.begin(), keys.end());
        if (std::adjacent_find(keys.begin(), keys.end()) != keys.end())
            throw ProbeFailure{"duplicate_chart_map_key"};
        Pod(size);
        for (const auto& text : keys) {
            const RValue key(text.c_str());
            const auto length = text.size(); Pod(length); Raw(text.data(), length);
            const auto value = engine->CallBuiltin("ds_map_find_value", {handle, key});
            const bool map = engine->CallBuiltin("ds_map_is_map", {handle, key}).ToBoolean();
            const bool list = engine->CallBuiltin("ds_map_is_list", {handle, key}).ToBoolean();
            Pod(map); Pod(list);
            if (map && list) throw ProbeFailure{"inconsistent_chart_resource_marker"};
            if (map) ChartMap(engine, value, depth + 1);
            else if (list) ChartList(engine, value, depth + 1);
            else Value(engine, value, depth + 1, true);
        }
    }
    void Value(YYTKInterface* engine, RValue value, unsigned depth = 0, bool chartResources = false) {
        if (++nodes > MaxNodes) throw ProbeFailure{"snapshot_node_bound"};
        Progress(depth);
        // A DS back-reference must be checked before rejecting recursive depth.
        // A newly encountered resource still obeys the same depth8 limit.
        if (depth > 8 && !(chartResources && value.m_Kind == VALUE_REF))
            throw ProbeFailure{"snapshot_depth_bound"};
        Pod(value.m_Kind);
        switch (value.m_Kind) {
        case VALUE_REAL: case VALUE_BOOL: Pod(std::bit_cast<std::uint64_t>(value.m_Real)); break;
        case VALUE_INT32: Pod(value.m_i32); break;
        case VALUE_INT64: Pod(value.m_i64); break;
        case VALUE_UNDEFINED: case VALUE_UNSET: break;
        case VALUE_STRING: {
            const auto text = value.ToString();
            if (text.size() > 8192) throw ProbeFailure{"string_bound"};
            const auto length = text.size(); Pod(length); Raw(text.data(), length); break;
        }
        case VALUE_ARRAY: {
            const auto size = ArraySize(engine, value); Pod(size);
            for (std::size_t i = 0; i < size; ++i)
                Value(engine, Entry(engine, value, i), depth + 1, chartResources);
            break;
        }
        case VALUE_REF:
            // ONLY controller.sMarketing's mapped chart subtree. Series are
            // ds_map_create results, with DS-list resources behind the map.
            // Read only native DS APIs; never decode/dereference its payload.
            // Numeric values are resources only when native map markers say so.
            if (chartResources) {
                const auto kind = ReferenceKind(engine, value);
                if (kind == detail::ChartKind::Map) ChartMap(engine, value, depth);
                else ChartList(engine, value, depth);
                break;
            }
            if (unsupportedKind) *unsupportedKind = static_cast<int>(value.m_Kind);
            throw ProbeFailure{"unsupported_typed_reference"};
        case VALUE_OBJECT: {
            // Use only runner reflection on an already-owned engine value.
            // Never inspect object/instance layout or invoke methods/getters.
            if (!engine->CallBuiltin("is_struct", {value}).ToBoolean()) {
                if (unsupportedKind) *unsupportedKind = static_cast<int>(value.m_Kind);
                throw ProbeFailure{"not_a_native_struct"};
            }
            auto names = engine->CallBuiltin("variable_struct_get_names", {value});
            const auto count = ArraySize(engine, names);
            if (count > 256) throw ProbeFailure{"struct_key_bound"};
            std::vector<std::string> keys; keys.reserve(count);
            std::size_t keyBytes = 0;
            for (std::size_t i = 0; i < count; ++i) {
                const auto name = Entry(engine, names, i);
                if (name.m_Kind != VALUE_STRING) throw ProbeFailure{"struct_key_type"};
                auto key = name.ToString();
                if (key.size() > 256 || key.find('\0') != std::string::npos
                    || keyBytes > 65536 - key.size()) throw ProbeFailure{"struct_key_size"};
                keyBytes += key.size(); keys.push_back(std::move(key));
            }
            std::sort(keys.begin(), keys.end());
            if (std::adjacent_find(keys.begin(), keys.end()) != keys.end())
                throw ProbeFailure{"duplicate_struct_key"};
            Pod(count);
            for (const auto& key : keys) {
                const auto length = key.size(); Pod(length); Raw(key.data(), length);
                Value(engine, engine->CallBuiltin("variable_struct_get", {value, RValue(key.c_str())}),
                    depth + 1, chartResources);
            }
            break;
        }
        default:
            if (unsupportedKind) *unsupportedKind = static_cast<int>(value.m_Kind);
            throw ProbeFailure{"unsupported_snapshot_type"};
        }
    }
    void Field(YYTKInterface* engine, const char* name, bool required) {
        Label(name); const bool present = Exists(engine, name); Pod(present);
        if (!present) { if (required) throw ProbeFailure{"missing_field"}; return; }
        Value(engine, Global(engine, name));
    }
    void List(YYTKInterface* engine, const char* name, bool required) {
        Label(name); const bool present = Exists(engine, name); Pod(present);
        if (!present) { if (required) throw ProbeFailure{"missing_list"}; return; }
        const auto handle = Global(engine, name);
        const bool typed = handle.m_Kind == VALUE_REF;
        double number = -2;
        if (typed) {
            if (ReferenceKind(engine, handle) != detail::ChartKind::List)
                throw ProbeFailure{"private_list_reference_kind_mismatch"};
            const auto id = handle.ToInt64(); // only known logs/achievement DS-list handles
            if (id < 0 || id > std::numeric_limits<int>::max()) throw ProbeFailure{"typed_list_bound"};
            Pod(handle.m_Kind); Pod(handle.m_i64);
        }
        else {
            number = Finite(handle);
            if (std::floor(number) != number || number < -1 || number > std::numeric_limits<int>::max())
                throw ProbeFailure{"list_handle"};
            Value(engine, handle);
        }
        const bool exists = engine->CallBuiltin("ds_exists", {handle, RValue(ListType)}).ToBoolean();
        Pod(exists);
        if (!exists) { if (required || typed || number != -1) throw ProbeFailure{"invalid_list"}; return; }
        const auto count = Finite(engine->CallBuiltin("ds_list_size", {handle}));
        const bool history=std::strcmp(name,"logs")==0;
        const auto limit=history?detail::HistoryDigest::MaxEntries:MaxList;
        if (count < 0 || count > limit || std::floor(count) != count)
            throw ProbeFailure{"list_size"};
        const auto size = static_cast<std::size_t>(count); Pod(size);
        if(history){
            detail::HistoryDigest digest(size);
            for(std::size_t i=0;i<size;++i){
                Snapshot row;row.unsupportedKind=unsupportedKind;row.graphStats=graphStats;
                row.Value(engine,engine->CallBuiltin("ds_list_find_value",{handle,RValue(static_cast<double>(i))}));
                if(!digest.Add(row.bytes))throw ProbeFailure{"history_snapshot_bound"};
            }
            const auto hashed=digest.Finish();if(!hashed)throw ProbeFailure{"history_snapshot_hash"};
            Raw(hashed->data(),hashed->size());
        }else for (std::size_t i = 0; i < size; ++i)
            Value(engine, engine->CallBuiltin("ds_list_find_value", {handle, RValue(static_cast<double>(i))}));
        if(Finite(engine->CallBuiltin("ds_list_size",{handle}))!=count)throw ProbeFailure{"list_size_changed"};
    }
};

Snapshot Capture(YYTKInterface* engine, int expectedController, const char*& field, int& unsupportedKind,
    std::array<std::size_t, 5>& graphStats) {
    Snapshot snapshot;
    snapshot.unsupportedKind = &unsupportedKind;
    snapshot.graphStats = &graphStats;
    field = "controller";
    const auto control = Controller(engine);
    const auto id = InstanceNumber(Member(engine, control, "id"));
    if (id != expectedController) throw ProbeFailure{"controller_changed"};
    snapshot.Label("controller"); snapshot.Pod(id);
    for (const auto* name : {"mydatetime", "timer", "onlyload", "time_speed", "time_speed_now"}) {
        field = name;
        const auto value = Member(engine, control, name); Finite(value);
        snapshot.Label(name); snapshot.Value(engine, value);
    }
    for (const auto* name : {"changed_filter", "vybr", "ac_vchera", "sMarketing"}) {
        field = name;
        snapshot.Label(name); const bool present = MemberExists(engine, control, name); snapshot.Pod(present);
        if (present) snapshot.Value(engine, Member(engine, control, name), 0,
            std::strcmp(name, "sMarketing") == 0);
    }
    for (const auto* name : {"company_stockprice", "company_number_a", "player_day_price_koef",
        "company_name", "company_liq", "numberofcompany", "money", "rashod", "company_ac",
        "company_ac_average", "company_rashod", "company_pending_shares", "achiev"}) {
        field = name;
        snapshot.Field(engine, name, true);
    }
    for (const auto* name : {"mydata", "myday", "mymonth", "myyear", "myweekday", "vybrano",
        "stop", "stoptime", "windowopen", "totalbankrupt", "dohod", "sobivartist", "money_pribil",
        "money_trata", "dolg", "start_money", "fortune", "kommisia", "short_procent", "short_dolg",
        "company_ac_bought_number", "company_limit_kil_perk", "company_dohod", "company_lastprice",
        "company_pending_own", "company_ac2", "company_short", "company_short_borrowed",
        "company_short_costs", "company_kupleno", "company_checkdays", "company_riznycya",
        "company_fsa_floor", "company_day_sold", "company_day_sold_fca", "fca_points", "prognoz",
        "prognoz_know", "company_hype", "company_hype_effect", "company_oldstockprice",
        "achiv_processing", "achiv_save_dirty", "arcade_points", "stonks_mp_native_world_ready"}) {
        field = name;
        snapshot.Field(engine, name, false);
    }
    field = "logs";
    snapshot.List(engine, "logs", true);
    field = "achiv_queue";
    snapshot.List(engine, "achiv_queue", false);
    field = "room";
    RValue room;
    if (!AurieSuccess(engine->GetBuiltin("room", nullptr, NULL_INDEX, room)))
        throw ProbeFailure{"room"};
    snapshot.Label("room"); snapshot.Pod(room.m_Kind);
    if (room.m_Kind == VALUE_REF) snapshot.Pod(room.m_i64); // exact trusted builtin identity, no pointer lookup
    else snapshot.Value(engine, room);
    return snapshot;
}

struct Company { int slot = -1; double issued = 0; };
Company SelectCompany(YYTKInterface* engine, const char*& field) {
    field = "canonical_arrays";
    auto cap = Global(engine, "company_stockprice"), issued = Global(engine, "company_number_a");
    auto impact = Global(engine, "player_day_price_koef"), names = Global(engine, "company_name");
    auto liquid = Global(engine, "company_liq");
    for (auto* array : {&cap, &issued, &impact, &names, &liquid})
        if (ArraySize(engine, *array) < Capacity) throw ProbeFailure{"capacity"};
    field = "numberofcompany";
    const auto count = Finite(Global(engine, "numberofcompany"));
    if (count < 1 || count > Capacity || std::floor(count) != count)
        throw ProbeFailure{"company_count"};
    Company chosen;
    for (std::size_t i = 0; i < Capacity; ++i) {
        field = "company_stockprice";
        const auto c = Finite(Entry(engine, cap, i));
        if (c < 0 || c > MaxExact) throw ProbeFailure{"unhealthy_capitalization"};
        field = "company_number_a";
        const auto n = Finite(Entry(engine, issued, i));
        if (n < 0 || n > MaxExact || std::floor(n) != n) throw ProbeFailure{"unhealthy_issued"};
        field = "player_day_price_koef";
        const auto k = Finite(Entry(engine, impact, i));
        if (k <= 0)
            throw ProbeFailure{"unhealthy_company_array"};
        if (i >= static_cast<std::size_t>(count)) continue;
        field = "company_liq";
        const auto liq = Finite(Entry(engine, liquid, i));
        field = "company_name";
        const auto name = Entry(engine, names, i);
        if (liq != 1 && name.m_Kind == VALUE_STRING && !name.ToString().empty()) {
            field = "active_company";
            if (c <= 0 || n < 1) throw ProbeFailure{"unhealthy_active_company"};
            if (chosen.slot < 0) chosen = {static_cast<int>(i), n};
        }
    }
    field = "active_company";
    if (chosen.slot < 0) throw ProbeFailure{"no_active_company"};
    // Mandatory actor scalars/array shapes are observed, never borrowed as a
    // guest ledger or written. This is a host-local diagnostic only.
    field = "money";
    if (Finite(Global(engine, "money")) < 0) throw ProbeFailure{"cash"};
    field = "rashod";
    Finite(Global(engine, "rashod"));
    for (const auto* name : {"company_ac", "company_ac_average", "company_rashod", "company_pending_shares"}) {
        field = name;
        auto array = Global(engine, name);
        if (ArraySize(engine, array) < Capacity) throw ProbeFailure{"actor_capacity"};
        for (std::size_t i = 0; i < Capacity; ++i) Finite(Entry(engine, array, i));
    }
    return chosen;
}
double RequestedCompany(YYTKInterface* engine,int slot,std::uint64_t quantity){
    if(slot<0||slot>=static_cast<int>(Capacity)||!quantity||quantity>static_cast<std::uint64_t>(MaxExact))throw ProbeFailure{"regular_quote_bounds"};
    const auto count=StrictFinite(Global(engine,"numberofcompany"));
    if(count<1||count>Capacity||std::floor(count)!=count||slot>=count)throw ProbeFailure{"regular_quote_slot"};
    auto capital=Global(engine,"company_stockprice"),issued=Global(engine,"company_number_a"),impact=Global(engine,"player_day_price_koef");
    auto names=Global(engine,"company_name"),liquid=Global(engine,"company_liq");
    for(auto* array:{&capital,&issued,&impact,&names,&liquid})if(ArraySize(engine,*array)<Capacity)throw ProbeFailure{"regular_quote_array_shape"};
    const auto index=static_cast<std::size_t>(slot);const auto cap=StrictFinite(Entry(engine,capital,index));const auto shares=StrictFinite(Entry(engine,issued,index));
    const auto coefficient=StrictFinite(Entry(engine,impact,index));const auto name=Entry(engine,names,index);const auto inactive=StrictFinite(Entry(engine,liquid,index));
    if(cap<=0||cap>MaxExact||shares<1||shares>MaxExact||std::floor(shares)!=shares||static_cast<double>(quantity)>shares||coefficient<=0
        ||name.m_Kind!=VALUE_STRING||name.ToString().empty()||inactive==1)throw ProbeFailure{"regular_quote_issuer_unavailable"};
    return shares;
}
std::array<unsigned char,32> RegularFingerprint(const Snapshot& snapshot,std::uint32_t pin,int slot,std::uint64_t quantity,RegularSide side,double participation,double commission,double price,RValueType resultKind){
    std::array<unsigned char,32> digest{};BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
    auto good=[](NTSTATUS status){if(status<0)throw ProbeFailure{"quote_fingerprint_unavailable"};};
    try{good(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0));good(BCryptCreateHash(algorithm,&hash,nullptr,0,nullptr,0,0));
        auto add=[&](const void* bytes,std::size_t count){if(count>MaxBytes)throw ProbeFailure{"quote_fingerprint_bound"};good(BCryptHashData(hash,reinterpret_cast<PUCHAR>(const_cast<void*>(bytes)),static_cast<ULONG>(count),0));};
        constexpr char domain[]="STONKS-NATIVE-REGULAR-QUOTE-v1";add(domain,sizeof(domain)-1);add(&pin,sizeof(pin));add(&slot,sizeof(slot));add(&quantity,sizeof(quantity));
        const auto direction=static_cast<unsigned>(side);add(&direction,sizeof(direction));add(&participation,sizeof(participation));add(&commission,sizeof(commission));add(&price,sizeof(price));add(&resultKind,sizeof(resultKind));
        add(snapshot.bytes.data(),snapshot.bytes.size());good(BCryptFinishHash(hash,digest.data(),static_cast<ULONG>(digest.size()),0));
    }catch(...){if(hash)BCryptDestroyHash(hash);if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);throw;}
    BCryptDestroyHash(hash);BCryptCloseAlgorithmProvider(algorithm,0);return digest;
}
}

NativeQuoteProbe::NativeQuoteProbe(YYTKInterface* engine, const std::filesystem::path& directory, Log log)
    : engine_(engine), log_(std::move(log)) {
    std::error_code error;
    allowed_ = engine_ && std::filesystem::is_regular_file(directory / "native-stock-quote-probe.enabled", error)
        && !error;
}
bool NativeQuoteProbe::BindEngineThread(DWORD thread){
    if(!engine_||!thread||GetCurrentThreadId()!=thread||running_||(thread_&&thread_!=thread))return false;thread_=thread;return true;
}
std::optional<std::array<unsigned char,32>> NativeQuoteProbe::ObserveStateFingerprint(){
    if(!engine_||!thread_||GetCurrentThreadId()!=thread_||running_)return {};
    running_=true;struct Leave{bool& value;~Leave(){value=false;}}leave{running_};
    try{
        stage_="state_witness_capture";field_="controller";
        if(StrictFinite(Global(engine_,"stonks_mp_native_world_ready"))!=1)throw ProbeFailure{"world_not_ready"};
        const auto control=Controller(engine_);if(StrictFinite(Member(engine_,control,"onlyload"))>=0)throw ProbeFailure{"controller_not_ready"};
        const auto snapshot=Capture(engine_,InstanceNumber(Member(engine_,control,"id")),field_,unsupportedKind_,graphStats_);
        std::array<unsigned char,32> digest{};
        if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<unsigned char*>(snapshot.bytes.data()),
            static_cast<ULONG>(snapshot.bytes.size()),digest.data(),static_cast<ULONG>(digest.size()))<0)throw ProbeFailure{"state_witness_hash_unavailable"};
        stage_="state_witness_observed";reason_="observed_boundary_passed";return digest;
    }catch(const ProbeFailure& error){reason_=error.reason;}catch(...){reason_="engine_access_failed";}return {};
}
std::optional<RegularQuote> NativeQuoteProbe::ObserveRegularQuote(int slot,std::uint64_t quantity,RegularSide side){
    stage_="regular_quote_guard";field_="none";reason_="regular_quote_guard_rejected";unsupportedKind_=-1;
    if(!engine_||!thread_||GetCurrentThreadId()!=thread_||running_||(side!=RegularSide::Buy&&side!=RegularSide::Sell)
        ||slot<0||slot>=static_cast<int>(Capacity)||!quantity||quantity>static_cast<std::uint64_t>(MaxExact)||calls_==UINT64_MAX)return {};
    running_=true;struct Leave{bool& value;~Leave(){value=false;}}leave{running_};
    try{
        stage_="regular_quote_preflight";field_="builtins";
        for(const auto* name:requiredBuiltins){void* address=nullptr;if(!AurieSuccess(engine_->GetNamedRoutinePointer(name,&address))||!Executable(address))throw ProbeFailure{"builtin_unavailable"};}
        if(StrictFinite(Global(engine_,"stonks_mp_native_world_ready"))!=1)throw ProbeFailure{"world_not_ready"};
        const auto control=Controller(engine_);if(StrictFinite(Member(engine_,control,"onlyload"))>=0)throw ProbeFailure{"controller_not_ready"};
        const auto controller=InstanceNumber(Member(engine_,control,"id"));const auto issued=RequestedCompany(engine_,slot,quantity);
        const auto commission=StrictFinite(Global(engine_,"kommisia"));if(commission<0||commission>1)throw ProbeFailure{"regular_commission_bound"};
        const double participation=(side==RegularSide::Buy?1.0:-1.0)*static_cast<double>(quantity)/issued;
        if(!std::isfinite(participation)||participation==0||std::abs(participation)>1)throw ProbeFailure{"regular_participation_bound"};
        CInstance* global=nullptr;if(!AurieSuccess(engine_->GetGlobalInstance(&global))||!global)throw ProbeFailure{"global_context"};
        stage_="regular_capture_before";const auto before=Capture(engine_,controller,field_,unsupportedKind_,graphStats_);
        const auto pin=ResolveRegularFill(engine_);const std::vector<RValue> arguments{RValue(slot),RValue(participation),RValue(1.0)};
        RValue result;AurieStatus status=AURIE_MODULE_INITIALIZATION_FAILED;bool returned=false;
        stage_="regular_native_call";field_="player_fill_price";++calls_;
        try{status=engine_->CallGameScriptEx(result,"gml_Script_player_fill_price",global,global,arguments);returned=true;}catch(...){/* Still attempt the same after-capture; never retry or restore. */}
        stage_="regular_capture_after";const auto after=Capture(engine_,controller,field_,unsupportedKind_,graphStats_);
        if(const auto* changed=before.Difference(after)){field_=changed;throw ProbeFailure{"quote_changed_observed_state"};}
        if(!returned||!AurieSuccess(status))throw ProbeFailure{"quote_unavailable"};
        if(ResolveRegularFill(engine_)!=pin)throw ProbeFailure{"quote_script_changed"};
        const auto afterCommission=StrictFinite(Global(engine_,"kommisia"));if(std::bit_cast<std::uint64_t>(afterCommission)!=std::bit_cast<std::uint64_t>(commission))throw ProbeFailure{"regular_commission_changed"};
        const auto price=StrictFinite(result);if(price<=0||price>MaxExact)throw ProbeFailure{"quote_range"};
        RegularQuote observation{price,commission,RegularFingerprint(before,pin,slot,quantity,side,participation,commission,price,result.m_Kind)};
        stage_="regular_quote_observed";field_="none";reason_="observed_boundary_passed";return observation;
    }catch(const ProbeFailure& error){reason_=error.reason;}catch(...){reason_="engine_access_failed";}return {};
}
void NativeQuoteProbe::Report() noexcept {
    try {
        if (log_) log_("quote_probe result=" + std::to_string(passed_ ? 1 : 0)
            + " slot=" + std::to_string(slot_) + " calls=" + std::to_string(calls_)
            + " complete=0 stage=" + stage_ + " field=" + field_
            + " kind=" + std::to_string(unsupportedKind_) + " reason=" + reason_
            + " nodes=" + std::to_string(graphStats_[0]) + " depth=" + std::to_string(graphStats_[1])
            + " maps=" + std::to_string(graphStats_[2]) + " lists=" + std::to_string(graphStats_[3])
            + " aliases=" + std::to_string(graphStats_[4]));
    } catch (...) {} // diagnostics must never disturb engine lifecycle
}
bool NativeQuoteProbe::Probe() {
    if (!allowed_ || attempted_ || running_) return false;
    const auto thread = GetCurrentThreadId();
    if (thread_ && thread_ != thread) return false;
    thread_ = thread; attempted_ = true; running_ = true;
    struct Leave { bool& active; ~Leave() { active = false; } } leave{running_};
    try {
        stage_ = "preflight";
        for (const auto* name : requiredBuiltins) {
            field_ = name;
            void* address = nullptr;
            if (!AurieSuccess(engine_->GetNamedRoutinePointer(name, &address)) || !address)
                throw ProbeFailure{"builtin_unavailable"};
            if (!Executable(address)) throw ProbeFailure{"builtin_not_executable"};
        }
        stage_ = "ready"; field_ = "controller";
        const auto control = Controller(engine_);
        const auto id = InstanceNumber(Member(engine_, control, "id"));
        CInstance* global = nullptr;
        stage_ = "context"; field_ = "global_instance";
        if (!AurieSuccess(engine_->GetGlobalInstance(&global)) || !global)
            throw ProbeFailure{"global_context"};
        stage_ = "validate";
        const auto company = SelectCompany(engine_, field_); slot_ = company.slot;
        stage_ = "capture_before";
        const auto baseline = Capture(engine_, id, field_, unsupportedKind_, graphStats_);
        std::array<double, 4> prices{};
        for (std::size_t i = 0; i < prices.size(); ++i) {
            stage_ = "arguments"; field_ = "participation";
            const auto participation = (i < 2 ? 1.0 : -1.0) / company.issued;
            if (!std::isfinite(participation) || participation == 0)
                throw ProbeFailure{"participation"};
            // Fixed script and three fresh owned scalar arguments. No Self
            // fabrication, actor swap, UI creation, impact/financial call.
            const std::vector<RValue> argv{RValue(slot_), RValue(participation), RValue(1.0)};
            RValue result; ++calls_;
            stage_ = "native_call"; field_ = "player_fill_price";
            const auto status = engine_->CallGameScriptEx(result,
                "gml_Script_player_fill_price", global, global, argv);
            // Capture even after a failed status; never restore/retry a helper.
            stage_ = "capture_after";
            const auto after = Capture(engine_, id, field_, unsupportedKind_, graphStats_);
            stage_ = "compare"; field_ = "observed_boundary";
            if (const auto* changed = baseline.Difference(after)) {
                field_ = changed;
                throw ProbeFailure{"quote_changed_observed_state"};
            }
            if (!AurieSuccess(status)) {
                stage_ = "native_status"; field_ = "player_fill_price";
                throw ProbeFailure{"quote_unavailable"};
            }
            stage_ = "result"; field_ = "unit_price";
            prices[i] = Finite(result);
            if (prices[i] <= 0 || prices[i] > MaxExact) throw ProbeFailure{"quote_range"};
        }
        stage_ = "repeatability"; field_ = "quote_pair";
        passed_ = prices[0] == prices[1] && prices[2] == prices[3];
        reason_ = passed_ ? "observed_boundary_passed" : "quote_pair_mismatch";
        if (passed_) { stage_ = "passed"; field_ = "none"; }
    } catch (const ProbeFailure& failure) {
        passed_ = false; reason_ = failure.reason;
    } catch (...) {
        // Never forward engine/user/native exception text to logs.
        passed_ = false; reason_ = "engine_access_failed";
    }
    Report(); return passed_;
}
}
