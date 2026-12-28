# Clipboard Security Guard (CSG)

Local-only Windows desktop security utility written in **C++20 + Win32 API + Qt 6** that reduces accidental disclosure of sensitive information through copy/paste into external (non-trusted) applications.

## Architecture & Implemented Phases

- **Phase 0 — Feasibility Spike:** `csg_phase0_spike.exe` + [PHASE0_SPIKE_REPORT.md](docs/PHASE0_SPIKE_REPORT.md).
- **Phase 1 — Core Foundation:** RAII Win32 wrappers, `ClipboardSnapshotService` with Windows CNG ephemeral-key HMAC-SHA256 + `SecureZeroMemory` scrubbing, latest-wins `AnalysisWorker` with cancellation, defensive redacting `Logger`.
- **Phase 2 — Local Detection:** `Redactor`, `RuleEngine` (15 deterministic local detectors with placeholder/false-positive filtering), `RiskEngine` (0–100 scoring, Safe / Warning / Critical).
- **Phase 3 — Policy & SQLite Storage:** `TrustedAppStore` (strict normalized executable path matching, never window title), `PolicyEngine`, SQLite `Database` with schema migrations, `EventRepository` (redacted events only, retention & clear history).
- **Phase 4 & 5 — Enforcement & Qt 6 UI:** `PasteCoordinator`, `ApprovalToken` (single-use, 30s default TTL, sequence/destination invalidation), `TrayController`, `ConfirmationDialog`, `DashboardWindow`, `HistoryWidget`, `SettingsWindow` (English / Tiếng Việt / 한국어 UI, Windows startup toggle & local test sandbox), custom Windows `.ico` taskbar/executable logo.
- **Phase 6 — Hardening & Verification:** `packaging/app.manifest` (`asInvoker`, PerMonitorV2 DPI), [SECURITY_MODEL.md](docs/SECURITY_MODEL.md), [THREAT_MODEL.md](docs/THREAT_MODEL.md), [TEST_PLAN.md](docs/TEST_PLAN.md), zero-secret persistence audit & performance tests.

## Building & Running Tests

From a Visual Studio 2022 x64 Developer Command Prompt:

```powershell
# Debug build & all 7 automated test suites
cmake --preset windows-x64-debug
cmake --build --preset windows-x64-debug
ctest --preset windows-x64-debug --output-on-failure

# Release build & all 7 automated test suites
cmake --preset windows-x64-release
cmake --build --preset windows-x64-release
ctest --preset windows-x64-release --output-on-failure
```

## Running the Application

```powershell
# Launch in system tray
.\build\release\ClipboardSecurityGuard.exe

# Launch and open the Dashboard immediately
.\build\release\ClipboardSecurityGuard.exe --show-dashboard
```

> **Note on user-mode limitations:** Best-effort paste interception covers common keyboard shortcuts (`Ctrl+V`, `Shift+Insert`) in standard-user applications. See [SECURITY_MODEL.md](docs/SECURITY_MODEL.md) and [PHASE0_SPIKE_REPORT.md](docs/PHASE0_SPIKE_REPORT.md) for documented limitations (context menus, UIPI/elevated apps, RDP).
