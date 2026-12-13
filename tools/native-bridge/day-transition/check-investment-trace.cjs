// Pinned, disk-only verification of the single array diagnostic site. Review
// native disassembly in development temp; do not ship native extracted text.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const root=path.resolve(__dirname,'../../..'),tmp=require('node:os').tmpdir();
const specs=[
 ['Steam',path.join(root,'STONKS-9800.exe'),'000551a2b149ebb44a71f992a771f15f00dc66df3eea275472788e239de32ffe','stonks-native-inspection',0x1ca9275,0x9ac360,0x2d5eb68,'8890h','34977C0'],
 ['GOG','C:/Program Files/GOG Galaxy/Games/STONKS-9800 Stock Market Simulator/STONKS-9800.exe','520417b997eb2bc170e954db793887a342ed859c974ba4645bc539ae8d4ba1b3','stonks-gog-native-inspection',0x1c760ec,0x99ea30,0x2d25ad8,'8848h','34547C0']
];
const results=[];function ensure(ok,why){if(!ok)throw Error(why);}
for(const [edition,file,hash,temp,site,entry,nameRva,cache,undef] of specs){
 const b=fs.readFileSync(file);ensure(crypto.createHash('sha256').update(b).digest('hex')===hash,'Original hash '+edition);
 const pe=b.readUInt32LE(60),st=pe+24+b.readUInt16LE(pe+20),sections=[];
 for(let i=0;i<b.readUInt16LE(pe+6);i++){const p=st+40*i;sections.push({rva:b.readUInt32LE(p+12),size:b.readUInt32LE(p+16),offset:b.readUInt32LE(p+20)});}
 const off=rva=>{const s=sections.find(s=>rva>=s.rva&&rva<s.rva+s.size);ensure(s,'Address mapping');return s.offset+rva-s.rva;};
 const p=off(site);ensure(b[p]===0xe8&&site+5+b.readInt32LE(p+1)===entry,'Array trace target');
 const n=off(nameRva);ensure(b.toString('ascii',n,b.indexOf(0,n))==='gml_Script_trace','Actual native script name');
 ensure(b.subarray(off(entry+0x13e),off(entry+0x13e)+10).equals(Buffer.from('c7470c050000004c8937','hex')),'Native result undefined initialization');
 const rows=fs.readFileSync(path.join(tmp,temp,'gml_Object_o_control_Other_10.txt'),'utf8').split(/\r?\n/);
 const at=rows.findIndex(s=>s.startsWith((0x140000000+site).toString(16)+' '));ensure(at>=130,'Array site disassembly');
 const before=rows.slice(at-130,at).join('\n');
 ensure(before.includes('mov rdx,[rsp+'+cache+']')&&before.includes('mov r9d,2')&&before.toUpperCase().includes('LEA RDX,[14'+undef+'H]'),'Native array arg and undefined arg1');
 const cached=rows.findIndex(s=>s.includes('mov [rsp+'+cache+'],rax'));
 ensure(cached>=2&&rows[cached-3].endsWith('; var invest'),'Cached source is native global.invest');
 ensure(!/\brax\b/.test(rows.slice(at+1,at+4).join('\n')),'Trace return ignored');
 const trace=fs.readFileSync(path.join(tmp,temp,'rva_'+entry.toString(16)+'.txt'),'utf8');
 const variables=[...new Set([...trace.matchAll(/; var ([^\r\n]+)/g)].map(m=>m[1]))].sort();
 ensure(JSON.stringify(variables)===JSON.stringify(['autotest_trace_ms','autotest_trace_n','current_time','debug','logger','show_debug_message','variable_global_exists'].sort()),'Trace only diagnostic native variables');
 results.push({edition,callRva:site.toString(16),returnRva:(site+5).toString(16),traceEntry:entry.toString(16),source:'global.invest',argc:2,arg1:'undefined',returnValue:'undefined-and-unused',nativeVariables:variables});
}
fs.writeFileSync(path.join(__dirname,'investment-trace-static-results.json'),JSON.stringify({status:'PASS',nativeGameCalled:false,results},null,2)+'\n');
console.log(JSON.stringify({status:'PASS',editions:results.length,nativeGameCalled:false}));
