#include "character-catalog-protocol.hpp"
namespace stonks::characterselection::catalogprotocol {
namespace {
std::string Quote(std::string_view value){std::string out="\"";constexpr char hex[]="0123456789abcdef";for(unsigned char c:value){
    if(c=='"'||c=='\\'){out+='\\';out+=static_cast<char>(c);}else if(c<32){out+="\\u00";out+=hex[c>>4];out+=hex[c&15];}else out+=static_cast<char>(c);}return out+'"';}
std::string Hex(const Key& key){constexpr char h[]="0123456789abcdef";std::string out;for(auto byte:key){out+=h[byte>>4];out+=h[byte&15];}return out;}
std::string Row(const Perk& p){std::string out="{\"id\":"+Quote(p.id)+",\"label\":"+Quote(p.label)+",\"description\":"+Quote(p.description)+",\"unlockHint\":"+Quote(p.unlockHint)
    +",\"visible\":"+(p.visible?"true":"false")+",\"unlocked\":"+(p.unlocked?"true":"false")+",\"factorySupported\":"+(p.factorySupported?"true":"false")+",\"incompatibleWith\":[";
    bool comma=false;for(const auto& id:p.incompatibleWith){if(comma)out+=',';comma=true;out+=Quote(id);}return out+"]}";}
}
std::string FingerprintHex(const Digest& key){constexpr char h[]="0123456789abcdef";std::string out;for(auto byte:key){out+=h[byte>>4];out+=h[byte&15];}return out;}
PageResult EncodePage(const Catalog& catalog,const PageRequest& request)noexcept{try{
    if(!ValidCatalog(catalog))return {Code::InvalidCatalog,{}};
    if(request.page>=catalog.perks.size())return {Code::InvalidRequest,{}};
    const auto fingerprint=FingerprintHex(catalog.fingerprint);
    const bool fresh=request.page==0&&request.configurationRevision==0&&request.catalogFingerprint.empty();
    if(!fresh){if(!request.configurationRevision||request.catalogFingerprint.size()!=64)return {Code::InvalidRequest,{}};
        for(char c:request.catalogFingerprint)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return {Code::InvalidRequest,{}};
        if(request.configurationRevision!=catalog.configurationRevision||request.catalogFingerprint!=fingerprint)return {Code::CatalogChanged,{}};}
    const std::string prefix="{\"ok\":true,\"kind\":\"perk_catalog\",\"schema\":1,\"world\":"+Quote(Hex(catalog.world))
        +",\"configurationRevision\":"+std::to_string(catalog.configurationRevision)+",\"catalogFingerprint\":"+Quote(fingerprint)
        +",\"minSelected\":1,\"maxSelected\":3,\"factoryAvailable\":"+(catalog.factoryAvailable?"true":"false")+",\"page\":"+std::to_string(request.page);
    std::string rows;std::optional<std::string> last;
    for(std::size_t i=static_cast<std::size_t>(request.page);i<catalog.perks.size();++i){const auto candidate=rows+(rows.empty()?"":",")+Row(catalog.perks[i]);
        auto encoded=prefix+",\"nextPage\":"+std::to_string(i+1)+",\"complete\":"+(i+1==catalog.perks.size()?"true":"false")+",\"perks\":["+candidate+"]}";
        if(encoded.size()>MaxPageBytes)break;rows=candidate;last=std::move(encoded);}
    if(!last)return {Code::RowTooLarge,{}};return {Code::Encoded,std::move(last)};
}catch(...){return {Code::Unavailable,{}};}}
const char* CodeName(Code code)noexcept{switch(code){
#define C(x) case Code::x:return #x;
C(Encoded) C(InvalidCatalog) C(InvalidRequest) C(CatalogChanged) C(RowTooLarge) C(Unavailable)
#undef C
}return "Unavailable";}
}
