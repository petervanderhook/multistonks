#include "../session-limits.hpp"
#include "native-gameplay.hpp"
#include "native-market.hpp"
#include "native-stock-split.hpp"
#include "native-onboarding-market.hpp"
#include "action-json.hpp"
#include "native-host-stock-guard.hpp"
#include "../actor-initialization/native-host-load.hpp"
#include "native-stock-time.hpp"
#include "../ledger/opening-shares.hpp"
#include "native-amy-time.hpp"
#include "ordinary-long-eligibility.hpp"
#include "../ledger/shared-stock-custody.hpp"
#include "../ledger/stock-swap.hpp"
#include "../client-character/trade-assets.hpp"
#include "../day-transition/native-guest-company-delete.hpp"
#include "native-company-closure.hpp"
#include "native-company-merger.hpp"
#include "native-property-catalog.hpp"
#include "../client-character/native-client-cash-grant.hpp"
#include "../src/native-session-bridge.hpp"
#include "../src/actor-bootstrap-protocol.hpp"
#include "../actor-initialization/guest-creation.hpp"
#include "../actor-initialization/host-opening-store.hpp"
#include "../actor-initialization/native-perk-draft.hpp"
#include "../actor-initialization/native-character-catalog.hpp"
#include "../actor-initialization/character-catalog-protocol.hpp"
#include "../quote-probe/native-quote-probe.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace stonks::gameplay {
namespace {
namespace aj=actionjson;namespace ho=hostopening;
using Key=trade::Key;using namespace YYTK;
void Need(bool value){if(!value)throw 1;}
bool Nonzero(const Key& k){return std::any_of(k.begin(),k.end(),[](auto x){return x!=0;});}
std::string Hex(const Key& k){return game::actorprotocol::Hex(k);}
std::string HexDigest(const custody::Digest& digest){constexpr char h[]="0123456789abcdef";std::string out;out.reserve(64);for(auto b:digest){out+=h[b>>4];out+=h[b&15];}return out;}
Key NewKey(){Key k{};Need(BCryptGenRandom(nullptr,k.data(),static_cast<ULONG>(k.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0&&Nonzero(k));return k;}
Key ReadKey(std::string_view text){Need(text.size()==32);Key k{};for(std::size_t i=0;i<k.size();++i){auto digit=[](char c)->unsigned{if(c>='0'&&c<='9')return c-'0';Need(c>='a'&&c<='f');return c-'a'+10;};k[i]=static_cast<unsigned char>(digit(text[i*2])*16+digit(text[i*2+1]));}Need(Nonzero(k));return k;}
std::string Json(std::string_view s){std::string out="\"";constexpr char h[]="0123456789abcdef";for(unsigned char c:s){if(c=='"'||c=='\\'){out+='\\';out+=static_cast<char>(c);}else if(c<32){out+="\\u00";out+=h[c>>4];out+=h[c&15];}else out+=static_cast<char>(c);}return out+'"';}
std::string Real(double n){Need(std::isfinite(n));char b[64]{};auto r=std::to_chars(b,b+sizeof(b),n,std::chars_format::general,std::numeric_limits<double>::max_digits10);Need(r.ec==std::errc{});return {b,r.ptr};}
std::string Error(const char* code){return std::string("{\"ok\":false,\"code\":")+Json(code)+"}";}
std::uint64_t UInt(const aj::Object& o,const char* name){const auto n=aj::Integer(o,name);Need(n.has_value());return *n;}
const std::string& Str(const aj::Object& o,const char* name){const auto* s=aj::String(o,name);Need(s);return *s;}
custody::Intent CustodyIntent(const aj::Object& o){
    Need(aj::ExactKeys(o,{"kind","quote","issuer","generation","side","quantity","incarnation","playerRevision","worldRevision","marketRevision","issuerRevision"}));
    const auto side=Str(o,"side");Need(side=="buy"||side=="sell");custody::Intent intent;
    intent.quote=ReadKey(Str(o,"quote"));intent.issuer=ReadKey(Str(o,"issuer"));intent.generation=UInt(o,"generation");intent.side=side=="buy"?custody::Side::Buy:custody::Side::Sell;intent.quantity=UInt(o,"quantity");intent.incarnation=UInt(o,"incarnation");
    intent.playerRevision=UInt(o,"playerRevision");intent.worldRevision=UInt(o,"worldRevision");intent.marketRevision=UInt(o,"marketRevision");intent.issuerRevision=UInt(o,"issuerRevision");return intent;
}
const ho::Value& Field(const ho::Value::Object& object,std::string_view name){auto i=std::find_if(object.begin(),object.end(),[&](const auto& x){return x.first==name;});Need(i!=object.end());return i->second;}
const ho::Value::Object& Object(const ho::Value::Object& o,const char* name){return std::get<ho::Value::Object>(Field(o,name).data);}

double Number(const ho::Value& value){return std::visit([](const auto& v)->double{using T=std::decay_t<decltype(v)>;if constexpr(std::is_same_v<T,double>||std::is_same_v<T,std::int32_t>||std::is_same_v<T,std::int64_t>){double n=static_cast<double>(v);Need(std::isfinite(n));return n;}else{throw 1;}},value.data);}
std::uint64_t Money(double n){Need(std::isfinite(n)&&n>=0&&n<=static_cast<double>(trade::Max)&&std::floor(n)==n);return static_cast<std::uint64_t>(n);}
std::uint64_t NativeUInt(const RValue& value,bool identity=false){
    if(identity&&value.m_Kind==VALUE_REF){const auto n=value.ToInt64();Need(n>=0&&static_cast<std::uint64_t>(n)<=trade::Max);return static_cast<std::uint64_t>(n);}
    switch(value.m_Kind){
    case VALUE_REAL:return Money(value.m_Real);
    case VALUE_INT32:Need(value.m_i32>=0);return static_cast<std::uint64_t>(value.m_i32);
    case VALUE_INT64:Need(value.m_i64>=0&&static_cast<std::uint64_t>(value.m_i64)<=trade::Max);return static_cast<std::uint64_t>(value.m_i64);
    default:throw 1;
    }
}
bool NativePredicate(const RValue& value){
    if(value.m_Kind==VALUE_BOOL){const auto n=value.ToDouble();Need(n==0||n==1);return n==1;}
    const auto n=NativeUInt(value);Need(n<=1);return n==1;
}
// Detached native DATA only. Unknown callback/object kinds retain their kind
// tag, never their address, contents, or an executable representation.
std::string CompanySourceValue(const RValue& value){const auto kind=static_cast<unsigned>(value.m_Kind);std::string out="{\"kind\":"+std::to_string(kind);
 if(value.m_Kind==VALUE_STRING){const auto text=value.ToString();Need(text.size()<=384&&text.find('\0')==std::string::npos);out+=",\"text\":"+Json(text);}
 else if(value.m_Kind==VALUE_REAL||value.m_Kind==VALUE_INT32||value.m_Kind==VALUE_INT64||value.m_Kind==VALUE_BOOL){const auto n=value.ToDouble();Need(std::isfinite(n)&&std::abs(n)<=static_cast<double>(trade::Max));out+=",\"number\":"+Real(n);}
 else if(value.m_Kind!=VALUE_UNDEFINED&&value.m_Kind!=VALUE_NULL)out+=",\"unsupported\":true";
 return out+"}";
}
std::uint64_t RoundedMoney(double n){Need(std::isfinite(n)&&n>=0&&n<=static_cast<double>(trade::Max));return Money(std::floor(n+0.5));}
std::uint64_t RegularLongFee(std::uint64_t gross,double retained,trade::Side side,const std::function<double(double)>& nativeRound){
    Need(gross&&gross<=trade::Max&&std::isfinite(retained)&&retained>=0&&retained<=1&&static_cast<bool>(nativeRound));
    // Native regular-long Buy has no fee. Sale kommisia is the retained
    // fraction: round NET proceeds once, then deduct the remainder from gross.
    // This preserves the existing whole-yen gross policy; it does not grant
    // server authority over a cooperative client's native wallet.
    if(side==trade::Side::Buy)return 0;Need(side==trade::Side::Sell);
    const auto net=nativeRound(static_cast<double>(gross)*retained);
    Need(std::isfinite(net)&&net>=0&&net<=static_cast<double>(gross));
    return gross-Money(net);
}

}
struct NativeGameplay::Impl {
    // No zero-profile fallback: a separately reviewed native perk-aware guest
    // factory must replace this explicit unavailable state before any grant.
    static constexpr bool FinancialFactoryAvailable=false;
    unsigned hostStartingCash=0;
    std::uint64_t BaseCash(double preset) const { return hostStartingCash?hostStartingCash:Money(preset); }
    YYTKInterface* engine=nullptr;Aurie::AurieModule* module=nullptr;game::NativeSessionBridge* session=nullptr;quoteprobe::NativeQuoteProbe* quote=nullptr;
    actorcontext::calendar::NativeCalendarObserver* calendar=nullptr;
    std::unique_ptr<NativeStockTime> stockTime;std::unique_ptr<NativeAmyTime> amyTime;
    std::optional<std::int64_t> clockController;std::uint64_t scopeFailures=0,amyScopeFailures=0,amyForwarded=0,amyPreserved=0;bool timeInstalled=false;
    bool steam=false,configured=false,ready=false,failed=false,attempted=false,resumedHost=false;DWORD thread=0;const char* stage="waiting_owned_world";
    std::string checkpointWait;
    // Unknown or retained finance protects native supply by default. This can
    // become false ONLY for a proven untouched authenticated roster. Suspend
    // never clears it; a future first financial grant must set it beforehand.
    bool stockProtectionRequired=true;
    bool perkProbeAllowed=false,perkProbeAttempted=false;
    bool nativeClientOwnedAllowed=false;
    bool nativeCashGrantsAvailable=false;
    std::unique_ptr<custody::Store> custodyStore;
    NativeGameplay::CustodyExecutionGate custodyExecutionGate;
    std::uint64_t custodyWorldRevision=0;
    std::uint64_t playerChangeSerial=0;
    std::optional<characterselection::Catalog> perkCatalog;const char* lastCatalogFailure=nullptr;
    const char* lastBindWait=nullptr;std::uint64_t nextBindRead=0;
    std::filesystem::path root;Log log;std::optional<creation::Record> ticket;std::optional<ho::Record> source;
    std::optional<NativeMarketFrame> frame;std::uint64_t marketRevision=0,publicRevision=0,nextRead=0;guestcreation::Catalog catalog;
    struct CompanySourcePending {Key world{},host{},event{},issuer{};std::uint64_t generation=0,caller=0;unsigned slot=0;std::string data;std::optional<companyclosure::Bankruptcy> bankruptcy;};
    std::optional<CompanySourcePending> companyCollecting;std::vector<CompanySourcePending> companySources;
    struct CompanyMergerPending {CInstance* self=nullptr;CInstance* other=nullptr;
        unsigned acquirer=0,target=0;std::uint64_t caller=0;std::string data;companyclosure::Merger fact;bool standardDelete=false;
        std::optional<CompanySourcePending> deletion;};
    std::optional<CompanyMergerPending> companyMerger;
    bool companyCaptureFailed=false,companyRetentionFailed=false,companyPublicationPending=false,splitAwaitingDate=false;std::uint64_t companySourceRetryAt=0;
    bool CompanySourceWaiting()const noexcept{return !companyCaptureFailed&&!companyRetentionFailed
        &&(companyCollecting.has_value()||companyMerger.has_value()||!companySources.empty());}
    std::string CompanySourceColumns(unsigned slot){std::string out="[";bool comma=false;
        for(const char* name:{"company_name","company_field","company_price","company_stockprice","company_number_a","company_liq","company_profit","company_hype"}){
            auto array=engine->CallBuiltin("variable_global_get",{RValue(name)});std::size_t count=0;Need(array.m_Kind==VALUE_ARRAY&&Aurie::AurieSuccess(engine->GetArraySize(array,count))&&count<=4096&&slot<count);
            RValue* value=nullptr;Need(Aurie::AurieSuccess(engine->GetArrayEntry(array,slot,value))&&value);if(comma)out+=',';comma=true;out+=CompanySourceValue(*value);
        }return out+"]";
    }
    RValue CompanyCell(const char* name,unsigned slot){auto a=engine->CallBuiltin("variable_global_get",{RValue(name)});RValue* v=nullptr;
        Need(a.m_Kind==VALUE_ARRAY&&Aurie::AurieSuccess(engine->GetArrayEntry(a,slot,v))&&v);return *v;}
    bool CompanyObservationBound(CInstance* self){
        if(!thread||GetCurrentThreadId()!=thread||!configured||!ticket||!source||!custodyStore||!clockController||!frame||!self||!session->Hosting()||companyCaptureFailed)return false;
        const auto roster=session->GetHostBootstrap();const auto& provenance=source->opening.provenance;
        if(!roster||roster->session!=ticket->context.session||roster->hostIdentity!=ticket->context.host
            ||provenance.world!=ticket->worldId||provenance.session!=roster->session||provenance.host!=roster->hostIdentity)return false;
        const auto slot=engine->CallBuiltin("variable_global_get",{RValue("current_save_slot")});
        return slot.m_Kind==VALUE_STRING&&slot.ToString()==ticket->context.slotKey;
    }
    companyclosure::Bankruptcy PublicCompanyFact(unsigned slot,std::uint64_t generation){
        companyclosure::Bankruptcy f;f.slot=slot;f.generation=generation;
        const auto numeric=[&](const char* name){auto v=CompanyCell(name,slot);Need(v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64);return v.ToDouble();};
        const auto name=CompanyCell("company_name",slot);Need(name.m_Kind==VALUE_STRING);f.name=name.ToString();
        f.field=NativeUInt(CompanyCell("company_field",slot));f.issued=NativeUInt(CompanyCell("company_number_a",slot));
        f.date=engine->CallBuiltin("variable_global_get",{RValue("mydata")}).ToDouble();f.capitalization=numeric("company_price");f.stockValue=numeric("company_stockprice");f.profit=numeric("company_profit");f.hype=numeric("company_hype");
        Need(companyclosure::Valid(f)&&numeric("company_liq")==0);return f;
    }
    std::optional<companyclosure::Bankruptcy> BankruptcyFact(unsigned slot,std::uint64_t generation,std::uint64_t caller,int count,RValue** args){
        if(caller!=(steam?0x5a9dd4ULL:0x5aa6f4ULL)||count!=5||!args||frame->issuers[slot].hostHeld)return {};
        if(NativeUInt(*args[1])!=1||NativeUInt(*args[2])!=0||NativeUInt(*args[3])!=0||args[4]->m_Kind!=VALUE_UNDEFINED)return {};
        return PublicCompanyFact(slot,generation);
    }
    std::optional<std::uint64_t> MergerRound(double number){
        if(!std::isfinite(number)||number<0||number>static_cast<double>(custody::Max))return {};
        // The AOT CALL target is a generic dispatcher. Its pinned metadata
        // names "round"; qualify that original name and ask the runner for
        // the builtin itself, rather than comparing it with the dispatcher.
        auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
        Need(!std::memcmp(base+(steam?0x2f4055c:0x2f43904),"round",6));
        void* routine=nullptr;MEMORY_BASIC_INFORMATION image{};
        Need(Aurie::AurieSuccess(engine->GetNamedRoutinePointer("round",&routine))&&routine&&VirtualQuery(routine,&image,sizeof(image))
            &&image.State==MEM_COMMIT&&image.Type==MEM_IMAGE&&image.AllocationBase==base);
        return NativeUInt(engine->CallBuiltin("round",{RValue(number)}));
    }
    void DrainCompanySources(){if(!custodyStore||companySources.empty()||companyRetentionFailed||GetTickCount64()<companySourceRetryAt)return;companySourceRetryAt=GetTickCount64()+100;
        // A native day can finish more than one closure. Drain its bounded
        // batch before publishing that day's market, rather than one per Tick.
        while(!companySources.empty()){
        const auto& c=companySources.front();const auto stored=custodyStore->RetainClosureSource(c.world,c.host,c.event,c.issuer,c.generation,c.data);
        if((stored.code==custody::Code::Committed||stored.code==custody::Code::Duplicate)&&stored.source){
            if(log)log("gameplay native_company_source durable=1 original_returned=1 financial_apply=0 event="+Hex(c.event)+" fingerprint="+HexDigest(stored.source->fingerprint));companySources.erase(companySources.begin());
        }else {if(stored.code!=custody::Code::Busy){Say("native_company_source retention_failed=1 financial_apply=0");companyCaptureFailed=companyRetentionFailed=true;}return;}
        }
    }
    void Say(const char* text){if(log)log(std::string("gameplay ")+text);}
    void Set(const char* name,const RValue& value){engine->CallBuiltin("variable_global_set",{RValue(name),value});}
    ledger::ReceiptStore* Store(){Need(thread&&GetCurrentThreadId()==thread);return session->HostReceiptStore();}
    bool Context(const game::AuthenticatedActionContext& c){return FinancialFactoryAvailable&&configured&&ready&&!failed&&ticket&&c.session==ticket->context.session&&c.player!=ticket->context.host&&Store();}
    bool CustodyIdentity(const game::AuthenticatedActionContext& c){
        if(!nativeClientOwnedAllowed||!configured||!ticket||!source||!custodyStore
            ||!c.connectionGeneration||c.session!=ticket->context.session||c.player==ticket->context.host)return false;
        // Fetch the existing session store afresh in this synchronous callback;
        // it supplies authenticated roster membership only, never TFIN balances.
        auto* db=Store();const auto roster=session->GetHostBootstrap();
        return db&&roster&&roster->session==c.session&&roster->hostIdentity==ticket->context.host
            &&std::find(roster->approvedActors.begin(),roster->approvedActors.end(),c.player)!=roster->approvedActors.end()
            &&db->ReadActor(c.player).has_value();
    }
    bool propertyMarketAllowed=false;std::uint64_t nextPropertyRead=0;std::string propertyStage;
    std::optional<propertycatalog::Catalog> propertyCatalog;
    std::optional<custody::PropertyMarket> propertyMarket;
    bool RefreshProperties(){
        if(!propertyMarketAllowed||!thread||thread!=GetCurrentThreadId()||!custodyStore||!ticket||!OwnedWorld())return false;
        const char* captureStage="input";const auto captured=propertycatalog::Capture(*engine,thread,&captureStage);
        if(!captured){const auto failure=std::string("native_")+captureStage;if(propertyStage!=failure){propertyStage=failure;Say(("property_catalog unavailable stage="+failure).c_str());}return false;}
        const auto old=custodyStore->ReadPropertyMarket(ticket->worldId);
        if(old&&old->generation==custody::Max&&old->fingerprint!=captured->fingerprint)return false;
        const auto generation=old?(old->fingerprint==captured->fingerprint?old->generation:old->generation+1):1;
        const auto bound=propertycatalog::Bind(ticket->worldId,generation,*captured);if(!bound)return false;
        const auto result=custodyStore->PublishPropertyMarket(ticket->worldId,ticket->context.host,*bound);
        if(result!=custody::Code::Committed&&result!=custody::Code::Duplicate)return false;
        const auto current=custodyStore->ReadWorld();if(!current)return false;custodyWorldRevision=current->revision;
        propertyCatalog=captured;propertyMarket=bound;
        if(propertyStage!="ready"||result==custody::Code::Committed){propertyStage="ready";Say(("property_catalog native_ready=1 generation="+std::to_string(generation)+" lots="+std::to_string(bound->offers.size())+" pools="+std::to_string(bound->pools.size())+" native_purchase_applied=0").c_str());}
        return true;
    }
    bool CustodyContext(const game::AuthenticatedActionContext& c){return !failed&&CustodyIdentity(c)&&OwnedWorld();}
    void Suspend() noexcept {const bool first=!failed;ready=false;failed=true;try{session->AllowWorldPublication(false);if(auto* db=Store())if(auto roster=session->GetHostBootstrap())for(const auto& p:roster->approvedActors)db->DisableFinancialTrading(p);if(first&&log)log(std::string("gameplay financial_actions_suspended stage=")+stage);}catch(...) {}}
    // A detached listener or a suspended financial profile still owns this
    // world's clock. Only a positively observed different controller leaves
    // the MP scope; missing/ambiguous objects fail closed.
    bool OwnedWorld(){if(!clockController)return false;Need(thread&&GetCurrentThreadId()==thread);
        const auto type=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
        NativeUInt(type,true);Need(NativeUInt(engine->CallBuiltin("instance_number",{type}))==1);
        const auto control=engine->CallBuiltin("instance_find",{type,RValue(0)});Need(NativePredicate(engine->CallBuiltin("instance_exists",{control})));
        const auto id=engine->CallBuiltin("variable_instance_get",{control,RValue("id")});
        const auto actual=NativeUInt(id,true);return actual==static_cast<std::uint64_t>(*clockController);
    }
    bool ControllerInactiveDuringOwnedUi(){
        if(!configured||!clockController||!ticket||!source||!session->Hosting()||!thread||thread!=GetCurrentThreadId())return false;
        const auto slot=engine->CallBuiltin("variable_global_get",{RValue("current_save_slot")});
        if(slot.m_Kind!=VALUE_STRING||slot.ToString()!=ticket->context.slotKey)return false;
        const auto type=engine->CallBuiltin("asset_get_index",{RValue("o_control")});NativeUInt(type,true);
        return NativeUInt(engine->CallBuiltin("instance_number",{type}))==0;
    }
    void CheckClock(){const auto count=stockTime->Counts().scopeFailures;if(count!=scopeFailures){scopeFailures=count;stage="stock_time_scope_fault";Suspend();}
        const auto amy=amyTime->Counts();if(amy.forwarded!=amyForwarded||amy.preserved!=amyPreserved||amy.scopeFailures!=amyScopeFailures){
            amyForwarded=amy.forwarded;amyPreserved=amy.preserved;
            if(log)log(std::string("gameplay amy_time forwarded=")+std::to_string(amy.forwarded)+" preserved="+std::to_string(amy.preserved)+" scope_failures="+std::to_string(amy.scopeFailures));
        }
        if(amy.scopeFailures!=amyScopeFailures){amyScopeFailures=amy.scopeFailures;stage="amy_time_scope_fault";Suspend();}}
    void ResetFinancial(){session->AllowWorldPublication(false);if(auto* db=Store())if(auto roster=session->GetHostBootstrap())for(const auto& p:roster->approvedActors)db->DisableFinancialTrading(p);
        configured=ready=failed=attempted=resumedHost=false;companyPublicationPending=false;splitAwaitingDate=false;stockProtectionRequired=true;lastBindWait=nullptr;nextBindRead=0;
        ticket.reset();source.reset();frame.reset();perkCatalog.reset();lastCatalogFailure=nullptr;marketRevision=publicRevision=nextRead=0;catalog={};stage="waiting_owned_world";
        custodyStore.reset();custodyWorldRevision=0;
        nativeCashGrantsAvailable=false;
        Set("stonks_mp_application_market_owned",RValue(0.0));
    }
    void WaitForNative(const char* label){if(lastBindWait==label)return;lastBindWait=label;
        if(log)log(std::string("gameplay waiting_owned_world stage=")+(label?label:"native_market_unavailable"));}
    void ProbeCapturedPerks(){
        if(!perkProbeAllowed||perkProbeAttempted||!configured||failed||!source||!OwnedWorld())return;
        perkProbeAttempted=true;
        try{
            // Only the ACTUAL native-confirmed host selection is used by this
            // diagnostic. No guest/catalog proposal can enter this path.
            const auto& p=source->opening.provenance;
            const auto& traits=Object(Object(source->opening.fields,"selectionBeforeGostart"),"traits");
            std::vector<std::string> ids;
            for(const auto& [id,value]:traits){const double n=std::holds_alternative<bool>(value.data)?(std::get<bool>(value.data)?1.0:0.0):Number(value);
                Need(n==0||n==1);if(n==1){Need(characterselection::KnownNativePerk(id));ids.push_back(id);}}
            if(std::find(ids.begin(),ids.end(),"gambler")!=ids.end()){Say("perk_draft_probe requires_durable_random_input whole_actor_ready=0");return;}
            Need(quote->BindEngineThread(thread));
            perkdraft::NativePerkDraft evaluator(engine,steam,[&]{return quote->ObserveStateFingerprint();});Need(evaluator.BindEngineThread(thread));
            const perkdraft::Context context{p.world,p.session,p.host,p.requestId,p.creationEpoch,p.selectionFingerprint};
            const auto result=evaluator.Evaluate(context,ids);
            const auto code=result.draft?perkdraft::CompareCapturedSelection(*result.draft,*source):result.code;
            if(log)log(std::string("gameplay perk_draft_probe code=")+perkdraft::Name(code)+" selected="+std::to_string(ids.size())+" native_invoked="+std::to_string(result.nativeEvaluationInvoked?1:0)
                +" stage="+perkdraft::Name(result.diagnostic.stage)+" field="+perkdraft::Name(result.diagnostic.field)+" kind="+std::to_string(result.diagnostic.nativeKind)+" native_actor_initialization_pending=1 whole_actor_ready=0");
            // Any rejected result after entering native evaluation is a
            // possible partial mutation; preflight-only rejection is inert.
            if(result.nativeEvaluationInvoked&&code!=perkdraft::Code::DraftEvaluated&&code!=perkdraft::Code::SelectionMatched){
                if(log)log(std::string("gameplay perk_draft_witness stage=")+quote->FixedStage()+" reason="+quote->FixedReason());
                stage="perk_draft_probe_fault";Suspend();
            }
        }catch(...){Say("perk_draft_probe rejected whole_actor_ready=0");}
    }
    bool UntouchedFinancialRoster(ledger::ReceiptStore& db,const game::HostBootstrap& roster){
        // NativeSession creates a playable roster (no dedicated worker) in its fresh
        // session DB. Any grant/economic mutation advances these revisions.
        // Missing, changed, duplicated or retained actors cannot disable the
        // host supply guard merely because the current factory is unavailable.
        if(db.CurrentSession()!=roster.session||db.WorldRevision()!=0||db.TradingMarketRevision()!=0
            ||roster.approvedActors.empty()||roster.approvedActors.size()>stonks::PlayerCapacity)return false;
        unsigned host=0;
        for(std::size_t i=0;i<roster.approvedActors.size();++i){const auto& player=roster.approvedActors[i];
            if(!Nonzero(player)||std::find(roster.approvedActors.begin(),roster.approvedActors.begin()+i,player)!=roster.approvedActors.begin()+i)return false;
            if(player==roster.hostIdentity)++host;
            const auto actor=db.ReadActor(player);
            if(!actor||actor->revision!=0||actor->bytes!="{\"state\":\"uninitialized\"}"||db.ReadCharacter(player))return false;
        }
        return host==(session->IsWorldWorker()?0u:1u);
    }
    onboarding::Date StartDate(){Need(source.has_value());const auto n=Number(Field(Object(source->opening.fields,"controller"),"mydatetime"));
        const RValue date(n);auto part=[&](const char* name){const auto v=engine->CallBuiltin(name,{date});Need(v.IsNumberConvertible());return static_cast<int>(Money(v.ToDouble()));};
        onboarding::Date d{part("date_get_year"),part("date_get_month"),part("date_get_day")};Need(onboarding::ValidDate(d));return d;}
    std::string Public(const NativeMarketFrame& f,std::uint64_t revision,std::uint64_t economicRevision){std::string text="{\"revision\":"+std::to_string(revision)+",\"world\":"+Json(Hex(ticket->worldId))+",\"marketRevision\":"+std::to_string(economicRevision)+",\"date\":{\"year\":"+std::to_string(f.date.year)+",\"month\":"+std::to_string(f.date.month)+",\"day\":"+std::to_string(f.date.day)+",\"day_of_week\":"+std::to_string(f.weekday)+",\"hour\":"+std::to_string(f.hour)+"},\"indicators\":{\"market\":"+Real(f.market)+",\"trend\":"+Real(f.trend)+",\"inflation\":"+Real(f.inflation)+"},\"companies\":[";
        bool comma=false;for(const auto& i:f.issuers)if(i.active){if(comma)text+=',';comma=true;text+="{\"id\":"+Json(Hex(FreshWorldIssuer(ticket->worldId,i.slot,i.generation)))+",\"name\":"+Json(i.name)+",\"report_price\":"+Real(i.reportedPrice)+",\"capitalization\":"+Real(i.capitalization)+",\"issued\":"+std::to_string(i.issued)+",\"price\":"+Real(i.capitalization/static_cast<double>(i.issued))+"}";}return text+"]}";}
    void RefreshNativeStockClosed(const NativeMarketFrame& current){
        const auto previousStage=stage;
        stage="stock_ui_thread";Need(thread&&thread==GetCurrentThreadId());
        stage="stock_ui_asset";const auto type=engine->CallBuiltin("asset_get_index",{RValue("o_birza")});NativeUInt(type,true);
        stage="stock_ui_count";const auto count=NativeUInt(engine->CallBuiltin("instance_number",{type}));Need(count<=1);if(!count){stage=previousStage;return;}
        stage="stock_ui_find";const auto self=engine->CallBuiltin("instance_find",{type,RValue(0)});
        stage="stock_ui_exists";Need(NativePredicate(engine->CallBuiltin("instance_exists",{self})));
        stage="stock_ui_id";const auto id=NativeUInt(engine->CallBuiltin("variable_instance_get",{self,RValue("id")}),true);Need(id<=INT32_MAX);
        // Native notifications can temporarily deactivate the stock window.
        // Its actual native instance RValue remains a valid builtin target;
        // SDK GetInstanceObject is active-only and is unnecessary here.
        stage="stock_ui_object_index_read";const auto actualType=engine->CallBuiltin("variable_instance_get",{self,RValue("object_index")});
        stage="stock_ui_object_index_match";Need(NativeUInt(actualType,true)==NativeUInt(type,true));
        stage="stock_ui_closed_exists";Need(NativePredicate(engine->CallBuiltin("variable_instance_exists",{self,RValue("holyday")})));
        stage="stock_ui_closed_read";const auto previous=NativePredicate(engine->CallBuiltin("variable_instance_get",{self,RValue("holyday")}));
        // Original o_birza.Create copies control.holyday then overlays the
        // HOST'S personal work availability and insider-trading ban. Preserve
        // those private overlays independently of the shared trading schedule;
        // only this fixed UI cache is refreshed, never any controller/calendar.
        stage="stock_ui_ban_exists";Need(NativePredicate(engine->CallBuiltin("variable_global_exists",{RValue("insader_zaborona")})));
        stage="stock_ui_ban_read";const auto ban=engine->CallBuiltin("variable_global_get",{RValue("insader_zaborona")});
        switch(ban.m_Kind){case VALUE_REAL:case VALUE_INT32:case VALUE_INT64:stage="stock_ui_ban_number";break;
        case VALUE_BOOL:stage="stock_ui_ban_bool_rejected";break;case VALUE_REF:stage="stock_ui_ban_ref_rejected";break;
        case VALUE_STRING:stage="stock_ui_ban_string_rejected";break;case VALUE_UNDEFINED:stage="stock_ui_ban_undefined_rejected";break;default:stage="stock_ui_ban_kind_rejected";break;}
        Need(ban.m_Kind==VALUE_REAL||ban.m_Kind==VALUE_INT32||ban.m_Kind==VALUE_INT64);
        stage="stock_ui_ban_finite";const auto n=ban.ToDouble();Need(std::isfinite(n));
        // Original o_birza.Create compares this native numeric field to1;
        // other positive values are not the ban state. Keep exact parity.
        const bool closed=current.hostPersonalClosed||n==1;
        if(previous!=closed){stage="stock_ui_closed_write";engine->CallBuiltin("variable_instance_set",{self,RValue("holyday"),RValue(closed?1.0:0.0)});
            stage="stock_ui_closed_readback";Need(NativePredicate(engine->CallBuiltin("variable_instance_get",{self,RValue("holyday")}))==closed);}
        stage=previousStage;
    }
    // The native base limit is in shares. Perks affect the character's
    // personal check, but cannot manufacture extra public inventory.
    static std::uint64_t Listed(const NativeIssuer& i){
        return NativeCustodyLimit(i.issued,i.custodyBase,0,0).value_or(0);
    }
    static bool Delisted(const NativeIssuer& i){
        return !i.active&&i.issued&&!i.name.empty()&&!i.hostHeld&&i.capitalization==0&&i.reportedPrice==0;
    }
    static custody::Issuer CustodyIssuer(const custody::Key& world,const NativeIssuer& i){
        // Keep the original count in native saves and on charts. Only the
        // tradable ledger has no supply after an inline zero-value write-off.
        return {FreshWorldIssuer(world,i.slot,i.generation),i.generation,Delisted(i)?0:i.issued,i.hostHeld,i.active};
    }
    bool Sync(){splitAwaitingDate=false;const auto previousStage=stage;try{stage="sync_owned_world";if(!configured||failed||!ticket)return false;
        stage="sync_session_store";auto* db=Store();if(!db)return false;
        stage="sync_opening_source";if(!source)return false;
        // A throwing original or incomplete retention must not publish the
        // half-observed corporate action as an ordinary market update.
        stage="sync_company_source_failed";Need(!companyCaptureFailed&&!companyRetentionFailed);
        // Pump may dispatch an authenticated request before this Tick drains
        // the just-returned original's bounded source queue. That request must
        // wait, without converting successful capture into a permanent fault.
        if(CompanySourceWaiting()){WaitForNative("company_source_retention_pending");session->AllowWorldPublication(false);return false;}
        stage="sync_native_market";const char* failure=nullptr;auto now=ReadNativeMarket(*engine,thread,&failure,calendar);
        if(!now){if(ControllerInactiveDuringOwnedUi()){WaitForNative("owned_ui_controller_inactive");session->AllowWorldPublication(false);return false;}stage=failure?failure:"sync_native_market_unknown";return false;}
        stage="sync_native_controller_match";if(!clockController||now->controller!=*clockController)return false;
        RefreshNativeStockClosed(*now);
        // Once per ACTUAL settled native date, outside the original daily
        // callback. Economic grants advance the receipt DB independently of
        // public/custody revisions. Intraday trades cannot recapture a day.
        if(custodyStore&&nativeCashGrantsAvailable&&(!frame||frame->date!=now->date)){
            const char* grantFailure=nullptr;const auto nativeMarket=ReadNativeOnboardingMarket(*engine,steam,thread,ticket->worldId,*now,&grantFailure,calendar);
            const auto observed=nativeMarket?cashgrant::ObserveDaily(*db,ticket->context.session,ticket->worldId,*nativeMarket):ledger::ResultCode::InvalidInput;
            if(observed!=ledger::ResultCode::Committed&&observed!=ledger::ResultCode::Duplicate){
                nativeCashGrantsAvailable=false;
                if(log)log(std::string("gameplay native_cash_grants_unavailable stage=")+(grantFailure?grantFailure:"settled_reference_rejected")+" financial_ready=0");
            }
        }
        if(frame&&SameEconomicMarket(*frame,*now)){
            if(frame->weekday!=now->weekday||frame->hour!=now->hour){Need(publicRevision<trade::Max);const auto next=publicRevision+1;
                Set("stonks_mp_native_public_revision",RValue(static_cast<double>(next)));Set("stonks_mp_native_public_world",RValue(Public(*now,next,marketRevision)));
                publicRevision=next;}frame=std::move(now);companyPublicationPending=false;stage=previousStage;return true;
        }
        Need(marketRevision<trade::Max&&publicRevision<trade::Max);const auto revision=marketRevision+1,nextPublic=publicRevision+1;
        if(custodyStore){
            std::vector<custody::Issuer> issuers;
            for(const auto& i:now->issuers)if(i.generation)issuers.push_back(CustodyIssuer(ticket->worldId,i));
            const auto world=custodyStore->ReadWorld();Need(world&&world->world==ticket->worldId);
            auto pending=custodyStore->PendingClosureSources(ticket->worldId);Need(pending.has_value());std::vector<custody::Closure> closures;
            // Alarm 7 bypasses delete_company. Record its terminal state only
            // for the same, previously live issuer, before advancing custody.
            if(frame)for(const auto& i:now->issuers){
                if(!Delisted(i)||i.slot>=frame->issuers.size())continue;
                const auto& old=frame->issuers[i.slot];
                if(!old.active||old.slot!=i.slot||!old.generation||old.generation!=i.generation||
                   old.name!=i.name||old.issued!=i.issued||NativeUInt(CompanyCell("company_liq",i.slot))!=1)continue;
                const auto id=FreshWorldIssuer(ticket->worldId,i.slot,i.generation);
                if(std::any_of(pending->begin(),pending->end(),[&](const auto& row){return row.issuer==id;}))continue;
                companyclosure::Bankruptcy fact;fact.slot=i.slot;fact.generation=i.generation;fact.name=i.name;
                fact.issued=i.issued;fact.delisted=true;
                fact.date=engine->CallBuiltin("variable_global_get",{RValue("mydata")}).ToDouble();
                const auto encoded=companyclosure::Encode(fact);Need(!encoded.empty());
                const auto stored=custodyStore->RetainClosureSource(ticket->worldId,ticket->context.host,NewKey(),id,i.generation,
                    "{\"schema\":1,\"delistingFact\":\""+encoded+"\"}");
                Need(stored.code==custody::Code::Committed&&stored.source);
                pending->push_back(*stored.source);
            }
            for(const auto& retained:*pending){
                if(const auto merger=companyclosure::MergerFromSource(retained)){
                    const auto& f=merger->target;const auto& a=merger->acquirer;
                    const auto acquiringId=FreshWorldIssuer(ticket->worldId,a.slot,a.generation);
                    Need(FreshWorldIssuer(ticket->worldId,f.slot,f.generation)==retained.issuer);
                    const auto old=custodyStore->ReadIssuer(ticket->worldId,retained.issuer),acquirer=custodyStore->ReadIssuer(ticket->worldId,acquiringId);
                    Need(old&&acquirer&&old->active&&old->generation==f.generation&&old->issued==f.issued&&acquirer->active&&acquirer->generation==a.generation&&acquirer->issued==a.issued);
                    const auto current=std::find_if(now->issuers.begin(),now->issuers.end(),[&](const auto& i){return i.slot==f.slot;});
                    const auto acquiring=std::find_if(now->issuers.begin(),now->issuers.end(),[&](const auto& i){return i.slot==a.slot;});
                    Need(current!=now->issuers.end()&&current->generation==f.generation&&!current->active&&!current->issued
                        &&acquiring!=now->issuers.end()&&acquiring->active&&acquiring->generation==a.generation&&acquiring->issued==merger->issuedAfter);
                    const auto issued=merger->issuedAfter-a.issued;Need(acquiring->hostHeld>=acquirer->outsideOwned&&acquiring->hostHeld-acquirer->outsideOwned<=issued);
                    const auto holders=custodyStore->ReadMergerHolders(ticket->worldId,retained.issuer);Need(holders.has_value());
                    const auto grants=companyclosure::PlanMergerGrants(*merger,*holders,issued-(acquiring->hostHeld-acquirer->outsideOwned),[&](double n){return MergerRound(n);});Need(grants.has_value());
                    custody::Closure c{retained.event,retained.issuer,retained.fingerprint,retained.generation,old->revision};
                    c.merger=custody::Merger{acquiringId,a.generation,acquirer->revision,a.issued,merger->issuedAfter,*grants};closures.push_back(std::move(c));continue;
                }
                const auto fact=companyclosure::FromSource(retained);if(!fact)continue;
                const auto old=custodyStore->ReadIssuer(ticket->worldId,retained.issuer);Need(old&&old->generation==fact->generation);
                const auto current=std::find_if(now->issuers.begin(),now->issuers.end(),[&](const auto& i){return i.slot==fact->slot;});
                Need(current!=now->issuers.end()&&current->generation==fact->generation&&!current->active);
                if(fact->delisted)Need(Delisted(*current)&&current->issued==fact->issued&&current->name==fact->name&&old->issued==fact->issued);
                else Need(!current->issued);
                closures.push_back({retained.event,retained.issuer,retained.fingerprint,retained.generation,old->revision});}
            std::vector<custody::StockSplit> splits;
            if(frame)for(const auto& i:now->issuers){
                if(!i.active||i.slot>=frame->issuers.size())continue;
                const auto& old=frame->issuers[i.slot];
                if(!old.active||old.slot!=i.slot||old.generation!=i.generation||old.name!=i.name||old.issued==i.issued)continue;
                const auto today=std::floor(engine->CallBuiltin("variable_global_get",{RValue("mydata")}).ToDouble());
                const auto notice=NativeSplit(*engine,i.slot,i.name,today);
                if(!notice){
                    // Supply can change in the rollover callback before the date
                    // field advances. Keep the prior registry until both halves
                    // of that same native day are visible to the worker.
                    if(NativeSplit(*engine,i.slot,i.name,today+1)){
                        splitAwaitingDate=companyPublicationPending=true;
                        session->AllowWorldPublication(false);
                        stage="awaiting_split_date";
                        return false;
                    }
                    continue;
                }
                const custody::StockSplit split{FreshWorldIssuer(ticket->worldId,i.slot,i.generation),i.generation,
                    old.issued,notice->factor,notice->Reverse(),static_cast<std::uint64_t>(today)};
                if(split.Scale(old.issued)==i.issued)splits.push_back(split);
            }
            const auto result=closures.empty()?custodyStore->PublishMarket(ticket->worldId,world->revision,revision,issuers,splits)
                :custodyStore->PublishClosedMarket(ticket->worldId,ticket->context.host,world->revision,revision,issuers,closures,splits);
            if(result!=custody::Code::Committed&&result!=custody::Code::Duplicate){
                if(log)log(std::string("gameplay custody_market_rejected code=")+custody::Name(result));
                stage="custody_market_rejected";Suspend();return false;
            }
            const auto updated=custodyStore->ReadWorld();Need(updated.has_value());custodyWorldRevision=updated->revision;
            if(!closures.empty()||!splits.empty())++playerChangeSerial;
            if(!splits.empty()&&log)log("gameplay stock_splits committed="+std::to_string(splits.size()));
            if(!closures.empty()&&log)log("gameplay native_company_closures custody_committed="+std::to_string(closures.size())+" client_financial_apply=0");
        }else{
            const auto market=SettledMarket(ticket->worldId,*now,revision);const auto issuers=TradingIssuers(ticket->worldId,*now,revision,true);
            const auto result=frame&&frame->date==now->date
                ?db->RefreshTradingMarket(ticket->context.session,ticket->worldId,db->WorldRevision(),market,issuers)
                :db->PublishTradingMarket(ticket->context.session,ticket->worldId,db->WorldRevision(),market,issuers);
            if(result!=ledger::ResultCode::Committed&&result!=ledger::ResultCode::Duplicate){Suspend();return false;}
        }
        Need(ExportIssuerIds(*engine,ticket->worldId,*now));
        Set("stonks_mp_application_market_owned",RValue(1.0));Set("stonks_mp_native_public_revision",RValue(static_cast<double>(nextPublic)));Set("stonks_mp_native_public_world",RValue(Public(*now,nextPublic,revision)));
        frame=std::move(now);marketRevision=revision;publicRevision=nextPublic;companyPublicationPending=false;
        session->AllowWorldPublication(true);stage=previousStage;return true;
    }catch(...){Suspend();return false;}}
    void TryBind(const creation::Record& pending,const std::optional<saveevidence::WorldObservation>& proof){if(attempted||!proof||GetTickCount64()<nextBindRead)return;
        nextBindRead=GetTickCount64()+100;auto* db=Store();if(!db)return;
        ho::Store openings(root);auto opening=openings.LookupWorld(pending.worldId);if(opening.code!=ho::StoreCode::Committed||!opening.record)return;
        if(!detail::MatchesSavedOpening(pending,*opening.record,*proof))return;
        // A completed save can precede onlyload/world-ready settlement. A
        // temporary native readiness failure is a wait, never a poisoned epoch.
        const char* failure=nullptr;auto current=ReadNativeMarket(*engine,thread,&failure,calendar);
        if(!current){WaitForNative(failure);return;}
        const auto birza=engine->CallBuiltin("asset_get_index",{RValue("o_birza")});NativeUInt(birza,true);
        if(NativePredicate(engine->CallBuiltin("instance_exists",{birza}))){WaitForNative("native_stock_window_open");return;}
        attempted=true;stage="bind_saved_native_world";Need(current->controller==opening.record->opening.provenance.controllerId);
        ticket=pending;source=std::move(opening.record);
        clockController=current->controller;stage="install_native_stock_time";if(!timeInstalled){Need(stockTime->Install(thread));timeInstalled=true;}
        stage="install_native_amy_time";Need(amyTime->Install(thread,*clockController));
        const auto roster=session->GetHostBootstrap();Need(roster&&roster->session==pending.context.session);
        stockProtectionRequired=nativeClientOwnedAllowed||!UntouchedFinancialRoster(*db,*roster);
        if(nativeClientOwnedAllowed){
            stage="configure_native_cash_grants";
            const onboarding::Config config{pending.worldId,StartDate(),BaseCash(pending.context.startingCash),onboarding::RuleRevision};
            const auto onboard=db->ConfigureOnboarding(pending.context.session,config);
            nativeCashGrantsAvailable=onboard==ledger::ResultCode::Committed||onboard==ledger::ResultCode::Duplicate;
            if(!nativeCashGrantsAvailable)Say("native_cash_grants_unavailable configuration_rejected=1 financial_ready=0");
            stage="configure_native_client_custody";const auto directory=root.parent_path()/"shared-stock-custody";std::filesystem::create_directories(directory);
            custodyStore=std::make_unique<custody::Store>(directory/(Hex(pending.worldId)+".sqlite3"));
            const auto result=custodyStore->Configure(pending.worldId,pending.context.host);Need(result==custody::Code::Committed||result==custody::Code::Duplicate);
            const auto world=custodyStore->ReadWorld();Need(world.has_value());custodyWorldRevision=world->revision;marketRevision=world->marketRevision;
        }else{
            onboarding::Config config{pending.worldId,StartDate(),BaseCash(pending.context.startingCash),onboarding::RuleRevision};
            stage="configure_onboarding";const auto onboard=db->ConfigureOnboarding(pending.context.session,config);Need(onboard==ledger::ResultCode::Committed||onboard==ledger::ResultCode::Duplicate);
            stage="configure_trading";const auto trading=db->ConfigureTrading(pending.context.session,pending.worldId);Need(trading==ledger::ResultCode::Committed||trading==ledger::ResultCode::Duplicate);
        }
        catalog={};configured=true;ready=false;
        stage="publish_initial_market";Need(Sync());stage=custodyStore?"owned_world_native_client_custody":"owned_world_guest_factory_unavailable";
        Say(custodyStore?"native_world_and_clock_bound native_client_custody=1 wallet_validated=0 financial_factory_available=0 whole_actor_ready=0"
            :"native_world_and_clock_bound guest_factory_available=0 financial_enabled=0 whole_actor_ready=0");
    }
    std::string Private(ledger::ReceiptStore& db,const game::AuthenticatedActionContext& c){auto a=db.ReadActor(c.player);auto grant=db.ReadCharacter(c.player);Need(a&&grant&&!grant->retired);auto state=trade::Decode(a->bytes);Need(state&&state->incarnation==grant->incarnation);
        auto selection=guestcreation::ReadSelection(db,c.session,ticket->worldId,c.player,grant->incarnation,catalog.configurationRevision);Need(selection.has_value());
        std::string out="{\"name\":"+Json(selection->characterName)+",\"cash\":"+std::to_string(state->cash)+",\"debt\":"+std::to_string(state->debt)+",\"positions\":[";bool comma=false;
        for(const auto& p:state->positions){if(comma)out+=',';comma=true;out+="{\"issuer\":"+Json(Hex(p.issuer))+",\"quantity\":"+std::to_string(p.quantity)+",\"costBasis\":"+std::to_string(p.costBasis)+"}";}return out+"]}";
    }
    game::ActorBootstrap Bootstrap(const game::AuthenticatedActionContext& c){game::ActorBootstrap out;out.phase=game::ActorBootstrapPhase::WaitingWorld;
        if(failed){out.phase=game::ActorBootstrapPhase::Unavailable;return out;}
        // Resume only an already durable shared retirement for this current
        // authenticated owner. Bootstrap cannot manufacture a loss report.
        if(CustodyContext(c)){
            const auto player=custodyStore->ReadPlayer(ticket->worldId,c.player);
            if(player&&player->retired){
                const cashgrant::Context context{c.session,ticket->worldId,c.player,NativeConfigurationRevision,
                    source->opening.provenance.creationEpoch,player->incarnation,Money(ticket->context.startingCash),hostStartingCash};
                const auto completed=cashgrant::RetireOwnedCharacter(*Store(),*custodyStore,context);
                if(completed.code==cashgrant::RetirementCode::Retired)++playerChangeSerial;
                if(!completed.grantRetired)return out;
            }
        }
        if(configured&&ticket&&source&&nativeClientOwnedAllowed){
            auto* db=Store();const auto roster=session->GetHostBootstrap();
            if(!db||!roster||c.session!=ticket->context.session||c.player==ticket->context.host||!OwnedWorld()
                ||std::find(roster->approvedActors.begin(),roster->approvedActors.end(),c.player)==roster->approvedActors.end()
                ||!db->ReadActor(c.player)){out.phase=game::ActorBootstrapPhase::Unavailable;return out;}
            // A separate native-local creation permit. This is deliberately
            // independent of the dormant server-private financial factory.
            game::NativeClientPermit permit;const auto& rules=ticket->context;
            permit.world=ticket->worldId;permit.player=c.player;permit.host=rules.host;
            permit.configurationRevision=NativeConfigurationRevision;permit.creationEpoch=source->opening.provenance.creationEpoch;
            const auto registered=custodyStore?custodyStore->ReadPlayer(ticket->worldId,c.player):std::nullopt;
            const auto grant=db->ReadCharacter(c.player);
            if(registered&&registered->retired&&!db->ReadRetirement(c.player,registered->incarnation))return out;
            permit.incarnation=registered?registered->incarnation+(registered->retired?1:0):(grant?grant->incarnation+(grant->retired?1:0):1);permit.startingCash=Money(rules.startingCash);
            permit.difficulty=rules.requestedDifficulty;permit.cashPreset=rules.cashPreset;permit.companyCount=rules.companyCount;
            permit.dividendsOption=rules.dividendsOption;permit.luckOption=rules.luckOption;permit.playerLimit=rules.playerLimit;
            out.phase=game::ActorBootstrapPhase::NativeClientOwned;out.nativePermit=permit;return out;
        }
        if(configured&&!FinancialFactoryAvailable){out.phase=game::ActorBootstrapPhase::Unavailable;return out;}
        if(!configured||!ticket)return out;if(!Context(c)){out.phase=game::ActorBootstrapPhase::Unavailable;return out;}
        auto* db=Store();Need(db);const auto status=guestcreation::ReadStatus(*db,c.session,ticket->worldId,c.player);
        out.world=ticket->worldId;out.actor=c.player;out.configurationRevision=catalog.configurationRevision;out.worldRevision=db->WorldRevision();out.incarnation=status.incarnation;out.actorRevision=status.actorRevision;
        if(status.phase==guestcreation::Phase::SelectionPending){out.phase=game::ActorBootstrapPhase::SelectionPending;return out;}
        if(status.phase==guestcreation::Phase::Retired){out.phase=game::ActorBootstrapPhase::Retired;return out;}
        const auto capability=db->ReadFinancialCapability(c.player);if(status.phase!=guestcreation::Phase::FinancialPrepared||!capability||!capability->regularLongTrading){out.phase=game::ActorBootstrapPhase::Unavailable;return out;}
        out.phase=game::ActorBootstrapPhase::FinancialInitialized;out.financialEnabled=true;out.privateStateJson=Private(*db,c);return out;
    }
    std::string PropertyReply(const custody::PropertyResult& result){
        if(result.code==custody::Code::Committed)++playerChangeSerial;
        if(!result.allocation||(result.code!=custody::Code::Committed&&result.code!=custody::Code::Duplicate))return Error(custody::Name(result.code));
        Need(ticket&&custodyStore);const auto current=custodyStore->ReadWorld();Need(current.has_value());custodyWorldRevision=current->revision;const auto& a=*result.allocation;
        return "{\"kind\":\"property_allocation\",\"schema\":1,\"world\":"+Json(Hex(ticket->worldId))+",\"player\":"+Json(Hex(a.player))+",\"incarnation\":"+std::to_string(a.incarnation)
            +",\"id\":"+Json(Hex(a.id))+",\"request\":"+Json(Hex(a.request))+",\"offer\":"+Json(Hex(a.offer))+",\"generation\":"+std::to_string(a.generation)+",\"slot\":"+std::to_string(a.slot)
            +",\"region\":"+std::to_string(a.region)+",\"commercial\":"+std::to_string(a.commercial?1:0)+",\"fingerprint\":"+Json(HexDigest(a.fingerprint))+",\"state\":"+std::to_string(static_cast<unsigned>(a.state))
            +",\"release\":"+std::to_string(static_cast<unsigned>(a.release))+",\"worldRevision\":"+std::to_string(current->revision)+"}";
    }
    std::string PropertyAction(const game::AuthenticatedActionContext& c,const aj::Object& o,const std::string& kind){
        if(!propertyMarketAllowed||!CustodyContext(c)||!Sync())return Error("property_world_not_ready");Need(ticket&&custodyStore);
        const auto incarnation=UInt(o,"incarnation");const auto player=custodyStore->ReadPlayer(ticket->worldId,c.player);if(!player||player->retired||player->incarnation!=incarnation)return Error("property_incarnation_mismatch");
        const custody::Context owner{ticket->worldId,c.session,c.player};
        if(kind=="facility_reserve"||kind=="facility_catalog"||kind=="facility_settle"||kind=="facility_restore"){
          const auto previous=custodyStore->ReadShop(owner.world);
          if(!previous)return Error("facility_store_unavailable");
          propertycatalog::ShopReservations shopReservations(*previous);
          if(kind=="facility_reserve"){
            Need(aj::ExactKeys(o,{"kind","incarnation","order","mask","quote"}));
            const auto id=ReadKey(Str(o,"order"));
            const char* stage="input";
            const auto offers=propertycatalog::CaptureFacilities(*engine,thread,stage);
            if(!offers||!shopReservations.Reserve(owner,incarnation,id,*offers,UInt(o,"mask"),ReadKey(Str(o,"quote"))))
                return Error("facility_unavailable");
            if(!custodyStore->SaveShop(owner.world,*previous,shopReservations.Rows()))return Error("facility_store_unavailable");
            return "{\"held\":"+Json(Hex(id))+"}";
          }
            const bool finish=kind!="facility_catalog";
            const bool restoring=kind=="facility_restore";
            const bool report=aj::ExactKeys(o,{"kind","incarnation","sales0","sales1"});
            Need(finish?aj::ExactKeys(o,{"kind","incarnation","order","mask"}):report||aj::ExactKeys(o,{"kind","incarnation"}));
            const auto id=finish&&!(restoring&&Str(o,"order").empty())?ReadKey(Str(o,"order")):Key{};
            if(finish){
                const auto bought=UInt(o,"mask");Need(!(bought>>44)&&(!bought||Nonzero(id)));
                shopReservations.Finish(owner,incarnation,id,bought,restoring);
                if(*previous!=shopReservations.Rows()){
                    if(!custodyStore->SaveShop(owner.world,*previous,shopReservations.Rows()))return Error("facility_store_unavailable");
                    Say(restoring?"facility_restore reconciled=1":"facility_settle committed=1");
                }
            }
            if(!OwnedWorld())return Error("facility_world_not_ready");
            const char* stage="input";
            const auto native=propertycatalog::CaptureFacilities(*engine,thread,stage);
            if(!native)return Error((std::string("facility_")+stage).c_str());
            auto offers=shopReservations.WithSales(owner.world,*native);
            if(!offers)return Error("facility_store_unavailable");
            if(report){
                const auto& first=Str(o,"sales0");const auto& rest=Str(o,"sales1");
                Need(first.size()<=816&&(rest.empty()||first.size()==816));
                const auto merged=propertycatalog::MergeSales(ticket->worldId,*offers,first+rest);
                if(!merged)return Error("facility_invalid_sales");
                offers=merged;
            }
            if(*offers!=*native&&!propertycatalog::ApplyFacilities(*engine,thread,*offers,stage))return Error("facility_sale_unavailable");
            if(finish){
                return "{\"finished\":"+Json(Hex(id))+"}";
            }
            const auto result=propertycatalog::FacilitiesPage(ticket->worldId,*offers);
            return result?*result:Error("facility_catalog_invalid");
        }
        if(kind=="property_catalog"){
            Need(aj::ExactKeys(o,{"kind","incarnation","generation","page"}));const auto page=UInt(o,"page"),generation=UInt(o,"generation");if(page>=34||!RefreshProperties())return Error("property_catalog_unavailable");
            if(generation&&generation!=propertyMarket->generation)return Error("property_catalog_changed");const auto availability=custodyStore->ReadPropertyAvailability(ticket->worldId,c.player);if(!availability)return Error("property_catalog_unavailable");
            const auto result=propertycatalog::Page(ticket->worldId,*propertyCatalog,*propertyMarket,*availability,static_cast<unsigned>(page));return result?*result:Error("property_catalog_page_invalid");
        }
        if(kind=="property_reserve"){
            Need(aj::ExactKeys(o,{"kind","incarnation","offer","request"}));if(!RefreshProperties())return Error("property_catalog_unavailable");return PropertyReply(custodyStore->ReserveProperty(owner,incarnation,ReadKey(Str(o,"offer")),ReadKey(Str(o,"request"))));
        }
        if(kind=="property_confirm"){
            Need(aj::ExactKeys(o,{"kind","incarnation","allocation"}));return PropertyReply(custodyStore->ConfirmProperty(owner,incarnation,ReadKey(Str(o,"allocation"))));
        }
        Need(kind=="property_release"&&aj::ExactKeys(o,{"kind","incarnation","allocation","reason"}));const auto reason=UInt(o,"reason");Need(reason==1||reason==2);return PropertyReply(custodyStore->ReleaseProperty(owner,incarnation,ReadKey(Str(o,"allocation")),static_cast<custody::PropertyRelease>(reason)));
    }
    std::string CustodyStatus(const game::AuthenticatedActionContext& c,const char* kind,bool includePositions){
        Need(custodyStore&&ticket);const auto world=custodyStore->ReadWorld();const auto player=custodyStore->ReadPlayer(ticket->worldId,c.player);
        Need(world&&player&&world->world==ticket->worldId);custodyWorldRevision=world->revision;
        std::string text="{\"ok\":true,\"kind\":"+Json(kind)+",\"schema\":1,\"world\":"+Json(Hex(world->world))+",\"player\":"+Json(Hex(c.player))
            +",\"incarnation\":"+std::to_string(player->incarnation)+",\"playerRevision\":"+std::to_string(player->revision)
            +",\"worldRevision\":"+std::to_string(world->revision)+",\"marketRevision\":"+std::to_string(world->marketRevision)
            +",\"custodyRegistered\":true,\"walletValidated\":false,\"nativeApplied\":false,\"wholeActorReady\":false";
        if(includePositions&&player->revision){
            const auto rows=custodyStore->ReadSplits(world->world,c.player,player->incarnation,0,player->revision);
            Need(rows.has_value());
            if(!rows->empty())text+=",\"hasSplits\":true";
        }
        if(includePositions){text+=",\"positions\":[";bool comma=false;for(const auto& p:player->positions){if(comma)text+=',';comma=true;
            text+="{\"issuer\":"+Json(Hex(p.issuer))+",\"generation\":"+std::to_string(p.generation)+",\"quantity\":"+std::to_string(p.quantity)+"}";}text+=']';}
        text+='}';Need(text.size()<=transport::MaxActionBytes);return text;
    }
    struct Swap {
        Key sessionId{};
        std::string id;
        custody::SwapParty party[2];
        unsigned slot[2]{};
        std::vector<custody::SwapLeg> legs;
        std::string assets;
        std::uint64_t revision=0;
        std::uint64_t expires=0;
        bool accepted=false,committed=false,ready[2]{},seen[2]{};
        int Side(const Key& k)const{return k==party[0].player?0:k==party[1].player?1:-1;}
    };
    std::vector<Swap> swaps;
    std::string SwapAction(const game::AuthenticatedActionContext& c,const aj::Object& o){
        const bool extended=aj::ExactKeys(o,{"kind","op","id","peer","legs","incarnation","held","assets","assetRevision"});
        Need(extended||aj::ExactKeys(o,{"kind","op","id","peer","legs","incarnation","held"}));
        const auto& assets=extended?Str(o,"assets"):std::string{};
        const auto assetRevision=extended?UInt(o,"assetRevision"):0;
        if(!CustodyIdentity(c)||failed||!frame)return Error("swap_unavailable");
        const auto& op=Str(o,"op");const auto& id=Str(o,"id");
        const auto now=GetTickCount64();
        std::erase_if(swaps,[&](const auto& s){return s.sessionId!=c.session||s.expires<=now;});
        auto openFor=[](const Swap& offer,const Key& key){
            const int side=offer.Side(key);
            return side>=0&&!offer.seen[side];
        };
        auto friends=[&](const Key& other){
            for(const auto& [a,b]:Store()->FriendPairs(c.session))
                if((c.player==a&&other==b)||(c.player==b&&other==a))return true;
            return false;
        };
        auto it=swaps.end();
        // An explicit review never opens an unrelated offer. General polling
        // prioritizes settlement over other offers, then incoming over outgoing.
        int priority=0;
        for(auto pos=swaps.begin();pos!=swaps.end();++pos){
            if(!openFor(*pos,c.player))continue;
            const auto side=pos->Side(c.player);
            int rank=pos->id==id?4:0;
            if(op=="poll"){
                if(pos->committed)rank=5;
                else if(id.empty())rank=pos->accepted?3:side?2:1;
            }
            if(rank>priority){it=pos;priority=rank;}
        }
        const auto date=engine->CallBuiltin("variable_global_get",{RValue("mydata")}).ToDouble();
        if(!(date>=1&&date<=4000000))return Error("swap_unavailable");
        const auto day=static_cast<std::uint64_t>(date);
        const auto incarnation=UInt(o,"incarnation");
        auto balance=[&]()->std::string{
            if(!extended)return {};
            const auto amounts=custodyStore->SwapEffects(ticket->worldId,c.player,incarnation,day);
            Need(amounts.has_value());
            std::string pending;
            for(const auto& offer:swaps){
                if(!openFor(offer,c.player)||offer.committed)continue;
                const auto side=offer.Side(c.player);
                if(offer.party[side].incarnation!=incarnation)continue;
                if(!pending.empty())pending+=';';
                pending+=std::to_string(offer.slot[1-side])+"|"+offer.id+"|"
                    +(offer.accepted?"confirm":side?"incoming":"outgoing");
            }
            return ",\"net\":"+Json(std::to_string(amounts->net))+",\"pending\":"+Json(pending);
        };
        auto idle=[&](std::string history=""){
            return R"({"kind":"stock_swap","state":"idle")"+balance()+history+"}";
        };
        // Replay one bounded record at a time before allowing another offer.
        // A reconnect can miss the entire original commit/ack exchange.
        if(extended&&(it==swaps.end()||!it->committed)){
            const auto pending=custodyStore->SwapAssetHistory(ticket->worldId,c.player,incarnation,assetRevision);
            if(!pending)return Error("swap_unavailable");
            if(!pending->empty()){
                const auto& row=pending->front();
                if(it!=swaps.end())swaps.erase(it);
                return idle(",\"revision\":"+std::to_string(row.worldRevision)+",\"historyId\":"+Json(Hex(row.tradeId))+",\"historyLegs\":"+Json(row.legs)
                    +",\"historyAssets\":"+Json(row.assets));
            }
        }
        if(op=="offer"){
            const auto roster=session->GetHostBootstrap();Need(roster.has_value());
            const auto& list=roster->approvedActors;
            const auto peer=UInt(o,"peer");
            Need(peer&&peer<=list.size()&&id.empty());
            const auto other=list[peer-1];
            if(other==c.player||!friends(other))return Error("swap_busy");
            unsigned mine=0,theirs=0;
            for(const auto& offer:swaps){
                const bool a=openFor(offer,c.player),b=openFor(offer,other);
                if((a&&b)||(a&&offer.committed))return Error("swap_busy");
                mine+=a;theirs+=b;
            }
            if(mine>=20||theirs>=20||(!extended&&(mine||theirs)))return Error("swap_busy");
            Swap s;s.sessionId=c.session;s.id=Hex(NewKey());s.expires=now+90000;
            s.legs=custody::ParseSwapRows(Str(o,"legs"));
            if(s.legs.empty()||!ValidTradeAssets(assets,s.legs))return Error("swap_invalid");
            s.assets=assets;
            for(auto& l:s.legs){
                if(l.slot>=custody::SwapCash){
                    if(!extended)return Error("swap_invalid");
                    continue;
                }
                if(l.slot>=frame->issuers.size())return Error("swap_invalid");
                const auto& i=frame->issuers[l.slot];
                if(!i.active||i.slot!=l.slot||i.generation!=l.generation)return Error("swap_stale");
                l.issuer=FreshWorldIssuer(ticket->worldId,l.slot,l.generation);
            }
            for(int n=0;n<2;++n){
                const auto key=n?other:c.player;
                const auto p=custodyStore->ReadPlayer(ticket->worldId,key);
                if(!p||p->retired||(!n&&p->incarnation!=UInt(o,"incarnation")))return Error("swap_stale");
                s.party[n]={key,p->incarnation,p->revision};
                s.slot[n]=static_cast<unsigned>(std::find(list.begin(),list.end(),key)-list.begin()+1);
            }
            swaps.push_back(std::move(s));it=swaps.end()-1;
        }
        if(it==swaps.end())return idle();
        auto& s=*it;const int me=s.Side(c.player);
        if(s.party[me].incarnation!=UInt(o,"incarnation"))return Error("swap_stale");
        auto cancel=[&](){swaps.erase(it);return idle();};
        if(!extended&&s.legs.back().slot>=custody::SwapCash)return Error("swap_update_required");
        if(op!="poll"&&op!="offer"&&s.id!=id)return Error("swap_stale");
        if(s.committed){
            if(op=="ack")s.seen[me]=true;
            if(s.seen[0]&&s.seen[1])return cancel();
            if(s.seen[me])return idle();
        }else if(op=="decline")return cancel();
        else if(op=="accept"||op=="ready"){
            if(assets!=s.assets||!friends(s.party[1-me].player))return cancel();
            if(op=="accept"){
                Need(me==1&&Str(o,"legs")==custody::SwapRows(s.legs,true));
                // Queue offers with different friends, but never reserve
                // either player's wallet twice. Recheck at acceptance since
                // another offer may have settled since this one was drafted.
                if(!s.accepted){
                    for(auto& party:s.party){
                        for(const auto& other:swaps)
                            if(other.accepted&&openFor(other,party.player))return Error("swap_busy");
                        const auto owner=custodyStore->ReadPlayer(ticket->worldId,party.player);
                        if(!owner||owner->retired||owner->incarnation!=party.incarnation)return cancel();
                        party.revision=owner->revision;
                    }
                    s.accepted=true;
                    s.expires=std::min<std::uint64_t>(s.expires,now+15000);
                }
            }else{
                Need(s.accepted&&Str(o,"legs")==custody::SwapRows(s.legs,me==1));
                const auto p=custodyStore->ReadPlayer(ticket->worldId,c.player);
                if(!p||p->revision!=s.party[me].revision||p->retired)return cancel();
                std::string held;
                for(const auto& l:s.legs){
                    if(l.slot>=custody::SwapCash)continue;
                    std::uint64_t count=0;
                    for(const auto& pos:p->positions)if(pos.issuer==l.issuer)count=pos.quantity;
                    if(l.give==(me==0)&&count<l.quantity)return cancel();
                    if(!held.empty())held+=',';
                    held+=std::to_string(count);
                }
                if(held!=Str(o,"held"))return cancel();
                // A disconnect during the handshake must not reserve the
                // other portfolio for the remaining 90-second offer window.
                if(!s.ready[me]&&!s.ready[1-me])s.expires=std::min<std::uint64_t>(s.expires,now+6000);
                s.ready[me]=true;
                if(s.ready[0]&&s.ready[1]){
                    if(custodyStore->SwapShares(ticket->worldId,s.party[0],s.party[1],s.legs,
                       day,ReadKey(s.id),s.assets)!=custody::Code::Committed)return cancel();
                    s.committed=true;s.expires=now+120000;
                    session->RequireStockCheckpoint(++playerChangeSerial);
                    const auto w=custodyStore->ReadWorld();Need(w.has_value());custodyWorldRevision=w->revision;
                    s.revision=w->revision;
                }
            }
        }else Need(op=="offer"||op=="poll");
        const auto state=s.committed?"done":s.accepted?"confirm":me?"incoming":"outgoing";
        return R"({"kind":"stock_swap","state":)"+Json(state)+",\"id\":"+Json(s.id)
            +",\"peer\":"+std::to_string(s.slot[1-me])+",\"legs\":"+Json(custody::SwapRows(s.legs,me==1))
            +(extended?",\"assets\":"+Json(s.assets)+",\"revision\":"+std::to_string(s.revision)+balance():"")+"}";
    }
    std::string CustodyAction(const game::AuthenticatedActionContext& c,const aj::Object& o,const std::string& kind){
        if(kind=="custody_split"){
            Need(aj::ExactKeys(o,{"kind","incarnation","after","through"}));
            if(!CustodyIdentity(c))return Error("custody_world_not_ready");
            const auto incarnation=UInt(o,"incarnation"),after=UInt(o,"after"),through=UInt(o,"through");
            const auto rows=custodyStore->ReadSplits(ticket->worldId,c.player,incarnation,after,through);
            if(!rows||rows->empty())return Error("custody_split_missing");
            const auto& r=rows->front();
            return "{\"kind\":\"custody_split\",\"schema\":1,\"world\":"+Json(Hex(ticket->worldId))
                +",\"player\":"+Json(Hex(c.player))+",\"incarnation\":"+std::to_string(incarnation)
                +",\"after\":"+std::to_string(after)+",\"through\":"+std::to_string(through)
                +",\"issuer\":"+Json(Hex(r.issuer))+",\"generation\":"+std::to_string(r.generation)
                +",\"playerRevision\":"+std::to_string(r.playerRevision)+",\"worldRevision\":"+std::to_string(r.worldRevision)
                +",\"marketRevision\":"+std::to_string(r.marketRevision)+",\"day\":"+std::to_string(r.day)
                +",\"factor\":"+std::to_string(r.factor)+",\"reverse\":"+(r.reverse?"true":"false")
                +",\"before\":"+std::to_string(r.before)+",\"quantity\":"+std::to_string(r.after)
                +(r.Swap()?",\"swapSlot\":"+std::to_string(r.swapSlot):"")
                +",\"more\":"+(rows->size()>1?"true":"false")+"}";
        }
        if(kind=="custody_closure"){
            Need(aj::ExactKeys(o,{"kind","incarnation","issuer","generation"}));if(!CustodyIdentity(c))return Error("custody_world_not_ready");
            const auto incarnation=UInt(o,"incarnation"),generation=UInt(o,"generation");const auto issuer=ReadKey(Str(o,"issuer"));
            const auto player=custodyStore->ReadPlayer(ticket->worldId,c.player);if(!player||player->retired||player->incarnation!=incarnation)return Error("custody_incarnation_mismatch");
            const auto closed=custodyStore->ReadClosureForIssuer(ticket->worldId,issuer);if(!closed||closed->source.generation!=generation)return Error("custody_closure_missing");
            if(closed->source.merger){
                const auto retained=custodyStore->ReadClosureSource(ticket->worldId,closed->source.event);const auto fact=retained?companyclosure::MergerFromSource(*retained):std::nullopt;
                if(!fact||retained->fingerprint!=closed->source.nativeFingerprint||FreshWorldIssuer(ticket->worldId,fact->target.slot,fact->target.generation)!=issuer
                    ||FreshWorldIssuer(ticket->worldId,fact->acquirer.slot,fact->acquirer.generation)!=closed->source.merger->acquirer||fact->issuedAfter!=closed->source.merger->issuedAfter)return Error("custody_closure_unavailable");
                std::uint64_t quantity=0,before=0,after=0;for(const auto& p:closed->positions)if(p.player==c.player&&p.incarnation==incarnation){quantity=p.quantity;before=p.acquirerBefore;after=p.acquirerAfter;}
                return "{\"kind\":\"custody_merger\",\"schema\":1,\"world\":"+Json(Hex(ticket->worldId))+",\"player\":"+Json(Hex(c.player))
                    +",\"incarnation\":"+std::to_string(incarnation)+",\"event\":"+Json(Hex(closed->source.event))+",\"issuer\":"+Json(Hex(issuer))
                    +",\"generation\":"+std::to_string(generation)+",\"fingerprint\":"+Json(HexDigest(retained->fingerprint))
                    +",\"worldRevision\":"+std::to_string(closed->worldRevision)+",\"marketRevision\":"+std::to_string(closed->marketRevision)
                    +",\"quantity\":"+std::to_string(quantity)+",\"fact\":"+Json(companyclosure::Encode(fact->target))+",\"acquirerFact\":"+Json(companyclosure::Encode(fact->acquirer))
                    +",\"acquirerIssuedAfter\":"+std::to_string(fact->issuedAfter)+",\"acquirerBefore\":"+std::to_string(before)+",\"acquirerAfter\":"+std::to_string(after)+"}";
            }
            const auto retained=custodyStore->ReadClosureSource(ticket->worldId,closed->source.event);const auto fact=retained?companyclosure::FromSource(*retained):std::nullopt;
            if(!fact||retained->fingerprint!=closed->source.nativeFingerprint)return Error("custody_closure_unavailable");
            std::uint64_t quantity=0;for(const auto& p:closed->positions)if(p.player==c.player&&p.incarnation==incarnation)quantity=p.quantity;
            const auto encoded=companyclosure::Encode(*fact);Need(!encoded.empty());
            return std::string("{\"kind\":")+(fact->delisted?"\"custody_delisting\"":"\"custody_closure\"")+",\"schema\":1,\"world\":"+Json(Hex(ticket->worldId))+",\"player\":"+Json(Hex(c.player))
                +",\"incarnation\":"+std::to_string(incarnation)+",\"event\":"+Json(Hex(closed->source.event))+",\"issuer\":"+Json(Hex(issuer))
                +",\"generation\":"+std::to_string(generation)+",\"fingerprint\":"+Json(HexDigest(retained->fingerprint))
                +",\"worldRevision\":"+std::to_string(closed->worldRevision)+",\"marketRevision\":"+std::to_string(closed->marketRevision)
                +",\"quantity\":"+std::to_string(quantity)+",\"fact\":"+Json(encoded)+"}";
        }
        std::optional<custody::Intent> executeIntent;
        if(kind=="custody_execute"||kind=="custody_recover"||kind=="custody_cancel"){
            executeIntent=CustodyIntent(o);
            if(!CustodyIdentity(c))return Error("custody_world_not_ready");
            // Recover a prior immutable decision before current native
            // readiness/market checks. The explicit cancellation branch may
            // durably fence an undecided quote; it never executes a purchase,
            // attests a wallet, or authorizes a local refund by itself.
            const custody::Context context{ticket->worldId,c.session,c.player};
            const auto recovered=custodyStore->LookupExecuted(context,*executeIntent);
            if(recovered.code==custody::Code::Duplicate&&recovered.receipt){
                if(recovered.receipt->custodyCommitted)session->RequireStockCheckpoint(playerChangeSerial);
                const auto wire=custody::ReceiptJson(*recovered.receipt);Need(wire.has_value());return *wire;
            }
            if(recovered.code!=custody::Code::Missing)return Error(custody::Name(recovered.code));
            if(kind=="custody_recover")return Error("custody_receipt_missing");
            if(kind=="custody_cancel"){
                const auto cancelled=custodyStore->Cancel(context,*executeIntent);
                if((cancelled.code!=custody::Code::Committed&&cancelled.code!=custody::Code::Duplicate)||!cancelled.receipt)return Error(custody::Name(cancelled.code));
                const auto wire=custody::ReceiptJson(*cancelled.receipt);Need(wire.has_value());return *wire;
            }
        }
        if(!CustodyContext(c)||!Sync())return Error("custody_world_not_ready");
        Need(ticket&&custodyStore);const auto incarnation=UInt(o,"incarnation");
        if(kind=="native_character_retire"){
            Need(aj::ExactKeys(o,{"kind","configurationRevision","creationEpoch","incarnation"}));
            if(UInt(o,"configurationRevision")!=NativeConfigurationRevision||UInt(o,"creationEpoch")!=source->opening.provenance.creationEpoch)return Error("native_retirement_affinity_mismatch");
            auto* db=Store();Need(db);
            const cashgrant::Context context{c.session,ticket->worldId,c.player,NativeConfigurationRevision,
                source->opening.provenance.creationEpoch,incarnation,Money(ticket->context.startingCash),hostStartingCash};
            const auto retired=cashgrant::RetireOwnedCharacter(*db,*custodyStore,context);
            if(retired.code==cashgrant::RetirementCode::Retired)++playerChangeSerial;
            const auto current=custodyStore->ReadWorld();Need(current.has_value());custodyWorldRevision=current->revision;
            if(!retired.grantRetired)return Error(retired.code==cashgrant::RetirementCode::Pending?"native_retirement_pending":"native_retirement_rejected");
            return "{\"kind\":\"native_character_retired\",\"schema\":1,\"incarnation\":"+std::to_string(incarnation)
                +",\"nextIncarnation\":"+std::to_string(incarnation+1)+",\"custodyWorldRevision\":"+std::to_string(retired.custodyWorldRevision)
                +",\"grantRetired\":1,\"replacementRequired\":1,\"estateSettled\":0}";
        }
        if(kind=="native_cash_grant"){
            Need(aj::ExactKeys(o,{"kind","configurationRevision","creationEpoch","incarnation"}));
            if(UInt(o,"configurationRevision")!=NativeConfigurationRevision||UInt(o,"creationEpoch")!=source->opening.provenance.creationEpoch)return Error("native_cash_grant_unavailable");
            auto* db=Store();Need(db);
            const cashgrant::Context context{c.session,ticket->worldId,c.player,1,source->opening.provenance.creationEpoch,incarnation,Money(ticket->context.startingCash),hostStartingCash};
            const auto registered=custodyStore->ReadPlayer(ticket->worldId,c.player);
            const bool returning=registered&&!registered->retired;
            const auto previousGrant=db->ReadCharacter(c.player);
            // Reference failure disables NEW grants only. An immutable grant
            // can still be recovered; registered survivors never get reapplied.
            if(!returning&&!nativeCashGrantsAvailable&&(!previousGrant||previousGrant->retired))return Error("native_cash_grant_unavailable");
            const auto grant=cashgrant::Acquire(*db,context,returning);
            if(grant.code==cashgrant::Code::Granted)++playerChangeSerial;
            if(!grant.fact)return Error(grant.code==cashgrant::Code::Returning?"native_cash_grant_returning":cashgrant::Name(grant.code));
            const auto wire=cashgrant::Encode(*grant.fact);Need(wire.has_value());return *wire;
        }
        if(kind=="client_local_character"){
            const bool opening=o.contains("openingShares");
            if(opening)Need(aj::ExactKeys(o,{"kind","configurationRevision","incarnation","openingShares"}));
            else Need(aj::ExactKeys(o,{"kind","configurationRevision","incarnation"}));
            // The cooperative client's native coordinator sends this only after
            // its actual profile-bound native character/save is present. Host
            // authenticates the report; it cannot attest a remote wallet.
            // Ordinary characters have zero positions. Starter shares use
            // the same grant and incarnation checks, before any stock trade.
            const auto previous=custodyStore->ReadPlayer(ticket->worldId,c.player);
            auto* db=Store();Need(db);const auto grant=db->ReadCharacter(c.player);
            if(UInt(o,"configurationRevision")!=NativeConfigurationRevision||incarnation!=(previous?previous->incarnation+(previous->retired?1:0):(grant?grant->incarnation:1))||(grant&&(grant->retired||grant->incarnation!=incarnation)))return Error("custody_permit_mismatch");
            if(!previous||previous->retired){
                if(!grant)return Error("native_cash_grant_required");
                const cashgrant::Context context{c.session,ticket->worldId,c.player,1,source->opening.provenance.creationEpoch,incarnation,Money(ticket->context.startingCash),hostStartingCash};
                const auto proof=cashgrant::Acquire(*db,context,false);
                if(proof.code!=cashgrant::Code::Existing||!proof.fact||!cashgrant::Matches(*proof.fact,context))return Error("native_cash_grant_required");
            }
            std::vector<custody::Position> requests;
            if(opening){
                const auto lots=custody::DecodeOpeningShares(Str(o,"openingShares"));
                if(!lots||!frame)return Error("invalid_opening_shares");
                if(previous&&!previous->retired&&previous->revision)return Error("opening_already_closed");
                for(unsigned slot=0;slot<lots->size();++slot){
                    const auto& lot=(*lots)[slot];if(!lot.quantity)continue;
                    const auto found=std::find_if(frame->issuers.begin(),frame->issuers.end(),[&](const auto& i){
                        return i.slot==slot&&i.active&&i.generation==lot.generation;
                    });
                    if(found==frame->issuers.end())return Error("opening_market_changed");
                    requests.push_back({FreshWorldIssuer(ticket->worldId,slot,lot.generation),lot.generation,lot.quantity});
                }
            }
            stockProtectionRequired=true;
            const auto registered=custodyStore->RegisterPlayer(ticket->worldId,c.player,incarnation,requests);
            if(registered==custody::Code::Committed)++playerChangeSerial;
            if(registered!=custody::Code::Committed&&registered!=custody::Code::Duplicate)return Error(custody::Name(registered));
            if(opening)return CustodyStatus(c,"custody_status",true);
            return CustodyStatus(c,"client_local_character",false);
        }
        const auto player=custodyStore->ReadPlayer(ticket->worldId,c.player);
        if(!player)return Error("client_local_character_required");
        if(kind=="custody_status"){
            Need(aj::ExactKeys(o,{"kind","incarnation"}));if(player->incarnation!=incarnation)return Error("custody_incarnation_mismatch");
            return CustodyStatus(c,"custody_status",true);
        }
        const custody::Context context{ticket->worldId,c.session,c.player};
        if(kind=="custody_quote"){
            const bool offer=o.contains("offerTotal");
            Need(offer?aj::ExactKeys(o,{"kind","issuer","side","quantity","incarnation","playerRevision","marketRevision","offerTotal"})
                      :aj::ExactKeys(o,{"kind","issuer","side","quantity","incarnation","playerRevision","marketRevision"}));
            // Ordinary exchange orders follow the two-week cycle. Private
            // offers and each player's trading restrictions remain separate.
            if(!offer&&frame->marketClosed)return Error("market_closed");
            const auto id=ReadKey(Str(o,"issuer"));const auto side=Str(o,"side");Need(side=="buy"||side=="sell");const auto quantity=UInt(o,"quantity");
            const auto world=custodyStore->ReadWorld();const auto issuer=custodyStore->ReadIssuer(ticket->worldId,id);
            if(!world||!issuer||!issuer->active||!quantity||quantity>issuer->issued)return Error("custody_issuer_unavailable");
            if(player->incarnation!=incarnation||player->revision!=UInt(o,"playerRevision")||world->marketRevision!=UInt(o,"marketRevision"))return Error("custody_stale_quote_request");
            const auto native=std::find_if(frame->issuers.begin(),frame->issuers.end(),[&](const auto& i){return i.active&&i.generation==issuer->generation&&FreshWorldIssuer(ticket->worldId,i.slot,i.generation)==id;});
            Need(native!=frame->issuers.end()&&native->issued==issuer->issued&&native->hostHeld==issuer->outsideOwned);
            if(side=="buy"&&quantity>issuer->ForSale(Listed(*native)))return Error("custody_supply_exceeded");
            const auto position=std::find_if(player->positions.begin(),player->positions.end(),[&](const auto& p){return p.issuer==id&&p.generation==issuer->generation;});
            if(side=="sell"&&(position==player->positions.end()||position->quantity<quantity))return Error("custody_insufficient_shares");
            custody::Quote q;q.context=context;q.id=NewKey();q.issuer=id;
            if(offer){
                // A personal News contract has a fixed owner-reported cost. It
                // cannot sell shares, set public prices or credit another player.
                q.gross=UInt(o,"offerTotal");
                Need(side=="buy"&&quantity<=1000000000&&q.gross&&q.gross<=1000000000000000ULL);
                auto terms="news-buy-v1/"+Hex(c.player)+"/"+Hex(id)+"/"+std::to_string(incarnation)+"/"
                    +std::to_string(quantity)+"/"+std::to_string(q.gross);
                Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(terms.data()),
                    static_cast<ULONG>(terms.size()),q.nativeInputFingerprint.data(),static_cast<ULONG>(q.nativeInputFingerprint.size()))>=0);
            }else{
                const auto previousNativeCalls=quote->NativeCalls();
                const auto observed=quote->ObserveRegularQuote(static_cast<int>(native->slot),quantity,side=="buy"?quoteprobe::RegularSide::Buy:quoteprobe::RegularSide::Sell);
                if(!observed){if(log)log(std::string("gameplay custody_quote_unavailable stage=")+quote->FixedStage()+" field="+quote->FixedField()+" reason="+quote->FixedReason());
                    if(quote->NativeCalls()!=previousNativeCalls){stage="custody_native_quote_fault";Suspend();}return Error("custody_quote_unavailable");}
                q.nativeInputFingerprint=observed->inputFingerprint;
                q.gross=RoundedMoney(observed->unitPrice*static_cast<double>(quantity));
            }
            q.incarnation=incarnation;q.generation=issuer->generation;q.playerRevision=player->revision;q.worldRevision=world->revision;q.marketRevision=world->marketRevision;q.issuerRevision=issuer->revision;
            q.quantity=quantity;q.side=side=="buy"?custody::Side::Buy:custody::Side::Sell;
            // Both paths use whole yen. Only the player's own wallet applies commission.
            q.fee=0;
            const auto now=GetTickCount64();Need(now<=custody::Max-15000);q.issuedAtMs=now;q.expiresAtMs=now+15000;
            const auto result=custodyStore->PublishQuote(q,now);if(result!=custody::Code::Committed&&result!=custody::Code::Duplicate)return Error(custody::Name(result));
            // Reserve only after the host has a recoverable copy of the
            // undecided quote. A cold rejoin can then cancel it exactly.
            if(session->IsWorldWorker())session->RequireStockCheckpoint(++playerChangeSerial);
            return "{\"ok\":true,\"kind\":\"custody_quote\",\"schema\":1,\"quote\":"+Json(Hex(q.id))+",\"issuer\":"+Json(Hex(id))
                +",\"generation\":"+std::to_string(q.generation)+",\"side\":"+Json(side)+",\"quantity\":"+std::to_string(q.quantity)+",\"incarnation\":"+std::to_string(q.incarnation)
                +",\"playerRevision\":"+std::to_string(q.playerRevision)+",\"worldRevision\":"+std::to_string(q.worldRevision)+",\"marketRevision\":"+std::to_string(q.marketRevision)+",\"issuerRevision\":"+std::to_string(q.issuerRevision)
                +",\"gross\":"+std::to_string(q.gross)+",\"fee\":0,\"issuedAtMs\":"+std::to_string(q.issuedAtMs)+",\"expiresAtMs\":"+std::to_string(q.expiresAtMs)
                +",\"nativeInputFingerprint\":"+Json(HexDigest(q.nativeInputFingerprint))+",\"settlementPolicy\":\"whole_yen_v1\",\"walletValidated\":false,\"nativeApplied\":false,\"wholeActorReady\":false}";
        }
        Need(kind=="custody_execute"&&executeIntent.has_value());const auto& intent=*executeIntent;
        // Default closed. Root's cooperative native-client lifecycle authorizes
        // escrow coordination/retries; this is NOT remote wallet attestation.
        // No packet bool, cash/state blob, callback or native handle is accepted.
        if(!custodyExecutionGate||!custodyExecutionGate(c,intent))return Error("wallet_escrow_unavailable");
        // Re-read the limit from the synchronized host frame and subtract
        // ownership inside the same transaction that commits the fill.
        std::uint64_t listed=0;
        if(intent.side==custody::Side::Buy){
            for(const auto& i:frame->issuers)if(i.active&&i.generation==intent.generation&&
                FreshWorldIssuer(ticket->worldId,i.slot,i.generation)==intent.issuer){listed=Listed(i);break;}
        }
        stockProtectionRequired=true;const auto result=custodyStore->Execute(context,intent,GetTickCount64(),session->IsWorldWorker(),listed);
        if(result.code==custody::Code::Committed&&result.receipt&&result.receipt->custodyCommitted)++playerChangeSerial;
        if(!result.receipt)return Error(custody::Name(result.code));
        if(result.receipt->custodyCommitted)session->RequireStockCheckpoint(playerChangeSerial);
        const auto current=custodyStore->ReadWorld();Need(current.has_value());custodyWorldRevision=current->revision;
        const auto receipt=custody::ReceiptJson(*result.receipt);Need(receipt.has_value());return *receipt;
    }
    std::optional<std::string> Action(const game::AuthenticatedActionContext& c,std::string_view bytes){
        const auto parsed=aj::Parse(bytes);if(!parsed)return Error("malformed_action");const auto* kind=aj::String(*parsed,"kind");if(!kind)return Error("malformed_action");
        if(*kind=="stock_swap")return SwapAction(c,*parsed);
        // Separate shared-stock authority for real native-client characters.
        // The server-private TFIN1/factory path below remains unavailable.
        if(*kind=="native_character_retire"||*kind=="native_cash_grant"||*kind=="client_local_character"||*kind=="custody_status"||*kind=="custody_quote"||*kind=="custody_execute"||*kind=="custody_recover"||*kind=="custody_cancel"||*kind=="custody_split"||*kind=="custody_closure")return CustodyAction(c,*parsed,*kind);
        if(*kind=="facility_catalog"||*kind=="facility_reserve"||*kind=="facility_settle"||*kind=="facility_restore"||
           *kind=="property_catalog"||*kind=="property_reserve"||*kind=="property_confirm"||*kind=="property_release")return PropertyAction(c,*parsed,*kind);
        if(*kind=="perk_catalog"){
            Need(aj::ExactKeys(*parsed,{"kind","page","configurationRevision","catalogFingerprint"}));
            if(!configured||failed||!ticket||c.session!=ticket->context.session||c.player==ticket->context.host||!OwnedWorld())return Error("world_not_ready");
            auto* db=Store();if(!db||!db->ReadActor(c.player)||!Sync())return Error("world_not_ready");
            if(!perkCatalog){const auto result=characterselection::ReadNativeCharacterCatalog(*engine,{ticket->worldId,1,thread,steam});
                if(!result.catalog){if(lastCatalogFailure!=result.stage&&log)log(std::string("gameplay perk_catalog_unavailable stage=")+result.stage);lastCatalogFailure=result.stage;return Error("catalog_unavailable");}
                perkCatalog=std::move(result.catalog);
            }
            const auto page=characterselection::catalogprotocol::EncodePage(*perkCatalog,{UInt(*parsed,"page"),UInt(*parsed,"configurationRevision"),Str(*parsed,"catalogFingerprint")});
            if(!page.json)return Error(characterselection::catalogprotocol::CodeName(page.code));return *page.json;
        }
        if(*kind!="actor_select"&&*kind!="trade_quote"&&*kind!="trade_execute")return {};
        if(configured&&!FinancialFactoryAvailable)return Error("character_factory_unavailable");
        if(!Context(c)||!Sync())return Error("world_not_ready");auto* db=Store();Need(db);const auto& o=*parsed;
        if(*kind=="actor_select"){
            // Sticky before any future real factory/grant can commit. A later
            // validation failure or Suspend must never reopen native supply.
            stockProtectionRequired=true;
            Need(aj::ExactKeys(o,{"kind","name","choice","configurationRevision","previousIncarnation","actorRevision"}));
            const auto choice=UInt(o,"choice");Need(choice<=UINT32_MAX);
            guestcreation::Context context{c.session,c.player,ticket->worldId,c.requestId,UInt(o,"previousIncarnation"),UInt(o,"actorRevision"),UInt(o,"configurationRevision")};
            // Deliberately no opening-state lambda. Even if this dormant
            // branch is reached, an unavailable real factory rolls back.
            const auto result=guestcreation::Submit(*db,context,catalog,{Str(o,"name"),static_cast<std::uint32_t>(choice)},{});
            if(result.code!=guestcreation::Code::Prepared&&result.code!=guestcreation::Code::Duplicate)return Error(guestcreation::CodeName(result.code));
            const auto status=guestcreation::ReadStatus(*db,c.session,ticket->worldId,c.player);Need(status.phase==guestcreation::Phase::FinancialPrepared);
            trade::Authorization auth{{c.session,ticket->worldId,c.player},status.incarnation,status.actorRevision,db->WorldRevision(),source->receiptId,source->fingerprint,true,true,true,true};
            const auto enabled=db->EnableFinancialTrading(auth);Need(enabled==ledger::ResultCode::Committed||enabled==ledger::ResultCode::Duplicate);
            return "{\"ok\":true,\"code\":\"character_created\",\"wholeActorReady\":false}";
        }
        const trade::Context context{c.session,ticket->worldId,c.player};
        if(*kind=="trade_quote"){
            Need(aj::ExactKeys(o,{"kind","issuer","side","quantity","incarnation","actorRevision","marketRevision"}));
            const auto capability=db->ReadFinancialCapability(c.player);Need(capability&&capability->regularLongTrading);
            const auto id=ReadKey(Str(o,"issuer"));const auto side=Str(o,"side");Need(side=="buy"||side=="sell");
            auto actor=db->ReadActor(c.player);Need(actor.has_value());auto state=trade::Decode(actor->bytes);Need(state&&state->incarnation==UInt(o,"incarnation")&&actor->revision==UInt(o,"actorRevision")&&marketRevision==UInt(o,"marketRevision"));
            auto issuer=db->ReadIssuer(id);Need(issuer&&issuer->active);const auto quantity=UInt(o,"quantity");Need(quantity&&quantity<=issuer->issued);
            const auto native=std::find_if(frame->issuers.begin(),frame->issuers.end(),[&](const auto& i){return i.active&&FreshWorldIssuer(ticket->worldId,i.slot,i.generation)==id;});Need(native!=frame->issuers.end());
            auto observed=quote->ObserveRegularQuote(static_cast<int>(native->slot),quantity,side=="buy"?quoteprobe::RegularSide::Buy:quoteprobe::RegularSide::Sell);
            if(!observed){if(log)log(std::string("gameplay native_quote_unavailable stage=")+quote->FixedStage()+" reason="+quote->FixedReason());stage="native_quote_unavailable";Suspend();return Error("native_quote_unavailable");}
            const auto now=GetTickCount64();trade::Quote q;q.context=context;q.id=NewKey();q.issuer=id;q.incarnation=state->incarnation;q.actorRevision=actor->revision;q.worldRevision=db->WorldRevision();q.marketRevision=marketRevision;q.issuerRevision=issuer->revision;q.quantity=quantity;
            q.side=side=="buy"?trade::Side::Buy:trade::Side::Sell;
            q.gross=RoundedMoney(observed->unitPrice*static_cast<double>(quantity));
            q.fee=RegularLongFee(q.gross,observed->commission,q.side,[&](double value){return static_cast<double>(NativeUInt(engine->CallBuiltin("round",{RValue(value)})));});
            q.issuedAtMs=now;q.expiresAtMs=now+15000;q.nativeInputFingerprint=observed->inputFingerprint;
            const auto result=db->PublishTradeQuote(q,now);Need(result==ledger::ResultCode::Committed||result==ledger::ResultCode::Duplicate);
            return "{\"ok\":true,\"code\":\"quote\",\"quote\":"+Json(Hex(q.id))+",\"issuer\":"+Json(Hex(id))+",\"side\":"+Json(side)+",\"quantity\":"+std::to_string(quantity)+",\"gross\":"+std::to_string(q.gross)+",\"fee\":"+std::to_string(q.fee)+",\"incarnation\":"+std::to_string(q.incarnation)+",\"actorRevision\":"+std::to_string(q.actorRevision)+",\"worldRevision\":"+std::to_string(q.worldRevision)+",\"marketRevision\":"+std::to_string(q.marketRevision)+",\"issuerRevision\":"+std::to_string(q.issuerRevision)+",\"expiresAtMs\":"+std::to_string(q.expiresAtMs)+"}";
        }
        Need(aj::ExactKeys(o,{"kind","quote","issuer","side","quantity","incarnation","actorRevision","worldRevision","marketRevision","issuerRevision"}));const auto side=Str(o,"side");Need(side=="buy"||side=="sell");
        trade::Intent intent;intent.requestId=c.requestId;intent.incarnation=UInt(o,"incarnation");intent.actorRevision=UInt(o,"actorRevision");intent.worldRevision=UInt(o,"worldRevision");intent.marketRevision=UInt(o,"marketRevision");intent.issuerRevision=UInt(o,"issuerRevision");intent.issuer=ReadKey(Str(o,"issuer"));intent.quote=ReadKey(Str(o,"quote"));intent.quantity=UInt(o,"quantity");intent.side=side=="buy"?trade::Side::Buy:trade::Side::Sell;
        const auto result=db->ExecuteTrade(context,intent,GetTickCount64());if(!result.receipt)return Error(ledger::ResultName(result.code));return result.receipt->bytes;
    }
};
NativeGameplay::NativeGameplay(YYTK::YYTKInterface* engine,Aurie::AurieModule* module,game::NativeSessionBridge* session,quoteprobe::NativeQuoteProbe* quote,bool steam,std::filesystem::path root,Log log,actorcontext::calendar::NativeCalendarObserver* calendar,const std::filesystem::path& configuration,unsigned startingCash):impl_(std::make_unique<Impl>()){
    auto& s=*impl_;s.engine=engine;s.module=module;s.session=session;s.quote=quote;s.steam=steam;s.root=std::move(root);s.log=std::move(log);s.calendar=calendar;
    Need(!startingCash||(startingCash>=250000&&startingCash<=1000000000));
    s.hostStartingCash=startingCash;
    // Trusted local installation settings are independent of the per-profile
    // world journal/custody directory. No peer supplies either path.
    const auto settings=configuration.empty()?s.root.parent_path():configuration;
    s.propertyMarketAllowed=std::filesystem::is_regular_file(settings/"native-property-market.enabled");
    s.perkProbeAllowed=std::filesystem::is_regular_file(settings/"native-perk-draft-probe.enabled");
    s.nativeClientOwnedAllowed=std::filesystem::is_regular_file(settings/"native-client-characters.enabled");
    Need(engine&&module&&session&&quote);s.stockTime=std::make_unique<NativeStockTime>(engine,module,steam,[this]{return impl_->OwnedWorld();});
    s.amyTime=std::make_unique<NativeAmyTime>(engine,module,steam,[this]{return impl_->OwnedWorld();});
    Need(session->SetApplicationHandlers([this](const auto& c){try{return impl_->Bootstrap(c);}catch(...){game::ActorBootstrap out;out.phase=game::ActorBootstrapPhase::Unavailable;return out;}},[this](const auto& c,std::string_view bytes)->std::optional<std::string>{try{return impl_->Action(c,bytes);}catch(...){return Error("action_rejected");}}));
    s.Say("application_handlers_installed waiting_owned_world=1");
}
NativeGameplay::~NativeGameplay(){if(impl_->session)impl_->session->SetApplicationHandlers({},{});}
void NativeGameplay::Tick(DWORD thread,const std::optional<creation::Record>& ticket,const std::optional<saveevidence::WorldObservation>& proof){auto& s=*impl_;if(!thread||thread!=GetCurrentThreadId())return;s.thread=thread;
    try{s.CheckClock();if(s.FinancialFactoryAvailable||s.nativeClientOwnedAllowed)Need(s.quote->BindEngineThread(thread));if(!s.session->Hosting()){s.ready=false;s.session->AllowWorldPublication(false);return;}
        s.DrainCompanySources(); // outside the original delete/daily bodies
        if(!s.companySources.empty()&&!s.companyCaptureFailed&&!s.companyRetentionFailed){s.WaitForNative("company_source_retention_pending");s.session->AllowWorldPublication(false);return;}
        // Native menu/save transitions briefly deactivate the original object.
        // Keep its binding; no new quotes or world frames until it reappears.
        // A different active controller still fails the ordinary owner checks.
        if(s.ControllerInactiveDuringOwnedUi()){s.WaitForNative("owned_ui_controller_inactive");s.session->AllowWorldPublication(false);return;}
        if(s.ticket&&ticket&&s.ticket->worldId!=ticket->worldId&&!s.OwnedWorld())s.ResetFinancial();
        if(!s.configured&&ticket)s.TryBind(*ticket,proof);if(!s.configured||s.failed)return;
        // A corporate action cannot wait for the ordinary polling cadence:
        // commit its retained disposition before publishing the changed market.
        if(s.companyPublicationPending||GetTickCount64()>=s.nextRead){s.nextRead=GetTickCount64()+100;if(!s.Sync()&&!s.splitAwaitingDate&&!s.CompanySourceWaiting()&&!s.ControllerInactiveDuringOwnedUi())s.Suspend();}if(s.propertyMarketAllowed&&GetTickCount64()>=s.nextPropertyRead){s.nextPropertyRead=GetTickCount64()+1000;s.RefreshProperties();}s.ProbeCapturedPerks();s.session->AllowWorldPublication(s.configured&&!s.failed&&!s.companyPublicationPending&&!s.CompanySourceWaiting());
    }catch(...){s.Suspend();}}
bool NativeGameplay::Active()const noexcept{try{impl_->CheckClock();return impl_->stockProtectionRequired&&impl_->OwnedWorld();}catch(...){return impl_->clockController.has_value();}}
bool NativeGameplay::WorldAvailable()const noexcept{return impl_->configured&&!impl_->failed;}
bool NativeGameplay::ResumeSavedHost(DWORD thread,hostload::NativeHostLoad& owner){auto& s=*impl_;try{
    if(!thread||thread!=GetCurrentThreadId()||(s.thread&&s.thread!=thread)||s.failed||!s.nativeClientOwnedAllowed)return false;s.thread=thread;
    if(s.configured)return s.resumedHost&&s.OwnedWorld();
    const auto candidate=owner.Candidate();if(!candidate)return false;const auto& saved=candidate->anchor.source;
    if(!saved.receiptRevision)return false;auto* db=s.Store();const auto roster=s.session->GetHostBootstrap();
    if(!db||!roster||roster->session!=saved.session||roster->hostIdentity!=saved.host||db->CurrentSession()!=saved.session)return false;
    if(db->WorldRevision()!=*saved.receiptRevision){s.WaitForNative("resume_receipt_frontier_mismatch");return false;}
    const auto file=s.root.parent_path()/"shared-stock-custody"/(Hex(saved.world)+".sqlite3");
    if(!std::filesystem::is_regular_file(file)){s.WaitForNative("resume_custody_missing");return false;}
    auto custodyDb=std::make_unique<custody::Store>(file);
    const char* failure=nullptr;auto actual=ReadNativeMarket(*s.engine,thread,&failure,s.calendar);
    if(!actual||actual->controller!=candidate->controller){s.WaitForNative(failure?failure:"resume_controller_mismatch");return false;}
    std::vector<custody::Issuer> issuers;for(const auto& issuer:actual->issuers)if(issuer.generation)
        issuers.push_back(Impl::CustodyIssuer(saved.world,issuer));
    if(custodyDb->MatchCheckpoint(saved.world,saved.host,saved.custodyRevision,saved.marketRevision,issuers)!=custody::Code::Committed){s.WaitForNative("resume_custody_frontier_mismatch");return false;}
    // Onboarding is retained, never configured anew during resume.
    const auto policy=db->ReadOnboarding();if(!policy||policy->config.world!=saved.world
        ||policy->config.baseCash!=s.BaseCash(candidate->creation.context.startingCash)||policy->config.ruleRevision!=onboarding::RuleRevision){s.WaitForNative("resume_onboarding_mismatch");return false;}
    s.stage="resume_install_native_scopes";Need(s.quote->BindEngineThread(thread));
    s.ticket=candidate->creation;s.source=candidate->opening;s.clockController=candidate->controller;s.resumedHost=true;
    if(!s.timeInstalled){Need(s.stockTime->Install(thread));s.timeInstalled=true;}Need(s.amyTime->Install(thread,*s.clockController));
    s.custodyStore=std::move(custodyDb);s.custodyWorldRevision=saved.custodyRevision;s.marketRevision=saved.marketRevision;
    s.frame=std::move(actual);s.stockProtectionRequired=true;s.nativeCashGrantsAvailable=true;s.attempted=true;s.configured=true;s.ready=false;
    s.stage="resume_publish_existing_market";Need(ExportIssuerIds(*s.engine,saved.world,*s.frame));
    s.publicRevision=1;s.Set("stonks_mp_application_market_owned",RValue(1.0));
    s.Set("stonks_mp_native_public_revision",RValue(1.0));s.Set("stonks_mp_native_public_world",RValue(s.Public(*s.frame,1,s.marketRevision)));
    s.session->AllowWorldPublication(true);s.stage="owned_resumed_native_world";
    s.Say("saved_host_adopted existing_receipt_and_custody_frontiers_matched=1 native_controller_rebound=1 fresh_grant=0");return true;
}catch(...){s.ready=false;s.failed=true;s.session->AllowWorldPublication(false);s.Say("saved_host_adoption_failed publication=0");return false;}}
bool NativeGameplay::OwnsWorldClock()const noexcept{try{return impl_->OwnedWorld();}catch(...){return false;}}
std::optional<NativeHostWorld> NativeGameplay::HostWorld()const noexcept{try{const auto& s=*impl_;
    if(!s.configured||s.failed||s.splitAwaitingDate||!s.ticket||!s.clockController||!impl_->OwnedWorld())return std::nullopt;
    return NativeHostWorld{s.ticket->worldId,s.ticket->context.session,*s.clockController,s.custodyStore?s.custodyWorldRevision:s.marketRevision,s.ticket->context.host,NativeConfigurationRevision};
}catch(...){return std::nullopt;}}
std::optional<NativeSavedHostOpening> NativeGameplay::SavedHostOpening()const noexcept{try{const auto& s=*impl_;
    if(!s.thread||GetCurrentThreadId()!=s.thread||!s.configured||!s.ticket||!s.source||!s.clockController
        ||!s.session||!s.session->Hosting()||!impl_->OwnedWorld())return {};
    // source is installed only by TryBind after MatchesSavedOpening accepts
    // the immutable Store receipt and the actual NativeSaveEvidence proof.
    // Financial suspension / bankruptcy must not erase that identity.
    const auto host=s.session->GetHostBootstrap();const auto& p=s.source->opening.provenance;
    if(!host||host->session!=s.ticket->context.session||host->hostIdentity!=s.ticket->context.host
        ||p.world!=s.ticket->worldId||p.session!=host->session||p.host!=host->hostIdentity
        ||(!s.resumedHost&&p.controllerId!=*s.clockController)||(!s.resumedHost&&s.ticket->phase!=creation::Phase::CharacterSelecting)||!s.ticket->nativeAssigned)return {};
    return NativeSavedHostOpening{*s.ticket,*s.source,s.resumedHost?s.clockController:std::nullopt};
}catch(...){return {};}}
bool NativeGameplay::SetCustodyExecutionGate(CustodyExecutionGate gate){if(impl_->thread&&GetCurrentThreadId()!=impl_->thread)return false;impl_->custodyExecutionGate=std::move(gate);return true;}
unsigned NativeGameplay::RegisteredNativeGuests()const noexcept{try{
    auto& s=*impl_;
    if(!s.thread||GetCurrentThreadId()!=s.thread||!s.configured||s.failed||!s.ticket||!s.custodyStore||!s.OwnedWorld())return 0;
    const auto roster=s.session->GetHostBootstrap();
    if(!roster||roster->session!=s.ticket->context.session||roster->hostIdentity!=s.ticket->context.host)return 0;
    unsigned count=0;
    for(const auto& player:roster->approvedActors)
        if(player!=roster->hostIdentity&&s.custodyStore->ReadPlayer(s.ticket->worldId,player))++count;
    return count;
}catch(...){return 0;}}
std::uint64_t NativeGameplay::PlayerChangeSerial()const noexcept{return impl_->playerChangeSerial;}
bool NativeGameplay::ConfirmStockThrough(std::uint64_t revision) noexcept{
    return impl_->custodyStore&&impl_->custodyStore->ConfirmStockThrough(revision);
}
std::optional<hostcheckpoint::Source> NativeGameplay::HostCheckpointOwner()const noexcept{try{
    auto& s=*impl_;const auto saved=SavedHostOpening();
    const auto wait=[&](const char* why)->std::optional<hostcheckpoint::Source>{if(s.checkpointWait!=why){s.checkpointWait=why;if(s.log)s.log(std::string("gameplay checkpoint_wait=")+why);}return {};};
    if(!saved)return wait("saved_host_opening");
    if(s.failed||!s.configured||!s.frame||!s.custodyStore||!s.OwnedWorld())return wait("owned_world_binding");
    const auto actual=ReadNativeMarket(*s.engine,s.thread,nullptr,s.calendar);
    if(!actual||!SameEconomicMarket(*s.frame,*actual))return wait("economic_market_frontier");
    const auto custody=s.custodyStore->ReadWorld();
    if(!custody||custody->world!=s.ticket->worldId||custody->host!=s.ticket->context.host
        ||custody->revision!=s.custodyWorldRevision||custody->marketRevision!=s.marketRevision)return wait("custody_frontier");
    hostcheckpoint::Source out;const auto& p=s.source->opening.provenance;
    out.world=p.world;out.session=p.session;out.host=p.host;out.openingReceipt=s.source->receiptId;out.openingFingerprint=s.source->fingerprint;
    out.creationEpoch=p.creationEpoch;out.configurationRevision=NativeConfigurationRevision;out.custodyRevision=custody->revision;out.marketRevision=custody->marketRevision;
    auto* receipt=s.Store();if(!receipt||receipt->CurrentSession()!=s.ticket->context.session)return wait("receipt_session");
    out.receiptRevision=s.Store()->WorldRevision();
    out.controller=*s.clockController;out.edition=p.edition;out.slot=s.ticket->context.slotKey;s.checkpointWait.clear();return out;
}catch(...){return {};}}
bool NativeGameplay::BeforeNativeHostStock(unsigned slot,std::int64_t delta){auto& s=*impl_;try{if(!s.configured||s.failed||!s.frame)return false;if(!delta)return true;if(slot>=s.frame->issuers.size())return false;
    if(s.frame->marketClosed)return false;
    const auto& native=s.frame->issuers[slot];if(!native.active)return false;
    if(s.custodyStore){const auto issuer=s.custodyStore->ReadIssuer(s.ticket->worldId,FreshWorldIssuer(s.ticket->worldId,slot,native.generation));
        Need(issuer&&issuer->generation==native.generation&&issuer->outsideOwned==native.hostHeld&&issuer->issued==native.issued);
        return NativeStockDeltaFits(native.issued,native.hostHeld,issuer->playerOwned,delta);}
    auto* db=s.Store();Need(db);auto issuer=db->ReadIssuer(FreshWorldIssuer(s.ticket->worldId,slot,native.generation));Need(issuer&&issuer->outsideOwned==native.hostHeld&&issuer->issued==native.issued);
    return NativeStockDeltaFits(native.issued,native.hostHeld,native.issued-native.hostHeld-issuer->available,delta);
}catch(...){s.Suspend();return false;}}
bool NativeGameplay::ReconcileNativeHostStock(){try{if(impl_->Sync())return true;if(impl_->splitAwaitingDate||impl_->CompanySourceWaiting())return false;}catch(...) {}impl_->Suspend();return false;}
bool NativeGameplay::DeferReverseSplit(CInstance* self,unsigned slot,unsigned factor)noexcept{
    auto& s=*impl_;
    try{
        if(!s.CompanyObservationBound(self)||slot>=s.frame->issuers.size())return false;
        const auto& i=s.frame->issuers[slot];
        if(!i.active||i.slot!=slot||!i.generation||
           NativeUInt(s.CompanyCell("stonks_mp_native_company_generations",slot))!=i.generation||
           NativeUInt(s.CompanyCell("company_number_a",slot))!=i.issued||
           NativeUInt(s.CompanyCell("company_ac",slot))!=i.hostHeld)return false;
        const auto id=FreshWorldIssuer(s.ticket->worldId,slot,i.generation);
        // Run on the sole worker thread, before the native call changes any
        // prices, positions or News. PublishMarket still enforces the cap.
        const auto fits=s.custodyStore->ReverseSplitFits(s.ticket->worldId,{id,i.generation,i.issued,i.hostHeld,true},factor);
        if(fits&&*fits)return false;
        if(s.log)s.log(std::string("gameplay reverse_split_deferred reason=")+(fits?"share_cap":"unavailable"));
        return true;
    }catch(...){return false;}
}
bool NativeGameplay::ObserveNativeCompanyDelete(CInstance* self,CInstance* other,int count,RValue** args,std::uint64_t caller,bool returned)noexcept{auto& s=*impl_;bool scoped=false;try{
    // This observes a GLOBAL company mutation in the actual host process.
    // Native UI callbacks need not use the controller as Self/Other and can
    // temporarily deactivate it. Bind the saved host world/roster/slot instead;
    // no authority to execute an actor or apply private finances is granted.
    if(!s.CompanyObservationBound(self))return false;scoped=true;
    if(!returned){s.companyPublicationPending=true;s.session->AllowWorldPublication(false);}
    if(!returned){Need(!s.companyCollecting&&s.companySources.size()<32&&count==5&&args);const auto slot=NativeUInt(*args[0]);Need(slot<s.frame->issuers.size());const auto& issuer=s.frame->issuers[slot];Need(issuer.slot==slot&&issuer.generation);
        auto generations=s.engine->CallBuiltin("variable_global_get",{RValue("stonks_mp_native_company_generations")});RValue* generation=nullptr;
        Need(generations.m_Kind==VALUE_ARRAY&&Aurie::AurieSuccess(s.engine->GetArrayEntry(generations,slot,generation))&&generation&&NativeUInt(*generation)==issuer.generation);
        Impl::CompanySourcePending c;c.world=s.ticket->worldId;c.host=s.ticket->context.host;c.event=NewKey();c.issuer=FreshWorldIssuer(c.world,static_cast<unsigned>(slot),issuer.generation);c.generation=issuer.generation;c.caller=caller;c.slot=static_cast<unsigned>(slot);
        c.data="{\"schema\":1,\"session\":"+Json(Hex(s.ticket->context.session))+",\"edition\":"+Json(s.steam?"Steam0.11.0.5":"GOG0.11.0.5")+",\"callerRva\":"+std::to_string(caller)+",\"slot\":"+std::to_string(slot)+",\"generation\":"+std::to_string(c.generation)+",\"nativeDate\":"+CompanySourceValue(s.engine->CallBuiltin("variable_global_get",{RValue("mydata")}))+",\"arguments\":[";
        for(int i=0;i<5;++i){Need(args[i]);if(i)c.data+=',';c.data+=CompanySourceValue(*args[i]);}c.data+="],\"before\":"+s.CompanySourceColumns(c.slot);
        c.bankruptcy=s.BankruptcyFact(c.slot,c.generation,caller,count,args);
        if(s.companyMerger){const auto scalar=[](const RValue& v,double expected){return (v.m_Kind==VALUE_REAL||v.m_Kind==VALUE_INT32||v.m_Kind==VALUE_INT64)&&v.ToDouble()==expected;};
            s.companyMerger->standardDelete=scalar(*args[1],0)&&scalar(*args[2],1)&&scalar(*args[3],0)&&args[4]->m_Kind==VALUE_BOOL&&NativePredicate(*args[4]);}
        Need(c.data.size()<=3072);s.companyCollecting=std::move(c);return true;
    }
    Need(s.companyCollecting&&s.companyCollecting->world==s.ticket->worldId&&s.companyCollecting->caller==caller);auto c=*s.companyCollecting;
    c.data+=",\"after\":"+s.CompanySourceColumns(c.slot)+",\"originalReturned\":true,\"financialOutcomeComplete\":false";
    if(c.bankruptcy){Need(NativeUInt(s.CompanyCell("company_number_a",c.slot))==0&&NativeUInt(s.CompanyCell("company_price",c.slot))==0
        &&NativeUInt(s.CompanyCell("company_stockprice",c.slot))==0&&NativeUInt(s.CompanyCell("company_liq",c.slot))==1);
        const auto encoded=companyclosure::Encode(*c.bankruptcy);Need(!encoded.empty());c.data+=",\"bankruptcyFact\":"+Json(encoded);}
    c.data+='}';Need(c.data.size()<=4096);
    if(s.companyMerger){
        // Deletion's normal return is not the enclosing merger's normal
        // return. Retain nothing as a completed merger until both finish.
        Need(s.companyMerger->self==self&&s.companyMerger->other==other&&s.companyMerger->target==c.slot&&!s.companyMerger->deletion
            &&caller==guestcompany::detail::MergerDeleteReturn(s.steam));
        s.companyMerger->deletion=std::move(c);
    }else s.companySources.push_back(std::move(c));
    s.companyCollecting.reset();return true;
 }catch(...){if(scoped){s.companyCaptureFailed=true;try{s.Say("native_company_source capture_failed=1 original_not_overridden=1 financial_apply=0");}catch(...){}}return false;}}
bool NativeGameplay::ObserveNativeCompanyMerge(CInstance* self,CInstance* other,int count,RValue** args,std::uint64_t caller,bool returned,const RValue* result)noexcept{auto& s=*impl_;bool scoped=false;const char* captureStage="scope";try{
    if(!s.CompanyObservationBound(self))return false;scoped=true;
    if(!returned){
        s.companyPublicationPending=true;s.session->AllowWorldPublication(false);captureStage="before_public_inputs";
        Need(!s.companyMerger&&!s.companyCollecting&&s.companySources.size()<32&&count==3&&args);
        const auto acquirer=NativeUInt(*args[0]),target=NativeUInt(*args[1]);
        Need(guestcompany::detail::MergerSlots(count,static_cast<double>(acquirer),static_cast<double>(target))&&acquirer<s.frame->issuers.size()&&target<s.frame->issuers.size());
        const auto& a=s.frame->issuers[acquirer];const auto& t=s.frame->issuers[target];
        Need(a.slot==acquirer&&t.slot==target&&a.generation&&t.generation);
        auto generations=s.engine->CallBuiltin("variable_global_get",{RValue("stonks_mp_native_company_generations")});
        for(const auto* issuer:{&a,&t}){RValue* generation=nullptr;Need(generations.m_Kind==VALUE_ARRAY&&Aurie::AurieSuccess(s.engine->GetArrayEntry(generations,issuer->slot,generation))&&generation&&NativeUInt(*generation)==issuer->generation);}
        Impl::CompanyMergerPending m;m.self=self;m.other=other;m.acquirer=static_cast<unsigned>(acquirer);m.target=static_cast<unsigned>(target);m.caller=caller;
        m.fact.target=s.PublicCompanyFact(m.target,t.generation);m.fact.acquirer=s.PublicCompanyFact(m.acquirer,a.generation);
        m.data="{\"schema\":1,\"callerRva\":"+std::to_string(caller)+",\"acquirerSlot\":"+std::to_string(acquirer)+",\"acquirerGeneration\":"+std::to_string(a.generation)+",\"acquirerIssuer\":"+Json(Hex(FreshWorldIssuer(s.ticket->worldId,m.acquirer,a.generation)))
            +",\"targetSlot\":"+std::to_string(target)+",\"targetGeneration\":"+std::to_string(t.generation)+",\"targetIssuer\":"+Json(Hex(FreshWorldIssuer(s.ticket->worldId,m.target,t.generation)))+",\"arguments\":[";
        for(int i=0;i<3;++i){Need(args[i]);if(i)m.data+=',';m.data+=CompanySourceValue(*args[i]);}
        m.data+="],\"acquirerBefore\":"+s.CompanySourceColumns(m.acquirer)+",\"targetBefore\":"+s.CompanySourceColumns(m.target);
        Need(m.data.size()<=3072);s.companyMerger=std::move(m);return true;
    }
    captureStage="enclosing_return";Need(s.companyMerger&&s.companyMerger->self==self&&s.companyMerger->other==other&&s.companyMerger->caller==caller&&!s.companyCollecting&&result);
    auto& m=*s.companyMerger;
    if(!m.deletion){s.companyMerger.reset();return true;} // Native merger declined; no deletion to attest.
    auto c=std::move(*m.deletion);Need(c.slot==m.target&&c.data.ends_with('}'));
    m.data+=",\"acquirerAfter\":"+s.CompanySourceColumns(m.acquirer)+",\"targetAfter\":"+s.CompanySourceColumns(m.target)+",\"result\":"+CompanySourceValue(*result)+",\"originalReturned\":true}";
    c.data.pop_back();c.data+=",\"mergerObservation\":"+m.data;
    if(m.standardDelete&&result->m_Kind==VALUE_BOOL&&NativePredicate(*result)){
        Need(NativeUInt(s.CompanyCell("company_number_a",m.target))==0&&NativeUInt(s.CompanyCell("company_liq",m.target))==1);
        m.fact.issuedAfter=NativeUInt(s.CompanyCell("company_number_a",m.acquirer));const auto ratio=companyclosure::ExchangeRatio(m.fact);Need(ratio.has_value());
        captureStage="native_round_binding";const auto issued=s.MergerRound(static_cast<double>(m.fact.target.issued) * *ratio);Need(issued&&*issued==m.fact.issuedAfter-m.fact.acquirer.issued);
        captureStage="typed_fact_encoding";
        const auto encoded=companyclosure::EncodeMerger(m.fact);Need(!encoded.empty());c.data+=",\"mergerFact\":"+Json(encoded);
    }
    captureStage="retained_source_bound";c.data+='}';Need(c.data.size()<=4096);
    s.companySources.push_back(std::move(c));s.companyMerger.reset();return true;
 }catch(...){if(scoped){s.companyCaptureFailed=true;try{s.Say((std::string("native_company_merger capture_failed=1 stage=")+captureStage+" original_not_overridden=1 financial_apply=0").c_str());}catch(...){}}return false;}}
void NativeGameplay::Suspend()noexcept{impl_->Suspend();}
bool NativeGameplay::CanShutdown()const noexcept{return impl_->stockTime->CanShutdown()&&impl_->amyTime->CanShutdown();}
bool NativeGameplay::Shutdown(){if(!CanShutdown())return false;return impl_->stockTime->Shutdown()&&impl_->amyTime->Shutdown();}
}
