// node web/test/o7map.test.js [baked.o7m]
// Checks the page's map reader against the same hand-made file the Rust
// reader is tested with (made by an independent script from
// docs/MAP_FORMAT.md), refuses damaged copies, and, if given a file baked by
// tools/mapbake from tools/mapbake/tests/fixture.osm, checks the road points
// against the coordinates of that fixture.
'use strict';
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const o7 = require('../o7map.js');

const golden = Uint8Array.from([
  0x4f, 0x37, 0x4d, 0x50, 0x01, 0x00, 0x00, 0x00, 0x80, 0xde, 0x80, 0x02, 0x40, 0xa0, 0xc4, 0xfb, 0x20, 0x65, 0x82, 0x02, 0xe0, 0x26, 0xc6, 0xfb, 0x0a, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x1a, 0x00, 0x00, 0x00, 0x01,
  0x0a, 0x00, 0x01, 0x03, 0x00, 0x64, 0xc8, 0x01, 0x64, 0x00, 0x00, 0x78, 0x02, 0x0a, 0x00, 0x00, 0x2c, 0x01, 0x90, 0x01, 0x04, 0x50, 0x69, 0x6e, 0x65, 0xf0, 0x6c, 0x91, 0x8d]);

assert.strictEqual(o7.crc32(new TextEncoder().encode('123456789'), 9), 0xCBF43926);

const m = o7.parse(golden);
assert.strictEqual(m.info.stepE6, 10);
assert.deepStrictEqual(m.lines, [{ kind: 'major', pts: [[100, 200], [150, 200], [150, 260]] }]);
assert.deepStrictEqual(m.labels, [{ x: 300, y: 400, text: 'Pine' }]);
const [lat, lon] = o7.toLatLon(m.info, 100, 200);
assert(Math.abs(lat - 42.002) < 1e-9 && Math.abs(lon - -70.999) < 1e-9);

// Every flipped byte and every cut is refused.
for (let i = 0; i < golden.length; i++) {
  const g = golden.slice(); g[i] ^= 0x55;
  assert.throws(() => o7.parse(g), /map file/, 'byte ' + i);
}
for (let n = 0; n < golden.length; n++) assert.throws(() => o7.parse(golden.slice(0, n)), /map file/, 'cut ' + n);
assert.throws(() => o7.parse(Uint8Array.from([...golden, 0])), /map file/);

if (process.argv[2]) {
  const f = o7.parse(fs.readFileSync(process.argv[2]));
  // tools/mapbake/tests/fixture.osm baked with step 10 into the area
  // 41.999..42.011, -71.001..-70.986: node 1 (42.0, -71.0) is grid (100, 100).
  const road = f.lines.filter((l) => l.kind === 'major');
  assert.strictEqual(road.length, 1);
  assert.deepStrictEqual(road[0].pts, [[100, 100], [1100, 100], [1100, 1100]]);
  assert.strictEqual(f.labels.length, 1);
  assert.strictEqual(f.labels[0].text, 'Pine & Fir');
  assert.deepStrictEqual(f.lines.map((l) => l.kind).sort(), ['highway', 'major', 'minor', 'water']);
  console.log('baked file ok:', f.lines.length, 'lines,', f.labels.length, 'label');
}
console.log('o7map ok');
