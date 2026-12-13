#include "native-client-world.hpp"
#include "native-held-issuer-binding.hpp"
#include "native-market-availability.hpp"
#include "../day-transition/native-day-distance.hpp"
#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>
namespace w=stonks::clientworld;
namespace {unsigned checks=0;void Check(bool yes,const char* label){++checks;if(!yes)throw std::runtime_error(label);}
w::Snapshot Frame(unsigned count=12){w::Snapshot s;s.world[0]=1;s.session[0]=2;s.sequence=3;s.economicRevision=4;s.clock={29221,29221.5,50,1980,1,1,3,12};s.market=1.2;s.trend=-0.25;s.cpiRate=0.03;
 for(unsigned i=0;i<count;++i)s.companies.push_back({i,1,100000,1000000.0+i,10.0+i,0,"Synthetic Company "+std::to_string(i),50000.0+i,123456.25+i,42.25+i,{{false,1.0,{}},{false,2.0,{}}}});return s;}
template<class Mutate>void Invalid(const char* label,Mutate mutate){auto s=Frame();mutate(s);Check(!w::Validate(s)&&!w::Encode(s),label);}
}
int main(){try{
 {using w::detail::NativeDayDistance;
  const double saved=29467.291672453699;
  using w::detail::ReplayDateMatches;
  const double archived=29920.291672453703,restored=29920.2916724537;
  Check(ReplayDateMatches(archived,restored)&&ReplayDateMatches(restored,archived),"replay accepts a one-ULP clock difference on host reload");
  Check(ReplayDateMatches(saved,saved)&&!ReplayDateMatches(restored,std::nextafter(archived,INFINITY)),"replay accepts identical clocks and rejects two ULPs");
  Check(!ReplayDateMatches(saved,saved+1.0/86400),"replay rejects a full second of drift");
  Check(!ReplayDateMatches(std::nextafter(29468.0,0.0),29468),"replay rejects day boundary despite tiny drift");
  Check(!ReplayDateMatches(saved,NAN),"replay rejects invalid timestamps");
  Check(NativeDayDistance(saved,std::nextafter(saved+1,INFINITY))==1,"native day fraction rounding cannot strand a next-day frame");
  Check(NativeDayDistance(saved,std::nextafter(saved+1,-INFINITY))==1,"next-day fractional rounding in either direction retains exactly one settlement");
  Check(NativeDayDistance(saved,std::nextafter(saved,INFINITY))==0,"same calendar day does not settle twice after fractional rounding");
  Check(NativeDayDistance(saved,saved+2)==2,"missing day still requires ordered history");
  Check(NativeDayDistance(saved,saved-1)==-1,"calendar rewind remains distinguishable");
  Check(!NativeDayDistance(saved,std::numeric_limits<double>::quiet_NaN()),"nonfinite calendar input rejected");
 }
 {using namespace w::detail;
  const auto jan=CivilDay(1980,1,2),mar=CivilDay(1980,3,10);
  Check(jan==29222&&mar==29290,"native date epoch and leap year");
  const auto instant=[](int day,int minutes){return day+(minutes*60+0.5)/86400.0;};
  const auto host=instant(jan,420);
  const auto winter=LocalMidnight(host,jan,instant(jan,480));
  Check(winter&&ReplayDateMatches(*winter,instant(jan,480)),"Yukon to Pacific January midnight");
  Check(LocalMidnight(instant(mar,420),mar,instant(mar,420))==instant(mar,420),"March same offset");
  const auto east=LocalMidnight(host,jan,instant(jan,-345));
  Check(east&&ReplayDateMatches(*east,instant(jan,-345)),"fractional zone crossing UTC day");
  Check(HostSaveDay(host,jan,CivilDay(1980,1,1))==jan-1,"local save selects host history key");
  Check(HostSaveDay(instant(jan,-345),jan,jan)==jan-1,"eastward host journal boundary");
  Check(!LocalMidnight(host+1,jan,instant(jan,480))&&!LocalMidnight(host+0.01,jan,host)
      &&!LocalMidnight(host,jan,NAN),"invalid clock offsets rejected");
 }
 {using w::detail::HeldIssuerGeneration;
  Check(HeldIssuerGeneration(false,true,1,0,2),"verified rejoin accepts temporary constructor generation before first mirror");
  Check(!HeldIssuerGeneration(false,false,2,0,2),"matching local counter alone never verifies an initial held issuer");
  Check(!HeldIssuerGeneration(false,true,1,0,0),"initial witness cannot authorize an empty generation");
  Check(HeldIssuerGeneration(true,false,2,2,2),"established exact issuer generation remains valid");
  Check(!HeldIssuerGeneration(true,true,1,2,2),"initial witness cannot override a later local generation mismatch");
  Check(!HeldIssuerGeneration(true,true,2,1,2),"initial witness cannot authorize replacing the prior issuer");
  Check(!HeldIssuerGeneration(true,true,2,2,3),"held slot cannot silently adopt a new generation");
 }
 auto s=Frame();Check(w::Validate(s),"bounded fixed public world frame");auto encoded=w::Encode(s);Check(encoded&&encoded->size()<=w::MaxEncodedBytes,"canonical JSON world envelope fits transport");auto decoded=w::Decode(*encoded);Check(decoded&&*decoded==s&&w::Encode(*decoded)==encoded,"exact public clock/company roundtrip");
 {auto ipo=Frame(13);ipo.companies[12].reserves=-123.75;ipo.companies[12].points=987.5;auto bytes=w::Encode(ipo);auto read=bytes?w::Decode(*bytes):std::nullopt;
  Check(read&&read->companies.size()==13&&read->companies[12].reserves==-123.75&&read->companies[12].points==987.5,"thirteenth issuer carries its actual reserve and points balances");
  auto old=*encoded;const auto tag=old.find("native_world_v5");Check(tag!=std::string::npos,"new reserve-bearing schema has an explicit kind");old.replace(tag,15,"native_world_v2");Check(!w::Decode(old),"previous snapshot schema is rejected rather than misreading reserve/name fields");}
 Invalid("nonfinite company reserve rejected",[](auto& f){f.companies[0].reserves=std::numeric_limits<double>::infinity();});
 Invalid("NaN company reserve rejected",[](auto& f){f.companies[0].reserves=std::numeric_limits<double>::quiet_NaN();});
 Invalid("nonfinite company points rejected",[](auto& f){f.companies[12-1].points=std::numeric_limits<double>::infinity();});
 Invalid("NaN company points rejected",[](auto& f){f.companies[0].points=std::numeric_limits<double>::quiet_NaN();});
 Invalid("company points outside exact native range rejected",[](auto& f){f.companies[0].points=static_cast<double>(w::MaxExact)+1;});
 {auto old=*encoded;old.replace(old.find("native_world_v5"),15,"native_world_v3");Check(!w::Decode(old),"reserve-only schema cannot enter the points-bearing adapter");}
 {auto f=Frame(13);f.companies[12].character={{false,-3.25,{}},{true,0,"company attribute"}};
  const auto bytes=w::Encode(f);auto result=bytes?w::Decode(*bytes):std::nullopt;
  Check(result&&*result==f,"new issuer carries detached numeric/text company attribute row");
  result->companies[12].character[1].value="changed";Check(f.companies[12].character[1].value=="company attribute","decoded attribute strings have no source aliases");
  auto old=*encoded;old.replace(old.find("native_world_v5"),15,"native_world_v4");Check(!w::Decode(old),"points-only schema cannot enter row-bearing adapter");}
 Invalid("empty company attribute row rejected",[](auto& f){f.companies[0].character.clear();});
 Invalid("oversized company attribute row rejected",[](auto& f){f.companies[0].character.resize(w::MaxCharacterCells+1);});
 Invalid("nonfinite company attribute rejected",[](auto& f){f.companies[0].character[0].number=std::numeric_limits<double>::infinity();});
 Invalid("attribute text length bounded",[](auto& f){f.companies[0].character[0]={true,0,std::string(w::MaxCharacterTextBytes+1,'x')};});
 Invalid("attribute text encoding bounded",[](auto& f){f.companies[0].character[0]={true,0,std::string("\xc0\xaf",2)};});
 Invalid("numeric attribute cannot hide a text payload",[](auto& f){f.companies[0].character[0].value="hidden";});
 Invalid("text attribute cannot hide a numeric payload",[](auto& f){f.companies[0].character[0]={true,1,"hidden"};});
 {auto f=Frame(30);for(auto& c:f.companies){c.name=std::string(w::MaxNameBytes,'x');c.character.resize(w::MaxCharacterCells);}
  const auto bytes=w::Encode(f);Check(bytes&&bytes->size()<=w::MaxEncodedBytes&&w::Decode(*bytes)==f,"maximum companies/names/numeric attribute rows fit bounded transport payload");}
 {using stonks::gameplay::detail::WorkDays;using stonks::gameplay::detail::WorkUnavailable;
  constexpr auto real=WorkDays::Kind::NativeDouble,integer=WorkDays::Kind::NativeInteger;
  for(const auto days:{-1.0,-0.0,0.0,0.000001,0.00001})Check(WorkUnavailable({real,days,0},1)==false,"native epsilon includes zero and small positive days");
  Check(WorkUnavailable({real,std::nextafter(0.00001,1.0),0},1)==true,"first representable day value above native epsilon is positive");
  for(const auto day:{1u,2u,3u})Check(WorkUnavailable({real,1.0,0},day)==true,"personal Mon-Wed work remains private");for(const auto day:{0u,4u,5u,6u})Check(WorkUnavailable({real,1.0,0},day)==false,"other weekdays remain personally available");
  Check(WorkUnavailable({integer,0,1},1)==true,"native INT32 positive comparison");Check(WorkUnavailable({integer,0,-1},1)==false,"native INT32 negative comparison");
  Check(WorkUnavailable({integer,0,INT64_MAX},1)==true,"native INT64 sign remains exact for zero threshold");Check(WorkUnavailable({integer,0,INT64_MIN},1)==false,"native INT64 minimum comparison");
  Check(WorkUnavailable({real,1.0,0},1)==true,"native BOOL uses double comparison");
  Check(!WorkUnavailable({real,std::numeric_limits<double>::infinity(),0},1),"unsupported nonfinite private days never default");Check(!WorkUnavailable({real,std::numeric_limits<double>::quiet_NaN(),0},1),"unordered private days never default");
  Check(!WorkUnavailable({},1),"missing private work state remains unavailable");
 }
 {using namespace stonks::gameplay::detail;constexpr auto real=WorkDays::Kind::NativeDouble,integer=WorkDays::Kind::NativeInteger;
  const WorkDays zero{real,0,0},one{real,1,0};
  Check(ExchangeCutoff(zero,one,{real,98,0})==false,"native exact timer98 remains open");
  Check(ExchangeCutoff(zero,one,{real,98.000001,0})==false,"native epsilon timer98 remains equal");
  Check(ExchangeCutoff(zero,one,{real,98.00002,0})==true,"native current-day cutoff preserved");
  Check(ExchangeCutoff(one,zero,zero)==true,"timeout latch closes independently of current diff_limits");
  Check(ExchangeCutoff(zero,zero,{real,100,0})==false,"disabled native limit does not invent timer closure");
  Check(ExchangeCutoff({real,0.00001,0},one,zero)==false,"native timeout equality epsilon preserved");
  Check(ExchangeCutoff({real,std::nextafter(0.00001,1.0),0},zero,zero)==true,"native timeout above epsilon closes");
  Check(ExchangeCutoff(zero,{real,0.00001,0},{real,100,0})==false,"native limits flag epsilon preserved");
  Check(ExchangeCutoff(zero,{integer,0,1},{integer,0,99})==true,"native integer threshold comparison");
  for(unsigned missing=0;missing<3;++missing){std::array<WorkDays,3> inputs{zero,one,one};inputs[missing]={};Check(!ExchangeCutoff(inputs[0],inputs[1],inputs[2]),"missing cutoff input never defaults");inputs[missing]={real,std::numeric_limits<double>::quiet_NaN(),0};Check(!ExchangeCutoff(inputs[0],inputs[1],inputs[2]),"nonfinite cutoff input rejects");}
  Check(ResetExchangeTimeout(true,100001,42,100001,42,42,43,9)==true,"witnessed previous-day latch resets on authenticated next day");
  Check(ResetExchangeTimeout(false,100001,42,100001,42,42,43,9)==false,"first frame cannot adopt stale exchange");
  Check(ResetExchangeTimeout(true,100001,42,100002,42,42,43,9)==false,"replaced exchange never inherits old witness");
  Check(ResetExchangeTimeout(true,100001,41,100001,42,42,43,9)==false,"crossed day witness cannot clear native latch");
  Check(ResetExchangeTimeout(true,100001,42,100001,43,42,43,9)==true,"completed local native day still clears the witnessed OLD exchange latch");
  Check(ResetExchangeTimeout(true,100001,43,100001,43,43,43,9)==false,"later intraday packets preserve the NEW day's own cutoff");
  Check(ResetExchangeTimeout(true,100001,42,100001,44,42,43,9)==false,"a controller ahead of the incoming host day cannot clear its latch");
  Check(ResetExchangeTimeout(true,100001,42,100001,42,42,42,9)==false,"same-day legitimate cutoff never cleared");
  Check(ResetExchangeTimeout(true,100001,42,100001,42,42,44,9)==true,"ordered accepted source may span multiple days without inventing settlements");
  Check(ResetExchangeTimeout(true,100001,42,100001,42,42,43,0)==false,"zero native latch needs no setter");
  for(const auto timeout:{-1.0,0.5,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN(),9007199254740992.0})Check(!ResetExchangeTimeout(true,100001,42,100001,42,42,43,timeout),"malformed native latch rejects before plan commit");
  Check(!ResetExchangeTimeout(true,100001,42,-1,42,42,43,9),"invalid instance identity rejects");Check(!ResetExchangeTimeout(true,100001,42,100001,42,42,41,9),"backward source day rejects");
  for(std::int64_t day=1;day<1100;++day){Check(ResetExchangeTimeout(true,100001,day,100001,day,day,day+1,6)==true,"monotonic same-window day witness permits only old latch");Check(ResetExchangeTimeout(true,100001,day,100001,day,day,day,6)==false,"current day latch preserved across intraday frames");}
 }
 for(unsigned weekday=0;weekday<7;++weekday){auto day=Frame();day.clock.nativeDate=29401+weekday;day.clock.nativeDateTime=29401.5+weekday;day.clock.month=weekday<2?6u:7u;day.clock.day=weekday<2?29+weekday:weekday-1;day.clock.weekday=weekday;const auto bytes=w::Encode(day);Check(w::Validate(day)&&bytes&&w::Decode(*bytes)==day,"all seven actual native weekday values roundtrip unchanged");}
 Invalid("weekday7 outside native0..6 contract",[](auto& f){f.clock.weekday=7;});Invalid("unsigned weekday wrap rejected",[](auto& f){f.clock.weekday=std::numeric_limits<unsigned>::max();});
 Check(s.schema==5&&decoded->companies[0].custodyBase==50000&&decoded->companies[0].reserves==123456.25,"schema5 carries exact shared custody and reserve values");
 Check(w::Clock{}.marketClosed==1,"unobserved market flag defaults closed");for(unsigned closed=0;closed<2;++closed){auto f=Frame();f.clock.marketClosed=closed;const auto bytes=w::Encode(f);Check(bytes&&w::Decode(*bytes)==f,"canonical open and closed flags roundtrip exactly");}
 Invalid("market flag2 rejected",[](auto& f){f.clock.marketClosed=2;});Invalid("market flag wrap rejected",[](auto& f){f.clock.marketClosed=std::numeric_limits<unsigned>::max();});
 {auto f=Frame();f.companies[0].custodyBase=-125.5;const auto bytes=w::Encode(f);Check(bytes&&w::Decode(*bytes)==f,"native negative base preserved for native clamp/private perk rule");f.companies[0].custodyBase=static_cast<double>(w::MaxExact);Check(w::Validate(f),"base above issued remains native clamp input");}
 Invalid("nonfinite shared custody base",[](auto& f){f.companies[0].custodyBase=std::numeric_limits<double>::infinity();});Invalid("custody base exactrange bound",[](auto& f){f.companies[0].custodyBase=static_cast<double>(w::MaxExact)+1;});Invalid("old schema1 not adopted",[](auto& f){f.schema=1;});
 {auto old=*encoded;old.replace(old.find("native_world_v5"),15,"native_world_v1");Check(!w::Decode(old),"old world envelope rejected cleanly");old=*encoded;const auto magic=old.find("4e43535735");Check(magic!=std::string::npos,"binary magic5 exists");old.replace(magic,10,"4e43535731");Check(!w::Decode(old),"old binary magic cannot enter schema5");}
 auto copy=*decoded;s.companies[0].name="changed";Check(copy.companies[0].name!="changed","decoded DTO owns every name/value");
 auto maximum=Frame(30);for(auto& c:maximum.companies)c.name=std::string(w::MaxNameBytes,'x');const auto large=w::Encode(maximum);Check(large&&w::Decode(*large)==maximum,"maximum30company/name payload roundtrips");
 std::size_t at=large->find("[\"")+2;unsigned chunks=0;while(at<large->size()-2){const auto end=large->find('"',at);Check(end!=std::string::npos&&end-at<=4080,"hex chunk below legacy transport closing-quote bound");++chunks;at=end+1;if(at==large->size()-2)break;Check((*large)[at++]==',',"chunk delimiter");++at;}Check(chunks<=14,"bounded chunk count");
 for(auto n:{0u,31u})Invalid("company count rejects empty/oversized",[&](auto& f){f.companies=Frame(n).companies;});
 Invalid("unknown schema",[](auto& f){++f.schema;});Invalid("missing world",[](auto& f){f.world={};});Invalid("missing session",[](auto& f){f.session={};});Invalid("zero sequence",[](auto& f){f.sequence=0;});Invalid("revision outside exact range",[](auto& f){f.economicRevision=w::MaxExact+1;});
 Invalid("calendar impossible",[](auto& f){f.clock.month=2;f.clock.day=30;});Invalid("native date overflow bound",[](auto& f){f.clock.nativeDate=1e12;});Invalid("clock after native day boundary not exportable",[](auto& f){f.clock.timer=101;});
 Invalid("nonfinite price",[](auto& f){f.companies[0].capitalization=std::numeric_limits<double>::infinity();});Invalid("nonfinite macro",[](auto& f){f.cpiRate=std::numeric_limits<double>::quiet_NaN();});Invalid("negative reportedprice",[](auto& f){f.companies[0].reportedPrice=-1;});
 Invalid("slot cannot reorder into another issuer",[](auto& f){f.companies[0].slot=1;});Invalid("active issuer requires generation",[](auto& f){f.companies[0].generation=0;});Invalid("active issuer requires supply",[](auto& f){f.companies[0].issued=0;});
 Invalid("nonUTF8 native name",[](auto& f){f.companies[0].name=std::string("\xc0\xaf",2);});Invalid("embedded NUL native name",[](auto& f){f.companies[0].name=std::string("x\0y",3);});Invalid("oversize native name",[](auto& f){f.companies[0].name=std::string(w::MaxNameBytes+1,'x');});
 for(const auto cut:{std::size_t(0),std::size_t(1),encoded->size()/2,encoded->size()-1})Check(!w::Decode(encoded->substr(0,cut)),"truncation rejects before native binding");
 Check(!w::Decode(*encoded+" "),"trailing bytes/noncanonical envelope rejected");Check(!w::Decode("{\"kind\":\"native_world_v1\",\"chunks\":[],\"money\":100}"),"unknown/imported private field cannot enter schema");
 auto malformed=*encoded;malformed[malformed.find("[\"")+2]='g';Check(!w::Decode(malformed),"invalid hex byte");malformed=*encoded;malformed.replace(malformed.find("native_world_v5"),15,"call_gostart_now");Check(!w::Decode(malformed),"wire callback names have no schema");
 w::NativeClientWorld empty(nullptr,false);Check(!empty.BindEngineThread(GetCurrentThreadId()),"unattached runtime has no thread binding");Check(!empty.BindGuest({s.world,s.session,1},100001),"unattached runtime cannot claim client control");Check(!empty.GuestBound()&&!empty.SuppressIndependentClock(100001)&&!empty.SuppressIndependentSettlement(100002),"unbound/singleplayer paths not suppressed");
 Check(empty.CheckLocalDayCapacity().code==w::Code::WrongThread,"company capacity guard rejects an unattached native runtime before reading fields");
 Check(!empty.BindConstructedGuest({s.world,s.session,1},100001),"constructor binding rejects an unattached adapter before any engine call");
 Check(empty.ApplyHost({s.world,s.session,1},s).code==w::Code::WrongThread,"apply rejects before any engine call");w::Result status;Check(!empty.ReadHost(1,1,&status)&&status.code==w::Code::WrongThread,"capture rejects before any engine call");
 std::cout<<"PASS "<<checks<<" native client-world codec/binding checks; no engine calls or native writes\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
