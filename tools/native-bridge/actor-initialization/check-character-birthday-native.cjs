// Paired original birthday UI/constructor proof; no game calls or private DATA.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');let checks=0;const proof=[];
const eq=(a,b,label)=>{assert.deepEqual(a,b,label);checks++;};
for(const steam of [false,true]){
 const file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.resolve(__dirname,'../build/smoke-gog/STONKS-9800.exe'),b=fs.readFileSync(file),pe=b.readUInt32LE(60),sh=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=sh+i*40;ss.push({name:b.toString('ascii',p,p+8).replace(/\0/g,''),r:b.readUInt32LE(p+12),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20)});}
 const off=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n).toString('hex'),sha=bytes=>crypto.createHash('sha256').update(bytes).digest('hex'),str=r=>{const p=off(r),end=b.indexOf(0,p);assert(end>=p&&end-p<200);return b.toString('ascii',p,end);};const text=ss.find(s=>s.name==='.text');eq(sha(b.subarray(text.o,text.o+text.n)),steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159','pinned original .text');
 const bytes=(r,hex,label)=>eq(raw(r,hex.length/2),hex,label);
 function field(r,name){const p=off(r);eq(b[p]===0x8b&&(b[p+1]&0xc7)===5,true,'native field opcode');const target=r+6+b.readInt32LE(p+2);eq(str(Number(b.readBigUInt64LE(off(target-8)))-0x140000000),name,'exact native field');}
 function call(r,target){eq(b[off(r)],0xe8,'native direct call');eq(r+5+b.readInt32LE(off(r)+1),target,'exact native callee');}
 const u=r=>r+(steam?0x329e0:0),helper=steam?0x839600:0x82c020;
 eq(sha(b.subarray(off(helper),off(helper)+0x478)),steam?'d88e7297f8cc1a6ea89746a6a65dd35b65868a1021fdb97cfac7b6c9818ff35d':'51ac7fc727a941366456a574bbe0a43fddeb21f4b26d6a16240f015db16c7f97','complete native month-length helper');
 const constants=[];for(let r=helper;r<helper+0x470;r++)if(raw(r,4)==='f20f1005'){const target=r+8+b.readInt32LE(off(r)+4);constants.push(b.readDoubleLE(off(target)));}
 eq(constants,[1,2,3,4,5,6,7,8,9,10,11,12,-1,31,28,30],'native month cases and length constants');
 eq(Array.from({length:12},(_,i)=>b.readUInt32LE(off(helper+0x448)+4*i)-helper),[0x364,0x38f,0x3ba,0x3c3,0x3ee,0x3fa,0x403,0x40f,0x41b,0x424,0x430,0x439],'native Jan-Dec branch ordering');
 field(u(0x1e70824),'birthday_month');field(u(0x1e7083e),'birthday_day');
 bytes(u(0x1e70836),'4889842440520000','month global pointer cached');bytes(u(0x1e70850),'4889842448520000','day global pointer cached');
 call(u(0x1e9e3fe),helper);bytes(u(0x1e9e428),'ba02000000','February explicit case2');bytes(u(0x1e9e42d),'488b8c2440520000','actual selected month compared');
 bytes(u(0x1e9e43f),'7443','non-February skips29 override');field(u(0x1e9e457),'lastdaym');bytes(u(0x1e9e472),'ba1d000000','native February cap29 regardless year');
 bytes(u(0x1e9ee71),'ba01000000','day lower bound1');bytes(u(0x1e9ee76),'488b8c2448520000','selected day bound');field(u(0x1e9eeef),'lastdaym');bytes(u(0x1e9ef1e),'488b8c2448520000','native upper clamp writes selected day');
 const claimedField=steam?0x1bfc235:0x1bc90fc,claimedPointer=steam?0x1bfc247:0x1bc910e,zero=steam?0x1c0b48f:0x1bd82ef,assign=steam?0xffb20:0xfcfa0;
 field(claimedField,'birthday_gift_claimed');bytes(claimedPointer,steam?'488985f8250000':'488985f0250000','claim flag cached actual global owner');bytes(zero,'33d2','constructor claim flag0');bytes(zero+2,steam?'488b8df8250000':'488b8df0250000','same claim flag owner reset');call(zero+9,assign);
 bytes(assign+0x2c,'660f6ec7488bc3f30fe6c0c7430c00000000f20f1103','native int assignment stores REAL kind0 and converted0');
 const alarm=r=>r+(steam?0x331a0:0);field(alarm(0x1be988d),'birthday_month');field(alarm(0x1be98a2),'birthday_day');bytes(alarm(0x1bea905),'418bd7','Alarm1 lower invalid month replaced1');bytes(alarm(0x1bea92d),'418bd7','Alarm1 lower invalid day replaced1');
 proof.push({edition:steam?'Steam':'GOG',monthHelper:helper.toString(16),source:'native recurring month/day; February29 UI override; constructor REAL0 claim',birthYearOrAgeInvented:false});
}
const out=path.join(__dirname,'build/character-birthday-native-proof.json');fs.mkdirSync(path.dirname(out),{recursive:true});fs.writeFileSync(out,JSON.stringify({checks,proof},null,2)+'\n');console.log(checks+' paired native birthday constructor/UI guards PASS');
