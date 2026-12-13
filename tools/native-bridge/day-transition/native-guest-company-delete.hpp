#pragma once
#include <cmath>
#include <cstdint>
#include <array>

namespace stonks::guestcompany {
enum class Decision {Forward,Suppress,Fault};
enum class Operation:unsigned {Delete=0,Bankruptcy=1,Merger=2,Split=3};
struct FaultDetails {
 bool knownCaller=false,sameOther=false,owner=false,arguments=false;
 int count=0,firstKind=-1;
 std::uint64_t callerOffset=0;
 Operation operation=Operation::Delete;
};
namespace detail {
struct Boundary {
 const char* name;const char* shortName;unsigned entry,size;const char* hash;
 std::array<unsigned,2> calls;
};
inline constexpr Boundary Pin(bool steam,Operation op)noexcept{
 if(op==Operation::Split)return steam
  ?Boundary{"gml_Script_split_company","split_company",0x18ae510,0x57ed,"eaf49487f8263ff308af1b4e4e01df55170a28ba018cd38abcd3bd2c5d1cbc6f",{0x1c92b48,0x1c93e3c}}
  :Boundary{"gml_Script_split_company","split_company",0x187c780,0x57ed,"9ab33ae560581e9d12739cd1b8845514b895950b5cca5a3693843f56e5d33b8b",{0x1c5f9bf,0x1c60cb3}};
 if(op==Operation::Merger)return steam
  ?Boundary{"gml_Script_company_merge","company_merge",0x521ce0,0x2ea5,"c2b950120851e7bd8ebcd50340106e600c4b52d5bc38f78a9f41e9ebebb76843",{0x5a68d4,0}}
  :Boundary{"gml_Script_company_merge","company_merge",0x51f770,0x2ea5,"1c6c453c4c4db62a3c2000d2738d4f1b18028e1ec090d4ab50777d8806a6a182",{0x5a33b4,0}};
 if(op==Operation::Bankruptcy)return steam
  ?Boundary{"gml_Script_company_banrupt","company_banrupt",0x5a59d0,0x2a60,"959f19b67e7b1f649daa8785bbeacfda623ee570624ab03fbbf8916d66d7350e",{0x5a573a,0}}
  :Boundary{"gml_Script_company_banrupt","company_banrupt",0x5a24b0,0x2a60,"7e5c419aa0b9cc6c3e316059a6961b939eeb7075c5f90d1cba1f5b6b38488c70",{0x5a221a,0}};
 return steam
  ?Boundary{"gml_Script_delete_company","delete_company",0x5a20e0,0x1ca6,"07663dc784c979c97fed95dd117233a34d22353ef8a3ba122b4a84cdbecc698e",{0x1ce0ab5,0x1de0666}}
  :Boundary{"gml_Script_delete_company","delete_company",0x59ebc0,0x1ca6,"d1e1f4de47f68f2e6eed1cfbe5fa3cc41c13e9fe1c67e1122508c2ddd2a28e81",{0x1cada52,0x1dadc23}};
}
inline bool KnownCaller(bool steam,Operation op,std::uint64_t returnRva)noexcept{
 for(const auto call:Pin(steam,op).calls)if(call&&returnRva==static_cast<std::uint64_t>(call)+5)return true;
 return false;
}
inline constexpr Boundary BankruptcyCaller(bool steam)noexcept{
 return steam?Boundary{"gml_Script_company_banrupt_or_not","company_banrupt_or_not",0x5a5560,0x23e,"1f3b470ca2dec316e8830f5ee65528f3f60bcef5be5fd7f7062133e42ede30ee",{0,0}}
  :Boundary{"gml_Script_company_banrupt_or_not","company_banrupt_or_not",0x5a2040,0x23e,"0e48c31a29afc339161c81f7352b1cc89171af1da396349d99a996612532c79e",{0,0}};
}
inline Decision Decide(bool thread,bool guestDay,bool caller,bool owner,bool arguments)noexcept{
 if(!thread||!guestDay)return Decision::Forward;
 return caller&&owner&&arguments?Decision::Suppress:Decision::Fault;
}
inline bool Slot(int count,double slot)noexcept{
 return count==5&&std::isfinite(slot)&&slot>=0&&slot<30&&std::floor(slot)==slot;
}
inline bool ReverseSplit(int count,double slot,double mode,double factor)noexcept{
 return count==4&&mode==1&&std::isfinite(slot)&&slot>=0&&slot<30&&std::floor(slot)==slot
     &&factor>=2&&factor<=100&&std::floor(factor)==factor;
}
inline bool BankruptcyDefault(int count,bool undefined)noexcept{
 // The pinned automatic caller passes one literal undefined option, not an
 // issuer index. company_banrupt obtains that index from global bankrupt_dali.
 return count==1&&undefined;
}
inline bool MergerSlots(int count,double acquirer,double target)noexcept{
 return count==3&&Slot(5,acquirer)&&Slot(5,target)&&acquirer!=target;
}
inline constexpr std::uint64_t MergerDeleteReturn(bool steam)noexcept{return steam?0x524606ULL:0x522096ULL;}
}
}
#ifndef STONKS_COMPANY_DELETE_DATA_ONLY
#include <YYToolkit/YYTK_Shared.hpp>
#include <functional>
#include <memory>
namespace stonks::guestcompany {
// Host deletion/disposition delivery is a separate seam. This guard prevents
// a guest's speculative daily RNG from deleting a canonical shared company.
// Both guards must install: company_banrupt changes shared fields and may run
// a merger BEFORE delete_company. Suppress that complete speculative branch
// at entry; admitting its nested deletion would retain partial merger effects.
// No peer can supply a script, pointer, slot, lease or callback.
class NativeGuestCompanyDelete {
public:
 struct Callbacks {
  std::function<bool()> guestDay;
  std::function<bool(YYTK::CInstance*)> owner;
  std::function<void()> fault;
  std::function<void(const FaultDetails&)> faultDetails;
  std::function<void(unsigned)> suppressed;
  std::function<void()> bankruptcySuppressed;
  // A local automatic consolidation may round several private lots up.
  std::function<bool(YYTK::CInstance*,unsigned,unsigned)> deferReverseSplit;
  // Local HOST observer only; first call copies DATA before the original,
  // second follows its normal return. Never a peer-selected routine/callback.
  // A true first result requests the paired normal-return notification.
  std::function<bool(YYTK::CInstance*,YYTK::CInstance*,int,YYTK::RValue**,std::uint64_t,bool)> hostDelete;
  // Observe the enclosing merger as well: deletion alone has already lost
  // the acquirer and exchange inputs. No financial outcome is implied.
  std::function<bool(YYTK::CInstance*,YYTK::CInstance*,int,YYTK::RValue**,std::uint64_t,bool,const YYTK::RValue*)> hostMerge;
 };
 NativeGuestCompanyDelete(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,Callbacks);
 ~NativeGuestCompanyDelete();
 bool Install(DWORD)noexcept;
 bool Installed()const noexcept;
 bool CanShutdown()const noexcept;
 static YYTK::RValue& Delete(YYTK::CInstance*,YYTK::CInstance*,YYTK::RValue&,int,YYTK::RValue**,void*);
 static YYTK::RValue& Bankruptcy(YYTK::CInstance*,YYTK::CInstance*,YYTK::RValue&,int,YYTK::RValue**,void*);
 static YYTK::RValue& Split(YYTK::CInstance*,YYTK::CInstance*,YYTK::RValue&,int,YYTK::RValue**,void*);
 static YYTK::RValue& Merger(YYTK::CInstance*,YYTK::CInstance*,YYTK::RValue&,int,YYTK::RValue**,void*);
private:
 static YYTK::RValue& Dispatch(Operation,YYTK::CInstance*,YYTK::CInstance*,YYTK::RValue&,int,YYTK::RValue**,void*);
 struct Impl;std::unique_ptr<Impl> impl_;
};
}
#endif
