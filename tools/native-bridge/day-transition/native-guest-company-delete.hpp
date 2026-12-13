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
  ?Boundary{"gml_Script_split_company","split_company",0x1919700,0x57ed,"1dce3ee9c4e8a57039ec48635ceac24c164ffc350f0c3484b0e6c722d8800064",{0x1d03418,0x1d0470c}}
  :Boundary{"gml_Script_split_company","split_company",0x1919a80,0x57ed,"3baef8c2a60d0fbe7d5d35f3e7718b5757955c37c6338c15a60e9290a3afda16",{0x1d03798,0x1d04a8c}};
 if(op==Operation::Merger)return steam
  ?Boundary{"gml_Script_company_merge","company_merge",0x523e10,0x2ea5,"7618e4803c7a3db11b9dafce17abb4d55e930bacb1ace58b0d12ba28bced44c6",{0x5a8f34,0}}
  :Boundary{"gml_Script_company_merge","company_merge",0x524730,0x2ea5,"b35d88b3154f10805b7e25edd8058ee130e74b6a3c7f689c143fcb8dbe04eaa3",{0x5a9854,0}};
 if(op==Operation::Bankruptcy)return steam
  ?Boundary{"gml_Script_company_banrupt","company_banrupt",0x5a8030,0x2a60,"79ca312bf706574665927e2ab336e68155cfbcecc380b5a13cec1087c0122532",{0x5a7d9a,0}}
  :Boundary{"gml_Script_company_banrupt","company_banrupt",0x5a8950,0x2a60,"d7ad8aa96af66916265d8939d0df825ab2f700893c2d030c327aaee4213f9029",{0x5a86ba,0}};
 return steam
  ?Boundary{"gml_Script_delete_company","delete_company",0x5a4740,0x1ca6,"32f039c0f843b63274aa692151f1650059583d9bc3902000f43a9fc6605edbed",{0x1d51385,0x1e5123f}}
  :Boundary{"gml_Script_delete_company","delete_company",0x5a5060,0x1ca6,"2d42629ff3ca5c01003b1fffef9b9a580c1c01d77a2a22fdc6415461d972e04e",{0x1d51705,0x1e515bf}};
}
inline bool KnownCaller(bool steam,Operation op,std::uint64_t returnRva)noexcept{
 for(const auto call:Pin(steam,op).calls)if(call&&returnRva==static_cast<std::uint64_t>(call)+5)return true;
 return false;
}
inline constexpr Boundary BankruptcyCaller(bool steam)noexcept{
 return steam?Boundary{"gml_Script_company_banrupt_or_not","company_banrupt_or_not",0x5a7bc0,0x23e,"c005a500f5e314d33b6b8d5d48e41425db43f8a427fc2d445aab43d0c1b2cadb",{0,0}}
  :Boundary{"gml_Script_company_banrupt_or_not","company_banrupt_or_not",0x5a84e0,0x23e,"50f79028771d4d8a3c71c90e43dad54e971029688291ecae1794a51da44eaa51",{0,0}};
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
inline constexpr std::uint64_t MergerDeleteReturn(bool steam)noexcept{return steam?0x526736ULL:0x527056ULL;}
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
 static void RoundShareCount(YYTK::RValue&,YYTK::CInstance*,YYTK::CInstance*,int,YYTK::RValue*);
 static YYTK::RValue& Dispatch(Operation,YYTK::CInstance*,YYTK::CInstance*,YYTK::RValue&,int,YYTK::RValue**,void*);
 struct Impl;std::unique_ptr<Impl> impl_;
};
}
#endif
