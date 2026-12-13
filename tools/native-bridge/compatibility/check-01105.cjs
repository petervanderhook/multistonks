// Run with Node and the original Steam and GOG game folders, in that order.
// Check that the addresses actually used by the bridge agree across modules.
'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const read = name => fs.readFileSync(path.join(__dirname, '..', name), 'utf8');
const numbers = text => text.match(/0x[\da-f]+/gi).map(Number);
const clock = read('clock-rate/native-clock-rate.cpp');
const saves = read('actor-initialization/native-save-checkpoint.cpp');
const stages = read('day-transition/native-daily-stages.cpp');
const quiet = read('day-transition/quiet-trace-sites.generated.hpp');

function check(root, edition, index) {
    const exe = fs.readFileSync(path.join(root, 'STONKS-9800.exe'));
    const pe = exe.readUInt32LE(60);
    const section = pe + 24 + exe.readUInt16LE(pe + 20);
    assert.equal(exe.toString('ascii', section, section + 5), '.text');
    const offset = exe.readUInt32LE(section + 20) - exe.readUInt32LE(section + 12);
    function expectBytes(rva, bytes) {
        assert.deepEqual(exe.subarray(offset + rva, offset + rva + bytes.length),
            Buffer.from(bytes), edition + ' fingerprint at 0x' + rva.toString(16));
    }
    function call(rva, target) {
        expectBytes(rva, [0xe8]);
        assert.equal(rva + 5 + exe.readInt32LE(offset + rva + 1), target,
            edition + ' call destination at 0x' + rva.toString(16));
    }
    const address = name => numbers(clock.match(new RegExp(name + '=base[^;]+'))[0])[index];
    const fingerprints = [...clock.matchAll(/array<unsigned char,(5|11)>\{([^}]+)\}/g)];
    assert.equal(fingerprints.length, 4);
    expectBytes(address('call'), numbers(fingerprints[index][2]));
    expectBytes(address('threshold'), numbers(fingerprints[2 + index][2]));
    call(address('call'), address('helper'));

    const pins = numbers(saves.match(new RegExp('Edition::' + edition + '\\)return Pins\\{([^}]+)'))[1]);
    assert.equal(pins.length, 15);
    for (const [ret, entry] of [[2,1], [6,5], [8,7], [10,9], [11,9]]) {
        call(pins[ret] - 5, pins[entry]);
    }
    const evidence = read('actor-initialization/native-save-evidence.cpp');
    const entry = '0x' + pins[1].toString(16);
    const hooks = numbers(evidence.match(new RegExp('return \\{' + entry + '[^}]+'))[0]);
    assert.deepEqual(hooks.slice(0, 4), [pins[1], pins[5], pins[7], pins[9]]);
    call(pins[12] - 5, hooks[4]);
    call(pins[14] - 5, hooks[4]);
    function array(source, name) {
        return numbers(source.match(new RegExp(name + '\\{([^}]+)', 'i'))[1]);
    }
    const timings = array(stages, edition + 'Calls');
    const trace = [...array(stages, edition + 'CompanyTraceCalls'), ...array(quiet, edition + 'QuietTraceCalls')];
    assert.equal(new Set(timings).size, 10);
    assert.equal(new Set(trace).size, 53);
    const routine = name => numbers(stages.match(new RegExp(' ' + name + '\\(\\) const[^;]+'))[0])[index];
    for (const rva of timings) call(rva, routine('Entry'));
    for (const rva of trace) call(rva, routine('TraceEntry'));

    for (const [file, count] of [['src/speed-policy.generated.hpp', 10], ['topbar/native-topbar.cpp', 4]]) {
        const patches = [...read(file).matchAll(/\{(0x[0-9a-f]+),([56]),\{([^}]+)\}/g)];
        assert.equal(patches.length, 2 * count);
        for (const [, rva, size, original] of patches.slice(index * count, (index + 1) * count)) {
            expectBytes(Number(rva), original.split(',').slice(0, Number(size)).map(Number));
        }
    }
    console.log(edition + ' clock, checkpoint, daily callbacks and UI fingerprints verified');
}

assert.equal(process.argv.length, 4, 'Expected Steam and GOG game directories');
check(process.argv[2], 'Steam', 0);
check(process.argv[3], 'Gog', 1);
