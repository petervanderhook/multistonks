const fs=require('fs'),path=require('path'),crypto=require('crypto'),assert=require('assert/strict');
const root=path.resolve(__dirname,'..'),source=fs.readFileSync(path.join(__dirname,'native-client-trade-wallet.cpp'),'utf8');
let checks=0;function check(value,label){assert(value,label);checks++;}
const pins=[
 [0x1ae3560,0x1b16680,0x8d4a,'50e70863ce638e6fca8d163f02f13aecbbdc6706d6c20840a99f15abc6f274cd','ddb54db24ec6476deb013c5705da61b9a0b79e14717d2d2afdf4e843114e0d6c'],
 [0xbed390,0xbfc870,0xad3,'693d8abfc76b85c0babc3ad08c6315cee643ec6b798e05107b24ef9cd14a28e2','6c227da7d03c58686025cd23087329dfcb1eacfe0a785459e72445f15ed0b679'],
 [0x1ad40a0,0x1b071c0,0x866,'825991e4035108471a484a83b94bad3d025cfdb8c8b7f4fe1ee413bfda23bca3','d8966c36b2d90e3e0e35984fab7ca1f5e5d71b3d7a595f117df9363dd045e9d2'],
 [0x4fc280,0x4fe7f0,0x564,'43ce0dd582513618d664c1734438f68882c51d3f627fe40aca83a5786d2bb827','df594d8ad8d07ce11ad5d6a75f9018cac7abdcf15e401150c8f89343adc56690'],
 [0x753410,0x7569a0,0x21b0,'528f84a418742cdc25798e516894f51a67c2b20191e285e6d165ab2d1e1cb97d','358e1da148923914c13fcf6b28e5c1b4286130c06ec82711bbd46807b42e0bb1']];
for(const steam of [false,true]){const file=steam?'C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe':path.join(root,'build/smoke-gog/STONKS-9800.exe');const b=fs.readFileSync(file),pe=b.readUInt32LE(60),h=pe+24+b.readUInt16LE(pe+20),sections=[];for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=h+40*i;sections.push({r:b.readUInt32LE(p+12),o:b.readUInt32LE(p+20),n:b.readUInt32LE(p+16)});}const off=r=>{const s=sections.find(s=>r>=s.r&&r<s.r+s.n);assert(s);return s.o+r-s.r;};for(const p of pins){const start=p[steam?1:0],hash=crypto.createHash('sha256').update(b.subarray(off(start),off(start)+p[2])).digest('hex');check(hash===p[steam?4:3],'exact original native body');check(source.includes(hash),'production full-body SHA guard');}
 // Native Create binds get_stock_allowed_limit to the exact getter with its
 // actual exchange receiver, not a substitute ordinary/no-perk evaluator.
 const rva=steam?0x1b13514:0x1ae03f4;const p=off(rva);check(b.subarray(p,p+3).toString('hex')==='488d15','native bound getter LEA');check(rva+7+b.readInt32LE(p+3)===(steam?0x1b071c0:0x1ad40a0),'native bound getter target');
 const delta=steam?0x3590:0,mul=steam?0x24b470:0x2488e0;
 const bytes=(r,n)=>b.subarray(off(r),off(r)+n).toString('hex');
 const call=(r)=>{check(b[off(r)]===0xe8,'direct native call');return r+5+b.readInt32LE(off(r)+1);};
 const field=(r)=>{check(bytes(r,2)==='8b15','fixed native field lookup');const target=r+6+b.readInt32LE(off(r)+2),name=Number(b.readBigUInt64LE(off(target-8)))-0x140000000,start=off(name);return b.toString('ascii',start,b.indexOf(0,start));};
 check(field(0x753517+delta)==='kommisia','actual commission global');
 check(bytes(0x753e0e+delta,7)==='488b9540020000','sale loads cached kommisia');
 check(call(0x753e1c+delta)===mul,'sale multiplies positive gross by kommisia');
 check(call(0x7541ad+delta)===mul,'buy multiplies fill price only by quantity');
 check(bytes(mul+0x83,15)==='f20f1002488bc3f20f5903f20f1103','REAL helper is multiplication, not percent division');
 const figa=b.subarray(off(0x753410+delta),off(0x7555c0+delta));check(figa.indexOf(Buffer.from('488b9540020000','hex'))===figa.lastIndexOf(Buffer.from('488b9540020000','hex')),'only sale reads cached commission');
 // Native roll ranges are retained fractions (.92..995), independently
 // confirming that the multiplication above is not a percent-rate formula.
 for(const [r,expected] of [[0x16e6306,.995],[0x16e630e,.98],[0x16e631f,.97],[0x16e6327,.92],[0x16e6338,.99],[0x16e6340,.96]]){const at=r+(steam?0x31d90:0),target=at+8+b.readInt32LE(off(at)+4);check(bytes(at,3)==='f20f10'&&b.readDoubleLE(off(target))===expected,'native retained commission range');}
 const uiDelta=steam?0x33120:0;check(field(0x1affc66+uiDelta)==='comp_ac_buy','display reads current basket');check(field(0x1affccf+uiDelta)==='comp_ac_start','display reads cached starting holdings');check(field(0x1adf44f+uiDelta)==='comp_ac_start','native Create initializes display cache');check(field(0x1adf48b+uiDelta)==='company_ac','display baseline comes from real holdings');
 check(call(0x1affd1a+uiDelta)===(steam?0x24acf0:0x248160),'display sums basket and baseline');
}
for(const name of ['method_get_index','GetScriptData','method_get_self','get_stock_allowed_limit','porushennya','privatefsa::PlanFill','sobivartist'])check(source.includes(name),'required native/private seam');
check(!source.includes('GetInstanceObject('),'inactive-safe controller lookup');check(!source.includes('CallGameScriptEx(output,"gml_Script_gostart"'),'no world replay');check(!source.includes('player_apply_trade_impact'),'no local shared impact mutator');check(!source.includes('CreateDirectory'),'no native/private runtime mkdir');
const reserve=source.slice(source.indexOf('Result NativeClientTradeWallet::Reserve'),source.indexOf('Result NativeClientTradeWallet::Resolve'));
check(reserve.indexOf('s.Journal(q,"prepared"')<reserve.indexOf('s.pending=q'),'durable PREPARED before escrow ownership');check(reserve.indexOf('s.pending=q')<reserve.indexOf('s.Apply(writes)'),'escrow owned before native debit');check(reserve.indexOf('s.Apply(writes)')<reserve.indexOf('s.Journal(q,"reserved"'),'durable reserved after native debit');
check(!/diff_fsa[^\n]{0,40}==0/.test(source),'FSA world option not disabled to pass');
check(source.includes('LocalFee(q.gross,s.commission,q.side,'),'reservation uses side-specific native commission');
check(source.includes('UiHoldingCaches{"ac_vchera","comp_ac_start"}'),'both actual native holdings caches refresh');
const resolve=source.slice(source.indexOf('Result NativeClientTradeWallet::Resolve'));
check(resolve.includes('for(const auto* name:UiHoldingCaches)')&&resolve.indexOf('writes.push_back({name,a,b,*exchange})')<resolve.indexOf('s.Apply(writes)'),'both cache rows join existing checked transaction before any native write');
check(!resolve.includes('"comp_ac_buy"'),'accepted cache refresh does not clear/change native basket');
console.log(`PASS ${checks} paired native/source guards; not a live engine execution test`);
