#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace stonks::hostopening {
using Key=std::array<unsigned char,16>;
using Digest=std::array<unsigned char,32>;
constexpr std::size_t MaxEncodedBytes=65516,MaxDepth=8,MaxNodes=2048;
constexpr std::size_t MaxContainerItems=256,MaxStringBytes=4096,MaxFieldNameBytes=96;
constexpr std::uint64_t MaxExactId=9007199254740991ULL;

// Data values only. Engine references, instances, scripts, callbacks, native
// addresses and handles have no representation here and MUST be rejected by
// the trusted native reader. Numeric runner types remain distinct and exact.
struct Value {
    using Array=std::vector<Value>;
    using Object=std::vector<std::pair<std::string,Value>>;
    using Data=std::variant<std::monostate,bool,std::int32_t,std::int64_t,double,std::string,Array,Object>;
    Data data;
    bool operator==(const Value&)const=default;
};
enum class Edition : unsigned { Steam=1,Gog=2 };
struct Provenance {
    Key world{},session{},host{};
    Digest selectionFingerprint{}; // host hash of validated actual selection
    std::uint64_t requestId=0,creationEpoch=0;
    std::int64_t controllerId=-1;
    unsigned mappingRevision=2,fieldSchemaRevision=1;
    Edition edition=Edition::Steam;
    std::uint64_t gostartEntryRva=0,afterCreationReturnRva=0,nativeSaveCallRva=0;
    bool operator==(const Provenance&)const=default;
};
struct Opening {
    Provenance provenance;
    Value::Object fields;
    bool operator==(const Opening&)const=default;
};
enum class CodecCode { Accepted,InvalidProvenance,InvalidType,InvalidUtf8,
    DuplicateField,Limit,Nonfinite,InvalidEncoding };
struct Encoded { CodecCode code=CodecCode::InvalidEncoding;std::string bytes; };
struct Decoded { CodecCode code=CodecCode::InvalidEncoding;std::optional<Opening> opening; };
// Canonical HOP1 framing: explicit scalar types; exact little-endian numbers;
// UTF8 object keys sorted by unsigned bytes; duplicates rejected; -0 preserved.
// Decode rejects noncanonical encodings and trailing/truncated bytes.
Encoded Encode(const Opening&);
Decoded Decode(std::string_view);
// The SAME provenance predicate used by Encode/Decode, without inventing an
// opening payload. This validates DATA only and grants no native authority.
bool ValidProvenance(const Provenance&)noexcept;
const char* CodecName(CodecCode)noexcept;
// This is a bounded RAW opening capture, not a completeness assertion. The
// native adapter must prove its complete versioned field allowlist separately.
// No grant, Ready state, player ownership adoption or spendability follows.
}
