// Original-source proof of three current-date caches. No native execution,
// timeline writes, forced settlement, private baseline or actor admission.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const bridge=path.resolve(__dirname,'..'),sha=b=>crypto.createHash('sha256').update(b).digest('hex');
const files={GOG:path.join(bridge,'.local/original-assets/gog-0.11.0.3/STONKS-9800.exe'),Steam:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe'};
for(let i=2;i<process.argv.length;i+=2){const edition=process.argv[i].toLowerCase()==='--gog'?'GOG':process.argv[i].toLowerCase()==='--steam'?'Steam':null;assert(edition&&process.argv[i+1],'Use --gog EXE --steam EXE');files[edition]=process.argv[i+1];}
const specs=[
 {edition:'GOG',delta:0,text:'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',step:0x1c03ac0,stepHash:'da1d32436704a36a1c2095bca840ecd89660b299cf1c90bf8e39256ea225955e',other:0x1c1d8e0,otherBytes:0x1a9b04,otherHash:'85cbea458f4544e330fbe32a5ab6c2c6b80a16d2e0a883c2f75afb6cd6805fc5',get:0xfcb90,getL:0xfcba0,copy:0xfcf10,dispatch:0x22d7520},
 {edition:'Steam',delta:0x331a0,text:'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',step:0x1c36c60,stepHash:'31fff14ee9b9cdec65258b99779df54e3caec41082207950b864969d6b162663',other:0x1c50a80,otherBytes:0x1a9344,otherHash:'baadb50a38c2e633564473352c48782774badf40329866f72cacc6a6a6e20168',get:0xff710,getL:0xff720,copy:0xffa90,dispatch:0x2307c30}
];
const facts=[
 {name:'mymonth',getter:'date_get_month',field:0x1c06bed,self:0x1c06bf3,lookup:0x1c06bf6,input:0x1c06bfe,argCopy:0x1c06c05,builtin:0x1c06c23,dispatch:0x1c06c3b,store:0x1c06c46},
 {name:'myweekday',getter:'date_get_weekday',field:0x1c0802f,self:0x1c08035,lookup:0x1c08038,input:0x1c08040,argCopy:0x1c08047,builtin:0x1c08065,dispatch:0x1c0807d,store:0x1c08088},
 {name:'myday',getter:'date_get_day',field:0x1c080c8,self:0x1c080ce,lookup:0x1c080d1,input:0x1c080d9,argCopy:0x1c080e0,builtin:0x1c080fe,dispatch:0x1c08116,store:0x1c08121}
];
const editions=[];
for(const s of specs){
 const b=fs.readFileSync(files[s.edition]),pe=b.readUInt32LE(60),optional=pe+24,table=optional+b.readUInt16LE(pe+20),sections=[];
 assert.equal(b.readUInt16LE(pe+4),0x8664);assert.equal(b.readUInt16LE(optional),0x20b);assert.equal(b.readBigUInt64LE(optional+24),0x140000000n);
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const q=table+40*i;sections.push({name:b.toString('ascii',q,q+8).replace(/\0/g,''),r:b.readUInt32LE(q+12),o:b.readUInt32LE(q+20),n:b.readUInt32LE(q+16)});}
 const raw=(r,n)=>{const p=sections.find(x=>r>=x.r&&r+n<=x.r+x.n);assert(p,'file-backed original span');return b.subarray(p.o+r-p.r,p.o+r-p.r+n);};
 const text=sections.find(x=>x.name==='.text');assert.equal(sha(raw(text.r,text.n)),s.text,'supported original text');
 assert.equal(sha(raw(s.step,0x6976)),s.stepHash,'complete original Step');assert.equal(sha(raw(s.other,s.otherBytes)),s.otherHash,'complete original Other10');
 const at=r=>r+s.delta,bytes=(r,hex)=>assert.equal(raw(r,hex.length/2).toString('hex'),hex),call=(r,target)=>{bytes(r,'e8');assert.equal(r+5+raw(r+1,4).readInt32LE(),target);};
 const field=(r,name)=>{bytes(r,'8b');assert.equal(raw(r+1,1)[0]&0xc7,5);const metadata=r+6+raw(r+2,4).readInt32LE(),literal=Number(raw(metadata-8,8).readBigUInt64LE())-0x140000000;const value=raw(literal,name.length+1);assert.equal(value.toString('ascii'),name+'\0');};
 bytes(at(0x1c03af0),'488bf1'); // RSI = actual entry Self (RCX).
 field(at(0x1c06bdc),'mydatetime');bytes(at(0x1c06be2),'488bce');call(at(0x1c06be5),s.get);bytes(at(0x1c06bea),'4c8be8'); // R13 = actual current date cell.
 const caches=facts.map(f=>{
  field(at(f.field),f.name);bytes(at(f.self),'488bce');call(at(f.lookup),s.getL);bytes(at(f.lookup+5),'488bd8'); // destination cell -> RBX.
  bytes(at(f.input),'498bd5');call(at(f.argCopy),s.copy);field(at(f.builtin),f.getter);call(at(f.dispatch),s.dispatch);
  bytes(at(f.store-6),'488bd0488bcb');call(at(f.store),s.copy); // actual getter result -> destination cell.
  return {name:f.name,receiver:'Self',getter:f.getter,fieldRva:at(f.field),getterCallRva:at(f.dispatch),assignmentRva:at(f.store),role:'CurrentCalendarCache'};
 });
 editions.push({edition:s.edition,stepSha256:s.stepHash,other10Sha256:s.otherHash,caches});
}
const report={sourceOnly:true,nativeExecution:false,wholeActorReady:false,financialAdmission:false,timelineMutationAuthorized:false,scope:'Exact native current-date cache getter/assignment semantics only; not permission to run or skip Other10, not complete private startup.',editions};
fs.mkdirSync(path.join(__dirname,'build'),{recursive:true});fs.writeFileSync(path.join(__dirname,'build/retained-birth-source.json'),JSON.stringify(report,null,2)+'\n');
console.log('Paired retained birth calendar-cache source proof passed; no native execution or lifecycle admission');
