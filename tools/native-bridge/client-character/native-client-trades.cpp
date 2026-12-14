#include "native-client-trades.hpp"
#include "../ledger/stock-swap.hpp"
#include "../gameplay/action-json.hpp"
#include <bcrypt.h>
#include "client-custody-protocol.hpp"
#include "../ledger/opening-shares.hpp"
#include "native-owner-reductions.hpp"
#include "stock-order-interruption.hpp"
#include "native-character-journals.hpp"
#include "unowned-company-removal.hpp"
#include "../gameplay/native-host-stock-guard.hpp"
#include "../gameplay/native-market.hpp"
#include "../gameplay/native-market-availability.hpp"
#include "../gameplay/native-exact-exchange.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <charconv>
#include <limits>
#include <bit>
#include <set>
#include "../day-transition/native-guest-company-delete.hpp"

namespace stonks::clienttrades {
using namespace YYTK;using namespace Aurie;
namespace {
enum class Phase {WaitingCharacter,Register,AwaitRegister,Idle,Checkpoint,Quote,AwaitQuote,Reserve,Execute,AwaitExecute,RetryExecute,Resolve,Recovery};
const char* Name(Phase p){switch(p){
#define P(n) case Phase::n:return #n
    P(WaitingCharacter);P(Register);P(AwaitRegister);P(Idle);P(Checkpoint);P(Quote);P(AwaitQuote);P(Reserve);P(Execute);P(AwaitExecute);P(RetryExecute);P(Resolve);P(Recovery);
#undef P
    }return "Recovery";}
bool Numeric(const RValue& v){return v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64;}
bool Same(const titlemenu::ClientLocalAuthority& a,const game::JoinBootstrap& b){return a.session==b.session&&a.player==b.player&&a.remoteWorld==b.permit.world&&a.remoteHost==b.permit.host&&a.incarnation==b.permit.incarnation&&a.configurationRevision==b.permit.configurationRevision&&a.connectionGeneration==b.connectionGeneration;}
}
struct NativeClientTrades::Impl {
    YYTKInterface* engine;AurieModule* module=nullptr;bool steam;game::NativeSessionBridge* session;Callbacks callbacks;
    std::unique_ptr<clientwallet::NativeClientTradeWallet> wallet;DWORD thread=0;Phase phase=Phase::WaitingCharacter;
    std::optional<clientcharacter::LocalCharacter> character;std::optional<clientcustody::Registration> registration;
    struct Order {unsigned slot=0;std::int64_t delta=0,window=-1;custody::Key issuer{};std::uint64_t generation=0,offerId=0,offerTotal=0;};
    // Exchange Deal is one local instruction. Only the current row may own
    // an escrow, journal or receipt. A reconnect never submits the tail.
    struct BasketRow {unsigned slot;std::int64_t delta;std::uint64_t generation;double price;};
    struct Basket {
        std::int64_t window;
        std::vector<BasketRow> rows;
        unsigned next=0,filled=0;
        std::string firstError;
    };
    std::optional<Basket> basket;
    std::optional<Order> order;std::optional<custody::Quote> quote;std::optional<custody::Receipt> receipt;
    std::optional<custody::Key> tradeCheckpoint;
    std::optional<stockinterruption::Anchor> orderAnchor;
    std::uint64_t pendingRequest=0,nextAttempt=0,nextUiObservation=0;unsigned quoteRetries=0;std::string previousDiagnostic,previousUiDiagnostic;
    bool shareTraceChecked=false,shareTraceEnabled=false;unsigned shareTraceChanges=0;
    struct ShareTrace {std::array<std::uint64_t,30> held{};double cash=0;const char* stage="initial";std::int64_t controller=-1;};
    std::optional<ShareTrace> shareTrace;
    enum class AllocationStage {Status,AwaitStatus,Plan,Save,AwaitSave,Quote,AwaitQuote,Execute,AwaitExecute,Recover,AwaitRecover};
    static const char* AllocationName(AllocationStage stage) {
        switch(stage) {
#define S(n) case AllocationStage::n:return #n
            S(Status);S(AwaitStatus);S(Plan);S(Save);S(AwaitSave);S(Quote);S(AwaitQuote);S(Execute);S(AwaitExecute);S(Recover);S(AwaitRecover);
#undef S
        }
        return "Unknown";
    }
    struct Allocation {
        AllocationStage stage=AllocationStage::Status;std::uint64_t request=0,started=0,retryAt=0;
        std::optional<clientcustody::Status> status;std::optional<ownerrelease::Reduction> reduction;
        std::optional<custody::Key> generation;std::optional<clientcheckpointstore::Record> checkpoint;
        std::optional<ownerrelease::Record> record;std::array<std::uint64_t,30> observed{};
    };
    std::optional<Allocation> allocation;std::optional<std::array<std::uint64_t,30>> observedAllocation;
    bool allocationFault=false;
    bool allocationProbeDone=false;std::optional<double> allocationProbeDate;std::uint64_t allocationProbeStarted=0;
    bool AllocationBusy()const noexcept{return allocation.has_value()||allocationFault;}
    bool AllocationReady()const{return !callbacks.allocationReady||callbacks.allocationReady();}
    std::array<std::uint64_t,30> NativeHoldings(){std::array<std::uint64_t,30> result{};auto value=ReadGlobal("company_ac");std::size_t size=0;
        ClosureNeed(value.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(value,size))&&size>=result.size()&&size<=4096);
        for(unsigned i=0;i<result.size();++i){RValue* cell=nullptr;ClosureNeed(AurieSuccess(engine->GetArrayEntry(value,i,cell))&&cell);const auto n=ClosureNumber(*cell);ClosureNeed(n>=0&&std::floor(n)==n);result[i]=static_cast<std::uint64_t>(n);}return result;
    }
    std::filesystem::path ReleaseRoot(){const auto root=clientjournal::RootForIncarnation(callbacks.journalRoot,character->affinity.incarnation);ClosureNeed(root.has_value());return ownerrelease::Root(*root);}
    void RefreshAllocationUi(const std::array<std::uint64_t,30>& held){const auto window=Exchange();if(!window)return;
        auto cached=engine->CallBuiltin("variable_instance_get",{*window,RValue("comp_ac_start")});std::size_t size=0;
        ClosureNeed(cached.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(cached,size))&&size>=held.size()&&size<=4096);
        bool changed=false;for(unsigned i=0;i<held.size();++i){RValue* cell=nullptr;ClosureNeed(AurieSuccess(engine->GetArrayEntry(cached,i,cell))&&cell);if(ClosureNumber(*cell)!=static_cast<double>(held[i]))changed=true;}if(!changed)return;
        // Detached presentation array: the original cache can alias globals.
        // Preserve the user's basket and private FSA measurements unchanged.
        auto next=engine->CallBuiltin("array_create",{RValue(static_cast<double>(size)),RValue(0.0)});
        for(std::size_t i=0;i<size;++i){RValue *from=nullptr,*to=nullptr;ClosureNeed(AurieSuccess(engine->GetArrayEntry(cached,i,from))&&from&&AurieSuccess(engine->GetArrayEntry(next,i,to))&&to);ClosureNumber(*from);*to=i<held.size()?RValue(static_cast<double>(held[i])):*from;}
        engine->CallBuiltin("variable_instance_set",{*window,RValue("comp_ac_start"),next});ClosureNeed(NativeHoldings()==held);
    }
    void CheckAllocationSource(const clientcheckpointstore::Record& r,const Allocation& a){
        const auto& o=r.observation;const auto& c=o.context;const auto fp=clientcheckpointstore::FingerprintObservation(o);
        ClosureNeed(a.generation&&o.ticket.generation==*a.generation&&fp&&*fp==r.fingerprint&&clientcheckpointstore::ValidateObservation(o)
            &&clientwallet::SameCharacter(o.frontier.character,*character)&&c.world==Context().world&&c.session==Context().session&&c.player==Context().player&&c.incarnation==character->affinity.incarnation);
        const auto field=std::find_if(o.privateReadback.fields.begin(),o.privateReadback.fields.end(),[](const auto& f){return f.name=="company_ac";});
        ClosureNeed(field!=o.privateReadback.fields.end()&&field->array&&field->values.size()>=30);
        for(unsigned i=0;i<30;++i){const auto& n=field->values[i];ClosureNeed((n.kind==0||n.kind==7||n.kind==10)&&std::bit_cast<double>(n.bits)==static_cast<double>(a.observed[i]));}
    }
    void TickAllocation(){
        if(allocationFault||!WalletQuiet()||ClosureBusy())return;
        if(!allocation&&!AllocationReady())return;
        const auto frame=callbacks.allocationWorld?callbacks.allocationWorld():std::nullopt;
        const auto applied=callbacks.currentWorld?callbacks.currentWorld():std::nullopt;
        ClosureNeed(frame&&applied&&frame->world==Context().world&&frame->session==Context().session&&clientworld::Validate(*frame));
        // The live custody table can already reflect a split while the
        // private save is still replaying earlier days. Never infer an owner
        // sale from two different dates or supplies.
        const bool sameRegistry=std::floor(frame->clock.nativeDate)==std::floor(applied->clock.nativeDate)
            &&frame->companies.size()==applied->companies.size()&&std::equal(frame->companies.begin(),frame->companies.end(),applied->companies.begin(),[](const auto& a,const auto& b){return a.slot==b.slot&&a.generation==b.generation&&a.issued==b.issued&&a.name==b.name&&a.liquidation==b.liquidation;});
        // A host merger can reach custody before its local original effect.
        // Let that existing disposition path finish before comparing LONGs.
        // An already durable release intent must still recover its exact quote.
        if(!sameRegistry&&(!allocation||!allocation->record)){
            if(allocation&&allocation->request&&!session->TakeNativeActionResultFor(allocation->request))return;
            allocation.reset();observedAllocation.reset();return;
        }
        if(!allocation){const auto held=NativeHoldings();if(observedAllocation&&*observedAllocation==held)return;
            allocation=Allocation{};allocation->started=GetTickCount64();allocation->observed=held;
        }
        auto& a=*allocation;const auto now=GetTickCount64();ClosureNeed(now>=a.started&&now-a.started<180000);if(now<a.retryAt)return;
        if(callbacks.passiveAllocationProbe&&!allocationProbeDone){
            if(!allocationProbeDate){allocationProbeDate=applied->clock.nativeDate;allocationProbeStarted=now;
                if(callbacks.log)callbacks.log("native_passive_allocation_probe holding_status=1 financial_writes=0");}
            const bool advanced=applied->clock.nativeDate>*allocationProbeDate;
            if(!advanced&&now-allocationProbeStarted<15000)return;
            allocationProbeDone=true;
            if(callbacks.log)callbacks.log(std::string("native_passive_allocation_probe native_day_advanced=")+(advanced?"1":"0")+" financial_writes=0");
        }
        const auto refresh=[&](){a.stage=AllocationStage::Status;a.request=0;a.status.reset();a.reduction.reset();a.record.reset();a.retryAt=now+250;};
        if(a.request){const auto response=session->TakeNativeActionResultFor(a.request);if(!response)return;a.request=0;
            ClosureNeed(Same(character->affinity,response->source));
            if(response->delivery!=game::NativeActionDelivery::Receipt){if(a.record){a.stage=AllocationStage::Recover;a.retryAt=now+500;}else refresh();return;}
            if(a.stage==AllocationStage::AwaitStatus){a.status=clientcustody::ReadStatus(response->json,Context(),character->affinity.incarnation);ClosureNeed(a.status.has_value());a.stage=AllocationStage::Plan;}
            else if(a.stage==AllocationStage::AwaitQuote){ClosureNeed(a.reduction&&a.status&&a.checkpoint);const auto q=clientcustody::ReadQuote(response->json,Context());
                if(!q){const auto error=clientcustody::ReadError(response->json);ClosureNeed(error&&(*error=="market_closed"||*error=="custody_stale_quote_request"||*error=="custody_world_not_ready"));refresh();return;}
                const auto& p=*a.reduction;ClosureNeed(q->incarnation==character->affinity.incarnation&&q->issuer==p.issuer&&q->generation==p.generation&&q->side==custody::Side::Sell&&q->quantity==p.before-p.after&&q->playerRevision==a.status->revisions.playerRevision&&q->marketRevision==a.status->revisions.marketRevision);
                // Personal days may continue while only a release quote is in
                // flight. Never bind its old saved quantity to changed LONGs.
                if(NativeHoldings()!=a.observed){refresh();return;}
                CheckAllocationSource(*a.checkpoint,a);ownerrelease::Record r;r.checkpoint=a.checkpoint->receiptId;r.checkpointFingerprint=a.checkpoint->fingerprint;r.slot=p.slot;r.before=p.before;r.after=p.after;r.quote=*q;
                const auto prior=ownerrelease::Read(ReleaseRoot(),Context());ClosureNeed(prior&&prior->size()<128&&ownerrelease::Valid(r)&&ownerrelease::Write(ReleaseRoot(),r));a.record=r;a.stage=AllocationStage::Execute;
            }else{ClosureNeed(a.record&&(a.stage==AllocationStage::AwaitExecute||a.stage==AllocationStage::AwaitRecover));const auto receipt=clientcustody::ReadReceipt(response->json,a.record->quote);
                if(!receipt){const auto error=clientcustody::ReadError(response->json);ClosureNeed(a.stage==AllocationStage::AwaitRecover&&error&&*error=="custody_receipt_missing");a.stage=AllocationStage::Execute;}
                else{a.record->receipt=*receipt;ClosureNeed(ownerrelease::Valid(*a.record)&&ownerrelease::Write(ReleaseRoot(),*a.record));
                    if(callbacks.log)callbacks.log(std::string("native_live_allocation_release committed=")+(receipt->custodyCommitted?"1":"0")+" quantity="+std::to_string(a.record->quote.quantity)+" native_financial_writes=0 checkpoint_before_execute=1");refresh();return;}
            }
        }
        if(a.stage==AllocationStage::Plan){ClosureNeed(a.status.has_value());if(frame->economicRevision<a.status->revisions.marketRevision)return;
            a.observed=NativeHoldings();const auto reductions=NativeOwnerReductions(Context(),character->affinity.incarnation,*a.status,*frame,a.observed);ClosureNeed(reductions.has_value());
            if(reductions->empty()){if(registration){registration->playerRevision=a.status->revisions.playerRevision;registration->worldRevision=a.status->revisions.worldRevision;registration->marketRevision=a.status->revisions.marketRevision;}
                RefreshAllocationUi(a.observed);observedAllocation=a.observed;allocation.reset();return;}
            a.reduction=reductions->front();a.checkpoint.reset();a.generation.reset();a.stage=AllocationStage::Save;
        }
        if(a.stage==AllocationStage::Save){ClosureNeed(callbacks.beginAllocationCheckpoint&&callbacks.allocationCheckpoint);if(CheckpointBusy())return;
            // This is the original save path. It captures cash/holdings already
            // changed by native gameplay, never a synthetic wallet adjustment.
            if(NativeHoldings()!=a.observed){refresh();return;}a.generation=callbacks.beginAllocationCheckpoint(*character);if(a.generation)a.stage=AllocationStage::AwaitSave;return;
        }
        if(a.stage==AllocationStage::AwaitSave){a.checkpoint=callbacks.allocationCheckpoint(*character,*a.generation);if(!a.checkpoint)return;
            CheckAllocationSource(*a.checkpoint,a);if(NativeHoldings()!=a.observed){refresh();return;}a.stage=AllocationStage::Quote;
        }
        if(a.stage==AllocationStage::Status){const auto id=session->SubmitNativeAction(clientcustody::StatusRequest(character->affinity.incarnation));if(id){a.request=*id;a.stage=AllocationStage::AwaitStatus;}}
        else if(a.stage==AllocationStage::Quote){ClosureNeed(a.reduction&&a.status&&a.checkpoint);if(frame->clock.marketClosed)return;
            if(NativeHoldings()!=a.observed){refresh();return;}const auto& p=*a.reduction;
            const auto id=session->SubmitNativeAction(clientcustody::QuoteRequest(p.issuer,custody::Side::Sell,p.before-p.after,character->affinity.incarnation,a.status->revisions.playerRevision,a.status->revisions.marketRevision));if(id){a.request=*id;a.stage=AllocationStage::AwaitQuote;}}
        else if(a.stage==AllocationStage::Execute||a.stage==AllocationStage::Recover){ClosureNeed(a.record.has_value());const bool recover=a.stage==AllocationStage::Recover;
            const auto id=session->SubmitNativeAction(recover?clientcustody::RecoverRequest(a.record->quote):clientcustody::ExecuteRequest(a.record->quote));if(id){a.request=*id;a.stage=recover?AllocationStage::AwaitRecover:AllocationStage::AwaitExecute;}}
    }
    void ObservePersonalShares(const char* stage)noexcept{try{
        if(!thread||GetCurrentThreadId()!=thread||!stage||!character||!callbacks.log||shareTraceChanges>=4)return;
        if(!shareTraceChecked){shareTraceChecked=true;std::array<wchar_t,1024> image{};const auto n=GetModuleFileNameW(nullptr,image.data(),static_cast<DWORD>(image.size()));
            if(n&&n<image.size()){const auto root=std::filesystem::path(std::wstring(image.data(),n)).parent_path();const auto flag=root/L"native-personal-share-trace.enabled";
                const auto a=GetFileAttributesW(flag.c_str());shareTraceEnabled=!steam&&root.filename()==L"smoke-gog-corpsource"&&a!=INVALID_FILE_ATTRIBUTES&&!(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));}
        }
        if(!shareTraceEnabled)return;const auto current=callbacks.currentCharacter?callbacks.currentCharacter():std::nullopt;const auto joined=session->GetJoinBootstrap();
        if(!current||!joined||!Same(current->affinity,*joined)||current->affinity!=character->affinity||current->controller!=character->controller)return;
        ShareTrace next;next.cash=ClosureNumber(ReadGlobal("money"));next.stage=stage;next.controller=current->controller;
        auto held=ReadGlobal("company_ac");std::size_t size=0;ClosureNeed(held.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(held,size))&&size>=next.held.size()&&size<=4096);
        for(unsigned i=0;i<next.held.size();++i){RValue* cell=nullptr;ClosureNeed(AurieSuccess(engine->GetArrayEntry(held,i,cell))&&cell);const auto q=ClosureNumber(*cell);ClosureNeed(q>=0&&std::floor(q)==q);next.held[i]=static_cast<std::uint64_t>(q);}
        if(!shareTrace||shareTrace->controller!=next.controller)callbacks.log("native_personal_share_trace armed=1 max_changed_intervals=4 native_writes=0");
        else if(shareTrace->held!=next.held){++shareTraceChanges;for(unsigned i=0;i<next.held.size();++i)if(shareTrace->held[i]!=next.held[i])callbacks.log(
            std::string("native_personal_share_change previous=")+shareTrace->stage+" current="+next.stage+" slot="+std::to_string(i)
            +" before="+std::to_string(shareTrace->held[i])+" after="+std::to_string(next.held[i])+" cash_before="+std::to_string(shareTrace->cash)
            +" cash_after="+std::to_string(next.cash)+" phase="+Name(phase)+" native_writes=0");}
        shareTrace=next;
    }catch(...){/* Diagnostic failures grant no write or recovery authority. */}}
    struct Closing {custody::Key issuer{};std::uint64_t generation=0,request=0;unsigned slot=0;std::optional<clientcustody::CompanyClosure> response;bool verifyingUnowned=false;};
    std::optional<Closing> closing;std::set<custody::Key> closedIssuers;bool closureFault=false;
    const char* closureStage="idle";bool closureMutationStarted=false,closureSharesReturned=false,closureDeleteReturned=false;
    void LogClosureFailure(){if(callbacks.log)callbacks.log(std::string("native_company_closure failed=1 replay_forbidden=1 stage=")+closureStage
        +" mutation_started="+std::to_string(closureMutationStarted)+" shares_returned="+std::to_string(closureSharesReturned)+" delete_returned="+std::to_string(closureDeleteReturned));}
    static std::string KeyHex(const auto& key){constexpr char h[]="0123456789abcdef";std::string out;for(auto b:key){out+=h[b>>4];out+=h[b&15];}return out;}
    void ClosureNeed(bool yes){if(!yes)throw 1;}
    bool ClosureBusy()const noexcept{return closing.has_value()||closureFault;}
    bool WalletQuiet()const noexcept{return !swap.locked&&phase==Phase::Idle&&!order&&!quote&&!receipt&&!pendingRequest&&!wallet->BlocksNativeTrading()&&wallet->CanShutdown();}
    bool TradeQuiet()const noexcept{return WalletQuiet()&&!AllocationBusy();}
    double ClosureNumber(const RValue& v){ClosureNeed(Numeric(v));const auto n=v.ToDouble();ClosureNeed(std::isfinite(n)&&std::abs(n)<=static_cast<double>(custody::Max));return n;}
    RValue ClosureCell(const char* name,unsigned slot){auto a=ReadGlobal(name);RValue* v=nullptr;ClosureNeed(a.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArrayEntry(a,slot,v))&&v);return *v;}
    void ClosureSet(const char* name,unsigned slot,const RValue& value){auto a=ReadGlobal(name);RValue* v=nullptr;ClosureNeed(a.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArrayEntry(a,slot,v))&&v);*v=value;Global(name,a);}
#include "native-opening-shares.inc"
    std::string ClosureWatermark(){ClosureNeed(character.has_value());auto exists=engine->CallBuiltin("variable_global_exists",{RValue("stonks_mp_company_closure_watermark")});
        std::string value;if(exists.ToBoolean()){auto v=ReadGlobal("stonks_mp_company_closure_watermark");ClosureNeed(v.m_Kind==VALUE_STRING);value=v.ToString();}
        const auto prefix="NCM1:"+KeyHex(character->affinity.remoteWorld)+":"+KeyHex(character->affinity.player)+":"+std::to_string(character->affinity.incarnation)+":";
        if(value.empty())return prefix;ClosureNeed(value.starts_with(prefix)&&value.size()<=prefix.size()+4096*65&&(value.size()-prefix.size())%65==0);
        for(auto i=prefix.size();i<value.size();i+=65){for(unsigned j=0;j<64;++j)ClosureNeed((value[i+j]>='0'&&value[i+j]<='9')||(value[i+j]>='a'&&value[i+j]<='f'));ClosureNeed(value[i+64]==';');}return value;
    }
    bool PrepareClosures(const clientworld::Snapshot& incoming){if(closureFault)return false;if(closing)return false;
        const auto previous=callbacks.currentWorld?callbacks.currentWorld():std::nullopt;
        if(!previous)return true;ClosureNeed(incoming.world==previous->world&&incoming.session==previous->session);
        for(const auto& before:previous->companies){if(before.liquidation==1||before.name.empty()||!before.generation)continue;
            const auto now=std::find_if(incoming.companies.begin(),incoming.companies.end(),[&](const auto& c){return c.slot==before.slot;});
            if(now!=incoming.companies.end()&&now->generation==before.generation&&now->liquidation!=1&&!now->name.empty())continue;
            const auto issuer=gameplay::FreshWorldIssuer(incoming.world,before.slot,before.generation);if(closedIssuers.contains(issuer))continue;
            if(!character||!TradeQuiet()||CheckpointBusy())return false;
            const auto request=session->SubmitNativeAction(clientcustody::CompanyClosureRequest(character->affinity.incarnation,issuer,before.generation));
            if(!request)return false;closureStage="await_receipt";closureMutationStarted=closureSharesReturned=closureDeleteReturned=false;
            closing=Closing{issuer,before.generation,*request,before.slot,{}};Status("Settling a company closure...");return false;
        }return true;
    }
    std::array<double,5> ClosureExposure(){ClosureNeed(closing.has_value());std::array<double,5> result{};unsigned index=0;
        for(const char* name:{"company_ac","company_short","company_short_borrowed","company_pending_shares","company_pending_own"})result[index++]=ClosureNumber(ClosureCell(name,closing->slot));return result;
    }
    void PollClosure(){if(closureFault||!closing)return;ClosureNeed(character.has_value());
        if(closing->verifyingUnowned&&!closing->request){const auto id=session->SubmitNativeAction(clientcustody::StatusRequest(character->affinity.incarnation));if(id)closing->request=*id;return;}
        if(!closing->request)return;const auto received=session->TakeNativeActionResultFor(closing->request);if(!received)return;
        closing->request=0;ClosureNeed(character&&Same(character->affinity,received->source));
        // A lost response is retried read-only; no native effect has started.
        if(received->delivery!=game::NativeActionDelivery::Receipt){closing.reset();return;}
        if(closing->verifyingUnowned){
            const auto status=clientcustody::ReadStatus(received->json,Context(),character->affinity.incarnation);
            ClosureNeed(status.has_value());const auto quantities=ClosureExposure();
            ClosureNeed(detail::MayMirrorUnownedRemoval("custody_closure_missing",*status,Context(),character->affinity.incarnation,closing->issuer,quantities));
            if(callbacks.log)callbacks.log("native_company_removal unowned_confirmed=1 slot="+std::to_string(closing->slot)+" issuer="+KeyHex(closing->issuer)+" generation="+std::to_string(closing->generation)+" native_financial_writes=0 custody_writes=0");
            closedIssuers.insert(closing->issuer);closing.reset();Status("Company list updated.");return;
        }
        if(const auto error=clientcustody::ReadError(received->json)){
            if(callbacks.log)callbacks.log("native_company_closure disposition_error="+*error+" slot="+std::to_string(closing->slot)+" issuer="+KeyHex(closing->issuer)+" generation="+std::to_string(closing->generation));
            if(*error=="custody_closure_missing"){const auto quantities=ClosureExposure();
                // A merger or other removal can have no bankruptcy receipt.
                // Preserve every owned/pending/short disposition requirement;
                // only a fresh host status plus five native zero quantities
                // may release this read-only mirror gate. No cash or shares
                // are fabricated, and actual bankruptcy facts still use the
                // original native financial path below.
                if(std::all_of(quantities.begin(),quantities.end(),[](double q){return q==0;})){closing->verifyingUnowned=true;return;}
            }
            ClosureNeed(false);
        }
        closureStage="decode_receipt";const auto response=clientcustody::ReadCompanyClosure(received->json,Context(),character->affinity.incarnation,closing->issuer,closing->generation);
        ClosureNeed(response&&response->fact.slot==closing->slot);closing->response=response;
    }
    void ApplyClosure(CInstance* actual,DWORD t){if(!closing||!closing->response||closureFault||!TradeQuiet()||CheckpointBusy())return;
        closureStage="local_identity";ClosureNeed(t&&t==thread&&t==GetCurrentThreadId()&&character&&actual);
        const auto current=callbacks.currentCharacter?callbacks.currentCharacter():std::nullopt;const auto joined=session->GetJoinBootstrap();
        ClosureNeed(current&&joined&&Same(current->affinity,*joined)&&current->affinity==character->affinity&&current->controller==character->controller);
        RValue id;ClosureNeed(AurieSuccess(engine->GetBuiltin("id",actual,NULL_INDEX,id))&&id.ToInt64()==character->controller);
        const auto& c=*closing->response;const auto& f=c.fact;ClosureNeed(gameplay::FreshWorldIssuer(c.context.world,f.slot,f.generation)==c.issuer);
        closureStage="watermark";auto watermark=ClosureWatermark();const auto marker=KeyHex(c.issuer)+KeyHex(c.event)+";";
        if(watermark.find(marker)!=std::string::npos){ClosureNeed(ClosureNumber(ClosureCell("company_ac",f.slot))==0);closedIssuers.insert(c.issuer);closing.reset();return;}
        closureStage="target_binding";const auto held=ClosureNumber(ClosureCell("company_ac",f.slot));
        ClosureNeed(watermark.size()+marker.size()<=266400&&(held==static_cast<double>(c.quantity)||(f.delisted&&held==0)));
        ClosureNeed(ClosureNumber(ClosureCell("stonks_mp_native_company_generations",f.slot))==static_cast<double>(f.generation));
        const auto name=ClosureCell("company_name",f.slot);ClosureNeed(name.m_Kind==VALUE_STRING&&name.ToString()==f.name);
        const auto cashBefore=ClosureNumber(ReadGlobal("money"));const auto dateBefore=ReadGlobal("mydata");ClosureNumber(dateBefore);
        if(f.delisted){
            // The original controller can already have cleared this position
            // before the host frame arrived. Never run bankruptcy recovery or
            // credit cash for a zero-value delisting.
            closureStage="delisting_binding";
            ClosureNeed(!c.merger&&ClosureNumber(ClosureCell("company_number_a",f.slot))==static_cast<double>(f.issued));
            const auto average=ClosureNumber(ClosureCell("company_ac_average",f.slot));
            const auto liquid=ClosureNumber(ClosureCell("company_liq",f.slot));
            if(held||average||liquid!=1){
                auto notify=PinnedPortfolioRoutine("gml_Script_company_delist_burn_notify",steam?0x5aabd0:0x5ab4f0,2089,
                    steam?"79e50c7bd4b1c2ab3e30fedb4b646167d75e589cfa16b7134c48cf266f5ee40a":"19b9827fca4487259c1ac958470edea18380db3e90ea1aa3dcd19b3e385993f1");
                auto burn=PinnedPortfolioRoutine("gml_Script_invest_burn_on_company_gone",steam?0x5ab590:0x5abeb0,4781,
                    steam?"c8de4f956cd0261872f9a1b92f857013b7205e81bf70ec739bb0093ba86edf95":"3bce84307cce207808aafc22c8c6eca27ee68b77aea24d951093f6e9393cefbe");
                closureStage="delisting_writeoff";closureMutationStarted=true;
                RValue slot(static_cast<double>(f.slot)),title(name),notice,out;RValue* args[]{&slot,&title};
                if(held)notify(actual,actual,notice,2,args);
                ClosureSet("company_ac",f.slot,RValue(0.0));
                ClosureSet("company_ac_average",f.slot,RValue(0.0));
                ClosureSet("company_liq",f.slot,RValue(1.0));
                burn(actual,actual,out,2,args);
            }
            closureStage="delisting_readback";
            ClosureNeed(ClosureNumber(ClosureCell("company_ac",f.slot))==0&&ClosureNumber(ClosureCell("company_ac_average",f.slot))==0
                &&ClosureNumber(ClosureCell("company_liq",f.slot))==1&&ClosureNumber(ReadGlobal("money"))==cashBefore);
            watermark+=marker;Global("stonks_mp_company_closure_watermark",RValue(watermark));ClosureNeed(ClosureWatermark()==watermark);
            closedIssuers.insert(c.issuer);
            if(callbacks.log)callbacks.log("native_company_delisting applied=1 slot="+std::to_string(f.slot)
                +" quantity="+std::to_string(c.quantity)+" cash_delta=0 already_cleared="+std::to_string(held==0));
            closing.reset();registration.reset();Set(Phase::Register);return;
        }
        closureStage="original_hook";const auto hook=c.merger?"StonksMP.GuestCompany.Delete":"StonksMP.GuestCompany.Bankruptcy";
        ClosureNeed(module&&AurieSuccess(MmHookExists(module,hook)));
        auto* original=MmGetHookTrampoline(module,hook);ClosureNeed(original!=nullptr);
        PFUNC_YYGMLScript sharesAdd=nullptr;double acquiringBefore=0,acquiringAfter=0;
        if(c.merger){closureStage="acquirer_binding";const auto& m=*c.merger;const auto& a=m.acquirer;
            ClosureNeed(ClosureNumber(ClosureCell("stonks_mp_native_company_generations",a.slot))==static_cast<double>(a.generation));
            const auto aName=ClosureCell("company_name",a.slot);ClosureNeed(aName.m_Kind==VALUE_STRING&&aName.ToString()==a.name);
            acquiringBefore=ClosureNumber(ClosureCell("company_ac",a.slot));acquiringAfter=acquiringBefore;
            if(c.quantity){ClosureNeed(acquiringBefore==static_cast<double>(m.beforeQuantity));acquiringAfter=static_cast<double>(m.afterQuantity);}
            sharesAdd=MergerSharesAdd();
        }
        // Only these fixed public inputs come from typed DATA. Private holdings,
        // fees, RNG, recovery and history stay with the original local game.
        const std::array<std::pair<const char*,double>,7> inputs{{{"company_price",f.capitalization},{"company_stockprice",f.stockValue},{"company_number_a",static_cast<double>(f.issued)},
            {"company_field",static_cast<double>(f.field)},{"company_liq",0.0},{"company_profit",f.profit},{"company_hype",f.hype}}};
        closureStage="public_input_preflight";for(const auto& [key,value]:inputs)ClosureNumber(ClosureCell(key,f.slot));
        if(c.merger)for(const auto& [key,value]:inputs)ClosureNumber(ClosureCell(key,c.merger->acquirer.slot));
        closureStage="public_input_seed";closureMutationStarted=true;for(const auto& [key,value]:inputs)ClosureSet(key,f.slot,RValue(value));
        Global("mydata",RValue(f.date));RValue out;
        if(c.merger){const auto& m=*c.merger;const auto& a=m.acquirer;
            const std::array<double,7> values{a.capitalization,a.stockValue,static_cast<double>(m.issuedAfter),static_cast<double>(a.field),0.0,a.profit,a.hype};
            for(std::size_t i=0;i<inputs.size();++i)ClosureSet(inputs[i].first,a.slot,RValue(values[i]));
            const auto grant=acquiringAfter-acquiringBefore;
            if(grant>0){closureStage="original_share_add";RValue result,slot(static_cast<double>(a.slot)),quantity(grant),price(a.stockValue/static_cast<double>(a.issued));RValue* args[]{&slot,&quantity,&price};
                // The pinned native routine returns the floored quantity it
                // added, not undefined. Check both that return and holdings
                // before disposing of the old company's portfolio.
                auto& returned=sharesAdd(actual,actual,result,3,args);closureSharesReturned=true;closureStage="original_share_add_return";
                ClosureNeed(&returned==&result&&ClosureNumber(result)==grant&&ClosureNumber(ClosureCell("company_ac",a.slot))==acquiringAfter);
            }
            // This exact original merger branch closes the old long/short
            // portfolio without a bankruptcy equity payout. Its acquiring
            // shares were added above using the original native basis routine.
            RValue slot(static_cast<double>(f.slot)),payout(0.0),mode(1.0),notice(0.0),merged(true);RValue* args[]{&slot,&payout,&mode,&notice,&merged};
            closureStage="original_delete";auto& returned=reinterpret_cast<PFUNC_YYGMLScript>(original)(actual,actual,out,5,args);closureDeleteReturned=true;closureStage="original_delete_return";
            ClosureNeed(&returned==&out&&ClosureNumber(ClosureCell("company_ac",a.slot))==acquiringAfter);
        }else {Global("bankrupt_dali",RValue(static_cast<double>(f.slot)));RValue option(1.0);RValue* args[]{&option};
            auto& returned=reinterpret_cast<PFUNC_YYGMLScript>(original)(actual,actual,out,1,args);ClosureNeed(&returned==&out);}
        closureStage="closure_readback";ClosureNeed(out.m_Kind==VALUE_UNDEFINED&&ClosureNumber(ClosureCell("company_ac",f.slot))==0&&ClosureNumber(ClosureCell("company_liq",f.slot))==1);
        const auto cashAfter=ClosureNumber(ReadGlobal("money"));Global("mydata",dateBefore);
        closureStage="watermark_write";watermark+=marker;Global("stonks_mp_company_closure_watermark",RValue(watermark));ClosureNeed(ClosureWatermark()==watermark);
        closedIssuers.insert(c.issuer);if(callbacks.log)callbacks.log("native_company_closure applied=1 event="+KeyHex(c.event)+" slot="+std::to_string(f.slot)
            +" quantity="+std::to_string(c.quantity)+" cash_delta="+std::to_string(cashAfter-cashBefore)+" merger="+std::to_string(c.merger.has_value())
            +" acquiring_before="+std::to_string(acquiringBefore)+" acquiring_after="+std::to_string(acquiringAfter)+" native_original=1 save_watermark_written=1 crash_recovery_complete=0");
        closing.reset();registration.reset();Set(Phase::Register);
    }
    PFUNC_YYGMLScript MergerSharesAdd(){
        return PinnedPortfolioRoutine("gml_Script_player_shares_add",steam?0xbec060:0xbec3e0,5591,
            steam?"d342733f63f915354c0687d560d747f043c798167ae727629431b3412918276e":"9c171b33c0b823014f1b75e4ae4901379b76863be286eae2174c782ba323caa8");
    }
    PFUNC_YYGMLScript PinnedPortfolioRoutine(const char* name,unsigned offset,std::size_t size,const char* expected){
        auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));auto* entry=base+offset;
        const auto readable=[](const void* data,std::size_t length){auto at=reinterpret_cast<std::uintptr_t>(data);if(!at||length>UINTPTR_MAX-at)return false;const auto end=at+length;
            while(at<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
                const auto begin=reinterpret_cast<std::uintptr_t>(m.BaseAddress);if(begin>at||m.RegionSize>UINTPTR_MAX-begin||begin+m.RegionSize<=at)return false;at=std::min(end,begin+m.RegionSize);}return true;};
        closureStage="portfolio_image_pin";MEMORY_BASIC_INFORMATION image{};ClosureNeed(readable(entry,size)&&VirtualQuery(entry,&image,sizeof(image))&&image.Type==MEM_IMAGE&&image.AllocationBase==base);

        closureStage="portfolio_body_pin";std::array<unsigned char,32> hash{};ClosureNeed(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,entry,static_cast<ULONG>(size),hash.data(),32)>=0);constexpr char digits[]="0123456789abcdef";
        for(unsigned i=0;i<32;++i)ClosureNeed(expected[2*i]==digits[hash[i]>>4]&&expected[2*i+1]==digits[hash[i]&15]);
        closureStage="portfolio_script_pin";void* raw=nullptr;ClosureNeed(AurieSuccess(engine->GetNamedRoutinePointer(name,&raw))&&readable(raw,sizeof(CScript)));
        auto* script=static_cast<CScript*>(raw);ClosureNeed(readable(script->m_Functions,sizeof(YYGMLFuncs))&&reinterpret_cast<void*>(script->m_Functions->m_ScriptFunction)==entry);
        return reinterpret_cast<PFUNC_YYGMLScript>(entry);
    }
    bool CheckpointBusy()const noexcept{
        try{return callbacks.checkpointBusy&&callbacks.checkpointBusy();}
        catch(...){return true;}
    }
    void BuildWallet(){
        clientwallet::Callbacks w;w.journalRoot=callbacks.journalRoot;w.currentCharacter=callbacks.currentCharacter;
        w.issuerCurrent=[this](const auto& q,unsigned slot){return Issuer(q,slot);};
        w.currentWorld=[this]{return CurrentUiWorld();};
        wallet=std::make_unique<clientwallet::NativeClientTradeWallet>(engine,steam,std::move(w));
    }
    void Global(const char* name,const RValue& value){engine->CallBuiltin("variable_global_set",{RValue(name),value});}
    RValue ReadGlobal(const char* name){return engine->CallBuiltin("variable_global_get",{RValue(name)});}
    const char* cutoffStage="unobserved";
    std::optional<clientworld::Snapshot> CurrentUiWorld(){
        if(!character||!callbacks.currentCharacter||!callbacks.currentWorld||!callbacks.guestController||!callbacks.guestController(character->controller))return std::nullopt;
        const auto current=callbacks.currentCharacter();const auto joined=session->GetJoinBootstrap();const auto frame=callbacks.currentWorld();
        if(!current||!joined||!frame||!Same(current->affinity,*joined)||current->affinity!=character->affinity||current->controller!=character->controller
            ||frame->world!=character->affinity.remoteWorld||frame->session!=character->affinity.session)return std::nullopt;
        return frame;
    }
    std::optional<bool> WorkUnavailable(const clientworld::Snapshot& frame){
        if(frame.clock.weekday>6||!engine->CallBuiltin("variable_global_exists",{RValue("parttimework_days")}).ToBoolean())return {};
        return gameplay::NativeWorkUnavailable(ReadGlobal("parttimework_days"),frame.clock.weekday);
    }
    std::optional<bool> TradingBan(){
        if(!engine->CallBuiltin("variable_global_exists",{RValue("insader_zaborona")}).ToBoolean())return {};
        const auto ban=ReadGlobal("insader_zaborona");if(!Numeric(ban)||!std::isfinite(ban.ToDouble()))return {};return ban.ToDouble()==1;
    }
    std::optional<RValue> Exchange(CInstance* expected=nullptr,const char** stage=nullptr,int expectedTab=0){
        if(stage)*stage="exchange_exact_lookup";
        const auto found=gameplay::FindExactNativeExchange(*engine);if(!found.valid||!found.instance)return std::nullopt;
        const auto instance=*found.instance;
        if(stage)*stage="exchange_tab";
        const auto tab=engine->CallBuiltin("variable_instance_get",{instance,RValue("vkladka")});if(!Numeric(tab)||tab.ToDouble()!=expectedTab)return std::nullopt;
        if(expected){RValue id;if(!AurieSuccess(engine->GetBuiltin("id",expected,NULL_INDEX,id)))return std::nullopt;
            const auto actual=engine->CallBuiltin("variable_instance_get",{instance,RValue("id")});if(actual.ToInt64()!=id.ToInt64())return std::nullopt;}
        return instance;
    }
    std::optional<bool> ExchangeCutoff(const clientworld::Snapshot& frame,int tab=0){
        const auto exchange=Exchange(nullptr,&cutoffStage,tab);if(!exchange)return {};
        cutoffStage="character_missing";if(!character)return {};
        cutoffStage="diff_limits_missing";if(!engine->CallBuiltin("variable_global_exists",{RValue("diff_limits")}).ToBoolean())return {};
        cutoffStage="control_asset";const auto asset=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        cutoffStage="control_count";const auto count=engine->CallBuiltin("instance_number",{asset});if(!Numeric(count)||count.ToDouble()!=1)return {};
        cutoffStage="control_find";
        const auto control=engine->CallBuiltin("instance_find",{asset,RValue(0)});
        cutoffStage="control_exists";
        if(!engine->CallBuiltin("instance_exists",{control}).ToBoolean())return {};
        cutoffStage="control_identity";
        const auto id=engine->CallBuiltin("variable_instance_get",{control,RValue("id")});if((!Numeric(id)&&id.m_Kind!=VALUE_REF)||id.ToInt64()!=character->controller)return {};
        cutoffStage="control_date";
        const auto date=engine->CallBuiltin("variable_instance_get",{control,RValue("mydatetime")});if(!Numeric(date)||date.ToDouble()!=frame.clock.nativeDateTime)return {};
        cutoffStage="native_cutoff_shape";const auto result=gameplay::NativeExchangeCutoff(engine->CallBuiltin("variable_instance_get",{*exchange,RValue("timeout")}),ReadGlobal("diff_limits"),engine->CallBuiltin("variable_instance_get",{control,RValue("timer")}));
        if(result)cutoffStage=*result?"closed":"open";return result;
    }
    gameplay::CommodityQuantities CommodityHoldings(){
        auto inventory=ReadGlobal("commodity_player");
        gameplay::CommodityQuantities held{};std::size_t size=0;
        ClosureNeed(inventory.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(inventory,size))&&size==held.size());
        for(unsigned i=0;i<size;++i){
            RValue* cell=nullptr;
            ClosureNeed(AurieSuccess(engine->GetArrayEntry(inventory,i,cell))&&cell);
            const auto n=ClosureNumber(*cell);
            ClosureNeed(n>=0&&n==std::floor(n));
            held[i]=static_cast<std::int64_t>(n);
        }
        return held;
    }
    void CommodityDeal(CodeEvent& event,DWORD t){
        const auto reject=[&](const char* message){event.Override(true);Status(message,true);};
        if(!TradeQuiet()||ClosureBusy()||CheckpointBusy()||!AllocationReady()
            ||!callbacks.beginAllocationCheckpoint||!callbacks.allocationCheckpoint)
            return reject("Wait for your previous transaction to finish.");
        const auto frame=CurrentUiWorld();
        const auto latest=callbacks.allocationWorld?callbacks.allocationWorld():std::nullopt;
        const auto prices=callbacks.commodityPrices?callbacks.commodityPrices():std::nullopt;
        if(!frame||!latest||!prices||latest->world!=frame->world||latest->session!=frame->session
            ||latest->clock.nativeDate!=frame->clock.nativeDate||latest->economicRevision!=frame->economicRevision)
            return reject("Waiting for current commodity prices.");
        const auto work=WorkUnavailable(*frame),ban=TradingBan(),cutoff=ExchangeCutoff(*frame,gameplay::CommodityTab);
        if(frame->clock.marketClosed||latest->clock.marketClosed||!work||*work||!ban||*ban||!cutoff||*cutoff)
            return reject("Commodity trading is unavailable right now.");
        const auto before=CommodityHoldings();
        gameplay::CommodityPrices displayed{};
        for(unsigned i=0;i<displayed.size();++i)displayed[i]=ClosureNumber(ClosureCell("commodity_price",i));
        gameplay::CommodityQuantities changes{};
        const auto decision=gameplay::BeforeNativeCommodities(*engine,steam,t,std::get<0>(event.Arguments()),std::get<2>(event.Arguments()),
            [&](unsigned slot,std::int64_t delta){changes.at(slot)=delta;return true;});
        if(decision.code!=gameplay::HostStockCode::Approved||!gameplay::CommodityBasketFits(*prices,displayed,before,changes))
            return reject("Check your commodity quantities and current prices.");
        // Only the local native Deal computes commission and affects this
        // character's finances. No commodity quantity is a stock allocation.
        const auto shares=NativeHoldings();
        const auto cash=ClosureNumber(ReadGlobal("money"));
        event.Call();
        const auto after=CommodityHoldings();
        const auto paid=cash-ClosureNumber(ReadGlobal("money"));
        ClosureNeed(NativeHoldings()==shares);
        if(after==before&&paid==0)return;
        for(unsigned i=0;i<after.size();++i)ClosureNeed(after[i]==before[i]+changes[i]);
        tradeCheckpoint.reset();Set(Phase::Checkpoint);
        if(callbacks.log)callbacks.log("native_client_commodity applied");
    }
    // A native short sells on credit. Covering uses already-owned shares,
    // which the normal allocation observer releases after a durable save.
    void ShortDeal(CodeEvent& event,DWORD t){
        const auto reject=[&](const char* message){event.Override(true);Status(message,true);};
        if(!TradeQuiet()||ClosureBusy()||CheckpointBusy()||!AllocationReady()||!observedAllocation
            ||!callbacks.beginAllocationCheckpoint||!callbacks.allocationCheckpoint)
            return reject("Wait for your holdings to synchronize.");
        const auto frame=CurrentUiWorld();
        if(!frame||frame->clock.marketClosed)return reject("The stock market is closed.");
        const auto work=WorkUnavailable(*frame),ban=TradingBan(),cutoff=ExchangeCutoff(*frame,1);
        if(!work||*work||!ban||*ban||!cutoff||*cutoff||ClosureNumber(ReadGlobal("short_av"))!=1)
            return reject("Short selling is unavailable right now.");
        const auto owned=NativeHoldings();
        if(owned!=*observedAllocation)return reject("Holdings changed. Wait for synchronization.");
        unsigned slot=0;std::int64_t delta=0;double before=0;
        const auto decision=gameplay::BeforeNativeClientShort(*engine,steam,t,std::get<0>(event.Arguments()),std::get<2>(event.Arguments()),
            [&](unsigned i,std::int64_t change){
                if(i>=frame->companies.size())return false;
                const auto& issuer=frame->companies[i];
                if(issuer.slot!=i||issuer.name.empty()||issuer.liquidation==1||!issuer.generation
                    ||ClosureNumber(ClosureCell("stonks_mp_native_company_generations",i))!=issuer.generation)return false;
                before=ClosureNumber(ClosureCell("company_short",i));
                if(!gameplay::NativeShortDeltaFits(issuer.issued,owned[i],before,change))return false;
                if(ClosureNumber(ClosureCell("company_pending_shares",i))!=0
                    ||ClosureNumber(ClosureCell("company_pending_own",i))!=0)return false;
                slot=i;delta=change;return true;
            });
        if(decision.code!=gameplay::HostStockCode::Approved||!delta)
            return reject("Select one short order. Returning requires owned shares.");
        event.Call();
        const auto after=ClosureNumber(ClosureCell("company_short",slot));
        auto expected=owned;
        if(after==before&&NativeHoldings()==owned)return; // Native refusal
        if(delta<0)expected[slot]-=static_cast<std::uint64_t>(-delta);
        ClosureNeed(after==before+delta&&NativeHoldings()==expected);
        // These are unsaved local market-impact inputs. The host already
        // owns the next price. Consume only the exact delta just produced by
        // this Deal, leaving the native debt, proceeds and fees untouched.
        const char* pressure=delta>0?"company_pending_shares":"company_pending_own";
        ClosureNeed(ClosureNumber(ClosureCell(pressure,slot))==-delta);
        ClosureSet(pressure,slot,RValue(0.0));
        ClosureNeed(ClosureNumber(ClosureCell(pressure,slot))==0);
        if(delta>0){tradeCheckpoint.reset();Set(Phase::Checkpoint);}
        if(callbacks.log)callbacks.log(delta>0?"native_client_short borrowed":"native_client_short returned");
    }
    void FinishBasket(){
        if(!basket)return;
        auto summary="Deal: "+std::to_string(basket->filled)+" of "+std::to_string(basket->rows.size())+" orders filled.";
        if(!basket->firstError.empty())summary+=" "+basket->firstError;
        basket.reset();Status(summary.c_str(),true);
    }
    void Skip(const char* reason){
        if(basket->firstError.empty())basket->firstError=reason;
    }
    bool StillSelected(const BasketRow& row){
        const auto window=Exchange();if(!window||window->ToInt64()!=basket->window)return false;
        auto values=engine->CallBuiltin("variable_instance_get",{*window,RValue("comp_ac_buy")});
        std::size_t size=0;RValue* cell=nullptr;
        return values.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(values,size))&&size==gameplay::HostStockSlots
            &&AurieSuccess(engine->GetArrayEntry(values,row.slot,cell))&&cell&&Numeric(*cell)&&cell->ToDouble()==row.delta;
    }
    struct SwapCell {const char* name;unsigned slot;double before,after;};
    struct SwapClient {
        std::uint64_t request=0,next=0,peer=0;
        std::string state,id,rows,operation,approved;
        std::vector<SwapCell> writes;
        bool locked=false,applied=false;
    } swap;
    bool PrepareSwap(std::string& held){
        const auto frame=CurrentUiWorld();
        if(!frame||!observedAllocation||NativeHoldings()!=*observedAllocation||
           TradingBan().value_or(true)||WorkUnavailable(*frame).value_or(true))return false;
        const auto legs=custody::ParseSwapRows(swap.rows);
        if(legs.empty())return false;
        // Carry the basis surrendered across the incoming shares. This is
        // a barter, so neither side earns cash or incurs a purchase expense.
        double basis=0,received=0;
        swap.writes.clear();
        for(const auto& l:legs){
            if(l.slot>=frame->companies.size()||frame->companies[l.slot].generation!=l.generation
               ||frame->companies[l.slot].liquidation==1
               ||ClosureNumber(ClosureCell("stonks_mp_native_company_generations",l.slot))!=l.generation)return false;
            const auto n=(*observedAllocation)[l.slot];
            if(!held.empty())held+=',';
            held+=std::to_string(n);
            if(l.give){
                if(n<l.quantity)return false;
                basis+=ClosureNumber(ClosureCell("company_ac_average",l.slot))*l.quantity;
            }else received+=static_cast<double>(l.quantity);
        }
        if(!received||!(basis>=0&&basis<=custody::Max))return false;
        for(const auto& l:legs){
            const auto count=static_cast<double>((*observedAllocation)[l.slot]);
            const auto q=static_cast<double>(l.quantity);
            const auto after=l.give?count-q:count+q;
            const auto price=ClosureNumber(ClosureCell("company_ac_average",l.slot));
            const auto next=l.give?(after?price:0.0):(count*price+basis*(q/received))/after;
            if(after>custody::Max||!(next>=0&&after*next<=custody::Max))return false;
            swap.writes.push_back({"company_ac",l.slot,count,after});
            swap.writes.push_back({"company_ac_average",l.slot,price,next});
            if(!l.give){
                const auto bought=ClosureNumber(ClosureCell("company_ac_bought_number",l.slot));
                if(bought+q>custody::Max)return false;
                swap.writes.push_back({"company_ac_bought_number",l.slot,bought,bought+q});
            }
        }
        return true;
    }
    void ApplySwap(){
        ClosureNeed(swap.locked&&!swap.applied&&!swap.writes.empty()&&phase==Phase::Idle);
        for(const auto& w:swap.writes)ClosureNeed(ClosureNumber(ClosureCell(w.name,w.slot))==w.before);
        for(const auto& l:custody::ParseSwapRows(swap.rows))
            ClosureNeed(ClosureNumber(ClosureCell("stonks_mp_native_company_generations",l.slot))==l.generation);
        try{
            for(const auto& w:swap.writes)ClosureSet(w.name,w.slot,RValue(w.after));
            for(const auto& w:swap.writes)ClosureNeed(ClosureNumber(ClosureCell(w.name,w.slot))==w.after);
        }catch(...){
            for(const auto& w:swap.writes)ClosureSet(w.name,w.slot,RValue(w.before));
            throw;
        }
        observedAllocation.reset();swap.applied=true;swap.locked=false;
        Set(Phase::Checkpoint);
        Status("Stock swap completed.",true);
    }
    void TickSwap(){
        namespace aj=gameplay::actionjson;
        const auto now=GetTickCount64();
        if(swap.request){
            const auto result=session->TakeNativeActionResultFor(swap.request);
            if(!result)return;
            swap.request=0;swap.next=now+1000;
            const auto data=aj::Parse(result->json);
            const auto state=data?aj::String(*data,"state"):nullptr;
            if(!state){
                if(swap.locked||swap.applied)return; // Query again. Never repeat a local transfer.
                if(swap.operation!="poll"){
                    Status("Stock swap unavailable. Check the offer and try again.",true);
                    Global("stonks_mp_swap_reply",RValue(R"({"state":"error"})"));
                }
                return;
            }
            if(*state=="idle"){
                if(!swap.id.empty()&&!swap.applied)Status("Stock swap ended without a transfer.",true);
                if(!swap.id.empty())Global("stonks_mp_swap_reply",RValue(result->json));
                swap={};swap.next=now+2000;return;
            }
            const auto id=aj::String(*data,"id"),rows=aj::String(*data,"legs");
            const auto peer=aj::Integer(*data,"peer");
            ClosureNeed(id&&id->size()==32&&id->find_first_not_of("0123456789abcdef")==std::string::npos
                &&rows&&!custody::ParseSwapRows(*rows).empty()&&peer&&*peer&&*peer<=custody::MaxPlayers);
            if(*id!=swap.id){
                ClosureNeed(!swap.locked);
                swap.approved.clear();swap.applied=false;
                if(*state=="incoming")Status("New stock swap offer in Contacts.",true);
            }else ClosureNeed(*rows==swap.rows&&*peer==swap.peer);
            if(swap.operation=="offer"&&*state=="outgoing"&&*rows==swap.rows&&swap.peer==*peer)swap.approved=*id;
            const bool changed=*state!=swap.state||*id!=swap.id;
            swap.state=*state;swap.id=*id;swap.rows=*rows;swap.peer=*peer;
            if(*state=="done"&&!swap.applied)ApplySwap();
            if(changed)Global("stonks_mp_swap_reply",RValue(result->json));
            swap.next=now+(*state=="confirm"?150:900);
        }
        if(phase!=Phase::Idle||basket||order||pendingRequest||ClosureBusy()||AllocationBusy())return;
        std::string op="poll",held;
        const auto command=ReadGlobal("stonks_mp_swap_request");
        const bool ui=!swap.locked&&!swap.applied&&command.m_Kind==VALUE_STRING&&!command.ToString().empty();
        if(ui){
            const auto data=aj::Parse(command.ToString());
            const auto choice=data?aj::String(*data,"op"):nullptr;
            const auto token=data?aj::String(*data,"id"):nullptr;
            const auto rows=data?aj::String(*data,"legs"):nullptr;
            const auto peer=data?aj::Integer(*data,"peer"):std::nullopt;
            if(choice&&peer&&token&&rows&&*choice=="offer"&&swap.id.empty()&&!custody::ParseSwapRows(*rows).empty()){
                swap.peer=*peer;swap.rows=*rows;op="offer";
            }else if(choice&&token&&*token==swap.id&&!swap.id.empty()&&(*choice=="decline"||
                (*choice=="accept"&&swap.state=="incoming"&&rows&&*rows==swap.rows))){
                op=*choice;
            }else{
                Global("stonks_mp_swap_request",RValue(""));
                Status("Offer changed. Review the swap in Contacts.",true);return;
            }
        }else if(swap.applied)op="ack";
        else if(!swap.locked&&swap.state=="confirm"){
            if(!TradeQuiet()||CheckpointBusy()||!AllocationReady())return;
            if(swap.approved!=swap.id||!PrepareSwap(held))op="decline";
            else op="ready";
        }else if(now<swap.next)return;
        else if(swap.id.empty()){
            swap.next=now+1500;
            const auto active=ReadGlobal("stonks_mp_swap_poll");
            if(!Numeric(active)||active.ToDouble()!=1)return;
        }
        const auto body=R"({"kind":"stock_swap","op":")"+op+"\",\"id\":\""+swap.id
            +"\",\"peer\":"+std::to_string(swap.peer)+",\"legs\":\""+swap.rows+"\",\"held\":\""+held
            +"\",\"incarnation\":"+std::to_string(character->affinity.incarnation)+"}";
        if(auto request=session->SubmitNativeAction(body)){
            swap.request=*request;swap.operation=op;
            if(ui)Global("stonks_mp_swap_request",RValue(""));
            if(op=="accept")swap.approved=swap.id;
            if(op=="ready")swap.locked=true;
        }
    }
    void AdvanceBasket(){
        if(!basket||!WalletQuiet())return;
        if(basket->next==basket->rows.size()){FinishBasket();return;}
        if(AllocationBusy()||ClosureBusy()||!AllocationReady()||CheckpointBusy())return;
        const auto frame=CurrentUiWorld();
        if(!frame||frame->clock.marketClosed){Skip("Trading stopped.");FinishBasket();return;}
        while(basket->next<basket->rows.size()){
            const auto& row=basket->rows[basket->next++];
            if(!StillSelected(row)){Skip("Selections changed.");continue;}
            if(row.slot>=frame->companies.size()){Skip("Company no longer listed.");continue;}
            const auto& issuer=frame->companies[row.slot];
            if(issuer.generation!=row.generation||issuer.liquidation==1||issuer.reportedPrice!=row.price){
                Skip("Listing or price changed.");continue;
            }
            if(StartOrder(row.slot,row.delta,basket->window,row.generation))return;
            Skip("Trading stopped.");break;
        }
        FinishBasket();
    }
    bool StartOrder(unsigned slot,std::int64_t delta,std::int64_t window,std::uint64_t generation){
        if(CheckpointBusy()){Status("Saving your character. Please wait.");return false;}
        if(!AllocationReady()){Status("Finishing your property transaction. Please wait.");return false;}
        if(phase!=Phase::Idle||wallet->BlocksNativeTrading()||ClosureBusy()||AllocationBusy()){Status("Synchronizing your stock holdings. Please wait.");return false;}
        const auto limit=gameplay::MaxHostStockQuantity;
        const auto frame=CurrentUiWorld();if(!frame||slot>=frame->companies.size()||!delta||delta< -limit||delta>limit){Status("Reconnect to the host before trading.",true);return false;}
        if(frame->clock.marketClosed){Status("The stock market is closed.",true);return false;}
        const auto work=WorkUnavailable(*frame);if(!work||*work){Status("This character cannot trade right now.",true);return false;}
        const auto& issuer=frame->companies[slot];
        if(issuer.slot!=slot||issuer.liquidation==1||issuer.name.empty()||!issuer.generation||issuer.generation!=generation){Status("This company changed. Select it again.",true);return false;}
        const auto ban=TradingBan();if(!ban||*ban){Status("This character cannot trade right now.",true);return false;}
        const auto cutoff=ExchangeCutoff(*frame);if(!cutoff||*cutoff){Status("Trading has ended for today.",true);return false;}
        order=Order{slot,delta,window,gameplay::FreshWorldIssuer(frame->world,slot,generation),generation};
        if(!callbacks.beginAllocationCheckpoint||!callbacks.allocationCheckpoint){order.reset();Status("Character saving is unavailable. Rejoin before trading.",true);return false;}
        tradeCheckpoint.reset();orderAnchor.reset();quoteRetries=0;nextAttempt=0;Set(Phase::Checkpoint);Status("Saving your character before trading...");return true;
    }
    void OfferResult(std::uint64_t id,bool filled,const char* message){
        Global("stonks_mp_share_result",RValue(static_cast<double>(id)));
        Global("stonks_mp_share_filled",RValue(filled?1.0:0.0));
        Status(message,true);
        Global("stonks_mp_share_result",RValue(0.0));
    }
    void PollNewsOffer(){
        constexpr auto key="stonks_mp_share_request";
        if(!engine->CallBuiltin("variable_global_exists",{RValue(key)}).ToBoolean())return;
        auto request=ReadGlobal(key);
        if(request.m_Kind!=VALUE_ARRAY)return;
        Global(key,RValue(0.0)); // consume once, before any callback
        std::size_t count=0;
        if(!AurieSuccess(engine->GetArraySize(request,count))||count!=6)return;
        std::uint64_t input[6]{};
        for(unsigned i=0;i<6;++i){
            RValue* cell=nullptr;
            if(!AurieSuccess(engine->GetArrayEntry(request,i,cell))||!cell||!Numeric(*cell))return;
            const double n=cell->ToDouble();
            if(!std::isfinite(n)||n<0||n>static_cast<double>(custody::Max)||std::floor(n)!=n)return;
            input[i]=static_cast<std::uint64_t>(n);
        }
        const auto [id,slot,generation,quantity,total,incarnation]=input;
        const auto frame=CurrentUiWorld();
        if(!id||!character||incarnation!=character->affinity.incarnation||!frame||slot>=frame->companies.size()
           ||!generation||!quantity||quantity>1000000000||!total||total>1000000000000000ULL){
            OfferResult(id,false,"This offer is no longer available.");return;
        }
        const auto& issuer=frame->companies[slot];
        if(issuer.slot!=slot||issuer.generation!=generation||issuer.liquidation==1||issuer.name.empty()){
            OfferResult(id,false,"This company changed.");return;
        }
        if(phase!=Phase::Idle||basket||order||wallet->BlocksNativeTrading()||CheckpointBusy()||ClosureBusy()||AllocationBusy()
           ||!AllocationReady()||!callbacks.beginAllocationCheckpoint||!callbacks.allocationCheckpoint){
            OfferResult(id,false,"Trade in progress. Try again shortly.");return;
        }
        order=Order{static_cast<unsigned>(slot),static_cast<std::int64_t>(quantity),-1,
            gameplay::FreshWorldIssuer(frame->world,static_cast<unsigned>(slot),generation),generation,id,total};
        tradeCheckpoint.reset();orderAnchor.reset();quoteRetries=0;nextAttempt=0;Set(Phase::Checkpoint);
        Status("Checking share availability...");
    }
    void InputUi(){
        const auto frame=CurrentUiWorld();const auto work=frame?WorkUnavailable(*frame):std::nullopt;const auto ban=frame?TradingBan():std::nullopt;const auto cutoff=frame?ExchangeCutoff(*frame):std::nullopt;
        Global("stonks_mp_guest_stock_ui_ready",RValue(frame&&work.has_value()&&ban.has_value()&&cutoff.has_value()?1.0:0.0));
        Global("stonks_mp_guest_stock_ui_busy",RValue(!swap.locked&&!basket&&phase==Phase::Idle&&!wallet->BlocksNativeTrading()&&!CheckpointBusy()&&!ClosureBusy()&&!AllocationBusy()&&AllocationReady()?0.0:1.0));
        Global("stonks_mp_guest_stock_ui_closed_reason",RValue("Trading unavailable"));
        if(!frame||!work||!ban||!cutoff)return;
        // This is local UI availability; the authenticated shared calendar in
        // the world DTO remains unchanged by this character's work schedule.
        Global("stonks_mp_guest_stock_ui_market_closed",RValue(frame->clock.marketClosed||*work||*ban||*cutoff?1.0:0.0));
        Global("stonks_mp_guest_stock_ui_closed_reason",RValue(frame->clock.marketClosed?"Market closed":*work?"Work prevents trading today.":*ban?"Trading is restricted for this character.":*cutoff?"Trading has ended for today.":""));
    }
    void ObserveUi(const clientcharacter::LocalCharacter& current)noexcept{
        if(!callbacks.log||GetTickCount64()<nextUiObservation)return;nextUiObservation=GetTickCount64()+1000;
        try{
            const auto classify=[](const RValue& v)->const char*{
                if(!Numeric(v)&&v.m_Kind!=VALUE_BOOL)return "non_numeric";
                const auto n=v.ToDouble();if(!std::isfinite(n))return "nonfinite";
                return n==0?"zero":n==1?"one":"other";
            };
            const auto exactFinite=[](double value)->std::string{
                if(!std::isfinite(value))return "nonfinite";
                if(std::abs(value)>static_cast<double>(clientworld::MaxExact))return "out_of_range";
                char bytes[64];const auto result=std::to_chars(bytes,bytes+sizeof(bytes),value,std::chars_format::general,std::numeric_limits<double>::max_digits10);
                return result.ec==std::errc{}?std::string(bytes,result.ptr):std::string("unavailable");
            };
            const auto numericBits=[](const RValue& value)->std::string{
                if(!Numeric(value)&&value.m_Kind!=VALUE_BOOL)return "unsupported";
                const auto raw=value.m_Kind==VALUE_INT32?static_cast<std::uint64_t>(static_cast<std::uint32_t>(value.m_i32))
                    :value.m_Kind==VALUE_INT64?std::bit_cast<std::uint64_t>(value.m_i64):std::bit_cast<std::uint64_t>(value.m_Real);
                char bytes[17];const auto result=std::to_chars(bytes,bytes+sizeof(bytes),raw,16);
                return result.ec==std::errc{}?std::string(bytes,result.ptr):std::string("unavailable");
            };
            const auto member=[&](const RValue& self,const char* name){return engine->CallBuiltin("variable_instance_get",{self,RValue(name)});};
            const auto type=engine->CallBuiltin("asset_get_index",{RValue("o_birza")});
            const auto count=engine->CallBuiltin("instance_number",{type});
            std::string diagnostic="native_client_trade_ui exchange=";
            if(!Numeric(count)||count.ToDouble()!=1)diagnostic+="absent_or_ambiguous";
            else{
                const auto exchange=engine->CallBuiltin("instance_find",{type,RValue(0)});
                const auto control=RValue(static_cast<double>(current.controller));
                diagnostic+="present control_closed=";diagnostic+=classify(member(control,"holyday"));
                diagnostic+=" exchange_closed=";diagnostic+=classify(member(exchange,"holyday"));
                diagnostic+=" private_ban=";diagnostic+=classify(engine->CallBuiltin("variable_global_get",{RValue("insader_zaborona")}));
                const auto frame=CurrentUiWorld();
                if(frame){try{const auto cutoff=ExchangeCutoff(*frame);diagnostic+=" cutoff_available=";diagnostic+=cutoff?"1":"0";}catch(...){cutoffStage="native_exception";diagnostic+=" cutoff_available=0";}}
                else cutoffStage="frame_unavailable";
                diagnostic+=" cutoff_stage=";diagnostic+=cutoffStage;
                diagnostic+=" host_closed=";diagnostic+=frame?(frame->clock.marketClosed?"one":"zero"):"unknown";
                diagnostic+=" frame_sequence=";diagnostic+=frame?std::to_string(frame->sequence):"unknown";
                diagnostic+=" frame_date=";diagnostic+=frame?exactFinite(frame->clock.nativeDateTime):"unknown";
                diagnostic+=" frame_weekday=";diagnostic+=frame?std::to_string(frame->clock.weekday):"unknown";
                diagnostic+=" frame_timer=";diagnostic+=frame?exactFinite(frame->clock.timer):"unknown";
                const auto addNumber=[&](const char* label,const RValue& value){diagnostic+=' ';diagnostic+=label;diagnostic+='=';diagnostic+=(Numeric(value)||value.m_Kind==VALUE_BOOL)?exactFinite(value.ToDouble()):"unsupported";};
                addNumber("native_timer",member(control,"timer"));addNumber("native_timeout",member(exchange,"timeout"));
                const auto numericDate=member(control,"mydatetime");addNumber("numeric_date",numericDate);diagnostic+=" numeric_date_kind=";diagnostic+=std::to_string(numericDate.m_Kind);diagnostic+=" numeric_date_bits=";diagnostic+=numericBits(numericDate);
                const auto controlAsset=engine->CallBuiltin("asset_get_index",{RValue("o_control")});const auto controlCount=engine->CallBuiltin("instance_number",{controlAsset});
                if(Numeric(controlCount)&&controlCount.ToDouble()==1){
                    const auto found=engine->CallBuiltin("instance_find",{controlAsset,RValue(0)});diagnostic+=" found_kind=";diagnostic+=std::to_string(found.m_Kind);
                    if(engine->CallBuiltin("instance_exists",{found}).ToBoolean()){
                        const auto foundId=member(found,"id"),foundType=member(found,"object_index"),foundDate=member(found,"mydatetime"),foundTimer=member(found,"timer"),forced=member(found,"startgame2");
                        const auto identity=[&](const RValue& value)->std::string{if(!Numeric(value)&&value.m_Kind!=VALUE_REF)return "unsupported";const auto id=value.ToInt64();return id>=0&&id<=INT32_MAX?std::to_string(id):"out_of_range";};
                        diagnostic+=" found_id=";diagnostic+=identity(foundId);diagnostic+=" found_id_kind=";diagnostic+=std::to_string(foundId.m_Kind);
                        diagnostic+=" found_type=";diagnostic+=identity(foundType);diagnostic+=" found_type_kind=";diagnostic+=std::to_string(foundType.m_Kind);
                        diagnostic+=" found_id_match=";diagnostic+=((Numeric(foundId)||foundId.m_Kind==VALUE_REF)&&foundId.ToInt64()==current.controller)?"1":"0";
                        addNumber("found_date",foundDate);diagnostic+=" found_date_kind=";diagnostic+=std::to_string(foundDate.m_Kind);diagnostic+=" found_date_bits=";diagnostic+=numericBits(foundDate);
                        addNumber("found_timer",foundTimer);diagnostic+=" found_timer_kind=";diagnostic+=std::to_string(foundTimer.m_Kind);
                        diagnostic+=" receiver_dates_same=";diagnostic+=(Numeric(foundDate)&&Numeric(numericDate)&&foundDate.m_Kind==numericDate.m_Kind&&numericBits(foundDate)==numericBits(numericDate))?"1":"0";
                        addNumber("startgame2",forced);diagnostic+=" startgame2_kind=";diagnostic+=std::to_string(forced.m_Kind);
                    }else diagnostic+=" found_exists=0";
                }else diagnostic+=" found_control_count_invalid=1";
                if(engine->CallBuiltin("variable_global_exists",{RValue("diff_limits")}).ToBoolean())addNumber("native_diff_limits",ReadGlobal("diff_limits"));else diagnostic+=" native_diff_limits=missing";
                diagnostic+=" own_work=";
                if(engine->CallBuiltin("variable_global_exists",{RValue("parttimework_days")}).ToBoolean()){
                    const auto work=ReadGlobal("parttimework_days");diagnostic+=classify(work);
                    diagnostic+=" own_work_kind=";diagnostic+=std::to_string(work.m_Kind);
                    diagnostic+=" own_work_value=";diagnostic+=(Numeric(work)||work.m_Kind==VALUE_BOOL)?exactFinite(work.ToDouble()):"unsupported";
                }else diagnostic+="missing own_work_value=unavailable";
                diagnostic+=" ui_closed=";diagnostic+=classify(ReadGlobal("stonks_mp_guest_stock_ui_market_closed"));
                diagnostic+=" ui_ready=";diagnostic+=classify(ReadGlobal("stonks_mp_guest_stock_ui_ready"));
                diagnostic+=" ui_busy=";diagnostic+=classify(ReadGlobal("stonks_mp_guest_stock_ui_busy"));
            }
            if(diagnostic!=previousUiDiagnostic){previousUiDiagnostic=diagnostic;callbacks.log(diagnostic);}
        }catch(...){/* Observation must never alter trade, escrow, or recovery. */}
    }
    void Set(Phase value){phase=value;const std::string diagnostic=std::string("native_client_trade phase=")+Name(value);
        if(callbacks.log&&diagnostic!=previousDiagnostic){previousDiagnostic=diagnostic;callbacks.log(diagnostic);}}
    void Status(const char* text,bool notice=false){engine->CallBuiltin("variable_global_set",{RValue("stonks_mp_guest_trade_status"),RValue(text)});
        if(notice){CInstance* global=nullptr;if(AurieSuccess(engine->GetGlobalInstance(&global))&&global){RValue result;
            engine->CallGameScriptEx(result,"gml_Script_mods_call_event",global,global,{RValue("mp_native_trade_notice"),RValue(global)});}}}
    custody::Context Context()const{return {character->affinity.remoteWorld,character->affinity.session,character->affinity.player};}
    bool Issuer(const custody::Quote& q,unsigned slot){if(!character||!callbacks.currentWorld)return false;const auto frame=callbacks.currentWorld();
        if(!frame||frame->world!=q.context.world||frame->session!=q.context.session||slot>=frame->companies.size())return false;
        const auto& company=frame->companies[slot];return company.slot==slot&&company.generation==q.generation&&company.liquidation!=1&&!company.name.empty()
            &&gameplay::FreshWorldIssuer(frame->world,slot,company.generation)==q.issuer;}
    void Failure(const char* text){
        if(order&&order->offerId)OfferResult(order->offerId,false,text);
        else if(basket&&order)Skip(text);
        else {basket.reset();Status(text,true);}
        order.reset();quote.reset();receipt.reset();tradeCheckpoint.reset();orderAnchor.reset();pendingRequest=0;Set(Phase::Idle);}
    void Recovery(){Status("Trade is still pending confirmation.",true);Set(Phase::Recovery);}
    // Fault injection only exists in a deliberately compiled test client.
    // Neither a local marker nor a network message can arm a shipping build.
#ifdef STONKS_TEST_STOCK_HOLD
    bool holdReported=false;
    bool DevelopmentHold(std::string_view point){
        constexpr std::string_view target=STONKS_TEST_STOCK_HOLD;
        static_assert(target=="before_execute"||target=="after_receipt"||target=="after_apply"||target=="after_checkpoint");
        if(point!=target)return false;
        if(!holdReported&&callbacks.log){
            holdReported=true;
            // Receipt storage is cleared once the wallet applies the trade.
            const auto outcome=receipt?(receipt->custodyCommitted?" committed=1":" committed=0"):"";
            callbacks.log("native_client_trade development_hold point="+std::string(point)+outcome+" native_replay=0");
        }
        return true;
    }
#else
    static constexpr bool DevelopmentHold(const char*){return false;}
#endif
    void CheckpointTrade(){
        if(!order&&DevelopmentHold("after_apply"))return;
        if(!tradeCheckpoint){
            if(CheckpointBusy())return;
            tradeCheckpoint=callbacks.beginAllocationCheckpoint(*character);
            if(tradeCheckpoint&&callbacks.log)callbacks.log(std::string("native_client_trade checkpoint_requested before_escrow=")+(order?"1":"0"));
            return;
        }
        const auto saved=callbacks.allocationCheckpoint(*character,*tradeCheckpoint);if(!saved)return;
        const auto& o=saved->observation;const auto fp=clientcheckpointstore::FingerprintObservation(o);
        if(!fp||*fp!=saved->fingerprint||!clientcheckpointstore::ValidateObservation(o)||o.ticket.generation!=*tradeCheckpoint
            ||!clientwallet::SameCharacter(o.frontier.character,*character))throw 1;
        if(!order&&DevelopmentHold("after_checkpoint"))return;
        if(order)orderAnchor=stockinterruption::Reference(*saved);
        if(callbacks.log)callbacks.log(std::string("native_client_trade checkpoint_committed before_escrow=")+(order?"1":"0")+" ordinal="+std::to_string(o.frontier.ordinal));
        tradeCheckpoint.reset();Set(order?Phase::Register:Phase::Idle);
        if(order)Status("Requesting the host's current price...");
    }
    void ClearBasket(){if(!order)return;
        const auto window=RValue(static_cast<double>(order->window));if(!engine->CallBuiltin("instance_exists",{window}).ToBoolean())return;
        const auto object=engine->CallBuiltin("variable_instance_get",{window,RValue("object_index")});const auto expected=engine->CallBuiltin("asset_get_index",{RValue("o_birza")});
        if(object.ToInt64()!=expected.ToInt64())return;
        auto array=engine->CallBuiltin("variable_instance_get",{window,RValue("comp_ac_buy")});std::size_t count=0;
        if(array.m_Kind!=VALUE_ARRAY||!AurieSuccess(engine->GetArraySize(array,count))||count!=30)return;
        RValue* cell=nullptr;if(!AurieSuccess(engine->GetArrayEntry(array,order->slot,cell))||!cell||!Numeric(*cell)||cell->ToDouble()!=static_cast<double>(order->delta))return;
        // Clear only the still-identical submitted row. Other user edits stay.
        *cell=RValue(0.0);
    }
    void Receive(game::NativeActionResult result){if(result.requestId!=pendingRequest)return;
        pendingRequest=0;
        if(!character||!Same(character->affinity,result.source)){if(wallet->BlocksNativeTrading())Recovery();else Failure("The multiplayer connection changed.");return;}
        if(result.delivery!=game::NativeActionDelivery::Receipt){if(quote&&wallet->BlocksNativeTrading()){nextAttempt=GetTickCount64()+500;Set(Phase::RetryExecute);Status("Waiting for trade confirmation...");}else Failure("The host did not confirm the request. Try again.");return;}
        if(phase==Phase::AwaitRegister){
            const auto value=clientcustody::ReadRegistration(result.json,Context(),character->affinity.incarnation);
            if(!value){Failure("The host could not prepare trading for this character.");return;}
            registration=value;
            if(openingSave){openingSave=false;Set(Phase::Checkpoint);}
            else Set(order?Phase::Quote:Phase::Idle);
            return;
        }
        if(phase==Phase::AwaitQuote){
            const auto value=clientcustody::ReadQuote(result.json,Context());
            if(!value){const auto error=clientcustody::ReadError(result.json);
                if(error&&*error=="custody_stale_quote_request"&&quoteRetries++<5){Set(Phase::Register);return;}
                if(error&&*error=="market_closed"){Failure("The stock market is closed.");return;}
                if(error&&*error=="custody_supply_exceeded"){Failure("Not enough shares for sale. Try fewer.");return;}
                Failure("The price changed or the trade is unavailable. Try again.");return;}
            if(!order||(order->offerId&&order->offerTotal!=value->gross)||value->issuer!=order->issuer||value->generation!=order->generation||value->quantity!=static_cast<std::uint64_t>(std::abs(order->delta))
                ||value->incarnation!=character->affinity.incarnation||value->side!=(order->delta>0?custody::Side::Buy:custody::Side::Sell)){Failure("The host returned a different trade.");return;}
            quote=value;Set(Phase::Reserve);return;
        }
        if(phase==Phase::AwaitExecute&&quote){
            if(auto value=clientcustody::ReadReceipt(result.json,*quote)){receipt=value;Set(Phase::Resolve);return;}
            // Generic errors are not a durable rejection receipt. Retain the
            // native escrow and retry this SAME host quote, never refund here.
            nextAttempt=GetTickCount64()+500;Set(Phase::RetryExecute);Status("Waiting for trade confirmation...");
        }
    }
    void Tick(DWORD t){if(!t||t!=GetCurrentThreadId()||(thread&&thread!=t))return;thread=t;
        try{PollClosure();}catch(...){closureFault=true;Status("Company settlement needs recovery.",true);LogClosureFailure();}
        if(pendingRequest)if(auto result=session->TakeNativeActionResultFor(pendingRequest))Receive(std::move(*result));
        const auto current=callbacks.currentCharacter?callbacks.currentCharacter():std::nullopt;
        const auto joined=session->GetJoinBootstrap();
        if(!current||!joined||!Same(current->affinity,*joined)){Global("stonks_mp_guest_stock_ui_ready",RValue(0.0));return;}
        ObserveUi(*current);
        if(!character){
            const auto frame=callbacks.currentWorld?callbacks.currentWorld():std::nullopt;
            if(!frame||frame->world!=current->affinity.remoteWorld||frame->session!=current->affinity.session)return;
            character=current;
            Global("stonks_mp_share_incarnation",RValue(static_cast<double>(character->affinity.incarnation)));
            const auto epoch=callbacks.resumedEpoch?callbacks.resumedEpoch(*character):std::nullopt;
            if(!(epoch?wallet->BindResumed(t,*character,*epoch):wallet->Bind(t,*character))){Recovery();return;}Set(Phase::Register);
        }else if(current->affinity!=character->affinity||current->controller!=character->controller){if(wallet->BlocksNativeTrading())Recovery();return;}
        ObservePersonalShares("outer_tick");
        try{TickAllocation();}catch(...){allocationFault=true;Status("Stock synchronization needs recovery. Rejoin this world.",true);if(callbacks.log)callbacks.log(std::string("native_live_allocation_release failed=1 stage=")+(allocation?AllocationName(allocation->stage):"unprepared")+" native_financial_writes=0");}
        try{TickSwap();}catch(...){if(swap.locked){allocationFault=true;Recovery();}else Status("Unable to prepare the stock swap.",true);}
        AdvanceBasket();
        InputUi();
        if(!swap.locked)PollNewsOffer();
        if(phase==Phase::Recovery||pendingRequest||GetTickCount64()<nextAttempt)return;
        if(phase==Phase::Checkpoint){CheckpointTrade();return;}
        if(phase==Phase::Register){if(auto id=session->SubmitNativeAction(clientcustody::RegisterRequest(character->affinity.configurationRevision,character->affinity.incarnation))){pendingRequest=*id;Set(Phase::AwaitRegister);}return;}
        if(phase==Phase::Quote&&order&&registration){
            const auto quantity=static_cast<std::uint64_t>(std::abs(order->delta));
            const auto request=order->offerId?
                clientcustody::OfferRequest(order->issuer,quantity,order->offerTotal,character->affinity.incarnation,registration->playerRevision,registration->marketRevision):
                clientcustody::QuoteRequest(order->issuer,order->delta>0?custody::Side::Buy:custody::Side::Sell,quantity,
                    character->affinity.incarnation,registration->playerRevision,registration->marketRevision);
            if(auto id=session->SubmitNativeAction(request)){pendingRequest=*id;Set(Phase::AwaitQuote);}return;
        }
        if(phase==Phase::Reserve&&quote&&order){
            if(CheckpointBusy()){Status("Saving your character. Please wait.");return;}
            // A personal event can finish while a quote is in flight. Before
            // escrow or host execution, return to the live allocation path.
            if(!observedAllocation||NativeHoldings()!=*observedAllocation){Failure("Holdings changed. Synchronizing before trading.");return;}
            const auto journal=clientjournal::RootForIncarnation(callbacks.journalRoot,character->affinity.incarnation);
            if(!journal||!orderAnchor||!stockinterruption::WritePreflight(*journal,*quote,*orderAnchor)){Failure("The trade recovery checkpoint could not be recorded.");return;}
            const auto result=wallet->Reserve(*quote,order->slot,order->offerId!=0);
            if(callbacks.log)callbacks.log(std::string("native_client_trade reserve code=")+clientwallet::Name(result.code)+" stage="+result.stage);
            if(result.code==clientwallet::Code::Reserved||result.code==clientwallet::Code::Duplicate){
                const auto acceptance=wallet->AcceptancePlan();
                if(!acceptance||!stockinterruption::WriteAcceptance(*journal,*quote,*orderAnchor,*acceptance)){Recovery();return;}
                if(callbacks.log)callbacks.log("native_client_trade acceptance_plan_durable=1 before_host_execute=1 financial_apply=0");
                Set(Phase::Execute);
            }
            else if(result.recoveryPending||wallet->RecoveryPending())Recovery();
            else Failure(result.code==clientwallet::Code::InsufficientCash?"Not enough cash.":result.code==clientwallet::Code::InsufficientShares?"Not enough shares.":result.code==clientwallet::Code::PersonalLimit?"This character has reached the company's ownership limit.":"The trade could not be prepared.");return;
        }
        ExecuteOrResolve();
    }
    void ExecuteOrResolve(){
        if((phase==Phase::Execute||phase==Phase::RetryExecute)&&quote){
            if(phase==Phase::Execute&&DevelopmentHold("before_execute"))return;
            if(auto id=session->SubmitNativeAction(clientcustody::ExecuteRequest(*quote))){pendingRequest=*id;Set(Phase::AwaitExecute);}return;
        }
        if(phase==Phase::Resolve&&quote&&receipt){if(DevelopmentHold("after_receipt"))return;const auto result=wallet->Resolve(*quote,*receipt);
            if(callbacks.log)callbacks.log(std::string("native_client_trade resolve code=")+clientwallet::Name(result.code)+" stage="+result.stage);
            if(result.code==clientwallet::Code::Applied||result.code==clientwallet::Code::Refunded||result.code==clientwallet::Code::Duplicate){
                if(registration){registration->playerRevision=receipt->playerRevision;registration->worldRevision=receipt->worldRevision;registration->marketRevision=receipt->marketRevision;}
                if(order&&order->offerId)OfferResult(order->offerId,receipt->custodyCommitted,
                    receipt->custodyCommitted?"Share offer purchased.":"The offer could not be filled. Funds returned.");
                else if(basket){
                    if(receipt->custodyCommitted){ClearBasket();++basket->filled;}
                    else Skip(receipt->outcome==custody::Outcome::SupplyExceeded?"Not enough shares for sale.":"The market changed.");
                }
                else if(receipt->custodyCommitted){ClearBasket();Status(quote->side==custody::Side::Buy?"Shares purchased.":"Shares sold.",true);}
                else if(receipt->outcome==custody::Outcome::SupplyExceeded)Status("Not enough shares for sale. Try fewer.",true);
                else Status("The market changed. Your trade was not completed.",true);
                order.reset();quote.reset();receipt.reset();tradeCheckpoint.reset();orderAnchor.reset();Set(Phase::Checkpoint);
                if(callbacks.log)if(const auto frontier=wallet->CompletedForCheckpoint()){
                    std::size_t files=0;for(const auto& trade:frontier->trades)files+=trade.journals.size();
                    callbacks.log("native_client_trade frontier ordinal="+std::to_string(frontier->ordinal)
                        +" journal_evidence="+std::to_string(files)+" native_save_correspondence=0 server_wallet_validated=0");
                }
            }else Recovery();
        }
    }
};
NativeClientTrades::NativeClientTrades(YYTKInterface* engine,AurieModule* module,bool steam,game::NativeSessionBridge& session,Callbacks callbacks):impl_(std::make_unique<Impl>()){
    auto& s=*impl_;s.engine=engine;s.module=module;s.steam=steam;s.session=&session;s.callbacks=std::move(callbacks);
    s.BuildWallet();
}
NativeClientTrades::~NativeClientTrades()=default;
std::optional<clientcharacter::LocalCharacter> NativeClientTrades::InterruptedSaveOwner(const game::JoinBootstrap& owner)const{
    const auto& s=*impl_;
    if(!s.thread||s.thread!=GetCurrentThreadId()||!s.character
        ||!Same(s.character->affinity,owner)||s.character->affinity.creationEpoch!=owner.permit.creationEpoch
        ||!s.character->nativeCharacterPresent||!s.character->nativeSaveListed)return {};
    return s.character;
}
bool NativeClientTrades::RetainInterruptedExecution()noexcept{try{
    auto& s=*impl_;
    if(s.basket){s.Skip("Interrupted. Review remaining orders.");s.basket->next=static_cast<unsigned>(s.basket->rows.size());}
    // A checkpoint has either a local draft before the first quote, or
    // a completed native transaction awaiting its save. Neither has an
    // outstanding host order. Keep the existing ticket through reconnect.
    if(s.phase==Phase::Checkpoint){
        return s.thread&&s.thread==GetCurrentThreadId()&&s.character&&!s.quote&&!s.receipt
            &&!s.pendingRequest&&!s.orderAnchor&&!s.wallet->BlocksNativeTrading()
            &&!s.ClosureBusy()&&!s.AllocationBusy()&&!s.allocationFault
            &&s.wallet->CanShutdown();
    }
    if(!s.thread||s.thread!=GetCurrentThreadId()||!s.character||!s.order||!s.quote||!s.orderAnchor
        ||!s.wallet->BlocksNativeTrading()||s.wallet->RecoveryPending()||s.ClosureBusy()||s.AllocationBusy())return false;
    if(s.phase==Phase::AwaitExecute&&s.pendingRequest){
        // Drain just this request on the old channel. An unknown result
        // leaves escrow intact and schedules the same idempotent quote.
        if(auto r=s.session->TakeNativeActionResultFor(s.pendingRequest))s.Receive(std::move(*r));
    }
    return (s.phase==Phase::AwaitExecute&&s.pendingRequest)
        ||s.phase==Phase::RetryExecute||(s.phase==Phase::Resolve&&s.receipt);
}catch(...){return false;}}
bool NativeClientTrades::ContinueInterruptedExecution(DWORD t)noexcept{try{
    auto& s=*impl_;
    if(!t||t!=s.thread||t!=GetCurrentThreadId()||!s.character)return false;
    const auto source=s.session->GetJoinBootstrap();
    const auto current=s.callbacks.currentCharacter();
    if(!source||!current||!Same(s.character->affinity,*source)
        ||!clientwallet::SameCharacter(*current,*s.character))return false;
    // Do not process UI, request a new quote, or reserve a second time.
    if(s.phase==Phase::Checkpoint){
        s.CheckpointTrade();
        // The draft has never reached escrow. Do not submit it against a
        // new market after the displayed price may have changed.
        if(s.phase==Phase::Register&&s.order){
            s.Failure("Reconnected. Review the current price and submit your order again.");
            if(s.callbacks.log)s.callbacks.log("native_client_trade interrupted_draft_cancelled before_escrow=1");
        }
    }
    else {
        if(!RetainInterruptedExecution())return false;
        if(!s.pendingRequest&&GetTickCount64()>=s.nextAttempt)s.ExecuteOrResolve();
    }
    return s.phase!=Phase::Recovery;
}catch(...){return false;}}
void NativeClientTrades::Tick(DWORD thread){try{impl_->Tick(thread);}catch(...){try{if(impl_->wallet->BlocksNativeTrading())impl_->Recovery();else impl_->Failure("The trade could not continue.");}catch(...){}}}
NativeClientTrades::Opening NativeClientTrades::PrepareOpening(const clientcharacter::LocalCharacter& local,const clientworld::Snapshot& frame,DWORD thread){
    auto& s=*impl_;
    if(!thread||thread!=GetCurrentThreadId()||s.thread!=thread||s.openingFailed)return Opening::Waiting;
    try{return s.PrepareOpening(local,frame);}
    catch(...){
        s.openingFailed=true;
        if(s.callbacks.log)s.callbacks.log(std::string("native_opening_shares rejected stage=")+s.openingStage);
        return Opening::Waiting;
    }
}
void NativeClientTrades::ObservePersonalShares(const char* stage)noexcept{impl_->ObservePersonalShares(stage);}
bool NativeClientTrades::HandleStock(CodeEvent& event,DWORD thread,const char* name){auto& s=*impl_;
    if(!name||std::strcmp(name,gameplay::HostStockEventName)||!s.character||!s.callbacks.guestController||!s.callbacks.guestController(s.character->controller))return false;
    if(event.CalledOriginal()){s.Recovery();return true;}
    if(!thread||thread!=s.thread||thread!=GetCurrentThreadId()){event.Override(true);return true;}
    if(s.basket||s.swap.locked){event.Override(true);s.Status("Finishing your deal.");return true;}
    bool commodities=false;
    try{
        if(s.Exchange(std::get<0>(event.Arguments()),nullptr,1)){s.ShortDeal(event,thread);return true;}
        commodities=s.Exchange(std::get<0>(event.Arguments()),nullptr,gameplay::CommodityTab).has_value();
        if(commodities){s.CommodityDeal(event,thread);return true;}
    }catch(...){
        if(event.CalledOriginal()){s.allocationFault=true;s.Status("Trade needs recovery. Rejoin this world.",true);}
        else{event.Override(true);s.Status(commodities?"Commodity trading is unavailable.":"Short selling is unavailable.",true);}
        return true;
    }
    event.Override(true);
    try{
        if(s.phase!=Phase::Idle||s.wallet->BlocksNativeTrading()||s.AllocationBusy()){s.Status("Waiting for stock synchronization.");return true;}
        std::vector<std::pair<unsigned,std::int64_t>> rows;
        const auto decision=gameplay::BeforeNativeHostStock(*s.engine,s.steam,thread,std::get<0>(event.Arguments()),std::get<2>(event.Arguments()),true,false,
            [&](unsigned slot,std::int64_t delta){rows.emplace_back(slot,delta);return true;});
        if(decision.code!=gameplay::HostStockCode::Approved||rows.empty()){s.Status("Select shares to buy or sell.",true);return true;}
        const auto current=s.callbacks.currentCharacter();const auto joined=s.session->GetJoinBootstrap();const auto frame=s.callbacks.currentWorld();
        if(!current||!joined||!Same(current->affinity,*joined)||!frame||frame->world!=current->affinity.remoteWorld||frame->session!=current->affinity.session||rows[0].first>=frame->companies.size()){s.Status("Reconnect to the host before trading.",true);return true;}
        if(frame->clock.marketClosed){s.Status("The stock market is closed.",true);return true;}
        RValue id;if(!AurieSuccess(s.engine->GetBuiltin("id",std::get<0>(event.Arguments()),NULL_INDEX,id)))return true;
        if(rows.size()>1){
            Impl::Basket deal{id.ToInt64(),{}};
            for(const auto& [slot,delta]:rows){
                if(slot>=frame->companies.size()){s.Status("A listing changed. Check the selected companies.",true);return true;}
                const auto& c=frame->companies[slot];
                deal.rows.push_back({slot,delta,c.generation,c.reportedPrice});
            }
            // Settle sales first so their proceeds can fund later purchases.
            std::stable_partition(deal.rows.begin(),deal.rows.end(),[](const auto& row){return row.delta<0;});
            s.basket=std::move(deal);return true;
        }
        const auto& issuer=frame->companies[rows[0].first];if(issuer.liquidation==1||issuer.name.empty()||!issuer.generation){s.Status("This company is unavailable.",true);return true;}
        s.StartOrder(rows[0].first,rows[0].second,id.ToInt64(),issuer.generation);return true;
    }catch(...){s.Status("The trade could not be prepared.",true);return true;}
}
bool NativeClientTrades::PrepareCompanyClosures(const clientworld::Snapshot& frame)noexcept{try{return impl_->PrepareClosures(frame);}catch(...){impl_->closureFault=true;return false;}}
void NativeClientTrades::RunCompanyClosures(CInstance* actual,DWORD thread)noexcept{try{impl_->ApplyClosure(actual,thread);}catch(...){impl_->closureFault=true;try{impl_->Status("Company settlement needs recovery.",true);impl_->LogClosureFailure();}catch(...){}}}
bool NativeClientTrades::PortfolioReserved()const noexcept{return impl_->swap.locked||impl_->phase==Phase::Checkpoint||impl_->order.has_value()||impl_->wallet->BlocksNativeTrading()||impl_->ClosureBusy()||impl_->AllocationBusy();}
bool NativeClientTrades::PersonalDayReserved()const noexcept{const auto& s=*impl_;
    return s.swap.locked||s.phase==Phase::Checkpoint||s.order.has_value()||s.wallet->BlocksNativeTrading()||s.ClosureBusy()||s.allocationFault
        ||(s.allocation&&s.allocation->record.has_value());
}
bool NativeClientTrades::QuiescentForRetirement()const noexcept{const auto& s=*impl_;
    // A failed title restore never binds a wallet or enters Idle.
    const bool inactive=s.phase==Phase::Idle||(s.phase==Phase::WaitingCharacter&&!s.character);
    return s.thread&&GetCurrentThreadId()==s.thread&&inactive&&!s.swap.locked&&!s.swap.request&&!s.basket&&!s.order&&!s.quote&&!s.receipt&&!s.pendingRequest
        &&!s.wallet->BlocksNativeTrading()&&s.wallet->CanShutdown()&&!s.ClosureBusy()&&!s.AllocationBusy();
}
bool NativeClientTrades::ResetAfterRetirement()noexcept{try{
    if(!QuiescentForRetirement())return false;
    auto next=std::make_unique<Impl>();next->engine=impl_->engine;next->module=impl_->module;next->steam=impl_->steam;next->session=impl_->session;next->callbacks=impl_->callbacks;
    next->BuildWallet();impl_=std::move(next);return true;
}catch(...){return false;}}
std::optional<clientwallet::CompletedFrontier> NativeClientTrades::CompletedForCheckpoint()const noexcept{
    const auto& s=*impl_;
    // A checkpoint phase has no escrow or unresolved receipt. The optional
    // order is still only local intent; no quote exists before its save.
    if(!s.thread||GetCurrentThreadId()!=s.thread||(s.phase!=Phase::Idle&&s.phase!=Phase::Checkpoint)
        ||(s.phase==Phase::Idle&&s.order)||s.quote||s.receipt||s.pendingRequest||s.ClosureBusy())return {};
    auto frontier=s.wallet->CompletedForCheckpoint();
    if(frontier&&!frontier->epoch)try{frontier->opening=s.openingPositions;}catch(...){return {};}
    return frontier;
}
bool NativeClientTrades::CanShutdown()const noexcept{return impl_->phase!=Phase::Checkpoint&&impl_->wallet->CanShutdown();}
}
