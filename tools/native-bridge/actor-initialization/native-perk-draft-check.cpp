#include "native-perk-draft.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>
namespace p=stonks::perkdraft;namespace h=stonks::hostopening;
namespace {
unsigned checks=0;void Check(bool yes,const char* label){if(!yes){std::cerr<<"FAIL "<<label<<'\n';std::exit(1);}++checks;}
h::Value N(double n){h::Value v;v.data=n;return v;}
p::Context Context(){p::Context c;c.world[0]=1;c.session[0]=2;c.player[0]=3;c.requestId=4;c.creationEpoch=5;c.selectionFingerprint[0]=6;return c;}
p::TrustedGamblerInput Random(){p::TrustedGamblerInput r;r.context=Context();r.receiptId[0]=7;r.fingerprint[0]=8;r.moneyDelta=-150000;return r;}
struct Pair {p::Draft draft;h::Record record;};
Pair Captured(){Pair f;f.draft.context=Context();f.draft.definitionFingerprint[0]=9;
    f.draft.selectedPerks={"bookworm","corporate_insider","rich_parents"};f.draft.moneyPlus=1000;f.draft.moneyDebt=200;f.draft.reputationChanges={1,2,3,4,5,6,7};
    auto& r=f.record;r.receiptId[0]=10;r.fingerprint[0]=11;auto& prov=r.opening.provenance;prov.world=f.draft.context.world;prov.session=f.draft.context.session;prov.host=f.draft.context.player;
    prov.requestId=f.draft.context.requestId;prov.creationEpoch=f.draft.context.creationEpoch;prov.selectionFingerprint=f.draft.context.selectionFingerprint;
    h::Value traits;h::Value yes;yes.data=true;traits.data=h::Value::Object{{"corporate_insider",yes},{"rich_parents",yes},{"bookworm",yes}};
    h::Value reps;h::Value::Array a;for(double n:f.draft.reputationChanges)a.push_back(N(n));reps.data=std::move(a);
    h::Value selected;selected.data=h::Value::Object{{"traits",traits},{"money_plus",N(1000)},{"money_debt",N(200)},{"t_bonus_rep",reps}};
    r.opening.fields={{"selectionBeforeGostart",selected}};return f;
}
template<class F>void Mismatch(const char* label,F mutate){auto f=Captured();mutate(f);Check(p::CompareCapturedSelection(f.draft,f.record)==p::Code::SelectionMismatch,label);}
}
int main(){const auto c=Context();Check(p::ValidContext(c),"bounded trusted context accepted");
    for(unsigned i=0;i<6;++i){auto bad=c;if(i==0)bad.world={};if(i==1)bad.session={};if(i==2)bad.player={};if(i==3)bad.requestId=0;if(i==4)bad.creationEpoch=0;if(i==5)bad.selectionFingerprint={};Check(!p::ValidContext(bad),"missing provenance rejected");}
    Check(p::ValidRequest(c,{"bookworm"},{}),"native static perk request");Check(p::ValidRequest(c,{"rich_parents","corporate_insider","bookworm"},{}),"three requested native IDs need not arrive sorted");
    Check(!p::ValidRequest(c,{},{}),"zero perk rejected");Check(!p::ValidRequest(c,{"bookworm","driver","ceo","homeless"},{}),"over three rejected");
    Check(!p::ValidRequest(c,{"bookworm","bookworm"},{}),"duplicate rejected");Check(!p::ValidRequest(c,{"arbitrary_callback"},{}),"unknown ID rejected");
    Check(!p::ValidRequest(c,{"gambler"},{}),"gambler requires owned host input");auto random=Random();Check(p::ValidRequest(c,{"gambler"},random),"native lower random bound accepted");
    random.moneyDelta=300000;Check(p::ValidRequest(c,{"gambler"},random),"native upper random bound accepted");random.moneyDelta=0;Check(p::ValidRequest(c,{"gambler"},random),"zero random sample not missing sentinel");
    random.moneyDelta=300001;Check(!p::ValidRequest(c,{"gambler"},random),"random overflow rejected");random=Random();random.moneyDelta=-150001;Check(!p::ValidRequest(c,{"gambler"},random),"random underflow rejected");
    random=Random();random.context.player[0]^=1;Check(!p::ValidRequest(c,{"gambler"},random),"other actor sample rejected");random=Random();++random.context.requestId;Check(!p::ValidRequest(c,{"gambler"},random),"other request sample rejected");
    random=Random();++random.context.creationEpoch;Check(!p::ValidRequest(c,{"gambler"},random),"other lifecycle sample rejected");random=Random();random.receiptId={};Check(!p::ValidRequest(c,{"gambler"},random),"missing random receipt rejected");
    random=Random();random.fingerprint={};Check(!p::ValidRequest(c,{"gambler"},random),"missing random fingerprint rejected");Check(!p::ValidRequest(c,{"bookworm"},Random()),"unrequested random input rejected");
    p::Descriptor d;d.id="bookworm";h::Value changes;changes.data=h::Value::Array{N(1),N(-2),N(0)};d.economicFields={{"rep_changes",changes}};Check(p::ValidDescriptor(d),"flat bounded native rep array");
    d.economicFields.push_back({"money_plus",N(-500)});Check(p::ValidDescriptor(d),"native negative cash delta accepted");d.economicFields.push_back({"money_debt",N(100)});Check(p::ValidDescriptor(d),"bounded numeric debt delta accepted");
    auto bad=d;bad.economicFields[2].second=N(-1);Check(!p::ValidDescriptor(bad),"negative debt rejected");bad=d;bad.economicFields[1].second.data=true;Check(!p::ValidDescriptor(bad),"bool not cash");
    bad=d;bad.economicFields[0].second.data=h::Value::Array(8,N(0));Check(!p::ValidDescriptor(bad),"rep backing beyond seven rejected before native method");
    bad=d;bad.economicFields[0].second.data=h::Value::Array{changes};Check(!p::ValidDescriptor(bad),"nested rep array rejected");bad=d;bad.economicFields[1].second=N(std::numeric_limits<double>::infinity());Check(!p::ValidDescriptor(bad),"nonfinite effect rejected");
    bad=d;bad.economicFields[1].first="rep_changes";Check(!p::ValidDescriptor(bad),"duplicate fields rejected");bad=d;bad.economicFields[1].first="native_script";Check(!p::ValidDescriptor(bad),"arbitrary effect member rejected");
    p::Descriptor gambler;gambler.id="gambler";gambler.requiresGamblerInput=true;Check(p::ValidDescriptor(gambler),"gambler callable represented as required input only");gambler.economicFields={{"money_plus",N(300)}};Check(!p::ValidDescriptor(gambler),"descriptor cannot smuggle preselected gambler money");
    p::Descriptor businessman;businessman.id="true_businessman";businessman.trueBusinessmanMetadataApply=true;Check(p::ValidDescriptor(businessman),"approved metadata callback flag");businessman.id="bookworm";Check(!p::ValidDescriptor(businessman),"callback flag cannot move to another perk");
    auto f=Captured();Check(p::CompareCapturedSelection(f.draft,f.record)==p::Code::SelectionMatched,"actual three native registry-order selected traits compare to sorted output");
    Mismatch("wrong world",[](auto& x){x.draft.context.world[0]^=1;});Mismatch("wrong session",[](auto& x){x.draft.context.session[0]^=1;});Mismatch("wrong actor",[](auto& x){x.draft.context.player[0]^=1;});
    Mismatch("wrong request",[](auto& x){++x.draft.context.requestId;});Mismatch("wrong epoch",[](auto& x){++x.draft.context.creationEpoch;});Mismatch("wrong fingerprint",[](auto& x){x.draft.context.selectionFingerprint[0]^=1;});
    Mismatch("wrong edition",[](auto& x){x.draft.edition=h::Edition::Gog;});Mismatch("wrong cash delta",[](auto& x){++x.draft.moneyPlus;});Mismatch("wrong debt delta",[](auto& x){++x.draft.moneyDebt;});
    Mismatch("wrong rep delta",[](auto& x){++x.draft.reputationChanges[6];});Mismatch("missing selected trait",[](auto& x){x.draft.selectedPerks.pop_back();});Mismatch("unordered output rejected",[](auto& x){std::swap(x.draft.selectedPerks[0],x.draft.selectedPerks[1]);});
    Mismatch("no full-ready promotion",[](auto& x){x.draft.wholeActorReady=true;});Mismatch("actual immutable receipt required",[](auto& x){x.record.receiptId={};});Mismatch("definition fingerprint required",[](auto& x){x.draft.definitionFingerprint={};});
    p::NativePerkDraft reader(nullptr,true);Check(!reader.BindEngineThread(0),"no implicit thread binding");Check(!reader.BindEngineThread(GetCurrentThreadId()),"no engine unavailable bind");
    Check(reader.ReadDescriptors(c,{"bookworm"}).code==p::Code::WrongThread,"reader rejects before any engine call");Check(reader.Evaluate(c,{"gambler"}).code==p::Code::MissingGamblerInput,"evaluation never fabricates random sample");
    Check(!reader.ReadDescriptors(c,{"bookworm"}).nativeEvaluationInvoked,"descriptor preflight never sets native call flag");
    Check(!reader.Evaluate(c,{"bookworm"}).nativeEvaluationInvoked,"wrong thread preflight never sets native call flag");
    Check(!reader.Evaluate(c,{"gambler"}).nativeEvaluationInvoked,"missing random preflight never sets native call flag");
    p::Result invocation;Check(!invocation.nativeEvaluationInvoked,"result defaults to no native evaluation");int calls=0,value=42;
    auto& returned=p::detail::InvokeDraft(invocation,[&]()->int&{Check(invocation.nativeEvaluationInvoked,"call flag visible before native invocation");++calls;return value;});
    Check(calls==1&&&returned==&value&&invocation.nativeEvaluationInvoked,"successful call preserves flag and reference");
    p::Result failed;p::Code marker=p::Code::NativeEvaluationFailed;bool same=false;
    try{p::detail::InvokeDraft(failed,[&]()->int{Check(failed.nativeEvaluationInvoked,"flag set before exceptional native call");++calls;throw &marker;});}catch(p::Code* caught){same=caught==&marker;}
    Check(same&&failed.nativeEvaluationInvoked&&calls==2,"exception does not clear invocation evidence or retry native call");
    Check(invocation.diagnostic.stage==p::Stage::None&&invocation.diagnostic.nativeKind==-1,"no invented native kind without observation");
    failed.diagnostic={p::Stage::EffectData,p::Field::RepChanges,YYTK::VALUE_UNDEFINED};
    Check(failed.diagnostic.field==p::Field::RepChanges&&std::string_view(p::Name(failed.diagnostic.stage))=="EffectData","bounded failure stage and field labels");
    Check(p::detail::FieldOf("rep_changes")==p::Field::RepChanges,"known field maps to fixed label");
    Check(p::detail::FieldOf("money_plus")==p::Field::MoneyPlus,"cash field maps to fixed label");
    Check(p::detail::FieldOf("arbitrary private payload")==p::Field::Unknown,"unknown field is not serialized into diagnostic");
    Check(std::string_view(p::Name(p::Field::Unknown))=="Unknown"&&std::string_view(p::Name(static_cast<p::Field>(999)))=="Unknown","unrecognized field codes have fixed fallback");
    Check(std::string_view(p::Name(static_cast<p::Stage>(999)))=="None","unrecognized stage codes have fixed fallback");
    Check(reader.ReadDescriptors(c,{"bookworm"}).diagnostic.stage==p::Stage::None,"preflight has no invented descriptor observation");
    constexpr std::uint64_t scriptTag=0x0100000500000000ULL;
    Check(p::detail::BoundScriptIndex(YYTK::VALUE_REF,scriptTag|100000)==100000,"native Script REF preserves first script index");
    Check(p::detail::BoundScriptIndex(YYTK::VALUE_REF,scriptTag|123456)==123456,"native Script REF preserves actual method index");
    Check(p::detail::BoundScriptIndex(YYTK::VALUE_REF,scriptTag|0x7fffffffULL)==std::numeric_limits<int>::max(),"signed script index upper boundary");
    for(const auto index:{0ULL,99999ULL,0x80000000ULL,0xffffffffULL})
        Check(!p::detail::BoundScriptIndex(YYTK::VALUE_REF,scriptTag|index),"invalid builtin or signed-overflow script index rejected");
    for(const auto kind:{YYTK::VALUE_REAL,YYTK::VALUE_INT32,YYTK::VALUE_INT64,YYTK::VALUE_BOOL,YYTK::VALUE_OBJECT,YYTK::VALUE_UNDEFINED})
        Check(!p::detail::BoundScriptIndex(kind,scriptTag|100000),"matching bits cannot substitute for native REF kind");
    for(const auto tag:{0ULL,0x0100000000000000ULL,0x0100000100000000ULL,0x0100000400000000ULL,0x0100000600000000ULL,0x8100000500000000ULL})
        Check(!p::detail::BoundScriptIndex(YYTK::VALUE_REF,tag|100000),"object or other asset REF subtype cannot become a script");
    Check(std::string_view(p::Name(p::Stage::BindIndex))=="BindIndex"&&std::string_view(p::Name(p::Stage::BindSelf))=="BindSelf","binding failures expose fixed metadata stage only");
    std::cout<<"PASS "<<checks<<" native perk draft DATA checks; no native evaluation\n";
}
