// Read-only qualification of the disposable full-Create diagnostic.
// Uses original assets and tracked source only. No game/native calls or factory grant.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const dir=__dirname,bridge=path.resolve(dir,'..'),sha=b=>crypto.createHash('sha256').update(b).digest('hex');
const files={GOG:path.join(bridge,'.local/original-assets/gog-0.11.0.3/STONKS-9800.exe'),Steam:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe'};
for(let i=2;i<process.argv.length;i+=2){
 const name=process.argv[i]==='--gog'||process.argv[i]==='--GOG'?'GOG':process.argv[i]==='--steam'||process.argv[i]==='--Steam'?'Steam':null;
 assert(name&&process.argv[i+1],'Use --gog EXE --steam EXE');files[name]=process.argv[i+1];
}
const specs=[
 {edition:'GOG',pin:'FullCreateGog',text:'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',
  create:0x1bc75c0,length:135160,hash:'66ab6e67c10b549e904fef3840de24902f9c94a06e5adfb8628449ed1a4ff9b3',
  menu:0x20d51a0,menuEnd:0x20d69c8,menuHash:'eecda166e7f2c6d96cd0ca1dc4d51d21a187f7f438b43ee3457638cfb9e36749',
  loadCopy:0x20d62f4,loadRecord:0x3906478,loadInit:0xf1900,loadLiteral:0x2cf68f5,
  compareSetup:0x1bcb5b9,compareRecord:0x38fe118,compareInit:0xd8580,compareLiteral:0x2cf60db,
  stringConstructor:0x22d6ef0,equality:0x100630,comparison:0x22efeb0,menuExitBranch:0x20d612d,menuCleanup:0x20d692a},
 {edition:'Steam',pin:'FullCreateSteam',text:'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',
  create:0x1bfa6e0,length:135288,hash:'11f2f43db738356b530ac629ea92fc0dd96752d2e9dd59c0ec1688f2045a37db',
  menu:0x21058b0,menuEnd:0x21070d8,menuHash:'142e49e966f42ed11b0e3c22d31bd9e6af13a4f26c374909cf72481562ad2b03',
  loadCopy:0x2106a04,loadRecord:0x394b378,loadInit:0xf4480,loadLiteral:0x2d2f025,
  compareSetup:0x1bfe6f2,compareRecord:0x3942e88,compareInit:0xdb3d0,compareLiteral:0x2d2e94e,
  stringConstructor:0x2307600,equality:0x1031b0,comparison:0x23205c0,menuExitBranch:0x210683d,menuCleanup:0x210703a}
];
const owners=path.join(bridge,'actor-initialization');
const opening=fs.readFileSync(path.join(owners,'native-host-opening.cpp'),'utf8');
// Independent routine identities/spans; hashes must match the installed
// original image, not a private dump or a generated report.
const perkSpecs=[
 ['trait_set_selected',0x84b770,0x858d50,1247],
 ['trait_is_selected',0x84bc50,0x859230,1390],
 ['trait_get_definition',0x84a0c0,0x8576a0,1187],
 ['get_traits',0x84f480,0x85ca60,982],
 ['trait_apply_effects',0x83a070,0x847650,6417],
 ['trait_count_selected',0x84c1c0,0x8597a0,2022],
 ['trait_evaluate_callable',0x837c80,0x845260,512],
 ['anon@1291@trait_lock_by_achievement@get_traits',0x838ae0,0x8460c0,351],
 ['get_global_achivka_level',0x33b880,0x33e410,395]
];
const perkPins=perkSpecs.map(([name,gog,steam,bytes])=>{
 const row=opening.match(new RegExp(`\\{"${name}",\\s*(0x[0-9a-f]+),\\s*(0x[0-9a-f]+),\\s*(\\d+),\\s*"([0-9a-f]{64})",\\s*"([0-9a-f]{64})"\\}`,'i'));
 assert(row,`tracked fixed ${name} pin`);assert.deepEqual(row.slice(1,4).map(Number),[gog,steam,bytes]);
 return {name,gog,steam,bytes,gogHash:row[4],steamHash:row[5]};
});
const setupSpecs=[['SelectionUiSetup',0x1e94f56,0x1ec7936,490],['NativeAssignIntAsReal',0xfcfa0,0xffb20,77]];
const setupPins=setupSpecs.map(([name,gog,steam,bytes])=>{
 const row=opening.match(new RegExp(`\\{"${name}",\\s*(0x[0-9a-f]+),\\s*(0x[0-9a-f]+),\\s*(\\d+),\\s*"([0-9a-f]{64})",\\s*"([0-9a-f]{64})"\\}`,'i'));
 assert(row,`tracked native UI setup ${name}`);assert.deepEqual(row.slice(1,4).map(Number),[gog,steam,bytes]);
 return {name,gog,steam,bytes,gogHash:row[4],steamHash:row[5]};
});
const pins=fs.readFileSync(path.join(dir,'native-full-create-pins.inc'),'utf8'),editions=[];
const rootPins=fs.readFileSync(path.join(dir,'native-root-array-pins.inc'),'utf8');
for(const s of specs){
 const b=fs.readFileSync(files[s.edition]);assert.equal(b.toString('ascii',0,2),'MZ');
 const p=b.readUInt32LE(60);assert.equal(b.toString('binary',p,p+4),'PE\0\0');assert.equal(b.readUInt16LE(p+4),0x8664);
 const optional=p+24;assert.equal(b.readUInt16LE(optional),0x20b);assert.equal(b.readBigUInt64LE(optional+24),0x140000000n);
 const table=optional+b.readUInt16LE(p+20),sections=[];
 for(let i=0;i<b.readUInt16LE(p+6);i++){const q=table+40*i;sections.push({name:b.toString('ascii',q,q+8).replace(/\0/g,''),r:b.readUInt32LE(q+12),n:b.readUInt32LE(q+16),o:b.readUInt32LE(q+20)});}
 const raw=(r,n)=>{const section=sections.find(x=>r>=x.r&&r+n<=x.r+x.n);assert(section,'Require original file-backed span');return b.subarray(section.o+r-section.r,section.o+r-section.r+n);};
 const text=sections.find(x=>x.name==='.text');assert(text);assert.equal(sha(raw(text.r,text.n)),s.text,'supported original .text');
 const rip=(at,disp,length)=>at+length+raw(at+disp,4).readInt32LE();
 const call=(at,target)=>{assert.equal(raw(at,1)[0],0xe8);assert.equal(rip(at,1,5),target);};
 const pre=pins.match(/constexpr Pin FullPreCreate\s*\{\s*"gml_Object_o_control_PreCreate_0",\s*(0x[0-9a-f]+),\s*(0x[0-9a-f]+),\s*(\d+),\s*"([0-9a-f]{64})",\s*"([0-9a-f]{64})"\s*\};/i);
 assert(pre,'full native PreCreate pin');assert.deepEqual(pre.slice(1,4).map(Number),[0x1f75310,0x1fa7cf0,178]);
 const preAt=s.edition==='Steam'?0x1fa7cf0:0x1f75310;
 assert.equal(sha(raw(preAt,178)),pre[s.edition==='Steam'?5:4]);assert.equal(raw(preAt+177,1)[0],0xc3);
 assert.equal(raw(preAt+0x87,8).toString('hex'),'33c089460c488906','PreCreate assigns native REAL0');
 // The one reserved runtime field uses the runner's exact bootstrap operation.
 // These are independently checked bodies; the bootstrap is a prefix only.
 const steam=s.edition==='Steam',delta=steam?0x30710:0;
 for(const [name,gog,steamRva,length] of [['rootArrayEntry',0x22b7da0,0x22e84b0,12],['rootArrayCreate',0x2307940,0x2338050,206]]){
  const row=rootPins.match(new RegExp(`\\{"${name}",\\s*(0x[0-9a-f]+),\\s*(0x[0-9a-f]+),\\s*(\\d+),\\s*"([0-9a-f]{64})",\\s*"([0-9a-f]{64})"\\}`,'i'));
  assert(row,'complete root array body pin '+name);assert.deepEqual(row.slice(1,4).map(Number),[gog,steamRva,length]);
  assert.equal(sha(raw(steam?steamRva:gog,length)),row[steam?5:4]);
 }
 assert.equal(raw(steam?0x22e84b0:0x22b7da0,12).toString('hex'),'4863c248c1e00448034108c3','native array entry is a contiguous16B allocation-free leaf');
 for(const [name,start,length] of [['object_add',0x22b7680,145],['object_container_bootstrap',0x22f16a1,61]]){
  const row=pins.match(new RegExp(`\\{"${name}",\\s*(0x[0-9a-f]+),\\s*(0x[0-9a-f]+),\\s*(\\d+),\\s*"([0-9a-f]{64})",\\s*"([0-9a-f]{64})"\\}`,'i'));
  assert(row,'tracked runtime bootstrap pin');assert.deepEqual(row.slice(1,4).map(Number),[start,start+0x30710,length]);
  assert.equal(sha(raw(start+delta,length)),row[steam?5:4]);
  if(name==='object_add')assert.equal(raw(start+delta+length-1,1)[0],0xc3,'complete native object-add return');
 }
 const boot=0x22f16a1+delta;
 assert.equal(raw(boot+0x24,6).toString('hex'),'4533c94c8bc0','native zero flags and actual container argument');
 assert.equal(rip(boot+0x1d,3,7),steam?0x359e988:0x355a908,'separate process container singleton');
 assert.equal(rip(boot+0x31,3,7),steam?0x359e980:0x355a900,'bootstrap receiver is genuine Global');
 const reserved=Buffer.from('@@ObjectContainer@@\0');assert.deepEqual(raw(rip(boot+0x2a,3,7),reserved.length),reserved);
 call(boot+0x38,0x22b7680+delta);
 const body=raw(s.create,s.length);assert.equal(sha(body),s.hash,'complete edition-specific constructor');
 const declaration=pins.match(new RegExp(`constexpr Pin ${s.pin}\\s*\\{\\s*"gml_Object_o_control_Create_0",\\s*(0x[0-9a-f]+),\\s*(0x[0-9a-f]+),\\s*(\\d+),\\s*"([0-9a-f]{64})",\\s*"([0-9a-f]{64})"\\s*\\};`,'i'));
 assert(declaration,'tracked full-body pin declaration');assert.deepEqual(declaration.slice(1).map((x,i)=>i<3?Number(x):x.toLowerCase()),[s.create,s.create,s.length,s.hash,s.hash]);
 const menu=raw(s.menu,s.menuEnd-s.menu);assert.equal(sha(menu),s.menuHash,'complete native menu EndStep2');assert.equal(menu.at(-1),0xc3,'native normal return');
 assert.equal(raw(s.menuExitBranch,2).toString('hex'),'0f84');assert.equal(rip(s.menuExitBranch,2,6),s.menuCleanup,'non-departing menu exits to cleanup');
 assert.equal(raw(s.loadCopy,3).toString('hex'),'488d05');assert.equal(rip(s.loadCopy,3,7),s.loadRecord,'new-game load source');
 assert.equal(raw(s.compareSetup,3).toString('hex'),'488d15');assert.equal(rip(s.compareSetup,3,7),s.compareRecord,'Create comparison source');
 const initializers=[];
 for(const [at,record,literal] of [[s.loadInit,s.loadRecord,s.loadLiteral],[s.compareInit,s.compareRecord,s.compareLiteral]]){
  // The source-proved 23-byte prefix reaches the string constructor. This is
  // explicitly a prefix, not a guessed complete CRT initializer/function span.
  assert.equal(raw(at,7).toString('hex'),'4883ec28488d15');assert.equal(rip(at+4,3,7),literal);
  assert.equal(raw(at+11,3).toString('hex'),'488d0d');assert.equal(rip(at+11,3,7),record);call(at+18,s.stringConstructor);
  assert.equal(raw(literal,1)[0],0,'empty readonly character literal');initializers.push({at,record,literal,prefixBytes:23,prefixSha256:sha(raw(at,23))});
 }
 // Complete 126-byte native string constructor: both exits store STRING kind1.
 const stringBody=raw(s.stringConstructor,126);assert.equal(stringBody.subarray(0x53,0x5a).toString('hex'),'c7470c01000000');
 assert.equal(stringBody.subarray(0x71,0x78).toString('hex'),'c7470c01000000');assert.equal(stringBody[0x64],0xc3);assert.equal(stringBody[0x7d],0xc3);
 call(s.equality+0xf,s.comparison);assert.equal(raw(s.equality+0x16,3).toString('hex'),'0f94c0');assert.equal(raw(s.equality+0x1d,1)[0],0xc3);
 const perks=perkPins.map(pin=>{const rva=steam?pin.steam:pin.gog,hash=steam?pin.steamHash:pin.gogHash;
  assert.equal(sha(raw(rva,pin.bytes)),hash,`complete original ${pin.name}`);assert.equal(raw(rva+pin.bytes-1,1)[0],0xc3,'complete native routine return');
  return {name:pin.name,rva,bytes:pin.bytes,sha256:hash};
 });
 const saveCall=steam?0x87ac67:0x86d687;call(saveCall,steam?0xcdd430:0xccc360);
 call(steam?0x87abc3:0x86d5e3,steam?0x9dc770:0x9ce220);
 call(steam?0x8461a5:0x838bc5,steam?0x33e410:0x33b880);
 const uiSetup=setupPins.map(pin=>{const rva=steam?pin.steam:pin.gog,hash=steam?pin.steamHash:pin.gogHash;
  assert.equal(sha(raw(rva,pin.bytes)),hash,'original native '+pin.name);return {name:pin.name,rva,bytes:pin.bytes,sha256:hash};});
 const reset=uiSetup[0].rva,emptyRecord=steam?0x3947bd8:0x39029a8;
 for(const [name,offset] of [['t_descr',0],['t_bonus',58],['money_plus',116],['money_debt',169],['t_bonus_rep',397]]){
  const at=reset+offset;assert.equal(raw(at,2).toString('hex'),'8b15');const metadata=rip(at,2,6);
  const literal=Number(raw(metadata-8,8).readBigUInt64LE()-0x140000000n),expected=Buffer.from(name+'\0');
  assert.deepEqual(raw(literal,expected.length),expected,'exact native reset receiver field');
 }
 for(const offset of [27,85]){assert.equal(raw(reset+offset,3).toString('hex'),'488d15');assert.equal(rip(reset+offset,3,7),emptyRecord);}
 for(const offset of [42,100])call(reset+offset,steam?0xffa90:0xfcf10);
 for(const offset of [143,196,465])assert.equal(raw(reset+offset,2).toString('hex'),'33d2','native integer zero argument');
 for(const offset of [153,206,470])call(reset+offset,steam?0xffb20:0xfcfa0);
 assert.equal(raw(reset+311,5).toString('hex'),'ba07000000','seven reputation entries');call(reset+460,steam?0x24b9d0:0x248e40);
 // Qualify the native static empty STRING copied to t_descr/t_bonus. Its
 // original CRT entry reaches the already-qualified STRING constructor.
 const textBytes=raw(text.r,text.n),emptyInitializers=[];
 for(let i=11;i<textBytes.length-12;i++)if(textBytes[i]===0x48&&textBytes[i+1]===0x8d&&textBytes[i+2]===0x0d
   &&text.r+i+7+textBytes.readInt32LE(i+3)===emptyRecord&&textBytes.subarray(i-11,i-7).toString('hex')==='4883ec28'
   &&textBytes.subarray(i-7,i-4).toString('hex')==='488d15'&&textBytes[i+7]===0xe8){
  const at=text.r+i,literal=at+textBytes.readInt32LE(i-4);assert.equal(raw(literal,1)[0],0);call(at+7,s.stringConstructor);
  emptyInitializers.push({rva:at-11,bytes:23,sha256:sha(raw(at-11,23))});
 }
 assert.equal(emptyInitializers.length,1,'one source native empty STRING initializer');
 editions.push({edition:s.edition,textSha256:s.text,constructor:{rva:s.create,bytes:s.length,sha256:s.hash},menu:{rva:s.menu,bytes:menu.length,sha256:s.menuHash},emptyStringInitializers:initializers,stringConstructor:{rva:s.stringConstructor,bytes:126,sha256:sha(stringBody)},perks,uiSetup,uiEmptyStringInitializers:emptyInitializers,openingSaveReturn:saveCall+5});
}
const root=fs.readFileSync(path.join(bridge,'src/bridge.cpp'),'utf8'),cpp=fs.readFileSync(path.join(dir,'native-field-context.cpp'),'utf8'),header=fs.readFileSync(path.join(dir,'native-field-context.hpp'),'utf8');
function between(source,start,end){const a=source.indexOf(start),b=source.indexOf(end,a+start.length);assert(a>=0&&b>a,'existing diagnostic boundary');return source.slice(a,b);}
function requireAll(source,tokens,label){assert(tokens.every(x=>source.includes(x)),label);}
const fresh=between(root,'bool DisposableFullCreateRequested()','bool HandleControllerLifecycleGate(');
requireAll(fresh,['native-full-create.enabled','STONKS_DEV_TEST_NAMESPACE','smoke-steam-','smoke-gog-','profile.parent_path()!=root.parent_path()/L"p"','FILE_ATTRIBUTE_REPARSE_POINT','name!=L"settings.ini"&&name!=L"stonks.9800"','catch(...){return false;}'],'explicit isolated clone/fresh native profile only');
const menu=between(root,'bool ObserveDisposableMenuRules(','void OnCode('),callAt=menu.indexOf('event.Call();'),markAt=menu.indexOf('gate.menuRulesReturned=true;');
requireAll(menu,['DisposableFullCreateRequested()','gml_Object_o_pc_menu_Step_2','0x21058b0u:0x20d51a0u','code->m_Functions->m_CodeFunction','CurrentLocalCharacter()','nativeHostOrigin->CurrentBinding()','"endpc","slot_picker_shown","gamemodecomp"','"variable_instance_get"','controllerLifecycleGate.frozen=true;'],'actual unused title event and Self preconditions');
assert.equal((menu.match(/event\.Call\(\);/g)||[]).length,1);assert(callAt>=0&&markAt>callAt,'mark only after normal original return');assert(menu.slice(callAt,markAt).includes('count("o_control")!=0'),'post-return controller absence');
const preEvent=between(root,'&&observedName&&std::strcmp(observedName,"gml_Object_o_control_PreCreate_0")==0){','if(gate.active&&gate.permitFullCreate&&!gate.Current().fullCreateConsumed');
requireAll(preEvent,['0x1fa7cf0u:0x1f75310u','gate.Current().fullCreateId=actual;anchor();','++gate.Current().fullPreCreateCalls;','gate.Current().fullPreCreateReturned=true;'],'natural pinned PreCreate for the same managed target');
assert.equal((preEvent.match(/event\.Call\(\);/g)||[]).length,1);
const createEvent=between(root,'&&observedName&&std::strcmp(observedName,"gml_Object_o_control_Create_0")==0){','if(gate.active&&gate.creating<2');
requireAll(createEvent,['gml_Object_o_control_Create_0','observed!=gate.observedCreate','gate.Current().fullCreateConsumed=true;','gate.fullCreateOnStack=true;','LeaveCreate','++gate.Current().fullCreateCalls;','__stonksmp_full_create_returned'],'actual natural Create event once per append-only attempt, with scope unwinding');assert.equal((createEvent.match(/event\.Call\(\);/g)||[]).length,1);
const create=between(cpp,'FullCreateProbeResult NativeFieldContext::ProbeCreateAtTitle','bool NativeFieldContext::CanShutdown');
requireAll(create,['for(const auto& pin:RootArrayPins)Need(Hash(base,pin,s.steam)','GetNamedRoutinePointer("array_create",&create)','base+Rva(RootArrayPins[1],s.steam)'],'complete source-qualified fresh root-array builtin and leaf');
const rootFill=between(cpp,'  void RefreshRoots(','  RValue GlobalField(');
requireAll(rootFill,['actualLength==length','roots.m_Pointer==freshBacking','arrayEntry(freshBacking,0)==first','end==start+(length-1)*sizeof(RValue)','Writable(first,length*sizeof(RValue))','bits[0]==0&&bits[1]==0','first[i].m_Flags==0'],'fresh REAL0 root span/endpoints and postfill flags verified');
const fillLoop=between(rootFill,'for(std::size_t i=0;i<length;++i){RValue value;','Call("variable_instance_set"');
assert(fillLoop.includes('first[i]=value;'),'preserve native COPY_RValue object GC barrier');
for(const forbidden of ['GetArrayEntry','GetArraySize','CallBuiltin','CallGameScript'])assert(!fillLoop.includes(forbidden),'no engine calls during fresh root fill '+forbidden);
requireAll(create,['Need(!s.Character()&&!s.Saved())','s.steam?FullCreateSteam:FullCreateGog','Hash(base,constructor,s.steam)','Hash(base,FullPreCreate,s.steam)','observedCreate->m_Functions->m_CodeFunction','"variable_struct_get_names"','RValue("load"),RValue("")','detail::GlobalAliasLease','"instance_create_depth"','if((compiledAttempted||allocated||out.spawnAttempted)&&(!out.retained||out.code!=Code::Completed))s.failed=true;'],'pinned native constructor scope with real empty-string branch and unsuccessful-attempt fence');
assert(create.indexOf("compiledStatics->Prewarm();")<create.indexOf("copy(rngBefore.data());"),"canonical metadata prewarm precedes RNG and cold witnesses");
requireAll(header,['bool shallowBorrowedSeed=false,wholeActorReady=false,worldContinuation=false;'],'single graph diagnostic is not whole-actor or world-continuation authority');
requireAll(root,['if(gate.frozen){if(!event.CalledOriginal())event.Override(true);return true;}','if(DisposableFullCreateRequested())gate.frozen=true;','if(DisposableFullCreateRequested()&&!controllerLifecycleGate.menuRulesReturned)return;'],'freeze later events and require natural menu derivation before experiment');
const fixed=between(opening,'DisposableGostartResult NativeHostOpening::RunDisposableGostart','bool NativeHostOpening::Arm(');
requireAll(fixed,['if(s.disposableAttempted)','if(s.ticket)','if(s.armed)','if(s.attempted)','MmGetHookTrampoline(s.module,hook.id)','s.Resolve(pin.name,s.steam?pin.steam:pin.gog)','DisposableHashMatches(','BeginDisposableOpeningSave(controller,global,id,retained?&retained->identity:nullptr,retained&&retained->deferUntilWarmup)','ProgramExit','s.disposableProgramActive=true','EndDisposableOpeningSave()','s.disposableProgramActive=false'],'existing owner custody, pinned fixed entries and closing diagnostic scope');
assert.equal((fixed.match(/hook\.original\(controller,controller,result,0,nullptr\)/g)||[]).length,1,'one owned original finalizer call');
requireAll(fixed,['value=="driver"||value=="debtor"','Number(limit)!=3','definitionCount!=19','condition->m_Kind!=VALUE_BOOL','KnownNativePerk(other)','expectNumber(member("money_plus"),0)','expectNumber(member("money_debt"),0)','expectSize(reps,7)','expectNumber(script(DisposableScript::CountSelected,{selection}),0)','yes.m_Kind=VALUE_BOOL','SetSelected,{selection,RValue(definition.id),yes}','IsSelected,{RValue(definition.id),selection}','GetTraits,{RValue(definition.id)}','retained?retained->selection.name:"MULTISTONKS PROBE"','characterselection::Birthday{6,15}','RValue("birthday_month"),RValue(static_cast<double>(expectedBirthday.month))','RValue("birthday_day"),RValue(static_cast<double>(expectedBirthday.day))'],'fixed real selection and accumulation, with unchanged legacy defaults and explicit retained selection');
requireAll(fixed,['expectNumber(builtin("ds_list_size",{carsAfter}),carCountBefore+(withPerks?1:0))','expectSize(loans,withPerks?1u:0u)','expectNumber(RValue(out.cashAfter),out.cashBefore+out.moneyPlus)','expectNumber(required(loan,"p0"),out.moneyDebt)','expectNumber(required(loan,"left"),36)','expectNumber(required(loan,"r"),0.03)','out.save.calls==1&&out.save.intent.has_value()&&!out.save.nativeSaveExecuted'],'native declared Driver/Debtor or explicit no-perk outcomes and deferred save');
requireAll(fixed,['key=="driver"','builtin("is_method",{*condition})','builtin("method_get_index",{*condition})','perkdraft::detail::BoundScriptIndex','predicate->m_Functions->m_ScriptFunction!=functions[static_cast<unsigned>(DisposableScript::AchievementPredicate)]','builtin("method_get_self",{*condition})','receiver.m_Pointer==global||receiverIsOriginal','receiverIsOriginal=receiver.m_Pointer==original.m_Pointer','s.ConstructedOriginal(retained->identity,controller,global,id)','required(receiver,"achievement_index")','script(DisposableScript::UnlockEvaluator,{*condition})','unlocked.m_Kind!=VALUE_BOOL||!flag(unlocked)','out.nativeUnlockPredicates!=(withPerks?1u:0u)||(withPerks&&!out.driverUnlockMatched)'],'native pure unlock predicate with exact bound closure and runtime result, without guessed Script indexes or forced unlocks');
requireAll(fixed,['for(const auto& pin:disposableUiSetup)','freshPlus.m_Kind!=VALUE_UNDEFINED','freshDebt.m_Kind!=VALUE_UNDEFINED','value.m_Kind!=VALUE_UNDEFINED&&(value.m_Kind!=VALUE_STRING||!text(value,1).empty())','setMember("t_descr",RValue(""))','setMember("t_bonus",RValue(""))','setMember("money_plus",RValue(0.0))','setMember("money_debt",RValue(0.0))','s.engine->GetArrayEntry(reps,i,value)','*value=RValue(0.0)','out.nativeUiSetupApplied=true'],'fixed native UI reset lowering only on unset fresh fields; existing constructor array retained');
assert(fixed.indexOf('expectNumber(script(DisposableScript::CountSelected,{selection}),0)')<fixed.indexOf('setMember("money_plus",RValue(0.0))'),'fresh empty selection required before setup writes');
const openingHeader=fs.readFileSync(path.join(owners,'native-host-opening.hpp'),'utf8');
requireAll(openingHeader,['wholeActorReady=false,spendable=false,worldContinuation=false','bool DisposableProgramActive()const noexcept;'],'diagnostic is not actor readiness or spendable authority');
requireAll(create,['__stonksmp_full_create_self','s.ObservedId(actual)==out.createdId','RunDisposableGostart(actual,owned,out.createdId)','RunRetainedGostart(actual,owned,out.createdId,*retainedOpening)','opening.selectedPerks==(retainedOpening&&retainedOpening->declaredCase==hostopening::RetainedOpeningCase::NativeNoPerks?0u:2u)','opening.selectionMatched&&opening.nameBirthdayMatched','opening.driverCarMatched&&opening.debtorLoanMatched','Need(opening.retainedCustodyReserved&&opening.retainedCustodyCompleted)'],'actual created Self and complete declared-case native result required');
requireAll(root,['fs::is_regular_file(gameDirectory/"native-full-opening.enabled")','fullOpening?hostOpening.get():nullptr','hostOpening->DisposableProgramActive()'],'separate explicit opening flag and nested observer quarantine');
const save=fs.readFileSync(path.join(owners,'native-save-evidence.cpp'),'utf8'),saveHeader=fs.readFileSync(path.join(owners,'native-save-evidence.hpp'),'utf8');
const profile=between(save,'void RequireDisposableProfile(','struct NativeSaveEvidence::Impl');
requireAll(profile,['native-full-create.enabled','native-full-opening.enabled','STONKS_DEV_TEST_NAMESPACE','FILE_ATTRIBUTE_REPARSE_POINT','name!=L"settings.ini"&&name!=L"stonks.9800"'],'both flags and fresh isolated profile required by existing save owner');
const defer=between(save,'RValue& DeferDisposableSave(','RValue StructField(');
requireAll(defer,['scope.result.calls!=1||self!=scope.controller||other!=scope.controller','0x86d68cu:0x87ac6cu','RequireDisposableIdentity(scope.controller,scope.global,scope.id,!scope.deferredConstruction)','argc!=3','prefix!="auto"','VALUE_UNDEFINED','DisposableSaveIntent','result=RValue();return result;'],'exact single source call and typed intent only');
assert(!/\b(?:Original|original)\s*\(/.test(defer),'diagnostic never invokes native save');
const begin=between(save,'DisposableSaveResult NativeSaveEvidence::BeginDisposableOpeningSave','DisposableSaveResult NativeSaveEvidence::EndDisposableOpeningSave');
assert(begin.indexOf('RequireDisposableProfile(')<begin.indexOf('s.disposableAttempted=true'),'ordinary absent opt-in cannot consume diagnostic attempt');
requireAll(begin,['s.state.load()||s.clientState.load()','Impl::owner!=&s','s.OwnSaveHook()','s.RequireDisposableIdentity(controller,global,id,!deferredConstruction)'],'no normal capture or overlapping save ownership');
requireAll(profile,['native-retained-characters.enabled'],'retained diagnostic requires separate explicit opt-in');
requireAll(fixed,['detail::CreationCustody::Valid(retained->identity)','s.retainedCustody.Reserve(retained->identity','s.retainedCustody.Close(retained->identity,completed)','if(!retained&&!s.retainedCustody.Empty())','if(s.retainedCustody.Active()||s.disposableProgramActive)'],'per-key opening custody, consumed history and overlap guard');
requireAll(begin,['s.retainedCustody.Reserve(*retainedCreation','scope.retainedCreation=*retainedCreation'],'independent save-owner custody for the same stable creation key');
const continuation=between(save,'bool NativeSaveEvidence::BeginRetainedExecution(','bool NativeSaveEvidence::Arm(');
requireAll(profile,['native-retained-continuation.enabled'],'continuation requires its own isolated-profile opt-in');
requireAll(continuation,['s.retainedCustody.MatchesCompleted(key,','RequireDisposableProfile(s.edition==hostopening::Edition::Steam,true,true,construction)','s.OwnRetainedSaveHooks()','s.RequireDisposableIdentity(controller,global,id,false)','s.retainedExecutionActive.store(true','out.attemptedSaveBoundary=out.saveBoundaries!=0','out.rejected=out.rejected||out.attemptedSaveBoundary','s.retainedExecution.reset()'],'completed exact custody and mandatory continuation closure, with no save success');
requireAll(profile,['native-retained-deferred.enabled'],'constructed warmup requires separate explicit deferred flag');
requireAll(openingHeader,['bool deferUntilWarmup=false;','RegisterRetainedConstruction(','BeginRetainedConstructionExecution('],'separate constructed lifecycle API, default off');
requireAll(continuation,['s.constructedCustody.Reserve(key,','s.constructedCustody.Close(key,true)','construction?s.retainedCustody.Contains(key)||!s.constructedCustody.MatchesCompleted(key,','scope.construction?s.retainedCustody.Contains(scope.identity)'],'constructor custody cannot replay a finalized or attempted finalizer');
requireAll(begin,['s.constructedCustody.MatchesCompleted(*retainedCreation,','s.retainedCustody.Contains(*retainedCreation)','deferredConstruction&&!s.OwnRetainedSaveHooks()'],'deferred finalizer save custody independently requires registered construction and full hook ownership');
requireAll(fixed,['s.constructedCustody.MatchesCompleted(retained->identity,','RValue(id),RValue("startgame2")','RValue(id),RValue("newday")','Number(onlyload)>=0||Number(s.Global("startmode"))!=1||Number(startgame2)!=1||Number(newday)!=0','constructed_creation_requires_deferred_finalizer'],'observed natural warmup and unchanged native selection sentinels precede finalization');
assert(fixed.indexOf('retained_natural_selection_boundary')<fixed.indexOf('BeginDisposableOpeningSave('),'deferred selection gate precedes all native selection/finalizer work');
const scriptDispatch=between(save,'template<unsigned Which>__declspec(noinline) static RValue& Script(','__declspec(noinline) static bool Writer(');
assert(scriptDispatch.indexOf('retainedExecutionActive.load')<scriptDispatch.indexOf('disposableActive.load'),'retained denial precedes opening deferral and all originals');
requireAll(scriptDispatch,['current->DenyRetainedSaveBoundary(Which)'],'every installed save script enters denial before native original');
requireAll(between(save,'[[noreturn]] void DenyRetainedSaveBoundary(','template<unsigned Which>'),['retainedSaveBoundaries.fetch_add(1','static_cast<int>(which)','throw std::runtime_error("retained_native_save_boundary")'],'denial records actual entry family and throws');
requireAll(save,['if(current&&current->disposableActive.load(std::memory_order_acquire))','return current->DeferDisposableSave(','current->disposableRejected.store(true);'],'unexpected save boundaries denied within the fixed scope');
requireAll(saveHeader.slice(saveHeader.indexOf('private:')),['friend class hostopening::NativeHostOpening;','BeginDisposableOpeningSave(','EndDisposableOpeningSave()'],'only existing opening owner can enter save defer');
const constructionRegistration=between(opening,'bool NativeHostOpening::RegisterRetainedConstruction(','bool NativeHostOpening::BeginRetainedConstructionExecution(');
requireAll(constructionRegistration,['s.saveEvidence->RegisterRetainedConstruction(controller,global,id,key)','RValue(id),RValue("__stonksmp_native_global_roots")','original->m_Kind!=VALUE_OBJECT','original->m_Pointer==global','owned->m_Pointer!=global','s.constructedOrigins.push_back({key,originalIdentity})'],'original receiver identity captured only under independent constructed custody and live preparation roots');
const originalIdentityLookup=between(opening,'std::uintptr_t ConstructedOriginal(','bool retainedExecutionActive=');
requireAll(originalIdentityLookup,['constructedCustody.MatchesCompleted(key,','origin.key==key','return origin.originalGlobalIdentity;'],'opaque original identity remains tied to exact constructed character');
assert(!/CallBuiltin|ToPointer|reinterpret_cast<[^>]*\*>/.test(originalIdentityLookup),'deferred original identity is never dereferenced or rewrapped');
const deferredReceiver=between(fixed,'const auto originalIdentity=s.ConstructedOriginal(','}else{');
assert(!deferredReceiver.includes('__stonksmp_native_global_roots'),'deferred unlock does not read released preparation roots');
const report={sourceOnly:true,nativeExecution:false,wholeActorReady:false,worldContinuation:false,scope:'Supported original Create/menu/perk bodies, native entry semantics and tracked disposable finalization/save boundaries only; not graph/effect confinement, persistence or playable multiplayer proof.',editions};
fs.mkdirSync(path.join(dir,'build'),{recursive:true});fs.writeFileSync(path.join(dir,'build/native-full-create-source.json'),JSON.stringify(report,null,2)+'\n');
console.log('Paired native Create/menu/perk source qualification and fixed disposable finalization/save guards passed; no native execution');
