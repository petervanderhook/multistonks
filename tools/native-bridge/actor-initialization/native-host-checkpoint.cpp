#include "native-host-checkpoint.hpp"
#include "../gameplay/native-client-world.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <charconv>

namespace stonks::hostcheckpoint {
namespace {
template<class T>bool Nonzero(const T& a){return std::any_of(a.begin(),a.end(),[](auto b){return b!=0;});}
void U(std::string& out,std::uint64_t n){for(unsigned i=0;i<8;++i)out+=static_cast<char>(n>>(8*i));}
bool Slot(const std::string& s){if(!s.starts_with("saveslot_"))return false;const auto text=std::string_view(s).substr(9);unsigned n=16;const auto r=std::from_chars(text.data(),text.data()+text.size(),n);return r.ec==std::errc{}&&r.ptr==text.data()+text.size()&&n<16&&text==std::to_string(n);}
}
bool Valid(const Source& s)noexcept{try{
    if(!Nonzero(s.world)||!Nonzero(s.session)||!Nonzero(s.host)||!Nonzero(s.openingReceipt)||!Nonzero(s.openingFingerprint)
        ||!s.creationEpoch||s.creationEpoch>hostopening::MaxExactId||!s.configurationRevision||s.configurationRevision>hostopening::MaxExactId
        ||s.custodyRevision>hostopening::MaxExactId||s.marketRevision>hostopening::MaxExactId||(s.receiptRevision&&*s.receiptRevision>hostopening::MaxExactId)||s.controller<0||s.controller>INT32_MAX
        ||!checkpoint::NativePins(s.edition)||!Slot(s.slot))return false;
    const auto world=clientworld::Decode(s.worldState);
    return world&&world->world==s.world&&world->session==s.session&&world->economicRevision==s.custodyRevision;
}catch(...){return false;}}
bool SameOwner(const Source& a,const Source& b)noexcept{
    return a.world==b.world&&a.session==b.session&&a.host==b.host&&a.openingReceipt==b.openingReceipt
        &&a.openingFingerprint==b.openingFingerprint&&a.creationEpoch==b.creationEpoch&&a.configurationRevision==b.configurationRevision
        &&a.controller==b.controller&&a.edition==b.edition&&a.slot==b.slot;
}
std::optional<hostopening::Digest> Fingerprint(const Source& s)noexcept{try{
    if(!Valid(s))return {};std::string bytes=s.receiptRevision?"NCHSAV2":"NCHSAV1";const auto key=[&](const auto& v){bytes.append(reinterpret_cast<const char*>(v.data()),v.size());};
    key(s.world);key(s.session);key(s.host);key(s.openingReceipt);key(s.openingFingerprint);
    for(const auto n:{s.creationEpoch,s.configurationRevision,s.custodyRevision,s.marketRevision,static_cast<std::uint64_t>(s.controller),static_cast<std::uint64_t>(s.edition)})U(bytes,n);
    if(s.receiptRevision)U(bytes,*s.receiptRevision);
    U(bytes,s.slot.size());bytes+=s.slot;U(bytes,s.worldState.size());bytes+=s.worldState;
    hostopening::Digest hash{};if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(bytes.data()),static_cast<ULONG>(bytes.size()),hash.data(),static_cast<ULONG>(hash.size()))<0)return {};return hash;
}catch(...){return {};}}
std::optional<clientcheckpoint::Context> WitnessOwner(const Source& s,std::uint64_t serial)noexcept{try{
    const auto fingerprint=Fingerprint(s);if(!fingerprint||!serial||serial>hostopening::MaxExactId)return {};
    clientcheckpoint::Context c;c.world=s.world;c.session=s.session;c.player=s.host;c.host=s.host;c.controller=s.controller;c.slot=s.slot;c.edition=s.edition;
    c.creationEpoch=s.creationEpoch;c.configurationRevision=s.configurationRevision;c.frontierOrdinal=serial;c.frontierFingerprint=*fingerprint;return c;
}catch(...){return {};}}
}

namespace stonks::clientcheckpoint {
Observer::Observer(const hostcheckpoint::Source& source,std::uint64_t serial):Observer(hostcheckpoint::WitnessOwner(source,serial).value_or(Context{})){}
NativeClientCheckpointWitness::NativeClientCheckpointWitness(std::uint32_t thread,savewitness::NativeSaveWitness& witness,const hostcheckpoint::Source& source,std::uint64_t serial)
 :hostOnly_(true),thread_(thread),source_(witness),trusted_(hostcheckpoint::WitnessOwner(source,serial).value_or(Context{})){}

Code NativeClientCheckpointWitness::ArmHost(const hostcheckpoint::Submission& s)noexcept{
 if(!hostOnly_)return Fail(Code::InvalidInput);const auto owner=hostcheckpoint::WitnessOwner(s.source,s.captureSerial);if(!owner||*owner!=trusted_)return Fail(Code::InvalidInput);
 return ArmTyped(Submission{*owner,s.ticket,s.worldJobId,s.pendingRow,s.privateReadback});
}
}
