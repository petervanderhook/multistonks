// Original supported PE identities/call boundaries and the actual admission
// policy. These checks do not establish native runtime hook behavior.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const root=path.resolve(__dirname,'..');
const source=fs.readFileSync(path.join(__dirname,'native-guest-company-delete.cpp'),'utf8')+'\n'+fs.readFileSync(path.join(__dirname,'native-guest-company-delete.hpp'),'utf8');
for(const [edition,file,start,size,hash,calls] of [
 ['GOG split',path.join(root,'build/smoke-gog/STONKS-9800.exe'),0x187c780,0x57ed,'9ab33ae560581e9d12739cd1b8845514b895950b5cca5a3693843f56e5d33b8b',[0x1c5f9bf,0x1c60cb3]],
 ['Steam split','C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe',0x18ae510,0x57ed,'eaf49487f8263ff308af1b4e4e01df55170a28ba018cd38abcd3bd2c5d1cbc6f',[0x1c92b48,0x1c93e3c]],
 ['GOG',path.join(root,'build/smoke-gog/STONKS-9800.exe'),0x59ebc0,0x1ca6,'d1e1f4de47f68f2e6eed1cfbe5fa3cc41c13e9fe1c67e1122508c2ddd2a28e81',[0x1cada52,0x1dadc23]],
 ['Steam','C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe',0x5a20e0,0x1ca6,'07663dc784c979c97fed95dd117233a34d22353ef8a3ba122b4a84cdbecc698e',[0x1ce0ab5,0x1de0666]],
 ['GOG bankruptcy',path.join(root,'build/smoke-gog/STONKS-9800.exe'),0x5a24b0,0x2a60,'7e5c419aa0b9cc6c3e316059a6961b939eeb7075c5f90d1cba1f5b6b38488c70',[0x5a221a]],
 ['Steam bankruptcy','C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe',0x5a59d0,0x2a60,'959f19b67e7b1f649daa8785bbeacfda623ee570624ab03fbbf8916d66d7350e',[0x5a573a]],
 ['GOG bankruptcy caller',path.join(root,'build/smoke-gog/STONKS-9800.exe'),0x5a2040,0x23e,'0e48c31a29afc339161c81f7352b1cc89171af1da396349d99a996612532c79e',[]],
 ['Steam bankruptcy caller','C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe',0x5a5560,0x23e,'1f3b470ca2dec316e8830f5ee65528f3f60bcef5be5fd7f7062133e42ede30ee',[]],
 ['GOG merger',path.join(root,'build/smoke-gog/STONKS-9800.exe'),0x51f770,0x2ea5,'1c6c453c4c4db62a3c2000d2738d4f1b18028e1ec090d4ab50777d8806a6a182',[0x5a33b4]],
 ['Steam merger','C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe',0x521ce0,0x2ea5,'c2b950120851e7bd8ebcd50340106e600c4b52d5bc38f78a9f41e9ebebb76843',[0x5a68d4]]]){
 const bytes=fs.readFileSync(file),pe=bytes.readUInt32LE(60),first=pe+24+bytes.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<bytes.readUInt16LE(pe+6);i++){const p=first+40*i;sections.push({rva:bytes.readUInt32LE(p+12),size:bytes.readUInt32LE(p+16),offset:bytes.readUInt32LE(p+20)});}
 const off=r=>{const s=sections.find(s=>r>=s.rva&&r<s.rva+s.size);assert(s);return s.offset+r-s.rva;};
 assert.equal(crypto.createHash('sha256').update(bytes.subarray(off(start),off(start)+size)).digest('hex'),hash,edition);
 assert(source.includes(hash));assert(source.includes('0x'+start.toString(16)));
 for(const caller of calls){assert.equal(bytes[off(caller)],0xe8);assert.equal(caller+5+bytes.readInt32LE(off(caller)+1),start);assert(source.includes('0x'+caller.toString(16)));}
 if(edition==='GOG bankruptcy'||edition==='Steam bankruptcy'){
  const steam=edition.startsWith('Steam'),caller=steam?0x5a776f:0x5a424f,target=steam?0x5a20e0:0x59ebc0;
  assert.equal(bytes[off(caller)],0xe8,'typed bankruptcy disposition must originate at a native CALL');
  assert.equal(caller+5+bytes.readInt32LE(off(caller)+1),target,'typed source return site targets the pinned original deletion');
  const integration=fs.readFileSync(path.join(root,'gameplay/native-gameplay.cpp'),'utf8');
  assert(integration.includes('0x'+(caller+5).toString(16)+'ULL'),'native typed fact uses the checked return site');
 }
 if(edition.endsWith('merger')){
  const call=edition.startsWith('Steam')?0x524601:0x522091,target=edition.startsWith('Steam')?0x5a20e0:0x59ebc0;
  assert.equal(bytes[off(call)],0xe8);assert.equal(call+5+bytes.readInt32LE(off(call)+1),target);
  assert(source.includes('0x'+(call+5).toString(16)+'ULL'),'merger envelope binds to its exact nested deletion return site');
 }
}
const build=path.join(root,'build/guest-company-delete-check');fs.mkdirSync(build,{recursive:true});
fs.writeFileSync(path.join(build,'check.cpp'),`#define STONKS_COMPANY_DELETE_DATA_ONLY
#include "../../day-transition/native-guest-company-delete.hpp"
#include <iostream>
#include <limits>
int main(){using namespace stonks::guestcompany;
 unsigned cases=0;for(unsigned mask=0;mask<32;++mask){const bool thread=mask&1,lease=mask&2,caller=mask&4,owner=mask&8,args=mask&16;
 const auto actual=detail::Decide(thread,lease,caller,owner,args);
 const auto expected=!thread||!lease?Decision::Forward:caller&&owner&&args?Decision::Suppress:Decision::Fault;
 if(actual!=expected)return 1;++cases;}
 if(!detail::ReverseSplit(4,0,1,2)||!detail::ReverseSplit(4,29,1,100)||
    detail::ReverseSplit(4,12,0,5)||detail::ReverseSplit(3,12,1,5)||detail::ReverseSplit(4,30,1,5)||
    detail::ReverseSplit(4,1.5,1,5)||detail::ReverseSplit(4,0,1,1)||detail::ReverseSplit(4,0,1,101)||
    detail::ReverseSplit(4,0,1,2.5)||detail::ReverseSplit(4,0,1,std::numeric_limits<double>::quiet_NaN()))return 16;
 cases+=10;
 for(const auto slot:{0.0,29.0})if(!detail::Slot(5,slot))return 2;
 for(const auto slot:{-1.0,30.0,0.5,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})if(detail::Slot(5,slot))return 3;
 for(const int count:{0,1,4,6,2147483647})if(detail::Slot(count,0))return 4;
 for(const bool steam:{false,true})for(const auto op:{Operation::Delete,Operation::Bankruptcy,Operation::Merger,Operation::Split}){
  for(const auto call:detail::Pin(steam,op).calls)if(call){
   if(!detail::KnownCaller(steam,op,call+5)||detail::KnownCaller(steam,op,call)||detail::KnownCaller(steam,op,call+4))return 5;
   cases+=3;
  }
  if(detail::KnownCaller(steam,op,0))return 6;++cases;
 }
 // The reproduced nested merger caller remains inadmissible at deletion.
 // It must be intercepted at the EARLIER company_banrupt boundary instead.
 if(detail::KnownCaller(false,Operation::Delete,0x522096)||detail::KnownCaller(true,Operation::Delete,0x524606))return 7;
 if(!detail::KnownCaller(false,Operation::Bankruptcy,0x5a221f)||!detail::KnownCaller(true,Operation::Bankruptcy,0x5a573f))return 8;
 cases+=4;
 if(!detail::BankruptcyDefault(1,true))return 9;++cases;
 // Numeric/string/array/other values are not the automatic default. In
 // particular a numeric stock slot must not accidentally qualify this call.
 if(detail::BankruptcyDefault(1,false))return 10;++cases;
 for(const int count:{-1,0,2,5,2147483647})for(const bool undefined:{false,true}){if(detail::BankruptcyDefault(count,undefined))return 11;++cases;}
 for(const bool steam:{false,true}){const auto caller=detail::BankruptcyCaller(steam);if(caller.size!=574||detail::Pin(steam,Operation::Bankruptcy).calls[0]<caller.entry||detail::Pin(steam,Operation::Bankruptcy).calls[0]+5>caller.entry+caller.size)return 12;++cases;}
 for(unsigned a=0;a<30;++a)for(unsigned t=0;t<30;++t){if(detail::MergerSlots(3,a,t)!=(a!=t))return 13;++cases;}
 for(const auto bad:{-1.0,30.0,0.5,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}){
  if(detail::MergerSlots(3,bad,1)||detail::MergerSlots(3,1,bad))return 14;cases+=2;}
 for(const auto count:{-1,0,1,2,4,5,2147483647}){if(detail::MergerSlots(count,0,1))return 15;++cases;}
 std::cout<<"PASS company-delete scope/argument cases="<<cases+12<<" nativeRuntime=0\\n";
}
`);
console.log(JSON.stringify({status:'PASS',scope:'Ten original bodies including splits and merger/default callers, twelve native CALL targets and generated actual policy checks; nested merger deletion remains denied',nativeRuntime:false}));
