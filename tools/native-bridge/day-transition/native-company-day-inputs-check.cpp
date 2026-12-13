#include "native-company-day-inputs.hpp"
#include <bcrypt.h>
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
namespace c=stonks::companyday;namespace w=stonks::clientworld;using namespace YYTK;
namespace {unsigned checks=0;void Check(bool yes,const char* why){++checks;if(!yes)throw std::runtime_error(why);}
w::Snapshot Shared(){w::Snapshot s;s.world[0]=1;s.session[0]=2;s.sequence=3;s.economicRevision=4;s.clock={29222.29,29222.29,99.9,1980,1,2,3,7,0};s.market=1;s.trend=.1;s.cpiRate=.03;s.companies={{0,1,100000,1000000,10,0,"Synthetic",50000}};return s;}
c::Frame Frame(const w::Snapshot& s){c::Frame f;f.world=s.world;f.session=s.session;f.sourceSequence=s.sequence;f.economicRevision=s.economicRevision;f.controller=100001;auto bytes=w::Encode(s);Check(bytes.has_value(),"actual shared codec accepts fixture");Check(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(bytes->data()),static_cast<ULONG>(bytes->size()),f.sharedFingerprint.data(),32)>=0,"shared fingerprint computed");f.allFieldsNumeric=true;for(const auto& co:s.companies){c::Company row;row.slot=co.slot;row.generation=co.generation;for(auto& v:row.fields)v={c::Kind::Real,std::bit_cast<std::uint64_t>(42.0)};f.companies.push_back(row);}return f;}
}
int main(){try{
 const auto s=Shared();auto f=Frame(s);const auto bytes=c::Encode(f);Check(bytes&&c::Decode(*bytes)==f&&c::Matches(f,s,100001),"typed input roundtrip binds actual snapshot");
 for(std::size_t n=0;n<bytes->size();++n)Check(!c::Decode(std::string_view(*bytes).substr(0,n)),"every truncation rejected");Check(!c::Decode(*bytes+"x"),"trailing byte rejected");auto damaged=*bytes;damaged[0]^=1;Check(!c::Decode(damaged),"schema framing rejected");
 for(unsigned variant=0;variant<9;++variant){auto bad=f;if(variant==0)bad.world[0]^=1;if(variant==1)bad.session[0]^=1;if(variant==2)bad.controller++;if(variant==3)bad.sourceSequence++;if(variant==4)bad.economicRevision++;if(variant==5)bad.sharedFingerprint[0]^=1;if(variant==6)bad.companies[0].generation++;if(variant==7)bad.companies.clear();if(variant==8)bad.companies[0].slot=1;Check(!c::Matches(bad,s,100001),"changed provenance or issuer cannot match native source");}
 auto altered=s;altered.market+=1;Check(!c::Matches(f,altered,100001),"whole shared frame is bound, not just calendar");
 auto inactive=s;inactive.companies[0].generation=0;inactive.companies[0].name="";inactive.companies[0].issued=0;inactive.companies[0].capitalization=0;inactive.companies[0].liquidation=1;auto inactiveInputs=Frame(inactive);Check(c::Matches(inactiveInputs,inactive,100001),"valid inactive zero-generation slot stays bound to its actual shared state");
 for(const auto kind:{c::Kind::Missing,c::Kind::Undefined,c::Kind::Unsupported}){auto gap=f;gap.companies[0].fields[0]={kind,0};Check(!c::Encode(gap),"numeric completeness cannot hide a missing or unsupported input");gap.allFieldsNumeric=false;Check(c::Encode(gap)&&c::Decode(*c::Encode(gap))==gap&&c::Matches(gap,s,100001),"explicit partial family preserves unavailable classification");gap.companies[0].fields[0].raw=1;Check(!c::Encode(gap),"unavailable input carries no invented payload");}
 for(double n:{0.0,-0.0,1.0,-1.0,9007199254740991.0,-9007199254740991.0}){const auto copied=c::detail::CopyNumber(VALUE_REAL,std::bit_cast<std::uint64_t>(n));Check(copied.kind==c::Kind::Real&&copied.raw==std::bit_cast<std::uint64_t>(n),"native REAL bits preserved including negative zero");}
 for(double n:{std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN(),9007199254740992.0}){Check(c::detail::CopyNumber(VALUE_REAL,std::bit_cast<std::uint64_t>(n))==c::Scalar{c::Kind::Unsupported,0},"nonfinite or inexact-range REAL not normalized to money");}
 for(std::int32_t n:{INT32_MIN,-1,0,INT32_MAX}){const auto copied=c::detail::CopyNumber(VALUE_INT32,std::bit_cast<std::uint32_t>(n));Check(copied==c::Scalar{c::Kind::Int32,std::bit_cast<std::uint32_t>(n)},"native INT32 signed bits preserved");}
 for(std::int64_t n:{-9007199254740991LL,-1LL,0LL,9007199254740991LL}){Check(c::detail::CopyNumber(VALUE_INT64,std::bit_cast<std::uint64_t>(n))==c::Scalar{c::Kind::Int64,std::bit_cast<std::uint64_t>(n)},"native INT64 exact bits preserved");}
 Check(c::detail::CopyNumber(VALUE_INT64,std::bit_cast<std::uint64_t>(static_cast<std::int64_t>(INT64_MAX)))==c::Scalar{c::Kind::Unsupported,0},"large native INT64 never coerced through double");Check(c::detail::CopyNumber(VALUE_BOOL,std::bit_cast<std::uint64_t>(1.0))==c::Scalar{c::Kind::Unsupported,0},"bool is not numeric market data");Check(c::detail::CopyNumber(VALUE_UNDEFINED,0)==c::Scalar{c::Kind::Undefined,0},"undefined remains explicit");
 for(const auto raw:{0ull,0x8000000000000000ull,0xffffffffffffffffull}){c::Scalar v{c::Kind::Int32,raw};Check(c::detail::ValidScalar(v)==(raw==0),"INT32 upper bits must be canonical zero");}
 auto many=s;for(unsigned i=1;i<w::MaxCompanies;++i){auto co=s.companies[0];co.slot=i;co.generation=i+1;many.companies.push_back(co);}auto all=Frame(many);Check(c::Matches(all,many,100001)&&c::Encode(all)->size()<=c::MaxEncodedBytes,"actual maximum company count bounded");all.companies.push_back(all.companies[0]);Check(!c::Encode(all),"extra company rejected");
 Check(c::NativeNames().size()==6,"only six fixed market inputs exported");std::cout<<"PASS "<<checks<<" company-day typed codec/provenance/kind checks; no native game calls\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
