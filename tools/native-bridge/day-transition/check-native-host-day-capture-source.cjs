// Pinned original body and actual event caller proof only. No game/native calls.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const root=path.resolve(__dirname,'../../..'),source=fs.readFileSync(path.join(__dirname,'native-host-day-capture.cpp'),'utf8');let checks=0;
const eq=(a,b,m)=>{assert.deepEqual(a,b,m);checks++;};
for(const [steam,start,end,whole,body] of [[false,0x1c03ac0,0x1c0a436,'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159','da1d32436704a36a1c2095bca840ecd89660b299cf1c90bf8e39256ea225955e'],[true,0x1c36c60,0x1c3d5d6,'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8','31fff14ee9b9cdec65258b99779df54e3caec41082207950b864969d6b162663']]){
 const file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.join(root,'tools/native-bridge/build/smoke-gog/STONKS-9800.exe');
 const b=fs.readFileSync(file),pe=b.readUInt32LE(60),sh=pe+24+b.readUInt16LE(pe+20),ss=[];for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=sh+i*40;ss.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20)});}
 const off=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},sha=bytes=>crypto.createHash('sha256').update(bytes).digest('hex'),text=ss.find(s=>s.name==='.text');eq(sha(b.subarray(text.o,text.o+text.n)),whole,'original .text');eq(sha(b.subarray(off(start),off(start)+end-start)),body,'complete original Other10 body');eq(source.includes(body),true,'native reader uses this exact full-body pin');
 const d=steam?0x331a0:0,call=0x1c08a93+d,stub=steam?0x23338e0:0x23031d0;eq(b[off(call)],0xe8,'actual original Step event call');eq(call+5+b.readInt32LE(off(call)+1),stub,'actual caller target');eq(b.subarray(off(stub),off(stub)+10).toString('hex'),'458d480a41b807000000','runner user-event type7/subtype10');
 const field=(at,opcode='8b15')=>{eq(b.subarray(off(at),off(at)+2).toString('hex'),opcode,'actual field operand');const t=at+6+b.readInt32LE(off(at)+2),n=Number(b.readBigUInt64LE(off(t-8)))-0x140000000,p=off(n);return b.toString('ascii',p,b.indexOf(0,p));};
 eq(field(0x1c03b76+d),'mydata','Step caches global mydata');eq(b.subarray(off(0x1c03b80+d),off(0x1c03b80+d)+7).toString('hex'),'48898538020000','actual cached date pointer');
 for(const at of [0x1c045ff,0x1c09e2a]){const p=off(at+d);eq(b[p],0xe8,'native date value copy');eq(at+d+5+b.readInt32LE(p+1),steam?0xffa90:0xfcf10,'actual date copy helper');}
 eq(field(0x1c06b29+d,'8b05'),'date_inc_day','native day advance precedes Other10');
 eq(0x1c045ff+d<0x1c05c4c+d&&0x1c05c4c+d<0x1c06b44+d&&0x1c06b44+d<call&&call<0x1c09e2a+d,true,'pre-rollover old clock and whole-Step post clock are consistent phases');
 const city=0x1c0644f+d,speed=0x1c052cf+d;eq(city-start,0x298f,'fixed normalized city offset');eq(speed-start,0x180f,'fixed normalized speed offset');eq(b.subarray(off(city),off(city)+2).toString('hex'),'7552','original city policy');eq(b.subarray(off(speed),off(speed)+6).toString('hex'),'0f859e020000','original speed policy');
 for(let policy=0;policy<4;++policy){const actual=Buffer.from(b.subarray(off(start),off(start)+end-start));if(policy&1)Buffer.from('eb52','hex').copy(actual,city-start);if(policy&2)Buffer.from('e92905000090','hex').copy(actual,speed-start);Buffer.from('7552','hex').copy(actual,city-start);Buffer.from('0f859e020000','hex').copy(actual,speed-start);eq(sha(actual),body,'known policy normalization gives full original SHA');}
}
eq(/CallGameScript|CallBuiltin|variable_global_set|variable_instance_set|MmCreateHook|MdCreateHook/.test(source),false,'observer has no script call, native setter or hook installation');
eq(source.includes('s.CheckHost(self)')&&source.includes('s.Boundary(code)')&&source.includes('other==s.other')&&source.includes('code==s.code'),true,'real boundary/binding/pointer pair guarded');
eq(source.includes('gml_Object_o_control_Step_0')&&!source.includes('gml_Object_o_control_Other_10'),true,'real whole-Step identity');
eq(source.includes('Need(SingleSettlement(normalSettlements),Code::WrongBoundary)'),true,'exactly one normal settlement required');
eq(source.includes('Need(Day(before)==Watermark(),Code::OutOfOrder)')&&source.includes('Next(Day(before),Day(after))'),true,'actual old-day/new-day pair');
eq(/VirtualProtect|WriteProcessMemory|MmCreateHook/.test(source),false,'no executable memory writes');
console.log(checks+' paired host-day capture source guards PASS; no runtime completeness claim');
