(() => {
"use strict";
const $ = (s, r = document) => r.querySelector(s), $$ = (s, r = document) => [...r.querySelectorAll(s)];
const T = (k, v) => LANG.t(k, v), has = k => LANG.t(k) !== k;
const native = !!(window.chrome && window.chrome.webview);
const sleep = ms => new Promise(r => setTimeout(r, ms));
function el(tag, cls, text) { const e = document.createElement(tag); if (cls) e.className = cls; if (text != null) e.textContent = text; return e; }

/* ---------------- settings (per-viewer convenience only; always try/catch) ---------------- */
const S = { lang: "en", motion: "full", vfx: "auto", muted: false, vol: 0.5 };
try { Object.assign(S, JSON.parse(localStorage.getItem("bc.settings") || "{}")); } catch (e) {}
if (!localStorage.getItem?.("bc.settings") && matchMedia("(prefers-reduced-motion: reduce)").matches) S.motion = "reduced";
const save = () => { try { localStorage.setItem("bc.settings", JSON.stringify(S)); } catch (e) {} };

/* ---------------- bridge ---------------- */
const pending = new Map(); let seq = 0;
function onMessage(m) {
  if (!m || typeof m.id !== "string") return;
  const p = pending.get(m.id); if (!p) return; pending.delete(m.id); clearTimeout(p.to);
  m.ok ? p.res(m.data) : p.rej({ code: m.error || "UNKNOWN" });
}
function rpc(cmd, args = {}, timeout = 15000) {
  return new Promise((res, rej) => {
    const id = "r" + (++seq) + "_" + Date.now().toString(36);
    const to = setTimeout(() => { pending.delete(id); rej({ code: "TIMEOUT" }); }, timeout);
    pending.set(id, { res, rej, to });
    const msg = { id, cmd, args };
    if (native) window.chrome.webview.postMessage(JSON.stringify(msg)); else Mock.handle(msg);
  });
}
if (native) window.chrome.webview.addEventListener("message", e => onMessage(e.data));
const errText = e => T("err." + ((e && e.code) || "UNKNOWN")) ;

/* ---------------- browser-preview mock (never used inside the real app) ---------------- */
const Mock = (() => {
  const defs = [
    ["game_mode","performance","setting",0,false,false],["power_high","performance","setting",1,false,false],["hags","graphics","setting",1,true,true],
    ["windowed_opt","graphics","setting",0,false,false],["gamedvr_user","graphics","setting",0,false,false],["gamedvr_policy","policy","policy",0,false,true],
    ["bg_apps_policy","policy","policy",1,false,true],["do_http_only","policy","policy",0,false,true],["adid_off","privacy","setting",0,false,false],
    ["cpu_priority_sep","cpu","setting",1,false,true],["mmcss_responsiveness","cpu","setting",1,false,true],["mmcss_games_task","cpu","setting",1,false,true],
    ["net_throttle_off","network","setting",1,false,true],["fso_off","gaming","setting",0,false,false]];
  const targets = { game_mode:["HKCU\\Software\\Microsoft\\GameBar\\AutoGameModeEnabled","HKCU\\Software\\Microsoft\\GameBar\\AllowAutoGameMode"], power_high:["Active power plan"], hags:["HKLM\\SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers\\HwSchMode"],
    windowed_opt:["HKCU\\Software\\Microsoft\\DirectX\\UserGpuPreferences\\DirectXUserGlobalSettings"], gamedvr_user:["HKCU\\System\\GameConfigStore\\GameDVR_Enabled","HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR\\AppCaptureEnabled"],
    gamedvr_policy:["HKLM\\SOFTWARE\\Policies\\Microsoft\\Windows\\GameDVR\\AllowGameDVR"], bg_apps_policy:["HKLM\\SOFTWARE\\Policies\\Microsoft\\Windows\\AppPrivacy\\LetAppsRunInBackground"],
    do_http_only:["HKLM\\SOFTWARE\\Policies\\Microsoft\\Windows\\DeliveryOptimization\\DODownloadMode"], adid_off:["HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\AdvertisingInfo\\Enabled"] };
  const nextVal = { power_high:"High performance", windowed_opt:"SwapEffectUpgradeEnable=1;", hags:"2", bg_apps_policy:"2" };
  Object.assign(targets, { cpu_priority_sep:["HKLM\\SYSTEM\\CurrentControlSet\\Control\\PriorityControl\\Win32PrioritySeparation"], mmcss_responsiveness:["HKLM\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile\\SystemResponsiveness"],
    mmcss_games_task:["HKLM\\...\\SystemProfile\\Tasks\\Games\\GPU Priority","HKLM\\...\\Games\\Priority","HKLM\\...\\Games\\Scheduling Category","HKLM\\...\\Games\\SFIO Priority"],
    net_throttle_off:["HKLM\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile\\NetworkThrottlingIndex"], fso_off:["HKCU\\System\\GameConfigStore\\GameDVR_FSEBehaviorMode","HKCU\\System\\GameConfigStore\\GameDVR_HonorUserFSEBehaviorMode","HKCU\\System\\GameConfigStore\\GameDVR_DXGIHonorFSEWindowsCompatible"] });
  Object.assign(nextVal, { cpu_priority_sep:"38", mmcss_responsiveness:"10", mmcss_games_task:"8 / 6 / High / High", net_throttle_off:"4294967295", fso_off:"2 / 1 / 1" });
  const prof = { valorant: ["game_mode","gamedvr_user","fso_off","power_high","mmcss_games_task","mmcss_responsiveness"], fivem: ["game_mode","gamedvr_user","fso_off","power_high","windowed_opt","mmcss_games_task","net_throttle_off"] };
  const files = [];
  const elevated = new URLSearchParams(location.search).has("admin");
  const st = {}; defs.forEach(d => st[d[0]] = { applied: false, tx: false });
  const hist = []; let cpu = 22, gpu = 35, ram = 48, t0 = Date.now();
  const walk = (v, s, lo, hi) => Math.max(lo, Math.min(hi, v + (Math.random() - 0.5) * s));
  return { elevated, handle(m) {
    const reply = (ok, data, error) => setTimeout(() => onMessage({ id: m.id, ok, data, error }), m.cmd === "ping" ? 2600 : 60);
    const a = m.args || {};
    switch (m.cmd) {
    case "getTelemetry": cpu = walk(cpu, 14, 3, 96); gpu = walk(gpu, 18, 1, 99); ram = walk(ram, 2, 30, 80);
      return reply(true, { cpu, gpu, ram, ramUsedGb: ram * 0.32, ramTotalGb: 32, vramPct: gpu * 0.6, gpus: [{ name: "Preview GPU 12GB", vramTotalGb: 12, vramUsedGb: gpu * 0.072 }],
        cpuName: "Preview CPU 8-Core Processor", cores: 8, threads: 16, os: "Windows 11 25H2 (Build 26200)", build: 26200, edition: "Professional", arch: "x64", hags: 0, powerPlan: "Balanced", elevated,
        adapters: [{ name: "Ethernet", description: "Preview Gigabit Ethernet", speedMbps: 1000, wifi: false }, { name: "Wi-Fi", description: "Preview Wi-Fi 6E Adapter", speedMbps: 1201, wifi: true }] });
    case "recoverNow": return reply(true, { recovered: 0, remaining: 0, needsAdmin: 0, unrecoverable: 0 });
    case "getRecovery": return reply(true, { pending: 0, needsAdmin: 0, unrecoverable: 0, items: [] });
    case "getTweaks": return reply(true, { recovery: { pending: 0, needsAdmin: 0, unrecoverable: 0, items: [] }, elevated, tweaks: defs.map(d => ({ id: d[0], category: d[1], kind: d[2], risk: d[3], reboot: d[4], admin: d[5], applied: st[d[0]].applied, revertable: st[d[0]].tx,
        available: !(d[5] && !elevated), reason: d[5] && !elevated ? "needs_admin" : "" })) });
    case "previewTweak": return reply(true, { id: a.tweak, changes: (targets[a.tweak] || []).map(t => ({ target: t, current: "(not set)", next: nextVal[a.tweak] || "0 / 1" })) });
    case "applyTweak": setTimeout(() => { st[a.tweak].applied = true; st[a.tweak].tx = true; hist.unshift({ tx: "tx" + Date.now(), tweak: a.tweak, time: Date.now() / 1000, status: "applied" }); }, 0);
      return reply(true, { id: a.tweak, reboot: defs.find(d => d[0] === a.tweak)[4] });
    case "revertTweak": st[a.tweak].applied = false; st[a.tweak].tx = false; hist.forEach(h => { if (h.tweak === a.tweak && h.status === "applied") h.status = "reverted"; }); return reply(true, { id: a.tweak });
    case "revertAll": { let n = 0; for (const k in st) if (st[k].tx) { st[k].applied = false; st[k].tx = false; n++; } hist.forEach(h => { if (h.status === "applied") h.status = "reverted"; }); return reply(true, { reverted: n, failed: 0 }); }
    case "getHistory": return reply(true, { history: hist.slice(0, 50) });
    case "ping": { const s = Array.from({ length: 10 }, () => 12 + Math.random() * 9); return reply(true, { target: ["1.1.1.1", "8.8.8.8", "9.9.9.9"][a.target | 0], sent: 10, lost: 0, samples: s, min: Math.min(...s), avg: s.reduce((x, y) => x + y) / 10, max: Math.max(...s), jitter: 2.4 }); }
    case "getProfiles": return reply(true, { profiles: Object.keys(prof).map(id => { const items = prof[id].map(tid => { const d = defs.find(x => x[0] === tid), need = d[5] && !elevated;
        return { id: tid, applied: st[tid].applied, available: !need, reason: need ? "needs_admin" : "", risk: d[3], reboot: d[4] }; });
      return { id, tweaks: items, applied: items.filter(i => i.applied).length, total: items.length }; }) });
    case "applyProfile": { const ids = prof[a.profile]; if (!ids) return reply(false, null, "UNKNOWN_PROFILE"); const applied = [], already = [], skipped = [];
      ids.forEach(tid => { const d = defs.find(x => x[0] === tid); if (st[tid].applied) already.push(tid); else if (d[5] && !elevated) skipped.push({ id: tid, reason: "ADMIN_REQUIRED" });
        else { st[tid].applied = true; st[tid].tx = true; hist.unshift({ tx: "tx" + Date.now() + tid, tweak: tid, time: Date.now() / 1000, status: "applied" }); applied.push(tid); } });
      return reply(true, { profile: a.profile, applied, already, skipped, failed: [], reboot: false }); }
    case "revertProfile": { const ids = prof[a.profile]; if (!ids) return reply(false, null, "UNKNOWN_PROFILE"); let n = 0;
      ids.forEach(tid => { if (st[tid].tx) { st[tid].applied = false; st[tid].tx = false; n++; hist.forEach(h => { if (h.tweak === tid && h.status === "applied") h.status = "reverted"; }); } });
      return reply(true, { profile: a.profile, reverted: n, failed: 0 }); }
    case "exportBackup": { const f = "backup-" + new Date().toISOString().replace(/[-:T]/g, "").slice(0, 14).replace(/^(\d{8})(\d{6})$/, "$1-$2") + ".json"; files.unshift(f); return reply(true, { file: f, count: hist.length }); }
    case "listBackups": return reply(true, { files: files.slice() });
    case "importBackup": return files.includes(a.file) ? reply(true, { added: 0, skipped: hist.length }) : reply(false, null, "IMPORT_NOT_FOUND");
    case "relaunchAdmin": return reply(false, null, "ELEVATION_CANCELLED");
    case "openLogs": return reply(true, {});
    default: return reply(false, null, "UNKNOWN_COMMAND");
    } } };
})();

/* ---------------- toasts, modal, FX overlay ---------------- */
function toast(text, err) { const t = el("div", "toast" + (err ? " err" : ""), text); $("#toasts").appendChild(t); setTimeout(() => t.remove(), err ? 6500 : 4200); SFX.play(err ? "warn" : "notify"); }

function confirmModal({ kind, title, desc, changes, note, risk, okKey }) {
  return new Promise(resolve => {
    const m = $("#modal"); $("#mdKind").textContent = kind; $("#mdTitle").textContent = title; $("#mdDesc").textContent = desc || ""; $("#mdNote").textContent = note || "";
    const diff = $("#mdDiff"); diff.replaceChildren(); diff.hidden = !changes || !changes.length;
    if (changes && changes.length) {
      const hd = el("div", "row head"); [T("md.target"), T("md.current"), T("md.next")].forEach(x => hd.appendChild(el("span", "", x))); diff.appendChild(hd);
      changes.forEach(c => { const r = el("div", "row"); r.appendChild(el("span", "", c.target)); r.appendChild(el("span", "cur", c.current)); r.appendChild(el("span", "nxt", c.next)); diff.appendChild(r); });
    }
    const chk = $("#mdCheck"), typ = $("#mdType"), ok = $("#mdOk");
    chk.checked = false; typ.value = "";
    $("#mdCheckRow").hidden = !(risk >= 1); $("#mdTypeRow").hidden = !(risk >= 2);
    $("#mdOk").textContent = T(okKey || "md.confirm");
    const gate = () => { ok.disabled = (risk >= 1 && !chk.checked) || (risk >= 2 && typ.value.trim() !== "APPLY"); };
    gate(); m.hidden = false; (risk >= 1 ? chk : ok).focus();
    if (risk >= 1) SFX.play("warn");
    const done = v => { m.hidden = true; cleanup(); resolve(v); };
    const onKey = e => { if (e.key === "Escape") done(false); };
    const cleanup = () => { chk.removeEventListener("change", gate); typ.removeEventListener("input", gate); ok.onclick = null; $("#mdCancel").onclick = null; document.removeEventListener("keydown", onKey); };
    chk.addEventListener("change", gate); typ.addEventListener("input", gate); document.addEventListener("keydown", onKey);
    ok.onclick = () => done(true); $("#mdCancel").onclick = () => done(false);
  });
}

const FX = {
  show(stage) { const f = $("#fx"); f.hidden = false; this.set(stage); },
  set(stage) { const c = $(".fx-core"); c.className = "fx-core " + stage; $("#fxStage").textContent = T("fx." + stage); },
  hide() { $("#fx").hidden = true; },
};
async function runChange(id, revert) {
  FX.show(revert ? "reverting" : "arming"); SFX.play(revert ? "revert" : "arming");
  const motion = document.body.dataset.motion !== "off";
  await sleep(motion ? 520 : 50);
  if (!revert) { FX.set("applying"); SFX.play("applying"); }
  const t0 = performance.now();
  try {
    const r = await rpc(revert ? "revertTweak" : "applyTweak", { tweak: id }, 20000);
    await sleep(Math.max(0, (motion ? 800 : 50) - (performance.now() - t0)));
    FX.set(revert ? "reverted" : "verified"); SFX.play(revert ? "notify" : "verified"); await sleep(motion ? 950 : 100); FX.hide();
    toast(r.reboot && !revert ? T("toast.reboot") : T(revert ? "toast.reverted" : "toast.applied"));
  } catch (e) { FX.set("failed"); SFX.play("failed"); await sleep(motion ? 1000 : 100); FX.hide(); toast(errText(e), true); }
  await Promise.all([loadTweaks(), loadHistory()]);
}

/* ---------------- tweak cards ---------------- */
let tweakData = { tweaks: [], elevated: false };
async function loadTweaks() { try { tweakData = await rpc("getTweaks"); renderTweaks(); renderRecovery(tweakData.recovery); } catch (e) { toast(errText(e), true); } }
/* A transaction that could not be proven rolled back stays "pending". Show it everywhere until it is recovered. */
function renderRecovery(r) {
  const b = $("#recBanner"); if (!b) return;
  const n = r && r.pending ? r.pending : 0; b.hidden = n === 0; if (!n) return;
  $("#recBody").textContent = T("rec.body", { n }) + (r.needsAdmin ? " " + T("rec.admin", { a: r.needsAdmin }) : "");
}
async function recoverNow() {
  try {
    const r = await rpc("recoverNow", {}, 30000);
    toast(T(r.remaining ? "toast.recoverPartial" : "toast.recovered", { r: r.recovered, m: r.remaining }), r.remaining > 0);
  } catch (e) { toast(errText(e), true); }
  loadTweaks(); loadHistory();
}
function renderOvRing() {
  const ring = $("#ovRing"); if (!ring) return;
  const tot = tweakData.tweaks.length, on = tweakData.tweaks.filter(t => t.applied).length, C = 2 * Math.PI * 42;
  ring.style.strokeDasharray = C; ring.style.strokeDashoffset = C * (1 - (tot ? on / tot : 0));
  $("#ovRingNum").textContent = on; $("#ovRingSub").textContent = "/ " + tot + " " + T("ov.tweaksOn");
}
function renderTweaks() {
  renderOvRing();
  const perf = $("#tweaksPerf"), pol = $("#tweaksPolicy"); perf.replaceChildren(); pol.replaceChildren();
  let ip = 0, iq = 0;
  tweakData.tweaks.forEach(tw => { const isPol = tw.category === "policy"; (isPol ? pol : perf).appendChild(tweakCard(tw, isPol ? ++iq : ++ip)); });
}
function tweakCard(tw, n) {
  const c = el("article", "card tw" + (tw.applied ? " is-applied" : ""));
  const head = el("div", "tw-head"); const left = el("div");
  left.appendChild(el("div", "tw-no", "TWEAK " + String(n).padStart(2, "0") + " · " + tw.category.toUpperCase()));
  left.appendChild(el("h3", "", T("tw." + tw.id + ".name"))); head.appendChild(left);
  const b = el("div", "badges");
  b.appendChild(el("span", "badge r" + tw.risk, (tw.risk === 2 ? "▲ " : tw.risk === 1 ? "◈ " : "◇ ") + T("risk." + tw.risk)));
  if (tw.kind === "policy") b.appendChild(el("span", "badge", T("tw.policy")));
  if (tw.admin) b.appendChild(el("span", "badge", T("tw.admin")));
  if (tw.reboot) b.appendChild(el("span", "badge", "↻ " + T("tw.reboot")));
  head.appendChild(b); c.appendChild(head);
  c.appendChild(el("p", "", T("tw." + tw.id + ".desc")));
  if (has("tw." + tw.id + ".note")) c.appendChild(el("div", "caveat", T("tw." + tw.id + ".note")));
  const src = el("div", "src"); const sb = el("b", "", T("tw.source") + ": "); src.appendChild(sb); src.appendChild(document.createTextNode(T("tw." + tw.id + ".src")));
  if (has("tw." + tw.id + ".path")) { src.appendChild(document.createElement("br")); const gb = el("b", "", T("tw.where") + ": "); src.appendChild(gb); src.appendChild(document.createTextNode(T("tw." + tw.id + ".path"))); }
  c.appendChild(src);
  const foot = el("div", "tw-foot"); foot.appendChild(el("span", "state-chip" + (tw.applied ? " on" : ""), tw.applied ? T("tw.applied") : T("tw.notApplied")));
  const needAdmin = tw.admin && !tweakData.elevated;
  if (tw.applied && !tw.revertable) { /* set outside this app: nothing to restore */ }
  else if (needAdmin) { const x = el("button", "btn", T("tw.needsAdmin")); x.disabled = true; foot.appendChild(x); }
  else if (!tw.available) { const x = el("button", "btn", T(/^unsupported/.test(tw.reason) ? "tw.unsupported" : "tw.needsAdmin")); x.disabled = true; foot.appendChild(x); }
  else if (tw.applied) { const x = el("button", "btn ghost", T("tw.revert")); x.onclick = () => startChange(tw, true); foot.appendChild(x); }
  else { const x = el("button", "btn", T("tw.apply")); x.onclick = () => startChange(tw, false); foot.appendChild(x); }
  c.appendChild(foot); return c;
}
async function startChange(tw, revert) {
  let changes = [];
  if (!revert) { try { changes = (await rpc("previewTweak", { tweak: tw.id })).changes || []; } catch (e) { toast(errText(e), true); return; } }
  const ok = await confirmModal({ kind: revert ? T("tw.revert") : T("md.title"), title: T("tw." + tw.id + ".name"), desc: T("tw." + tw.id + ".desc"), changes, note: revert ? "" : T("tw." + tw.id + ".note"),
    risk: revert ? 0 : tw.risk, okKey: revert ? "md.confirmRevert" : "md.confirm" });
  if (ok) runChange(tw.id, revert);
}

/* ---------------- history / backup ---------------- */
async function loadHistory() {
  try {
    const d = await rpc("getHistory"), t = $("#histTable"); t.replaceChildren();
    const hd = el("div", "trow thead"); [T("bk.time"), T("bk.tweak"), T("bk.status")].forEach(x => hd.appendChild(el("span", "", x))); t.appendChild(hd);
    const rc = $("#ovRecent");
    if (rc) { rc.replaceChildren(); if (!d.history.length) rc.appendChild(el("div", "empty", T("bk.empty")));
      d.history.slice(0, 4).forEach(h => { const r = el("div", "trow");
        r.appendChild(el("span", "mono", new Date(h.time * 1000).toLocaleString(LANG.cur === "th" ? "th-TH" : "en-GB")));
        r.appendChild(el("span", "", has("tw." + h.tweak + ".name") ? T("tw." + h.tweak + ".name") : h.tweak));
        r.appendChild(el("span", "status " + h.status, T("status." + h.status).toUpperCase())); rc.appendChild(r); }); }
    if (!d.history.length) { t.appendChild(el("div", "empty", T("bk.empty"))); return; }
    d.history.forEach(h => { const r = el("div", "trow");
      r.appendChild(el("span", "mono", new Date(h.time * 1000).toLocaleString(LANG.cur === "th" ? "th-TH" : "en-GB")));
      r.appendChild(el("span", "", has("tw." + h.tweak + ".name") ? T("tw." + h.tweak + ".name") : h.tweak));
      r.appendChild(el("span", "status " + h.status, T("status." + h.status).toUpperCase())); t.appendChild(r); });
  } catch (e) { /* ignore */ }
}

/* ---------------- telemetry ---------------- */
const HIST = { cpu: [], gpu: [], ram: [] }, MAXPTS = 120, SEGS = 24; let lastTel = null, polling = false;
const shown = {};
function metricState(v) { return v < 0 ? "N/A" : v < 15 ? "IDLE" : v < 60 ? "ACTIVE" : v < 85 ? "HIGH" : "CRITICAL"; }
function setMetric(key, v, foot) {
  const card = $(`.metric[data-m="${key}"]`); if (!card) return;
  if (!$(".gauge", card)) card.insertAdjacentHTML("afterbegin", '<svg class="gauge" viewBox="0 0 100 100" aria-hidden="true"><path class="gt" pathLength="100" d="M21.72 78.28A40 40 0 1 1 78.28 78.28"/><path class="gf" pathLength="100" d="M21.72 78.28A40 40 0 1 1 78.28 78.28"/></svg>');
  $(".gf", card).style.strokeDasharray = Math.max(0, Math.min(100, v)) + " 100";
  const seg = $(".seg", card); if (!seg.children.length) for (let i = 0; i < SEGS; i++) seg.appendChild(document.createElement("span"));
  const num = $(".num", card);
  if (v < 0) { num.textContent = "—"; shown[key] = 0; [...seg.children].forEach(s => s.classList.remove("on")); $(".state", card).textContent = T("ov.unavail"); $(`#${key}Foot`).textContent = foot || ""; return; }
  const from = shown[key] || 0, t0 = performance.now(), dur = document.body.dataset.motion === "off" ? 1 : 450; shown[key] = v;
  const step = now => { const k = Math.min(1, (now - t0) / dur), cur = from + (v - from) * (1 - Math.pow(1 - k, 3)); num.textContent = cur.toFixed(0); if (k < 1) requestAnimationFrame(step); };
  requestAnimationFrame(step);
  const on = Math.round(v / 100 * SEGS); [...seg.children].forEach((s, i) => s.classList.toggle("on", i < on));
  $(".state", card).textContent = metricState(v); $(`#${key}Foot`).textContent = foot || "";
}
function kv(k, v) { const d = el("div"); d.appendChild(el("dt", "", k)); d.appendChild(el("dd", "", v)); return d; }
function renderSys(t) {
  const dl = $("#sysInfo"); dl.replaceChildren();
  dl.appendChild(kv(T("ov.cpuName"), `${t.cpuName || "—"} · ${t.cores}C/${t.threads}T`));
  dl.appendChild(kv(T("ov.gpuName"), (t.gpus || []).map(g => `${g.name} (${g.vramTotalGb.toFixed(0)} GB)`).join(" + ") || "—"));
  dl.appendChild(kv(T("ov.os"), `${t.os}${t.edition ? " · " + t.edition : ""} · ${t.arch}`));
  dl.appendChild(kv(T("ov.plan"), t.powerPlan || "—"));
  dl.appendChild(kv(T("ov.hags"), t.hags === 2 ? T("hags.on") : t.hags === 1 ? T("hags.off") : T("hags.default")));
  dl.appendChild(kv(T("ov.access"), t.elevated ? T("top.admin") : T("top.standard")));
}
function applyAdmin(elev) {
  const b = $("#adminBtn"); b.classList.toggle("is-admin", !!elev); $("#adminLabel").textContent = elev ? T("top.admin") : T("top.standard") + " ▸ " + T("top.elevate");
  b.title = elev ? "" : T("top.elevate");
}
async function poll() {
  if (polling || document.hidden) return; polling = true;
  try {
    const t = await rpc("getTelemetry", {}, 5000); lastTel = t;
    HIST.cpu.push(t.cpu); HIST.gpu.push(t.gpu); HIST.ram.push(t.ram); for (const k in HIST) if (HIST[k].length > MAXPTS) HIST[k].shift();
    setMetric("cpu", t.cpu, `${t.cores}C / ${t.threads}T`);
    setMetric("gpu", t.gpu, t.gpus && t.gpus[0] ? t.gpus[0].name.slice(0, 26) : "");
    setMetric("ram", t.ram, `${t.ramUsedGb.toFixed(1)} / ${t.ramTotalGb.toFixed(0)} GB`);
    const g0 = t.gpus && t.gpus[0]; setMetric("vram", t.vramPct, g0 && g0.vramUsedGb != null ? `${g0.vramUsedGb.toFixed(1)} / ${g0.vramTotalGb.toFixed(0)} GB` : "");
    renderSys(t); applyAdmin(t.elevated); if (currentPage === "network") renderAdapters(); drawChart();
  } catch (e) { /* keep last values */ }
  polling = false;
}
function drawChart() {
  const c = $("#chart"); if (!c || !c.clientWidth || currentPage !== "overview") return;
  const dpr = window.devicePixelRatio || 1, w = c.clientWidth, h = c.clientHeight;
  if (c.width !== Math.round(w * dpr)) { c.width = Math.round(w * dpr); c.height = Math.round(h * dpr); }
  const x = c.getContext("2d"); x.setTransform(dpr, 0, 0, dpr, 0, 0); x.clearRect(0, 0, w, h);
  const L = 34, B = 18, pw = w - L - 4, ph = h - B - 6;
  x.font = "9px Consolas, monospace"; x.fillStyle = "#666"; x.strokeStyle = "#1d1d1d"; x.lineWidth = 1;
  for (let i = 0; i <= 4; i++) { const y = 6 + ph * (i / 4); x.beginPath(); x.moveTo(L, y + .5); x.lineTo(w - 4, y + .5); x.stroke(); x.fillText(String(100 - i * 25), 4, y + 3); }
  const glow = document.body.dataset.motion === "full";
  const line = (arr, color, dash, wd) => {
    x.save(); x.strokeStyle = color; x.lineWidth = wd; x.setLineDash(dash); if (glow) { x.shadowColor = "rgba(255,255,255,.55)"; x.shadowBlur = 8; }
    x.beginPath(); let pen = false;
    arr.forEach((v, i) => { const px = L + pw * (i / (MAXPTS - 1)) + pw * ((MAXPTS - arr.length) / (MAXPTS - 1)), py = 6 + ph * (1 - v / 100);
      if (v < 0) { pen = false; return; } if (!pen) { x.moveTo(px, py); pen = true; } else x.lineTo(px, py); });
    x.stroke(); x.restore();
  };
  line(HIST.ram, "#666", [2, 4], 1.4); line(HIST.gpu, "#cbcbcb", [6, 4], 1.6); line(HIST.cpu, "#ffffff", [], 2);
}

/* ---------------- network ---------------- */
function renderAdapters() {
  const box = $("#adapterList"); box.replaceChildren(); const list = (lastTel && lastTel.adapters) || [];
  if (!list.length) { box.appendChild(el("p", "muted", T("nt.none"))); return; }
  list.forEach(a => { const r = el("div", "adapter"); const l = el("div"); l.appendChild(el("strong", "", a.name)); l.appendChild(el("small", "", a.description));
    const rt = el("div"); rt.style.textAlign = "right"; rt.appendChild(el("strong", "", a.speedMbps ? a.speedMbps + " Mbps" : "—")); rt.appendChild(el("small", "", a.wifi ? T("nt.wifi") : T("nt.eth"))); r.appendChild(l); r.appendChild(rt); box.appendChild(r); });
}
function buildPingButtons() {
  const row = $("#pingBtns"); row.replaceChildren();
  ["1.1.1.1 · Cloudflare", "8.8.8.8 · Google", "9.9.9.9 · Quad9"].forEach((n, i) => { const b = el("button", "btn ghost", n); b.onclick = () => runPing(i); row.appendChild(b); });
}
async function runPing(i) {
  const btns = $$("#pingBtns .btn"), radar = $("#radar"); btns.forEach(b => b.disabled = true); radar.classList.add("scan"); SFX.play("scan");
  $("#pingOut").replaceChildren(el("div", "muted", T("nt.running")));
  try { renderPing(await rpc("ping", { target: i }, 30000)); } catch (e) { $("#pingOut").replaceChildren(el("div", "muted", errText(e))); toast(errText(e), true); }
  radar.classList.remove("scan"); btns.forEach(b => b.disabled = false);
}
function renderPing(r) {
  const out = $("#pingOut"); out.replaceChildren();
  if (r.error) { out.appendChild(el("div", "muted", r.error)); return; }
  const stat = (k, v) => { const d = el("div", "stat"); d.appendChild(el("small", "", T(k))); d.appendChild(el("strong", "", v)); return d; };
  const f = v => v == null ? "—" : v.toFixed(1) + " ms";
  out.appendChild(stat("nt.min", f(r.min))); out.appendChild(stat("nt.avg", f(r.avg))); out.appendChild(stat("nt.max", f(r.max)));
  out.appendChild(stat("nt.jitter", f(r.jitter))); out.appendChild(stat("nt.loss", Math.round(100 * r.lost / r.sent) + " %")); out.appendChild(stat("", r.target));
  const c = $("#pingSpark"), dpr = window.devicePixelRatio || 1, w = c.clientWidth, h = c.clientHeight; c.width = w * dpr; c.height = h * dpr;
  const x = c.getContext("2d"); x.setTransform(dpr, 0, 0, dpr, 0, 0); x.clearRect(0, 0, w, h);
  const s = r.samples || []; if (s.length < 2) return; const mx = Math.max(...s) * 1.2, mn = Math.min(...s) * 0.8;
  x.strokeStyle = "#fff"; x.lineWidth = 1.6; x.beginPath(); s.forEach((v, i) => { const px = 4 + (w - 8) * i / (s.length - 1), py = h - 4 - (h - 8) * (v - mn) / Math.max(1, mx - mn); i ? x.lineTo(px, py) : x.moveTo(px, py); }); x.stroke();
  x.fillStyle = "#fff"; s.forEach((v, i) => { const px = 4 + (w - 8) * i / (s.length - 1), py = h - 4 - (h - 8) * (v - mn) / Math.max(1, mx - mn); x.fillRect(px - 2, py - 2, 4, 4); });
}

/* ---------------- gaming profiles ---------------- */
let profileData = { profiles: [] };
const unavailKey = t => /^unsupported/.test(t.reason) ? "tw.unsupported" : "tw.needsAdmin";
async function loadProfiles() { try { profileData = await rpc("getProfiles"); renderProfiles(); } catch (e) { toast(errText(e), true); } }
function renderProfiles() {
  const box = $("#profileList"); if (!box) return; box.replaceChildren();
  profileData.profiles.forEach((p, i) => {
    const full = p.applied === p.total, c = el("article", "card tw" + (full ? " is-applied" : ""));
    const head = el("div", "tw-head"), left = el("div");
    left.appendChild(el("div", "tw-no", "PROFILE " + String(i + 1).padStart(2, "0") + " · " + p.applied + "/" + p.total));
    left.appendChild(el("h3", "", T("pf." + p.id + ".name"))); head.appendChild(left);
    const b = el("div", "badges"), mr = Math.max(0, ...p.tweaks.map(t => t.risk));
    b.appendChild(el("span", "badge r" + mr, (mr >= 1 ? "◈ " : "◇ ") + T("risk." + mr)));
    if (p.tweaks.some(t => t.reboot)) b.appendChild(el("span", "badge", "↻ " + T("tw.reboot")));
    head.appendChild(b); c.appendChild(head);
    c.appendChild(el("p", "", T("pf." + p.id + ".desc"))); c.appendChild(el("div", "caveat", T("pf." + p.id + ".note")));
    const list = el("div", "pf-items");
    p.tweaks.forEach(t => { const r = el("div", "pf-item" + (t.applied ? " on" : "")); r.appendChild(el("span", "", T("tw." + t.id + ".name")));
      r.appendChild(el("b", "", t.applied ? T("tw.applied") : !t.available ? T(unavailKey(t)) : T("tw.notApplied"))); list.appendChild(r); });
    c.appendChild(list);
    const foot = el("div", "tw-foot"); foot.appendChild(el("span", "state-chip" + (full ? " on" : ""), p.applied + " / " + p.total));
    const rv = el("button", "btn ghost", T("pf.revert")); rv.disabled = p.applied === 0; rv.onclick = () => runProfile(p, true); foot.appendChild(rv);
    const ap = el("button", "btn", T("pf.apply")); ap.disabled = full; ap.onclick = () => runProfile(p, false); foot.appendChild(ap);
    c.appendChild(foot); box.appendChild(c);
  });
}
async function runProfile(p, revert) {
  const todo = p.tweaks.filter(t => !t.applied);
  const changes = revert ? [] : todo.map(t => ({ target: T("tw." + t.id + ".name"), current: T("tw.notApplied"), next: t.available ? T("tw.applied") : T(unavailKey(t)) + " → " + T("pf.skip") }));
  const risk = revert ? 0 : Math.max(0, ...todo.filter(t => t.available).map(t => t.risk));
  const ok = await confirmModal({ kind: revert ? T("tw.revert") : T("md.title"), title: T("pf." + p.id + ".name"), desc: T("pf." + p.id + ".desc"), changes, note: revert ? "" : T("pf." + p.id + ".note"), risk, okKey: revert ? "md.confirmRevert" : "md.confirm" });
  if (!ok) return;
  const motion = document.body.dataset.motion !== "off";
  FX.show(revert ? "reverting" : "arming"); SFX.play(revert ? "revert" : "arming"); await sleep(motion ? 520 : 50);
  if (!revert) { FX.set("applying"); SFX.play("applying"); }
  try {
    const r = await rpc(revert ? "revertProfile" : "applyProfile", { profile: p.id }, 90000);
    FX.set(revert ? "reverted" : "verified"); SFX.play(revert ? "notify" : "verified"); await sleep(motion ? 950 : 100); FX.hide();
    if (revert) toast(T("toast.reverted"));
    else toast(T("pf.done", { a: r.applied.length + r.already.length, s: r.skipped.length, f: r.failed.length }) + (r.reboot ? " · " + T("toast.reboot") : ""), r.failed.length > 0);
  } catch (e) { FX.set("failed"); SFX.play("failed"); await sleep(motion ? 1000 : 100); FX.hide(); toast(errText(e), true); }
  await Promise.all([loadProfiles(), loadTweaks(), loadHistory()]);
}

/* ---------------- backup export / import ---------------- */
async function doExport() { try { const r = await rpc("exportBackup"); toast(T("toast.exported", { f: r.file })); loadBackups(); } catch (e) { toast(errText(e), true); } }
async function loadBackups() {
  const box = $("#bkFiles"); if (!box) return;
  try {
    const d = await rpc("listBackups"); box.replaceChildren();
    if (!d.files.length) { box.appendChild(el("div", "empty", T("bk.noexports"))); return; }
    d.files.forEach(f => { const r = el("div", "bk-file"); r.appendChild(el("span", "mono", f)); const b = el("button", "btn ghost", T("bk.importBtn"));
      b.onclick = async () => { try { const x = await rpc("importBackup", { file: f }); toast(T("toast.imported", { a: x.added, s: x.skipped })); loadHistory(); loadTweaks(); } catch (e) { toast(errText(e), true); } };
      r.appendChild(b); box.appendChild(r); });
  } catch (e) { /* ignore */ }
}

/* ---------------- benchmark lab (offline: CSV frame-time files, nothing is sent anywhere) ---------------- */
const bench = { A: null, B: null };
function benchLoad(slot, file) {
  if (!file) return;
  if (file.size > 64 * 1024 * 1024) { toast(T("bench.errcol"), true); return; }
  const fr = new FileReader();
  fr.onload = () => { try { const ft = BENCH.parse(fr.result); bench[slot] = { name: file.name, ft, st: BENCH.stats(ft) }; renderBench(); }
    catch (e) { toast(T(e.message === "TOO_FEW" ? "bench.errfew" : "bench.errcol"), true); } };
  fr.readAsText(file);
}
function renderBench() {
  if (!$("#benchChart")) return;
  ["A", "B"].forEach(s => {
    const box = $("#benchStats" + s), r = bench[s]; box.replaceChildren(); $("#benchName" + s).textContent = r ? r.name : T("bench.none");
    if (!r) return;
    [["bench.avg", r.st.avgFps.toFixed(1)], ["bench.low1", r.st.low1.toFixed(1)], ["bench.low01", r.st.low01.toFixed(1)], ["bench.p99", r.st.p99Ms.toFixed(1) + " ms"],
     ["bench.stut", r.st.stutters], ["bench.frames", r.st.frames], ["bench.dur", r.st.seconds.toFixed(1) + " s"]].forEach(([k, v]) => {
      const d = el("div", "stat"); d.appendChild(el("small", "", T(k))); d.appendChild(el("strong", "", String(v))); box.appendChild(d); });
  });
  const tbl = $("#benchCompare"), vd = $("#benchVerdict"); tbl.replaceChildren(); vd.textContent = ""; vd.dataset.v = "";
  if (bench.A && bench.B) {
    const a = bench.A.st, b = bench.B.st, c = BENCH.compare(a, b), hd = el("div", "trow thead");
    [T("bench.metric"), "A", "B", T("bench.delta")].forEach(x => hd.appendChild(el("span", "", x))); tbl.appendChild(hd);
    [["bench.avg", "avgFps", 1, ""], ["bench.low1", "low1", 1, ""], ["bench.low01", "low01", 1, ""], ["bench.p99", "p99Ms", 1, " ms"], ["bench.stut", "stutters", 0, ""]].forEach(([k, f, dp, u]) => {
      const r = el("div", "trow"), dv = c.delta[f]; r.appendChild(el("span", "", T(k))); r.appendChild(el("span", "mono", a[f].toFixed(dp) + u)); r.appendChild(el("span", "mono", b[f].toFixed(dp) + u));
      r.appendChild(el("span", "mono", (dv > 0 ? "+" : "") + dv.toFixed(1) + " %")); tbl.appendChild(r); });
    vd.textContent = T("bench." + c.verdict); vd.dataset.v = c.verdict;
  } else if (bench.A || bench.B) vd.textContent = T("bench.onlyA");
  drawBench();
}
function drawBench() {
  const c = $("#benchChart"); if (!c || !c.clientWidth || currentPage !== "bench") return;
  const dpr = window.devicePixelRatio || 1, w = c.clientWidth, h = c.clientHeight; c.width = Math.round(w * dpr); c.height = Math.round(h * dpr);
  const x = c.getContext("2d"); x.setTransform(dpr, 0, 0, dpr, 0, 0); x.clearRect(0, 0, w, h);
  const runs = [bench.A, bench.B].filter(Boolean); if (!runs.length) return;
  const maxY = Math.max(...runs.map(r => r.st.p99Ms)) * 1.6, L = 40, B = 16, pw = w - L - 6, ph = h - B - 6;
  x.font = "9px Consolas, monospace"; x.fillStyle = "#666"; x.strokeStyle = "#1d1d1d"; x.lineWidth = 1;
  for (let i = 0; i <= 4; i++) { const y = 6 + ph * i / 4; x.beginPath(); x.moveTo(L, y + .5); x.lineTo(w - 6, y + .5); x.stroke(); x.fillText((maxY * (1 - i / 4)).toFixed(0), 4, y + 3); }
  const draw = (r, color, dash) => {
    const ft = r.ft; x.strokeStyle = color; x.setLineDash(dash); x.lineWidth = 1.2; x.beginPath();
    for (let px = 0; px < pw; px++) {
      const i0 = Math.floor(px / pw * ft.length), i1 = Math.max(i0 + 1, Math.floor((px + 1) / pw * ft.length)); let m = 0;
      for (let i = i0; i < i1 && i < ft.length; i++) if (ft[i] > m) m = ft[i];
      const py = 6 + ph * (1 - Math.min(m, maxY) / maxY); px ? x.lineTo(L + px, py) : x.moveTo(L + px, py);
    }
    x.stroke();
  };
  if (bench.A) draw(bench.A, "#8a8a8a", [4, 3]); if (bench.B) draw(bench.B, "#ffffff", []); x.setLineDash([]);
}

/* ---------------- navigation ---------------- */
let currentPage = "overview";
function go(page) {
  if (page === currentPage) return; currentPage = page;
  $$(".nav-item").forEach(b => b.classList.toggle("active", b.dataset.page === page));
  $$(".page").forEach(p => p.classList.toggle("active", p.id === "page-" + page));
  $("#crumb").textContent = T("nav." + page).toUpperCase(); $("#scroll").scrollTop = 0; SFX.play("nav");
  if (page === "performance" || page === "policy") loadTweaks(); if (page === "backup") { loadHistory(); loadBackups(); } if (page === "gaming") loadProfiles(); if (page === "bench") renderBench(); if (page === "network") renderAdapters(); if (page === "overview") drawChart();
}

/* ---------------- settings UI ---------------- */
function setSeg(id, val) { $$(`#${id} button`).forEach(b => b.classList.toggle("on", b.dataset.v === val)); }
function applySettings() {
  LANG.cur = S.lang; LANG.apply(); $("#langBtn").textContent = S.lang.toUpperCase();
  document.body.dataset.motion = S.motion; VFX.setMotion(S.motion); VFX.setQuality(S.vfx);
  SFX.setMuted(S.muted); SFX.setVolume(S.vol); $("#sndBtn").classList.toggle("muted", S.muted); $("#volRange").value = Math.round(S.vol * 100);
  setSeg("ctlLang", S.lang); setSeg("ctlMotion", S.motion); setSeg("ctlVfx", S.vfx); setSeg("ctlSound", S.muted ? "off" : "on");
  $("#crumb").textContent = T("nav." + currentPage).toUpperCase(); $("#engineSub").textContent = native ? "Native bridge" : "Browser preview";
  renderTweaks(); renderProfiles(); renderBench(); loadHistory(); renderAdapters(); buildPingButtons(); if (lastTel) { renderSys(lastTel); applyAdmin(lastTel.elevated); } else applyAdmin(false); drawChart();
}
function bindSettings() {
  $("#ctlLang").onclick = e => { const v = e.target.dataset && e.target.dataset.v; if (v) { S.lang = v; save(); applySettings(); } };
  $("#langBtn").onclick = () => { S.lang = S.lang === "en" ? "th" : "en"; save(); applySettings(); };
  $("#ctlMotion").onclick = e => { const v = e.target.dataset && e.target.dataset.v; if (v) { S.motion = v; save(); applySettings(); } };
  $("#ctlVfx").onclick = e => { const v = e.target.dataset && e.target.dataset.v; if (v) { S.vfx = v; save(); applySettings(); } };
  const mute = m => { S.muted = m; save(); applySettings(); if (!m) SFX.play("toggle"); };
  $("#ctlSound").onclick = e => { const v = e.target.dataset && e.target.dataset.v; if (v) mute(v === "off"); };
  $("#sndBtn").onclick = () => mute(!S.muted);
  $("#volRange").oninput = e => { S.vol = e.target.value / 100; SFX.setVolume(S.vol); save(); };
  $("#testSnd").onclick = () => SFX.play("verified");
}

/* ---------------- boot ---------------- */
function bind() {
  $("#nav").onclick = e => { const b = e.target.closest(".nav-item"); if (b) go(b.dataset.page); };
  $("#adminBtn").onclick = async () => { if (lastTel && lastTel.elevated) return; try { await rpc("relaunchAdmin"); } catch (e) { toast(errText(e), true); } };
  $("#logsBtn").onclick = async () => { try { await rpc("openLogs"); toast(T("toast.logs")); } catch (e) { toast(errText(e), true); } };
  $("#revertAllBtn").onclick = async () => {
    const ok = await confirmModal({ kind: T("bk.revertAll"), title: T("bk.revertAll"), desc: T("bk.note"), risk: 0, okKey: "md.confirmRevert" }); if (!ok) return;
    FX.show("reverting"); SFX.play("revert"); await sleep(900);
    try { const r = await rpc("revertAll", {}, 30000); FX.set("reverted"); await sleep(700); FX.hide(); toast(T("toast.revertAll", { n: r.reverted, f: r.failed }), r.failed > 0); } catch (e) { FX.hide(); toast(errText(e), true); }
    loadTweaks(); loadHistory();
  };
  // global micro-interactions: ripple, click + hover sfx, audio unlock
  document.addEventListener("pointerdown", e => { SFX.unlock(); const b = e.target.closest(".btn"); if (b && !b.disabled) { const r = b.getBoundingClientRect(), s = Math.max(r.width, r.height), rp = el("span", "ripple"); rp.style.width = rp.style.height = s + "px"; rp.style.left = (e.clientX - r.left - s / 2) + "px"; rp.style.top = (e.clientY - r.top - s / 2) + "px"; b.appendChild(rp); setTimeout(() => rp.remove(), 650); } }, true);
  document.addEventListener("keydown", () => SFX.unlock(), true);
  document.addEventListener("click", e => { if (e.target.closest(".btn:not(:disabled), .chip-btn, .icon-btn, .seg-ctl button")) SFX.play(e.target.closest(".seg-ctl") ? "toggle" : "click"); });
  document.addEventListener("pointerover", e => { const t = e.target.closest(".nav-item, .btn:not(:disabled), .chip-btn, .icon-btn"); if (t && !t.contains(e.relatedTarget)) SFX.play("hover"); });
  window.addEventListener("resize", () => { drawChart(); drawBench(); });
  $("#exportBtn").onclick = doExport; $("#recBtn").onclick = recoverNow;
  ["A", "B"].forEach(s => { $("#benchFile" + s).onchange = e => { benchLoad(s, e.target.files[0]); e.target.value = ""; }; $("#benchClear" + s).onclick = () => { bench[s] = null; renderBench(); }; });
  bindSettings();
}
function init() {
  if (!native) $("#previewTag").hidden = false;
  bind(); VFX.init(); applySettings(); VFX.boot(() => { poll(); });
  setInterval(poll, 1000); poll(); loadTweaks();
}
init();
})();
