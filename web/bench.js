// Benchmark Lab maths: parse PresentMon / CapFrameX frame-time CSVs, compute FPS / 1% low / 0.1% low, compare A vs B.
// Pure functions, no DOM, no network. Runs in the browser (window.BENCH) and in Node (module.exports) for tests.
(function (root) {
  "use strict";
  const COLS = ["msbetweenpresents", "frametime", "frametimes", "frametime(ms)", "frame time (ms)", "ms between presents"];

  function parse(text) {
    const lines = String(text).replace(/^\uFEFF/, "").split(/\r?\n/).filter(l => l.trim());
    if (!lines.length) throw new Error("NO_COLUMN");
    const delim = lines[0].includes(";") && !lines[0].includes(",") ? ";" : ",";
    const head = lines[0].split(delim).map(s => s.trim().replace(/^"|"$/g, "").toLowerCase());
    let col = head.findIndex(h => COLS.includes(h)), rows;
    if (col >= 0) rows = lines.slice(1);
    else if (head.length === 1 && isFinite(parseFloat(head[0]))) { col = 0; rows = lines; }   // plain list of ms values
    else throw new Error("NO_COLUMN");
    const ft = [];
    for (const l of rows) { const v = parseFloat(l.split(delim)[col]); if (isFinite(v) && v > 0 && v < 5000) ft.push(v); }
    if (ft.length < 100) throw new Error("TOO_FEW");
    return ft;
  }

  function stats(ft) {
    const n = ft.length; let total = 0; for (const v of ft) total += v;
    const worst = Float64Array.from(ft).sort().reverse();          // slowest frames first
    const lowFps = frac => { const k = Math.max(1, Math.ceil(n * frac)); let s = 0; for (let i = 0; i < k; i++) s += worst[i]; return 1000 / (s / k); };
    const asc = Array.from(worst).reverse(), med = asc[Math.floor(n / 2)];
    return { frames: n, seconds: total / 1000, avgFps: 1000 * n / total, low1: lowFps(0.01), low01: lowFps(0.001),
             medianMs: med, p99Ms: asc[Math.min(n - 1, Math.floor(n * 0.99))], stutters: ft.filter(v => v > med * 2).length };
  }

  // change = % change where positive always means "B is better" (FPS up, frame time / stutters down)
  function compare(a, b) {
    const up = (x, y) => (y - x) / x * 100, down = (x, y) => (x - y) / x * 100;
    const d = { avgFps: up(a.avgFps, b.avgFps), low1: up(a.low1, b.low1), low01: up(a.low01, b.low01), p99Ms: down(a.p99Ms, b.p99Ms),
                stutters: a.stutters === 0 && b.stutters === 0 ? 0 : down(Math.max(a.stutters, 1), b.stutters) };
    const th = { avgFps: 3, low1: 5, low01: 5, p99Ms: 5 };
    let better = 0, worse = 0;
    for (const k in th) { if (d[k] >= th[k]) better++; else if (d[k] <= -th[k]) worse++; }
    const verdict = better && worse ? "mixed" : better ? "better" : worse ? "worse" : "noise";
    return { delta: d, verdict };
  }

  const api = { parse, stats, compare };
  if (typeof module !== "undefined" && module.exports) module.exports = api; else root.BENCH = api;
})(typeof window !== "undefined" ? window : globalThis);
