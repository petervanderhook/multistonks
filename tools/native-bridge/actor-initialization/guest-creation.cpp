#include "guest-creation.hpp"
#include <algorithm>
#include <stdexcept>

namespace stonks::guestcreation {
namespace {
constexpr std::string_view Prefix="STONKS-GUEST-SELECTION-v1";
template<std::size_t N>bool Nonzero(const std::array<unsigned char,N>& value){return std::any_of(value.begin(),value.end(),[](auto b){return b!=0;});}
bool Name(std::string_view name){
    if(name.empty()||name.size()>MaxCharacterNameBytes||name.front()==' '||name.back()==' ')return false;
    for(std::size_t i=0;i<name.size();){auto c=static_cast<unsigned char>(name[i++]);
        if(c<0x20||c==0x7f)return false;if(c<0x80)continue;
        unsigned n=0;std::uint32_t point=0,min=0;
        if(c>=0xc2&&c<=0xdf){n=1;point=c&31;min=0x80;}
        else if(c>=0xe0&&c<=0xef){n=2;point=c&15;min=0x800;}
        else if(c>=0xf0&&c<=0xf4){n=3;point=c&7;min=0x10000;}else return false;
        if(n>name.size()-i)return false;
        while(n--){auto tail=static_cast<unsigned char>(name[i++]);if((tail&0xc0)!=0x80)return false;point=(point<<6)|(tail&63);}
        if(point<min||point>0x10ffff||(point>=0xd800&&point<=0xdfff)||point==0x85||point==0x2028||point==0x2029)return false;
    }return true;
}
void Put(std::string& out,std::uint64_t value,unsigned width){for(unsigned i=0;i<width;++i)out.push_back(static_cast<char>((value>>(i*8))&255));}
std::string Frame(const Key& world,std::uint64_t revision,const CatalogChoice& choice,std::string_view name){
    std::string out(Prefix);out.append(reinterpret_cast<const char*>(world.data()),world.size());
    Put(out,revision,8);Put(out,choice.id,4);Put(out,1,4);
    out.append(reinterpret_cast<const char*>(choice.nativeProfileFingerprint.data()),choice.nativeProfileFingerprint.size());
    Put(out,name.size(),2);out+=name;return out;
}
Code Map(ledger::ResultCode code){switch(code){
case ledger::ResultCode::Committed:return Code::Prepared;case ledger::ResultCode::Duplicate:return Code::Duplicate;
case ledger::ResultCode::Missing:return Code::MissingWorld;case ledger::ResultCode::Conflict:return Code::Conflict;
case ledger::ResultCode::WrongSession:return Code::WrongSession;case ledger::ResultCode::UnknownPlayer:return Code::UnknownPlayer;
case ledger::ResultCode::Capacity:return Code::Capacity;case ledger::ResultCode::Busy:return Code::Busy;
case ledger::ResultCode::InvalidInput:return Code::InvalidFinancialOpening;default:return Code::StorageFailure;
}}
}
std::optional<std::string> CanonicalSelection(const Context& context,const Catalog& catalog,const Selection& selection,Code* failure){
    auto reject=[&](Code code)->std::optional<std::string>{if(failure)*failure=code;return {};};
    if(!Nonzero(context.session)||!Nonzero(context.player)||!Nonzero(context.world)||!context.requestId||context.requestId>ledger::MaxExactId||
        context.previousIncarnation>=ledger::MaxExactId||context.expectedActorRevision>=ledger::MaxExactId||
        !context.configurationRevision||context.configurationRevision>ledger::MaxExactId)return reject(Code::InvalidContext);
    if(!Nonzero(catalog.world)||catalog.world!=context.world||catalog.configurationRevision!=context.configurationRevision||
        catalog.choices.empty()||catalog.choices.size()>MaxCatalogChoices)return reject(Code::InvalidCatalog);
    for(std::size_t i=0;i<catalog.choices.size();++i){const auto& c=catalog.choices[i];
        if(c.profile!=Profile::OrdinaryFinancialV1||!Nonzero(c.nativeProfileFingerprint)||
            std::any_of(catalog.choices.begin(),catalog.choices.begin()+i,[&](const auto& old){return old.id==c.id;}))return reject(Code::InvalidCatalog);
    }
    const auto found=std::find_if(catalog.choices.begin(),catalog.choices.end(),[&](const auto& c){return c.id==selection.catalogChoice;});
    if(!Name(selection.characterName)||found==catalog.choices.end())return reject(Code::InvalidSelection);
    if(failure)*failure=Code::Prepared;return Frame(context.world,context.configurationRevision,*found,selection.characterName);
}
std::optional<SelectionMetadata> DecodeCanonical(std::string_view bytes){
    constexpr std::size_t fixed=16+8+4+4+32+2;
    if(bytes.size()<Prefix.size()+fixed+1||bytes.size()>Prefix.size()+fixed+MaxCharacterNameBytes||!bytes.starts_with(Prefix))return {};
    std::size_t pos=Prefix.size();
    auto number=[&](unsigned width){std::uint64_t value=0;for(unsigned i=0;i<width;++i)value|=static_cast<std::uint64_t>(static_cast<unsigned char>(bytes[pos++]))<<(i*8);return value;};
    SelectionMetadata value;for(auto& b:value.world)b=static_cast<unsigned char>(number(1));
    value.configurationRevision=number(8);value.choice.id=static_cast<std::uint32_t>(number(4));
    if(number(4)!=1)return {};value.choice.profile=Profile::OrdinaryFinancialV1;
    for(auto& b:value.choice.nativeProfileFingerprint)b=static_cast<unsigned char>(number(1));
    const auto size=number(2);if(!size||size>MaxCharacterNameBytes||size!=bytes.size()-pos)return {};
    value.characterName=std::string(bytes.substr(pos));
    if(!Nonzero(value.world)||!Nonzero(value.choice.nativeProfileFingerprint)||!value.configurationRevision||
        value.configurationRevision>ledger::MaxExactId||!Name(value.characterName)||
        Frame(value.world,value.configurationRevision,value.choice,value.characterName)!=bytes)return {};
    return value;
}
Result Submit(ledger::ReceiptStore& store,const Context& context,const Catalog& catalog,const Selection& selection,const FinancialOpeningFactory& factory){
    Code code;const auto bytes=CanonicalSelection(context,catalog,selection,&code);if(!bytes)return {code,{}};
    // Keep request validation outside the SQL transaction. No current revision
    // precheck may precede the durable duplicate lookup in InitializeCharacter.
    const auto choice=std::find_if(catalog.choices.begin(),catalog.choices.end(),[&](const auto& c){return c.id==selection.catalogChoice;});
    ledger::CharacterRequest request{context.session,context.player,context.world,context.requestId,
        context.previousIncarnation,context.expectedActorRevision,ledger::Fingerprint(*bytes)};
    request.canonicalSelection=*bytes;
    std::optional<Code> factoryFailure;
    auto result=store.InitializeCharacter(request,[&](std::uint64_t cash){
        if(!factory){factoryFailure=Code::FactoryUnavailable;throw std::runtime_error("financial_factory_unavailable");}
        auto opening=factory(FactoryContext{context,*choice,selection,cash,context.previousIncarnation+1});
        if(!opening){factoryFailure=Code::FactoryUnavailable;throw std::runtime_error("financial_factory_unavailable");}
        if(opening->privateState.empty()||opening->privateState.size()>MaxFinancialOpeningBytes){
            factoryFailure=Code::InvalidFinancialOpening;throw std::runtime_error("financial_opening_invalid");}
        return std::move(opening->privateState);
    });
    // A factory error is rollback, never a second receipt or an external write.
    if(factoryFailure)return {*factoryFailure,{}};
    return {Map(result.code),std::move(result.receipt)};
}
Status ReadStatus(ledger::ReceiptStore& store,const Key& session,const Key& world,const Key& player){
    if(!Nonzero(session)||!Nonzero(world)||!Nonzero(player)||store.CurrentSession()!=session)return {};
    const auto policy=store.ReadOnboarding();if(!policy||policy->config.world!=world)return {};
    const auto actor=store.ReadActor(player);if(!actor)return {};
    const auto character=store.ReadCharacter(player);
    if(character)return {character->retired?Phase::Retired:Phase::FinancialPrepared,character->incarnation,actor->revision};
    if(actor->revision==0&&actor->bytes=="{\"state\":\"uninitialized\"}")return {Phase::SelectionPending,0,0};
    return {};
}
std::optional<SelectionMetadata> ReadSelection(ledger::ReceiptStore& store,const Key& session,const Key& world,const Key& player,
    std::uint64_t incarnation,std::uint64_t configurationRevision){
    if(!incarnation||incarnation>ledger::MaxExactId||!configurationRevision||configurationRevision>ledger::MaxExactId)return {};
    const auto status=ReadStatus(store,session,world,player);
    if(status.phase==Phase::Unavailable||status.phase==Phase::SelectionPending||status.incarnation!=incarnation)return {};
    const auto bytes=store.ReadCharacterSelection(player,incarnation);if(!bytes)return {};
    auto metadata=DecodeCanonical(*bytes);
    if(!metadata||metadata->world!=world||metadata->configurationRevision!=configurationRevision)return {};
    return metadata;
}
const char* CodeName(Code code)noexcept{switch(code){
#define C(x) case Code::x:return #x;
C(Prepared) C(Duplicate) C(InvalidContext) C(InvalidCatalog) C(InvalidSelection) C(FactoryUnavailable) C(InvalidFinancialOpening)
C(MissingWorld) C(Conflict) C(WrongSession) C(UnknownPlayer) C(Busy) C(Capacity) C(StorageFailure)
#undef C
}return "Unknown";}
}
