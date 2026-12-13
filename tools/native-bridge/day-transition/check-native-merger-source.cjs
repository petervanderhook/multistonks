// Original-byte/call qualification only; native two-owner behavior is a separate test.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const root=path.resolve(__dirname,'..'),runtime=fs.readFileSync(path.join(root,'client-character/native-client-trades.cpp'),'utf8'),host=fs.readFileSync(path.join(root,'gameplay/native-gameplay.cpp'),'utf8');
for(const [edition,file,start,hash,caller,round,calls] of [
 ['GOG',path.join(root,'.local/original-assets/gog-0.11.0.3/STONKS-9800.exe'),0xbcbca0,'05d01ff51d70e864c9c25b24f334cc3a35f7a9d9b6c73d7269b8abbe2582327a',0x5211fc,0x22d7520,[0x520b47,0x520e1d]],
 ['Steam','C:/Program Files (x86)/Steam/steamapps/common/STONKS-9800/STONKS-9800.exe',0xbdb180,'09b68427ade8bd1531ed972a5cdf7328bdca89bd70998dd18e8bf8d7da40df00',0x52376c,0x2307c30,[0x5230b7,0x52338d]]]){
 const bytes=fs.readFileSync(file),pe=bytes.readUInt32LE(60),first=pe+24+bytes.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<bytes.readUInt16LE(pe+6);i++){const p=first+40*i;sections.push({rva:bytes.readUInt32LE(p+12),size:bytes.readUInt32LE(p+16),offset:bytes.readUInt32LE(p+20)});}
 const off=r=>{const s=sections.find(s=>r>=s.rva&&r<s.rva+s.size);assert(s);return s.offset+r-s.rva;};
 assert.equal(crypto.createHash('sha256').update(bytes.subarray(off(start),off(start)+5591)).digest('hex'),hash,edition+' original share-add body');
 assert(runtime.includes(hash)&&runtime.includes('0x'+start.toString(16)));
 for(const [at,target] of [[caller,start],...calls.map(c=>[c,round])]){assert.equal(bytes[off(at)],0xe8);assert.equal(at+5+bytes.readInt32LE(off(at)+1),target);}
 const cell=edition==='GOG'?0x34a6c88:0x354aa40,name=edition==='GOG'?0x2e835d4:0x2ebe774;
 assert.equal(bytes.readBigUInt64LE(off(cell)-8),0x140000000n+BigInt(name));
 assert.equal(bytes.subarray(off(name),off(name)+6).toString('ascii'),'round\0');
 assert(host.includes('0x'+name.toString(16)),edition+' builtin name pinned through original AOT metadata');
}
console.log('PASS paired share-add bodies, six AOT CALL targets and original round metadata; native transfer runtime unproven');
