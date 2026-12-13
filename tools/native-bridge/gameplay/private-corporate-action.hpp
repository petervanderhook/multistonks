#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>
namespace YYTK { struct YYTKInterface; }
namespace stonks::privatecorporate {
using Key=std::array<unsigned char,16>;
constexpr std::uint64_t MaxExact=9007199254740991ULL;
constexpr std::size_t FieldCount=10,MaxActions=4096;
// Fixed private portfolio slice of the pinned native split_company body.
// Regulatory/perk custody limits and UI caches are NOT silently adopted.
inline constexpr std::array<const char*,FieldCount> Fields{
 "company_ac","company_short","company_ac_average","company_ac_bought_number",
 "company_pending_shares","company_pending_own","company_day_sold",
 "company_kupleno","company_riznycya","company_fsa_floor"};
struct Fact {
 Key world{},session{};std::uint64_t action=0,day=0,issuerGeneration=0,oldIssued=0,newIssued=0;
 unsigned slot=0,nativeMode=0;double nativeFactor=0;
 bool operator==(const Fact&)const=default;
};
struct Portfolio {std::array<double,FieldCount> values{};bool operator==(const Portfolio&)const=default;};
struct Plan {Fact fact;Portfolio before,after;};
enum class Code {Planned,Applied,Duplicate,InvalidInput,UnsupportedShape,WrongBinding,WrongThread,
 Conflict,Stale,Capacity,NativeFailure,RollbackFailure,Unavailable};
struct Result {Code code=Code::Unavailable;unsigned fieldsWritten=0;bool rolledBack=false;
 bool restartRecoveryPending=true,custodyRefreshPending=true,wholeSettlementComplete=false;};
// round MUST be the trusted native builtin, not a peer-selected callback or a
// guessed C++ tie rule. No callback names/field names are accepted from wire.
std::optional<Plan> MakePlan(const Fact&,const Portfolio&,const std::function<double(double)>& nativeRound)noexcept;
bool Validate(const Fact&)noexcept;
const char* Name(Code)noexcept;
// Process-local duplicate/conflict gate. It never implies crash recovery.
class Sequence {
public:
 Code Inspect(const Fact&)const noexcept;
 bool Reserve()noexcept;
 void Committed(const Fact&)noexcept; // only after verified complete private write
private:std::vector<Fact> actions_;
};
struct TrustedFrame {Key world{},session{};std::int64_t controller=-1;
 std::uint64_t day=0,issuerGeneration=0,issued=0;unsigned slot=0;};
// Explicitly unwired. Caller must guard the pinned executable and authenticate
// Fact/TrustedFrame, then compose outside originals on the sole engine thread.
// No native split helper, market write, cash change, save, hook or actor grant.
class NativePrivateCorporateAction {
public:
 NativePrivateCorporateAction(YYTK::YYTKInterface*,bool steam)noexcept;
 bool Bind(std::uint32_t engineThread,const Key& world,const Key& session,std::int64_t controller)noexcept;
 Result Apply(const TrustedFrame&,const Fact&)noexcept;
 bool Faulted()const noexcept{return faulted_;}
private:YYTK::YYTKInterface* engine_;bool steam_,bound_=false,running_=false,faulted_=false;
 std::uint32_t thread_=0;Key world_{},session_{};std::int64_t controller_=-1;Sequence sequence_;
};
}
