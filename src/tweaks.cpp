// Transactional tweak engine.
// Flow for every change: Detect -> Snapshot (write-ahead, atomic) -> Apply -> Verify -> Log -> Revert-able.
// The ONLY things this file can modify are the registry values / power plan listed in the static catalog below.
// No string coming from JavaScript is ever used as a registry path, value name or command line.
#include "tweaks.hpp"
#include <powrprof.h>
#include <vector>
#include <mutex>
#include <algorithm>

namespace bc {
namespace {

struct Op {
    HKEY root; const wchar_t* path; const wchar_t* name;
    DWORD type;            // REG_DWORD or REG_SZ
    DWORD dword;           // target for REG_DWORD
    const wchar_t* sz;     // target for REG_SZ (or token for dxMerge)
    bool dxMerge;          // merge "Key=Val;" token into a semicolon-delimited settings string
};
struct Tweak {
    const char* id; const char* category; const char* kind;   // kind: "setting" | "policy"
    int risk;                                                  // 0 safe, 1 moderate, 2 risky
    bool reboot; bool power;
    std::vector<Op> ops;
    int minBuild = 0;      // minimum Windows build number (0 = any)
};

constexpr const wchar_t* kDxToken = L"SwapEffectUpgradeEnable=1;";
constexpr const wchar_t* kMmcss  = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile";
constexpr const wchar_t* kMmcssG = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile\\Tasks\\Games";
constexpr const wchar_t* kGcs    = L"System\\GameConfigStore";
const GUID kBalanced = { 0x381b4222, 0xf694, 0x41f0, { 0x96, 0x85, 0xff, 0x5b, 0xb2, 0x60, 0xdf, 0x2e } };
const GUID kHighPerf = { 0x8c5e7fda, 0xe8bf, 0x4a96, { 0x9a, 0x85, 0xa6, 0xe2, 0x3a, 0x8c, 0x63, 0x5c } };

const std::vector<Tweak>& Catalog() {
    static const std::vector<Tweak> c = {
        { "game_mode", "performance", "setting", 0, false, false, {
            { HKEY_CURRENT_USER, L"Software\\Microsoft\\GameBar", L"AutoGameModeEnabled", REG_DWORD, 1, nullptr, false },
            { HKEY_CURRENT_USER, L"Software\\Microsoft\\GameBar", L"AllowAutoGameMode", REG_DWORD, 1, nullptr, false } } },
        { "power_high", "performance", "setting", 1, false, true, {} },
        { "hags", "graphics", "setting", 1, true, false, {
            { HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers", L"HwSchMode", REG_DWORD, 2, nullptr, false } }, 19041 },
        { "windowed_opt", "graphics", "setting", 0, false, false, {
            { HKEY_CURRENT_USER, L"Software\\Microsoft\\DirectX\\UserGpuPreferences", L"DirectXUserGlobalSettings", REG_SZ, 0, kDxToken, true } }, 18362 },
        { "gamedvr_user", "graphics", "setting", 0, false, false, {
            { HKEY_CURRENT_USER, L"System\\GameConfigStore", L"GameDVR_Enabled", REG_DWORD, 0, nullptr, false },
            { HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR", L"AppCaptureEnabled", REG_DWORD, 0, nullptr, false } } },
        { "gamedvr_policy", "policy", "policy", 0, false, false, {
            { HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\GameDVR", L"AllowGameDVR", REG_DWORD, 0, nullptr, false } } },
        { "bg_apps_policy", "policy", "policy", 1, false, false, {
            { HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\AppPrivacy", L"LetAppsRunInBackground", REG_DWORD, 2, nullptr, false } } },
        { "do_http_only", "policy", "policy", 0, false, false, {
            { HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeliveryOptimization", L"DODownloadMode", REG_DWORD, 0, nullptr, false } } },
        { "adid_off", "privacy", "setting", 0, false, false, {
            { HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\AdvertisingInfo", L"Enabled", REG_DWORD, 0, nullptr, false } } },
        // ---- CPU scheduling / multimedia scheduler (measure with Benchmark Lab before keeping) ----
        { "cpu_priority_sep", "cpu", "setting", 1, false, false, {
            { HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\PriorityControl", L"Win32PrioritySeparation", REG_DWORD, 38, nullptr, false } } },
        { "mmcss_responsiveness", "cpu", "setting", 1, false, false, {
            { HKEY_LOCAL_MACHINE, kMmcss, L"SystemResponsiveness", REG_DWORD, 10, nullptr, false } } },
        { "mmcss_games_task", "cpu", "setting", 1, false, false, {
            { HKEY_LOCAL_MACHINE, kMmcssG, L"GPU Priority", REG_DWORD, 8, nullptr, false },
            { HKEY_LOCAL_MACHINE, kMmcssG, L"Priority", REG_DWORD, 6, nullptr, false },
            { HKEY_LOCAL_MACHINE, kMmcssG, L"Scheduling Category", REG_SZ, 0, L"High", false },
            { HKEY_LOCAL_MACHINE, kMmcssG, L"SFIO Priority", REG_SZ, 0, L"High", false } } },
        // ---- Network ----
        { "net_throttle_off", "network", "setting", 1, false, false, {
            { HKEY_LOCAL_MACHINE, kMmcss, L"NetworkThrottlingIndex", REG_DWORD, 0xFFFFFFFFu, nullptr, false } } },
        // ---- Gaming ----
        { "fso_off", "gaming", "setting", 0, false, false, {
            { HKEY_CURRENT_USER, kGcs, L"GameDVR_FSEBehaviorMode", REG_DWORD, 2, nullptr, false },
            { HKEY_CURRENT_USER, kGcs, L"GameDVR_HonorUserFSEBehaviorMode", REG_DWORD, 1, nullptr, false },
            { HKEY_CURRENT_USER, kGcs, L"GameDVR_DXGIHonorFSEWindowsCompatible", REG_DWORD, 1, nullptr, false } } },
    };
    return c;
}
const Tweak* FindTweak(const std::string& id) {
    for (const auto& t : Catalog()) if (id == t.id) return &t;
    return nullptr;
}
bool NeedsAdmin(const Tweak& t) {
    for (const auto& o : t.ops) if (o.root == HKEY_LOCAL_MACHINE) return true;
    return false;
}

// ---------- registry primitives ----------
struct Val { bool exists = false; bool unsupported = false; DWORD type = 0; DWORD dword = 0; std::wstring sz; };

Val ReadVal(const Op& op) {
    Val v; HKEY h = nullptr;
    if (RegOpenKeyExW(op.root, op.path, 0, KEY_QUERY_VALUE | KEY_WOW64_64KEY, &h) != ERROR_SUCCESS) return v;
    DWORD type = 0, size = 0;
    if (RegQueryValueExW(h, op.name, nullptr, &type, nullptr, &size) == ERROR_SUCCESS) {
        v.exists = true; v.type = type;
        if (type == REG_DWORD && size == sizeof(DWORD)) {
            RegQueryValueExW(h, op.name, nullptr, nullptr, reinterpret_cast<LPBYTE>(&v.dword), &size);
        } else if (type == REG_SZ && size <= 4096) {
            std::vector<wchar_t> buf(size / sizeof(wchar_t) + 2, L'\0');
            DWORD sz2 = size;
            if (RegQueryValueExW(h, op.name, nullptr, nullptr, reinterpret_cast<LPBYTE>(buf.data()), &sz2) == ERROR_SUCCESS) v.sz = buf.data();
        } else v.unsupported = true;   // unknown type/size: refuse to touch
    }
    RegCloseKey(h); return v;
}
bool WriteVal(const Op& op, DWORD type, DWORD dword, const std::wstring& sz) {
    HKEY h = nullptr;
    if (RegCreateKeyExW(op.root, op.path, 0, nullptr, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, nullptr, &h, nullptr) != ERROR_SUCCESS) return false;
    LONG r;
    if (type == REG_DWORD) r = RegSetValueExW(h, op.name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&dword), sizeof dword);
    else r = RegSetValueExW(h, op.name, 0, REG_SZ, reinterpret_cast<const BYTE*>(sz.c_str()), static_cast<DWORD>((sz.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(h); return r == ERROR_SUCCESS;
}
bool DeleteVal(const Op& op) {
    HKEY h = nullptr;
    LONG o = RegOpenKeyExW(op.root, op.path, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &h);
    if (o == ERROR_FILE_NOT_FOUND) return true;
    if (o != ERROR_SUCCESS) return false;
    LONG r = RegDeleteValueW(h, op.name); RegCloseKey(h);
    return r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND;
}
std::wstring DxMerged(const std::wstring& existing) {
    // keep any other DirectX user settings; replace a conflicting SwapEffectUpgradeEnable entry
    std::wstring out, cur; 
    auto flush = [&] { if (!cur.empty() && cur.rfind(L"SwapEffectUpgradeEnable=", 0) != 0) out += cur + L";"; cur.clear(); };
    for (wchar_t ch : existing) { if (ch == L';') flush(); else cur += ch; }
    flush();
    return out + kDxToken;
}
bool Matches(const Op& op, const Val& v) {
    if (!v.exists || v.unsupported || v.type != op.type) return false;
    if (op.type == REG_DWORD) return v.dword == op.dword;
    if (op.dxMerge) return v.sz.find(op.sz) != std::wstring::npos;
    return v.sz == op.sz;
}
std::string ShowVal(const Val& v) {
    if (!v.exists) return "(not set)";
    if (v.unsupported) return "(unsupported type)";
    return v.type == REG_DWORD ? std::to_string(v.dword) : Narrow(v.sz);
}
std::string OpLabel(const Op& op) {
    const char* r = op.root == HKEY_LOCAL_MACHINE ? "HKLM" : "HKCU";
    return std::string(r) + "\\" + Narrow(op.path) + "\\" + Narrow(op.name);
}

// ---------- power plan primitives ----------
bool GetActiveScheme(GUID& g) {
    GUID* p = nullptr;
    if (PowerGetActiveScheme(nullptr, &p) != ERROR_SUCCESS || !p) return false;
    g = *p; LocalFree(p); return true;
}
bool SchemeExists(const GUID& want) {
    for (ULONG i = 0; i < 64; ++i) {
        GUID g{}; DWORD sz = sizeof g;
        DWORD r = PowerEnumerate(nullptr, nullptr, nullptr, ACCESS_SCHEME, i, reinterpret_cast<UCHAR*>(&g), &sz);
        if (r != ERROR_SUCCESS) break;
        if (IsEqualGUID(g, want)) return true;
    }
    return false;
}
std::string GuidStr(const GUID& g) { wchar_t b[64]{}; StringFromGUID2(g, b, 64); return Narrow(b); }
bool ParseGuid(const std::string& s, GUID& g) { return CLSIDFromString(Widen(s).c_str(), &g) == S_OK; }
std::string SchemeName(const GUID& g) {
    wchar_t buf[256]{}; DWORD sz = sizeof buf;
    if (PowerReadFriendlyName(nullptr, &g, nullptr, nullptr, reinterpret_cast<PUCHAR>(buf), &sz) == ERROR_SUCCESS && buf[0]) return Narrow(buf);
    return GuidStr(g);
}

// ---------- transaction store ----------
std::mutex g_mx;
Json g_hist = Json::array();   // array of tx objects
bool g_loaded = false;
unsigned g_counter = 0;

std::wstring HistPath() { return DataDir() + L"\\history.json"; }
std::wstring HistBakPath() { return DataDir() + L"\\history.bak"; }
bool SaveHist();
// Read one history file. existed=true when the file is there (even if unreadable), so the caller can tell "corrupt" from "missing".
bool TryLoadHist(const std::wstring& path, Json& out, bool& existed) {
    std::string txt; existed = ReadFileText(path, txt);
    if (!existed) return false;
    Json j; if (Json::parse(txt, j, 8u << 20) && j.isArray()) { out = j; return true; }
    return false;
}
// A damaged history.json must never be silently overwritten: it may hold the only record of a half-applied change.
// It is renamed to history.corrupt-<time>.json and the last good copy (history.bak) is used instead.
void LoadHist() {
    if (g_loaded) return;
    g_loaded = true;
    Json j; bool existed = false;
    if (TryLoadHist(HistPath(), j, existed)) { g_hist = j; return; }
    if (existed) {
        const std::wstring keep = DataDir() + L"\\history.corrupt-" + std::to_wstring(static_cast<long long>(std::time(nullptr))) + L".json";
        MoveFileExW(HistPath().c_str(), keep.c_str(), MOVEFILE_REPLACE_EXISTING);
        Log("history_corrupt", Narrow(keep));
    }
    bool bakExisted = false;
    if (TryLoadHist(HistBakPath(), j, bakExisted)) {
        g_hist = j; Log("history_restored_from_bak");
        if (!SaveHist()) Log("history_write_failed", "restore_from_bak");
    } else if (bakExisted) Log("history_bak_corrupt");
}
bool SaveHist() {
    // cap history at 300 entries, but never drop a "pending" tx: recovery still needs it to restore the system
    if (g_hist.size() > 300) {
        Json n = Json::array(); const size_t cut = g_hist.size() - 300;
        for (size_t i = 0; i < g_hist.size(); ++i)
            if (i >= cut || g_hist.at(i).getString("status") == "pending") n.push(g_hist.at(i));
        g_hist = n;
    }
    CopyFileW(HistPath().c_str(), HistBakPath().c_str(), FALSE);   // keep the previous good version as a fallback
    return WriteFileAtomic(HistPath(), g_hist.dump());
}
// Json has no mutable element accessor; rebuild the tx with a new status.
void SetStatus(const std::string& txid, const char* status) {
    Json n = Json::array();
    for (size_t i = 0; i < g_hist.size(); ++i) {
        const Json& t = g_hist.at(i);
        if (t.getString("tx") != txid) { n.push(t); continue; }
        Json u = Json::object();
        for (size_t k = 0; k < t.keys().size(); ++k) u.set(t.keys()[k], t.valueAt(k));
        u.set("status", status); n.push(u);
    }
    g_hist = n;
}
const Json* FindLatest(const std::string& tweak, const char* status) {
    for (size_t i = g_hist.size(); i-- > 0;) {
        const Json& t = g_hist.at(i);
        if (t.getString("tweak") == tweak && t.getString("status") == status) return &t;
    }
    return nullptr;
}

bool Restore(const Tweak& t, const Json& tx) {
    bool ok = true;
    const Json* ops = tx.find("ops");
    if (ops && ops->isArray()) {
        for (size_t i = 0; i < ops->size() && i < t.ops.size(); ++i) {
            const Json& s = ops->at(i); const Op& op = t.ops[i];
            if (s.getBool("existed")) {
                bool w = op.type == REG_DWORD
                    ? WriteVal(op, REG_DWORD, static_cast<DWORD>(s.getNumber("dword")), L"")
                    : WriteVal(op, REG_SZ, 0, Widen(s.getString("sz")));
                if (!w) ok = false;
            } else if (!DeleteVal(op)) ok = false;
        }
    }
    if (t.power) {
        GUID prev{};
        const Json* p = tx.find("powerPrev");
        if (p && p->isString() && ParseGuid(p->asString(), prev)) {
            GUID target = prev;
            if (!SchemeExists(prev)) { Log("power_prev_missing", GuidStr(prev)); target = kBalanced; }   // previous plan was deleted: fall back to Balanced
            if (PowerSetActiveScheme(nullptr, &target) != ERROR_SUCCESS) ok = false;
        } else ok = false;
    }
    return ok;
}

// The snapshot must match the compiled-in catalog, otherwise it cannot be restored safely.
bool SnapshotShape(const Tweak& t, const Json& tx) {
    const Json* ops = tx.find("ops");
    if (!ops || !ops->isArray() || ops->size() != t.ops.size()) return false;
    if (t.power) { GUID g{}; const Json* p = tx.find("powerPrev"); if (!p || !p->isString() || !ParseGuid(p->asString(), g)) return false; }
    return true;
}
// Read back every value and compare it with the snapshot. A successful write is not proof of a successful restore.
bool VerifyRestored(const Tweak& t, const Json& tx) {
    if (!SnapshotShape(t, tx)) return false;
    const Json* ops = tx.find("ops");
    for (size_t i = 0; i < t.ops.size(); ++i) {
        const Json& s = ops->at(i); const Op& op = t.ops[i]; const Val v = ReadVal(op);
        if (s.getBool("existed")) {
            if (!v.exists || v.unsupported || v.type != op.type) return false;
            if (op.type == REG_DWORD) { if (v.dword != static_cast<DWORD>(s.getNumber("dword"))) return false; }
            else if (Narrow(v.sz) != s.getString("sz")) return false;
        } else if (v.exists) return false;
    }
    if (t.power) {
        GUID prev{}, cur{}; ParseGuid(tx.find("powerPrev")->asString(), prev);
        if (!GetActiveScheme(cur)) return false;
        const bool fallback = !SchemeExists(prev) && IsEqualGUID(cur, kBalanced);
        if (!IsEqualGUID(cur, prev) && !fallback) return false;
    }
    return true;
}
// Restore, then prove it. One retry covers transient registry/power-service errors.
bool RestoreVerified(const Tweak& t, const Json& tx) {
    for (int attempt = 0; attempt < 2; ++attempt) {
        Restore(t, tx);
        if (VerifyRestored(t, tx)) return true;
        Sleep(60);
    }
    return false;
}
int CountStatus(const char* status) {
    int n = 0; for (size_t i = 0; i < g_hist.size(); ++i) if (g_hist.at(i).getString("status") == status) ++n;
    return n;
}

bool IsApplied(const Tweak& t) {
    if (t.power) { GUID g{}; return GetActiveScheme(g) && IsEqualGUID(g, kHighPerf); }
    for (const auto& o : t.ops) if (!Matches(o, ReadVal(o))) return false;
    return true;
}
int WinBuild() {
    static const int b = [] {
        using Fn = LONG(WINAPI*)(OSVERSIONINFOW*);
        HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        auto fn = nt ? reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(nt, "RtlGetVersion"))) : nullptr;
        OSVERSIONINFOW os{}; os.dwOSVersionInfoSize = sizeof os;
        return (fn && fn(&os) == 0) ? static_cast<int>(os.dwBuildNumber) : 0;
    }();
    return b;
}
bool Available(const Tweak& t, std::string& why) {
    if (t.minBuild && WinBuild() && WinBuild() < t.minBuild) { why = "unsupported_build"; return false; }
    if (t.power && !SchemeExists(kHighPerf)) { why = "unsupported"; return false; }
    if (NeedsAdmin(t) && !IsElevated()) { why = "needs_admin"; return false; }
    return true;
}
Json WithStatus(const Json& t, const char* status) {
    Json u = Json::object();
    for (size_t k = 0; k < t.keys().size(); ++k) u.set(t.keys()[k], t.valueAt(k));
    u.set("status", status); return u;
}
struct Profile { const char* id; std::vector<const char*> tweaks; };
const std::vector<Profile>& Profiles() {
    static const std::vector<Profile> p = {
        { "valorant", { "game_mode", "gamedvr_user", "fso_off", "power_high", "mmcss_games_task", "mmcss_responsiveness" } },
        { "fivem",    { "game_mode", "gamedvr_user", "fso_off", "power_high", "windowed_opt", "mmcss_games_task", "net_throttle_off" } },
    };
    return p;
}
const Profile* FindProfile(const std::string& id) { for (const auto& p : Profiles()) if (id == p.id) return &p; return nullptr; }
std::wstring ExportDir() { return SubDir(L"exports"); }
bool SafeBackupName(const std::string& n) {
    if (n.size() < 13 || n.size() > 64 || n.rfind("backup-", 0) != 0 || n.substr(n.size() - 5) != ".json") return false;
    for (char c : n) if (!(isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.')) return false;
    return n.find("..") == std::string::npos;
}
std::string NewTxId() { return "tx" + std::to_string(static_cast<long long>(std::time(nullptr))) + "-" + std::to_string(GetTickCount64() % 100000) + "-" + std::to_string(++g_counter); }

Json RecoveryInfo() {
    Json items = Json::array(); int pend = 0, adm = 0;
    for (size_t i = 0; i < g_hist.size(); ++i) {
        const Json& x = g_hist.at(i); if (x.getString("status") != "pending") continue;
        const Tweak* t = FindTweak(x.getString("tweak")); const bool need = t && NeedsAdmin(*t) && !IsElevated();
        Json o = Json::object(); o.set("tx", x.getString("tx")); o.set("tweak", x.getString("tweak")); o.set("time", x.getNumber("time")); o.set("needsAdmin", need);
        items.push(o); ++pend; if (need) ++adm;
    }
    Json r = Json::object(); r.set("pending", pend); r.set("needsAdmin", adm); r.set("unrecoverable", CountStatus("unrecoverable")); r.set("items", items);
    return r;
}
struct RecoverResult { int recovered = 0, remaining = 0, needsAdmin = 0, unrecoverable = 0; };
// Caller holds g_mx. Every pending transaction is either proven restored, left pending (retry later), or marked unrecoverable.
RecoverResult RecoverLocked() {
    RecoverResult r; bool changed = false;
    std::vector<std::string> pend;
    for (size_t i = 0; i < g_hist.size(); ++i) if (g_hist.at(i).getString("status") == "pending") pend.push_back(g_hist.at(i).getString("tx"));
    for (const auto& txid : pend) {
        Json tx; for (size_t i = 0; i < g_hist.size(); ++i) if (g_hist.at(i).getString("tx") == txid) tx = g_hist.at(i);
        const Tweak* t = FindTweak(tx.getString("tweak"));
        if (!t || !SnapshotShape(*t, tx)) { SetStatus(txid, "unrecoverable"); Log("recover_unrecoverable", txid); ++r.unrecoverable; changed = true; continue; }
        if (VerifyRestored(*t, tx)) { SetStatus(txid, "rolledback"); Log("recovered", txid + " (already original)"); ++r.recovered; changed = true; continue; }
        if (NeedsAdmin(*t) && !IsElevated()) { Log("recover_needs_admin", txid); ++r.needsAdmin; ++r.remaining; continue; }
        if (RestoreVerified(*t, tx)) { SetStatus(txid, "rolledback"); Log("recovered", txid); ++r.recovered; changed = true; }
        else { Log("recover_failed", txid); ++r.remaining; }   // stays pending; retried on demand and at next launch
    }
    if (changed && !SaveHist()) Log("history_write_failed", "recover");
    return r;
}

} // namespace

// ================= public API =================
Json Tweaks_List() {
    std::lock_guard<std::mutex> lk(g_mx); LoadHist();
    Json out = Json::object(); Json arr = Json::array();
    for (const auto& t : Catalog()) {
        Json o = Json::object(); std::string why;
        o.set("id", t.id); o.set("category", t.category); o.set("kind", t.kind);
        o.set("risk", t.risk); o.set("reboot", t.reboot); o.set("admin", NeedsAdmin(t));
        o.set("minBuild", t.minBuild);
        o.set("applied", IsApplied(t));
        o.set("revertable", FindLatest(t.id, "applied") != nullptr);
        bool av = Available(t, why);
        o.set("available", av); o.set("reason", av ? "" : why);
        arr.push(o);
    }
    out.set("tweaks", arr); out.set("elevated", IsElevated()); out.set("build", WinBuild()); out.set("recovery", RecoveryInfo());
    return out;
}

Json Tweaks_Preview(const std::string& id, std::string& err) {
    const Tweak* t = FindTweak(id); if (!t) { err = "UNKNOWN_TWEAK"; return Json(); }
    Json arr = Json::array();
    if (t->power) {
        GUID g{}; Json o = Json::object();
        o.set("target", "Active power plan"); o.set("current", GetActiveScheme(g) ? SchemeName(g) : "(unknown)"); o.set("next", SchemeName(kHighPerf));
        arr.push(o);
    }
    for (const auto& op : t->ops) {
        Val v = ReadVal(op); Json o = Json::object();
        o.set("target", OpLabel(op)); o.set("current", ShowVal(v));
        o.set("next", op.type == REG_DWORD ? std::to_string(op.dword) : Narrow(op.dxMerge ? DxMerged(v.sz) : std::wstring(op.sz)));
        arr.push(o);
    }
    Json res = Json::object(); res.set("id", id); res.set("changes", arr); return res;
}

Json Tweaks_Apply(const std::string& id, std::string& err) {
    std::lock_guard<std::mutex> lk(g_mx); LoadHist();
    const Tweak* t = FindTweak(id); if (!t) { err = "UNKNOWN_TWEAK"; return Json(); }
    std::string why;
    if (!Available(*t, why)) { err = why == "needs_admin" ? "ADMIN_REQUIRED" : "UNSUPPORTED"; return Json(); }
    if (CountStatus("pending") > 0) { err = "RECOVERY_PENDING"; return Json(); }   // never stack changes on a system that is not proven clean
    if (IsApplied(*t)) { err = "ALREADY_APPLIED"; return Json(); }

    // 1) snapshot
    Json tx = Json::object(); Json ops = Json::array(); std::vector<Val> before;
    for (const auto& op : t->ops) {
        Val v = ReadVal(op);
        if (v.unsupported || (v.exists && v.type != op.type)) { err = "UNEXPECTED_EXISTING_VALUE"; return Json(); }
        before.push_back(v);
        Json s = Json::object(); s.set("existed", v.exists);
        if (v.exists) { if (op.type == REG_DWORD) s.set("dword", static_cast<unsigned>(v.dword)); else s.set("sz", Narrow(v.sz)); }
        ops.push(s);
    }
    tx.set("tx", NewTxId()); tx.set("tweak", id); tx.set("time", static_cast<long long>(std::time(nullptr)));
    tx.set("status", "pending"); tx.set("ops", ops);
    if (t->power) { GUID g{}; if (!GetActiveScheme(g)) { err = "SNAPSHOT_FAILED"; return Json(); } tx.set("powerPrev", GuidStr(g)); }
    const std::string txid = tx.getString("tx");
    g_hist.push(tx);
    if (!SaveHist()) { g_hist = [&] { Json n = Json::array(); for (size_t i = 0; i + 1 < g_hist.size(); ++i) n.push(g_hist.at(i)); return n; }(); err = "HISTORY_WRITE_FAILED"; return Json(); }  // write-ahead must succeed

    // 2) apply
    bool ok = true;
    for (size_t i = 0; i < t->ops.size() && ok; ++i) {
        const Op& op = t->ops[i];
        ok = op.type == REG_DWORD ? WriteVal(op, REG_DWORD, op.dword, L"")
                                  : WriteVal(op, REG_SZ, 0, op.dxMerge ? DxMerged(before[i].sz) : std::wstring(op.sz));
    }
    if (ok && t->power) ok = PowerSetActiveScheme(nullptr, &kHighPerf) == ERROR_SUCCESS;

    // 3) verify (read back)
    if (ok) ok = IsApplied(*t);

    if (!ok) {
        // Rollback must be verified. Only mark the tx "failed" when the previous state is truly restored.
        // If Restore() fails (or the read-back still differs), keep it "pending" so Tweaks_RecoverPending()
        // retries on the next launch, and report a distinct error so the UI can warn the user.
        const bool restored = RestoreVerified(*t, tx);   // write + read-back compare against the snapshot
        if (restored) {
            SetStatus(txid, "failed");
            if (!SaveHist()) Log("history_write_failed", txid);
            Log("apply_failed", id); err = "APPLY_FAILED"; return Json();
        }
        // tx stays "pending" in memory and on disk (it was written ahead of the apply)
        Log("rollback_failed", id + " tx=" + txid);
        err = "ROLLBACK_FAILED"; return Json();
    }
    SetStatus(txid, "applied");
    if (!SaveHist()) {
        // The change is live but could not be recorded. Undo it so the disk record and the system agree.
        SetStatus(txid, "pending");
        if (RestoreVerified(*t, tx)) { SetStatus(txid, "failed"); SaveHist(); Log("apply_undone_history_write_failed", id); err = "HISTORY_WRITE_FAILED"; return Json(); }
        Log("rollback_failed", id + " tx=" + txid); err = "ROLLBACK_FAILED"; return Json();
    }
    Log("applied", id);
    Json res = Json::object(); res.set("id", id); res.set("tx", txid); res.set("reboot", t->reboot); return res;
}

Json Tweaks_Revert(const std::string& id, std::string& err) {
    std::lock_guard<std::mutex> lk(g_mx); LoadHist();
    const Tweak* t = FindTweak(id); if (!t) { err = "UNKNOWN_TWEAK"; return Json(); }
    const Json* tx = FindLatest(id, "applied");
    if (!tx) { err = "NOTHING_TO_REVERT"; return Json(); }
    if (NeedsAdmin(*t) && !IsElevated()) { err = "ADMIN_REQUIRED"; return Json(); }
    Json copy = *tx; const std::string txid = copy.getString("tx");
    if (!RestoreVerified(*t, copy)) { Log("revert_failed", id); err = "REVERT_FAILED"; return Json(); }
    SetStatus(txid, "reverted"); SaveHist(); Log("reverted", id);
    Json res = Json::object(); res.set("id", id); res.set("reboot", t->reboot); return res;
}

Json Tweaks_RevertAll() {
    int ok = 0, fail = 0;
    for (const auto& t : Catalog()) {
        bool has; { std::lock_guard<std::mutex> lk(g_mx); LoadHist(); has = FindLatest(t.id, "applied") != nullptr; }
        if (!has) continue;
        std::string err; Tweaks_Revert(t.id, err);
        if (err.empty()) ++ok; else ++fail;
    }
    Json r = Json::object(); r.set("reverted", ok); r.set("failed", fail); return r;
}

Json Tweaks_History() {
    std::lock_guard<std::mutex> lk(g_mx); LoadHist();
    Json arr = Json::array();
    for (size_t i = g_hist.size(), n = 0; i-- > 0 && n < 50; ++n) {
        const Json& t = g_hist.at(i); Json o = Json::object();
        o.set("tx", t.getString("tx")); o.set("tweak", t.getString("tweak"));
        o.set("time", t.getNumber("time")); o.set("status", t.getString("status"));
        arr.push(o);
    }
    Json r = Json::object(); r.set("history", arr); return r;
}

void Tweaks_RecoverPending() {
    std::lock_guard<std::mutex> lk(g_mx); LoadHist();
    RecoverLocked();
}
Json Tweaks_RecoveryStatus() {
    std::lock_guard<std::mutex> lk(g_mx); LoadHist();
    return RecoveryInfo();
}
Json Tweaks_Recover() {
    std::lock_guard<std::mutex> lk(g_mx); LoadHist();
    const RecoverResult r = RecoverLocked();
    Json o = Json::object();
    o.set("recovered", r.recovered); o.set("remaining", r.remaining); o.set("needsAdmin", r.needsAdmin); o.set("unrecoverable", r.unrecoverable);
    return o;
}

// ---------- gaming profiles (bundles of catalog tweaks; each tweak stays individually transactional) ----------
Json Profiles_List() {
    Json arr = Json::array();
    for (const auto& p : Profiles()) {
        Json o = Json::object(); Json items = Json::array(); int on = 0;
        for (const char* tid : p.tweaks) {
            const Tweak* t = FindTweak(tid); if (!t) continue;
            std::string why; Json it = Json::object(); bool applied;
            { std::lock_guard<std::mutex> lk(g_mx); applied = IsApplied(*t); }
            bool av = Available(*t, why);
            it.set("id", tid); it.set("applied", applied); it.set("available", av); it.set("reason", av ? "" : why);
            it.set("risk", t->risk); it.set("reboot", t->reboot);
            if (applied) ++on;
            items.push(it);
        }
        o.set("id", p.id); o.set("tweaks", items); o.set("applied", on); o.set("total", static_cast<int>(items.size()));
        arr.push(o);
    }
    Json r = Json::object(); r.set("profiles", arr); return r;
}

Json Profiles_Apply(const std::string& pid, std::string& err) {
    const Profile* p = FindProfile(pid); if (!p) { err = "UNKNOWN_PROFILE"; return Json(); }
    Json applied = Json::array(), already = Json::array(), skipped = Json::array(), failed = Json::array();
    bool reboot = false;
    for (const char* tid : p->tweaks) {
        std::string e; Json d = Tweaks_Apply(tid, e);
        if (e.empty()) { applied.push(tid); if (d.getBool("reboot")) reboot = true; continue; }
        if (e == "ROLLBACK_FAILED" || e == "RECOVERY_PENDING") { err = e; return Json(); }   // stop immediately: system may be in a partial state
        Json x = Json::object(); x.set("id", tid); x.set("reason", e);
        if (e == "ALREADY_APPLIED") already.push(tid);
        else if (e == "ADMIN_REQUIRED" || e == "UNSUPPORTED") skipped.push(x);
        else failed.push(x);
    }
    Log("profile_applied", pid);
    Json r = Json::object(); r.set("profile", pid); r.set("applied", applied); r.set("already", already);
    r.set("skipped", skipped); r.set("failed", failed); r.set("reboot", reboot); return r;
}

Json Profiles_Revert(const std::string& pid, std::string& err) {
    const Profile* p = FindProfile(pid); if (!p) { err = "UNKNOWN_PROFILE"; return Json(); }
    int ok = 0, fail = 0;
    for (const char* tid : p->tweaks) {
        bool has; { std::lock_guard<std::mutex> lk(g_mx); LoadHist(); has = FindLatest(tid, "applied") != nullptr; }
        if (!has) continue;
        std::string e; Tweaks_Revert(tid, e); if (e.empty()) ++ok; else ++fail;
    }
    Log("profile_reverted", pid);
    Json r = Json::object(); r.set("profile", pid); r.set("reverted", ok); r.set("failed", fail); return r;
}

// ---------- backup export / import ----------
Json Backup_Export(std::string& err) {
    std::lock_guard<std::mutex> lk(g_mx); LoadHist();
    const std::time_t now = std::time(nullptr); std::tm tmv{}; localtime_s(&tmv, &now);
    char stamp[32]{}; std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tmv);
    const std::string name = std::string("backup-") + stamp + ".json";
    Json doc = Json::object();
    doc.set("app", "BLACK_CORE"); doc.set("version", 1); doc.set("build", WinBuild());
    doc.set("time", static_cast<long long>(now)); doc.set("history", g_hist);
    if (!WriteFileAtomic(ExportDir() + L"\\" + Widen(name), doc.dump())) { err = "EXPORT_FAILED"; return Json(); }
    Log("backup_exported", name);
    Json r = Json::object(); r.set("file", name); r.set("count", static_cast<int>(g_hist.size())); return r;
}

Json Backup_List() {
    std::vector<std::string> names;
    WIN32_FIND_DATAW fd{}; HANDLE h = FindFirstFileW((ExportDir() + L"\\backup-*.json").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) { std::string n = Narrow(fd.cFileName); if (SafeBackupName(n)) names.push_back(n); } }
        while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(names.begin(), names.end(), std::greater<std::string>());
    Json arr = Json::array(); for (size_t i = 0; i < names.size() && i < 50; ++i) arr.push(names[i]);
    Json r = Json::object(); r.set("files", arr); return r;
}

// Import is deliberately conservative: only files from the app's own exports folder, every entry validated against the
// compiled-in catalog, and imported transactions are never "pending" (so recovery cannot be tricked into writing values).
// An imported "applied" entry stays revertable only if the tweak is really applied now and has no local applied entry.
Json Backup_Import(const std::string& name, std::string& err) {
    if (!SafeBackupName(name)) { err = "BAD_ARGS"; return Json(); }
    std::string txt; Json doc;
    if (!ReadFileText(ExportDir() + L"\\" + Widen(name), txt)) { err = "IMPORT_NOT_FOUND"; return Json(); }
    if (!Json::parse(txt, doc, 8u << 20) || !doc.isObject() || doc.getString("app") != "BLACK_CORE") { err = "IMPORT_INVALID"; return Json(); }
    const Json* h = doc.find("history"); if (!h || !h->isArray()) { err = "IMPORT_INVALID"; return Json(); }
    std::lock_guard<std::mutex> lk(g_mx); LoadHist();
    int added = 0, skipped = 0;
    for (size_t i = 0; i < h->size(); ++i) {
        const Json& t = h->at(i);
        const std::string txid = t.getString("tx"); const Tweak* tw = FindTweak(t.getString("tweak"));
        const Json* ops = t.find("ops");
        bool dup = false; for (size_t k = 0; k < g_hist.size(); ++k) if (g_hist.at(k).getString("tx") == txid) { dup = true; break; }
        if (!t.isObject() || txid.empty() || txid.size() > 80 || !tw || !ops || !ops->isArray() || ops->size() != tw->ops.size() || dup) { ++skipped; continue; }
        const bool keep = t.getString("status") == "applied" && IsApplied(*tw) && !FindLatest(tw->id, "applied");
        g_hist.push(WithStatus(t, keep ? "applied" : "imported")); ++added;
    }
    if (added && !SaveHist()) { err = "HISTORY_WRITE_FAILED"; return Json(); }
    Log("backup_imported", name);
    Json r = Json::object(); r.set("added", added); r.set("skipped", skipped); return r;
}

} // namespace bc
