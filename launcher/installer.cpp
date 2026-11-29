#include "installer.hpp"
#include "config.hpp"
#include "../src/util.hpp"
#include <shlwapi.h>
#include <tlhelp32.h>
#include <vector>

namespace lc {
namespace {
using bc::Log; using bc::Widen; using bc::Narrow;

bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
std::wstring Core(const wchar_t* suffix = L"") { return RootDir() + L"\\" + kCoreDirName + suffix; }
bool IEqualPrefix(const std::wstring& s, const std::wstring& prefix) {
    return s.size() >= prefix.size() && _wcsnicmp(s.c_str(), prefix.c_str(), prefix.size()) == 0;
}
bool AllowedForDelete(const std::wstring& p) {
    const std::wstring root = RootDir() + L"\\", upd = UpdatesDir() + L"\\";
    if (p.find(L"..") != std::wstring::npos) return false;
    return (IEqualPrefix(p, root + kCoreDirName) && p.size() > root.size() + wcslen(kCoreDirName)) || IEqualPrefix(p, upd)
        || p == Core(L".new") || p == Core(L".old") || p == Core(L".failed");
}
void RemoveTreeImpl(const std::wstring& dir) {
    WIN32_FIND_DATAW fd{}; HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring n = fd.cFileName; if (n == L"." || n == L"..") continue;
            const std::wstring full = dir + L"\\" + n;
            SetFileAttributesW(full.c_str(), FILE_ATTRIBUTE_NORMAL);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) RemoveDirectoryW(full.c_str());   // never follow links
                else RemoveTreeImpl(full);
            } else DeleteFileW(full.c_str());
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(dir.c_str());
}
bool Move(const std::wstring& from, const std::wstring& to) { return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH) != 0; }

bool RunAndWait(std::wstring cmd, const std::wstring& cwd, DWORD timeoutMs, DWORD& exitCode, bool killOnTimeout) {
    STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{};
    std::vector<wchar_t> c(cmd.begin(), cmd.end()); c.push_back(L'\0');
    if (!CreateProcessW(nullptr, c.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, cwd.empty() ? nullptr : cwd.c_str(), &si, &pi)) return false;
    const DWORD w = WaitForSingleObject(pi.hProcess, timeoutMs);
    bool ok = w == WAIT_OBJECT_0;
    if (!ok && killOnTimeout) TerminateProcess(pi.hProcess, 1);
    exitCode = 1; if (ok) GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return ok;
}
// Windows 10 1803+ ships bsdtar as System32\tar.exe, which reads .zip. No third-party code needed.
bool ExtractZip(const std::wstring& zip, const std::wstring& dest, std::string& err) {
    wchar_t sys[MAX_PATH]{}; GetSystemDirectoryW(sys, MAX_PATH);
    const std::wstring tar = std::wstring(sys) + L"\\tar.exe";
    if (!Exists(tar)) { err = "TAR_MISSING"; return false; }
    CreateDirectoryW(dest.c_str(), nullptr);
    DWORD code = 1;
    if (!RunAndWait(L"\"" + tar + L"\" -xf \"" + zip + L"\" -C \"" + dest + L"\"", L"", 180000, code, true) || code != 0) { err = "EXTRACT_FAILED"; return false; }
    return true;
}
bool ValidateStage(const std::wstring& dir, std::string& err) {
    if (!Exists(dir + L"\\" + kCoreExeName) || !Exists(dir + L"\\web\\index.html")) { err = "PAYLOAD_INCOMPLETE"; return false; }
    return true;
}
bool SelfTest(const std::wstring& dir, std::string& err) {
    DWORD code = 1;
    if (!RunAndWait(L"\"" + dir + L"\\" + kCoreExeName + L"\" --selftest", dir, 40000, code, true)) { err = "SELFTEST_TIMEOUT"; return false; }
    if (code != 0) { err = "SELFTEST_FAILED"; return false; }
    return true;
}
bool ProcessImageIs(DWORD pid, const std::wstring& exe) {
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); if (!p) return false;
    wchar_t buf[MAX_PATH * 2]{}; DWORD n = MAX_PATH * 2; bool same = false;
    if (QueryFullProcessImageNameW(p, 0, buf, &n)) same = _wcsicmp(buf, exe.c_str()) == 0;
    CloseHandle(p); return same;
}
// Ask BLACK_CORE.exe (from the live core folder) to close like a user would. Never kills it: it may be mid-transaction.
bool CloseRunningCore(std::string& err) {
    const std::wstring exe = Core() + L"\\" + kCoreExeName;
    std::vector<HANDLE> waits;
    HWND w = nullptr;
    while ((w = FindWindowExW(nullptr, w, L"BLACK_CORE_WINDOW", nullptr)) != nullptr) {
        DWORD pid = 0; GetWindowThreadProcessId(w, &pid);
        if (!pid || !ProcessImageIs(pid, exe)) continue;
        if (HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid)) waits.push_back(h);
        PostMessageW(w, WM_CLOSE, 0, 0);
    }
    bool alive = false;
    for (HANDLE h : waits) { if (WaitForSingleObject(h, 12000) != WAIT_OBJECT_0) alive = true; CloseHandle(h); }
    if (alive) { err = "CORE_STILL_RUNNING"; return false; }
    return true;
}
bool WriteVersion(const std::wstring& dir, const std::string& v) { return bc::WriteFileAtomic(dir + L"\\version.txt", v + "\n"); }
} // namespace

std::wstring RootDir() {
    wchar_t p[MAX_PATH]{}; GetModuleFileNameW(nullptr, p, MAX_PATH);
    std::wstring s(p); return s.substr(0, s.find_last_of(L"\\/"));
}
std::wstring CoreDir() { return Core(); }
std::wstring UpdatesDir() { return bc::SubDir(L"updates"); }
bool CoreInstalled() { return Exists(Core() + L"\\" + kCoreExeName); }
void RemoveTree(const std::wstring& path) { if (AllowedForDelete(path)) RemoveTreeImpl(path); else Log("launcher_remove_refused", Narrow(path)); }

std::string InstalledVersion() {
    std::string t; if (!bc::ReadFileText(Core() + L"\\version.txt", t)) return "0.0.0";
    std::string v; for (char c : t) { if (c == '\r' || c == '\n') break; v.push_back(c); }
    return v.empty() ? "0.0.0" : v;
}

void RepairInterruptedUpdate() {
    // Crash between "core -> core.old" and "core.new -> core": put the previous version back.
    if (!Exists(Core()) && Exists(Core(L".old"))) {
        if (Move(Core(L".old"), Core())) Log("launcher_repair", "restored core.old");
        else Log("launcher_repair_failed", "restore core.old");
    }
    if (Exists(Core(L".new"))) RemoveTree(Core(L".new"));
    if (Exists(Core(L".failed"))) RemoveTree(Core(L".failed"));
}

InstallOutcome InstallPayload(const std::wstring& zip, const std::string& newVersion, const Emit& emit) {
    InstallOutcome out; std::string err;
    auto fail = [&](const std::string& e) { out.ok = false; out.error = e; Log("launcher_install_failed", e); return out; };
    const std::wstring stage = Core(L".new");

    if (Exists(stage)) RemoveTree(stage);
    if (Exists(Core(L".failed"))) RemoveTree(Core(L".failed"));

    emit("extract", 78, "Extracting");
    if (!ExtractZip(zip, stage, err)) { RemoveTree(stage); return fail(err); }
    if (!ValidateStage(stage, err) || !WriteVersion(stage, newVersion)) { RemoveTree(stage); return fail(err.empty() ? "WRITE_FAILED" : err); }

    emit("test", 86, "Testing the new version");
    if (!SelfTest(stage, err)) { RemoveTree(stage); return fail(err); }          // nothing live was touched yet

    emit("close", 90, "Closing BLACK//CORE");
    if (!CloseRunningCore(err)) { RemoveTree(stage); return fail(err); }

    emit("swap", 93, "Installing");
    if (Exists(Core(L".old"))) RemoveTree(Core(L".old"));
    const bool hadLive = Exists(Core());
    if (hadLive && !Move(Core(), Core(L".old"))) { RemoveTree(stage); return fail("BACKUP_FAILED"); }   // typically: files still in use
    if (!Move(stage, Core())) {
        if (hadLive) Move(Core(L".old"), Core());
        RemoveTree(stage); out.rolledBack = hadLive; return fail("SWAP_FAILED");
    }

    emit("verify", 97, "Verifying the installation");
    if (!SelfTest(Core(), err)) {
        // Roll back to the version that worked.
        Move(Core(), Core(L".failed"));
        if (hadLive) Move(Core(L".old"), Core());
        RemoveTree(Core(L".failed"));
        out.rolledBack = hadLive; return fail(err);
    }
    Log("launcher_installed", newVersion);
    out.ok = true; return out;
}

bool LaunchCore(std::string& err) {
    const std::wstring exe = Core() + L"\\" + kCoreExeName;
    if (!Exists(exe)) { err = "CORE_MISSING"; return false; }
    STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{};
    std::vector<wchar_t> c(exe.size() + 3); swprintf(c.data(), c.size(), L"\"%s\"", exe.c_str());
    if (!CreateProcessW(nullptr, c.data(), nullptr, nullptr, FALSE, 0, nullptr, Core().c_str(), &si, &pi)) { err = "LAUNCH_FAILED"; return false; }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return true;
}
} // namespace lc
