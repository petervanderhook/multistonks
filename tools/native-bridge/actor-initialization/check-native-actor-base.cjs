// Original registration/ownership facts and fixed reader scope only. No engine.
const fs=require('node:fs'),path=require('node:path'),cp=require('node:child_process'),assert=require('node:assert/strict');
const dir=__dirname,data=JSON.parse(fs.readFileSync(path.join(dir,'native-actor-partition.json'),'utf8'));
const cpp=fs.readFileSync(path.join(dir,'native-actor-base.cpp'),'utf8');
const declared=[...cpp.matchAll(/\{"([a-z_]+)",([DL]),([PS])\}/g)].map(m=>({name:m[1],encoding:m[2],role:m[3]}));
const privateFields=data.fields.filter(f=>f.scope==='Private'&&f.rowPolicy==='WholeValue').map(f=>f.name).sort();
assert.equal(privateFields.length,44);assert.deepEqual(declared.filter(f=>f.encoding==='D').map(f=>f.name).sort(),privateFields);
assert.deepEqual(declared.filter(f=>f.encoding==='L').map(f=>f.name).sort(),['cars','houses']);
for(const name of ['cars','houses']){const special=data.special.find(s=>s.id===name);assert.equal(special.scope,'Private');assert.equal(special.storage,'NativeDsList');assert.equal(special.components[0].representation,'DsListData');}
assert.deepEqual(declared.filter(f=>f.role==='S').map(f=>f.name).sort(),['birthday_day','birthday_month','myname','traits']);
for(const forbidden of ['CallGameScript','CallGameScriptEx','variable_global_set','variable_instance_set','variable_struct_set','ds_list_set','ds_list_add','ds_list_delete','MmCreateHook','gostart('])assert.ok(!cpp.includes(forbidden),forbidden);
const rows=cpp.slice(cpp.indexOf('h::Value Rows('),cpp.indexOf('\n};',cpp.indexOf('h::Value Rows(')));
assert.ok(rows.includes('list.m_Kind==VALUE_REF')&&rows.includes('"ds_exists",{list,RValue(2.0)}')&&rows.includes('"ds_list_size",{list}')&&rows.includes('"ds_list_find_value",{list,'),'opaque DS list operand is verified and passed unchanged');
for(const forbidden of ['Count(list','Number(list','list.To','list.m_i','list.m_Real','list.m_Pointer'])assert.ok(!rows.includes(forbidden),'no opaque list payload conversion: '+forbidden);
assert.ok(rows.includes('value.data=Text(row)'),'only detached string rows enter asset DATA');
assert.ok(cpp.includes('out.unavailable=std::move(unavailable)'),'per-field failure metadata survives sealing');
const decoder=fs.readFileSync(path.join(dir,'native-actor-base-decode.cpp'),'utf8');
for(const forbidden of ['CallBuiltin','CallGameScript','CreateFile','WriteFile','variable_global_set','variable_instance_set','RValue('])assert.ok(!decoder.includes(forbidden),'detached decoder has no native/file mutation: '+forbidden);
assert.ok(decoder.includes('encoded.bytes==bytes')&&decoder.includes('provenanceBytes==expected.bytes'),'exact canonical and trusted provenance byte equality');
cp.execFileSync(process.execPath,[path.join(dir,'check-native-actor-partition.cjs')],{stdio:'pipe'});
console.log('PASS actor-base scope:44 proved private fields +2 owned DS lists, selection inputs marked; paired native registration proof PASS; no runtime calls');
