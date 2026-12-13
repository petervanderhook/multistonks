#include "native-character-catalog.hpp"
#include <bcrypt.h>
#include <cmath>
#include <cstring>

namespace stonks::characterselection {
namespace {
using namespace YYTK;using namespace Aurie;
void Need(bool value){if(!value)throw 1;}
bool Memory(const void* address,std::size_t size){MEMORY_BASIC_INFORMATION p{};if(!address||!VirtualQuery(address,&p,sizeof(p))||p.State!=MEM_COMMIT||(p.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    const auto at=reinterpret_cast<std::uintptr_t>(address),end=reinterpret_cast<std::uintptr_t>(p.BaseAddress)+p.RegionSize;return at<=end&&size<=end-at;}
bool Name(const char* p,const char* expected){const auto n=std::strlen(expected)+1;return Memory(p,n)&&std::memcmp(p,expected,n)==0;}
bool Numeric(const RValue& value){return value.m_Kind==VALUE_REAL||value.m_Kind==VALUE_INT32||value.m_Kind==VALUE_INT64;}
double Number(const RValue& value){Need(Numeric(value));const auto n=value.ToDouble();Need(std::isfinite(n));return n;}
bool Flag(const RValue& value){if(value.m_Kind==VALUE_BOOL){const auto n=value.ToDouble();Need(n==0||n==1);return n==1;}const auto n=Number(value);Need(n==0||n==1);return n==1;}
RValue Global(YYTKInterface& e,const char* name){Need(e.CallBuiltin("variable_global_exists",{RValue(name)}).ToBoolean());return e.CallBuiltin("variable_global_get",{RValue(name)});}
std::optional<RValue> Member(YYTKInterface& e,const RValue& value,const char* name){if(!e.CallBuiltin("variable_struct_exists",{value,RValue(name)}).ToBoolean())return {};return e.CallBuiltin("variable_struct_get",{value,RValue(name)});}
std::size_t Size(YYTKInterface& e,RValue& array,std::size_t maximum){std::size_t size=0;Need(array.m_Kind==VALUE_ARRAY&&AurieSuccess(e.GetArraySize(array,size))&&size<=maximum);return size;}
RValue Entry(YYTKInterface& e,RValue& array,std::size_t i){RValue* value=nullptr;Need(AurieSuccess(e.GetArrayEntry(array,i,value))&&value);return *value;}
std::string Text(YYTKInterface& e,const RValue& value,std::size_t maximum){Need(value.m_Kind==VALUE_STRING);const auto bytes=Number(e.CallBuiltin("string_byte_length",{value}));
    Need(bytes>=0&&bytes<=static_cast<double>(maximum)&&std::floor(bytes)==bytes);auto s=value.ToString();Need(s.size()==static_cast<std::size_t>(bytes)&&s.find('\0')==s.npos);return s;}
void PinTxt(YYTKInterface& e,bool steam){void* pointer=nullptr;Need(AurieSuccess(e.GetNamedRoutinePointer("gml_Script_txt",&pointer))&&Memory(pointer,sizeof(CScript)));
    const auto* script=static_cast<CScript*>(pointer);Need(Name(script->m_Name,"txt")||Name(script->m_Name,"gml_Script_txt"));Need(Memory(script->m_Functions,sizeof(YYGMLFuncs)));
    Need(Name(script->m_Functions->m_Name,"txt")||Name(script->m_Functions->m_Name,"gml_Script_txt"));
    const auto* expected=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+(steam?0x1966d60:0x19670e0);
    Need(reinterpret_cast<const void*>(script->m_Functions->m_ScriptFunction)==expected);
}
std::string Localized(YYTKInterface& e,CInstance* global,const RValue& key,std::size_t maximum){Need(Numeric(key)||key.m_Kind==VALUE_STRING);
    if(Numeric(key))Number(key);else Text(e,key,MaxIdBytes);RValue result;
    Need(AurieSuccess(e.CallGameScriptEx(result,"gml_Script_txt",global,global,{key,RValue(1.0),RValue(1.0),RValue(1.0)})));return Text(e,result,maximum);}
void Put(std::string& out,std::uint64_t n){for(unsigned i=0;i<8;++i)out+=static_cast<char>((n>>(8*i))&255);}
void Put(std::string& out,std::string_view text){Put(out,text.size());out+=text;}
Digest Fingerprint(const Catalog& catalog,bool steam){std::string bytes="STONKS-NATIVE-PERK-SELECTION-CATALOG-v1";
    bytes.append(reinterpret_cast<const char*>(catalog.world.data()),catalog.world.size());Put(bytes,catalog.configurationRevision);Put(bytes,steam?1:2);
    for(const auto& p:catalog.perks){Put(bytes,p.id);Put(bytes,p.label);Put(bytes,p.description);Put(bytes,p.unlockHint);Put(bytes,p.visible?1:0);Put(bytes,p.unlocked?1:0);
        Put(bytes,p.incompatibleWith.size());for(const auto& id:p.incompatibleWith)Put(bytes,id);}
    Digest result{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(bytes.data()),static_cast<ULONG>(bytes.size()),result.data(),static_cast<ULONG>(result.size()))>=0);return result;
}
}
NativeCatalogResult ReadNativeCharacterCatalog(YYTKInterface& e,const NativeCatalogContext& context)noexcept{
    const char* stage="catalog_thread";try{
        Need(context.engineThread&&context.engineThread==GetCurrentThreadId());
        stage="catalog_context";bool world=false;for(auto byte:context.world)world=world||byte!=0;
        Need(world&&context.configurationRevision&&context.configurationRevision<=MaxRevision);
        stage="catalog_registry_ready";Need(Flag(Global(e,"trait_registry_initialized")));Need(Number(Global(e,"trait_limit"))==3);
        stage="catalog_definitions";auto definitions=Global(e,"trait_definitions");const auto count=Size(e,definitions,NativePerkIds.size());Need(count>0);
        const void* identity=definitions.m_Pointer;Catalog catalog;catalog.world=context.world;catalog.configurationRevision=context.configurationRevision;
        stage="catalog_txt_pin";PinTxt(e,context.steam);CInstance* global=nullptr;Need(AurieSuccess(e.GetGlobalInstance(&global))&&global);
        for(std::size_t i=0;i<count;++i){stage="catalog_definition_struct";auto definition=Entry(e,definitions,i);Need(definition.m_Kind==VALUE_OBJECT&&e.CallBuiltin("is_struct",{definition}).ToBoolean());Perk p;
            stage="catalog_native_id";const auto id=Member(e,definition,"id");Need(id.has_value());p.id=Text(e,*id,MaxIdBytes);Need(KnownNativePerk(p.id));
            stage="catalog_visible";const auto hidden=Member(e,definition,"hidden");p.visible=!hidden||!Flag(*hidden);
            stage="catalog_label";const auto label=Member(e,definition,"label_id");Need(label.has_value());p.label=Localized(e,global,*label,MaxLabelBytes);
            stage="catalog_description";const auto descriptionId=Member(e,definition,"description_id");const auto description=Member(e,definition,"description");
            if(descriptionId&&(Numeric(*descriptionId)||descriptionId->m_Kind==VALUE_STRING))p.description=Localized(e,global,*descriptionId,MaxDescriptionBytes);
            else if(description&&description->m_Kind==VALUE_STRING)p.description=Text(e,*description,MaxDescriptionBytes);
            else if(description&&Numeric(*description))p.description=Localized(e,global,*description,MaxDescriptionBytes);
            // Unknown/callable display metadata remains unavailable DATA. It is
            // never executed just to draw this guest catalog.
            stage="catalog_unlock";const auto condition=Member(e,definition,"unlock_condition");
            p.unlocked=!condition||(condition->m_Kind==VALUE_BOOL&&Flag(*condition));
            const auto hint=Member(e,definition,"unlock_hint");if(hint&&hint->m_Kind==VALUE_STRING)p.unlockHint=Text(e,*hint,MaxUnlockHintBytes);
            stage="catalog_incompatible";auto incompatible=Member(e,definition,"incompatible_with");if(incompatible){const auto n=Size(e,*incompatible,NativePerkIds.size()-1);
                for(std::size_t j=0;j<n;++j)p.incompatibleWith.push_back(Text(e,Entry(e,*incompatible,j),MaxIdBytes));}
            // No real guest factory/effect/asset application is authorized here.
            p.factorySupported=false;catalog.perks.push_back(std::move(p));
        }
        stage="catalog_stability";auto after=Global(e,"trait_definitions");Need(after.m_Kind==VALUE_ARRAY&&after.m_Pointer==identity&&Size(e,after,NativePerkIds.size())==count);
        // This fingerprint binds this readonly selection view. It is NOT effect
        // equivalence or a native factory receipt; factoryAvailable staysfalse.
        catalog.factoryAvailable=false;catalog.fingerprint=Fingerprint(catalog,context.steam);
        stage="catalog_validation";Need(ValidCatalog(catalog));return {NativeCatalogCode::Observed,std::move(catalog),"catalog_observed"};
    }catch(...){return {std::strcmp(stage,"catalog_registry_ready")==0?NativeCatalogCode::NotReady:NativeCatalogCode::Unavailable,{},stage};}
}
}
