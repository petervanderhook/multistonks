#pragma once
#include <cmath>
namespace stonks::hostload::detail {
struct Readiness {
 bool worldWorker=false;
 double worldReady=0,startmode=1,onlyload=0,startgame2=1,newday=1,bankrupt=0;
};
// A private world worker has no playable personal character. Native load of
// its retired runner leaves newday latched; preserve that original loss/state.
// This is reconstruction bookkeeping only: native lifetime/whole originals,
// immutable bundle provenance and exact public-world comparisons still gate
// publication. A frontend never receives this exception.
inline bool NativeReconstructionComplete(const Readiness& r)noexcept{
 if(!std::isfinite(r.worldReady)||!std::isfinite(r.startmode)||!std::isfinite(r.onlyload)
  ||!std::isfinite(r.startgame2)||!std::isfinite(r.newday)||!std::isfinite(r.bankrupt))return false;
 if(r.worldReady!=1||r.startmode!=0||r.onlyload>=0||r.startgame2!=0)return false;
 return r.newday==0||(r.worldWorker&&r.newday==1&&r.bankrupt==1);
}
inline bool CanRestoreRetiredWorldTimer(const Readiness& r,double actual,double saved)noexcept{
 return r.worldWorker&&r.bankrupt==1&&r.newday==1&&NativeReconstructionComplete(r)
  &&actual==-1&&std::isfinite(saved)&&saved>=0&&saved<=100;
}
}
