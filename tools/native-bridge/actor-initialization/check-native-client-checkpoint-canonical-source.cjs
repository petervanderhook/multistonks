// Read-only paired original-code proof. No process, native profile or save IO.
const fs=require('fs'),path=require('path'),crypto=require('crypto'),assert=require('assert/strict');
const root=__dirname,cpp=fs.readFileSync(path.join(root,'native-client-checkpoint-canonical.cpp'),'utf8'),partition=JSON.parse(fs.readFileSync(path.join(root,'native-actor-partition.json'),'utf8'));
let checks=0;const check=(ok,label)=>{assert(ok,label);++checks;},hash=b=>crypto.createHash('sha256').update(b).digest('hex');
const scalar=['money','rashod','dohod','sobivartist','kommisia','insader_zaborona','diff_fsa','totalbankrupt'];
const json=['company_ac_average','company_ac_bought_number','company_kupleno','company_checkdays','company_riznycya','company_fsa_floor'];
const dedicated=['company_ac','company_rashod','company_dohod','company_short','company_short_borrowed'],transient=['company_pending_shares','company_pending_own'];
for(const n of scalar)check(partition.fields.some(f=>f.name===n&&f.registry==='saveglobalvars'),'scalar native registry '+n);
for(const n of json)check(partition.fields.some(f=>f.name===n&&f.registry==='savearrayvars'),'JSON native registry '+n);
for(const n of transient)check(!partition.fields.some(f=>f.name===n),'pending not in normal native registry '+n);
const reports=[];
for(const steam of [false,true]){
 const edition=steam?'Steam':'GOG',defaultFile=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.resolve(root,'../build/smoke-gog/STONKS-9800.exe'),arg=process.argv.indexOf(steam?'--Steam':'--GOG'),file=arg>=0?process.argv[arg+1]:defaultFile;
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),sh=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);++i){const p=sh+40*i;sections.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),v:b.readUInt32LE(p+8),o:b.readUInt32LE(p+20)});}
 const off=r=>{const s=sections.find(s=>r>=s.r&&r<s.r+s.n);check(!!s,'file-backed RVA');return s.o+r-s.r;};
 const t=sections.find(s=>s.name==='.text'),textHash=hash(b.subarray(t.o,t.o+t.n));check(textHash===(steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159'),'pinned original .text');
 const bytes=(r,h)=>check(b.subarray(off(r),off(r)+h.length/2).toString('hex')===h,edition+' opcode '+r.toString(16));
 const call=(r,target)=>{bytes(r,'e8');check(r+5+b.readInt32LE(off(r)+1)===target,edition+' actual call target '+r.toString(16)+' actual='+(r+5+b.readInt32LE(off(r)+1)).toString(16)+' expected='+target.toString(16));};
 const cstring=r=>{const p=off(r),end=b.indexOf(0,p);check(end>=p&&end-p<256,'bounded metadata name');return b.toString('ascii',p,end);};
 const field=(r,name)=>{const p=off(r),prefix=b[p]>=0x40&&b[p]<=0x4f?1:0;check(b[p+prefix]===0x8b&&(b[p+prefix+1]&0xc7)===5,'RIP metadata instruction');const target=r+prefix+6+b.readInt32LE(p+prefix+2);check(cstring(Number(b.readBigUInt64LE(off(target-8)))-0x140000000)===name,'actual native field '+name);};
 const d=steam?0x3590:0,rd=steam?0x30710:0,save=steam?0x110d0:0;
 const scriptPins=[
  [steam?0x777e40:0x7748b0,0x1a19,steam?'6106b554e97439562261d94d863d8e2ff8db205135b8be335c6968e3b82f2223':'f6fe83d99e412869bb8d77fea4635ae08026ece03679876dd1f2036e582f8a77'],
  [steam?0x779860:0x7762d0,0x13a4,steam?'4ac46fe953f8ee8f48b6eaeca147b7e42cad0f0b6fe653ccb57f6e382fbe8351':'b51deb9e459f07ff3729482524167dfb55e30188df8262c7e277bfeef6e8689d'],
  [0x230ee10+rd,0x3b,'2277179a22b0a6813bcb6b66855abc612101681530dab82f4f4bb7ed5236792c'],
  [0x230d740+rd,0x21,'aa8217704555566b1ed6df5a7b56c422ff256741819035f674f1fbb7ce1ecfbe'],
  [0x23105b0+rd,0x109,steam?'6b0b975c05eb702abf37452a88a9309960532bb2db3b6321c504bf23922fcf40':'b76027374543b5aeea246210432262493bc1224e686ae7d73403b9f28ab419af'],
  [0x23526c0+rd,0x2b4,steam?'15f427b55b3b1b10fb56db17c3dc41d81b2dde0cf3f91cdf5ba9dc91920c2cc9':'4a1478ba1882c537c2fb0c2e38f5838e540f5539cd22294b7db71691bbba872c'],
  [0x2352980+rd,0xc3,steam?'e08a66364a3cb3596851581a0ab68727dc6535d65e7bb6ba78ac2fe7b7cda497':'19eae6a733c7aba8ac095174faad9b8bcd1d01b1ac3106c4d994f19df8d7c00e']];
 for(const [r,n,sha] of scriptPins){check(hash(b.subarray(off(r),off(r)+n))===sha,'full function region hash');check(cpp.includes(sha),'production pin matches independently read original bytes');}
 bytes(0x230ee16+rd,'c7410c00000000');bytes(0x230d74e+rd,'39500c');
 call(0x773ec6+d,0x7748b0+d);bytes(0x773eb3+d,'bf01000000448bcf');
 field(0x775c6f+d,'string_format');bytes(0x775c79+d,'41b903000000');
 for(const [r,value] of [[0x775c36,0],[0x775c4e,16]]){bytes(r+d,'488d15');const addr=r+d+7+b.readInt32LE(off(r+d)+3),s=sections.find(s=>addr>=s.r&&addr<s.r+Math.max(s.n,s.v));check(!!s,'numeric singleton in image');if(addr<s.r+s.n){check(b.readDoubleLE(off(addr))===value&&b.readInt32LE(off(addr)+12)===0,'typed real formatter constant');}else check(value===0,'width zero is original zero-fill singleton');}
 field(0x775bb9+d,'is_real');field(0x7760f2+d,'string');field(0x7774aa+d,'real');
 call(0xccf3b2+save,0x773d30+d);call(steam?0x98826d:0x97ac7d,0x7731e0+d);
 field(0xccf93a+save,'json_stringify');bytes(0xccf944+save,'41b901000000');field(steam?0x989cd5:0x97c6df,'json_parse');
 call(steam?0x989d52:0x97c75c,steam?0x99d200:0x98f8d0);
 const writeFields=[0xcd16cf,0xcd1fd1,0xcd21bb,0xcd23a5,0xcd258f],writeCalls=[0xcd180f,0xcd2111,0xcd22fb,0xcd24e5,0xcd26cf];
 const readFields=steam?[0x98c459,0x98ccab,0x98ce56,0x98d1ac,0x98d69c]:[0x97edca,0x97f61c,0x97f7c7,0x97fb1d,0x98000d];
 for(let i=0;i<dedicated.length;i++){field(writeFields[i]+save,dedicated[i]);call(writeCalls[i]+save,0x773d30+d);field(readFields[i],dedicated[i]);}
 bytes(0xcd0105+save,'ba1e000000');call(0xcd010f+save,steam?0x24bae0:0x248f50);
 bytes(0x2355061+rd,'895f0c');bytes(0x2355085+rd,'483dffffff7f');bytes(0x235509b+rd,'895f0c');bytes(0x23550a0+rd,'b80a000000');bytes(0x23550a8+rd,'89470c');call(0x2352810+rd,0x2354fc0+rd);
 const pending=steam?[0x1c116e0,0x1c1173b]:[0x1bde570,0x1bde5cb];for(let i=0;i<2;++i)field(pending[i],transient[i]);
 // Missing save entries are separately recorded, not turned into file cells.
 reports.push({edition,textSha256:textHash,scriptPins:scriptPins.map(([rva,length,sha256])=>({rva:rva.toString(16),length,sha256})),routes:{iniScalars:scalar,jsonArrays:json,iniArraysFixed30:dedicated,transientZeroOnly:transient},nativeRoundtripExecuted:false});
}
for(const forbidden of ['variable_global_set','variable_instance_set','CreateFile','WriteFile','MmCreateHook','CallGameScriptEx(parsed,"gml_Script_load'])check(!cpp.includes(forbidden),'no native/global mutation surface '+forbidden);
check(cpp.includes('json_stringify",{owned}')&&cpp.includes('json_parse",{text}'),'fixed owned JSON conversion only');
check(!cpp.includes('epsilon')&&!cpp.includes('fabs('),'no tolerance comparison');
for(const name of ['gml_Script_file_ini_std_Std_stringify','gml_Script_file_ini_std_Std_parseFloat']){
 check(cpp.includes('ScriptPin(e,"'+name+'"'),'pin resolves exact invoked full name');
 check(cpp.includes('CallGameScriptEx(')&&cpp.includes(',"'+name+'",global,global,'),'native call uses same exact full name');
}
check(cpp.includes('exact(script->m_Name)&&exact(script->m_Functions->m_Name)'),'both bounded metadata names match');
const build=path.resolve(root,'../build/client-checkpoint-canonical');fs.mkdirSync(build,{recursive:true});fs.writeFileSync(path.join(build,'native-source-proof.json'),JSON.stringify({checks,reports},null,2)+'\n');
console.log('PASS',checks,'paired canonical serialization source guards; no native conversion executed');


