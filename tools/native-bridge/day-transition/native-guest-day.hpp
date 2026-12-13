#pragma once
#include "../client-character/native-client-character.hpp"
#include "../gameplay/native-client-world.hpp"
#include "../actor-initialization/host-opening.hpp"
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace stonks::guestday {
using Key=hostopening::Key;using Digest=hostopening::Digest;using Value=hostopening::Value;
constexpr unsigned Schema=1,FamilyCount=4,AllFamilies=15;
constexpr std::size_t MaxFrameBytes=262144,MaxFrameNodes=8192,MaxFrameDepth=8,MaxRows=256;
enum class Family:unsigned {Houses,Cars,Investments,Art};
// Fixed DATA schema only. There is no arbitrary native field/setter endpoint.
// Asset references/DS handles have no representation in Value: a trusted
// reader must supply owned DATA, or explicitly leave this family unavailable.
enum class ListingField:unsigned {
 BuildingPrice,BuildingSprite,BuildingRare,BuildingClass,BuildingMultiplier,
 BuildingBought,BuildingType,BuildingCommercial,BuildingLetter,BuildingRooms,
 BuildingSize,BuildingImage,BuildingComfort,
 CarsBought,CarsType,CarsBrand,CarsModel,CarsSprite,CarsComfort,CarsImage,CarsCondition,CarsPrice,
 InvestmentInfo,InvestmentBought,InvestmentSize,
 ArtRarity,ArtPrice,ArtBasePrice,ArtSprite,ArtFrame,ArtAvailable,ArtSpecial,Count
};
struct Field {ListingField id;Value data;bool operator==(const Field&)const=default;};
struct Source {
 Key world{},session{},player{},host{};std::uint64_t incarnation=0,configurationRevision=0,connectionGeneration=0;
 bool operator==(const Source&)const=default;
};
struct CivilDay {unsigned year=0,month=0,day=0;bool operator==(const CivilDay&)const=default;};
struct DayFrame {
 unsigned schema=Schema;Source source;std::uint64_t sequence=0,previousSequence=0;
 // Exact ordered HOST view, not a client's own market generation. This is
 // still an INCOMPLETE input set for the full mixed Other10 body.
 clientworld::Snapshot shared;
 std::array<std::uint64_t,FamilyCount> listingGenerations{};
 std::vector<Field> listings; // strictly increasing fixed enum, no duplicates
 bool operator==(const DayFrame&)const=default;
};
struct Watermark {std::uint64_t sequence=0;CivilDay day;bool operator==(const Watermark&)const=default;};
enum class Code {Accepted,Duplicate,OutOfOrder,InvalidInput,WrongSource,Busy,Faulted,
 NotInstalled,WrongThread,WrongController,InputsNotApplied,LeaseActive,LeaseEnded,Unavailable};
struct FrameDigest {Digest fingerprint{};std::uint32_t replacementMask=0;std::size_t bytes=0;};
std::optional<FrameDigest> Fingerprint(const DayFrame&)noexcept;
std::optional<Family> FieldFamily(ListingField)noexcept;
Source SourceOf(const clientcharacter::LocalCharacter&)noexcept;
// Actual production ordered-token state machine; pure DATA, no native calls.
// It provides SAME-PROCESS replay prevention only. Durable native-save/day
// coupling and restart adoption remain pending; this is not a save checkpoint.
class OrderedFrames {
public:
 bool Bind(const Source&,const Watermark&)noexcept;
 Code Offer(const Source& authenticated,const DayFrame&)noexcept;
 Code Begin(const Digest& actualAppliedFingerprint)noexcept;
 Code End(bool originalReturned)noexcept;
 void Fault()noexcept;
 const DayFrame* Pending()const noexcept;
 const FrameDigest* PendingDigest()const noexcept;
 Watermark Observed()const noexcept;
 bool Active()const noexcept;bool Faulted()const noexcept;
private:Source source_;Watermark observed_;bool bound_=false,active_=false,faulted_=false;
 std::optional<DayFrame> pending_;std::optional<FrameDigest> digest_;Digest last_{};
};
namespace detail {
struct Call {unsigned family=0;std::uint64_t callerRva=0;bool steam=false,active=false,onThread=false;
 unsigned depth=0;bool selfMatches=false,otherMatches=false,resultEmptyUndefined=false;
 int argc=0;bool argvNull=false,arg0EmptyUndefined=false;};
enum class Decision {Forward,Suppress,FaultAndForward};
Decision Decide(const Call&)noexcept;
template<class Original,class Suppressed>decltype(auto) Forward(Decision decision,Original&& original,Suppressed&& suppressed){
 if(decision==Decision::Suppress)return suppressed();return original();
}
}
struct AppliedInputs {Digest fingerprint{};std::uint32_t replacementMask=0;};
struct Callbacks {
 std::function<std::optional<clientcharacter::LocalCharacter>()> currentCharacter;
 // Trusted engine-thread readback only. Caller must actually apply/verify the
 // queued shared DATA first; a packet or generic "ready" boolean is not proof.
 std::function<std::optional<AppliedInputs>(const DayFrame&)> verifyAppliedInputs;
};
struct Counts {std::uint64_t forwarded=0,suppressed=0,scopeFailures=0,leases=0;
 std::array<std::uint64_t,FamilyCount> suppressedByFamily{};
 bool completePersonalDay=false,nativeSaveCouplingComplete=false,localPerkListingSemanticsComplete=false;
};
// Experimental, default OFF, deliberately UNWIRED. Only the four exact daily
// generator callers are gated. It NEVER calls Other10, enters a mid-function,
// changes RNG seed, invokes a private actor, or overwrites a second simulation.
// All other shared writers, art_collection price updates, delayed callbacks,
// corporate/private effects and native-save coupling still require coverage
// before root may release the full personal body in production.
class NativeGuestDay {
public:
 NativeGuestDay(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,Callbacks,bool explicitOptIn=false);
 ~NativeGuestDay(); // any installed/partial hooks retain process-lifetime state
 bool Install(DWORD engineThread);
 bool Bind(const clientcharacter::LocalCharacter&,const Watermark&);
 Code Queue(const Source& authenticated,const DayFrame&);
 // Pair ONLY around the actual, complete native o_control.Other10 event using
 // its REAL Self/CCode. This family lease is NOT authorization to run the
 // remaining mixed body yet. Root owns original-once framework dispatch.
 Code BeginNativeBody(YYTK::CInstance* self,YYTK::CInstance* other,YYTK::CCode*,const Digest& appliedFingerprint);
 Code EndNativeBody(bool originalReturned)noexcept;
 bool CanShutdown()const noexcept;bool Shutdown();
 Counts Statistics()const noexcept;const char* Stage()const noexcept;
 static YYTK::RValue& Dispatch(unsigned,void* caller,YYTK::CInstance*,YYTK::CInstance*,YYTK::RValue&,int,YYTK::RValue**);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
const char* Name(Code)noexcept;
}
