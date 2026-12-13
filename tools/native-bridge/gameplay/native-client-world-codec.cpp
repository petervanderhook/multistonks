#include "native-client-world.hpp"
#include <algorithm>
#include <bit>
#include <cmath>

namespace stonks::clientworld {
namespace {
constexpr std::string_view Prefix="{\"kind\":\"native_world_v6\",\"chunks\":[";
constexpr std::string_view LegacyPrefix="{\"kind\":\"native_world_v5\",\"chunks\":[";
template<class T>bool Nonzero(const T& key){return std::any_of(key.begin(),key.end(),[](auto x){return x!=0;});}
bool Utf8(std::string_view s){for(std::size_t i=0;i<s.size();){auto c=static_cast<unsigned char>(s[i++]);if(c<128){if(!c)return false;continue;}unsigned n=0;std::uint32_t v=0,min=0;
 if(c>=194&&c<=223){n=1;v=c&31;min=128;}else if(c>=224&&c<=239){n=2;v=c&15;min=2048;}else if(c>=240&&c<=244){n=3;v=c&7;min=65536;}else return false;
 if(n>s.size()-i)return false;while(n--){c=static_cast<unsigned char>(s[i++]);if((c&192)!=128)return false;v=(v<<6)|(c&63);}if(v<min||v>0x10ffff||(v>=0xd800&&v<=0xdfff))return false;}return true;}
bool Real(double n){return std::isfinite(n)&&std::abs(n)<=static_cast<double>(MaxExact);}
bool Date(const Clock& c){if(c.year<1||c.year>9999||c.month<1||c.month>12||c.day<1)return false;constexpr unsigned days[]{31,28,31,30,31,30,31,31,30,31,30,31};const auto leap=c.year%4==0&&(c.year%100!=0||c.year%400==0);return c.day<=days[c.month-1]+(c.month==2&&leap?1u:0u);}
void Need(bool v){if(!v)throw 1;}
struct Writer {std::string b;void N(std::uint64_t n){Need(b.size()<=MaxEncodedBytes/2-8);for(unsigned i=0;i<8;++i)b+=static_cast<char>((n>>(8*i))&255);}void D(double n){N(std::bit_cast<std::uint64_t>(n));}void Text(std::string_view s){N(s.size());Need(s.size()<=MaxEncodedBytes/2-b.size());b+=s;}template<class T>void Key(const T& key){b.append(reinterpret_cast<const char*>(key.data()),key.size());}};
struct Reader {std::string_view b;std::size_t p=0;std::uint64_t N(){Need(b.size()-p>=8);std::uint64_t n=0;for(unsigned i=0;i<8;++i)n|=static_cast<std::uint64_t>(static_cast<unsigned char>(b[p++]))<<(8*i);return n;}unsigned U(){const auto n=N();Need(n<=UINT32_MAX);return static_cast<unsigned>(n);}double D(){return std::bit_cast<double>(N());}template<class T>void Key(T& key){Need(key.size()<=b.size()-p);for(auto& x:key)x=static_cast<unsigned char>(b[p++]);}std::string Text(){const auto n=N();Need(n<=MaxNameBytes&&n<=b.size()-p);std::string s(b.substr(p,static_cast<std::size_t>(n)));p+=static_cast<std::size_t>(n);return s;}};
}
bool Validate(const Snapshot& s)noexcept{
 if((s.schema!=Schema&&s.schema!=LegacySchema)||!Nonzero(s.world)||!Nonzero(s.session)||!s.sequence||s.sequence>MaxExact||!s.economicRevision||s.economicRevision>MaxExact||s.companies.empty()||s.companies.size()>MaxCompanies)return false;
 // GameMaker date_get_weekday returns Sunday=0 through Saturday=6.
 // Preserve the actual native value; rejecting0 drops every Sunday snapshot.
 const auto& c=s.clock;if(!Date(c)||!Real(c.nativeDate)||c.nativeDate<0||c.nativeDate>4000000||!Real(c.nativeDateTime)||c.nativeDateTime<0||c.nativeDateTime>4000000||!Real(c.timer)||c.timer<0||c.timer>100||c.weekday>6||c.hour>23||c.marketClosed>1)return false;
 if(!Real(s.incomeTax)||s.incomeTax<0||s.incomeTax>1||(s.schema==LegacySchema&&s.incomeTax!=0))return false;
 if(!Real(s.market)||!Real(s.trend)||!Real(s.cpiRate))return false;
 for(std::size_t i=0;i<s.companies.size();++i){const auto& x=s.companies[i];if(x.slot!=i||x.generation>MaxExact||x.issued>MaxExact||!Real(x.capitalization)||x.capitalization<0||!Real(x.reportedPrice)||x.reportedPrice<0||!Real(x.liquidation)||!Real(x.custodyBase)||!Real(x.reserves)||!Real(x.points)||x.character.empty()||x.character.size()>MaxCharacterCells||x.name.size()>MaxNameBytes||!Utf8(x.name))return false;for(const auto& cell:x.character){if(cell.text){if(cell.number!=0||cell.value.size()>MaxCharacterTextBytes||!Utf8(cell.value))return false;}else if(!Real(cell.number)||!cell.value.empty())return false;}if(x.liquidation!=1&&!x.name.empty()&&(!x.generation||!x.issued||x.capitalization<=0))return false;}return true;
}
std::optional<std::string> EncodePayload(const Snapshot& s)noexcept{try{Need(Validate(s));Writer w;w.b=s.schema==LegacySchema?"NCSW5":"NCSW6";w.Key(s.world);w.Key(s.session);w.N(s.sequence);w.N(s.economicRevision);const auto& c=s.clock;w.D(c.nativeDate);w.D(c.nativeDateTime);w.D(c.timer);for(auto n:{c.year,c.month,c.day,c.weekday,c.hour,c.marketClosed})w.N(n);w.D(s.market);w.D(s.trend);w.D(s.cpiRate);if(s.schema==Schema)w.D(s.incomeTax);w.N(s.companies.size());for(const auto& x:s.companies){w.N(x.slot);w.N(x.generation);w.N(x.issued);w.D(x.capitalization);w.D(x.reportedPrice);w.D(x.liquidation);w.D(x.custodyBase);w.D(x.reserves);w.D(x.points);w.N(x.character.size());for(const auto& cell:x.character){w.N(cell.text?1:0);if(cell.text)w.Text(cell.value);else w.D(cell.number);}w.Text(x.name);}
 const auto chunks=(w.b.size()+2039)/2040;
 Need(chunks<=14&&Prefix.size()+w.b.size()*2+3*chunks+1<=MaxEncodedBytes);
 return std::move(w.b);
 }catch(...){return {};}}
std::optional<std::string> Encode(const Snapshot& s)noexcept{try{
 const auto payload=EncodePayload(s);Need(payload.has_value());const auto& raw=*payload;
 std::string out(s.schema==LegacySchema?LegacyPrefix:Prefix);constexpr char hex[]="0123456789abcdef";for(std::size_t p=0;p<raw.size();p+=2040){if(p)out+=',';out+='"';const auto n=std::min<std::size_t>(2040,raw.size()-p);for(std::size_t i=0;i<n;++i){const auto b=static_cast<unsigned char>(raw[p+i]);out+=hex[b>>4];out+=hex[b&15];}out+='"';}out+="]}";Need(out.size()<=MaxEncodedBytes);return out;
 }catch(...){return {};}}
std::optional<Snapshot> Decode(std::string_view text)noexcept{try{Need(text.size()<=MaxEncodedBytes&&(text.starts_with(Prefix)||text.starts_with(LegacyPrefix))&&text.ends_with("]}"));std::size_t p=Prefix.size();std::string raw;unsigned chunks=0;auto digit=[](char c)->int{return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;};
 while(p<text.size()-2){Need(++chunks<=14&&text[p++]=='"');const auto start=p;while(p<text.size()&&text[p]!='"')++p;Need(p<text.size()&&p-start>0&&p-start<=4096&&(p-start)%2==0);for(std::size_t i=start;i<p;i+=2){const auto a=digit(text[i]),b=digit(text[i+1]);Need(a>=0&&b>=0);raw+=static_cast<char>((a<<4)|b);}++p;if(p==text.size()-2)break;Need(text[p++]==',');}
 Need(p==text.size()-2);
 auto s=DecodePayload(raw);Need(s.has_value());
 const auto encoded=Encode(*s);Need(encoded&&*encoded==text);return s;
 }catch(...){return {};}}
std::optional<Snapshot> DecodePayload(std::string_view raw)noexcept{try{
 Need(raw.size()<=MaxEncodedBytes/2&&(raw.starts_with("NCSW5")||raw.starts_with("NCSW6")));Reader r{raw,5};Snapshot s;s.schema=raw.starts_with("NCSW5")?LegacySchema:Schema;r.Key(s.world);r.Key(s.session);s.sequence=r.N();s.economicRevision=r.N();auto& c=s.clock;c.nativeDate=r.D();c.nativeDateTime=r.D();c.timer=r.D();c.year=r.U();c.month=r.U();c.day=r.U();c.weekday=r.U();c.hour=r.U();c.marketClosed=r.U();s.market=r.D();s.trend=r.D();s.cpiRate=r.D();if(s.schema==Schema)s.incomeTax=r.D();const auto count=r.N();Need(count>=1&&count<=MaxCompanies);s.companies.reserve(static_cast<std::size_t>(count));for(std::size_t i=0;i<count;++i){Company x;x.slot=r.U();x.generation=r.N();x.issued=r.N();x.capitalization=r.D();x.reportedPrice=r.D();x.liquidation=r.D();x.custodyBase=r.D();x.reserves=r.D();x.points=r.D();const auto cells=r.N();Need(cells>=1&&cells<=MaxCharacterCells);for(std::size_t k=0;k<cells;++k){CharacterCell cell;const auto type=r.N();Need(type<=1);cell.text=type==1;if(cell.text)cell.value=r.Text();else cell.number=r.D();x.character.push_back(std::move(cell));}x.name=r.Text();s.companies.push_back(std::move(x));}Need(r.p==raw.size()&&Validate(s));const auto encoded=EncodePayload(s);Need(encoded&&*encoded==raw);return s;
 }catch(...){return {};}}
const char* Name(Code c)noexcept{switch(c){
#define C(n) case Code::n:return #n
 C(Captured);C(Applied);C(Duplicate);C(InvalidInput);C(WrongThread);C(WrongBinding);C(Stale);C(ControllerUnavailable);C(NativeShape);C(PrivatePortfolioBindingRequired);C(ApplyFailure);C(Faulted);C(Unavailable);
#undef C
}return "Unavailable";}
}
