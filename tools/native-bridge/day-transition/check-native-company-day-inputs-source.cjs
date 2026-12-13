// Paired original metadata evidence and read-only adapter policy. No game calls.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const source=fs.readFileSync(path.join(__dirname,'native-company-day-inputs.cpp'),'utf8'),proof=JSON.parse(fs.readFileSync(path.join(__dirname,'build/personal/company-inline-writer-proof.json'),'utf8'));
const names=[...source.match(/Names\{([^}]+)\}/)[1].matchAll(/"([a-z_]+)"/g)].map(m=>m[1]);let checks=0;
function check(b,label){assert(b,label);checks++;}
check(JSON.stringify(names)===JSON.stringify(['company_oldstockprice','company_oldnumber_a','company_hype','company_hype_effect','company_profit','company_profit_effect']),'fixed market-only schema');
check(!/variable_(?:global|instance)_set|CallGameScript|GetNamedRoutinePointer|CreateFile|WriteFile|ReadFile|MmCreateHook/.test(source),'reader has no setters/scripts/hooks/file IO');
for(const edition of proof.proof){
 const file=edition.edition==='Steam'?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.resolve(__dirname,'../build/smoke-gog/STONKS-9800.exe');const b=fs.readFileSync(file),pe=b.readUInt32LE(60),sh=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const at=sh+i*40;sections.push({name:b.toString('ascii',at,at+8).replace(/\0/g,''),r:b.readUInt32LE(at+12),o:b.readUInt32LE(at+20),n:b.readUInt32LE(at+16)});}
 const off=r=>{const s=sections.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},text=sections.find(s=>s.name==='.text');
 check(crypto.createHash('sha256').update(b.subarray(text.o,text.o+text.n)).digest('hex')===edition.textSha256,'pinned original native text');
 for(const name of names){const writes=edition.writes.filter(w=>w.field===name);check(writes.length>0,'field actually appears in native daily market loop');for(const w of writes){const at=off(w.fieldAt);check(b.subarray(at,at+2).toString('hex')==='8b15'&&w.fieldAt+6+b.readInt32LE(at+2)===w.fieldRva,'actual native field index reference');const literal=Number(b.readBigUInt64LE(off(w.fieldRva-8)))-0x140000000,begin=off(literal),end=b.indexOf(0,begin);check(end>begin&&end-begin<80&&b.toString('ascii',begin,end)===name,'actual paired native field name');}}
}
console.log('PASS '+checks+' paired company-field/native-reader source guards');
