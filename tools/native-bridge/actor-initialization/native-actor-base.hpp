#pragma once
#include "host-opening.hpp"
#include "../title-menu/creation-store.hpp"
#include <YYToolkit/YYTK_Shared.hpp>
#include <span>
#include <filesystem>

namespace stonks::actorbase {
enum class Encoding { Data,OwnedEncodedDsRows };
enum class Role { PrivateObservation,SelectionInput };
struct Descriptor {std::string_view name;Encoding encoding;Role role;};
std::span<const Descriptor> Allowlist()noexcept;
constexpr std::size_t MaxItems=2048,MaxNodes=32768,MaxBytes=1048576,MaxDepth=8;
enum class Availability { Observed,Missing,Undefined,Unsupported,Limit };
struct Field {std::uint16_t index=0;Availability availability=Availability::Missing;std::optional<hostopening::Value> value;};
struct Record {
    unsigned schema=1;
    std::string partitionSha256;
    hostopening::Provenance provenance;
    std::string slotKey;
    std::vector<Field> fields;
    hostopening::Digest fingerprint{};
    // Detached pre-Gostart observation only. UI may already have selected name,
    // birthday/traits; this is not proof of untouched constructor defaults.
    // Numeric NPC ordinals remain provenance only. A DATA tree does not prove
    // shared native graph aliases or a complete inverse/apply codec.
    bool wholeActorReady=false,spendable=false,constructorDefaultsProven=false;
};
enum class Code { Captured,InvalidInput,WrongThread,AlreadyAttempted,ControllerMismatch,Unavailable,Limit };
enum class Stage { None,Context,Controller,Presence,Read,Copy,DsRows,Seal,Complete,DsHandle,DsExists,DsCount,DsRow };
struct Diagnostic {Stage stage=Stage::None;unsigned field=0;int nativeKind=-1;};
struct Result {Code code=Code::InvalidInput;std::optional<Record> record;Diagnostic diagnostic;
    // Bounded to the fixed allowlist. Runtime metadata only, excluded from
    // NBAS1/fingerprint: fixed stage, field index and kind; no native values.
    std::vector<Diagnostic> unavailable;
};
// DATA-only sealing/validation for meaningful runtime-free checks and private
// persistence consumers. A fingerprint is not an authorization or actor grant.
Result SealDetached(const creation::Record&,const hostopening::Provenance&,std::vector<Field>);
struct Encoded {Code code=Code::InvalidInput;std::string bytes;};
Encoded EncodeDetached(const Record&)noexcept;
// Exact unchanged NBAS1 format. The caller supplies the trusted creation
// ticket and full provenance; decoded DATA never chooses its own authority.
// No file access, native aliases/calls, apply, adoption or readiness grant.
// This computes a content fingerprint; authenticating a previously stored
// capture also requires matching a fingerprint from its trusted receipt.
Result DecodeDetached(std::string_view,const creation::Record&,const hostopening::Provenance&)noexcept;
bool Validate(const Record&)noexcept;
enum class StoreCode { Stored,Duplicate,Conflict,InvalidInput,Unavailable };
struct StoreResult {StoreCode code=StoreCode::Unavailable;hostopening::Digest fingerprint{};std::uint64_t bytes=0;const char* stage="input";DWORD error=0;};
// Deferred engine-safe Tick only, outside all originals. Root must pre-provision
// this explicit private directory OUTSIDE native profiles. CREATE_NEW only;
// incomplete/conflicting files stay quarantined. No repair, grant or load.
StoreResult PersistDetached(const Record&,const std::filesystem::path& privateBaseRoot)noexcept;
const char* Name(StoreCode)noexcept;
const char* Name(Code)noexcept;
const char* Name(Stage)noexcept;
class NativeActorBase {
public:
    NativeActorBase(YYTK::YYTKInterface*,bool steam);
    bool BindEngineThread(DWORD)noexcept;
    // Root MUST first pass its pinned executable/YYTK guards, and compose only
    // at the actual original Gostart entry BEFORE that
    // original runs, after fresh controller creation tied to this exact ticket.
    // One attempt per instance/creation epoch. No hooks, game scripts, setters,
    // normalization, native DS writes, RNG, persistence or guest application.
    Result CaptureBeforeGostart(const creation::Record&,const hostopening::Provenance&)noexcept;
private:
    YYTK::YYTKInterface* engine_;bool steam_,attempted_=false,running_=false;DWORD thread_=0;
};
}
