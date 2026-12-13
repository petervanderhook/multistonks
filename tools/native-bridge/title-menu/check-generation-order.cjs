// Paired original-PE ordering plus actual mod callback bodies. No game calls,
// save changes, executable patches or synthetic generation/issuer adoption.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict'),vm=require('node:vm');
const profiles=[{edition:'GOG',file:path.resolve(__dirname,'../.local/original-assets/gog-0.11.0.3/STONKS-9800.exe'),hash:'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',create:0x1bc75c0,beforeLiteral:0x1bcb6e1,beforeCall:0x1bcb76b,generateCall:0x1be1206,generator:0x790990,companyLiteral:0x795513,companyEventCall:0x7955c7,startLiteral:0x1be58f7,startCall:0x1be597e,mods:0x9ce220},
{edition:'Steam',file:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe',hash:'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',create:0x1bfa6e0,beforeLiteral:0x1bfe84c,beforeCall:0x1bfe8d6,generateCall:0x1c14376,generator:0x793f20,companyLiteral:0x798aa3,companyEventCall:0x798b57,startLiteral:0x1c18a97,startCall:0x1c18b1e,mods:0x9dc770}];
for(let i=2;i<process.argv.length;i+=2){const option=process.argv[i];assert((option==='--gog'||option==='--steam')&&process.argv[i+1],'Use --gog <original.exe> or --steam <original.exe>');profiles.find(p=>p.edition.toLowerCase()===option.slice(2)).file=path.resolve(process.argv[i+1]);}
const reports=[];for(const p of profiles){const b=fs.readFileSync(p.file),pe=b.readUInt32LE(60),first=pe+24+b.readUInt16LE(pe+20),ss=[];
for(let i=0;i<b.readUInt16LE(pe+6);i++){let o=first+40*i;ss.push({name:b.toString('ascii',o,o+8).replace(/\0/g,''),r:b.readUInt32LE(o+12),o:b.readUInt32LE(o+20),n:b.readUInt32LE(o+16)});}
const off=r=>{let s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n).toString('hex');
const str=r=>{let o=off(r),e=b.indexOf(0,o);assert(e>=o&&e-o<200);return b.toString('utf8',o,e);};const t=ss.find(s=>s.name==='.text'),pd=ss.find(s=>s.name==='.pdata');assert.equal(crypto.createHash('sha256').update(b.subarray(t.o,t.o+t.n)).digest('hex'),p.hash);
const fns=[];for(let o=pd.o;o<pd.o+pd.n;o+=12)fns.push({start:b.readUInt32LE(o),end:b.readUInt32LE(o+4)});const fn=r=>{let f=fns.find(f=>r>=f.start&&r<f.end);assert(f);return f;};
const init=new Map();for(let o=t.o+7;o<t.o+t.n-7;o++)if(b[o]===0x48&&b[o+1]===0x8d&&b[o+2]===0x0d&&b[o-7]===0x48&&b[o-6]===0x8d&&b[o-5]===0x15){const r=t.r+o-t.o;try{init.set(r+7+b.readInt32LE(o+3),str(r+b.readInt32LE(o-4)));}catch{}}
const literal=(r,text)=>{assert.equal(raw(r,3),'488d15');const target=r+7+b.readInt32LE(off(r)+3);assert.equal(init.get(target),text);return {rva:r.toString(16),text,bytes:raw(r,7)};};
const call=(r,target)=>{assert.equal(raw(r,1),'e8');assert.equal(r+5+b.readInt32LE(off(r)+1),target);return {rva:r.toString(16),target:target.toString(16),bytes:raw(r,5)};};
for(const r of [p.beforeLiteral,p.beforeCall,p.generateCall,p.startLiteral,p.startCall])assert.equal(fn(r).start,p.create);
assert.equal(fn(p.companyLiteral).start,p.generator);assert.equal(fn(p.companyEventCall).start,p.generator);
assert(p.beforeLiteral<p.beforeCall&&p.beforeCall<p.generateCall&&p.generateCall<p.startLiteral&&p.startLiteral<p.startCall);
reports.push({edition:p.edition,textSha256:p.hash,before:literal(p.beforeLiteral,'start_game_before'),beforeCall:call(p.beforeCall,p.mods),generate:call(p.generateCall,p.generator),company:literal(p.companyLiteral,'on_company_create'),companyEventCall:call(p.companyEventCall,p.mods),start:literal(p.startLiteral,'start_game'),startCall:call(p.startCall,p.mods)});}
const source=fs.readFileSync(process.env.STONKS_MEOW_SOURCE || path.resolve(__dirname,'../../../mods/stonks_multiplayer.meow'),'utf8');
const body=name=>{const start=source.indexOf('  '+name+': fun (');assert(start>=0,name);const end=source.indexOf('\n  },',start);assert(end>start);return source.slice(source.indexOf('{',start)+1,end);};
const translate=text=>text.replace(/--[^\r\n]*/g,'').replace(/\band\b/g,'&&').replace(/\bor\b/g,'||');
const generationName='stonks_mp_native_company_generations',globals=new Map();let exported,copyArrays=false;
const copy=value=>copyArrays&&Array.isArray(value)?value.slice():value;
const context=vm.createContext({multiplayer:{capture_enabled:false,session_role:'',session_ready:false,company_generations:[99]},array_create:(n,value)=>Array(n).fill(value),array_length:value=>value.length,is_array:Array.isArray,is_real:value=>typeof value==='number',floor:Math.floor,string:String,is_undefined:value=>value===undefined,is_struct:value=>value!==null&&typeof value==='object'&&!Array.isArray(value),variable_struct_exists:(value,key)=>Object.hasOwn(value,key),native_hex:(value,length)=>typeof value==='string'&&value.length===length&&/^[0-9a-f]+$/.test(value),variable_global_exists:name=>globals.has(name),variable_global_get:name=>copy(globals.get(name)),variable_global_set:(name,value)=>{assert.equal(name,generationName);exported=copy(value);globals.set(name,exported);}});
for(const name of ['mp_guest_integer','mp_native_company_generations','mp_market_issuer_id']){const start=source.indexOf(name+' = fun (');assert(start>=0,name);const end=source.indexOf('\n}',start);assert(end>start);vm.runInContext(translate(source.slice(start,end+2)).replace(' = fun (',' = function ('),context);}
const before=body('start_game_before'),start=body('start_game'),company=body('on_company_create');assert(!start.includes('company_generations'),'Late start_game must not erase created generations');
assert(before.includes('array_create(30, 0)')&&before.includes('variable_global_set("stonks_mp_native_company_generations", multiplayer.company_generations)'));
vm.runInContext('(function(){'+translate(before)+'})()',context);assert.equal(exported.length,30);assert(exported.every(x=>x===0));
const created=vm.runInContext('(function(info){'+translate(company)+'})',context);for(let slot=0;slot<14;++slot)created({slot});
assert.equal(exported,context.multiplayer.company_generations);assert(exported.slice(0,14).every(x=>x===1));
assert(exported.slice(14).every(x=>x===0),'uncreated slots remain uncreated');
assert.equal(context.multiplayer.capture_enabled,false);assert.equal(context.multiplayer.session_role,'');assert.equal(context.multiplayer.session_ready,false);
created({slot:4});assert.equal(exported[4],2);assert(exported.slice(0,4).every(x=>x===1)&&exported.slice(5,14).every(x=>x===1));
vm.runInContext('(function(){'+translate(before)+'})()',context);assert(exported.every(x=>x===0));assert.equal(exported,context.multiplayer.company_generations);
for(const slot of [-1,30])created({slot});assert(exported.every(x=>x===0));
// A native mirror replaces the exported array while the module retains its old
// value. Exercise detached reads/writes too: no correctness relies on JS aliases.
const stale=context.multiplayer.company_generations;const canonical=Array(30).fill(0);canonical[4]=7;globals.set(generationName,canonical);copyArrays=true;
assert.equal(context.mp_market_issuer_id(4),'4/7');assert(stale.every(x=>x===0));
created({slot:4});assert.equal(exported[4],8);assert.equal(context.multiplayer.company_generations[4],8);assert.equal(context.mp_market_issuer_id(4),'4/8');assert.equal(canonical[4],7);assert(stale.every(x=>x===0));
for(const slot of [-1,30,0.5,'4',NaN,Infinity]){const before=exported.slice();created({slot});assert.deepEqual(exported,before);assert.equal(context.mp_market_issuer_id(slot),undefined);}
for(const info of [null,{},[]]){const before=exported.slice();created(info);assert.deepEqual(exported,before);}
for(const invalid of [undefined,Array(29).fill(0),Array(31).fill(0),...[-1,0.5,'7',NaN,Infinity,9007199254740992].map(value=>{const a=Array(30).fill(0);a[4]=value;return a;})]){if(invalid===undefined)globals.delete(generationName);else globals.set(generationName,invalid);const before=context.multiplayer.company_generations.slice();created({slot:4});assert.deepEqual(context.multiplayer.company_generations,before);assert.equal(context.mp_market_issuer_id(4),undefined);assert.equal(globals.get(generationName),invalid);}
globals.set(generationName,Array(30).fill(0));assert.equal(context.mp_market_issuer_id(4),undefined,'zero has no fabricated issuer');created({slot:4});assert.equal(context.mp_market_issuer_id(4),'4/1');
const maximum=Array(30).fill(0);maximum[4]=9007199254740991;globals.set(generationName,maximum);created({slot:4});assert.equal(globals.get(generationName),maximum);assert.equal(maximum[4],9007199254740991,'overflow never creates an inexact generation');
globals.set('stonks_mp_authoritative_issuer_ids',Array(5).fill('a'.repeat(32)));assert.equal(context.mp_market_issuer_id(4),'a'.repeat(32),'authoritative IDs retain precedence');globals.delete('stonks_mp_authoritative_issuer_ids');
copyArrays=false;vm.runInContext('(function(){'+translate(before)+'})()',context);assert(exported.every(x=>x===0));assert.equal(exported,context.multiplayer.company_generations);
assert.equal(context.multiplayer.capture_enabled,false);assert.equal(context.multiplayer.session_role,'');assert.equal(context.multiplayer.session_ready,false);
fs.mkdirSync(path.join(__dirname,'build'),{recursive:true});fs.writeFileSync(path.join(__dirname,'build/generation-order-proof.json'),JSON.stringify(reports,null,2)+'\n');
console.log(JSON.stringify({status:'PASS',editions:reports.map(x=>x.edition),scope:'native emitter order; empty-role creation/recreation; replaced export and detached-array reads/writes; reset; strict shape/slot/overflow rejection; authoritative-ID precedence; authority unchanged',nativeRuntime:false}));
