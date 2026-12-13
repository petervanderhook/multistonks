#pragma once
#include "native-world-witness.hpp"
#include "../client-character/native-client-trade-wallet.hpp"
#include <memory>
namespace stonks::hostcheckpoint {struct Source;struct Submission;}

namespace stonks::clientcheckpoint {
using Key=hostopening::Key;using Digest=hostopening::Digest;using Code=savewitness::Code;
inline constexpr std::array<const char*,8> ScalarNames{"money","rashod","dohod","sobivartist","kommisia","insader_zaborona","diff_fsa","totalbankrupt"};
inline constexpr std::array<const char*,13> ArrayNames{"company_ac","company_ac_average","company_ac_bought_number","company_rashod","company_dohod","company_kupleno","company_checkdays","company_riznycya","company_fsa_floor","company_short","company_short_borrowed","company_pending_shares","company_pending_own"};
struct Context {
 Key world{},session{},player{},host{},localCreation{},localSession{},localCreator{};
 std::uint64_t incarnation=0,configurationRevision=0,creationEpoch=0,connectionGeneration=0;
 std::uint64_t localRequest=0,frontierOrdinal=0;Digest frontierFingerprint{};
 std::int64_t controller=-1;std::string slot;hostopening::Edition edition=hostopening::Edition::Steam;
 bool operator==(const Context&)const=default;
};
std::optional<Context> Bind(const clientwallet::CompletedFrontier&,hostopening::Edition)noexcept;
// Native file witnessing needs a nonzero epoch even before trade ordinal zero.
inline std::uint64_t WitnessEpoch(const Context& c)noexcept{return c.frontierOrdinal?c.frontierOrdinal:c.creationEpoch;}
// Native financial snapshot only. Numeric kinds0/7/10 and DOUBLE value bits,
// preserving -0; INT64 is restricted to exact native-safe integer magnitude.
struct Number{std::uint64_t kind=0,bits=0;bool operator==(const Number&)const=default;};
struct Field{std::string name;bool array=false;std::vector<Number> values;bool operator==(const Field&)const=default;};
struct PrivateReadback {std::vector<Field> fields;Digest fingerprint{};bool operator==(const PrivateReadback&)const=default;};
std::optional<Digest> Fingerprint(const std::vector<Field>&)noexcept;
// Host-world observer only: the inactive producer's finite native REAL values
// are opaque save data, not a spendable player wallet. Separate hash domain;
// normal client checkpoints retain their exact financial magnitude bounds.
std::optional<Digest> FingerprintHostPrivate(const std::vector<Field>&)noexcept;
struct Facts {
 bool armed=false,saveEntered=false,saveReturned=false,rowBound=false,serializationBound=false;
 bool worldJobBound=false,worldHandlerReturned=false,commitReturned=false;
 bool indexJobBound=false,indexHandlerReturned=false,indexQueueIdle=false;
 std::uint64_t saveCallerReturnRva=0,prebufferCallerReturnRva=0,serializedCallerReturnRva=0;
 bool failed=false;Code failure=Code::Accepted;
};
// Separate ordinary-save observer. No Gostart, HOP, Alarm1 or creation facts.
class Observer {
public:
 explicit Observer(const Context&);
 explicit Observer(const hostcheckpoint::Source&,std::uint64_t captureSerial);
 bool BeforeSave(std::uint64_t entry,std::uint64_t actualCaller)noexcept;
 bool BindRow(std::uint64_t actualCaller,const worldwitness::IndexRow&)noexcept;
 bool GroupReturned(std::uint64_t actualCaller,std::uint64_t job)noexcept;
 bool Serialized()noexcept;
 bool AfterSave(std::uint64_t actualSaveId)noexcept;
 bool BeforeAsync(std::uint64_t entry,const checkpoint::AsyncFields&)noexcept;
 bool BeforeCommit(std::uint64_t entry,std::uint64_t caller)noexcept;
 bool AfterCommit()noexcept;
 bool BeforeIndex(std::uint64_t entry,std::uint64_t caller,std::int64_t previous)noexcept;
 bool AfterIndex(std::uint64_t actualIndexId)noexcept;
 bool AfterAsync(std::int64_t savedbId,bool savePending,bool switchPending)noexcept;
 // Trusted adapter normal-return notifications ONLY, after this observer has
 // failed. Drain matching original scopes without crediting any success fact.
 // A thrown/aborted original must never call these methods.
 bool FailedScriptReturned(std::uint64_t entry,std::uint64_t actualCaller)noexcept;
 bool FailedAsyncReturned(std::uint64_t entry)noexcept;
 void Fail(Code=Code::ConflictingEvidence)noexcept;
 bool CanRelease()const noexcept;
 // Failed file verification does not keep a returned native save busy forever.
 // An unfinished original scope still fences runtime work even after failure.
 bool BlocksRuntime(bool observationReady)const noexcept;
 const Facts& Evidence()const noexcept{return facts_;}
 std::optional<std::uint64_t> WorldJob()const noexcept{return world_;}
 std::optional<std::uint64_t> IndexJob()const noexcept{return index_;}
private:
 Context context_;checkpoint::Pins pins_;Facts facts_;
 bool save_=false,async_=false,commit_=false,indexScope_=false,indexAsync_=false;
 std::optional<std::uint64_t> world_,index_;checkpoint::AsyncFields asyncFields_;
};
struct Submission {
 Context context;savewitness::Ticket ticket;std::uint64_t worldJobId=0;
 worldwitness::IndexRow pendingRow;PrivateReadback privateReadback;
};
struct Observation {
 Context context;clientwallet::CompletedFrontier frontier;PrivateReadback privateReadback;
 savewitness::Ticket ticket;worldwitness::IndexRow pendingRow;
 worldwitness::CommitIndex commit;worldwitness::Result files;Facts boundaries;
 bool historicalFileGenerationOnly=true,nativeSaveCorrespondence=false;
 bool crashRecoveryComplete=false,serverWalletValidated=false,wholeActorReady=false;
};
// Shares ONLY the actual worker-copy queue/secure read-only file primitive.
// A client context cannot enter the creation WorldWitness or create HOP facts.
class NativeClientCheckpointWitness {
public:
 NativeClientCheckpointWitness(std::uint32_t,savewitness::NativeSaveWitness&,const Context& trusted);
 NativeClientCheckpointWitness(std::uint32_t,savewitness::NativeSaveWitness&,const hostcheckpoint::Source&,std::uint64_t captureSerial);
 Code Arm(const Submission&)noexcept;
 Code ArmHost(const hostcheckpoint::Submission&)noexcept;
 Code BindCommittedIndex(const worldwitness::CommitIndex&)noexcept;
 worldwitness::Result Verify(const Facts&,const checkpoint::AsyncFields&)noexcept;
 const char* VerificationStage()const noexcept{return verificationStage_;}
private:
 Code ArmTyped(const Submission&)noexcept;
 bool hostOnly_=false;
 std::uint32_t thread_;savewitness::NativeSaveWitness& source_;Context trusted_;
 std::optional<Submission> submission_;std::optional<worldwitness::CommitIndex> commit_;
 worldwitness::Result result_;Code failure_=Code::Accepted;Code Fail(Code)noexcept;
 const char* verificationStage_="world_file_not_started";
};
}
