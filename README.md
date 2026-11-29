# BLACK//CORE v0.3.0

Windows 10/11 x64 performance suite — C++20 + WebView2, strict black-and-white UI with motion/VFX/SFX.

## What is in this release (and what is not)

| Module | Status |
|---|---|
| Live telemetry: CPU, GPU engine load (PDH), VRAM (DXGI), RAM, adapters, OS/edition, HAGS, power plan | Included |
| Transactional tweak engine: preview → write-ahead snapshot → apply → read-back verify → revert; crash recovery at next launch | Included. **v0.3:** a failed rollback now keeps the transaction `pending` (retried at next launch) and reports `ROLLBACK_FAILED`; pending entries are never trimmed from history |
| 14 curated tweaks: the original 9 + CPU scheduling quanta, MMCSS reserve, MMCSS Games task, network throttling off, fullscreen optimisations off | Included (new ones are moderate-risk and **not benchmarked by us** — verify with Benchmark Lab) |
| Windows build detection: tweaks declare a minimum build (HAGS ≥ 19041, windowed optimisations ≥ 18362) and show "not available" below it | Included |
| Gaming profiles (VALORANT, FiveM): bundles of the tweaks above; each tweak stays individually transactional; unavailable ones are skipped and reported | Included. No game files, anti-cheat or per-exe settings are touched |
| Benchmark Lab: load two PresentMon / CapFrameX CSVs → avg FPS, 1% low, 0.1% low, P99 frame time, stutters, A/B verdict with a noise threshold | Included (offline, JS only; **it does not capture frames itself** — use PresentMon/CapFrameX to record) |
| Backup & Restore: history, Revert All, **Export / Import** (validated, never imports `pending`), log folder | Included |
| Policy Center (curated policies with gpedit paths) | Included — **not** the full ADMX catalog browser |
| Network: adapters + ICMP latency/jitter/loss probe | Included — DNS/TCP/QoS tuning intentionally **not** included (must be A/B measured per network) |
| UI: "Flux" dashboard skin (arc gauges, status ring, rounded panels), Thai/English, motion Full/Reduced/Off, WebGL2 ambient field, procedural SFX | Included |
| Installer (Inno Setup script + CI step) | Included but **unsigned and untested** |
| NVIDIA profile / GPU power diagnostics, CPU boost / CPU Sets diagnostics, DNS benchmark, Services manager, full ADMX catalog, registry default database, auto-update, code signing | **Not done** (see "Roadmap") |

Nothing here changes Defender, Windows Update, UAC, firewall or kernel/driver state, and nothing overclocks.

## Build the .exe (Windows)

Requirements: Visual Studio 2022 (Desktop development with C++), CMake 3.24+, internet for the NuGet WebView2 SDK.

```powershell
.\build.ps1          # -> build\Release\BLACK_CORE.exe  (+ build\Release\web\)
```
Keep the `web\` folder next to the exe. To use Visual Studio instead: run `build.ps1` once (it downloads the SDK into `packages\Microsoft.Web.WebView2`), then open `BLACK_CORE.sln` and build Release|x64.
No Visual Studio? Push this folder to GitHub: the included workflow builds and uploads `BLACK_CORE_portable_win-x64.zip` as an artifact.

Runtime requirement: Microsoft Edge WebView2 Runtime (preinstalled on current Windows 11 and most Windows 10).

## Admin rights
The exe runs as a normal user. HKCU tweaks work immediately; HKLM tweaks (HAGS, policies) need **Run as administrator** (button in the top bar relaunches elevated through UAC).

## Safety model
* Pages load from a virtual origin `https://app.blackcore.local/`; any other navigation or message origin is blocked.
* JS can only send `{id, cmd, args}` with `cmd` from a fixed allowlist; tweak IDs map to a compiled-in catalog. No JS string is ever used as a registry path, value name or command line.
* Every apply writes a snapshot to `%LOCALAPPDATA%\BLACK_CORE\history.json` **before** changing anything; a failed verify auto-rolls back; an interrupted apply is rolled back on next start.
* Logs: `%LOCALAPPDATA%\BLACK_CORE\logs\app.log`. No telemetry leaves the machine.

## Preview the UI in a browser (simulated data)
`cd web && python -m http.server 8765` → open `http://localhost:8765/index.html` (add `?admin=1` to simulate elevation). The real app never uses the simulator.

## Tests
`g++ -std=c++20 tests/json_test.cpp -o json_test && ./json_test` (JSON layer).

## Verification status — read this
Verified in the authoring environment: JSON unit tests run; all C++ translation units pass type-check against the Windows headers (MinGW) — `main.cpp` against a declaration stub of the WebView2 API only; UI exercised end-to-end in Chromium in simulator mode (apply/revert flow, modals, Thai/English, motion off, 1024×640 layout).
**Not** verified: an actual MSVC build, running on real Windows, real registry/power-plan writes, GPU counters on real hardware, WebView2 integration. Please run the checklist below on a test PC or VM before trusting it.

### First-run checklist (VM or test PC)
1. Build succeeds; exe launches; Overview shows real CPU/RAM/GPU values.
2. Apply "Game Mode" → Backup tab shows `applied` → Revert → registry value back to original.
3. Run as administrator → apply HAGS → reboot → revert → reboot.
4. Kill the process during an apply (Task Manager) → relaunch → history shows `rolled back`.
5. Network → run probe on each resolver.


## Roadmap (not implemented — and why)
* **NVIDIA profile / GPU power diagnostics** — needs NVAPI/NVML (vendor SDKs) and driver-specific testing.
* **CPU boost / CPU Sets / scheduling diagnostics** — read-only diagnostics via `GetSystemCpuSetInformation` and power-setting enumeration are feasible; not started.
* **DNS benchmark, TCP/IP, adapter optimisation** — must be measured per network; deliberately not shipped as blind tweaks.
* **Services manager + dependency detection** — high risk of breaking Windows; needs a dependency graph and an allowlist before any write path exists.
* **Full ADMX catalog / registry default database** — needs parsing of Microsoft ADMX files and a sourced defaults table.
* **Code signing, auto-update** — needs a certificate and a release server.

## Notes on this release
* `src/telemetry.hpp` and `CMakeLists.txt` were **corrupted inside the uploaded BLACK_CORE.rar** (0 bytes after extraction). They were **reconstructed** from the callers and from the CMake-generated `build/BLACK_CORE.vcxproj`. Compare them with your originals if you still have them.
* New C++ was type-checked with MinGW-w64 (`-fsyntax-only`, C++20). It has **not** been built with MSVC or run on Windows.
* `node tests/bench_test.js` — Benchmark Lab maths tests (pass).

## Launcher & auto-update (v0.3+)

`BLACK_CORE_Launcher.exe` is what the Start-menu / desktop shortcut starts. It checks for updates, installs them safely, then starts the app.

```
%LOCALAPPDATA%\Programs\BLACK_CORE\
  BLACK_CORE_Launcher.exe   launcher-web\        <- launcher (updated by re-running the installer)
  core\  BLACK_CORE.exe  web\  version.txt        <- the app (updated automatically)
  core.old\                                       <- previous version, kept for rollback
```

**Update pipeline** (every step must pass, otherwise nothing live is touched):
manifest download → **ECDSA P-256 signature** → version must be newer → payload download (HTTPS, GitHub hosts only) → **size + SHA-256** →
extract → **self-test of the new build** (`BLACK_CORE.exe --selftest`) → close the app gracefully (never killed) → swap `core` ↔ `core.old` →
self-test again → on any failure **automatic rollback**. A crash mid-swap is repaired on next launcher start.

### One-time setup
1. Create a **public** repo for releases (e.g. `BLACK_CORE_releases`). Source code can stay private.
2. `pwsh tools/new-signing-key.ps1` → put the **private** key in GitHub secret `UPDATE_SIGNING_KEY`, the **public** hex in `launcher/config.hpp` (`kPublicKeyXYHex`).
3. Set `kRepoOwner` / `kRepoName` in `launcher/config.hpp`.
4. In the source repo add secret `RELEASE_TOKEN` (fine-grained PAT, *Contents: write* on the releases repo) and variable `RELEASE_REPO` (`user/BLACK_CORE_releases`).
5. Release: bump `VERSION`, commit, `git tag v0.3.1 && git push origin v0.3.1`. The `release` workflow builds, tests, signs and publishes
   `BLACK_CORE_core_<ver>.zip`, `update-manifest.json`, `update-manifest.sig` and `BLACK_CORE_Setup_<ver>.exe`.

Until the key and repo are configured the launcher still starts the app, but **refuses to install anything** (fail closed).

### Known limits
- The launcher itself is not self-updating; a launcher change ships via the installer.
- The installer is per-user (so updates need no UAC prompt). The app asks for admin only when a tweak needs it. Anything writable by your user account can be replaced by malware running as you, so sign the binaries once you have a certificate.
- No Windows code-signing certificate yet: SmartScreen will warn on the installer.
