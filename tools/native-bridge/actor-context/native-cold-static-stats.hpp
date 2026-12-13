// Public diagnostics only; native graph ownership stays in the implementation.
#pragma once
#include <string>

namespace stonks::actorcontext::fieldcontext::coldstatics {
struct Stats {
 unsigned scripts=0,scriptHoles=0,codeObjects=0,metadataSlots=0;
 unsigned graphNodes=0,arrays=0,objects=0,scriptRefs=0,edges=0;
 int failingValueKind=-1,failingNodeIndex=-1,failingArrayIndex=-1;
 std::string failingFieldName;
 std::string rootResourceSummary;
 unsigned rootPointerCount=0;std::string rootPointerFields;
 unsigned repairedStatics=0,repairedBindings=0,repairedScopes=0,repairedParents=0;
 unsigned constructorFlagsPreserved=0,runtimeContainerEdges=0,borrowedRefValues=0;
 unsigned lazyMetadataChanges=0,anchoredLazyStatics=0;bool metadataRestored=false,cacheRestored=false,sourceVerified=false;
 bool processMustDispose=true,wholeActorReady=false,fullAliasIsolation=false;
 const char* stage="unprepared";
};
}
