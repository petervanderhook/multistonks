#include "action-json.hpp"
#include <iostream>
#include <stdexcept>
namespace a=stonks::gameplay::actionjson;unsigned checks=0;
void Check(bool v){++checks;if(!v)throw std::runtime_error("action JSON check");}
void Number(const std::string& text,std::uint64_t expected){const auto p=a::Parse("{\"n\":"+text+"}");Check(p&&a::Integer(*p,"n")==expected);}
void BadNumber(const std::string& text){Check(!a::Parse("{\"n\":"+text+"}"));}
int main(){try{
 auto object=a::Parse(" { \"kind\" : \"actor_select\",\"choice\":0,\"name\":\"Ada\" }\r\n");Check(object.has_value());
 Check(a::ExactKeys(*object,{"kind","choice","name"}));Check(!a::ExactKeys(*object,{"kind","choice"}));Check(!a::ExactKeys(*object,{"kind","choice","world"}));Check(!a::ExactKeys(*object,{"kind","kind","name"}));
 Check(a::String(*object,"kind")&&*a::String(*object,"kind")=="actor_select");Check(!a::String(*object,"choice"));Check(!a::Integer(*object,"name"));Check(!a::Integer(*object,"missing"));
 for(auto token:{"0","0.0","0e0","0e99999999999999999999999999","0e-99999999999999999999999999"})Number(token,0);
 for(auto token:{"1","1.0","1.000000","10e-1","0.001e3","100.000e-2","1e-0000"})Number(token,1);
 Number("1.2e1",12);Number("1.234e3",1234);Number("1.2340e3",1234);Number("1e+0002",100);
 for(auto token:{"9007199254740991","9007199254740991.000","90071992547409910e-1","9.007199254740991e15"})Number(token,a::MaxInteger);
 for(auto token:{"-0","-1","+1","01","00",".0","1.","1e","1e+","1e-","1.1","1.0000000000000001","9007199254740991.0000000000000001",
     "9007199254740992","9007199254740992.0","90071992547409911e-1","9007199254740990.9999999999999999","9.0071992547409911e15","9.007199254740992e15",
     "1e-99999999999999999999999999","1e99999999999999999999999999","NaN","Infinity","0x10","1_000","true","null","[]","{}","\"1\"0"})BadNumber(token);
 for(auto text:{"","[]","null","false","{","}","{}{}","{\"a\":true}","{\"a\":false}","{\"a\":null}","{\"a\":[]}","{\"a\":{}}","{\"a\":1,}","{,}","{a:1}","{\"a\"1}","{\"a\":1 \"b\":2}"})Check(!a::Parse(text));
 Check(a::Parse("{}").has_value());Check(a::Parse("{\"a\":\"\"}").has_value());
 for(auto text:{"{\"a\":1,\"a\":2}","{\"kind\":\"one\",\"\\u006bind\":\"two\"}","{\"a\":1,\"\\u0061\":1}"})Check(!a::Parse(text));
 auto escaped=a::Parse("{\"x\":\"\\\"\\\\\\/\\b\\f\\n\\r\\t\"}");Check(escaped&&*a::String(*escaped,"x")==std::string("\"\\/\b\f\n\r\t"));
 for(auto text:{"{\"x\":\"\\q\"}","{\"x\":\"\\u12xz\"}","{\"x\":\"\\u123\"}","{\"x\":\"\\u0000\"}","{\"\\u0000\":1}",
     "{\"x\":\"\\ud800\"}","{\"x\":\"\\udc00\"}","{\"x\":\"\\ud800\\ud800\"}","{\"x\":\"\\ud800x\"}"})Check(!a::Parse(text));
 auto unicode=a::Parse("{\"x\":\"\\ud83d\\ude00\"}");Check(unicode&&*a::String(*unicode,"x")=="\xf0\x9f\x98\x80");
 unicode=a::Parse("{\"x\":\"\\uDBFF\\uDFFF\"}");Check(unicode&&*a::String(*unicode,"x")=="\xf4\x8f\xbf\xbf");
 Check(a::Parse("{\"x\":\"\xe6\x97\xa5\xe6\x9c\xac\"}").has_value());
 for(auto text:{"{\"x\":\"\xff\"}","{\"x\":\"\x80\"}","{\"x\":\"\xc0\xaf\"}","{\"x\":\"\xed\xa0\x80\"}","{\"x\":\"\xf4\x90\x80\x80\"}","{\"x\":\"\xe2\x82\"}","{\"x\":\"a\nb\"}"})Check(!a::Parse(text));
 auto nul=std::string("{\"x\":\"a");nul.push_back(0);nul+="b\"}";Check(!a::Parse(nul));
 Check(a::Parse("{\"x\":\""+std::string(a::MaxStringBytes,'a')+"\"}").has_value());Check(!a::Parse("{\"x\":\""+std::string(a::MaxStringBytes+1,'a')+"\"}"));
 std::string escapedLimit="{\"x\":\"";for(std::size_t i=0;i<a::MaxStringBytes;++i)escapedLimit+="\\n";Check(a::Parse(escapedLimit+"\"}").has_value());Check(!a::Parse(escapedLimit+"\\n\"}"));
 std::string keys="{";for(unsigned i=0;i<16;++i){if(i)keys+=',';keys+='"'+std::to_string(i)+"\":0";}Check(a::Parse(keys+"}").has_value());Check(!a::Parse(keys+",\"17\":0}"));
 Check(a::Parse("{}"+std::string(a::MaxBytes-2,' ')).has_value());Check(!a::Parse("{}"+std::string(a::MaxBytes-1,' ')));
 for(std::uint64_t n=0;n<1000;++n){Number(std::to_string(n),n);Number(std::to_string(n)+".000",n);Number(std::to_string(n*100)+"e-2",n);}
 for(std::uint64_t delta=0;delta<1000;++delta){const auto n=a::MaxInteger-delta;Number(std::to_string(n)+"0e-1",n);BadNumber(std::to_string(n)+"1e-1");}
 auto perks=a::Parse("{\"kind\":\"actor_select\",\"schema\":2,\"selectedPerks\":[\"driver\",\"bookworm\",\"rich_parents\"]}");
 Check(perks&&a::Strings(*perks,"selectedPerks")&&a::Strings(*perks,"selectedPerks")->size()==3);
 Check(*a::Strings(*perks,"selectedPerks")==a::StringArray({"driver","bookworm","rich_parents"}));
 Check(!a::String(*perks,"selectedPerks")&&!a::Integer(*perks,"selectedPerks")&&!a::Strings(*perks,"kind"));
 Check(a::Parse("{\"selectedPerks\":[\"bookworm\"]}").has_value());
 perks=a::Parse("{\"selected\\u0050erks\":[\"book\\u0077orm\"]}");
 Check(perks&&*a::Strings(*perks,"selectedPerks")==a::StringArray({"bookworm"}));
 for(auto text:{"{\"selectedPerks\":[]}","{\"selectedPerks\":[\"\"]}","{\"selectedPerks\":[1]}","{\"selectedPerks\":[true]}","{\"selectedPerks\":[null]}",
     "{\"selectedPerks\":[{}]}","{\"selectedPerks\":[[\"bookworm\"]]}","{\"selectedPerks\":[\"a\",\"b\",\"c\",\"d\"]}",
     "{\"selectedPerks\":[\"bookworm\",]}","{\"selectedPerks\":[,\"bookworm\"]}","{\"selectedPerks\":[\"bookworm\"] []}",
     "{\"selectedPerks\":[\"bookworm\"],\"selected\\u0050erks\":[\"driver\"]}","{\"other\":[\"bookworm\"]}"})Check(!a::Parse(text));
 Check(a::Parse("{\"selectedPerks\":[\""+std::string(a::MaxPerkIdBytes,'a')+"\"]}").has_value());
 Check(!a::Parse("{\"selectedPerks\":[\""+std::string(a::MaxPerkIdBytes+1,'a')+"\"]}"));
 // ID membership, duplicates and incompatibilities belong to the host's
 // characterselection validator; parsing never treats a name as authority.
 Check(a::Parse("{\"selectedPerks\":[\"bookworm\",\"bookworm\"]}").has_value());
 std::cout<<"PASS "<<checks<<" action JSON checks (exact integer/UTF8/escaped duplicate/bounds/typed perk arrays); no native calls\n";return 0;
 }catch(...){std::cerr<<"FAIL action JSON check "<<checks<<"\n";return 1;}}
