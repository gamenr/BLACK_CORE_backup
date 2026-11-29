#include "updater.hpp"
#include "config.hpp"
#include "http.hpp"
#include "verifier.hpp"
#include "../src/util.hpp"
#include <mutex>

namespace lc {
namespace {
using bc::Json; using bc::Log; using bc::Narrow; using bc::Widen;

std::mutex g_mx;
std::wstring StatePath() { return bc::DataDir() + L"\\launcher.json"; }
Json LoadState() {
    std::string t; Json j;
    if (bc::ReadFileText(StatePath(), t) && Json::parse(t, j, 1u << 20) && j.isObject()) return j;
    return Json::object();
}
void SaveState(const Json& j) { if (!bc::WriteFileAtomic(StatePath(), j.dump())) Log("launcher_state_write_failed"); }
Json CopyWith(const Json& src, const char* key, Json v) {
    Json o = Json::object();
    for (size_t i = 0; i < src.keys().size(); ++i) if (src.keys()[i] != key) o.set(src.keys()[i], src.valueAt(i));
    o.set(key, std::move(v)); return o;
}
void AddHistory(const std::string& from, const std::string& to, const char* status, const std::string& note) {
    std::lock_guard<std::mutex> lk(g_mx);
    Json st = LoadState(); const Json* old = st.find("history");
    Json arr = Json::array();
    Json e = Json::object(); e.set("time", static_cast<long long>(std::time(nullptr))); e.set("from", from); e.set("to", to); e.set("status", status); e.set("note", note);
    arr.push(e);
    if (old && old->isArray()) for (size_t i = 0; i < old->size() && arr.size() < 50; ++i) arr.push(old->at(i));   // newest first, keep 50
    SaveState(CopyWith(st, "history", arr));
}
std::wstring ReleasesBase() { return std::wstring(L"https://github.com/") + kRepoOwner + L"/" + kRepoName + L"/releases/"; }
} // namespace

bool AutoUpdateEnabled() { std::lock_guard<std::mutex> lk(g_mx); return LoadState().getBool("auto", true); }
void SetAutoUpdate(bool on) { std::lock_guard<std::mutex> lk(g_mx); SaveState(CopyWith(LoadState(), "auto", on)); }
void SetSkipVersion(const std::string& v) { std::lock_guard<std::mutex> lk(g_mx); SaveState(CopyWith(LoadState(), "skip", v)); }
Json UpdateHistory() { std::lock_guard<std::mutex> lk(g_mx); Json st = LoadState(); const Json* h = st.find("history"); Json r = Json::object(); r.set("history", h && h->isArray() ? *h : Json::array()); return r; }

Json LauncherState() {
    std::lock_guard<std::mutex> lk(g_mx); Json st = LoadState();
    Json r = Json::object();
    r.set("version", InstalledVersion()); r.set("installed", CoreInstalled());
    r.set("auto", st.getBool("auto", true)); r.set("skip", st.getString("skip"));
    r.set("configured", RepoConfigured() && SignatureKeyConfigured());
    r.set("channel", "Stable"); r.set("engine", "C++ Native");
    return r;
}

CheckResult CheckForUpdate() {
    CheckResult r;
    if (!RepoConfigured() || !SignatureKeyConfigured()) { r.status = CheckStatus::NotConfigured; return r; }

    std::string manifest, sig;
    HttpResult a = HttpGetString(ReleasesBase() + L"latest/download/update-manifest.json", manifest, 64 * 1024);
    if (!a.ok) { r.status = (a.error == "NOT_FOUND") ? CheckStatus::UpToDate : CheckStatus::Offline; r.detail = a.error; Log("launcher_check_failed", a.error); return r; }
    HttpResult b = HttpGetString(ReleasesBase() + L"latest/download/update-manifest.sig", sig, 256);
    if (!b.ok) { r.status = CheckStatus::Offline; r.detail = b.error; Log("launcher_check_failed", "sig " + b.error); return r; }

    // 1) authenticity first: nothing inside the manifest is read before the signature passes
    if (!VerifyManifestSignature(manifest, sig)) { r.status = CheckStatus::Invalid; r.detail = "BAD_SIGNATURE"; Log("launcher_bad_signature"); return r; }
    Json j; std::string err;
    if (!Json::parse(manifest, j, 64 * 1024) || !ValidateManifest(j, kMaxPayloadBytes, r.manifest, err)) { r.status = CheckStatus::Invalid; r.detail = err.empty() ? "manifest_parse" : err; return r; }

    // 2) only ever move forward (blocks replay of an older, validly signed release)
    const int c = CompareVersions(r.manifest.version, InstalledVersion());
    if (c == 2) { r.status = CheckStatus::Invalid; r.detail = "version_compare"; return r; }
    if (c <= 0) { r.status = CheckStatus::UpToDate; return r; }
    r.status = CheckStatus::Available;
    { std::lock_guard<std::mutex> lk(g_mx); r.skipped = LoadState().getString("skip") == r.manifest.version; }
    return r;
}

ApplyResult ApplyUpdate(const Manifest& m, const Emit& emit) {
    ApplyResult out; const std::string from = InstalledVersion();
    auto fail = [&](const std::string& e, bool rb) { out.ok = false; out.error = e; out.rolledBack = rb; AddHistory(from, m.version, rb ? "rolledback" : "failed", e); Log("launcher_update_failed", e); return out; };

    const std::wstring dir = UpdatesDir() + L"\\" + Widen(m.version);
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::wstring zip = dir + L"\\" + Widen(m.name);
    const std::wstring url = ReleasesBase() + L"download/v" + Widen(m.version) + L"/" + Widen(m.name);

    emit("download", 5, "Downloading");
    int last = -1;
    HttpResult d = HttpDownload(url, zip, m.size, [&](unsigned long long done, unsigned long long total) {
        const unsigned long long t = total ? total : m.size; const int pct = t ? static_cast<int>(5 + (done * 65) / t) : 5;
        if (pct != last) { last = pct; emit("download", pct > 70 ? 70 : pct, "Downloading"); }
    });
    if (!d.ok) { RemoveTree(dir); return fail(d.error, false); }

    emit("verify", 72, "Verifying SHA-256");
    std::string hex; WIN32_FILE_ATTRIBUTE_DATA fa{};
    unsigned long long size = 0; if (GetFileAttributesExW(zip.c_str(), GetFileExInfoStandard, &fa)) size = (static_cast<unsigned long long>(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow;
    if (size != m.size) { RemoveTree(dir); return fail("SIZE_MISMATCH", false); }
    if (!Sha256File(zip, hex)) { RemoveTree(dir); return fail("HASH_FAILED", false); }
    if (hex != m.sha256) { RemoveTree(dir); return fail("HASH_MISMATCH", false); }
    emit("verify", 76, "Verified");

    InstallOutcome io = InstallPayload(zip, m.version, emit);
    RemoveTree(dir);
    if (!io.ok) return fail(io.error, io.rolledBack);

    AddHistory(from, m.version, "ok", "");
    emit("done", 100, "Done");
    out.ok = true; return out;
}
} // namespace lc
