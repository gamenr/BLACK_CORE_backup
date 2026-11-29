#pragma once
#include "installer.hpp"
#include "logic.hpp"

namespace lc {
enum class CheckStatus { UpToDate, Available, NotConfigured, Offline, Invalid };
struct CheckResult { CheckStatus status = CheckStatus::Offline; Manifest manifest; bool skipped = false; std::string detail; };

CheckResult CheckForUpdate();                                       // downloads + signature-verifies the manifest
struct ApplyResult { bool ok = false; bool rolledBack = false; std::string error; };
ApplyResult ApplyUpdate(const Manifest& m, const Emit& emit);       // download -> SHA-256 -> extract -> test -> swap -> verify (auto-rollback)

// Persistent launcher state (%LOCALAPPDATA%\BLACK_CORE\launcher.json)
bc::Json LauncherState();
void SetSkipVersion(const std::string& v);
void SetAutoUpdate(bool on);
bool AutoUpdateEnabled();
bc::Json UpdateHistory();
} // namespace lc
