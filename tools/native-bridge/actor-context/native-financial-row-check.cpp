#include "native-financial-row-policy.hpp"
#include "native-context-resource-snapshot.hpp"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace stonks::actorcontext::resources;
using namespace stonks::actorcontext::resources::detail;
static unsigned checks=0;
static void Check(bool value){++checks;if(!value){std::fprintf(stderr,"financial metadata check %u failed\n",checks);std::exit(1);}}
int main(){
 Check(CloneEligible(1,0));Check(CloneEligible(2,6));Check(CloneEligible(INT_MAX,15));
 Check(!CloneEligible(0,6));Check(!CloneEligible(-1,6));Check(!CloneEligible(INT_MIN,6));Check(!CloneEligible(1,0x00ffffff));
 // VOID is excluded by exact clone predicate, ordinary Undefined is retained.
 Check(CloneEligible(1,5));Check(CloneEligible(1,0xffffffff));
 Check(FinancialOrdinaryPath(0,100,200,300,100,200,300));Check(!FinancialOrdinaryPath(29,100,200,300,100,200,300));Check(!FinancialOrdinaryPath(3,100,200,300,100,200,300));Check(!FinancialOrdinaryPath(1,100,200,300,100,200,300));Check(!FinancialOrdinaryPath(0,101,200,300,100,200,300));Check(!FinancialOrdinaryPath(0,100,201,300,100,200,300));Check(!FinancialOrdinaryPath(0,100,200,301,100,200,300));Check(!FinancialOrdinaryPath(0,100,200,0,100,200,0));
 std::vector<int> keys{3,7,11},same{11,3,7},hidden{3,7},foreign{3,7,13},duplicate{3,7,7};
 Check(CompleteVisible(3,keys,same));Check(!CompleteVisible(3,keys,hidden));Check(!CompleteVisible(3,keys,foreign));Check(!CompleteVisible(3,keys,duplicate));Check(!CompleteVisible(3,duplicate,same));Check(!CompleteVisible(4,keys,same));Check(CompleteVisible(0,{},{}));
 std::vector<int> eleven;for(int i=0;i<11;++i)eleven.push_back(i);auto twelve=eleven;twelve.push_back(999);
 Check(CompleteVisible(11,eleven,eleven));Check(!CompleteVisible(12,twelve,eleven)); // hidden method/resource
 Check(CompleteVisibleCount(eleven,11,true));Check(!CompleteVisibleCount(twelve,11,true));Check(!CompleteVisibleCount(eleven,11,false));Check(!CompleteVisibleCount(duplicate,3,true));Check(CompleteVisibleCount({},0,true));
 Check(FinancialMember(0,"p0")==0);Check(FinancialMember(0,"od")==10);Check(FinancialMember(1,"n")==0);Check(FinancialMember(1,"m")==6);Check(FinancialMember(0,"n")==3);Check(FinancialMember(2,"n")==UINT_MAX);Check(FinancialMember(1,"p")==UINT_MAX);Check(FinancialMember(0,"P0")==UINT_MAX);
 for(unsigned i=0;i<LoanNames.size();++i)Check(FinancialMember(0,LoanNames[i])==i);
 for(unsigned i=0;i<BondNames.size();++i)Check(FinancialMember(1,BondNames[i])==i);
 FinanceBudget budget;Check(budget.Node(FinanceMaxDepth));Check(!budget.Node(FinanceMaxDepth+1));Check(budget.Slots(FinanceMaxSlots));Check(!budget.Slots(1));Check(budget.Rows(FinanceMaxRows));Check(!budget.Rows(1));Check(budget.Bytes(FinanceMaxBytes));Check(!budget.Bytes(1));
 for(unsigned i=0;i<FinanceMaxCalls;++i)if(!budget.Call())std::abort();Check(!budget.Call());
 FinanceBudget nodes;for(unsigned i=0;i<FinanceMaxNodes;++i)if(!nodes.Node(0))std::abort();Check(!nodes.Node(0));
 FinancialRowsResult result;Check(result.roots[0].index==0&&result.roots[1].index==1);Check(!result.stable&&!result.completeMetadata&&!result.clonePermission&&!result.ownershipComplete&&!result.wholeActorReady&&!result.worldContinuation&&!result.savePermission);
 std::printf("%u financial clone-predicate/schema/completeness/budget/permission DATA checks PASS; no native execution\n",checks);
}
