#pragma once
#ifdef _WIN32
#include <YYToolkit/YYTK_Shared.hpp>
#endif
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace stonks::actorcontext::calendar {class NativeCalendarObserver;}

namespace stonks::clientworld {
using Key=std::array<unsigned char,16>;
using Digest=std::array<unsigned char,32>;
constexpr unsigned LegacySchema=5,Schema=6,MaxCompanies=30;
constexpr std::size_t MaxNameBytes=384,MaxEncodedBytes=57344,MaxCharacterCells=24,MaxCharacterTextBytes=128;
constexpr std::uint64_t MaxExact=9007199254740991ULL;
struct Context {Key world{},session{};std::uint64_t connectionGeneration=0;bool operator==(const Context&)const=default;};
struct Clock {
    double nativeDate=0,nativeDateTime=0,timer=0;
    unsigned year=0,month=0,day=0,weekday=0,hour=0;
    unsigned marketClosed=1; // shared exchange schedule; 0=open, 1=closed
    bool operator==(const Clock&)const=default;
};
#ifdef _WIN32
std::optional<Clock> GuestClock(YYTK::YYTKInterface&,const Clock&)noexcept;
#endif
struct CharacterCell {
    bool text=false;double number=0;std::string value;
    bool operator==(const CharacterCell&)const=default;
};
struct Company {
    unsigned slot=0;std::uint64_t generation=0,issued=0;
    double capitalization=0,reportedPrice=0,liquidation=0;
    std::string name;
    double custodyBase=0; // shared company_limit_kil only; perk/reputation stay local
    double reserves=0; // actual shared company_rezerv; never the player's cash
    double points=0; // actual shared company_points used by the native company day
    std::vector<CharacterCell> character; // bounded native company_char row; DATA only
    bool operator==(const Company&)const=default;
};
struct Snapshot {
    unsigned schema=Schema;Key world{},session{};
    std::uint64_t sequence=0,economicRevision=0;
    Clock clock;
    double market=0,trend=0,cpiRate=0;
    std::vector<Company> companies;
    double incomeTax=0; // Native global.nalog before personal deductions.
    bool operator==(const Snapshot&)const=default;
};
enum class Code {Captured,Applied,Duplicate,InvalidInput,WrongThread,WrongBinding,Stale,
    ControllerUnavailable,NativeShape,PrivatePortfolioBindingRequired,ApplyFailure,Faulted,Unavailable};
struct Result {Code code=Code::Unavailable;const char* stage="input";unsigned fieldsWritten=0;bool privateDailyPending=true,rolledBack=false;};
// Fixed canonical JSON envelope of bounded hex chunks. Decoding accepts only
// this schema/shape and finite typed DATA; no global names or callbacks on wire.
// Authenticate the source session/connection BEFORE calling any native adapter.
// Canonical v6 payload (v5 remains readable for existing saves) shared by the durable hex wrapper and the compact
// live market envelope. Both enforce the same durable size and shape.
std::optional<std::string> EncodePayload(const Snapshot&)noexcept;
std::optional<Snapshot> DecodePayload(std::string_view)noexcept;
std::optional<std::string> Encode(const Snapshot&)noexcept;
std::optional<Snapshot> Decode(std::string_view)noexcept;
bool Validate(const Snapshot&)noexcept;
const char* Name(Code)noexcept;

#ifdef _WIN32
// No hooks/engine calls in construction. Sole trusted engine thread only.
// Root must pass pinned-build guards. Writes compose outside Step/load/save/
// daily originals. ReadHost also supports the checked regular before-rollover
// and complete post-Step boundaries where both native date caches agree.
// Transport workers pass detached Snapshot DATA only, never engine
// objects. No character/save/actor/Ready grant is implied by this shared mirror.
class NativeClientWorld {
public:
    NativeClientWorld(YYTK::YYTKInterface*,bool steam,
        actorcontext::calendar::NativeCalendarObserver* calendar=nullptr);
    bool BindEngineThread(DWORD)noexcept;
    // Controller identity is local trusted evidence, NEVER from the packet.
    // Root obtains Context from the authenticated Host/Join lifecycle.
    bool BindHost(const Context&,std::int64_t controller)noexcept;
    bool BindGuest(const Context&,std::int64_t controller,bool existingIssuerBindingsVerified=false,bool returningCharacter=false)noexcept;
    // Trusted constructor-custody caller only, before the first native Step or
    // Alarm. Requires the completed original Create markers and fresh phase.
    // One successful mirror or attempted write closes this permission for the
    // adapter's lifetime, including across Reset. No native phase is advanced.
    bool BindConstructedGuest(const Context&,std::int64_t controller)noexcept;
    std::optional<Snapshot> ReadHost(std::uint64_t sequence,std::uint64_t economicRevision,Result* = nullptr)noexcept;
    // Mirrors current issuer generations in the same guarded write plan as
    // market columns. Existing holdings must retain their native generation.
    Result ApplyHost(const Context& authenticatedSource,const Snapshot&)noexcept;
    // Read-only guard before a local native daily body. Fixed local field
    // names only; never permit a shared company count to overrun local arrays.
    Result CheckLocalDayCapacity()noexcept;
    void Reset()noexcept; // engine thread/quiescent only; does not touch native state
    bool GuestBound()const noexcept;
    // Sole engine-thread lifetime witness. Set ONLY after a complete successful
    // authenticated ApplyHost readback/private-state check. Reset deliberately
    // cannot erase it or reopen a pre-mirror reconstruction lease.
    bool HasAppliedGuestFrame()const noexcept;
    // Also monotonic across Reset: even a failed/rolled-back first setter
    // closes the untouched pre-mirror boundary for reconstruction.
    bool HasAttemptedGuestWrite()const noexcept;
    // Root uses these narrow predicates at the exact regular-clock and whole
    // Other10 dispatch boundaries. Personal inputs/UI remain native. Timed
    // private settlement requires a proven split; never run full guest Other10
    // and then overwrite the shared market after private cash already changed.
    bool SuppressIndependentClock(std::int64_t actualController)const noexcept;
    bool SuppressIndependentSettlement(std::int64_t actualController)const noexcept;
    std::uint64_t PendingPersonalDays()const noexcept;
    std::uint64_t LastSequence()const noexcept;
    bool Faulted()const noexcept;
private:
    YYTK::YYTKInterface* engine_;bool steam_,guest_=false,bound_=false,running_=false,faulted_=false,existingIssuerBindingsVerified_=false,returningCharacter_=false;
    actorcontext::calendar::NativeCalendarObserver* calendar_=nullptr;
    DWORD thread_=0;std::int64_t controller_=-1;Context context_;
    std::optional<Snapshot> last_;std::uint64_t pendingPersonalDays_=0;
    bool hasAppliedGuestFrame_=false;
    bool hasAttemptedGuestWrite_=false;
    bool constructedGuest_=false,constructedPermissionClosed_=false;
    // Observed only after a successful authenticated mirror; never a packet id.
    std::int64_t exchangeDayId_=-1,exchangeDay_=0;
};
#endif
}
