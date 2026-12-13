const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict'),crypto=require('node:crypto');
const file=path.join(__dirname,'../day-transition/build/other10-owned-context/reviewed-mapping.json'),bytes=fs.readFileSync(file),mapping=JSON.parse(bytes);
const supplement=require('./native-day-role-supplement.json');
const receivers=require('./check-native-day-context-receivers.cjs').validate();
const extension=require('./check-native-day-context-extension.cjs').validate();
const entries=mapping.results.map(r=>r.fields.filter(f=>f.role==='ActorPrivate'));assert(entries.every(e=>e.length===36));
const normal=new Set(['company_ac','company_short','company_dohod']);
for(const name of normal)assert(supplement.facts.some(f=>f.name===name&&f.receiver==='Global'&&f.scope==='ActorPrivate'));
for(const fact of receivers.doc.facts){assert(fact.receiver==='Global'&&fact.scope==='ActorPrivate');normal.add(fact.name);}
const identities=new Set();
const rows=entries[0].map((f,i)=>{const other=entries[1].find(g=>g.id===f.id);assert(other&&f.name===other.name);let receiver=f.outerReceiver;
 if(receiver==='Unknown'&&normal.has(f.name))receiver='Global';
 assert(['Global','Self','Unknown'].includes(receiver));
 const metadata=[f,other].map(g=>{const ids=new Set(g.consumers.map(c=>c.fieldMetadata).filter(Boolean));assert.equal(ids.size,1);return [...ids][0];});
 const receiverFact=receivers.doc.facts.find(g=>g.name===f.name);
 if(receiverFact){assert.equal(metadata[0],receiverFact.metadata.gog);assert.equal(metadata[1],receiverFact.metadata.steam);}
 identities.add(receiver+':'+f.name);return ` {"${f.name}",Receiver::${receiver==='Unknown'?'Unresolved':receiver},${['cars','houses'].includes(f.name)},${metadata[0]},${metadata[1]}},`;
});
for(const f of extension.facts){const key=f.receiver+':'+f.name;if(identities.has(key)){const row=rows.find(r=>r.includes(`"${f.name}",Receiver::${f.receiver},`));assert(row&&row.includes(f.metadata.gog+','+f.metadata.steam),'overlap keeps exact native metadata');continue;}identities.add(key);rows.push(` {"${f.name}",Receiver::${f.receiver},false,${f.metadata.gog},${f.metadata.steam}},`);}
assert.equal(rows.length,47);
const out=`// Source-only 47 current local roots: original36 plus enrolled private/availability union.\n// Original36 indices preserved; two added reason caches are TransientUI, not canonical world.\n// No runtime defaults, supported kinds, family/day permission or role rewrites.\n// Mapping SHA256 ${crypto.createHash('sha256').update(bytes).digest('hex')}\n// Outer receiver supplement SHA256 ${receivers.sha256}\n// Enrolled broker source SHA256 ${extension.brokerSha256}\n// Availability source SHA256 ${extension.availabilitySha256}\nconstexpr Descriptor Catalogue[RootCount]{\n${rows.join('\n')}\n};\n`;
fs.writeFileSync(path.join(__dirname,'native-day-context-catalogue.inc'),out);console.log('Generated47 exact receiver descriptors; original36 unchanged;6 enrolled private and5 availability additions;2 DS roots and all effect/resource gaps retained');
