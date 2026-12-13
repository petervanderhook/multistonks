// Read-only paired load entry plus outcome-observer composition guards.
const fs=require('fs'),path=require('path'),cp=require('child_process'),assert=require('assert/strict');
const proof=JSON.parse(cp.execFileSync(process.execPath,[path.join(__dirname,'check-native-load-guard.cjs')],{encoding:'utf8'}));let checks=proof.checks;
const cpp=fs.readFileSync(path.join(__dirname,'native-multiplayer-load-guard.cpp'),'utf8'),hpp=fs.readFileSync(path.join(__dirname,'native-multiplayer-load-guard.hpp'),'utf8');
const ck=(value,label)=>{assert(value,label);++checks;};
for(const row of proof.rows){ck(cpp.includes(row.sha256),'actual whole original loadgame body hash in product');ck(row.bytes===0xa14,'exact native full body length');}
ck(hpp.includes('AllowPath={},ObserveOutcome={}'),'existing constructor calls retain default empty observer');
ck(hpp.includes('std::function<void(std::string_view actualNativePath,bool originalReturned)>'),'fixed trusted outcome contract');
const start=cpp.indexOf('RValue& NativeMultiplayerLoadGuard::Dispatch('),end=cpp.indexOf('bool NativeMultiplayerLoadGuard::CanShutdown()',start);const dispatch=cpp.slice(start,end);
ck((dispatch.match(/s->original\(self,other,result,argc,args\)/g)||[]).length===1,'one actual original call');
ck(dispatch.includes('std::array<char,MaxPathBytes> copiedPath{};std::size_t copiedSize=0;'),'bounded owned stack path, no retained RValue');
ck(dispatch.indexOf('std::memcpy(copiedPath.data(),path->data(),path->size())')<dispatch.indexOf('allowed=s->allowPath(*path)'),'actual path frozen before permission callback');
ck(dispatch.includes('const bool mpOnly=s->mpOnly.load();bool allowed=!mpOnly;'),'existing SP pass-through policy');
ck(dispatch.includes('GetCurrentThreadId()!=s->thread||lease.depth!=1'),'existing MP thread/nesting permission boundary');
ck(dispatch.includes('ObservePermittedLoad(mpOnly,allowed,GetCurrentThreadId()==s->thread,lease.depth,copiedSize!=0,static_cast<bool>(s->observeOutcome))'),'all exact permission/thread/path predicates required');
ck(dispatch.includes('return detail::ForwardNativeLoadObserved(allowed,observe,'),'tested helper owns actual original/abort order');
ck(dispatch.includes('s->observeOutcome(std::string_view(copiedPath.data(),copiedSize),returned)'),'only copied actual path and outcome forwarded');
const p=hpp.indexOf('template<class Original,class Rejected,class Outcome>'),q=hpp.indexOf('\n}',p),helper=hpp.slice(p,q);
ck(helper.indexOf('if(!allowed)return rejected();')<helper.indexOf('} post{outcome,observe};'),'denied calls construct no observer post');
ck(helper.includes('~Post()noexcept{if(enabled)try{callback(returned);}catch(...) {}}'),'observer exceptions cannot replace original output/unwind');
ck(helper.includes('decltype(auto) output=original();post.returned=true;return output;'),'normal flag only after actual original normal return; result ref kept');
ck(hpp.includes('mpOnly&&allowed&&onThread&&depth==1&&copiedPath&&callback'),'SP/unrelated/nested loads not observed');
ck(cpp.includes('~Lease(){--s->calls;}')&&dispatch.includes('lease{s};'),'native-call lease remains active through outcome callback');
ck((cpp.match(/observeOutcome=\{\}/g)||[]).length===2,'outcome cleared with existing callbacks on shutdown/retained state destructor');
ck(!dispatch.includes('CallBuiltin')&&!dispatch.includes('CallGameScript')&&!dispatch.includes('variable_global_set')&&!dispatch.includes('variable_instance_set'),'outcome dispatch adds no engine/native state writes or script calls');
ck(hpp.includes('Neither proves async load')&&hpp.includes('after_save_load completion'),'historical return never described as completion permission');
console.log(checks+' paired native load-entry/outcome/lifetime source checks PASS; no native loads or game files changed');
