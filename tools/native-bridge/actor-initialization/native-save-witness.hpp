#pragma once
#include "native-save-checkpoint.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <span>
#include <string_view>

namespace stonks::worldwitness { class NativeWorldSaveWitness; }
namespace stonks::clientcheckpoint { class NativeClientCheckpointWitness; }
namespace stonks::savewitness {
using Context=checkpoint::Context;
using Digest=std::array<std::uint8_t,32>;
constexpr std::size_t MaxPayload=4*1024*1024,MaxPathBytes=2048,MaxPending=16,MaxIndexJobs=8;
enum class Code { Accepted,Duplicate,Pending,IgnoredForeign,WrongThread,InvalidInput,
    WrongBoundary,WrongOrder,Capacity,HashFailure,PathRejected,NativeWriteFailure,
    ConflictingEvidence,ReadbackFailure,ContentMismatch,MissingCompletion,FileGenerationMatched };
struct Ticket { hostopening::Key generation{};bool operator==(const Ticket&)const=default; };
struct Token { Ticket ticket;std::uint32_t sequence=0; };
struct ArmResult { Code code=Code::InvalidInput;Ticket ticket; };
struct BeginResult { Code code=Code::InvalidInput;Token token; };
struct WriterEntry {
    Ticket ticket;
    std::uint64_t jobId=0,entryRva=0,callerReturnRva=0;
    bool saveJob=false;
    // Actual immutable job-copy bytes at native writer entry. Adapter validates
    // readability/lifetime BEFORE calling; this span is hashed synchronously,
    // never retained. No native pointer or engine object enters queued evidence.
    std::span<const std::byte> bytes;
};
struct Completion {
    checkpoint::AsyncFields fields;
    bool wholeHandlerReturned=false;
    std::int64_t savedbIdAfter=0;
    bool savePending=true,switchCommitPending=true;
};
struct Result {
    Code code=Code::Pending;
    Ticket ticket;
    std::uint64_t jobId=0,byteCount=0;
    Digest expectedSha256{};
    // Only this exact index file's observed content generation. Never actor,
    // checkpoint, power-loss durability, Ready, spendability or publication.
    bool fileGenerationMatched=false;
};
struct Pins {
    std::uint64_t writerEntry,writerCallerReturn,normalizerEntry,normalizerCallerReturn,indexGroupReturn;
};
std::optional<Pins> NativePins(hostopening::Edition)noexcept;

// One trusted creation context for this instance. Engine methods are restricted
// to the constructor thread. Worker methods use only copied scalars/path/digest
// and a fixed queue. No game calls, native writes, hooks or automatic retries.
// Every original call MUST run exactly once regardless of returned Code.
// Tokens can precede engine BindIndexSubmission; they confer no job ownership.
// Adapter must finish all in-flight worker calls before destroying this object.
class NativeSaveWitness {
public:
    explicit NativeSaveWitness(std::uint32_t engineThread)noexcept;
    ~NativeSaveWitness();
    NativeSaveWitness(const NativeSaveWitness&)=delete;
    NativeSaveWitness& operator=(const NativeSaveWitness&)=delete;
    ArmResult Arm(const Context&,const std::filesystem::path& trustedNativeProfileGameRoot)noexcept;
    BeginResult BeginWrite(const WriterEntry&)noexcept;
    Code ResolvedPath(const Token&,std::uint64_t entryRva,std::uint64_t callerReturnRva,std::string_view actualUtf8Output)noexcept;
    Code EndWrite(const Token&,bool wholeOriginalReturnedTrue)noexcept;
    // Engine witness from exact new index group return AND matching savedb ID.
    Code BindIndexSubmission(const Ticket&,std::uint64_t callerReturnRva,std::uint64_t actualGroupId,std::int64_t savedbIdAfter)noexcept;
    Code Drain(const Ticket&)noexcept;
    Result VerifyLatest(const Ticket&,const Completion&)noexcept;
    Result Evidence(const Ticket&)const noexcept;
private:
    friend class stonks::worldwitness::NativeWorldSaveWitness;
    friend class stonks::clientcheckpoint::NativeClientCheckpointWitness;
    // Shared secure read-only primitive, not an arbitrary-path public API.
    static Code ReadCapturedFile(std::string_view actualResolvedUtf8,const std::wstring& expected,
        std::uint64_t length,const Digest&)noexcept;
    struct Pending {
        bool used=false,hashReady=false,pathReady=false,ended=false,nativeSuccess=false;
        std::uint64_t job=0,length=0;
        Digest sha{};
        std::array<char,MaxPathBytes+1> path{};
        std::size_t pathLength=0;
    };
    std::uint32_t thread_;
    mutable std::mutex mutex_;
    std::optional<Context> context_;
    Ticket ticket_;
    Pins pins_{};
    void* rootHandle_=nullptr;
    std::wstring root_,expectedPath_;
    std::array<Pending,MaxPending> pending_{};
    std::array<std::uint64_t,MaxIndexJobs> jobs_{};
    std::size_t used_=0,jobCount_=0;
    std::uint64_t latest_=0;
    bool matched_=false;
    Code failure_=Code::Accepted;
    Code CheckEngine(const Ticket&)const noexcept;
    Code Fail(Code)noexcept;
    Pending* Find(const Token&)noexcept;
    Result ResultFor(Code)const noexcept;
};
const char* CodeName(Code)noexcept;
}
