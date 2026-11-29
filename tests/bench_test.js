// node tests/bench_test.js
const B = require("../web/bench.js"), assert = require("assert");
const mk = (n, base, spikeEvery, spike) => Array.from({ length: n }, (_, i) => (i % spikeEvery === 0 ? spike : base));
// 1) parse: PresentMon CSV with extra columns
const csv = "Application,MsBetweenPresents,Dropped\n" + mk(200, 10, 50, 40).map(v => `game.exe,${v},0`).join("\n");
const ft = B.parse(csv); assert.strictEqual(ft.length, 200);
// 2) plain column + errors
assert.strictEqual(B.parse(mk(150, 8, 1000, 8).join("\n")).length, 150);
assert.throws(() => B.parse("a,b\n1,2"), /NO_COLUMN/); assert.throws(() => B.parse("FrameTime\n10\n11"), /TOO_FEW/);
// 3) stats: constant 10 ms = 100 fps, lows equal
const s = B.stats(mk(1000, 10, 100000, 10)); assert(Math.abs(s.avgFps - 100) < 1e-9); assert(Math.abs(s.low1 - 100) < 1e-9); assert.strictEqual(s.stutters, 0);
// 4) lows react to spikes: 1000 frames, 10 spikes of 50 ms -> 1% low = 20 fps
const sp = B.stats(mk(1000, 10, 100, 50)); assert(Math.abs(sp.low1 - 20) < 1e-9, sp.low1); assert.strictEqual(sp.stutters, 10);
// 5) compare: noise vs better vs worse vs mixed
const a = B.stats(mk(1000, 10, 100000, 10));
assert.strictEqual(B.compare(a, B.stats(mk(1000, 10.1, 100000, 10.1))).verdict, "noise");
assert.strictEqual(B.compare(a, B.stats(mk(1000, 8, 100000, 8))).verdict, "better");
assert.strictEqual(B.compare(a, B.stats(mk(1000, 12, 100000, 12))).verdict, "worse");
assert.strictEqual(B.compare(sp, B.stats(mk(1000, 7, 100, 80))).verdict, "mixed");   // higher avg FPS, worse 1% low / p99
console.log("bench tests passed");
