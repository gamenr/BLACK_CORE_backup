// Launcher configuration. Edit the three values marked CONFIGURE, rebuild, and ship.
#pragma once
#include <cwchar>
namespace lc {

// CONFIGURE 1/3: the PUBLIC GitHub repository that hosts your Releases (not your private source repo).
inline constexpr wchar_t kRepoOwner[] = L"YOUR_GITHUB_USER";
inline constexpr wchar_t kRepoName[]  = L"BLACK_CORE_releases";

// CONFIGURE 2/3: update-signing PUBLIC key (P-256, X||Y as 128 hex chars). Print it with tools/new-signing-key.ps1.
// While this is all zeros the launcher refuses to install any update (fail closed).
inline constexpr char kPublicKeyXYHex[] =
    "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";

// Layout next to BLACK_CORE_Launcher.exe
inline constexpr wchar_t kCoreDirName[]   = L"core";          // BLACK_CORE.exe + web\ + version.txt
inline constexpr wchar_t kCoreExeName[]   = L"BLACK_CORE.exe";
inline constexpr unsigned long long kMaxPayloadBytes = 300ull * 1024 * 1024;
inline constexpr wchar_t kChannel[] = L"stable";

inline bool RepoConfigured() { return wcscmp(kRepoOwner, L"YOUR_GITHUB_USER") != 0; }
} // namespace lc
