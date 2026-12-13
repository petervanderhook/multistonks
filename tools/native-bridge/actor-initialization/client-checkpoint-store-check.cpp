#include "client-checkpoint-store.cpp"
#include "../build/client-checkpoint-store/observation-fixture.hpp"
#include <iostream>
#include <fstream>

namespace {
using namespace stonks;
using namespace clientcheckpointstore;
unsigned checks=0;
void Check(bool ok,const char* label){++checks;if(!ok)throw std::runtime_error(label);}
template<class Fn>void Reject(Fn fn,const char* label){bool rejected=false;try{fn();}catch(...){rejected=true;}Check(rejected,label);}
struct Raw {
 Api api;sqlite3* db=nullptr;
 explicit Raw(const std::filesystem::path& file){const auto b=file.u8string();if(api.open(reinterpret_cast<const char*>(b.c_str()),&db,0x2|0x10000,nullptr))throw std::runtime_error("fixture db open");}
 ~Raw(){if(db)api.close(db);}
 void Sql(const char* sql){Exec(api,db,sql);}
 std::uint64_t Count(const char* sql){return Scalar(api,db,sql);}
};
void Rebind(clientcheckpoint::Observation& o){checkpointfixture::RehashFrontier(o.frontier);o.context=*clientcheckpoint::Bind(o.frontier,o.context.edition);}
void RehashPrivate(clientcheckpoint::Observation& o){o.privateReadback.fingerprint=*clientcheckpoint::Fingerprint(o.privateReadback.fields);}
void SetSequence(clientcheckpoint::Observation& o,std::uint64_t sequence){o.pendingRow.sequence=sequence;o.commit.pendingBeforeCommit=o.pendingRow;o.commit.committedBeforeIndex.rawSequenceValue=std::to_string(sequence);}
}
int wmain(int argc,wchar_t** argv){try{
 if(argc!=2)throw std::runtime_error("fixture root required");const std::filesystem::path root=std::filesystem::absolute(argv[1]);std::filesystem::create_directories(root);const auto native=root/L"native";std::filesystem::create_directories(native);
 const auto first=checkpointfixture::MakeObservation();auto second=checkpointfixture::MakeObservation(2);SetSequence(second,2);
 Check(ValidateObservation(first),"valid GOG fixture");Check(ValidateObservation(checkpointfixture::MakeObservation(1,hostopening::Edition::Steam)),"valid Steam fixture");Check(ValidateObservation(second),"valid second frontier");
 const auto bytes=Encode(first);Check(Encode(Decode(bytes))==bytes,"canonical roundtrip");Check(FingerprintObservation(first)==FingerprintObservation(first),"stable metadata hash");
 {
  auto opened=checkpointfixture::MakeObservation(0);
  clientwallet::HeldIssuer h{{},5,3,7};
  const auto digest=Hash(*gameplay::FreshIssuerInput(opened.context.world,h.slot,h.generation));
  std::copy_n(digest.begin(),h.issuer.size(),h.issuer.begin());opened.frontier.opening.push_back(h);
  const auto encoded=Encode(opened);
  Check(encoded.starts_with("CCKS3")&&Decode(encoded).frontier.opening==opened.frontier.opening,"opening positions survive canonical serialization");
  auto altered=opened;altered.frontier.opening[0].generation++;
  Check(!ValidateObservation(altered),"opening share cannot bind a replacement company");
  altered=opened;altered.frontier.opening.push_back(h);
  Check(!ValidateObservation(altered),"duplicate opening slot refused");
  altered=opened;altered.frontier.opening[0].quantity++;
  Check(FingerprintObservation(opened)!=FingerprintObservation(altered),"opening quantities are covered by checkpoint hash");
  Store initial(root/L"opening",native);
  Check(initial.Prepare(opened).code==Code::Stored,"store opening with no trades");
  SetSequence(altered,1);
  Check(initial.Prepare(altered).code==Code::Conflict,"later save cannot change opening quantities");
 }
 for(std::size_t cut=0;cut<bytes.size();cut+=std::max<std::size_t>(1,bytes.size()/41))Reject([&]{Decode(std::string_view(bytes).substr(0,cut));},"truncation rejected");
 Reject([&]{Decode(bytes+"x");},"trailing bytes rejected");auto badBytes=bytes;badBytes[0]='X';Reject([&]{Decode(badBytes);},"magic rejected");
 auto signedZero=first;signedZero.privateReadback.fields[1].values[0].bits=std::bit_cast<std::uint64_t>(-0.0);RehashPrivate(signedZero);const auto zeroRound=Decode(Encode(signedZero));Check(zeroRound.privateReadback.fields[1].values[0].bits==std::bit_cast<std::uint64_t>(-0.0),"raw negative zero preserved");Check(zeroRound.privateReadback.fields[0].values[0].kind==10,"native INT64 kind preserved");
 auto InvalidCase=[&](auto edit,const char* name){auto o=first;edit(o);Check(!ValidateObservation(o),name);};
 InvalidCase([](auto& o){o.nativeSaveCorrespondence=true;},"no save correspondence claim");InvalidCase([](auto& o){o.crashRecoveryComplete=true;},"no recovery claim");InvalidCase([](auto& o){o.serverWalletValidated=true;},"no remote wallet claim");InvalidCase([](auto& o){o.wholeActorReady=true;},"no Ready claim");InvalidCase([](auto& o){o.historicalFileGenerationOnly=false;},"historical scope required");
 InvalidCase([](auto& o){o.frontier.trades[0].quote.nativeInputFingerprint[1]=1;},"frontier content fingerprint bound");InvalidCase([](auto& o){o.privateReadback.fields[0].values[0].bits=std::bit_cast<std::uint64_t>(901.0);},"private fingerprint bound");InvalidCase([](auto& o){o.privateReadback.fields[0].values[0].kind=13;},"BOOL/unsupported numeric rejected");InvalidCase([](auto& o){o.privateReadback.fields[0].values[0].bits=std::bit_cast<std::uint64_t>(std::numeric_limits<double>::infinity());},"nonfinite rejected");InvalidCase([](auto& o){o.privateReadback.fields[8].values.resize(257);},"array budget rejected");
 InvalidCase([](auto& o){o.pendingRow.relativeMainPath="../manual_0.save";},"path traversal rejected");InvalidCase([](auto& o){o.commit.committedBeforeIndex.rawSequenceValue="00";},"sequence leading zero rejected");InvalidCase([](auto& o){o.commit.committedBeforeIndex.rawSequenceValue="0.1";},"fraction sequence rejected");InvalidCase([](auto& o){o.commit.worldJobId=1;},"job identity mismatch rejected");InvalidCase([](auto& o){o.boundaries.saveReturned=false;},"normal return required");InvalidCase([](auto& o){o.boundaries.prebufferCallerReturnRva=0;},"prebuffer pin required");InvalidCase([](auto& o){o.files.main.expectedSha256={};},"file hash required");InvalidCase([](auto& o){o.files.ready=true;},"file Ready rejected");
 auto fractional=first;fractional.commit.committedBeforeIndex.rawSequenceValue="0.000";Check(ValidateObservation(fractional),"exact zero fraction accepted");
 Key receipt{};const auto privateRoot=root/L"store";
 {
  Store store(privateRoot,native);auto stored=store.Prepare(first);Check(stored.code==Code::Stored&&stored.record.has_value(),"first SQLite store");receipt=stored.record->receiptId;Check(Nonzero(receipt),"CSPRNG receipt nonzero");Check(stored.record->historicalFileGenerationOnly&&!stored.record->nativeBytesArchived&&!stored.record->nativeSaveCorrespondence&&!stored.record->crashRecoveryComplete&&!stored.record->serverWalletValidated&&!stored.record->wholeActorReady,"historical metadata flags");
  auto duplicate=store.Prepare(first);Check(duplicate.code==Code::Duplicate&&duplicate.record->receiptId==receipt,"exact duplicate immutable receipt");Check(store.LookupReceipt(receipt).code==Code::Stored,"receipt lookup");Check(store.LookupFrontier(first.context.world,first.context.player,1,1).record->observation.pendingRow.sequence==0,"sequence zero lookup");Check(store.LookupReceipt(Key{99}).code==Code::Missing,"unknown receipt missing");Check(store.LookupFrontier(Key{99},first.context.player,1,1).code==Code::Missing,"wrong world missing");Check(store.LookupFrontier(first.context.world,Key{99},1,1).code==Code::Missing,"wrong player missing");Check(store.LookupFrontier(first.context.world,first.context.player,2,1).code==Code::Missing,"wrong incarnation missing");Check(store.LookupFrontier(first.context.world,first.context.player,1,0).code==Code::Missing,"valid zero frontier lookup does not fabricate an unrecorded checkpoint");
  Check(store.CheckResumeParent(receipt)==Code::Stored,"current exact receipt eligible for early resume check");Check(store.CheckResumeParent(Key{})==Code::InvalidInput,"empty early resume receipt rejected");Check(store.CheckResumeParent(Key{99})==Code::Missing,"unknown early resume receipt has no fallback");
  auto changed=first;changed.privateReadback.fields[1].values[0].bits=std::bit_cast<std::uint64_t>(101.0);RehashPrivate(changed);Check(store.Prepare(changed).code==Code::Conflict,"same ordinal different private content conflict");changed=first;changed.files.main.expectedSha256[1]=1;Check(store.Prepare(changed).code==Code::Conflict,"same ordinal different file hash conflict");
  auto originFork=second;originFork.frontier.character.affinity.configurationRevision=2;Rebind(originFork);Check(ValidateObservation(originFork),"alternate origin shape valid");Check(store.Prepare(originFork).code==Code::Conflict,"immutable origin conflict");
  auto fork=second;fork.frontier.trades[0].quote.nativeInputFingerprint[1]=1;Rebind(fork);Check(ValidateObservation(fork),"alternate prefix shape valid");Check(store.Prepare(fork).code==Code::Conflict,"frontier prefix fork conflict");
  auto repeatedSave=first;SetSequence(repeatedSave,1);repeatedSave.ticket.generation[1]=1;repeatedSave.files.ticket=repeatedSave.ticket;repeatedSave.files.main.expectedSha256[1]=1;repeatedSave.privateReadback.fields[0].values[0].bits=std::bit_cast<std::uint64_t>(899.0);RehashPrivate(repeatedSave);Check(ValidateObservation(repeatedSave),"same frontier later native save shape");auto repeat=store.Prepare(repeatedSave);Check(repeat.code==Code::Stored&&repeat.record->receiptId!=receipt,"same frontier new sequence persisted");Check(store.LookupFrontier(first.context.world,first.context.player,1,1).code==Code::Conflict,"ambiguous frontier never chooses generation");Check(store.LookupNativeRow(first.context.world,first.context.player,1,first.pendingRow).record->receiptId==receipt,"exact old catalog row lookup");Check(store.LookupNativeRow(first.context.world,first.context.player,1,repeatedSave.pendingRow).record->receiptId==repeat.record->receiptId,"exact later catalog row lookup");Check(store.Prepare(repeatedSave).code==Code::Duplicate,"later generation duplicate");auto generationConflict=repeatedSave;generationConflict.files.settings.expectedSha256[1]=1;Check(store.Prepare(generationConflict).code==Code::Conflict,"same native generation changed payload conflict");auto nativeMissing=repeatedSave.pendingRow;nativeMissing.sequence=9;Check(store.LookupNativeRow(first.context.world,first.context.player,1,nativeMissing).code==Code::Missing,"uncheckpointed catalog generation no fallback");auto rowMismatch=repeatedSave.pendingRow;rowMismatch.index=9;rowMismatch.relativeMainPath=rowMismatch.slot+"/manual_9.save";Check(store.LookupNativeRow(first.context.world,first.context.player,1,rowMismatch).code==Code::Conflict,"same sequence different actual row denied");auto queryBad=repeatedSave.pendingRow;queryBad.relativeMainPath="../manual_0.save";Check(store.LookupNativeRow(first.context.world,first.context.player,1,queryBad).code==Code::InvalidInput,"query path grammar denied");
  Check(store.CheckResumeParent(receipt)==Code::Conflict,"older save rejected even at same trade frontier");Check(store.CheckResumeParent(repeat.record->receiptId)==Code::Stored,"later exact save eligible without choosing another row");
  auto next=store.Prepare(second);Check(next.code==Code::Stored,"extending next ordinal stored");Check(store.Prepare(first).code==Code::Duplicate,"old duplicate before monotonic check");Check(store.LookupReceipt(receipt).record->fingerprint==stored.record->fingerprint,"previous good record preserved");Check(next.record->observation.commit.worldJobId==0&&next.record->observation.commit.indexJobId==1,"actual zero world job preserved");
  Check(store.CheckResumeParent(repeat.record->receiptId)==Code::Conflict,"new trade checkpoint supersedes previous early check");Check(store.CheckResumeParent(next.record->receiptId)==Code::Stored,"latest receipt remains eligible after extended frontier");
  auto ordinalRegression=first;SetSequence(ordinalRegression,3);Check(store.Prepare(ordinalRegression).code==Code::Conflict,"ordinal regression despite newer native sequence rejected");auto sequenceRegression=first;SetSequence(sequenceRegression,0);Check(store.Prepare(sequenceRegression).code==Code::Duplicate,"old exact zero sequence remains duplicate");
  Raw raw(privateRoot/L"client-checkpoint.sqlite3");Reject([&]{raw.Sql("UPDATE observations SET ordinal=3");},"immutable update blocked");Reject([&]{raw.Sql("DELETE FROM observations");},"immutable delete blocked");Check(raw.Count("SELECT count(*) FROM observations")==3,"immutable rows retained");
 }
 {
  Store reopened(privateRoot,native);const auto got=reopened.LookupReceipt(receipt);Check(got.code==Code::Stored&&got.record->observation.pendingRow.sequence==0,"reopen sequence zero");Check(Encode(got.record->observation)==bytes,"all observation DATA reopened exact");Check(!std::filesystem::exists(native/L"saveslot_4/manual_0.save"),"no native bytes fabricated");std::ofstream(native/L"unrelated.fixture")<<"changed native contents";Check(reopened.LookupReceipt(receipt).code==Code::Stored,"lookup does not claim current native file validity");
 }
 const auto otherNative=root/L"other-native";std::filesystem::create_directories(otherNative);Reject([&]{Store wrong(privateRoot,otherNative);},"profile root mismatch rejected");Reject([&]{Store nested(native/L"meta",native);},"native nested metadata rejected");Reject([&]{Store slot(root/L"saveslot_0/meta",native);},"slot metadata rejected");
 {
  Store newest(root/L"newest",native);Check(newest.Prepare(second).code==Code::Stored,"first captured ordinal may exceed one");Check(newest.Prepare(first).code==Code::Conflict,"missing old ordinal rejected");
 }
 const auto rollbackRoot=root/L"rollback";
 {
  Store rollback(rollbackRoot,native);Raw raw(rollbackRoot/L"client-checkpoint.sqlite3");raw.Sql("CREATE TRIGGER fixture_abort BEFORE INSERT ON observations BEGIN SELECT RAISE(ABORT,'fixture'); END;");Check(rollback.Prepare(first).code==Code::StorageFailure,"injected insert failure retained");Check(raw.Count("SELECT count(*) FROM origins")==0&&raw.Count("SELECT count(*) FROM observations")==0,"transaction rolled origin and record back");raw.Sql("DROP TRIGGER fixture_abort;");Check(rollback.Prepare(first).code==Code::Stored,"successful retry after rollback");
 }
 const auto corruptRoot=root/L"corrupt";Key corruptReceipt{};
 {Store corrupt(corruptRoot,native);corruptReceipt=corrupt.Prepare(first).record->receiptId;}
 {Raw raw(corruptRoot/L"client-checkpoint.sqlite3");raw.Sql("DROP TRIGGER checkpoint_no_update;UPDATE observations SET payload=zeroblob(length(payload));");}
 {Store corrupt(corruptRoot,native);Check(corrupt.LookupReceipt(corruptReceipt).code==Code::Corrupt,"corrupt payload rejected on reopen");Check(corrupt.CheckResumeParent(corruptReceipt)==Code::Corrupt,"corrupt selected payload cannot pass early resume check");Check(corrupt.Prepare(first).code==Code::Corrupt,"corrupt previous receipt not overwritten");}
 {
  std::map<Key,std::pair<std::uint64_t,std::uint64_t>> before{{Key{1},{7,0}}},after;
  Check(SameHeldInventory(before,after),"empty resumed anchor equals a sold-out zero entry");
  before[Key{1}]={7,1};Check(!SameHeldInventory(before,after),"positive holdings cannot disappear across resume epochs");
  after[Key{1}]={8,1};Check(!SameHeldInventory(before,after),"held issuer generation cannot change across resume epochs");
  after[Key{1}]={7,1};Check(SameHeldInventory(before,after),"same positive resource position is retained");
  after[Key{2}]={3,1};Check(!SameHeldInventory(before,after),"extra positive position cannot be hidden by sparse comparison");
 }
 const auto explicitRoot=root/L"explicit-resume";
 {
  Store store(explicitRoot,native);const auto parent=store.Prepare(first);auto later=first;SetSequence(later,1);later.privateReadback.fields[0].values[0].bits=std::bit_cast<std::uint64_t>(950.0);RehashPrivate(later);const auto newer=store.Prepare(later);
  const auto history=store.ResolveHistory(parent.record->receiptId);
  Check(store.SelectExplicitResumeParent(Key{},history.history->journals)==Code::InvalidInput,"explicit resume requires exact receipt");
  auto changed=history.history->journals;changed[0].fingerprint[0]^=1;
  Check(store.SelectExplicitResumeParent(parent.record->receiptId,changed)==Code::Conflict,"explicit selection cannot omit or change a journal");
  Check(store.CheckResumeParent(newer.record->receiptId)==Code::Stored,"rejected explicit selection preserves current save");
  Check(store.SelectExplicitResumeParent(parent.record->receiptId,history.history->journals)==Code::Stored,"explicit owner choice can resume same-frontier older native save");
  Check(store.CheckResumeParent(parent.record->receiptId)==Code::Stored,"explicitly selected parent becomes eligible");
  Check(Encode(store.LookupReceipt(newer.record->receiptId).record->observation)==Encode(later),"explicit selection preserves newer native observation exactly");
  auto traded=second;SetSequence(traded,2);Check(store.Prepare(traded).code==Code::Stored,"new trade advances explicit branch");
  Check(store.SelectExplicitResumeParent(parent.record->receiptId,history.history->journals)==Code::Conflict,"explicit selection cannot erase subsequent shared trades");
 }
 const auto recoveryRoot=root/L"recovery";Key recoveryParent{},recoveryLater{};
 {
  Store store(recoveryRoot,native);recoveryParent=store.Prepare(first).record->receiptId;
  auto later=first;SetSequence(later,1);later.privateReadback.fields[0].values[0].bits=std::bit_cast<std::uint64_t>(800.0);RehashPrivate(later);recoveryLater=store.Prepare(later).record->receiptId;
  const auto history=store.ResolveHistory(recoveryParent);Check(history.code==Code::Stored,"recovery ancestry read");
  Check(store.SelectRecoveryParent(recoveryParent,Key{},history.history->journals)==Code::InvalidInput,"recovery requires world generation");
  auto changedInventory=history.history->journals;changedInventory[0].fingerprint[0]^=1;
  Check(store.SelectRecoveryParent(recoveryParent,Key{77},changedInventory)==Code::Conflict,"changed journal inventory cannot select old save");
  Check(store.CheckResumeParent(recoveryLater)==Code::Stored,"failed selection retains latest");
  Raw raw(recoveryRoot/L"client-checkpoint.sqlite3");raw.Sql("CREATE TRIGGER fixture_recovery_abort BEFORE INSERT ON recovery_selections BEGIN SELECT RAISE(ABORT,'fixture');END;");
  Check(store.SelectRecoveryParent(recoveryParent,Key{77},history.history->journals)==Code::StorageFailure,"selection failure rolls back");
  Check(store.CheckResumeParent(recoveryLater)==Code::Stored,"failed transaction leaves current save eligible");raw.Sql("DROP TRIGGER fixture_recovery_abort;");
  Check(store.SelectRecoveryParent(recoveryParent,Key{77},history.history->journals)==Code::Stored,"same complete frontier selects old save");
  Check(store.CheckResumeParent(recoveryParent)==Code::Stored&&store.CheckResumeParent(recoveryLater)==Code::Conflict,"only selected parent becomes current");
  Check(Encode(store.LookupReceipt(recoveryLater).record->observation)==Encode(later),"later immutable save remains exact");
  Check(raw.Count("SELECT count(*) FROM observations")==2&&raw.Count("SELECT count(*) FROM recovery_selections")==1,"selection preserves observations and records audit");
 }
 {
  Store store(recoveryRoot,native);Check(store.CheckResumeParent(recoveryParent)==Code::Stored,"recovery head survives reopen");
  Check(store.LookupReceipt(recoveryLater).code==Code::Stored,"later history remains available after reopen");
  auto advanced=first;SetSequence(advanced,3);advanced.privateReadback.fields[0].values[0].bits=std::bit_cast<std::uint64_t>(700.0);RehashPrivate(advanced);
  auto next=store.Prepare(advanced);Check(next.code==Code::Stored&&store.CheckResumeParent(next.record->receiptId)==Code::Stored,"new native save advances selected history");
  Check(store.CheckResumeParent(recoveryParent)==Code::Conflict,"old parent superseded within recovered branch");
  auto traded=second;SetSequence(traded,4);Check(store.Prepare(traded).code==Code::Stored,"later trade extends recovered branch");
  const auto history=store.ResolveHistory(recoveryParent);Check(store.SelectRecoveryParent(recoveryParent,Key{78},history.history->journals)==Code::Conflict,"later trades cannot be erased by recovery selection");
 }
 std::cout<<"client checkpoint store: "<<checks<<" checks PASS\n";return 0;
 }catch(const std::exception& e){std::cerr<<"client checkpoint store failed after "<<checks<<": "<<e.what()<<"\n";return 1;}catch(...){std::cerr<<"client checkpoint store failed after "<<checks<<": fixed invariant\n";return 1;}}
