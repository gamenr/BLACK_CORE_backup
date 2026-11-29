// HTTPS client on WinHTTP (system TLS, system proxy). HTTPS only, redirects must stay on GitHub hosts.
#pragma once
#include <windows.h>
#include <functional>
#include <string>

namespace lc {
struct HttpResult { bool ok = false; DWORD status = 0; std::string error; };
using ProgressFn = std::function<void(unsigned long long done, unsigned long long total)>;

HttpResult HttpGetString(const std::wstring& url, std::string& body, unsigned long long maxBytes);
HttpResult HttpDownload(const std::wstring& url, const std::wstring& destFile, unsigned long long maxBytes, const ProgressFn& progress);
bool HostAllowed(const std::wstring& host);   // github.com / *.githubusercontent.com
} // namespace lc
