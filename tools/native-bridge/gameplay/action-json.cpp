#include "action-json.hpp"
#include <limits>

namespace stonks::gameplay::actionjson {
namespace {
bool Utf8(std::string_view value){
    std::size_t i=0;while(i<value.size()){
        auto byte=static_cast<unsigned char>(value[i++]);if(byte<0x80){if(!byte)return false;continue;}
        unsigned extra=0;std::uint32_t point=0,minimum=0;
        if(byte>=0xc2&&byte<=0xdf){extra=1;point=byte&31;minimum=0x80;}
        else if(byte>=0xe0&&byte<=0xef){extra=2;point=byte&15;minimum=0x800;}
        else if(byte>=0xf0&&byte<=0xf4){extra=3;point=byte&7;minimum=0x10000;}else return false;
        if(extra>value.size()-i)return false;while(extra--){byte=static_cast<unsigned char>(value[i++]);if((byte&0xc0)!=0x80)return false;point=(point<<6)|(byte&63);}
        if(point<minimum||point>0x10ffff||(point>=0xd800&&point<=0xdfff))return false;
    }return true;
}
void AppendUtf8(std::string& out,std::uint32_t point){
    if(point<0x80)out.push_back(static_cast<char>(point));
    else if(point<0x800){out.push_back(static_cast<char>(0xc0|(point>>6)));out.push_back(static_cast<char>(0x80|(point&63)));}
    else if(point<0x10000){out.push_back(static_cast<char>(0xe0|(point>>12)));out.push_back(static_cast<char>(0x80|((point>>6)&63)));out.push_back(static_cast<char>(0x80|(point&63)));}
    else{out.push_back(static_cast<char>(0xf0|(point>>18)));out.push_back(static_cast<char>(0x80|((point>>12)&63)));out.push_back(static_cast<char>(0x80|((point>>6)&63)));out.push_back(static_cast<char>(0x80|(point&63)));}
}
class Parser {
    std::string_view text;std::size_t at=0;
    void Space(){while(at<text.size()&&(text[at]==' '||text[at]=='\t'||text[at]=='\r'||text[at]=='\n'))++at;}
    bool Take(char c){if(at==text.size()||text[at]!=c)return false;++at;return true;}
    bool Hex4(std::uint32_t& point){if(text.size()-at<4)return false;point=0;for(unsigned i=0;i<4;++i){const char c=text[at++];unsigned digit=0;
        if(c>='0'&&c<='9')digit=static_cast<unsigned>(c-'0');else if(c>='a'&&c<='f')digit=static_cast<unsigned>(c-'a'+10);else if(c>='A'&&c<='F')digit=static_cast<unsigned>(c-'A'+10);else return false;point=(point<<4)|digit;}return true;}
    bool Text(std::string& out){if(!Take('"'))return false;while(at<text.size()){
        const auto c=static_cast<unsigned char>(text[at++]);if(c=='"')return Utf8(out);if(c<32)return false;
        if(c!='\\')out.push_back(static_cast<char>(c));else{
            if(at==text.size())return false;const char escape=text[at++];switch(escape){
            case '"':out+='"';break;case '\\':out+='\\';break;case '/':out+='/';break;
            case 'b':out+='\b';break;case 'f':out+='\f';break;case 'n':out+='\n';break;case 'r':out+='\r';break;case 't':out+='\t';break;
            case 'u':{std::uint32_t point=0;if(!Hex4(point)||!point)return false;
                if(point>=0xd800&&point<=0xdbff){if(!Take('\\')||!Take('u'))return false;std::uint32_t low=0;if(!Hex4(low)||low<0xdc00||low>0xdfff)return false;point=0x10000+((point-0xd800)<<10)+(low-0xdc00);}
                else if(point>=0xdc00&&point<=0xdfff)return false;AppendUtf8(out,point);break;}
            default:return false;}}
        if(out.size()>MaxStringBytes)return false;
    }return false;}
    bool Number(std::uint64_t& out){
        // Unsigned grammar: even -0 is rejected. No double/locale/parser coercion.
        const auto start=at;if(at==text.size())return false;
        if(text[at]=='0')++at;else{if(text[at]<'1'||text[at]>'9')return false;while(at<text.size()&&text[at]>='0'&&text[at]<='9')++at;}
        std::string digits(text.substr(start,at-start));std::size_t fraction=0;
        if(at<text.size()&&text[at]=='.'){++at;const auto first=at;while(at<text.size()&&text[at]>='0'&&text[at]<='9')++at;fraction=at-first;if(!fraction)return false;digits.append(text.substr(first,fraction));}
        int exponent=0;if(at<text.size()&&(text[at]=='e'||text[at]=='E')){++at;bool negative=false;if(at<text.size()&&(text[at]=='+'||text[at]=='-'))negative=text[at++]=='-';
            const auto first=at;while(at<text.size()&&text[at]>='0'&&text[at]<='9'){if(exponent<8192){exponent=exponent*10+(text[at]-'0');if(exponent>8192)exponent=8192;}++at;}
            if(at==first)return false;if(negative)exponent=-exponent;}
        const auto first=digits.find_first_not_of('0');if(first==std::string::npos){out=0;return true;}digits.erase(0,first);
        const auto power=exponent-static_cast<int>(fraction);if(power<0){const auto remove=static_cast<std::size_t>(-power);if(remove>=digits.size())return false;
            for(std::size_t i=digits.size()-remove;i<digits.size();++i)if(digits[i]!='0')return false;digits.resize(digits.size()-remove);}
        else if(static_cast<std::size_t>(power)>16||digits.size()+static_cast<std::size_t>(power)>16)return false;
        out=0;for(char c:digits){const auto digit=static_cast<std::uint64_t>(c-'0');if(out>(MaxInteger-digit)/10)return false;out=out*10+digit;}
        if(power>0)for(int i=0;i<power;++i){if(out>MaxInteger/10)return false;out*=10;}return out<=MaxInteger;
    }
    bool SelectedPerks(StringArray& out){
        if(!Take('['))return false;Space();
        for(;;){if(out.size()>=MaxSelectedPerks)return false;std::string id;
            if(!Text(id)||id.empty()||id.size()>MaxPerkIdBytes)return false;
            out.push_back(std::move(id));Space();if(Take(']'))return true;
            if(!Take(','))return false;Space();
        }
    }
public:
    explicit Parser(std::string_view input):text(input){}
    std::optional<Object> Run(){if(text.empty()||text.size()>MaxBytes||!Utf8(text))return std::nullopt;Space();if(!Take('{'))return std::nullopt;Space();Object object;
        if(!Take('}'))for(;;){if(object.size()>=MaxKeys)return std::nullopt;std::string key;if(!Text(key))return std::nullopt;Space();if(!Take(':'))return std::nullopt;Space();Value value;
            if(at<text.size()&&text[at]=='"'){std::string decoded;if(!Text(decoded))return std::nullopt;value=std::move(decoded);}
            else if(key=="selectedPerks"&&at<text.size()&&text[at]=='['){StringArray ids;if(!SelectedPerks(ids))return std::nullopt;value=std::move(ids);}
            else{std::uint64_t number=0;if(!Number(number))return std::nullopt;value=number;}
            if(!object.emplace(std::move(key),std::move(value)).second)return std::nullopt;Space();if(Take('}'))break;if(!Take(','))return std::nullopt;Space();}
        Space();if(at!=text.size())return std::nullopt;return object;
    }
};
}
std::optional<Object> Parse(std::string_view input)noexcept{try{return Parser(input).Run();}catch(...){return std::nullopt;}}
const std::string* String(const Object& object,std::string_view key)noexcept{auto at=object.find(key);return at==object.end()?nullptr:std::get_if<std::string>(&at->second);}
const StringArray* Strings(const Object& object,std::string_view key)noexcept{auto at=object.find(key);return at==object.end()?nullptr:std::get_if<StringArray>(&at->second);}
std::optional<std::uint64_t> Integer(const Object& object,std::string_view key)noexcept{auto at=object.find(key);if(at==object.end())return std::nullopt;
    const auto value=std::get_if<std::uint64_t>(&at->second);return value?std::optional<std::uint64_t>(*value):std::nullopt;}
bool ExactKeys(const Object& object,std::initializer_list<std::string_view> keys)noexcept{
    if(object.size()!=keys.size())return false;for(auto key:keys)if(object.find(key)==object.end())return false;
    // Reject duplicated entries in the handler's own allowlist, too.
    for(auto a=keys.begin();a!=keys.end();++a)for(auto b=a+1;b!=keys.end();++b)if(*a==*b)return false;return true;
}
}
