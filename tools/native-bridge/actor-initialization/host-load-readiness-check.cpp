#include "host-load-readiness.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
namespace d=stonks::hostload::detail;
int main(){try{
 unsigned checks=0;const auto check=[&](bool value){++checks;if(!value)throw std::runtime_error("readiness regression");};
 const d::Readiness regular{false,1,0,-1,0,0,0},retired{true,1,0,-1,0,1,1};
 check(d::NativeReconstructionComplete(regular));check(d::NativeReconstructionComplete(retired));
 auto actor=retired;actor.worldWorker=false;check(!d::NativeReconstructionComplete(actor));
 auto notLost=retired;notLost.bankrupt=0;check(!d::NativeReconstructionComplete(notLost));
 double d::Readiness::* const fields[]={&d::Readiness::worldReady,&d::Readiness::startmode,&d::Readiness::onlyload,&d::Readiness::startgame2,&d::Readiness::newday,&d::Readiness::bankrupt};
 for(const auto seed:{regular,retired}){
  for(const auto field:fields)for(const double bad:{std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity(),-std::numeric_limits<double>::infinity()}){auto r=seed;r.*field=bad;check(!d::NativeReconstructionComplete(r));}
  for(const auto field:{&d::Readiness::worldReady,&d::Readiness::startmode,&d::Readiness::startgame2}){auto r=seed;r.*field=2;check(!d::NativeReconstructionComplete(r));}
  for(const double loading:{0.0,1.0,33.0}){auto r=seed;r.onlyload=loading;check(!d::NativeReconstructionComplete(r));}
  for(const double day:{-1.0,0.5,2.0}){auto r=seed;r.newday=day;check(!d::NativeReconstructionComplete(r));}
 }
 for(const double invalidLoss:{-1.0,0.0,0.5,2.0}){auto r=retired;r.bankrupt=invalidLoss;check(!d::NativeReconstructionComplete(r));}
 for(const double saved:{0.0,32.5,100.0})check(d::CanRestoreRetiredWorldTimer(retired,-1,saved));
 check(!d::CanRestoreRetiredWorldTimer(regular,-1,50));check(!d::CanRestoreRetiredWorldTimer(actor,-1,50));check(!d::CanRestoreRetiredWorldTimer(notLost,-1,50));
 for(const double saved:{-1.0,100.1,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})check(!d::CanRestoreRetiredWorldTimer(retired,-1,saved));
 for(const double actual:{-2.0,0.0,1.0,std::numeric_limits<double>::quiet_NaN()})check(!d::CanRestoreRetiredWorldTimer(retired,actual,50));
 std::cout<<"PASS "<<checks<<" host reconstruction readiness checks; no native runtime claim\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
