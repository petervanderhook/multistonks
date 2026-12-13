#pragma once
#include "../gameplay/native-client-world.hpp"
#include <array>
#include <span>

namespace stonks::companyday {
using Key=clientworld::Key;using Digest=clientworld::Digest;
constexpr unsigned Schema=1,FieldCount=6;
constexpr std::size_t MaxEncodedBytes=8192;
// Fixed market inputs only. Private holdings, board membership and warning
// state are deliberately outside this family. This is NOT a whole day frame.
enum class Field:unsigned {OldStockPrice,OldIssued,Hype,HypeEffect,Profit,ProfitEffect};
std::span<const char* const> NativeNames()noexcept;
enum class Kind:unsigned {Missing,Undefined,Real,Int32,Int64,Unsupported};
struct Scalar {Kind kind=Kind::Missing;std::uint64_t raw=0;bool operator==(const Scalar&)const=default;};
struct Company {unsigned slot=0;std::uint64_t generation=0;std::array<Scalar,FieldCount> fields{};bool operator==(const Company&)const=default;};
struct Frame {
 unsigned schema=Schema;Key world{},session{};std::int64_t controller=-1;
 std::uint64_t sourceSequence=0,economicRevision=0;Digest sharedFingerprint{};
 std::vector<Company> companies;
 // A type/availability fact only; not semantic or whole-day completeness.
 // Unsupported cells preserve classification, not their unknown payload.
 bool allFieldsNumeric=false;
 bool operator==(const Frame&)const=default;
};
std::optional<std::string> Encode(const Frame&)noexcept;
std::optional<Frame> Decode(std::string_view)noexcept;
bool Matches(const Frame&,const clientworld::Snapshot&,std::int64_t actualHostController)noexcept;
namespace detail {Scalar CopyNumber(unsigned nativeKind,std::uint64_t actualRaw)noexcept;Scalar CopyScalar(const YYTK::RValue&)noexcept;bool ValidScalar(const Scalar&)noexcept;}
enum class Code {Captured,WrongThread,WrongBinding,NativeShape,Unavailable};
struct Result {Code code=Code::Unavailable;const char* stage="input";std::optional<Frame> frame;};
// Trusted HOST adapter only: root must obtain the actual owned host controller
// and freshly read Snapshot through NativeGameplay/NativeClientWorld. No packet
// or guest lifecycle may call this seam. No setters, scripts, hooks or I/O.
class NativeCompanyDayInputs {
public:
 explicit NativeCompanyDayInputs(YYTK::YYTKInterface*);
 bool BindEngineThread(DWORD)noexcept;
 Result ReadHost(const clientworld::Snapshot& actualShared,std::int64_t actualHostController)noexcept;
private:YYTK::YYTKInterface* engine_;DWORD thread_=0;bool running_=false;
};
const char* Name(Code)noexcept;
}
