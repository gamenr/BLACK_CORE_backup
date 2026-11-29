#include "http.hpp"
#include <winhttp.h>
#include <fstream>
#include <vector>
#include <cwctype>

namespace lc {
namespace {
struct Handle {
    HINTERNET h = nullptr;
    explicit Handle(HINTERNET x = nullptr) : h(x) {}
    ~Handle() { if (h) WinHttpCloseHandle(h); }
    Handle(const Handle&) = delete; Handle& operator=(const Handle&) = delete;
    explicit operator bool() const { return h != nullptr; }
};
bool EndsWith(const std::wstring& s, const std::wstring& suf) { return s.size() >= suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0; }

// sink returns false to abort (e.g. disk full).
HttpResult Fetch(const std::wstring& url, unsigned long long maxBytes, const std::function<bool(const char*, DWORD)>& sink, const ProgressFn& progress) {
    HttpResult r;
    wchar_t host[256]{}, path[2048]{}, extra[2048]{};
    URL_COMPONENTSW uc{}; uc.dwStructSize = sizeof uc;
    uc.lpszHostName = host; uc.dwHostNameLength = 255; uc.lpszUrlPath = path; uc.dwUrlPathLength = 2047; uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 2047;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) { r.error = "BAD_URL"; return r; }
    if (!HostAllowed(host)) { r.error = "HOST_NOT_ALLOWED"; return r; }
    const std::wstring target = std::wstring(path) + extra;

    Handle ses(WinHttpOpen(L"BLACK_CORE-Launcher/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!ses) { r.error = "NET_INIT"; return r; }
    DWORD protos = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | 0x00002000 /* TLS 1.3 */;
    if (!WinHttpSetOption(ses.h, WINHTTP_OPTION_SECURE_PROTOCOLS, &protos, sizeof protos)) {
        protos = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2; WinHttpSetOption(ses.h, WINHTTP_OPTION_SECURE_PROTOCOLS, &protos, sizeof protos);
    }
    WinHttpSetTimeouts(ses.h, 10000, 10000, 30000, 60000);
    Handle con(WinHttpConnect(ses.h, host, uc.nPort, 0));
    if (!con) { r.error = "NET_CONNECT"; return r; }
    Handle req(WinHttpOpenRequest(con.h, L"GET", target.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!req) { r.error = "NET_REQUEST"; return r; }
    DWORD pol = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP; WinHttpSetOption(req.h, WINHTTP_OPTION_REDIRECT_POLICY, &pol, sizeof pol);

    if (!WinHttpSendRequest(req.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(req.h, nullptr)) { r.error = "NET_OFFLINE"; return r; }

    // After redirects the final host must still be GitHub's.
    wchar_t finalUrl[2300]{}; DWORD fl = sizeof finalUrl;
    if (WinHttpQueryOption(req.h, WINHTTP_OPTION_URL, finalUrl, &fl)) {
        wchar_t fh[256]{}; URL_COMPONENTSW f{}; f.dwStructSize = sizeof f; f.lpszHostName = fh; f.dwHostNameLength = 255;
        if (!WinHttpCrackUrl(finalUrl, 0, 0, &f) || f.nScheme != INTERNET_SCHEME_HTTPS || !HostAllowed(fh)) { r.error = "HOST_NOT_ALLOWED"; return r; }
    }
    DWORD status = 0, sz = sizeof status;
    WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
    r.status = status;
    if (status != 200) { r.error = status == 404 ? "NOT_FOUND" : "HTTP_" + std::to_string(status); return r; }

    unsigned long long total = 0; wchar_t cl[32]{}; DWORD cls = sizeof cl;
    if (WinHttpQueryHeaders(req.h, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, cl, &cls, WINHTTP_NO_HEADER_INDEX)) total = _wcstoui64(cl, nullptr, 10);
    if (total > maxBytes) { r.error = "TOO_LARGE"; return r; }

    std::vector<char> buf(64 * 1024); unsigned long long done = 0;
    for (;;) {
        DWORD got = 0;
        if (!WinHttpReadData(req.h, buf.data(), static_cast<DWORD>(buf.size()), &got)) { r.error = "NET_READ"; return r; }
        if (got == 0) break;
        done += got; if (done > maxBytes) { r.error = "TOO_LARGE"; return r; }
        if (!sink(buf.data(), got)) { r.error = "WRITE_FAILED"; return r; }
        if (progress) progress(done, total);
    }
    if (total && done != total) { r.error = "INCOMPLETE"; return r; }
    r.ok = true; return r;
}
} // namespace

bool HostAllowed(const std::wstring& hostIn) {
    std::wstring h = hostIn; for (auto& c : h) c = static_cast<wchar_t>(std::towlower(c));
    return h == L"github.com" || EndsWith(h, L".github.com") || EndsWith(h, L".githubusercontent.com");
}

HttpResult HttpGetString(const std::wstring& url, std::string& body, unsigned long long maxBytes) {
    body.clear();
    HttpResult r = Fetch(url, maxBytes, [&](const char* p, DWORD n) { body.append(p, n); return true; }, nullptr);
    if (!r.ok) body.clear();
    return r;
}

HttpResult HttpDownload(const std::wstring& url, const std::wstring& destFile, unsigned long long maxBytes, const ProgressFn& progress) {
    const std::wstring part = destFile + L".part";
    std::ofstream f(part.c_str(), std::ios::binary | std::ios::trunc);
    if (!f) { HttpResult r; r.error = "WRITE_FAILED"; return r; }
    HttpResult r = Fetch(url, maxBytes, [&](const char* p, DWORD n) { f.write(p, n); return static_cast<bool>(f); }, progress);
    f.close();
    if (!r.ok) { DeleteFileW(part.c_str()); return r; }
    if (!MoveFileExW(part.c_str(), destFile.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { DeleteFileW(part.c_str()); r.ok = false; r.error = "WRITE_FAILED"; }
    return r;
}
} // namespace lc
