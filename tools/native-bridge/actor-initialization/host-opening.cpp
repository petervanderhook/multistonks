#include "host-opening.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <numeric>

namespace stonks::hostopening {
namespace {
struct Reject {CodecCode code;};
template<std::size_t N>bool Nonzero(const std::array<unsigned char,N>& id){return std::any_of(id.begin(),id.end(),[](auto c){return c!=0;});}
bool Utf8(std::string_view text){
    for(std::size_t i=0;i<text.size();){
        auto lead=static_cast<unsigned char>(text[i++]);if(lead<128)continue;
        unsigned remaining=0;std::uint32_t point=0,minimum=0;
        if(lead>=0xc2&&lead<=0xdf){remaining=1;point=lead&31;minimum=0x80;}
        else if(lead>=0xe0&&lead<=0xef){remaining=2;point=lead&15;minimum=0x800;}
        else if(lead>=0xf0&&lead<=0xf4){remaining=3;point=lead&7;minimum=0x10000;}
        else return false;
        if(remaining>text.size()-i)return false;
        for(unsigned j=0;j<remaining;++j){auto c=static_cast<unsigned char>(text[i++]);if((c&0xc0)!=0x80)return false;point=(point<<6)|(c&63);}
        if(point<minimum||point>0x10ffff||(point>=0xd800&&point<=0xdfff))return false;
    }return true;
}
bool ByteLess(std::string_view a,std::string_view b){return std::lexicographical_compare(a.begin(),a.end(),b.begin(),b.end(),[](unsigned char x,unsigned char y){return x<y;});}
void Text(std::string_view value,std::size_t maximum,bool name=false){
    if(value.size()>maximum)throw Reject{CodecCode::Limit};
    if(!Utf8(value))throw Reject{CodecCode::InvalidUtf8};
    if(name&&(value.empty()||std::any_of(value.begin(),value.end(),[](unsigned char c){return c<32||c==127;})))throw Reject{CodecCode::InvalidType};
}
bool Valid(const Provenance& p){
    if(!Nonzero(p.world)||!Nonzero(p.session)||!Nonzero(p.host)||!Nonzero(p.selectionFingerprint)
        ||!p.requestId||p.requestId>MaxExactId||!p.creationEpoch||p.creationEpoch>MaxExactId
        ||p.controllerId<0||static_cast<std::uint64_t>(p.controllerId)>MaxExactId||p.mappingRevision!=2||p.fieldSchemaRevision!=1)return false;
    return (p.edition==Edition::Steam&&p.gostartEntryRva==0x876910&&p.afterCreationReturnRva==0x87abc8&&p.nativeSaveCallRva==0x87ac67)
        ||(p.edition==Edition::Gog&&p.gostartEntryRva==0x869330&&p.afterCreationReturnRva==0x86d5e8&&p.nativeSaveCallRva==0x86d687);
}
struct Writer {
    std::string bytes;std::size_t nodes=0;
    void Raw(std::string_view s){if(s.size()>MaxEncodedBytes-bytes.size())throw Reject{CodecCode::Limit};bytes.append(s);}
    void Number(std::uint64_t value,unsigned n){char b[8];for(unsigned i=0;i<n;++i)b[i]=static_cast<char>((value>>(8*i))&255);Raw({b,n});}
    template<std::size_t N>void Id(const std::array<unsigned char,N>& id){Raw({reinterpret_cast<const char*>(id.data()),id.size()});}
    void String(std::string_view s,bool name=false){Text(s,name?MaxFieldNameBytes:MaxStringBytes,name);Number(s.size(),4);Raw(s);}
    void ObjectBody(const Value::Object& o,std::size_t depth){
        if(o.size()>MaxContainerItems)throw Reject{CodecCode::Limit};
        for(const auto& item:o)Text(item.first,MaxFieldNameBytes,true);
        std::vector<std::size_t> order(o.size());std::iota(order.begin(),order.end(),0);
        std::sort(order.begin(),order.end(),[&](auto a,auto b){return ByteLess(o[a].first,o[b].first);});
        for(std::size_t i=1;i<order.size();++i)if(o[order[i-1]].first==o[order[i]].first)throw Reject{CodecCode::DuplicateField};
        Number(o.size(),4);for(auto index:order){String(o[index].first,true);Node(o[index].second,depth+1);}
    }
    void Node(const Value& value,std::size_t depth){
        if(depth>MaxDepth||++nodes>MaxNodes)throw Reject{CodecCode::Limit};
        if(value.data.valueless_by_exception())throw Reject{CodecCode::InvalidType};
        const auto tag=value.data.index();Number(tag,1);
        switch(tag){
        case 0:break;
        case 1:Number(std::get<bool>(value.data)?1:0,1);break;
        case 2:Number(std::bit_cast<std::uint32_t>(std::get<std::int32_t>(value.data)),4);break;
        case 3:Number(std::bit_cast<std::uint64_t>(std::get<std::int64_t>(value.data)),8);break;
        case 4:{auto n=std::get<double>(value.data);if(!std::isfinite(n))throw Reject{CodecCode::Nonfinite};Number(std::bit_cast<std::uint64_t>(n),8);break;}
        case 5:String(std::get<std::string>(value.data));break;
        case 6:{const auto& a=std::get<Value::Array>(value.data);if(a.size()>MaxContainerItems)throw Reject{CodecCode::Limit};Number(a.size(),4);for(const auto& item:a)Node(item,depth+1);break;}
        case 7:ObjectBody(std::get<Value::Object>(value.data),depth);break;
        default:throw Reject{CodecCode::InvalidType};
        }
    }
};
struct Reader {
    std::string_view bytes;std::size_t pos=0,nodes=0;
    std::string_view Raw(std::size_t n){if(n>bytes.size()-pos)throw Reject{CodecCode::InvalidEncoding};auto v=bytes.substr(pos,n);pos+=n;return v;}
    std::uint64_t Number(unsigned n){auto s=Raw(n);std::uint64_t value=0;for(unsigned i=0;i<n;++i)value|=static_cast<std::uint64_t>(static_cast<unsigned char>(s[i]))<<(8*i);return value;}
    template<std::size_t N>std::array<unsigned char,N> Id(){std::array<unsigned char,N> id{};auto s=Raw(N);std::copy(s.begin(),s.end(),id.begin());return id;}
    std::string String(bool name=false){const auto n=Number(4);if(n>(name?MaxFieldNameBytes:MaxStringBytes))throw Reject{CodecCode::Limit};auto s=Raw(static_cast<std::size_t>(n));Text(s,name?MaxFieldNameBytes:MaxStringBytes,name);return std::string(s);}
    Value Node(std::size_t depth){
        if(depth>MaxDepth||++nodes>MaxNodes)throw Reject{CodecCode::Limit};Value v;
        switch(Number(1)){
        case 0:break;
        case 1:{auto n=Number(1);if(n>1)throw Reject{CodecCode::InvalidEncoding};v.data=n==1;break;}
        case 2:v.data=std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(Number(4)));break;
        case 3:v.data=std::bit_cast<std::int64_t>(Number(8));break;
        case 4:{auto n=std::bit_cast<double>(Number(8));if(!std::isfinite(n))throw Reject{CodecCode::Nonfinite};v.data=n;break;}
        case 5:v.data=String();break;
        case 6:{auto n=Number(4);if(n>MaxContainerItems)throw Reject{CodecCode::Limit};Value::Array array;array.reserve(static_cast<std::size_t>(n));for(std::uint64_t i=0;i<n;++i)array.push_back(Node(depth+1));v.data=std::move(array);break;}
        case 7:{auto n=Number(4);if(n>MaxContainerItems)throw Reject{CodecCode::Limit};Value::Object object;object.reserve(static_cast<std::size_t>(n));
            for(std::uint64_t i=0;i<n;++i){auto key=String(true);if(!object.empty()){
                if(object.back().first==key)throw Reject{CodecCode::DuplicateField};
                if(!ByteLess(object.back().first,key))throw Reject{CodecCode::InvalidEncoding};}
                object.emplace_back(std::move(key),Node(depth+1));}v.data=std::move(object);break;}
        default:throw Reject{CodecCode::InvalidType};
        }return v;
    }
};
}
bool ValidProvenance(const Provenance& provenance)noexcept{return Valid(provenance);}
Encoded Encode(const Opening& opening){
    if(!Valid(opening.provenance))return {CodecCode::InvalidProvenance,{}};
    if(opening.fields.empty())return {CodecCode::InvalidType,{}};
    try{
        Writer w;w.bytes.reserve(4096);w.Raw("HOP1");const auto& p=opening.provenance;
        w.Number(p.mappingRevision,4);w.Number(p.fieldSchemaRevision,4);w.Number(static_cast<unsigned>(p.edition),1);
        w.Id(p.world);w.Id(p.session);w.Id(p.host);w.Id(p.selectionFingerprint);
        w.Number(p.requestId,8);w.Number(p.creationEpoch,8);w.Number(static_cast<std::uint64_t>(p.controllerId),8);
        w.Number(p.gostartEntryRva,8);w.Number(p.afterCreationReturnRva,8);w.Number(p.nativeSaveCallRva,8);
        w.nodes=1;w.Number(7,1);w.ObjectBody(opening.fields,1);return {CodecCode::Accepted,std::move(w.bytes)};
    }catch(const Reject& r){return {r.code,{}};}catch(...){return {CodecCode::InvalidEncoding,{}};}
}
Decoded Decode(std::string_view bytes){
    if(bytes.size()>MaxEncodedBytes)return {CodecCode::Limit,{}};
    try{
        Reader r{bytes};if(r.Raw(4)!="HOP1")throw Reject{CodecCode::InvalidEncoding};Opening o;auto& p=o.provenance;
        p.mappingRevision=static_cast<unsigned>(r.Number(4));p.fieldSchemaRevision=static_cast<unsigned>(r.Number(4));p.edition=static_cast<Edition>(r.Number(1));
        p.world=r.Id<16>();p.session=r.Id<16>();p.host=r.Id<16>();p.selectionFingerprint=r.Id<32>();
        p.requestId=r.Number(8);p.creationEpoch=r.Number(8);p.controllerId=std::bit_cast<std::int64_t>(r.Number(8));
        p.gostartEntryRva=r.Number(8);p.afterCreationReturnRva=r.Number(8);p.nativeSaveCallRva=r.Number(8);
        if(!Valid(p))throw Reject{CodecCode::InvalidProvenance};auto root=r.Node(1);
        auto fields=std::get_if<Value::Object>(&root.data);if(!fields||fields->empty())throw Reject{CodecCode::InvalidType};
        o.fields=std::move(*fields);if(r.pos!=bytes.size())throw Reject{CodecCode::InvalidEncoding};
        return {CodecCode::Accepted,std::move(o)};
    }catch(const Reject& r){return {r.code,{}};}catch(...){return {CodecCode::InvalidEncoding,{}};}
}
const char* CodecName(CodecCode c)noexcept{switch(c){case CodecCode::Accepted:return "Accepted";case CodecCode::InvalidProvenance:return "InvalidProvenance";case CodecCode::InvalidType:return "InvalidType";case CodecCode::InvalidUtf8:return "InvalidUtf8";case CodecCode::DuplicateField:return "DuplicateField";case CodecCode::Limit:return "Limit";case CodecCode::Nonfinite:return "Nonfinite";default:return "InvalidEncoding";}}
}
