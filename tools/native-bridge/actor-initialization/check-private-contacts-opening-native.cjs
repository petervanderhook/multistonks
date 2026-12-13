// Read-only audit of the two pinned originals. No process, save or player DATA.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const files={GOG:'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe',Steam:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe'};
for(let i=2;i<process.argv.length;i+=2){const k=process.argv[i].replace(/^--/,'');assert(k in files&&process.argv[i+1]);files[k]=process.argv[i+1];}
let checks=0;function eq(a,b,label){assert.deepEqual(a,b,label);checks++;}function yes(a,label){assert(a,label);checks++;}
const results=[];
for(const steam of [false,true]){
 const edition=steam?'Steam':'GOG',b=fs.readFileSync(files[edition]),pe=b.readUInt32LE(60),base=Number(b.readBigUInt64LE(pe+48)),first=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){let p=first+40*i;ss.push({r:b.readUInt32LE(p+12),v:b.readUInt32LE(p+8),n:b.readUInt32LE(p+16),o:b.readUInt32LE(p+20),name:b.toString('ascii',p,p+8).replace(/\0/g,'')});}
 const off=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert(s,'file-backed RVA');return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n).toString('hex'),str=r=>{let p=off(r),e=b.indexOf(0,p);assert(e>=p&&e-p<256);return b.toString('ascii',p,e);};
 const text=ss.find(s=>s.name==='.text'),pdata=ss.find(s=>s.name==='.pdata'),hash=crypto.createHash('sha256').update(b.subarray(text.o,text.o+text.n)).digest('hex');
 eq(hash,steam?'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8':'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159','original .text pin');
 const bounds=[];for(let p=pdata.o;p<pdata.o+pdata.n;p+=12)bounds.push({start:b.readUInt32LE(p),end:b.readUInt32LE(p+4)});
 const fn=r=>{const f=bounds.find(f=>r>=f.start&&r<f.end);assert(f);return f;},leas=[],byTarget=new Map();
 for(let p=text.o;p<text.o+text.n-7;p++)if((b[p]===0x48||b[p]===0x4c)&&b[p+1]===0x8d&&(b[p+2]&0xc7)===5){const r=text.r+p-text.o,t=r+7+b.readInt32LE(p+3),row={r,t};leas.push(row);if(!byTarget.has(t))byTarget.set(t,[]);byTarget.get(t).push(row);}
 function name(r){const f=fn(r);for(const l of leas)if(l.r>=f.start&&l.r<Math.min(f.start+0x400,f.end))try{const s=str(l.t);if(s.startsWith('gml_'))return s;}catch{}return null;}
 const records=[];function bytes(r,hex,label){eq(raw(r,hex.length/2),hex,label);records.push({rva:r.toString(16),label,bytes:hex});}
 function call(r,expected){eq(raw(r,1),'e8','direct native call');const t=r+5+b.readInt32LE(off(r)+1);if(typeof expected==='string')eq(name(t),'gml_Script_'+expected,'exact script callee');else if(expected!==undefined)eq(t,expected,'exact native helper');records.push({rva:r.toString(16),call:typeof expected==='string'?expected:t.toString(16)});return t;}
 function field(r,expected){let p=off(r),pre=b[p]>=0x40&&b[p]<=0x4f?1:0;eq(b[p+pre],0x8b,'field opcode');eq(b[p+pre+1]&0xc7,5,'RIP field');const t=r+pre+6+b.readInt32LE(p+pre+2);eq(str(Number(b.readBigUInt64LE(off(t-8)))-base),expected,'actual cached native field');records.push({rva:r.toString(16),field:expected});}
 function literal(r,expected){const l=leas.find(l=>l.r===r);yes(l,'cached literal reference');const init=(byTarget.get(l.t)||[]).find(x=>raw(x.r,3)==='488d0d'&&raw(x.r-7,3)==='488d15');yes(init,'actual cached literal initializer');eq(str(init.r+b.readInt32LE(off(init.r-7)+3)),expected,'canonical native perk ID');}
 const d=steam?0xd5e0:0,pd=steam?0x3590:0,kd=steam?0x110d0:0;
 const g=r=>r+d,p=r=>r+pd,k=r=>r+kd;
 const entries=[g(0x869330),p(0x75d4f0),p(0x7574e0),k(0xc1a120),k(0xc19ef0)];
 for(let i=0;i<entries.length;i++)eq(name(entries[i]),'gml_Script_'+['gostart','find_people','find_contacts','relations_mark_starting_contacts_known','relations_mark_known'][i],'owned routine entry');
 for(const [r,id,c]of [[0x869fc6,'corporate_insider',0x86a018],[0x86a56a,'social_butterfly',0x86a5bc],[0x86b72b,'loyal_bro',0x86b77d]]){literal(g(r),id);call(g(c),'trait_is_selected');}
 // Two company draws followed by first matching employee/director in ordinal order.
 const range=steam?0x2346aa0:0x2316390;
 for(const [r,hex,min,max]of [[0x86a035,'ba040000008d4aff',3,4],[0x86a059,'ba060000008d4aff',5,6],[0x86a320,'ba230000008d4af6',25,35],[0x86a415,'ba230000008d4af7',26,35],[0x86a5d9,'ba0c0000008d4aff',11,12],[0x86a609,'ba4d0100008d4ad5',290,333],[0x86a649,'ba0d0000008d4aff',12,13],[0x86a679,'ba840100008d4aca',334,388],[0x86a6b9,'ba0d0000008d4aff',12,13],[0x86a6e9,'babc0100008d4ad3',399,444]]){bytes(g(r),hex,`inclusive native RNG ${min}..${max}`);call(g(r+8),range);}
 bytes(range+0x23,'48ffc1','inclusive range size'); // range helper adds one before bounded RNG
 call(g(0x86a0ef),'find_people');call(g(0x86a1fc),'find_people');
 const mode=leas.find(l=>l.r===g(0x86a0aa));yes(mode,'find_people mode literal');eq(b.readDoubleLE(off(mode.t)),2,'employee predicate mode2');
 for(const r of [0x86a2d7,0x86a350,0x86a3cc,0x86a445])bytes(g(r),'33d2','first returned array row index0');
 const set=steam?0x230b800:0x22db0f0,get=steam?0x230b310:0x22dac00;
 for(const [r,op]of [[0x86a301,get],[0x86a370,set],[0x86a3f6,get],[0x86a465,set],[0x86a622,set],[0x86a692,set],[0x86a702,set],[0x86a8c3,get],[0x86a930,set],[0x86b7f6,set],[0x86c883,get],[0x86c911,set]]){field(g(r),'human_friend');call(g(r+13),op);}
 call(g(0x86a337),steam?0x292720:0x28fb90);call(g(0x86a42c),steam?0x292720:0x28fb90);
 call(g(0x86a790),'find_contacts');call(g(0x86a801),steam?0x2346a60:0x2316350);
 bytes(g(0x86a83a),'33d2','iterate all contacts from0');bytes(g(0x86a8e2),'ba16000000','all contacts increment22');call(g(0x86a8ee),steam?0x292810:0x28fc80);
 // The randomly selected contact in [rbp+290] is deliberately unused in the loop.
 bytes(g(0x86a819),'488d8d90020000','unused contact destination');
 const loop=b.subarray(off(g(0x86a83a)),off(g(0x86a954)));eq(loop.indexOf(Buffer.from('90020000','hex')),-1,'no use of selected scratch during +22 loop');
 bytes(g(0x86b7a5),'ba5a000000','loyal90');call(g(0x86b7b1),steam?0xffb20:0xfcfa0);bytes(g(0x86b7ca),'41b802000000','loyal native humanKol+2');field(g(0x869653),'human_kol');
 bytes(g(0x86b7d0),'488b9540030000','same native humanKol value');call(g(0x86b7de),steam?0x24ad60:0x2481d0);
 call(g(0x86cce5),'relations_mark_starting_contacts_known');
 // find_people checks actual DS existence and nonempty list; takes row0.
 field(p(0x75dc57),'ds_list_find_value');bytes(p(0x75dc61),'41b902000000','list lookup argc2');
 bytes(p(0x75dbcd),'488d4500','argument0 native employment-list handle');bytes(p(0x75dc44),'488985a0000000','argument1 is copied zero RValue');
 eq(raw(p(0x75dbd8),3),'0f1005','read generated zero RValue');const zero=p(0x75dbd8)+7+b.readInt32LE(off(p(0x75dbd8))+3),zs=ss.find(s=>zero>=s.r&&zero+16<=s.r+s.v);yes(zs&&zero>=zs.r+zs.n,'zero literal resides in zero-initialized virtual storage');
 call(p(0x75dcb4),'human_work_parse_entry');
 for(const [r,hex,value] of [[0x75d78a,'f2440f100d',3],[0x75d793,'f2440f1005',2]]){bytes(p(r),hex,'native action normalization literal');const at=p(r)+9+b.readInt32LE(off(p(r))+5);eq(b.readDoubleLE(off(at)),value,'action literal');}
 bytes(p(0x75e0e1),'f2440f118de0000000','compare action with3');bytes(p(0x75e154),'f2440f114598','action3 becomes2');
 // find_contacts does not parse work rows; only actual DS-list existence + friendship.
 field(p(0x757b62),'ds_exists');field(p(0x757da5),'human_friend');field(p(0x757f43),'human_friend');
 call(p(0x757f9c),steam?0x23205c0:0x22efeb0);bytes(p(0x757fae),'0f9fc0','friendship > argument0');
 // mark known writes numeric REAL1, not NPC reciprocal relations.
 field(k(0xc1a08e),'human_known_relations');bytes(k(0xc1a051),'c745bc00000000','known value REAL kind');
 eq(raw(k(0xc1a058),4),'f20f1005','known one literal');const one=k(0xc1a058)+8+b.readInt32LE(off(k(0xc1a058))+4);eq(b.readDoubleLE(off(one)),1,'known REAL1');call(k(0xc1a7ae),'relations_mark_known');
 // Audit all human_friend field references in original Gostart, including excluded CEO.
 const gf=fn(g(0x869330)),refs=[];for(let r=gf.start;r<gf.end-6;r++){const o=off(r);if(b[o]!==0x8b||(b[o+1]&0xc7)!==5)continue;try{const t=r+6+b.readInt32LE(o+2);if(str(Number(b.readBigUInt64LE(off(t-8)))-base)==='human_friend')refs.push(r);}catch{}}
 eq(refs,[0x86a301,0x86a370,0x86a3f6,0x86a465,0x86a622,0x86a692,0x86a702,0x86a8c3,0x86a930,0x86b7f6,0x86c883,0x86c911].map(g),'complete original Gostart friendship sites');
 results.push({edition,textSha256:hash,entries:entries.map(r=>({rva:r.toString(16),end:fn(r).end.toString(16),name:name(r)})),records,scope:'Source recipe only. No actual NPC UUID catalog/random receipt adapter, native calls, RNG sampling, grants or ActorReady.'});
}
fs.mkdirSync(path.join(__dirname,'build'),{recursive:true});fs.writeFileSync(path.join(__dirname,'build/private-contacts-opening-native-proof.json'),JSON.stringify({checks,results},null,2)+'\n');
console.log(checks+' paired original contact recipe checks PASS; read-only source proof only');
