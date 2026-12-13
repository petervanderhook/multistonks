#pragma once
#include "native-private-resources.hpp"
#include <string>
#include <vector>
namespace stonks::actorcontext::privateresources::detail {
using Value=hostopening::Value;
struct Pair {Value key,count;};
struct Data {std::vector<std::string> houses,cars;std::vector<Pair> inventory;std::vector<std::string> art;std::array<unsigned,OwnedRootCount> aliases{{0,1,2,3}};unsigned roots=3;};
struct Failure {Code code;const char* stage;};
void Need(bool,const char* stage,Code=Code::UnsupportedData);
std::optional<Data> FromSource(const hostopening::Record&,const retirement::Binding&,bool steam);
std::optional<Data> FromCurrent(const resources::CurrentData&,const actorcells::Source&,bool steam);
bool Numeric(const Value&)noexcept;
std::string ScalarToken(const Value&);
bool Same(const Data&,const Data&);
std::array<RootSummary,OwnedRootCount> Summaries(const Data&,const hostopening::Provenance&);
bool Text(std::string_view)noexcept;
enum class State {Empty,Live,CreateUncertain,DestroyUncertain};
// Actual production ownership reducer; it never receives a borrowed handle.
// An ambiguous create/destroy is terminal: do not retry an ID that may be reused.
class Ownership {
 std::array<State,OwnedRootCount> states_{};
public:
 State At(unsigned i)const{return states_.at(i);}
 bool Empty()const noexcept{for(auto x:states_)if(x!=State::Empty)return false;return true;}
 bool Complete(unsigned roots=3)const noexcept{if(roots<3||roots>OwnedRootCount)return false;for(unsigned i=0;i<OwnedRootCount;++i)if(states_[i]!=(i<roots?State::Live:State::Empty))return false;return true;}
 bool Uncertain()const noexcept{for(auto x:states_)if(x==State::CreateUncertain||x==State::DestroyUncertain)return true;return false;}
 template<class F>void Acquire(unsigned i,F&& create){Need(i<OwnedRootCount&&states_[i]==State::Empty,"allocation_state",Code::Busy);states_[i]=State::CreateUncertain;create();states_[i]=State::Live;}
 template<class F>bool Close(F&& destroy)noexcept{for(unsigned i=OwnedRootCount;i-->0;)if(states_[i]==State::Live){states_[i]=State::DestroyUncertain;try{if(destroy(i))states_[i]=State::Empty;}catch(...){}}return Empty();}
};
}
