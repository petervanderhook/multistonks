#include "../session-limits.hpp"
#include "native-client-permit.hpp"
#include "../gameplay/action-json.hpp"
#include <algorithm>
#include <charconv>
#include <limits>

namespace stonks::game {
namespace {
namespace j=gameplay::actionjson;
constexpr std::uint64_t Max=9007199254740991ULL;
using Key=std::array<unsigned char,16>;
bool Nonzero(const Key& k){return std::any_of(k.begin(),k.end(),[](auto c){return c!=0;});}
bool Valid(const NativeClientPermit& p){
 constexpr std::uint64_t cash[]{250000,500000,750000,1000000};
 return Nonzero(p.world)&&Nonzero(p.player)&&Nonzero(p.host)&&p.host!=p.player
  &&p.configurationRevision&&p.configurationRevision<=Max&&p.creationEpoch&&p.creationEpoch<=Max
  &&p.incarnation&&p.incarnation<=Max&&p.startingCash<=Max
  &&p.difficulty<=3&&p.cashPreset<=3&&p.companyCount>=6&&p.companyCount<=14
  &&p.dividendsOption<=1&&p.luckOption<=2&&p.playerLimit>=2&&p.playerLimit<=stonks::PlayerCapacity
  &&p.startingCash==cash[p.cashPreset];
}
std::string Hex(const Key& k){constexpr char h[]="0123456789abcdef";std::string out;out.reserve(32);for(auto c:k){out+=h[c>>4];out+=h[c&15];}return out;}
std::optional<Key> Unhex(const std::string* text){if(!text||text->size()!=32)return {};Key k{};auto n=[](char c)->int{if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;return -1;};for(unsigned i=0;i<16;++i){const int a=n((*text)[i*2]),b=n((*text)[i*2+1]);if(a<0||b<0)return {};k[i]=static_cast<unsigned char>((a<<4)|b);}return k;}
std::string Rules(const NativeClientPermit& p){return std::to_string(p.difficulty)+','+std::to_string(p.cashPreset)+','+std::to_string(p.companyCount)+','+std::to_string(p.dividendsOption)+','+std::to_string(p.luckOption)+','+std::to_string(p.playerLimit);}
bool ReadRules(std::string_view text,NativeClientPermit& p){if(text.size()>32)return false;unsigned* out[]{&p.difficulty,&p.cashPreset,&p.companyCount,&p.dividendsOption,&p.luckOption,&p.playerLimit};for(unsigned i=0;i<6;++i){const auto end=text.find(',');const auto part=text.substr(0,end);if(part.empty())return false;unsigned n=0;const auto r=std::from_chars(part.data(),part.data()+part.size(),n);if(r.ec!=std::errc{}||r.ptr!=part.data()+part.size()||part!=std::to_string(n))return false;*out[i]=n;if(i==5)return end==text.npos;if(end==text.npos)return false;text.remove_prefix(end+1);}return false;}
}
std::optional<std::string> EncodeNativeClientPermit(const NativeClientPermit& p)noexcept{try{
 if(!Valid(p))return {};return "{\"kind\":\"actor_bootstrap\",\"schema\":1,\"phase\":\"native_client_owned\",\"world\":\""+Hex(p.world)+"\",\"player\":\""+Hex(p.player)+"\",\"host\":\""+Hex(p.host)+"\",\"configurationRevision\":"+std::to_string(p.configurationRevision)+",\"creationEpoch\":"+std::to_string(p.creationEpoch)+",\"incarnation\":"+std::to_string(p.incarnation)+",\"rules\":\""+Rules(p)+"\",\"startingCash\":"+std::to_string(p.startingCash)+"}";
 }catch(...){return {};}}
std::optional<NativeClientPermit> DecodeNativeClientPermit(std::string_view bytes)noexcept{try{
 const auto o=j::Parse(bytes);if(!o||!j::ExactKeys(*o,{"kind","schema","phase","world","player","host","configurationRevision","creationEpoch","incarnation","rules","startingCash"}))return {};
 const auto kind=j::String(*o,"kind"),phase=j::String(*o,"phase"),rules=j::String(*o,"rules");if(!kind||*kind!="actor_bootstrap"||!phase||*phase!="native_client_owned"||j::Integer(*o,"schema")!=1||!rules)return {};
 const auto world=Unhex(j::String(*o,"world")),player=Unhex(j::String(*o,"player")),host=Unhex(j::String(*o,"host"));const auto configuration=j::Integer(*o,"configurationRevision"),epoch=j::Integer(*o,"creationEpoch"),incarnation=j::Integer(*o,"incarnation"),cash=j::Integer(*o,"startingCash");if(!world||!player||!host||!configuration||!epoch||!incarnation||!cash)return {};
 NativeClientPermit p;p.world=*world;p.player=*player;p.host=*host;p.configurationRevision=*configuration;p.creationEpoch=*epoch;p.incarnation=*incarnation;p.startingCash=*cash;if(!ReadRules(*rules,p))return {};const auto canonical=EncodeNativeClientPermit(p);if(!canonical||*canonical!=bytes)return {};return p;
 }catch(...){return {};}}
}
