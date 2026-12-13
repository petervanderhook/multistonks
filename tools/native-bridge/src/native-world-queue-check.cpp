#include "native-world-queue.hpp"
#include "native-day-history.hpp"
#include <iostream>
#include <stdexcept>
#include <string>
struct Frame {std::uint64_t revision;std::string worldJson;};
int main(){try{unsigned checks=0;const auto check=[&](bool value){++checks;if(!value)throw std::runtime_error("ordered world backlog regression");};
 using Queue=stonks::game::detail::NativeWorldQueue<Frame>;
 {
  namespace h=stonks::dayhistory;
  h::Archive archive;
  h::Reader reader;
  check(!archive.Reply("{}"));
  archive.Observe(100,"initial");
  const auto data=std::string("{\"kind\":\"")+std::string(h::MaxBytes-11,'c')+"\"}";
  archive.Observe(100,data);
  check(archive.Reply(reader.Next(100))==h::Missing);
  archive.Observe(101,"active");
  check(archive.Reply(h::Request(100,h::Pages))==h::Missing);
  check(archive.Reply(h::Request(100,0)+" ")==h::Missing);
  const auto page=*archive.Reply(reader.Next(100));
  check(reader.Receive(99,page)==h::Result::Invalid);
  check(reader.Receive(100,page.substr(0,page.size()-1))==h::Result::Invalid);
  for(unsigned i=0;i<h::Pages;++i){
   const auto part=*archive.Reply(reader.Next(100));
   check(part.size()<=4096);
   check(reader.Receive(100,part)==(i+1==h::Pages?h::Result::Complete:h::Result::More));
   check(reader.Receive(100,part)==h::Result::Invalid);
  }
  check(reader.Bytes()==data);
  const auto saved=archive.Save();
  h::Archive restored;
  const auto valid=[](unsigned day,std::string_view data){return day>=100&&!data.empty();};
  check(restored.Load(saved,valid)&&restored.Save()==saved);
  check(!restored.Load(saved+"102:3:a",valid)&&restored.Save()==saved);
  check(!restored.Load("100:1:a100:2:bb",valid));
  check(!restored.Load("99:1:a",valid));
  check(restored.Load({},valid)&&restored.Size()==0);
  for(unsigned i=102;i<=101+h::MaxDays;++i)archive.Observe(i,"current");
  check(archive.Reply(h::Request(100,0))==h::Missing);
  check(archive.Reply(h::Request(101,0))!=h::Missing);
  archive.Observe(40,"restart");
  check(archive.Reply(h::Request(101,0))==h::Missing);
  // A slow guest starts reading the oldest day before rollover. Even if
  // the host evicts it, the same connection can finish that exact frame.
  h::Archive rolling,pinned,newGuest;
  rolling.Observe(1,data);
  for(unsigned i=2;i<=h::MaxDays+1;++i)rolling.Observe(i,"daily");
  h::Reader slow;
  check(slow.Receive(1,*rolling.Reply(slow.Next(1),&pinned))==h::Result::More);
  rolling.Observe(h::MaxDays+2,"live");
  check(rolling.Reply(h::Request(1,0),&newGuest)==h::Missing);
  for(unsigned i=1;i<h::Pages;++i)
   check(slow.Receive(1,*rolling.Reply(slow.Next(1),&pinned))==(i+1==h::Pages?h::Result::Complete:h::Result::More));
  check(slow.Bytes()==data);
  check(rolling.Reply(h::Request(h::MaxDays+1,0),&pinned)!=h::Missing);
  check(rolling.Reply(h::Request(h::MaxDays+2,0),&pinned)==h::Missing);
  rolling.Observe(900,"gap");rolling.Observe(901,"current");
  check(rolling.Size()==2&&rolling.Reply(h::Request(h::MaxDays,0))==h::Missing);
  check(rolling.Reply(h::Request(900,0))!=h::Missing);
  h::Reader partial;
  check(partial.Receive(100,page)==h::Result::More&&partial.Receive(100,h::Missing)==h::Result::Invalid);
  for(unsigned missing:{1u,999u,990u,635u,634u}){
   for(unsigned first=std::max(missing+1,1000-h::MaxDays);first<=1000;++first){
    h::StartSearch search;
    auto day=search.Begin(missing,1000);
    unsigned requests=0;
    while(search.Active()){
     check(++requests<=9&&day>missing&&day<1000);
     day=search.Observe(day>=first);
    }
    check(day==first);
   }
  }
 }
 Queue q;check(q.Push({1,"creation"},100));check(q.Push({2,"latest baseline"},110));check(q.Size()==1&&q.Front()->revision==2);q.AcceptFront();
 check(q.Push({3,"old day pending"},110));check(q.Push({4,"next day first"},111));check(q.Push({5,"next day latest"},111));check(q.Push({6,"third day"},112));
 check(q.Size()==3&&q.Front()->revision==3);q.AcceptFront();check(q.Front()->revision==5);q.AcceptFront();check(q.Front()->revision==6);q.AcceptFront();check(!q.Front());
 check(q.Push({7,"intraday"},112));check(q.Push({8,"intraday latest"},112));check(q.Size()==1&&q.Front()->revision==8);q.AcceptFront();
 check(!q.Push({9,"missing day"},114)&&q.Faulted());check(!q.Push({10,"cannot unpoison"},113));q.Clear();check(!q.Faulted()&&!q.Front());
 check(q.Push({1,"new connection baseline"},800));q.AcceptFront();check(!q.Push({2,"backward day"},799));q.Clear();
 check(q.Push({1,"baseline"},1));q.AcceptFront();check(q.Push({2,"one"},2));check(!q.Push({2,"duplicate revision"},2));q.Clear();
 Queue replacement;check(replacement.Push({1,"old actor"},100));replacement.AcceptFront();
 check(replacement.Push({2,"retired actor day"},101));check(replacement.Push({3,"latest shared state"},102));
 check(replacement.BeginFreshCharacterBaseline());check(replacement.Size()==1&&replacement.Front()->revision==3);
 check(replacement.Push({4,"review continues"},105));check(replacement.Size()==1&&replacement.Front()->revision==4);
 check(replacement.Push({5,"perks continue"},110));check(replacement.Size()==1&&replacement.Front()->revision==5);replacement.AcceptFront();
 check(replacement.Push({6,"new personal day"},111));check(replacement.Push({7,"another personal day"},112));
 check(replacement.Size()==2&&replacement.Front()->revision==6);replacement.AcceptFront();replacement.AcceptFront();
 check(replacement.BeginFreshCharacterBaseline());check(!replacement.Front());
 check(!replacement.Push({7,"old revision after lifecycle reset"},113));check(replacement.Faulted());
 check(!replacement.BeginFreshCharacterBaseline());check(!replacement.Push({8,"fault not forgiven"},113));
 Queue calendar;check(calendar.Push({10,"old world day"},200));calendar.AcceptFront();check(calendar.BeginFreshCharacterBaseline());
 check(!calendar.Push({11,"calendar rewind"},199));
 Queue pending;check(pending.Push({1,"old actor"},100));pending.AcceptFront();check(pending.BeginFreshCharacterBaseline());
 check(pending.Push({2,"replacement waits"},120));check(!pending.Push({3,"newer revision older date"},119));
 stonks::game::detail::NativeWorldQueue<Frame,2,16> bounded;
 check(bounded.Push({1,"x"},1));bounded.AcceptFront();check(bounded.Push({2,"x"},2));check(bounded.Push({3,"x"},3));check(!bounded.Push({4,"x"},4)&&bounded.Faulted());
 bounded.Clear();check(bounded.Push({1,"x"},1));bounded.AcceptFront();check(bounded.Push({2,"12345678"},2));check(bounded.Push({3,"12345678"},3));check(!bounded.Push({4,"123456789"},3));
 Queue retained;check(retained.Push({1,"baseline"},1000));retained.AcceptFront();
 for(std::uint64_t day=1001;day<=1366;++day){check(retained.Push({(day-1000)*2,"first"},day));check(retained.Push({(day-1000)*2+1,"latest"},day));}
 check(retained.Size()==366);for(std::uint64_t day=1001;day<=1366;++day){check(retained.Front()->revision==(day-1000)*2+1);retained.AcceptFront();}check(!retained.Front());
 std::cout<<"PASS "<<checks<<" actual ordered backlog checks; no sockets or native engine\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
