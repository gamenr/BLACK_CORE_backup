"use strict";
(() => {
const $ = s => document.querySelector(s);
const native = !!(window.chrome && window.chrome.webview);

/* ---------- strings ---------- */
const L = {
  en: { center: "UPDATE CENTER", current: "CURRENT VERSION", online: "SYSTEM ONLINE", offline: "OFFLINE", newVersion: "New version", size: "Download size", updateNow: "UPDATE NOW", skip: "SKIP THIS VERSION",
    status: "Update Status", channel: "Update Channel", engine: "Update Engine", auto: "Install updates automatically", history: "Update history", launch: "LAUNCH BLACK//CORE",
    checking: "Checking for updates…", checkingSub: "Contacting the update server", uptodate: "Your system is up to date", uptodateSub: "You are running the latest version.",
    available: "Update available", availableSub: "A new version is ready to install.", skipped: "Version skipped", skippedSub: "You chose to skip this version. You can still install it.",
    offlineH: "Could not check for updates", offlineSub: "No connection to the update server. You can still launch.", invalidH: "Update rejected", invalidSub: "The update failed security checks and was NOT installed.",
    notconfigured: "Updates are not configured", notconfiguredSub: "This build has no update server / signing key yet.", updating: "Updating…", updatingSub: "Please keep this window open.",
    done: "Update installed", doneSub: "BLACK//CORE is now on the latest version.", failed: "Update failed", failedSub: "Your current version was not changed.", rolledback: "Update rolled back", rolledbackSub: "The new version failed its test; the previous version was restored.",
    needsInstall: "BLACK//CORE is not installed", needsInstallSub: "Run the installer again.", empty: "No updates yet.",
    s_download: "Downloading", s_verify: "Verifying SHA-256", s_extract: "Extracting", s_test: "Testing the new version", s_close: "Closing BLACK//CORE", s_swap: "Installing", s_done: "Verification completed",
    idle: "Version verification completed", ok: "OK", failedH: "FAILED", rb: "ROLLED BACK",
    e_BAD_SIGNATURE: "Signature check failed", e_HASH_MISMATCH: "File hash mismatch", e_SIZE_MISMATCH: "File size mismatch", e_NET_OFFLINE: "No connection", e_NOT_FOUND: "File not found on server", e_CORE_STILL_RUNNING: "Close BLACK//CORE and try again",
    e_SELFTEST_FAILED: "New version failed its self-test", e_SELFTEST_TIMEOUT: "Self-test timed out", e_BACKUP_FAILED: "Could not back up the current version (files in use?)", e_SWAP_FAILED: "Could not install the new files", e_EXTRACT_FAILED: "Could not extract the update", e_TAR_MISSING: "Windows tar.exe not found", e_PAYLOAD_INCOMPLETE: "Update package is incomplete", e_BUSY: "Already working", e_CORE_MISSING: "BLACK//CORE files are missing", e_LAUNCH_FAILED: "Could not start BLACK//CORE" },
  th: { center: "ศูนย์อัปเดต", current: "เวอร์ชันปัจจุบัน", online: "ระบบออนไลน์", offline: "ออฟไลน์", newVersion: "เวอร์ชันใหม่", size: "ขนาดดาวน์โหลด", updateNow: "อัปเดตเลย", skip: "ข้ามเวอร์ชันนี้",
    status: "สถานะการอัปเดต", channel: "ช่องอัปเดต", engine: "เอนจินอัปเดต", auto: "ติดตั้งอัปเดตอัตโนมัติ", history: "ประวัติการอัปเดต", launch: "เปิด BLACK//CORE",
    checking: "กำลังตรวจสอบอัปเดต…", checkingSub: "กำลังเชื่อมต่อเซิร์ฟเวอร์อัปเดต", uptodate: "ระบบเป็นเวอร์ชันล่าสุดแล้ว", uptodateSub: "คุณใช้เวอร์ชันล่าสุดอยู่",
    available: "มีอัปเดตใหม่", availableSub: "พร้อมติดตั้งเวอร์ชันใหม่", skipped: "ข้ามเวอร์ชันนี้แล้ว", skippedSub: "คุณเลือกข้ามเวอร์ชันนี้ ยังติดตั้งเองได้",
    offlineH: "ตรวจสอบอัปเดตไม่ได้", offlineSub: "เชื่อมต่อเซิร์ฟเวอร์อัปเดตไม่ได้ ยังเปิดโปรแกรมได้ตามปกติ", invalidH: "ปฏิเสธอัปเดต", invalidSub: "อัปเดตไม่ผ่านการตรวจความปลอดภัย จึงไม่ได้ติดตั้ง",
    notconfigured: "ยังไม่ได้ตั้งค่าระบบอัปเดต", notconfiguredSub: "บิลด์นี้ยังไม่มีเซิร์ฟเวอร์อัปเดตหรือกุญแจลายเซ็น", updating: "กำลังอัปเดต…", updatingSub: "กรุณาอย่าปิดหน้าต่างนี้",
    done: "ติดตั้งอัปเดตแล้ว", doneSub: "BLACK//CORE เป็นเวอร์ชันล่าสุดแล้ว", failed: "อัปเดตไม่สำเร็จ", failedSub: "เวอร์ชันปัจจุบันไม่ถูกเปลี่ยนแปลง", rolledback: "ย้อนกลับการอัปเดตแล้ว", rolledbackSub: "เวอร์ชันใหม่ไม่ผ่านการทดสอบ จึงกู้เวอร์ชันก่อนหน้าคืนให้แล้ว",
    needsInstall: "ยังไม่ได้ติดตั้ง BLACK//CORE", needsInstallSub: "กรุณารันตัวติดตั้งอีกครั้ง", empty: "ยังไม่มีประวัติ",
    s_download: "กำลังดาวน์โหลด", s_verify: "ตรวจสอบ SHA-256", s_extract: "กำลังแตกไฟล์", s_test: "ทดสอบเวอร์ชันใหม่", s_close: "กำลังปิด BLACK//CORE", s_swap: "กำลังติดตั้ง", s_done: "ตรวจสอบเวอร์ชันเสร็จสิ้น",
    idle: "ตรวจสอบเวอร์ชันเสร็จสิ้น", ok: "สำเร็จ", failedH: "ล้มเหลว", rb: "ย้อนกลับ",
    e_BAD_SIGNATURE: "ลายเซ็นไม่ถูกต้อง", e_HASH_MISMATCH: "แฮชของไฟล์ไม่ตรง", e_SIZE_MISMATCH: "ขนาดไฟล์ไม่ตรง", e_NET_OFFLINE: "ไม่มีการเชื่อมต่อ", e_NOT_FOUND: "ไม่พบไฟล์บนเซิร์ฟเวอร์", e_CORE_STILL_RUNNING: "กรุณาปิด BLACK//CORE แล้วลองใหม่",
    e_SELFTEST_FAILED: "เวอร์ชันใหม่ไม่ผ่านการทดสอบตัวเอง", e_SELFTEST_TIMEOUT: "การทดสอบตัวเองหมดเวลา", e_BACKUP_FAILED: "สำรองเวอร์ชันปัจจุบันไม่ได้ (ไฟล์ถูกใช้งานอยู่?)", e_SWAP_FAILED: "ติดตั้งไฟล์ใหม่ไม่ได้", e_EXTRACT_FAILED: "แตกไฟล์อัปเดตไม่ได้", e_TAR_MISSING: "ไม่พบ tar.exe ของ Windows", e_PAYLOAD_INCOMPLETE: "แพ็กเกจอัปเดตไม่ครบ", e_BUSY: "กำลังทำงานอยู่", e_CORE_MISSING: "ไม่พบไฟล์ BLACK//CORE", e_LAUNCH_FAILED: "เปิด BLACK//CORE ไม่สำเร็จ" }
};
let lang = (navigator.language || "").toLowerCase().startsWith("th") ? "th" : "en";
try { const sv = localStorage.getItem("lang"); if (sv === "en" || sv === "th") lang = sv; } catch (e) { /* storage may be unavailable */ }
const T = k => (L[lang] && L[lang][k]) || L.en[k] || k;
const errT = c => T("e_" + c) !== "e_" + c ? T("e_" + c) : String(c || "");
function applyLang() {
  document.documentElement.lang = lang; $("#lang").textContent = lang.toUpperCase();
  document.querySelectorAll("[data-i]").forEach(e => { e.textContent = T(e.dataset.i); });
  render();
}

/* ---------- bridge ---------- */
let seq = 0; const waiting = new Map();
function rpc(cmd, args = {}) {
  return new Promise((res, rej) => {
    const id = "l" + (++seq) + "_" + Date.now().toString(36); waiting.set(id, { res, rej });
    const msg = { id, cmd, args };
    if (native) window.chrome.webview.postMessage(JSON.stringify(msg)); else Mock.handle(msg);
  });
}
function onMessage(m) {
  if (m && m.event) return onEvent(m);
  const w = m && waiting.get(m.id); if (!w) return; waiting.delete(m.id);
  m.ok ? w.res(m.data) : w.rej({ code: m.error || "UNKNOWN" });
}
if (native) window.chrome.webview.addEventListener("message", e => onMessage(e.data));

/* ---------- state ---------- */
const S = { phase: "checking", info: null, update: null, detail: "", pct: 0, stage: "", busy: false, online: true, installed: true };
const fmtSize = n => n >= 1048576 ? (n / 1048576).toFixed(1) + " MB" : Math.max(1, Math.round(n / 1024)) + " KB";
function setState(st) {
  S.info = st; $("#ver").textContent = "v" + st.version; $("#auto").checked = !!st.auto; $("#channel").textContent = st.channel; $("#engine").textContent = st.engine; S.installed = !!st.installed;
}
function render() {
  const set = (h, s) => { $("#headline").textContent = h; $("#sub").textContent = s; };
  document.body.dataset.busy = S.busy ? "1" : "0";
  $("#tag").classList.toggle("off", !S.online); $("#tagText").textContent = S.online ? T("online") : T("offline");
  $("#notes").hidden = !(S.phase === "available" || S.phase === "skipped") || !S.update;
  if (S.update) { $("#newVer").textContent = "v" + S.update.version; $("#newSize").textContent = fmtSize(S.update.size); $("#newNotes").textContent = S.update.notes || ""; }
  $("#skipBtn").hidden = S.phase === "skipped";
  switch (S.phase) {
    case "checking": set(T("checking"), T("checkingSub")); break;
    case "uptodate": set(T("uptodate"), T("uptodateSub")); break;
    case "available": set(T("available"), T("availableSub")); break;
    case "skipped": set(T("skipped"), T("skippedSub")); break;
    case "offline": set(T("offlineH"), T("offlineSub")); break;
    case "invalid": set(T("invalidH"), errT(S.detail) || T("invalidSub")); break;
    case "notconfigured": set(T("notconfigured"), T("notconfiguredSub")); break;
    case "updating": set(T("updating"), T("updatingSub")); break;
    case "done": set(T("done"), T("doneSub")); break;
    case "failed": set(T("failed"), errT(S.detail) || T("failedSub")); break;
    case "rolledback": set(T("rolledback"), T("rolledbackSub")); break;
  }
  if (!S.installed) set(T("needsInstall"), T("needsInstallSub"));
  $("#pct").textContent = S.busy || S.phase === "done" ? S.pct + "%" : "—";
  $("#fill").style.width = (S.busy || S.phase === "done" ? S.pct : (S.phase === "uptodate" ? 100 : 0)) + "%";
  $("#stage").textContent = S.busy ? (T("s_" + S.stage) || S.stage) : (S.phase === "uptodate" || S.phase === "done" ? T("idle") : "—");
  $("#launch").disabled = S.busy || !S.installed;
  $("#updateBtn").disabled = S.busy; $("#skipBtn").disabled = S.busy;
}
function onEvent(e) {
  switch (e.event) {
    case "checking": S.phase = "checking"; S.busy = false; break;
    case "check":
      S.online = e.status !== "offline"; S.detail = e.detail || "";
      if (e.status === "available") { S.update = e.update; S.phase = e.skipped ? "skipped" : "available"; } else { S.update = null; S.phase = e.status; }
      break;
    case "progress": S.phase = "updating"; S.busy = true; S.pct = e.pct; S.stage = e.stage; break;
    case "update":
      S.busy = false; S.detail = e.error || ""; if (e.state) setState(e.state);
      if (e.ok) { S.phase = "done"; S.update = null; S.pct = 100; } else { S.phase = e.rolledBack ? "rolledback" : "failed"; }
      break;
  }
  render();
}

/* ---------- actions ---------- */
async function check() { S.phase = "checking"; S.busy = false; render(); try { await rpc("checkUpdate"); } catch (e) { if (e.code !== "BUSY") { S.phase = "failed"; S.detail = e.code; render(); } } }
$("#updateBtn").onclick = async () => { S.busy = true; S.pct = 0; S.stage = "download"; S.phase = "updating"; render(); try { await rpc("startUpdate"); } catch (e) { S.busy = false; S.phase = "failed"; S.detail = e.code; render(); } };
$("#skipBtn").onclick = async () => { if (!S.update) return; try { await rpc("skipVersion", { version: S.update.version }); S.phase = "skipped"; render(); } catch (e) { /* ignore */ } };
$("#auto").onchange = e => rpc("setAuto", { on: e.target.checked }).catch(() => {});
$("#launch").onclick = async () => { try { await rpc("launch"); } catch (e) { S.phase = "failed"; S.detail = e.code; render(); } };
$("#lang").onclick = () => { lang = lang === "en" ? "th" : "en"; try { localStorage.setItem("lang", lang); } catch (e) { /* ignore */ } applyLang(); };
$("#histBtn").onclick = async () => {
  const box = $("#histList"); box.replaceChildren(); $("#hist").hidden = false;
  try {
    const d = await rpc("getHistory");
    if (!d.history.length) { const x = document.createElement("div"); x.textContent = T("empty"); box.appendChild(x); }
    d.history.forEach(h => { const r = document.createElement("div"); const a = document.createElement("span"), b = document.createElement("span");
      a.textContent = new Date(h.time * 1000).toLocaleString(lang === "th" ? "th-TH" : "en-GB") + "  " + h.from + " → " + h.to;
      b.textContent = h.status === "ok" ? T("ok") : h.status === "rolledback" ? T("rb") : T("failedH"); if (h.status === "ok") b.className = "ok"; r.append(a, b); box.appendChild(r); });
  } catch (e) { /* ignore */ }
};
$("#histClose").onclick = () => { $("#hist").hidden = true; };

/* ---------- browser preview (never used inside the real launcher) ---------- */
const Mock = {
  handle(m) {
    const reply = (ok, data, error) => setTimeout(() => onMessage({ id: m.id, ok, data, error }), 40);
    switch (m.cmd) {
      case "getState": return reply(true, { version: "0.3.0", installed: true, auto: false, skip: "", configured: true, channel: "Stable", engine: "C++ Native" });
      case "getHistory": return reply(true, { history: [{ time: Date.now() / 1000, from: "0.2.9", to: "0.3.0", status: "ok", note: "" }] });
      case "setAuto": case "skipVersion": return reply(true, {});
      case "launch": return reply(true, {});
      case "checkUpdate": reply(true, {}); setTimeout(() => onMessage({ event: "checking" }), 60);
        return void setTimeout(() => onMessage({ event: "check", status: "available", skipped: false, update: { version: "0.3.1", date: "2026-12-01", notes: "Recovery hardening.", size: 1572864 } }), 900);
      case "startUpdate": reply(true, {}); [["download", 20], ["download", 60], ["verify", 76], ["extract", 80], ["test", 88], ["swap", 95]].forEach((x, i) => setTimeout(() => onMessage({ event: "progress", stage: x[0], pct: x[1] }), 500 * (i + 1)));
        return void setTimeout(() => onMessage({ event: "update", ok: true, rolledBack: false, error: "", version: "0.3.1", state: { version: "0.3.1", installed: true, auto: false, skip: "", channel: "Stable", engine: "C++ Native" } }), 3600);
      default: return reply(false, null, "UNKNOWN_COMMAND");
    }
  }
};

(async function init() {
  if (!native) document.title += " (preview)";
  applyLang();
  try { setState(await rpc("getState")); } catch (e) { /* ignore */ }
  render(); check();
})();
})();
