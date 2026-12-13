// Read-only native portfolio evidence, not a native executor or actor codec.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const paths={GOG:'C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe',Steam:'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe'};
for(let i=2;i<process.argv.length;i+=2){const k=process.argv[i].replace(/^--/,'');assert(k in paths&&process.argv[i+1],'Use --GOG EXE --Steam EXE');paths[k]=process.argv[i+1];}
const header=fs.readFileSync(path.join(__dirname,'actor-portfolio-schema.hpp'),'utf8');
const fields=Array.from(header.matchAll(/Descriptor\{"([a-z_]+)"/g),m=>m[1]);assert.equal(fields.length,14);assert.equal(new Set(fields).size,14);
const proposed=Array.from(header.matchAll(/Descriptor\{"([a-z_]+)"[^\n]+Status::ProposedPartial/g),m=>m[1]);
assert.deepEqual(proposed,['company_dohod','company_short_costs','company_pending_shares','company_pending_own','short_dolg','portfolio_history'],'Exactly six accepted missing observations');
const dependencies=Array.from(header.match(/SharedDependencies\s*\{([^}]+)\}/)[1].matchAll(/"([a-z_]+)"/g),m=>m[1]);
const deferred=Array.from(header.match(/DeferredFields\s*\{([^}]+)\}/)[1].matchAll(/"([a-z_]+)"/g),m=>m[1]);
for(const flag of ['StableIssuerIdentityProved','NativeSlotIsDurableIssuerIdentity','FullPrivatePortfolioCoverageProved','AuthoritativeActorPortfolio'])assert(header.includes(flag+' = false'));
const savedNames=['company_ac_average','company_ac_bought_number','company_limit_kil_perk','company_limit_kil','short_dolg','portfolio_history'];
const profiles=[{edition:'GOG',hash:'c5801386e0d75292227396e667cba3cf4bf93e079eaa835558452ce7315e2159',
 saved:[0x1bd01af,0x1bd018e,0x1bcf7a1,0x1bd00e9,0x1bcdd4f,0x1bcf570],companySaved:[0xcd16cf,0xcd1fd1,0xcd21bb,0xcd23a5,0xcd258f,0xcd2779],
 ownShare:0xbf45b6,ownIssued:0xbf442b,ownDiv:0xbf470c,ownMul:0xbf476c,hundred:0xbf475a,
 priceIssued:0xbf3eca,priceCapital:0xbf4055,priceDiv:0xbf41a8,
 div:0x248570,divOp:0x2485d5,mul:0x2488e0,mulOp:0x24896a,
 shortPrice:0x1840280,shortMul:0x1840427,shortRateMul:0x184047f,shortDiv:0x18404ea,rateLoad:0x18400a0,daysLoad:0x18400a9,
 typeA:0xbcb5ef,typeB:0xbcb663,floor:0xbcc04e},
 {edition:'Steam',hash:'7eb6fddcf9d39e18863faeff617a17cbfb50c6550e6080f9f818ea657cba90f8',
 saved:[0x1c03341,0x1c03320,0x1c02933,0x1c0327b,0x1c00ec9,0x1c02702],companySaved:[0xce279f,0xce30a1,0xce328b,0xce3475,0xce365f,0xce3849],
 ownShare:0xc04226,ownIssued:0xc0409b,ownDiv:0xc0437c,ownMul:0xc043dc,hundred:0xc043ca,
 priceIssued:0xc03b3a,priceCapital:0xc03cc5,priceDiv:0xc03e18,
 div:0x24b100,divOp:0x24b165,mul:0x24b470,mulOp:0x24b4fa,
 shortPrice:0x1872010,shortMul:0x18721b7,shortRateMul:0x187220f,shortDiv:0x187227a,rateLoad:0x1871e30,daysLoad:0x1871e39,
 typeA:0xbdaacf,typeB:0xbdab43,floor:0xbdb52e}];
function inspect(p){
 const b=fs.readFileSync(paths[p.edition]),pe=b.readUInt32LE(60),first=pe+24+b.readUInt16LE(pe+20),ss=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const a=first+i*40;ss.push({name:b.toString('ascii',a,a+8).replace(/\0/g,''),r:b.readUInt32LE(a+12),n:b.readUInt32LE(a+16),o:b.readUInt32LE(a+20)});}
 const off=r=>{const s=ss.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;},raw=(r,n)=>b.subarray(off(r),off(r)+n).toString('hex');
 const str=r=>{const o=off(r),e=b.indexOf(0,o);assert(e>=o&&e-o<240);return b.toString('ascii',o,e);};
 const text=ss.find(s=>s.name==='.text'),pdata=ss.find(s=>s.name==='.pdata');assert.equal(crypto.createHash('sha256').update(b.subarray(text.o,text.o+text.n)).digest('hex'),p.hash);
 const fns=[];for(let a=pdata.o;a<pdata.o+pdata.n;a+=12)fns.push({start:b.readUInt32LE(a),end:b.readUInt32LE(a+4)});
 function fn(r){let lo=0,hi=fns.length-1;while(lo<=hi){const m=(lo+hi)>>1,f=fns[m];if(r<f.start)hi=m-1;else if(r>=f.end)lo=m+1;else return f;}return null;}
 const leas=[],index=new Map(),routines=new Map(),byStart=new Map();
 for(let a=text.o;a<text.o+text.n-7;a++)if((b[a]===0x48||b[a]===0x4c)&&b[a+1]===0x8d&&(b[a+2]&0xc7)===5){const r=text.r+a-text.o,t=r+7+b.readInt32LE(a+3),l={r,t};leas.push(l);if(!index.has(t))index.set(t,[]);index.get(t).push(l);
  try{const n=str(t);if(n.startsWith('gml_')){const f=fn(r);if(f&&r<f.start+0x400&&!byStart.has(f.start)){routines.set(n,f);byStart.set(f.start,n);}}}catch{}}
 const body=name=>{const f=routines.get(name);assert(f,'Native routine '+name);return f;};
 function reference(r,expected){const o=off(r),pre=b[o]>=0x40&&b[o]<=0x4f?1:0,n=6+pre;assert.equal(b[o+pre],0x8b);assert.equal(b[o+pre+1]&0xc7,5);const t=r+n+b.readInt32LE(o+pre+2),name=str(Number(b.readBigUInt64LE(off(t-8)))-0x140000000);if(expected)assert.equal(name,expected);return {rva:r.toString(16),name,bytes:raw(r,n)};}
 function call(r,target){assert.equal(raw(r,1),'e8');const t=r+5+b.readInt32LE(off(r)+1);if(target!==undefined)assert.equal(t,target);return {rva:r.toString(16),target:t.toString(16),name:byStart.get(t)??null,bytes:raw(r,5)};}
 function refs(f,wanted){const out=[];for(let r=f.start;r<f.end-7;r++){const o=off(r),pre=b[o]>=0x40&&b[o]<=0x4f?1:0;if(b[o+pre]!==0x8b||(b[o+pre+1]&0xc7)!==5)continue;try{const v=reference(r);if(wanted.includes(v.name))out.push(v);}catch{}}return out;}
 function calls(f){const out=[];for(let r=f.start;r<f.end-5;r++)if(b[off(r)]===0xe8){const t=r+5+b.readInt32LE(off(r)+1);if(byStart.has(t))out.push(call(r));}return out;}
 const saved=savedNames.map((name,i)=>{const r=p.saved[i],l=leas.find(l=>l.r===r);assert(l);const init=index.get(l.t).find(l=>raw(l.r,3)==='488d0d'&&raw(l.r-7,3)==='488d15');assert(init);const t=init.r+b.readInt32LE(off(init.r-7)+3);assert.equal(str(t),name);return {name,rva:r.toString(16),bytes:raw(r,7),initializer:init.r.toString(16)};});
 const companySaved=p.companySaved.map((r,i)=>({...reference(r,['company_ac','company_rashod','company_dohod','company_short','company_short_borrowed','company_short_costs'][i]),arrayGetter:call(r+14,p.edition==='GOG'?0x22dac00:0x230b310)}));
 for(const v of companySaved)assert.equal(fn(parseInt(v.rva,16)).start,body('gml_Script_savegame').start);
 const quantity=reference(p.ownShare,'company_ac'),issued=reference(p.ownIssued,'company_number_a');assert.equal(fn(p.ownShare).start,body('gml_Script_stock_procent_in_player').start);
 const ownDivide=call(p.ownDiv,p.div),ownMultiply=call(p.ownMul,p.mul);assert.equal(raw(p.hundred,8),'c744247064000000');
 assert.equal(raw(p.divOp,4),'f20f5ec8');assert.equal(raw(p.mulOp,4),'f20f5903');
 const priceCapital=reference(p.priceCapital,'company_stockprice'),priceSupply=reference(p.priceIssued,'company_number_a'),priceDivide=call(p.priceDiv,p.div);
 const sharesDelta=p.edition==='Steam'?0xf4e0:0,dealDelta=p.edition==='Steam'?0x31d90:0;
 const average={oldPosition:reference(0xbcc1c1+sharesDelta,'company_ac'),oldAverage:reference(0xbcc362+sharesDelta,'company_ac_average'),
  weightedProducts:[call(0xbcc8d7+sharesDelta,p.mul),call(0xbcc923+sharesDelta,p.mul)],weightedSum:call(0xbcc970+sharesDelta,p.edition==='Steam'?0x24aba0:0x248010),divide:call(0xbcc9b7+sharesDelta,p.div),
  dealUnitPriceDivide:call(0x17fa290+dealDelta,p.div),dealAddsShares:call(0x17fa2eb+dealDelta,body('gml_Script_player_shares_add').start)};
 assert.equal(fn(p.priceDiv).start,body('gml_Script_price_stock').start);assert.equal(fn(p.shortPrice).start,body('gml_Script_short_costs_accrue_daily').start);
 function constant(r,expected){assert.equal(raw(r,4),'f2440f10');const t=r+9+b.readInt32LE(off(r)+5);assert.equal(b.readDoubleLE(off(t)),expected);return {rva:r.toString(16),constantRva:t.toString(16),value:expected,bytes:raw(r,9)};}
 const dailyShort={price:call(p.shortPrice,body('gml_Script_price_stock').start),multiply:call(p.shortMul,p.mul),rateMultiply:call(p.shortRateMul,p.mul),divide:call(p.shortDiv,p.div),rate:constant(p.rateLoad,.13),days:constant(p.daysLoad,360)};
 assert.equal(raw(p.typeA,6),'41837c240c02');assert.equal(raw(p.typeB,5),'41837d0c02');
 const shape={slotArrayKinds:[{rva:p.typeA.toString(16),bytes:raw(p.typeA,6)},{rva:p.typeB.toString(16),bytes:raw(p.typeB,5)}],incomingQuantityFloor:reference(p.floor,'floor')};
 const history=refs(body('gml_Script_portfolio_history_state'),['portfolio_history','is_struct','items','is_array','v']);for(const name of ['portfolio_history','is_struct','items','is_array','v'])assert(history.some(r=>r.name===name));
 const historyKeys=Array.from(header.match(/KnownHistoryRecordKeys\s*\{([^}]+)\}/)[1].matchAll(/"([a-z_]+)"/g),m=>m[1]);
 const historyRecords=[...routines.entries()].filter(([n])=>/^gml_Script____struct___7[45]@portfolio_history_record@/.test(n)).map(([name,f])=>({name,fields:refs(f,historyKeys)}));
 assert.equal(historyRecords.length,2);for(const key of historyKeys)assert(historyRecords.some(r=>r.fields.some(v=>v.name===key)),'Original history key union '+key);
 // Long/short record constructors differ; union keys are not mandatory members.
 const names=['gml_Script_player_shares_add','gml_Script_share_deal_apply','gml_Script_player_fill_price','gml_Script_short_cover_deliver','gml_Script_short_costs_accrue_daily','gml_Script_portfolio_history_record','gml_Script_company_dividend_yield','gml_Script_split_company','gml_Script_company_slot_clear','gml_Script_delete_company','gml_Object_o_birza_Other_10','gml_Object_o_control_Other_10'];
 const nativePaths=names.map(name=>({name,...body(name),fields:refs(body(name),[...fields,...dependencies,...deferred]),calls:calls(body(name))}));
 const trade=nativePaths.find(p=>p.name==='gml_Object_o_birza_Other_10'),settlement=nativePaths.find(p=>p.name==='gml_Object_o_control_Other_10');for(const name of ['company_ac','company_short','company_short_borrowed','company_pending_shares'])assert(trade.fields.some(r=>r.name===name));for(const name of ['company_pending_shares','company_pending_own','company_dohod'])assert(settlement.fields.some(r=>r.name===name));
 return {edition:p.edition,textSha256:p.hash,saved,companySaved,units:{ownership:{quantity,issued,divide:ownDivide,multiply:ownMultiply,hundred:{rva:p.hundred.toString(16),bytes:raw(p.hundred,8)},formula:'company_ac/company_number_a*100'},price:{capital:priceCapital,supply:priceSupply,divide:priceDivide,formula:'company_stockprice/company_number_a'},average,dailyShort},shape,history,historyRecords,paths:nativePaths,
  gaps:['Native slot/name are not durable issuer IDs. Create/delete/replacement/split lifecycle binding not proved.','No complete actor/private partition for deferred fields. No all-path whole-integer or cent scaling proof.','Partial observation proposal only; existing reader is not edited by this checker.']};
}
const report=profiles.map(inspect),dir=path.join(__dirname,'build');fs.mkdirSync(dir,{recursive:true});fs.writeFileSync(path.join(dir,'actor-portfolio-schema-proof.json'),JSON.stringify(report,null,2)+'\n');
console.log(JSON.stringify({status:'PASS',editions:report.map(r=>r.edition),descriptors:fields.length,proposed:6,scope:'original .text, native saved names/special company rows, share/price/short-cost arithmetic, array/history kinds, trade/settlement/split/lifecycle references',coverage:'Partial; stable issuer identity unproved'}));
