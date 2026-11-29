// Installs a verified payload next to the launcher with a full backup / rollback.
//   <root>\core        live version
//   <root>\core.new    staging
//   <root>\core.old    previous version (kept for rollback)
#pragma once
#include <functional>
#include <string>

namespace lc {
using Emit = std::function<void(const char* stage, int pct, const std::string& text)>;

std::wstring RootDir();                 // folder of BLACK_CORE_Launcher.exe
std::wstring CoreDir();
std::wstring UpdatesDir();              // %LOCALAPPDATA%\BLACK_CORE\updates
std::string InstalledVersion();         // from core\version.txt, "0.0.0" if unknown
bool CoreInstalled();

void RepairInterruptedUpdate();         // call at start-up: finishes/undoes a swap cut short by a crash or power loss

struct InstallOutcome { bool ok = false; bool rolledBack = false; std::string error; };
// zip must already be hash- and signature-checked. newVersion comes from the signed manifest.
InstallOutcome InstallPayload(const std::wstring& zipPath, const std::string& newVersion, const Emit& emit);

bool LaunchCore(std::string& err);
void RemoveTree(const std::wstring& path);   // refuses anything outside RootDir()/UpdatesDir()
} // namespace lc
