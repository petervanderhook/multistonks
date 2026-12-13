#include "character-selection.hpp"
#include <algorithm>

namespace stonks::characterselection {
namespace {
constexpr std::string_view Prefix="STONKS-CHARACTER-SELECTION-v1",BirthdayPrefix="STONKS-CHARACTER-SELECTION-v2";
template<std::size_t N>bool Nonzero(const std::array<unsigned char,N>& value)noexcept{
    for(auto byte:value)if(byte)return true;return false;
}
bool Text(std::string_view text,std::size_t maximum,bool empty,bool multiline)noexcept{
    if(text.size()>maximum||(!empty&&text.empty()))return false;
    for(std::size_t i=0;i<text.size();){auto first=static_cast<unsigned char>(text[i++]);
        if(first<0x80){if(first==0||first==0x7f||(first<32&&(!multiline||(first!=9&&first!=10&&first!=13))))return false;continue;}
        unsigned tail=0;std::uint32_t point=0,minimum=0;
        if(first>=0xc2&&first<=0xdf){tail=1;point=first&31;minimum=0x80;}
        else if(first>=0xe0&&first<=0xef){tail=2;point=first&15;minimum=0x800;}
        else if(first>=0xf0&&first<=0xf4){tail=3;point=first&7;minimum=0x10000;}else return false;
        if(tail>text.size()-i)return false;
        while(tail--){const auto byte=static_cast<unsigned char>(text[i++]);if((byte&0xc0)!=0x80)return false;point=(point<<6)|(byte&63);}
        if(point<minimum||point>0x10ffff||(point>=0xd800&&point<=0xdfff)||(!multiline&&(point==0x85||point==0x2028||point==0x2029)))return false;
    }return true;
}
bool Name(std::string_view name)noexcept{return Text(name,MaxNameBytes,false,false)&&name.front()!=' '&&name.back()!=' ';}
const Perk* Find(const Catalog& catalog,std::string_view id)noexcept{
    const auto p=std::find_if(catalog.perks.begin(),catalog.perks.end(),[&](const Perk& perk){return perk.id==id;});return p==catalog.perks.end()?nullptr:&*p;
}
bool Conflicts(const Perk& perk,std::string_view id)noexcept{
    return std::find(perk.incompatibleWith.begin(),perk.incompatibleWith.end(),id)!=perk.incompatibleWith.end();
}
void Put(std::string& out,std::uint64_t value,unsigned bytes){for(unsigned i=0;i<bytes;++i)out+=static_cast<char>((value>>(8*i))&255);}
std::string Encode(const StoredSelection& value){
    std::string bytes(value.selection.birthday?BirthdayPrefix:Prefix);bytes.append(reinterpret_cast<const char*>(value.world.data()),value.world.size());Put(bytes,value.configurationRevision,8);
    bytes.append(reinterpret_cast<const char*>(value.catalogFingerprint.data()),value.catalogFingerprint.size());
    Put(bytes,value.selection.name.size(),2);bytes+=value.selection.name;Put(bytes,value.selection.selectedPerks.size(),1);
    for(const auto& id:value.selection.selectedPerks){Put(bytes,id.size(),1);bytes+=id;}
    if(value.selection.birthday){Put(bytes,value.selection.birthday->month,1);Put(bytes,value.selection.birthday->day,1);}return bytes;
}
bool StoredValid(const StoredSelection& value)noexcept{
    if(!Nonzero(value.world)||!Nonzero(value.catalogFingerprint)||!value.configurationRevision||value.configurationRevision>MaxRevision||!Name(value.selection.name)
        ||value.selection.selectedPerks.size()<MinSelected||value.selection.selectedPerks.size()>MaxSelected
        ||(value.selection.birthday&&!ValidBirthday(*value.selection.birthday)))return false;
    for(std::size_t i=0;i<value.selection.selectedPerks.size();++i){const auto& id=value.selection.selectedPerks[i];
        if(!KnownNativePerk(id)||(i&&value.selection.selectedPerks[i-1]>=id))return false;}
    return true;
}
}
bool ValidBirthday(Birthday birthday)noexcept{
    // Exact native creation UI: get_last_day_mounth(month), then its explicit
    // February29 override. A recurring birthday has no selected birthyear.
    constexpr unsigned last[]{31,29,31,30,31,30,31,31,30,31,30,31};
    return birthday.month>=1&&birthday.month<=12&&birthday.day>=1&&birthday.day<=last[birthday.month-1];
}
bool KnownNativePerk(std::string_view id)noexcept{return id.size()<=MaxIdBytes&&std::find(NativePerkIds.begin(),NativePerkIds.end(),id)!=NativePerkIds.end();}
bool ValidCatalog(const Catalog& catalog)noexcept{
    if(!Nonzero(catalog.world)||!catalog.configurationRevision||catalog.configurationRevision>MaxRevision||!Nonzero(catalog.fingerprint)
        ||catalog.minSelected!=MinSelected||catalog.maxSelected!=MaxSelected||catalog.perks.empty()||catalog.perks.size()>NativePerkIds.size())return false;
    for(std::size_t i=0;i<catalog.perks.size();++i){const auto& p=catalog.perks[i];
        if(!KnownNativePerk(p.id)||!Text(p.label,MaxLabelBytes,!p.visible,false)||!Text(p.description,MaxDescriptionBytes,true,true)
            ||!Text(p.unlockHint,MaxUnlockHintBytes,true,true)||p.incompatibleWith.size()>=NativePerkIds.size())return false;
        for(std::size_t j=0;j<i;++j)if(catalog.perks[j].id==p.id)return false;
        for(std::size_t j=0;j<p.incompatibleWith.size();++j){const auto& id=p.incompatibleWith[j];
            if(!KnownNativePerk(id)||id==p.id)return false;for(std::size_t k=0;k<j;++k)if(p.incompatibleWith[k]==id)return false;}
    }return true;
}
Code Validate(const Catalog& catalog,const Selection& selection)noexcept{
    if(!ValidCatalog(catalog))return Code::InvalidCatalog;if(!Name(selection.name))return Code::InvalidName;
    if(selection.birthday&&!ValidBirthday(*selection.birthday))return Code::InvalidBirthday;
    if(selection.selectedPerks.size()<MinSelected||selection.selectedPerks.size()>MaxSelected)return Code::InvalidCount;
    for(std::size_t i=0;i<selection.selectedPerks.size();++i){const auto& id=selection.selectedPerks[i];
        for(std::size_t j=0;j<i;++j)if(selection.selectedPerks[j]==id)return Code::DuplicatePerk;
        const auto* p=Find(catalog,id);if(!p||!KnownNativePerk(id))return Code::UnknownPerk;if(!p->visible)return Code::HiddenPerk;if(!p->unlocked)return Code::LockedPerk;
        for(std::size_t j=0;j<i;++j){const auto* other=Find(catalog,selection.selectedPerks[j]);
            if(!other||Conflicts(*p,other->id)||Conflicts(*other,p->id))return Code::IncompatiblePerks;}
    }return Code::Validated;
}
Code CreationAllowed(const Catalog& catalog,const Selection& selection)noexcept{
    const auto valid=Validate(catalog,selection);if(valid!=Code::Validated)return valid;if(!catalog.factoryAvailable)return Code::FactoryUnavailable;
    for(const auto& id:selection.selectedPerks){const auto* p=Find(catalog,id);if(!p||!p->factorySupported)return Code::UnsupportedPerk;}
    return selection.birthday?Code::Validated:Code::MissingBirthday;
}
std::optional<std::string> CanonicalSelection(const Catalog& catalog,const Selection& selection,Code* failure)noexcept{try{
    const auto code=Validate(catalog,selection);if(failure)*failure=code;if(code!=Code::Validated)return {};
    StoredSelection stored{catalog.world,catalog.configurationRevision,catalog.fingerprint,selection};
    std::sort(stored.selection.selectedPerks.begin(),stored.selection.selectedPerks.end());if(!StoredValid(stored)){if(failure)*failure=Code::InvalidCanonical;return {};}
    auto bytes=Encode(stored);if(bytes.size()>MaxCanonicalBytes){if(failure)*failure=Code::InvalidCanonical;return {};}return bytes;
}catch(...){if(failure)*failure=Code::InvalidCanonical;return {};}}
std::optional<StoredSelection> DecodeCanonical(std::string_view bytes)noexcept{try{
    const bool birthday=bytes.starts_with(BirthdayPrefix);
    if(bytes.size()>MaxCanonicalBytes||(!birthday&&!bytes.starts_with(Prefix))||bytes.size()<Prefix.size()+16+8+32+2+1+1+(birthday?2:0))return {};
    std::size_t at=Prefix.size();auto take=[&](unsigned width){if(width>bytes.size()-at)throw 1;std::uint64_t value=0;
        for(unsigned i=0;i<width;++i)value|=static_cast<std::uint64_t>(static_cast<unsigned char>(bytes[at++]))<<(8*i);return value;};
    auto text=[&](std::size_t count){if(count>bytes.size()-at)throw 1;std::string value(bytes.substr(at,count));at+=count;return value;};
    StoredSelection stored;for(auto& byte:stored.world)byte=static_cast<unsigned char>(take(1));stored.configurationRevision=take(8);
    for(auto& byte:stored.catalogFingerprint)byte=static_cast<unsigned char>(take(1));const auto nameSize=take(2);if(!nameSize||nameSize>MaxNameBytes)return {};
    stored.selection.name=text(static_cast<std::size_t>(nameSize));const auto count=take(1);if(count<MinSelected||count>MaxSelected)return {};
    for(std::uint64_t i=0;i<count;++i){const auto size=take(1);if(!size||size>MaxIdBytes)return {};stored.selection.selectedPerks.push_back(text(static_cast<std::size_t>(size)));}
    if(birthday){const auto month=take(1),day=take(1);stored.selection.birthday=Birthday{static_cast<unsigned>(month),static_cast<unsigned>(day)};}
    if(at!=bytes.size()||!StoredValid(stored)||Encode(stored)!=bytes)return {};return stored;
}catch(...){return {};}}
const char* CodeName(Code code)noexcept{switch(code){
#define C(x) case Code::x:return #x;
C(Validated) C(InvalidCatalog) C(InvalidName) C(InvalidCount) C(DuplicatePerk) C(UnknownPerk) C(HiddenPerk) C(LockedPerk)
C(IncompatiblePerks) C(FactoryUnavailable) C(UnsupportedPerk) C(InvalidCanonical) C(InvalidBirthday) C(MissingBirthday)
#undef C
}return "InvalidCanonical";}
}
