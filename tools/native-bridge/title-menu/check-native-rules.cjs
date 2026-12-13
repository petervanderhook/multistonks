// Read-only proof against the original pinned executables. This deliberately
// checks native arithmetic opcodes and row bounds, not our C++ implementation.
// Generated evidence goes only to ignored title-menu/build.
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const assert = require('node:assert/strict');
const options = {
  steam:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe',
  gog:'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe'
};
for(let i=2;i<process.argv.length;i+=2) {
  const key=process.argv[i].replace(/^--/,'');
  assert(['steam','gog'].includes(key) && process.argv[i+1], 'Use --steam EXE --gog EXE');
  options[key]=process.argv[i+1];
}
const profiles = [
  {edition:'GOG',file:options.gog,
    textHash:'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',
    numberLookup:0x20d52bb,shareLookup:0x20d52d3,levelLookup:0x20d5767,
    companyBound:0x20d57b7,companyArrayOffset:0x20d57c1,
    companyLoad:0x20d57f0,companyConstant:0x2f70410,companyCall:0x20d580c,
    addHelper:0x248010,addOpcode:0x248075,companyStore:0x20d581a,assignHelper:0xfcf10,
    oneConstant:0x20d548f,shareBound:0x20d58a4,shareArrayOffset:0x20d58ae,
    shareType:0x20d590e,shareOne:0x20d5915,shareCall:0x20d5922,
    subHelper:0x2482b0,subOpcode:0x24843e,shareStore:0x20d5949,
    rowIndexLookup:0x16d83e0,rowIndex:0x16d840c,rowMaxLookup:0x16d841c,rowMax:0x16d8445},
  {edition:'Steam',file:options.steam,
    textHash:'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',
    numberLookup:0x21059cb,shareLookup:0x21059e3,levelLookup:0x2105e77,
    companyBound:0x2105ec7,companyArrayOffset:0x2105ed1,
    companyLoad:0x2105f00,companyConstant:0x2fac948,companyCall:0x2105f1c,
    addHelper:0x24aba0,addOpcode:0x24ac05,companyStore:0x2105f2a,assignHelper:0xffa90,
    oneConstant:0x2105b9f,shareBound:0x2105fb4,shareArrayOffset:0x2105fbe,
    shareType:0x210601e,shareOne:0x2106025,shareCall:0x2106032,
    subHelper:0x24ae40,subOpcode:0x24afce,shareStore:0x2106059,
    rowIndexLookup:0x170a170,rowIndex:0x170a19c,rowMaxLookup:0x170a1ac,rowMax:0x170a1d5}
];
function inspect(profile) {
  const buffer=fs.readFileSync(profile.file);
  assert.equal(buffer.toString('ascii',0,2),'MZ');
  const pe=buffer.readUInt32LE(0x3c);
  assert.equal(buffer.toString('binary',pe,pe+4),'PE\0\0');
  assert.equal(buffer.readUInt16LE(pe+4),0x8664,'Require x64 PE');
  const optional=pe+24;
  assert.equal(buffer.readUInt16LE(optional),0x20b);
  const base=Number(buffer.readBigUInt64LE(optional+24));
  assert.equal(base,0x140000000);
  const sections=[],first=optional+buffer.readUInt16LE(pe+20);
  for(let i=0;i<buffer.readUInt16LE(pe+6);++i) {
    const at=first+i*40;
    sections.push({name:buffer.toString('ascii',at,at+8).replace(/\0/g,''),
      rva:buffer.readUInt32LE(at+12),size:buffer.readUInt32LE(at+16),offset:buffer.readUInt32LE(at+20)});
  }
  function offset(rva,size=1) {
    const section=sections.find(s=>rva>=s.rva && rva+size<=s.rva+s.size);
    assert(section,'RVA must map to original file bytes: '+rva.toString(16));
    return section.offset+rva-section.rva;
  }
  const bytes=(rva,size)=>buffer.subarray(offset(rva,size),offset(rva,size)+size);
  function expect(rva,hex) {
    assert.equal(bytes(rva,hex.length/2).toString('hex'),hex,
      profile.edition+' native opcode RVA'+rva.toString(16));
  }
  function call(rva,target) {
    expect(rva,'e8');
    assert.equal(rva+5+buffer.readInt32LE(offset(rva+1,4)),target,'Native direct call target');
  }
  function field(rva,expected) {
    expect(rva,'8b15'); // mov edx,dword ptr [rip+disp32]
    const id=rva+6+buffer.readInt32LE(offset(rva+2,4));
    const stringVa=Number(buffer.readBigUInt64LE(offset(id-8,8)));
    const at=offset(stringVa-base),end=buffer.indexOf(0,at);
    assert(end>=at && end-at<128,'Bounded native metadata name');
    assert.equal(buffer.toString('ascii',at,end),expected);
  }
  function immediate(rva,expected) {
    expect(rva,'48b8'); // mov rax,imm64, interpreted as the original double
    assert.equal(buffer.readDoubleLE(offset(rva+2,8)),expected);
  }
  const text=sections.find(s=>s.name==='.text');assert(text);
  const textHash=crypto.createHash('sha256').update(buffer.subarray(text.offset,text.offset+text.size)).digest('hex');
  assert.equal(textHash,profile.textHash,profile.edition+' pinned original .text hash');
  field(profile.numberLookup,'numberofcompany');
  field(profile.shareLookup,'diff_limit_stonks');
  field(profile.levelLookup,'level_diff');
  expect(profile.companyBound,'4183f805'); // array bounds check against index 5
  expect(profile.companyArrayOffset,'4983c650'); // entry address += 5 * sizeof(RValue)
  expect(profile.companyLoad,'f20f1005'); // movsd xmm0,[rip+disp32]
  const constant=profile.companyLoad+8+buffer.readInt32LE(offset(profile.companyLoad+4,4));
  assert.equal(constant,profile.companyConstant);
  const constantBytes=bytes(constant,8).toString('hex');
  assert.equal(constantBytes,'0000000000001840');
  assert.equal(buffer.readDoubleLE(offset(constant,8)),6);
  call(profile.companyCall,profile.addHelper);
  expect(profile.addOpcode,'f20f5803'); // ADDSD xmm0,[rbx]: arithmetic addition
  call(profile.companyStore,profile.assignHelper);
  expect(profile.oneConstant,'bf01000000'); // EDI=1; preserved until both rule stores
  expect(profile.shareBound,'4183f808');
  expect(profile.shareArrayOffset,'4983ee80'); // entry address -= -0x80 (index 8)
  expect(profile.shareType,'c7458407000000'); // temporary RHS VALUE_INT32
  expect(profile.shareOne,'897c2478'); // RHS data = EDI = 1
  call(profile.shareCall,profile.subHelper);
  expect(profile.subOpcode,'f20f5cc8'); // SUBSD xmm1,xmm0: original value minus RHS
  call(profile.shareStore,profile.assignHelper);
  field(profile.rowIndexLookup,'diff_idx');immediate(profile.rowIndex,5);
  field(profile.rowMaxLookup,'max_val');immediate(profile.rowMax,8);
  return {edition:profile.edition,textSha256:textHash,
    company:{expression:'6 + level_diff[5]',constantRva:constant.toString(16),constantBytes,
      callRva:profile.companyCall.toString(16),helperRva:profile.addHelper.toString(16),opcode:'f20f5803',
      rowIndexImmediateRva:profile.rowIndex.toString(16),rowIndex:5,
      rowMaxImmediateRva:profile.rowMax.toString(16),rowMax:8,minimumCount:6,maximumCount:14},
    freeShares:{expression:'level_diff[8] - 1',callRva:profile.shareCall.toString(16),
      helperRva:profile.subHelper.toString(16),opcode:'f20f5cc8',
      optionResults:[-1,0,1,2]}};
}
const editions=profiles.map(inspect);
const report={status:'PASS',scope:'Pinned original executable bytes; no process interaction',editions,
  nativeCatspeakCompile:false,nativeUiRuntime:false};
const directory=path.join(__dirname,'build');
fs.mkdirSync(directory,{recursive:true});
fs.writeFileSync(path.join(directory,'native-rule-proof.json'),JSON.stringify(report,null,2)+'\n');
console.log(JSON.stringify(report));
