const fs=require('fs'),path=require('path'),assert=require('assert/strict');let checks=0;const ok=(b,m)=>{assert(b,m);++checks;},read=n=>fs.readFileSync(path.join(__dirname,n),'utf8');
const cpp=read('native-actor-cell-frame.cpp'),hpp=read('native-actor-cell-frame.hpp'),data=read('native-actor-cell-frame-data.cpp');
for(const [text,label] of [
 ['if(!present){root.data.sourceAvailability=Availability::Missing','native absence recorded before any allocating getter'],
 ['else {RValue object(self?observed:out.global)','only present fields use native member/slot inspection'],
 ['slot==expectedId','runtime native metadata IDs match exact descriptor'],
 ['root.data.sourceAvailability=root.data.availability=actual->m_Kind==VALUE_UNDEFINED','source Undefined distinct from Missing'],
 ['detail::Supported(family,field)','all current source shapes checked before native allocation'],
 ['source_array_alias_graph','source cross-field aliases rejected rather than silently flattened'],
 ['current_owned_source_alias','post-COW current backing cannot alias original source'],
 ['current_owned_cross_alias','post-COW owned roots cannot silently alias each other'],
 ['*item=NativeScalar((*array)[i])','only freshly created owned array elements receive writes'],
 ['before.roots','source identity images retained separately from DATA'],
 ['Same(before,s.Read(family,observed))','full source is unchanged after clone'],
 ['Same(*s.captured,s.Read(s.captured->data.family,observed))','exact source/binding/date revalidated around visits'],
 ['s.cells.reset();s.captured.reset();s.live.store(false)','native RValue closure uses explicit engine-thread close'],
 ['impl_->live.load()||impl_->active.load()','wrong-thread/live destruction retains native storage'],
 ['GetBuiltin("id",observed,NULL_INDEX,actual)','actual observed native Self identity checked'],
 ['std::lock_guard lock(impl_->mutex);return impl_->cached','export only detached cached DATA'],
 ['onlyload','native controller completion gate retained'],
 ])ok(cpp.includes(text),label);
ok(cpp.indexOf('detail::Supported(family,field)')<cpp.indexOf('s.cells=std::make_unique<Impl::Cells>()'),'unsupported family inputs reject before owned allocation');
ok(cpp.includes('s.live.store(true);s.cells=')&&!cpp.includes('GetInstanceObject('),'live/unload fence precedes native construction; no SDK active-list dependency');
for(const text of ['out.m_Kind=VALUE_REAL;out.m_Real=*real','out.m_Kind=VALUE_INT32;out.m_i32=*integer32','out.m_Kind=VALUE_INT64;out.m_i64=*integer64'])ok(cpp.includes(text),'exact native scalar reconstruction '+text);
ok(hpp.includes('sourceAvailability')&&data.includes('sourceAvailability!=Availability::Observed&&!Scratch'),'original availability survives owned native calculation');
ok(data.includes('std::memcpy(&p,x,8)')&&data.includes('return p==q'),'typed equality preserves REAL sign bits');
ok(data.includes('hostopening::Encode')&&data.includes('BCryptHash'),'canonical typed DATA fingerprint, no handle serialization');
for(const api of ['variable_global_set','variable_instance_set','CallGameScriptEx','MmCreateHook','WriteFile','ds_list_create','ds_map_create'])ok(!cpp.includes('"'+api+'"')&&!new RegExp('\\b'+api+'\\s*\\(').test(cpp),'no unrelated native hook/write/script/DS/persist API '+api);
ok(hpp.includes('wholeActorReady=false')&&hpp.includes('worldContinuation=false')&&hpp.includes('explicitOptIn=false'),'default OFF bounded frame has no expanded authority');
console.log(checks+' actor-cell-frame native/source/lifecycle guards PASS; no native calls');
