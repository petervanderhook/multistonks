#pragma once
#include "session-application.hpp"
#include "../transport/worker/wire.hpp"
#include <charconv>
#include <cmath>

namespace stonks::game::actorprotocol {
// Thirty typed positions with exact-safe quantities/cost bases plus the bounded
// character name fit here. The final envelope is independently checked against
// the transport's4096-byte ActionReceipt bound; nothing is truncated/paged.
constexpr std::size_t MaxPrivateBootstrapBytes=transport::MaxActionBytes-512;
constexpr std::string_view BootstrapRequest="{\"kind\":\"actor_bootstrap\"}";
template<class T>inline bool Nonzero(const T& value){for(const auto byte:value)if(byte)return true;return false;}
inline std::string Hex(const SessionApplicationKey& key){constexpr char digits[]="0123456789abcdef";std::string out;out.reserve(32);
    for(auto byte:key){out+=digits[byte>>4];out+=digits[byte&15];}return out;}
// Pure bounded JSON grammar check. Never invokes the game parser or executes a
// peer-selected name/script. Used for host-produced projections/domain receipts.
class Json {
    std::string_view text;std::size_t at=0,nodes=0;
    void Space(){while(at<text.size()&&(text[at]==' '||text[at]=='\t'||text[at]=='\r'||text[at]=='\n'))++at;}
    bool String(){if(at>=text.size()||text[at++]!='"')return false;while(at<text.size()){
        auto c=static_cast<unsigned char>(text[at++]);if(c=='"')return true;if(c<32)return false;
        if(c!='\\')continue;if(at==text.size())return false;char escape=text[at++];
        if(escape=='u'){if(text.size()-at<4)return false;for(unsigned i=0;i<4;++i){char h=text[at++];if(!((h>='0'&&h<='9')||(h>='a'&&h<='f')||(h>='A'&&h<='F')))return false;}}
        else if(escape!='"'&&escape!='\\'&&escape!='/'&&escape!='b'&&escape!='f'&&escape!='n'&&escape!='r'&&escape!='t')return false;
    }return false;}
    bool Number(){const auto start=at;if(at<text.size()&&text[at]=='-')++at;if(at==text.size())return false;
        if(text[at]=='0')++at;else{if(text[at]<'1'||text[at]>'9')return false;while(at<text.size()&&text[at]>='0'&&text[at]<='9')++at;}
        if(at<text.size()&&text[at]=='.'){++at;const auto digits=at;while(at<text.size()&&text[at]>='0'&&text[at]<='9')++at;if(at==digits)return false;}
        if(at<text.size()&&(text[at]=='e'||text[at]=='E')){++at;if(at<text.size()&&(text[at]=='+'||text[at]=='-'))++at;const auto digits=at;while(at<text.size()&&text[at]>='0'&&text[at]<='9')++at;if(at==digits)return false;}
        double n=0;auto token=text.substr(start,at-start);auto result=std::from_chars(token.data(),token.data()+token.size(),n);
        return token.size()<=64&&result.ec==std::errc{}&&result.ptr==token.data()+token.size()&&std::isfinite(n);}
    bool Value(unsigned depth){Space();if(depth>8||++nodes>1024||at==text.size())return false;
        if(text[at]=='"')return String();if(text[at]=='{'||text[at]=='['){const bool object=text[at++]=='{';const char end=object?'}':']';Space();
            if(at<text.size()&&text[at]==end){++at;return true;}
            for(;;){Space();if(object){if(!String())return false;Space();if(at==text.size()||text[at++]!=':')return false;}
                if(!Value(depth+1))return false;Space();if(at==text.size())return false;if(text[at]==end){++at;return true;}if(text[at++]!=',')return false;}}
        for(auto literal:{std::string_view("true"),std::string_view("false"),std::string_view("null")})if(text.substr(at,literal.size())==literal){at+=literal.size();return true;}
        return Number();}
public:
    explicit Json(std::string_view input):text(input){}
    bool Object(){Space();if(at==text.size()||text[at]!='{')return false;if(!Value(0))return false;Space();return at==text.size();}
};
inline bool BoundedObject(std::string_view json,std::size_t maximum=transport::MaxActionBytes){
    return !json.empty()&&json.size()<=maximum&&transport::wire::ValidUtf8(json)&&Json(json).Object();}
inline std::string Compact(std::string_view input){std::string out;bool quoted=false,escaped=false;for(char c:input){
    if(quoted||(c!=' '&&c!='\t'&&c!='\r'&&c!='\n'))out+=c;
    if(quoted&&escaped)escaped=false;else if(quoted&&c=='\\')escaped=true;else if(c=='"')quoted=!quoted;}return out;}
inline bool IsBootstrapRequest(std::string_view request){return request.size()<=128&&Compact(request)==BootstrapRequest;}
inline const char* PhaseName(ActorBootstrapPhase phase){switch(phase){
    case ActorBootstrapPhase::WaitingWorld:return "waiting_world";
    case ActorBootstrapPhase::SelectionPending:return "selection_pending";
    case ActorBootstrapPhase::FinancialInitialized:return "financial_initialized";
    case ActorBootstrapPhase::Retired:return "retired";
    case ActorBootstrapPhase::NativeClientOwned:return "native_client_owned";
    default:return "unavailable";}}
inline std::optional<std::string> Encode(const AuthenticatedActionContext& context,const ActorBootstrap& state){
    constexpr auto maximum=transport::MaxExactRequestId;
    if(!Nonzero(context.session)||!Nonzero(context.player)||!context.connectionGeneration||!context.requestId||context.requestId>maximum
        ||state.incarnation>maximum||state.actorRevision>maximum||state.configurationRevision>maximum||state.worldRevision>maximum)return std::nullopt;
    if(state.phase==ActorBootstrapPhase::NativeClientOwned){
        if(!state.nativePermit||state.nativePermit->player!=context.player||state.financialEnabled||!state.privateStateJson.empty())return std::nullopt;
        return EncodeNativeClientPermit(*state.nativePermit);
    }
    if(state.nativePermit)return std::nullopt;
    const bool bound=state.phase==ActorBootstrapPhase::SelectionPending||state.phase==ActorBootstrapPhase::FinancialInitialized||state.phase==ActorBootstrapPhase::Retired;
    const bool initialized=state.phase==ActorBootstrapPhase::FinancialInitialized;
    if(!bound&&state.phase!=ActorBootstrapPhase::WaitingWorld&&state.phase!=ActorBootstrapPhase::Unavailable)return std::nullopt;
    if(!bound&&(Nonzero(state.world)||Nonzero(state.actor)||state.incarnation||state.actorRevision||state.configurationRevision||state.worldRevision))return std::nullopt;
    if(bound&&(!Nonzero(state.world)||state.actor!=context.player))return std::nullopt;
    if(initialized&&(!state.incarnation||!state.financialEnabled||state.privateStateJson.empty()))return std::nullopt;
    if(!initialized&&(state.financialEnabled||!state.privateStateJson.empty()))return std::nullopt;
    if(state.phase==ActorBootstrapPhase::Retired&&!state.incarnation)return std::nullopt;
    if(!state.privateStateJson.empty()&&!BoundedObject(state.privateStateJson,MaxPrivateBootstrapBytes))return std::nullopt;
    std::string out="{\"kind\":\"actor_bootstrap\",\"schema\":1,\"phase\":\"";out+=PhaseName(state.phase);
    out+="\",\"financialEnabled\":";out+=initialized?"true":"false";out+=",\"financialProfile\":\"";out+=initialized?"cash_long_shares_v1":"none";
    out+="\",\"wholeActorReady\":false,\"world\":\""+Hex(state.world)
        +"\",\"player\":\""+Hex(context.player)+"\",\"actor\":\""+Hex(state.actor)+"\",\"incarnation\":"+std::to_string(state.incarnation)
        +",\"actorRevision\":"+std::to_string(state.actorRevision)+",\"configurationRevision\":"+std::to_string(state.configurationRevision)
        +",\"worldRevision\":"+std::to_string(state.worldRevision)+",\"private\":"+(state.privateStateJson.empty()?"{}":state.privateStateJson)+"}";
    if(!BoundedObject(out))return std::nullopt;return out;
}
}
