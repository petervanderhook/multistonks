#include "native-actor-base.hpp"
#include "native-actor-partition.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

namespace stonks::actorbase {
namespace h=hostopening;
namespace {
struct Failure {Code code;};
void Need(bool yes,Code code=Code::InvalidInput){if(!yes)throw Failure{code};}
bool Utf8(std::string_view s){for(std::size_t i=0;i<s.size();){auto c=static_cast<unsigned char>(s[i++]);if(c<128){if(!c)return false;continue;}unsigned n=0;std::uint32_t v=0,min=0;
 if(c>=194&&c<=223){n=1;v=c&31;min=128;}else if(c>=224&&c<=239){n=2;v=c&15;min=2048;}else if(c>=240&&c<=244){n=3;v=c&7;min=65536;}else return false;
 if(n>s.size()-i)return false;while(n--){c=static_cast<unsigned char>(s[i++]);if((c&192)!=128)return false;v=(v<<6)|(c&63);}if(v<min||v>0x10ffff||(v>=0xd800&&v<=0xdfff))return false;}return true;}
struct Reader {
 std::string_view bytes;std::size_t at=0,nodes=0;
 std::string_view Raw(std::size_t n){Need(n<=bytes.size()-at);const auto s=bytes.substr(at,n);at+=n;return s;}
 std::uint64_t N(){const auto s=Raw(8);std::uint64_t n=0;for(unsigned i=0;i<8;++i)n|=static_cast<std::uint64_t>(static_cast<unsigned char>(s[i]))<<(8*i);return n;}
 std::size_t Length(std::size_t max){const auto n=N();Need(n<=max,Code::Limit);Need(n<=bytes.size()-at);return static_cast<std::size_t>(n);}
 std::string_view Text(std::size_t max){const auto s=Raw(Length(max));Need(Utf8(s));return s;}
 h::Value Value(unsigned depth=0){Need(depth<=MaxDepth&&++nodes<=MaxNodes,Code::Limit);h::Value v;
  switch(N()){
   case 0:return v;
   case 1:{const auto n=N();Need(n<=1);v.data=n==1;return v;}
   case 2:{const auto n=std::bit_cast<std::int64_t>(N());Need(n>=std::numeric_limits<std::int32_t>::min()&&n<=std::numeric_limits<std::int32_t>::max());v.data=static_cast<std::int32_t>(n);return v;}
   case 3:v.data=std::bit_cast<std::int64_t>(N());return v;
   case 4:{const auto n=std::bit_cast<double>(N());Need(std::isfinite(n));v.data=n;return v;}
   case 5:v.data=std::string(Text(h::MaxStringBytes));return v;
   case 6:{const auto n=Length(MaxItems);Need(n<=(bytes.size()-at)/8);h::Value::Array a;a.reserve(n);for(std::size_t i=0;i<n;++i)a.push_back(Value(depth+1));v.data=std::move(a);return v;}
   case 7:{const auto n=Length(MaxItems);Need(n<=(bytes.size()-at)/16);h::Value::Object o;o.reserve(n);std::string_view previous;
    for(std::size_t i=0;i<n;++i){const auto key=Text(h::MaxFieldNameBytes);Need(!key.empty());
     if(i)Need(std::lexicographical_compare(previous.begin(),previous.end(),key.begin(),key.end(),[](unsigned char a,unsigned char b){return a<b;}));
     previous=key;o.emplace_back(std::string(key),Value(depth+1));}v.data=std::move(o);return v;}
   default:throw Failure{Code::InvalidInput};
  }
 }
};
}
Result DecodeDetached(std::string_view bytes,const creation::Record& ticket,const h::Provenance& provenance)noexcept{
 Result out;out.diagnostic.stage=Stage::Context;
 try{
  Need(bytes.size()<=MaxBytes,Code::Limit);
  // Validate caller authority through the same sealing gate before parsing
  // any nested untrusted values. These missing markers never escape.
  const auto allow=Allowlist();std::vector<Field> fields;fields.reserve(allow.size());
  for(std::size_t i=0;i<allow.size();++i)fields.push_back({static_cast<std::uint16_t>(i),Availability::Missing,{}});
  const auto context=SealDetached(ticket,provenance,fields);Need(context.code==Code::Captured);
  const auto expected=h::Encode(h::Opening{provenance,{{"actorBaseProvenance",h::Value{}}}});Need(expected.code==h::CodecCode::Accepted);
  Reader r{bytes};Need(r.Raw(5)=="NBAS1");Need(r.Text(96)==actorpartition::SourceSha256);
  const auto provenanceBytes=r.Raw(r.Length(h::MaxEncodedBytes));Need(provenanceBytes==expected.bytes);
  Need(r.Text(32)==ticket.context.slotKey);Need(r.N()==allow.size());out.diagnostic.stage=Stage::Read;
  for(std::size_t i=0;i<allow.size();++i){out.diagnostic.field=static_cast<unsigned>(i);Need(r.N()==i);Need(r.Text(96)==allow[i].name);
   Need(r.N()==static_cast<unsigned>(allow[i].encoding));Need(r.N()==static_cast<unsigned>(allow[i].role));const auto state=r.N();Need(state<=static_cast<unsigned>(Availability::Limit));
   fields[i].availability=static_cast<Availability>(state);if(fields[i].availability==Availability::Observed)fields[i].value=r.Value();
  }
  Need(r.at==bytes.size());out=SealDetached(ticket,provenance,std::move(fields));Need(out.code==Code::Captured&&out.record.has_value());
  const auto encoded=EncodeDetached(*out.record);Need(encoded.code==Code::Captured&&encoded.bytes==bytes);
  return out;
 }catch(const Failure& f){out.code=f.code;}catch(...){out.code=Code::Unavailable;}
 out.record.reset();return out;
}
}
