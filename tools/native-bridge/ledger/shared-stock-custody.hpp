#pragma once
#include "../session-limits.hpp"
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace stonks::custody {
using Key=std::array<unsigned char,16>;
using Digest=std::array<unsigned char,32>;
constexpr std::uint64_t Max=9007199254740991ULL;
constexpr unsigned MaxPlayers=stonks::PlayerCapacity,MaxIssuers=30;
enum class Side:unsigned {Buy=1,Sell=2};
// Supplied by authenticated HOST code, never decoded from an action's fields.
struct Context {Key world{},session{},player{};bool operator==(const Context&)const=default;};
struct ShopClaim {
 Context owner{};
 std::uint64_t incarnation=0;
 Key order{},listing{};
 bool sold=false;
 bool operator==(const ShopClaim&)const=default;
};
using ShopBook=std::array<ShopClaim,44>;
struct Issuer {Key id{};std::uint64_t generation=0,issued=0,outsideOwned=0;bool active=true;bool operator==(const Issuer&)const=default;};
// Trusted transition from the host's native split day, never a trade command.
struct StockSplit {
 Key issuer{};
 std::uint64_t generation=0,before=0;
 unsigned factor=0;
 bool reverse=false;
 std::uint64_t day=0;
 std::uint64_t Scale(std::uint64_t n) const noexcept {
  if(factor<2||factor>100||n>Max)return 0;
  return reverse?n/factor+(n%factor!=0):n<=Max/factor?n*factor:0;
 }
};
// Immutable owner-only evidence, read in ascending player revision order.
// Direct swaps and automatic splits share the per-player ordered position
// history. A swap can open or close a position, unlike a stock split.
constexpr unsigned SwapCash=MaxIssuers,SwapMonthly=31,SwapCar=32,SwapArt=64,SwapLimit=128;
struct SwapLeg {
 Key issuer{};
 std::uint64_t generation=0,quantity=0;
 unsigned slot=0;
 bool give=false;
 bool Stock()const noexcept{return slot<MaxIssuers;}
};
struct SwapBalance {
 std::int64_t net=0; // Includes all up-front debits and matured credits.
 std::uint64_t received=0,pending=0; // Instalments only.
};
struct SwapAssetRecord {
 std::uint64_t worldRevision=0;
 std::string legs,assets;
 bool invert=false;
 Key tradeId{};
};
struct SwapParty { Key player{}; std::uint64_t incarnation=0,revision=0; };
struct SplitReceipt {
 Key issuer{};
 std::uint64_t generation=0,playerRevision=0,worldRevision=0,marketRevision=0,day=0;
 unsigned factor=0;
 bool reverse=false;
 std::uint64_t before=0,after=0;
 unsigned swapSlot=MaxIssuers;
 bool Swap()const noexcept{return swapSlot<MaxIssuers;}
 bool Valid() const noexcept {
  const StockSplit split{issuer,generation,0,factor,reverse,day};
  return issuer!=Key{}&&generation&&generation<=Max&&playerRevision&&playerRevision<=Max&&
     worldRevision&&worldRevision<=Max&&marketRevision&&marketRevision<=Max&&day&&day<=4000000&&
     (Swap()?(!factor&&!reverse&&before!=after&&before<=Max&&after<=Max):
         (swapSlot==MaxIssuers&&before&&after&&split.Scale(before)==after));
 }
 bool operator==(const SplitReceipt&)const=default;
};
struct IssuerState:Issuer {
 std::uint64_t revision=0,playerOwned=0,available=0;
 // Exchange listings can shrink below existing ownership. Keep physical
 // supply separate for splits, opening allocations and direct transfers.
 std::uint64_t ForSale(std::uint64_t listed) const noexcept {
  if(!active||available>issued)return 0;
  const auto held=issued-available;
  if(listed>=issued)return available;
  return listed>held?listed-held:0;
 }
};
struct Position {Key issuer{};std::uint64_t generation=0,quantity=0;};
struct Player {std::uint64_t incarnation=0,revision=0;std::vector<Position> positions;bool retired=false;};
struct Retirement {std::uint64_t incarnation=0,playerRevision=0,worldRevision=0;std::vector<Position> released;std::vector<Key> releasedProperties{};};
// Native estate descriptions are not unique unit IDs. The host supplies ten
// district/type capacities and a bounded current offer registry. Only a real
// market reservation creates an allocation; starter/gift houses never do.
constexpr unsigned PropertyRegions=5,MaxPropertyOffers=200;
struct PropertyPool {unsigned region=0;bool commercial=false;std::uint64_t capacity=0;bool operator==(const PropertyPool&)const=default;};
struct PropertyOffer {Key id{};unsigned slot=0,region=0;bool commercial=false;Digest fingerprint{};bool operator==(const PropertyOffer&)const=default;};
struct PropertyMarket {std::uint64_t generation=0;Digest fingerprint{};std::vector<PropertyPool> pools;std::vector<PropertyOffer> offers;bool operator==(const PropertyMarket&)const=default;};
enum class PropertyState:unsigned {Reserved=0,Owned=1,Released=2};
enum class PropertyRelease:unsigned {None=0,Cancelled=1,Sold=2,Retired=3};
struct PropertyAllocation {
 Key id{},request{},offer{},player{};std::uint64_t incarnation=0,generation=0;
 unsigned slot=0,region=0;bool commercial=false;Digest fingerprint{};
 PropertyState state=PropertyState::Reserved;PropertyRelease release=PropertyRelease::None;
 bool operator==(const PropertyAllocation&)const=default;
};
// HOST-native closure identity, never a client action or inferred zero quote.
// The native adapter must retain the original outcome behind this fingerprint.
// This store records custody only; it cannot calculate/attest a cash payout,
// close a private short, invoke a script, or authorize native financial apply.
struct MergerGrant {
 Key player{};std::uint64_t incarnation=0,sourceQuantity=0,quantity=0;
 bool operator==(const MergerGrant&)const=default;
};
// Trusted host-native plan only, never owner-supplied action fields. The
// adapter qualifies the original exchange/rounding inputs. This store checks
// exact owners, generations, supply and atomic custody; it applies no money.
struct Merger {
 Key acquirer{};std::uint64_t generation=0,issuerRevision=0,issuedBefore=0,issuedAfter=0;
 std::vector<MergerGrant> grants;
 bool operator==(const Merger&)const=default;
};
struct Closure {
 Key event{},issuer{};Digest nativeFingerprint{};
 std::uint64_t generation=0,issuerRevision=0;
 std::optional<Merger> merger;
 bool operator==(const Closure&)const=default;
};
struct ClosedPosition {
 Key player{};std::uint64_t incarnation=0,playerRevision=0,quantity=0;
 std::uint64_t acquirerBefore=0,acquirerAfter=0;
 bool operator==(const ClosedPosition&)const=default;
};
struct ClosureRecord {
 Key world{};Closure source;std::uint64_t worldRevision=0,marketRevision=0;
 std::vector<ClosedPosition> positions;
 bool operator==(const ClosureRecord&)const=default;
};
struct ClosureSource {
 Key event{},issuer{};std::uint64_t generation=0;Digest fingerprint{};
 std::string observation; // host-private bounded native DATA; never executable
 bool operator==(const ClosureSource&)const=default;
};
struct World {Key world{},host{};std::uint64_t revision=0,marketRevision=0;};
// Host-only native quote observation. Integer monetary units and share units
// must already be proved by the native adapter; this service never guesses a
// price from reported stock price/capitalization or accepts client prices.
struct Quote {
 Context context;Key id{},issuer{};Digest nativeInputFingerprint{};
 std::uint64_t incarnation=0,generation=0,playerRevision=0,worldRevision=0,marketRevision=0,issuerRevision=0;
 std::uint64_t quantity=0,gross=0,fee=0,issuedAtMs=0,expiresAtMs=0;Side side=Side::Buy;
 bool operator==(const Quote&)const=default;
};
// NO delivery requestId, money, balance or financial DATA. The durable operation
// identity is the host CSPRNG quote ID, bound to world/player/incarnation. Exact
// retries survive transport request-ID resets and session reconnects.
struct Intent {
 Key quote{},issuer{};std::uint64_t incarnation=0,generation=0,quantity=0;
 std::uint64_t playerRevision=0,worldRevision=0,marketRevision=0,issuerRevision=0;Side side=Side::Buy;
};
enum class Code {Committed,Duplicate,Missing,Conflict,InvalidInput,WrongWorld,UnknownPlayer,Stale,Capacity,Busy,StorageFailure};
struct PropertyResult {Code code=Code::StorageFailure;std::optional<PropertyAllocation> allocation;};
struct PropertyAvailability {std::uint64_t generation=0;std::vector<std::uint64_t> available;std::vector<Key> unavailableOffers,otherPurchases;};
struct ClosureSourceResult {Code code=Code::StorageFailure;std::optional<ClosureSource> source;};
enum class Outcome {Accepted,UnknownPlayer,RetiredIncarnation,QuoteMissing,QuoteMismatch,QuoteExpired,StalePlayer,StaleWorld,StaleMarket,StaleIssuer,IssuerUnavailable,InsufficientShares,SupplyExceeded,Overflow,Cancelled};
struct Receipt {
 Key id{},world{},player{},quote{},issuer{};
 std::uint64_t incarnation=0,generation=0,quantity=0,gross=0,fee=0,playerQuantity=0;
 std::uint64_t playerRevision=0,worldRevision=0,marketRevision=0,issuerRevision=0;
 Side side=Side::Buy;Outcome outcome=Outcome::QuoteMissing;
 bool custodyCommitted=false,walletValidated=false,nativeApplied=false,wholeActorReady=false;
 bool operator==(const Receipt&)const=default;
};
struct Result {Code code=Code::StorageFailure;std::optional<Receipt> receipt;};

// Separate host-private System32 SQLite DB; no changes to ReceiptStore and no
// native calls/files. One caller thread per instance. BEGIN IMMEDIATE protects
// supply across concurrent instances. No opening balances are imported.
// CRITICAL: root must orchestrate native wallet escrow/debit separately BEFORE
// executing an accepted custody operation, and apply/recover the immutable
// receipt separately. This API cannot prove wallet payment or native apply.
class Store {
public:
 explicit Store(const std::filesystem::path&);~Store();
 Store(const Store&)=delete;Store& operator=(const Store&)=delete;
 Code Configure(const Key& world,const Key& nativeHostPlayer);
 std::optional<World> ReadWorld();
 std::optional<ShopBook> ReadShop(const Key& world);
 bool SaveShop(const Key& world,const ShopBook& expected,const ShopBook& next);
 // Read-only exact checkpoint comparison, including the complete issuer frame.
 // Neither initializes an absent DB/world nor repairs/rewinds a changed ledger.
 Code MatchCheckpoint(const Key& world,const Key& host,std::uint64_t worldRevision,
     std::uint64_t marketRevision,std::span<const Issuer>);
 // Host's native holdings stay in outsideOwned; host cannot also register as
 // player custody. Replacement requires a retired, empty preceding incarnation.
 // Optional initial long requests are capped by free supply in this same
 // transaction. ReadPlayer returns actual fills. Retries never add shares.
 Code RegisterPlayer(const Key& world,const Key& player,std::uint64_t incarnation,
     std::span<const Position> opening={});
 // Trusted authenticated owner lifecycle only, not a loss observer or estate
 // attestation. Atomically fences this incarnation, releases its managed long
 // holdings, advances affected revisions and preserves immutable disposition.
 Code RetirePlayer(const Key& world,const Key& player,std::uint64_t incarnation);
 std::optional<Retirement> ReadRetirement(const Key& world,const Key& player,std::uint64_t incarnation);
 std::optional<std::vector<SplitReceipt>> ReadSplits(const Key& world,const Key& player,std::uint64_t incarnation,
     std::uint64_t after,std::uint64_t through);
 std::optional<Player> ReadPlayer(const Key& world,const Key& player);
 // Host-local exchange planner input only. Includes disconnected owners,
 // ordered by identity; quantity remains zero until the native planner fills it.
 // Read-only preflight for the host's native daily call. Includes offline owners.
 std::optional<bool> ReverseSplitFits(const Key& world,const Issuer& current,unsigned factor);
 std::optional<std::vector<MergerGrant>> ReadMergerHolders(const Key& world,const Key& issuer);
 // Trusted host-native publisher only. An unchanged generation is immutable;
 // old allocations survive offer refresh and continue consuming capacity.
 Code PublishPropertyMarket(const Key& world,const Key& host,const PropertyMarket&);
 std::optional<PropertyMarket> ReadPropertyMarket(const Key& world);
 std::optional<PropertyAvailability> ReadPropertyAvailability(const Key& world,const Key& viewer={});
 PropertyResult ReserveProperty(const Context&,std::uint64_t incarnation,const Key& offer,const Key& request);
 // Authenticated owner reports its native outcome; no server cash attestation.
 // Cancellation cannot remove an owned asset. Sold may release an applied
 // reservation whose commit acknowledgment was lost. Retired is host-only.
 PropertyResult ConfirmProperty(const Context&,std::uint64_t incarnation,const Key& allocation);
 PropertyResult ReleaseProperty(const Context&,std::uint64_t incarnation,const Key& allocation,PropertyRelease);
 std::optional<std::vector<PropertyAllocation>> ReadProperties(const Context&,std::uint64_t incarnation);
 std::optional<IssuerState> ReadIssuer(const Key& world,const Key& issuer);
 // Full active registry snapshot. Cannot remove/replace a held generation or
 // reduce issued below outsideOwned+all managed quantities. No liquidation,
 // retirement, split, delisting or new-issuance semantics are fabricated.
 Code PublishMarket(const Key& world,std::uint64_t expectedWorldRevision,
     std::uint64_t marketRevision,std::span<const Issuer>,std::span<const StockSplit> splits={});
 // Trusted local host ONLY. Atomically retain all affected long positions,
 // advance their owners, dispose those allocations and publish the complete
 // resulting registry. Any omitted/changed held issuer still rejects unless
 // covered by its own closure in this same batch. Exact retries return the
 // immutable original decision, including after later market/player changes.
 // An optional qualified host-native merger plan transfers the exact disposed
 // positions into the acquiring issuer in this same transaction. Its native
 // economic calculation and owner financial application remain adapter work.
 Code PublishClosedMarket(const Key& world,const Key& nativeHostPlayer,
     std::uint64_t expectedWorldRevision,std::uint64_t marketRevision,
     std::span<const Issuer>,std::span<const Closure>,std::span<const StockSplit> splits={});
 std::optional<ClosureRecord> ReadClosure(const Key& world,const Key& event);
 std::optional<ClosureRecord> ReadClosureForIssuer(const Key& world,const Key& issuer);
 // Bounded, verified normal-return sources not yet disposed. Read-only host
 // integration; nullopt is a fault, never permission to omit an event.
 std::optional<std::vector<ClosureSource>> PendingClosureSources(const Key& world);
 // Capture sink for actual normal-return HOST native deletion observations.
 // Does not alter holdings/revisions or imply a complete financial outcome.
 // No wire handler exists. Original private data must not be broadcast.
 ClosureSourceResult RetainClosureSource(const Key& world,const Key& host,
     const Key& event,const Key& issuer,std::uint64_t generation,std::string_view observation);
 std::optional<ClosureSource> ReadClosureSource(const Key& world,const Key& event);
 Code PublishQuote(const Quote&,std::uint64_t trustedHostNowMs);
 // Host-only paired terms after both players agree. Each owner reserves
 // its own wallet and calls Execute with its own quote. Busy means pending,
 // and Cancel by either participant produces two durable rejections.
 Code SwapShares(const Key& world,const SwapParty& from,const SwapParty& to,
                 std::span<const SwapLeg>,std::uint64_t day,const Key& tradeId={},std::string_view assets={});
 std::optional<SwapBalance> SwapEffects(const Key& world,const Key& player,
                                       std::uint64_t incarnation,std::uint64_t day);
 std::optional<std::vector<SwapAssetRecord>> SwapAssetHistory(const Key& world,const Key& player,
                                       std::uint64_t incarnation,std::uint64_t afterWorldRevision);
 Code PublishSale(const Quote& seller,const Quote& buyer,std::uint64_t trustedHostNowMs);
 // Read-only recovery of an ALREADY durable decision. Exact semantic quote
 // intent/world/player/incarnation only; no TTL/current market/player/supply
 // eligibility or new execution. Caller still authenticates current session.
 // Missing never authorizes a refund; all original execution gates still apply.
 Result LookupExecuted(const Context&,const Intent&);
 // Atomically fence an exact already-published quote if it has no decision.
 // Returns a prior accepted/rejected receipt unchanged if Execute won first.
 // Cancellation changes no holdings or revisions and persists a receipt, so
 // a delayed Execute can never revive the cancelled operation. No refund or
 // native-save correspondence is inferred from this host custody decision.
 Result Cancel(const Context&,const Intent&);
 // The native host passes the current shared listing, never a client value.
 Result Execute(const Context&,const Intent&,std::uint64_t trustedHostNowMs,bool awaitWorldSave=false,std::uint64_t listed=Max);
 bool ConfirmStockThrough(std::uint64_t savedRevision) noexcept;
 // Cold restore only, with the worker stopped and the profile leased.
 // Prove that every changed holding is explained by a still unsent fill
 // against an undecided quote already present in the selected checkpoint.
 static bool OnlyUnconfirmedStock(const std::filesystem::path& live,
     const std::filesystem::path& saved,const Key& world,const Key& session) noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
std::optional<std::string> ReceiptJson(const Receipt&);
const char* Name(Code)noexcept;
// Shared by the portable receipt parser and the Windows ledger.
inline const char* Name(Outcome c)noexcept{switch(c){
#define C(n) case Outcome::n:return #n
 C(Accepted);C(UnknownPlayer);C(RetiredIncarnation);C(QuoteMissing);C(QuoteMismatch);C(QuoteExpired);C(StalePlayer);C(StaleWorld);C(StaleMarket);C(StaleIssuer);C(IssuerUnavailable);C(InsufficientShares);C(SupplyExceeded);C(Cancelled);default:return "Overflow";
#undef C
}}
}
