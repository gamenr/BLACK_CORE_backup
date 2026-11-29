// BLACK//CORE Launcher: small native window (WebView2) that checks for updates, installs them safely, then starts the app.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#include <wrl.h>
#if __has_include(<wrl/event.h>)
#include <wrl/event.h>
#endif
#include <WebView2.h>
#include <atomic>
#include <thread>
#include <memory>
#include <mutex>
#include "../src/util.hpp"
#include "config.hpp"
#include "updater.hpp"

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using namespace bc;

namespace {
constexpr wchar_t kHost[] = L"launcher.blackcore.local";
constexpr wchar_t kOrigin[] = L"https://launcher.blackcore.local/";
constexpr UINT WM_APP_RESULT = WM_APP + 1;
constexpr UINT WM_APP_LAUNCHED = WM_APP + 2;

HWND g_hwnd = nullptr;
ComPtr<ICoreWebView2Controller> g_controller;
ComPtr<ICoreWebView2> g_webview;
std::atomic<bool> g_busy{ false };
std::mutex g_lastMx; lc::Manifest g_last; bool g_haveLast = false;

bool StartsWith(const std::wstring& s, const wchar_t* p) { return s.rfind(p, 0) == 0; }
void PostToWeb(const Json& j) { if (g_webview) { const std::wstring w = Widen(j.dump()); g_webview->PostWebMessageAsJson(w.c_str()); } }
// Safe from any thread: marshals to the UI thread.
void PostEvent(const Json& j) {
    auto* s = new std::wstring(Widen(j.dump()));
    if (!g_hwnd || !PostMessageW(g_hwnd, WM_APP_RESULT, 0, reinterpret_cast<LPARAM>(s))) delete s;
}
Json Reply(const std::string& id, bool ok, Json data, const std::string& err = "") {
    Json r = Json::object(); r.set("id", id); r.set("ok", ok);
    if (ok) r.set("data", std::move(data)); else r.set("error", err);
    return r;
}
bool ValidId(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    for (char c : id) if (!(isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_')) return false;
    return true;
}
void ResizeWebView() { if (g_controller && g_hwnd) { RECT r{}; GetClientRect(g_hwnd, &r); g_controller->put_Bounds(r); } }

Json Ev(const char* name) { Json j = Json::object(); j.set("event", name); return j; }
lc::Emit MakeEmit() {
    return [](const char* stage, int pct, const std::string& text) { Json j = Ev("progress"); j.set("stage", stage); j.set("pct", pct); j.set("text", text); PostEvent(j); };
}
Json ManifestJson(const lc::Manifest& m) {
    Json j = Json::object(); j.set("version", m.version); j.set("date", m.date); j.set("notes", m.notes); j.set("size", static_cast<long long>(m.size)); return j;
}
void RunApply(const lc::Manifest& m) {
    lc::ApplyResult r = lc::ApplyUpdate(m, MakeEmit());
    Json j = Ev("update"); j.set("ok", r.ok); j.set("rolledBack", r.rolledBack); j.set("error", r.error);
    j.set("version", m.version); j.set("state", lc::LauncherState());
    PostEvent(j);
}
// Check, then (optionally) install. Runs on a worker thread.
void RunCheck(bool autoInstall) {
    PostEvent(Ev("checking"));
    lc::CheckResult c = lc::CheckForUpdate();
    Json j = Ev("check"); j.set("detail", c.detail);
    switch (c.status) {
    case lc::CheckStatus::UpToDate:      j.set("status", "uptodate"); break;
    case lc::CheckStatus::NotConfigured: j.set("status", "notconfigured"); break;
    case lc::CheckStatus::Offline:       j.set("status", "offline"); break;
    case lc::CheckStatus::Invalid:       j.set("status", "invalid"); break;
    case lc::CheckStatus::Available:     j.set("status", "available"); j.set("skipped", c.skipped); j.set("update", ManifestJson(c.manifest)); break;
    }
    PostEvent(j);
    if (c.status == lc::CheckStatus::Available) {
        { std::lock_guard<std::mutex> lk(g_lastMx); g_last = c.manifest; g_haveLast = true; }
        if (autoInstall && !c.skipped) RunApply(c.manifest);
    }
    g_busy = false;
}

void HandleMessage(const std::string& text) {
    Json req;
    if (!Json::parse(text, req, 8 * 1024) || !req.isObject()) { Log("launcher_bad_message", "parse"); return; }
    const std::string id = req.getString("id"), cmd = req.getString("cmd");
    if (!ValidId(id)) { Log("launcher_bad_message", "id"); return; }
    const Json* ap = req.find("args"); const Json args = (ap && ap->isObject()) ? *ap : Json::object();
    std::string err;
    auto ok = [&](Json d = Json::object()) { PostToWeb(Reply(id, true, std::move(d))); };
    auto bad = [&](const char* e) { PostToWeb(Reply(id, false, Json(), e)); };

    if (cmd == "getState") ok(lc::LauncherState());
    else if (cmd == "getHistory") ok(lc::UpdateHistory());
    else if (cmd == "setAuto") { lc::SetAutoUpdate(args.getBool("on", true)); ok(); }
    else if (cmd == "checkUpdate") {
        bool exp = false; if (!g_busy.compare_exchange_strong(exp, true)) { bad("BUSY"); return; }
        ok(); const bool autoInstall = lc::AutoUpdateEnabled();
        std::thread([autoInstall] { RunCheck(autoInstall); }).detach();
    }
    else if (cmd == "startUpdate") {
        lc::Manifest m; { std::lock_guard<std::mutex> lk(g_lastMx); if (!g_haveLast) { bad("NO_UPDATE"); return; } m = g_last; }
        bool exp = false; if (!g_busy.compare_exchange_strong(exp, true)) { bad("BUSY"); return; }
        ok();
        std::thread([m] { RunApply(m); g_busy = false; }).detach();   // m already passed signature + schema checks in CheckForUpdate
    }
    else if (cmd == "skipVersion") {
        std::lock_guard<std::mutex> lk(g_lastMx);
        if (!g_haveLast || g_last.version != args.getString("version")) { bad("NO_UPDATE"); return; }
        lc::SetSkipVersion(g_last.version); ok();
    }
    else if (cmd == "launch") {
        if (g_busy) { bad("BUSY"); return; }
        if (!lc::LaunchCore(err)) { bad(err.c_str()); return; }
        ok(); PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
    }
    else { Log("launcher_unknown_cmd", cmd); bad("UNKNOWN_COMMAND"); }
}

void FailWebView(const wchar_t* text) { MessageBoxW(g_hwnd, text, L"BLACK//CORE Launcher", MB_OK | MB_ICONERROR); }

void InitWebView() {
    const std::wstring userData = SubDir(L"WebView2Launcher");
    CreateCoreWebView2EnvironmentWithOptions(nullptr, userData.c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [](HRESULT result, ICoreWebView2Environment* env) -> HRESULT {
                if (FAILED(result) || !env) { FailWebView(L"Microsoft Edge WebView2 Runtime is required.\nInstall it from: https://go.microsoft.com/fwlink/p/?LinkId=2124703"); return result; }
                env->CreateCoreWebView2Controller(g_hwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [](HRESULT hr, ICoreWebView2Controller* controller) -> HRESULT {
                            if (FAILED(hr) || !controller) { FailWebView(L"Could not create the WebView2 controller."); return hr; }
                            g_controller = controller; g_controller->get_CoreWebView2(&g_webview); ResizeWebView();
                            ComPtr<ICoreWebView2Controller2> c2;
                            if (SUCCEEDED(g_controller.As(&c2)) && c2) { COREWEBVIEW2_COLOR bg{ 255, 0, 0, 0 }; c2->put_DefaultBackgroundColor(bg); }
                            ComPtr<ICoreWebView2Settings> st; g_webview->get_Settings(&st);
                            if (st) {
                                st->put_IsStatusBarEnabled(FALSE); st->put_AreDefaultContextMenusEnabled(FALSE); st->put_IsZoomControlEnabled(FALSE);
#ifdef NDEBUG
                                st->put_AreDevToolsEnabled(FALSE);
#endif
                            }
                            EventRegistrationToken t1{}, t2{}, t3{};
                            g_webview->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
                                [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* a) -> HRESULT {
                                    LPWSTR uri = nullptr; a->get_Uri(&uri); std::wstring u = uri ? uri : L""; CoTaskMemFree(uri);
                                    if (!StartsWith(u, kOrigin)) { a->put_Cancel(TRUE); Log("launcher_blocked_navigation", Narrow(u)); }
                                    return S_OK; }).Get(), &t1);
                            g_webview->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
                                [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* a) -> HRESULT { a->put_Handled(TRUE); return S_OK; }).Get(), &t2);
                            g_webview->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                                [](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* a) -> HRESULT {
                                    LPWSTR src = nullptr; a->get_Source(&src); std::wstring source = src ? src : L""; CoTaskMemFree(src);
                                    if (!StartsWith(source, kOrigin)) { Log("launcher_blocked_origin", Narrow(source)); return S_OK; }
                                    LPWSTR msg = nullptr; if (FAILED(a->TryGetWebMessageAsString(&msg)) || !msg) return S_OK;
                                    std::string text = Narrow(msg); CoTaskMemFree(msg); HandleMessage(text); return S_OK; }).Get(), &t3);
                            ComPtr<ICoreWebView2_3> wv3;
                            if (FAILED(g_webview.As(&wv3)) || !wv3) { FailWebView(L"WebView2 Runtime is too old. Please update Microsoft Edge WebView2."); return E_FAIL; }
                            wv3->SetVirtualHostNameToFolderMapping(kHost, (lc::RootDir() + L"\\launcher-web").c_str(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS);
                            g_webview->Navigate((std::wstring(kOrigin) + L"index.html").c_str());
                            return S_OK; }).Get());
                return S_OK; }).Get());
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_SIZE: ResizeWebView(); return 0;
    case WM_APP_RESULT: { std::unique_ptr<std::wstring> s(reinterpret_cast<std::wstring*>(lParam)); if (g_webview && s) g_webview->PostWebMessageAsJson(s->c_str()); return 0; }
    case WM_CLOSE: if (g_busy) { return 0; } break;          // never close in the middle of an install
    case WM_ERASEBKGND: return 1;
    case WM_DESTROY: g_hwnd = nullptr; PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    HANDLE once = CreateMutexW(nullptr, TRUE, L"Local\\BLACK_CORE_LAUNCHER");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND w = FindWindowW(L"BLACK_CORE_LAUNCHER_WINDOW", nullptr)) { ShowWindow(w, SW_RESTORE); SetForegroundWindow(w); }
        return 0;
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Log("launcher_start", Narrow(lc::RootDir()));
    lc::RepairInterruptedUpdate();

    WNDCLASSEXW wc{ sizeof wc };
    wc.lpfnWndProc = WndProc; wc.hInstance = instance; wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(0, 0, 0)); wc.lpszClassName = L"BLACK_CORE_LAUNCHER_WINDOW";
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    RegisterClassExW(&wc);

    const UINT dpi = GetDpiForSystem(); const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rc{ 0, 0, MulDiv(540, dpi, 96), MulDiv(760, dpi, 96) }; AdjustWindowRectExForDpi(&rc, style, FALSE, 0, dpi);
    g_hwnd = CreateWindowExW(0, wc.lpszClassName, L"BLACK//CORE Launcher", style, CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, instance, nullptr);
    if (!g_hwnd) return 1;
    const BOOL dark = TRUE; DwmSetWindowAttribute(g_hwnd, 20, &dark, sizeof dark);
    const COLORREF cap = RGB(0, 0, 0); DwmSetWindowAttribute(g_hwnd, 35, &cap, sizeof cap);
    ShowWindow(g_hwnd, show); UpdateWindow(g_hwnd);
    InitWebView();

    MSG m{};
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    g_controller.Reset(); g_webview.Reset();
    Log("launcher_exit");
    if (once) CloseHandle(once);
    CoUninitialize();
    return static_cast<int>(m.wParam);
}
