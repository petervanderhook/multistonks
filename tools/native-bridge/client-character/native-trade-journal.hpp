#pragma once
#include "../ledger/shared-stock-custody.hpp"
#include <optional>
#include <span>
#include <string_view>

namespace stonks::clientjournal {
enum class Phase {Prepared,Reserved,Accepting,Rejecting,FsaPrepared,FsaApplied,Applied,Refunded,Planned};
// NCWE1 writes native numeric KIND and a DOUBLE representation of its value.
// Preserve both exactly; these bits are not the raw native INT64 union bits.
struct Number {std::uint64_t kind=0,bits=0;bool operator==(const Number&)const=default;};
struct Value {bool array=false;std::uint64_t backingLength=0;Number cell;bool operator==(const Value&)const=default;};
struct Write {std::string name;std::optional<std::uint64_t> instance;Value before,after;bool operator==(const Write&)const=default;};
struct LocalReceipt {custody::Key id{};custody::Outcome outcome=custody::Outcome::QuoteMissing;
 std::uint64_t playerQuantity=0,playerRevision=0,worldRevision=0,marketRevision=0,issuerRevision=0;
 bool operator==(const LocalReceipt&)const=default;};
struct Record {
 Phase phase=Phase::Prepared;custody::Quote quote;
 custody::Key host{},localCreation{};
 std::uint64_t localRequest=0,controller=0,slot=0,localFee=0,commissionBits=0;
 std::vector<Write> writes;std::optional<std::uint64_t> violationBits;
 // Local bytes recording a received receipt, NOT authenticated host evidence.
 std::optional<LocalReceipt> receipt;
 bool operator==(const Record&)const=default;
};
// Caller owns safe file opening under its fixed private root. No filesystem,
// native calls, writes, authority, replay or refund are provided here.
// Filename must be exactly the writer's lowercase quotehex-phase.nwe basename.
std::optional<Record> Decode(std::string_view basename,std::string_view bytes)noexcept;
// NCWP1 is a private acceptance INTENT captured before host execution. It has
// no receipt, never enters a terminal chain, and grants no replay permission.
std::optional<Record> DecodeAcceptance(std::string_view bytes)noexcept;
enum class Code {Incomplete,TerminalObserved,Conflict};
struct Chain {
 Code code=Code::Incomplete;std::optional<Record> terminal;
 // Even a complete journal chain says NOTHING about a native save generation.
 bool saveCorrespondence=false,recoveryAuthorized=false,wholeActorReady=false;
};
// One quote, at most eight immutable phase files, no duplicates. A successful
// result is only local phase consistency. Compare the receipt independently
// with authenticated host recovery and bind an actual save witness separately.
Chain ValidateChain(std::span<const Record>)noexcept;
}
