#include <windows.h>
#include "native-save-checkpoint.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

namespace cp=stonks::checkpoint;
namespace {
unsigned checks=0;
void Check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);++checks;std::cout<<"PASS "<<message<<'\n';}
cp::Key Id(unsigned char c){cp::Key k{};k[0]=c;return k;}
struct Fixture {
    cp::Context context;cp::Stamp stamp;cp::Pins pins;
    cp::NativeSaveCheckpoint observer{GetCurrentThreadId()};
    explicit Fixture(stonks::hostopening::Edition edition=stonks::hostopening::Edition::Gog){
        context.world=Id(1);context.session=Id(2);context.host=Id(3);context.creationEpoch=1;context.controllerId=123;context.slot="saveslot_15";context.edition=edition;
        stamp={context.world,context.session,context.host,1,123,context.slot};pins=*cp::NativePins(edition);
        if(observer.Arm(context)!=cp::Code::Accepted)throw std::runtime_error("fixture arm failed");
    }
    void Creation(){
        if(observer.BeforeGostart(stamp,1,pins.gostartEntry)!=cp::Code::Accepted
            ||observer.AfterCreationCallbacks(stamp,pins.afterCreationReturn)!=cp::Code::Accepted
            ||observer.BeforeNativeSave(stamp,2,pins.saveEntry,pins.creationSaveReturn)!=cp::Code::Accepted
            ||observer.WorldGroupReturned(stamp,pins.worldGroupEndReturn,100)!=cp::Code::Accepted
            ||observer.AfterNativeSave(stamp,2,100)!=cp::Code::Accepted
            ||observer.AfterGostart(stamp,1)!=cp::Code::Accepted)throw std::runtime_error("fixture creation failed");
    }
    void SubmitIndex(std::uint64_t id=200,std::uint64_t invocation=5,bool fromIndex=false){
        if(observer.BeforeIndexSave(stamp,invocation,pins.indexEntry,fromIndex?pins.indexFromAsyncReturn:pins.indexFromCommitReturn,-1)!=cp::Code::Accepted
            ||observer.IndexGroupReturned(stamp,pins.indexGroupEndReturn,id)!=cp::Code::Accepted
            ||observer.AfterIndexSave(stamp,invocation,static_cast<std::int64_t>(id))!=cp::Code::Accepted)throw std::runtime_error("fixture index submission failed");
    }
    void World(bool index=true){
        if(observer.BeforeAsync(stamp,3,pins.asyncEntry,{100,1.0,0.0})!=cp::Code::Accepted
            ||observer.BeforeWorldDisposition(stamp,4,true,pins.worldCommitEntry,pins.worldCommitReturn)!=cp::Code::Accepted)throw std::runtime_error("fixture world begin failed");
        if(index)SubmitIndex();
        if(observer.AfterWorldDisposition(stamp,4)!=cp::Code::Accepted
            ||observer.AfterAsync(stamp,3,index?200:-1,false,false)!=cp::Code::Accepted)throw std::runtime_error("fixture world return failed");
    }
    void Alarm(){if(observer.BeforeAlarm1(stamp,6,pins.alarm1Entry)!=cp::Code::Accepted||observer.AfterAlarm1(stamp,6)!=cp::Code::Accepted)throw std::runtime_error("fixture alarm failed");}
    void Index(){if(observer.BeforeAsync(stamp,7,pins.asyncEntry,{200,1.0,0.0})!=cp::Code::Accepted||observer.AfterAsync(stamp,7,-1,false,false)!=cp::Code::Accepted)throw std::runtime_error("fixture index return failed");}
};
void Tests(){
    {
        Fixture f;Check(f.observer.CurrentStage()==cp::Stage::Observing&&!f.observer.Evidence().checkpointProven,"arming binds one epoch without checkpoint authority");
        Check(f.observer.Arm(f.context)==cp::Code::Duplicate,"exact arm retry preserves collected state");auto changed=f.context;++changed.creationEpoch;
        Check(f.observer.Arm(changed)==cp::Code::WrongOrder,"observer cannot silently adopt another epoch");
    }
    for(auto edition:{stonks::hostopening::Edition::Steam,stonks::hostopening::Edition::Gog})for(unsigned order=0;order<3;++order){
        Fixture f(edition);f.Creation();if(order==0)f.Alarm();f.World();if(order==1)f.Alarm();f.Index();if(order==2)f.Alarm();
        Check(f.observer.CurrentStage()==cp::Stage::ObservedBoundariesNotCheckpoint&&f.observer.CanRelease()&&!f.observer.Evidence().checkpointProven,
            "both editions accept independent save/alarm ordering but never grant checkpoint Ready");
    }
    {
        Fixture f;f.Creation();auto s=f.stamp;s.creationEpoch++;
        Check(f.observer.BeforeAsync(s,3,f.pins.asyncEntry,{100,1.0,0.0})==cp::Code::IgnoredForeign,"foreign creation epoch cannot complete actual job");
        s=f.stamp;s.session=Id(9);Check(f.observer.BeforeAsync(s,3,f.pins.asyncEntry,{100,1.0,0.0})==cp::Code::IgnoredForeign,"foreign session cannot complete actual job");
        s=f.stamp;s.controllerId++;Check(f.observer.BeforeAlarm1(s,6,f.pins.alarm1Entry)==cp::Code::IgnoredForeign,"different controller cannot satisfy startup alarm");
        s=f.stamp;s.slot="saveslot_14";Check(f.observer.BeforeAsync(s,3,f.pins.asyncEntry,{100,1.0,0.0})==cp::Code::IgnoredForeign,"changed native slot cannot satisfy save evidence");
        Check(f.observer.BeforeAsync(f.stamp,3,f.pins.asyncEntry,{999,1.0,0.0})==cp::Code::IgnoredForeign&&!f.observer.Evidence().worldHandlerReturned,"unrelated settings/load/achievement job is ignored");
    }
    {
        Fixture f;Check(f.observer.BeforeAlarm1(f.stamp,6,f.pins.alarm1Entry)==cp::Code::IgnoredForeign&&!f.observer.Evidence().alarm1Entered,"precreation Alarm1 does not satisfy gostart obligation");
        f.Creation();f.World();f.Index();Check(f.observer.BeforeAlarm1(f.stamp,6,f.pins.alarm1Entry)==cp::Code::Accepted&&!f.observer.Evidence().alarm1Returned&&f.observer.CurrentStage()==cp::Stage::AwaitingAlarmReturn,"alarm entry alone cannot satisfy whole-original return");
        Check(f.observer.AfterAlarm1(f.stamp,6)==cp::Code::Accepted&&f.observer.CurrentStage()==cp::Stage::ObservedBoundariesNotCheckpoint,"whole matching Alarm1 return closes only its own obligation");
    }
    {
        Fixture f;f.observer.BeforeGostart(f.stamp,1,f.pins.gostartEntry);f.observer.AfterCreationCallbacks(f.stamp,f.pins.afterCreationReturn);f.observer.BeforeNativeSave(f.stamp,2,f.pins.saveEntry,f.pins.creationSaveReturn);
        Check(f.observer.AfterNativeSave(f.stamp,2,100)==cp::Code::MissingProof&&!f.observer.Evidence().worldJobBound,"global saveid without exact group return cannot bind a world job");
        f.observer.AfterGostart(f.stamp,1);Check(f.observer.CanRelease(),"failed save evidence still drains original creation lease");
    }
    {
        Fixture f;f.observer.BeforeGostart(f.stamp,1,f.pins.gostartEntry);f.observer.AfterCreationCallbacks(f.stamp,f.pins.afterCreationReturn);f.observer.BeforeNativeSave(f.stamp,2,f.pins.saveEntry,f.pins.creationSaveReturn);f.observer.WorldGroupReturned(f.stamp,f.pins.worldGroupEndReturn,100);
        Check(f.observer.AfterNativeSave(f.stamp,2,101)==cp::Code::MissingProof&&!f.observer.Evidence().worldJobBound,"mismatched native group/global IDs fail closed");
    }
    {
        Fixture f;f.Creation();f.observer.BeforeAsync(f.stamp,3,f.pins.asyncEntry,{100,0.0,0.0});
        f.observer.BeforeWorldDisposition(f.stamp,4,false,f.pins.worldDiscardEntry,f.pins.worldDiscardReturn);
        Check(f.observer.AfterWorldDisposition(f.stamp,4)==cp::Code::Failed&&!f.observer.Evidence().worldCommitReturned,"matched discard path never becomes successful world commit");
        f.observer.AfterAsync(f.stamp,3,-1,false,false);Check(f.observer.CanRelease()&&f.observer.CurrentStage()==cp::Stage::Failed,"discard failure drains whole native async invocation");
    }
    {
        Fixture f;f.Creation();f.observer.BeforeAsync(f.stamp,3,f.pins.asyncEntry,{100,1.0,5.0});
        Check(f.observer.BeforeWorldDisposition(f.stamp,4,true,f.pins.worldCommitEntry,f.pins.worldCommitReturn)==cp::Code::Failed,"nonzero numeric native error cannot be repaired by a commit callback");
    }
    {
        Fixture f;f.Creation();f.World();f.Alarm();f.observer.BeforeAsync(f.stamp,7,f.pins.asyncEntry,{200,0.0,0.0});
        Check(f.observer.AfterAsync(f.stamp,7,-1,false,false)==cp::Code::Failed&&f.observer.Evidence().failure==cp::Failure::IndexAsyncFailure&&!f.observer.Evidence().indexHandlerReturned,"index job failure remains distinct from world save acceptance");
    }
    {
        Fixture f;f.Creation();f.World();f.observer.BeforeAsync(f.stamp,7,f.pins.asyncEntry,{200,std::nullopt,0.0});
        Check(f.observer.AfterAsync(f.stamp,7,-1,false,false)==cp::Code::MissingProof&&!f.observer.Evidence().indexHandlerReturned,"missing typed async status cannot be replaced by cleared save flags");
    }
    {
        Fixture f;f.Creation();f.World();f.observer.BeforeAsync(f.stamp,7,f.pins.asyncEntry,{200,std::numeric_limits<double>::quiet_NaN(),0.0});
        Check(f.observer.AfterAsync(f.stamp,7,-1,false,false)==cp::Code::MissingProof,"nonfinite native status cannot satisfy index completion");
    }
    // Exercise the actual common producer contract at BOTH job boundaries.
    // std::nullopt represents absent or wrong-typed (including string-empty)
    // native fields: the binding must never coerce those into numeric zero.
    for(bool index:{false,true}){
        const cp::AsyncFields rejected[]={
            {0,0.0,0.0},{0,-1.0,0.0},{0,2.0,0.0},{0,1.0,5.0},
            {0,std::nullopt,0.0},{0,1.0,std::nullopt},
            {0,std::numeric_limits<double>::quiet_NaN(),0.0},
            {0,1.0,std::numeric_limits<double>::quiet_NaN()},
            {0,1.0,std::numeric_limits<double>::infinity()}};
        for(auto fields:rejected){
            Fixture f;f.Creation();if(index)f.World();fields.id=index?200:100;
            f.observer.BeforeAsync(f.stamp,7,f.pins.asyncEntry,fields);
            f.observer.AfterAsync(f.stamp,7,-1,false,false);
            Check(f.observer.CurrentStage()==cp::Stage::Failed
                &&!(index?f.observer.Evidence().indexHandlerReturned:f.observer.Evidence().worldHandlerReturned)
                &&!f.observer.Evidence().indexExpectedPayloadReadbackProven
                &&!f.observer.Evidence().checkpointProven&&f.observer.CanRelease(),
                "world/index malformed or failed producer fields fail closed and drain original lease");
        }
    }
    {
        Fixture f;f.Creation();f.World();f.Alarm();f.observer.BeforeAsync(f.stamp,7,f.pins.asyncEntry,{200,1.0,0.0});f.observer.AfterAsync(f.stamp,7,-1,true,false);
        Check(f.observer.CurrentStage()==cp::Stage::AwaitingIndexResult&&!f.observer.Evidence().indexQueueIdleObserved,"pending index rewrite blocks observed-sequence completion");
        Check(f.observer.BeforeAsync(f.stamp,9,f.pins.asyncEntry,{200,1.0,0.0})==cp::Code::Duplicate&&!f.observer.Evidence().indexQueueIdleObserved,"successful callback replay cannot erase pending rewrite obligation");
    }
    {
        Fixture f;f.Creation();f.World();f.Alarm();f.observer.BeforeAsync(f.stamp,7,f.pins.asyncEntry,{200,1.0,0.0});f.SubmitIndex(201,8,true);f.observer.AfterAsync(f.stamp,7,201,false,false);
        Check(!f.observer.Evidence().indexHandlerReturned&&f.observer.CurrentStage()==cp::Stage::AwaitingIndexResult,"index resubmission requires latest group's own result");
        f.observer.BeforeAsync(f.stamp,9,f.pins.asyncEntry,{201,1.0,0.0});f.observer.AfterAsync(f.stamp,9,-1,false,false);
        Check(f.observer.CurrentStage()==cp::Stage::ObservedBoundariesNotCheckpoint,"latest matching index return and idle state finish observation only");
        Check(f.observer.BeforeAsync(f.stamp,10,f.pins.asyncEntry,{200,1.0,0.0})==cp::Code::Duplicate,"old completed index job replay does not regress latest evidence");
        Check(f.observer.BeforeAsync(f.stamp,10,f.pins.asyncEntry,{200,0.0,0.0})==cp::Code::Failed,"contradictory completed-job replay quarantines observer");
    }
    {
        Fixture f;f.Creation();f.observer.BeforeAsync(f.stamp,3,f.pins.asyncEntry,{100,1.0,0.0});f.observer.BeforeWorldDisposition(f.stamp,4,true,f.pins.worldCommitEntry,f.pins.worldCommitReturn);
        f.observer.BeforeIndexSave(f.stamp,5,f.pins.indexEntry,f.pins.indexFromCommitReturn,88);
        Check(f.observer.AfterIndexSave(f.stamp,5,88)==cp::Code::MissingProof&&!f.observer.Evidence().indexJobBound,"preexisting index job is not adopted for newly queued world metadata");
        f.observer.AfterWorldDisposition(f.stamp,4);f.observer.AfterAsync(f.stamp,3,88,true,false);f.Alarm();
        Check(f.observer.CurrentStage()==cp::Stage::AwaitingIndexJob&&f.observer.Evidence().indexSubmissionDeferred,"deferred index origin remains explicit missing proof");
    }
    {
        Fixture f;f.Creation();f.World(false);f.Alarm();Check(f.observer.CurrentStage()==cp::Stage::AwaitingIndexJob,"world success and alarm cannot substitute for actual index job");
    }
    {
        Fixture f;f.observer.BeforeGostart(f.stamp,1,f.pins.gostartEntry);
        Check(f.observer.BeforeGostart(f.stamp,2,f.pins.gostartEntry)==cp::Code::WrongOrder&&f.observer.Evidence().failure==cp::Failure::NestedInvocation,"nested native creation cannot share checkpoint lease");
        f.observer.AfterGostart(f.stamp,1);Check(f.observer.CanRelease(),"outer original can unwind after nested rejection");
    }
    {
        Fixture f;f.Creation();Check(f.observer.BeforeAsync(f.stamp,3,f.pins.asyncEntry+1,{100,1.0,0.0})==cp::Code::WrongBoundary,"wrong native handler RVA cannot supply evidence");
    }
    {
        Fixture f;cp::Code code=cp::Code::Accepted;std::thread other([&]{code=f.observer.BeforeGostart(f.stamp,1,f.pins.gostartEntry);});other.join();
        Check(code==cp::Code::WrongThread&&f.observer.Evidence().failure==cp::Failure::None,"worker thread cannot mutate engine-thread observer");
    }
    {
        Fixture f;f.observer.BeforeGostart(f.stamp,1,f.pins.gostartEntry);f.observer.Invalidate();
        Check(f.observer.AfterGostart(f.stamp,1)==cp::Code::Invalidated&&f.observer.CanRelease()&&f.observer.CurrentStage()==cp::Stage::Invalidated,"session invalidation preserves evidence and drains native lease");
    }
    {
        Fixture f;f.Creation();f.World();f.observer.BeforeAsync(f.stamp,7,f.pins.asyncEntry,{200,1.0,0.0});
        for(unsigned i=0;i<7;++i){f.SubmitIndex(201+i,20+i,true);f.observer.AfterAsync(f.stamp,7+i,201+i,false,false);f.observer.BeforeAsync(f.stamp,8+i,f.pins.asyncEntry,{201+i,1.0,0.0});}
        f.observer.BeforeIndexSave(f.stamp,99,f.pins.indexEntry,f.pins.indexFromAsyncReturn,-1);f.observer.IndexGroupReturned(f.stamp,f.pins.indexGroupEndReturn,300);
        Check(f.observer.AfterIndexSave(f.stamp,99,300)==cp::Code::Capacity&&!f.observer.Evidence().checkpointProven,"unbounded rewrite chains fail closed at fixed eight-job capacity");
    }
}
}
int main(){try{Tests();std::cout<<checks<<" native save observation checks passed; no game/save writes or checkpoint grant.\n";return 0;}
catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
