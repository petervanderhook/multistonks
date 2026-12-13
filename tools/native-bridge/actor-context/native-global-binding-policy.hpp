#pragma once
#include <type_traits>

namespace stonks::actorcontext::fieldcontext::detail {
// Caller validates the two image addresses, thread, real/owned engine objects
// and GC roots first. No engine call or event pumping between the exchanges.
// The exchange operation must be an allocation-free noexcept atomic operation.
template<class Exchange> class GlobalAliasLease {
 static_assert(std::is_nothrow_invocable_r_v<void*,Exchange,void* volatile*,void*>);
 static_assert(std::is_nothrow_copy_constructible_v<Exchange>);
 Exchange exchange_;void* volatile* primary_;void* volatile* exposed_;void* real_;
public:
 GlobalAliasLease(Exchange exchange,void* volatile* primary,void* volatile* exposed,
                  void* real,void* owned)noexcept
  :exchange_(exchange),primary_(primary),exposed_(exposed),real_(real){
  exchange_(primary_,owned);exchange_(exposed_,owned);
 }
 ~GlobalAliasLease(){exchange_(exposed_,real_);exchange_(primary_,real_);}
 GlobalAliasLease(const GlobalAliasLease&)=delete;
 GlobalAliasLease& operator=(const GlobalAliasLease&)=delete;
};
}
