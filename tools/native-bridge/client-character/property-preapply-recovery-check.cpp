#include "property-preapply-recovery.hpp"
#include "property-release-recovery.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <vector>
namespace r=stonks::clientproperties::recovery;
unsigned checks=0;
void Check(bool value){++checks;if(!value){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
r::Key K(unsigned char n){r::Key k{};k[15]=n;return k;}
r::Record Record(const char* phase){return {K(1),K(2),K(3),K(4),std::string_view(phase)=="requested"?r::Key{}:K(5),2,135,phase};}
std::string Name(const r::Record& v){return r::Hex(v.world)+"-"+r::Hex(v.player)+"-2-"+r::Hex(v.request)+"-"+v.phase+".npp";}
std::string Bytes(const r::Record& v){return "NPP1\n"+r::Hex(v.world)+"\n"+r::Hex(v.player)+"\n2\n"+r::Hex(v.request)+"\n"+r::Hex(v.offer)+"\n135\n"+v.phase+"\n"+r::Hex(v.allocation)+"\n";}
int main(){
 using Phase=r::PurchasePhase;
 using Action=r::RestoredAction;
 Check(r::InterruptedPurchase(Phase::Reserve,false,false,false,false)==Action::Cancel);
 Check(r::InterruptedPurchase(Phase::Apply,true,false,false,false)==Action::Cancel);
 Check(r::InterruptedPurchase(Phase::Cancel,true,false,false,false)==Action::Cancel);
 Check(r::InterruptedPurchase(Phase::Apply,true,true,false,false)==Action::Fence);
 Check(r::InterruptedPurchase(Phase::Cancel,true,false,true,false)==Action::Fence);
 Check(r::InterruptedPurchase(Phase::Reserve,true,false,false,false)==Action::Fence);
 for(auto phase:{Phase::Checkpoint,Phase::Confirm}){
  Check(r::InterruptedPurchase(phase,true,true,true,true)==Action::Confirm);
  Check(r::InterruptedPurchase(phase,true,true,true,false)==Action::Fence);
  Check(r::InterruptedPurchase(phase,true,false,true,true)==Action::Fence);
  Check(r::InterruptedPurchase(phase,false,true,true,true)==Action::Fence);
  Check(r::InterruptedPurchase(phase,true,true,false,false)==Action::Fence);
 }
 for(const auto* phase:{"requested","reserved","attempted","applied","checkpointed","confirmed","cancelled","rolledback"}){auto v=Record(phase);const auto text=Bytes(v),name=Name(v);const auto parsed=r::Decode(name,text);Check(parsed&&parsed->request==v.request&&parsed->phase==phase);for(std::size_t i=0;i<text.size();++i)Check(!r::Decode(name,std::string_view(text).substr(0,i)));Check(!r::Decode(name,text+"x"));Check(!r::Decode("../"+name,text));auto wrong=text;wrong[10]='z';Check(!r::Decode(name,wrong));}
 auto classify=[](std::initializer_list<const char*> phases){std::vector<r::Record> chain;for(auto phase:phases)chain.push_back(Record(phase));return r::Classify(chain);};
 Check(classify({"requested"})==r::Decision::CancelBeforeApply);Check(classify({"reserved","requested"})==r::Decision::CancelBeforeApply);
 Check(classify({"requested","reserved","attempted"})==r::Decision::Ambiguous);Check(classify({"requested","reserved","attempted","applied"})==r::Decision::Ambiguous);
 Check(classify({"confirmed","applied","attempted","reserved","requested"})==r::Decision::Terminal);
 Check(classify({"requested","reserved","cancelled"})==r::Decision::Terminal);
 Check(classify({"requested","reserved","attempted","applied","checkpointed"})==r::Decision::Ambiguous);
 Check(classify({"requested","reserved","attempted","applied","checkpointed","confirmed"})==r::Decision::Terminal);
 Check(classify({"requested","reserved","attempted","rolledback"})==r::Decision::Terminal);
 Check(classify({"requested","reserved","attempted","applied","rolledback"})==r::Decision::Terminal);
 Check(classify({"requested","reserved","rolledback"})==r::Decision::Invalid);
 Check(classify({"requested","reserved","checkpointed"})==r::Decision::Invalid);
 Check(classify({"requested","reserved","attempted","applied","checkpointed","rolledback"})==r::Decision::Invalid);
 using D=r::Decision;using A=r::RestoredAction;
 Check(r::AfterRestore(D::CancelBeforeApply,false,false,false,false)==A::Cancel);
 Check(r::AfterRestore(D::CancelBeforeApply,true,true,false,false)==A::Fence);
 for(bool saved:{false,true})for(bool applied:{false,true})for(bool checkpointed:{false,true})Check(r::AfterRestore(D::Ambiguous,false,saved,applied,checkpointed)==A::Fence);
 Check(r::AfterRestore(D::Ambiguous,true,false,false,false)==A::Rollback);
 Check(r::AfterRestore(D::Ambiguous,true,false,true,false)==A::Rollback);
 Check(r::AfterRestore(D::Ambiguous,true,true,true,false)==A::Confirm);
 Check(r::AfterRestore(D::Ambiguous,true,true,true,true)==A::Confirm);
 Check(r::AfterRestore(D::Ambiguous,true,true,false,false)==A::Fence);
 Check(r::AfterRestore(D::Ambiguous,true,false,true,true)==A::Fence);
 Check(r::AfterRestore(D::Invalid,true,false,true,false)==A::Fence);
 {auto requested=Record("requested"),cancelled=Record("cancelled");cancelled.allocation={};const r::Record chain[]{requested,cancelled};Check(r::Classify(chain)==r::Decision::Terminal);}
 for(const auto phases:{std::vector<const char*>{}, {"reserved"},{"requested","requested"},{"requested","attempted"},{"requested","reserved","applied"},{"requested","confirmed"},{"requested","reserved","attempted","cancelled"},{"requested","reserved","attempted","applied","confirmed","cancelled"}}){std::vector<r::Record> chain;for(auto p:phases)chain.push_back(Record(p));Check(r::Classify(chain)==r::Decision::Invalid);}
 for(unsigned field=0;field<7;++field){auto a=Record("requested"),b=Record("reserved");if(field==0)b.world=K(6);if(field==1)b.player=K(6);if(field==2)b.request=K(6);if(field==3)b.offer=K(6);if(field==4)b.incarnation=3;if(field==5)b.generation=136;if(field==6)b.phase="invented";const r::Record chain[]{a,b};Check(r::Classify(chain)==r::Decision::Invalid);}
 {auto a=Record("requested"),b=Record("reserved"),c=Record("attempted");c.allocation=K(6);const r::Record chain[]{a,b,c};Check(r::Classify(chain)==r::Decision::Invalid);}
 for(const auto value:{"0","-1","01","2x","9007199254740992","18446744073709551616",""})Check(!r::Integer(value));
 Check(r::Integer("9007199254740991").has_value());Check(!r::Decode("x",std::string(1025,'x')));
 {
  namespace sale=stonks::clientproperties::release_recovery;
  const sale::Record intent{K(1),K(2),K(3),K(4),2,"intent"};
  const auto make=[&](const char* phase){auto copy=intent;copy.phase=phase;return copy;};
  const auto classifySale=[&](std::initializer_list<const char*> phases){std::vector<sale::Record> records;for(auto phase:phases)records.push_back(make(phase));return sale::Classify(records);};
  using S=sale::Decision;using T=sale::Action;
  Check(classifySale({"intent"})==S::Pending);Check(classifySale({"intent","checkpointed"})==S::Checkpointed);
  Check(classifySale({"released","intent","checkpointed"})==S::Terminal);Check(classifySale({"intent","cancelled"})==S::Terminal);
  for(auto phases:{std::vector<const char*>{},{"checkpointed"},{"intent","released"},{"intent","intent"},{"intent","checkpointed","cancelled"},{"intent","released","cancelled"},{"intent","wrong"}}){std::vector<sale::Record> records;for(auto phase:phases)records.push_back(make(phase));Check(sale::Classify(records)==S::Invalid);}
  for(auto decision:{S::Pending,S::Checkpointed,S::Terminal,S::Invalid})for(bool owned:{false,true})Check(sale::AfterRestore(decision,false,owned)==T::Fence);
  Check(sale::AfterRestore(S::Pending,true,true)==T::Cancel);Check(sale::AfterRestore(S::Checkpointed,true,true)==T::Fence);
  Check(sale::AfterRestore(S::Pending,true,false)==T::Release);Check(sale::AfterRestore(S::Checkpointed,true,false)==T::Release);
  for(unsigned field=0;field<5;++field){auto other=make("checkpointed");if(field==0)other.world=K(8);if(field==1)other.player=K(8);if(field==2)other.request=K(8);if(field==3)other.allocation=K(8);if(field==4)other.incarnation=3;const sale::Record records[]{intent,other};Check(sale::Classify(records)==S::Invalid);}
  for(auto phase:{"intent","checkpointed","released","cancelled"}){
   const auto basename=r::Hex(intent.world)+"-"+r::Hex(intent.player)+"-2-"+r::Hex(intent.request)+"-"+phase+".npr";
   const auto bytes="NPR1\n"+r::Hex(intent.world)+"\n"+r::Hex(intent.player)+"\n2\n"+r::Hex(intent.request)+"\n"+r::Hex(intent.allocation)+"\n"+phase+"\n";
   Check(sale::Decode(basename,bytes).has_value());Check(!sale::Decode(basename,bytes+"extra"));Check(!sale::Decode(basename,bytes.substr(0,bytes.size()-1)));Check(!sale::Decode("wrong.npr",bytes));
  }
  Check(!sale::Decode("x",std::string(1025,'x')));
 }
 std::cout<<"PASS "<<checks<<" property journal and verified restore policy checks; no native runtime claim\n";
}
