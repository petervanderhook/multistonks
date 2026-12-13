#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include "actor-state.hpp"
#include <algorithm>
#include <map>
#include <set>
#include <stdexcept>

namespace stonks::actorstate {
namespace {
using hostopening::Value;
struct BadCapture {};
struct BadRows {};
template<std::size_t N>bool Nonzero(const std::array<unsigned char,N>& k){return std::any_of(k.begin(),k.end(),[](auto c){return c!=0;});}
Digest Hash(std::string_view bytes){
    BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;Digest result{};
    auto check=[](NTSTATUS s){if(s<0)throw std::runtime_error("Asset provenance fingerprint unavailable");};
    try{check(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0));check(BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0));
        check(BCryptHashData(hash,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),0));
        check(BCryptFinishHash(hash,result.data(),static_cast<ULONG>(result.size()),0));
    }catch(...){if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);throw;}
    BCryptDestroyHash(hash);BCryptCloseAlgorithmProvider(alg,0);return result;
}
template<std::size_t N>std::string Hex(const std::array<unsigned char,N>& id){
    constexpr char digits[]="0123456789abcdef";std::string s;s.reserve(N*2);for(auto c:id){s+=digits[c>>4];s+=digits[c&15];}return s;
}
template<std::size_t N>std::array<unsigned char,N> Unhex(const std::string& text){
    if(text.size()!=N*2)throw BadCapture{};std::array<unsigned char,N> out{};
    auto nibble=[](char c)->unsigned{if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;throw BadCapture{};};
    for(std::size_t i=0;i<N;++i)out[i]=static_cast<unsigned char>((nibble(text[2*i])<<4)|nibble(text[2*i+1]));return out;
}
const Value& Field(const Value::Object& object,const char* name){
    const Value* result=nullptr;for(const auto& [key,value]:object)if(key==name){if(result)throw BadCapture{};result=&value;}
    if(!result)throw BadCapture{};return *result;
}
template<class T>const T& As(const Value& value){auto p=std::get_if<T>(&value.data);if(!p)throw BadCapture{};return *p;}
std::vector<std::string_view> Split(const std::string& row){
    if(row.empty()||row.size()>hostopening::MaxStringBytes)throw BadRows{};
    std::vector<std::string_view> fields;std::size_t start=0;
    for(;;){auto end=row.find('_',start);if(fields.size()>=64)throw BadRows{};
        fields.emplace_back(row.data()+start,(end==std::string::npos?row.size():end)-start);
        if(end==std::string::npos)break;start=end+1;}
    return fields;
}
std::array<std::string,3> HouseWitness(const std::string& row){
    const auto fields=Split(row);if(fields.size()<4)throw BadRows{};std::array<std::string,3> key{};
    for(unsigned i=0;i<3;++i){if(fields[i+1].empty())throw BadRows{};key[i]=fields[i+1];}return key;
}
void CarRow(const std::string& row){const auto fields=Split(row);
    // Native checkcar consumes fields0..12. Accept the generator's optional
    // trailing separator, retaining exact source bytes for immutable retries.
    if(fields.size()!=13&&(fields.size()!=14||!fields.back().empty()))throw BadRows{};
}
struct Source {const hostopening::Record* record;std::vector<std::string> cars,houses;};
Source ReadSource(const hostopening::Record& record,const Key& owner){
    if(record.phase!=hostopening::Phase::PreparedRawCapture||!Nonzero(record.receiptId)||!Nonzero(record.fingerprint))throw BadCapture{};
    if(!Nonzero(owner)||owner!=record.opening.provenance.host)throw BadCapture{};
    auto encoded=hostopening::Encode(record.opening);
    if(encoded.code!=hostopening::CodecCode::Accepted||Hash(encoded.bytes)!=record.fingerprint)throw BadCapture{};
    Source source{&record,{},{}};const auto& globals=As<Value::Object>(Field(record.opening.fields,"globals"));
    const auto copy=[&](const char* name,std::vector<std::string>& rows){const auto& values=As<Value::Array>(Field(globals,name));
        if(values.size()>hostopening::MaxContainerItems)throw BadRows{};
        for(const auto& value:values)rows.push_back(As<std::string>(value));};
    copy("cars",source.cars);copy("houses",source.houses);
    for(const auto& row:source.cars)CarRow(row);
    std::set<std::array<std::string,3>> houses;
    for(const auto& row:source.houses)if(!houses.insert(HouseWitness(row)).second)throw BadRows{};
    return source;
}
Key NewId(std::set<Key>& assigned){
    for(unsigned attempt=0;attempt<16;++attempt){Key id{};if(BCryptGenRandom(nullptr,id.data(),static_cast<ULONG>(id.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)throw std::runtime_error("Asset identity unavailable");
        if(Nonzero(id)&&assigned.insert(id).second)return id;}
    throw std::runtime_error("Asset identity collision");
}
hostopening::Opening Manifest(const Source& source){
    hostopening::Opening opening;opening.provenance=source.record->opening.provenance;std::set<Key> assigned;
    auto bindings=[&](const std::vector<std::string>& rows,bool house){Value::Array result;
        for(std::size_t i=0;i<rows.size();++i){Value::Object object{{"assetId",Value{Hex(NewId(assigned))}},
            {"openingOrdinal",Value{static_cast<std::int32_t>(i)}},{"rawRow",Value{rows[i]}}};
            if(house){Value::Array witness;for(auto& token:HouseWitness(rows[i]))witness.push_back(Value{std::move(token)});object.emplace_back("houseCompositeWitness",Value{std::move(witness)});}
            result.push_back(Value{std::move(object)});
        }return Value{std::move(result)};};
    opening.fields={{"assetIdentitySchema",Value{static_cast<std::int32_t>(AssetIdentitySchema)}},
        {"sourceOpeningReceipt",Value{Hex(source.record->receiptId)}},
        {"sourceOpeningFingerprint",Value{Hex(source.record->fingerprint)}},
        {"cars",bindings(source.cars,false)},{"houses",bindings(source.houses,true)}};return opening;
}
PreparedAssets ReadManifest(const hostopening::Record& stored){
    if(stored.phase!=hostopening::Phase::PreparedRawCapture||stored.opening.fields.size()!=5)throw BadCapture{};
    const auto& fields=stored.opening.fields;
    if(As<std::int32_t>(Field(fields,"assetIdentitySchema"))!=AssetIdentitySchema)throw BadCapture{};
    PreparedAssets result;result.provenance=stored.opening.provenance;result.owner=result.provenance.host;result.bindingReceipt=stored.receiptId;result.bindingFingerprint=stored.fingerprint;
    result.sourceOpeningReceipt=Unhex<16>(As<std::string>(Field(fields,"sourceOpeningReceipt")));
    result.sourceOpeningFingerprint=Unhex<32>(As<std::string>(Field(fields,"sourceOpeningFingerprint")));
    if(!Nonzero(result.sourceOpeningReceipt)||!Nonzero(result.sourceOpeningFingerprint))throw BadCapture{};
    std::set<Key> assigned;std::set<std::array<std::string,3>> houses;
    auto read=[&](const char* name,bool house,std::vector<NativeAssetBinding>& output){const auto& array=As<Value::Array>(Field(fields,name));
        if(array.size()>hostopening::MaxContainerItems)throw BadCapture{};
        for(std::size_t ordinal=0;ordinal<array.size();++ordinal){const auto& object=As<Value::Object>(array[ordinal]);
            if(object.size()!=(house?4u:3u)||As<std::int32_t>(Field(object,"openingOrdinal"))!=static_cast<std::int32_t>(ordinal))throw BadCapture{};
            NativeAssetBinding binding;binding.assetId=Unhex<16>(As<std::string>(Field(object,"assetId")));binding.kind=house?AssetKind::House:AssetKind::Car;
            binding.openingOrdinal=static_cast<unsigned>(ordinal);binding.rawRow=As<std::string>(Field(object,"rawRow"));
            if(!Nonzero(binding.assetId)||!assigned.insert(binding.assetId).second)throw BadCapture{};
            if(house){binding.houseCompositeWitness=HouseWitness(binding.rawRow);if(!houses.insert(*binding.houseCompositeWitness).second)throw BadCapture{};
                const auto& tuple=As<Value::Array>(Field(object,"houseCompositeWitness"));if(tuple.size()!=3)throw BadCapture{};
                for(unsigned i=0;i<3;++i)if(As<std::string>(tuple[i])!=(*binding.houseCompositeWitness)[i])throw BadCapture{};}
            else CarRow(binding.rawRow);output.push_back(std::move(binding));
        }};
    read("cars",false,result.cars);read("houses",true,result.houses);return result;
}
bool SameSource(const PreparedAssets& previous,const Source& source){
    if(previous.provenance!=source.record->opening.provenance||previous.sourceOpeningReceipt!=source.record->receiptId
        ||previous.sourceOpeningFingerprint!=source.record->fingerprint||previous.cars.size()!=source.cars.size()||previous.houses.size()!=source.houses.size())return false;
    for(std::size_t i=0;i<source.cars.size();++i)if(previous.cars[i].rawRow!=source.cars[i])return false;
    for(std::size_t i=0;i<source.houses.size();++i)if(previous.houses[i].rawRow!=source.houses[i])return false;return true;
}
Code Map(hostopening::StoreCode code){using C=hostopening::StoreCode;
    switch(code){case C::Committed:return Code::Committed;case C::Duplicate:return Code::Duplicate;case C::Missing:return Code::Missing;
    case C::Conflict:return Code::Conflict;case C::InvalidInput:return Code::Capacity;case C::Capacity:return Code::Capacity;case C::Busy:return Code::Busy;default:return Code::StorageFailure;}}
}
struct AssetIdentityStore::Impl {
    std::filesystem::path root;
    std::map<std::string,std::unique_ptr<hostopening::Store>> stores;
    explicit Impl(const std::filesystem::path& path):root(path){if(root.empty()||!root.is_absolute())throw std::runtime_error("Actor identity root must be absolute");}
    hostopening::Store& Open(const Key& world,const Key& owner,std::uint64_t epoch){
        if(!Nonzero(world)||!Nonzero(owner)||!epoch||epoch>hostopening::MaxExactId)throw BadCapture{};
        const auto scope=Hex(world)+"-"+Hex(owner)+"-"+std::to_string(epoch);
        auto found=stores.find(scope);if(found!=stores.end())return *found->second;
        if(stores.size()>=1000)throw std::runtime_error("Actor identity scope capacity exceeded");
        auto store=std::make_unique<hostopening::Store>(root/L"actor-asset-identities-v1"/scope);
        auto& result=*store;stores.emplace(scope,std::move(store));return result;
    }
};
AssetIdentityStore::AssetIdentityStore(const std::filesystem::path& root):impl_(std::make_unique<Impl>(root)){}
AssetIdentityStore::~AssetIdentityStore()=default;
Result AssetIdentityStore::Prepare(const hostopening::Record& record,const Key& owner){
    try{
        const auto source=ReadSource(record,owner);auto& store=impl_->Open(record.opening.provenance.world,owner,record.opening.provenance.creationEpoch);
        auto old=store.LookupWorld(record.opening.provenance.world);
        if(old.code==hostopening::StoreCode::Committed&&old.record){auto assets=ReadManifest(*old.record);return {SameSource(assets,source)?Code::Duplicate:Code::Conflict,std::move(assets)};}
        if(old.code!=hostopening::StoreCode::Missing)return {Map(old.code),{}};
        auto candidate=store.Prepare(Manifest(source));
        if(candidate.record){auto assets=ReadManifest(*candidate.record);
            // Racing identical calls can generate different candidate UUIDs.
            // The underlying transaction picks one immutable manifest; compare
            // its source proof and return the winner, never replace its IDs.
            if(!SameSource(assets,source))return {Code::Conflict,std::move(assets)};
            return {candidate.code==hostopening::StoreCode::Committed?Code::Committed:Code::Duplicate,std::move(assets)};}
        return {Map(candidate.code),{}};
    }catch(const BadRows&){return {Code::UnsupportedNativeRows,{}};}catch(const BadCapture&){return {Code::InvalidCapture,{}};}catch(...){return {Code::StorageFailure,{}};}
}
Result AssetIdentityStore::Lookup(const Key& world,const Key& owner,std::uint64_t epoch){
    try{auto stored=impl_->Open(world,owner,epoch).LookupWorld(world);if(!stored.record)return {Map(stored.code),{}};
        auto assets=ReadManifest(*stored.record);
        if(assets.provenance.world!=world||assets.owner!=owner||assets.provenance.creationEpoch!=epoch)return {Code::StorageFailure,{}};
        return {Map(stored.code),std::move(assets)};
    }catch(const BadCapture&){return {Code::InvalidCapture,{}};}catch(...){return {Code::StorageFailure,{}};}
}
const char* CodeName(Code code)noexcept{switch(code){case Code::Committed:return "Committed";case Code::Duplicate:return "Duplicate";case Code::Missing:return "Missing";case Code::Conflict:return "Conflict";case Code::InvalidCapture:return "InvalidCapture";case Code::UnsupportedNativeRows:return "UnsupportedNativeRows";case Code::Capacity:return "Capacity";case Code::Busy:return "Busy";default:return "StorageFailure";}}
}
