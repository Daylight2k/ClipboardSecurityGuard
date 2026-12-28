# Test Plan — Clipboard Security Guard

## 1. Automated Test Suites (CTest)

| Test Target | Scope |
|---|---|
| `phase0_unit_tests` | Path normalization, self process resolution, `ApprovalToken` lifecycle & invalidation |
| `phase0_win32_integration_tests` | Live Win32 `ClipboardListener` (`AddClipboardFormatListener`), live `WH_KEYBOARD_LL` install/uninstall, live `HWND` process resolution |
| `phase1_core_unit_tests` | CNG HMAC-SHA256 ephemeral keys, line-ending normalization, oversized/error fail-safe (Rule 11), `Logger` secret redaction, `AnalysisWorker` async cancellation |
| `phase2_detection_unit_tests` | All 15 local detectors, `Redactor`, `RiskEngine` scoring/caps, false-positive corpus, 1 MiB performance benchmark |
| `phase3_policy_storage_tests` | `TrustedAppStore` spoofing resistance, `PolicyEngine` full decision matrix, SQLite schema/migrations, `EventRepository` persistence & retention |
| `phase4_coordinator_integration_tests` | End-to-end `PasteCoordinator` flow: capture -> analyze -> paste intent -> confirm/cancel/invalidate/trust -> redacted SQLite event |
| `phase6_security_perf_tests` | Zero raw secret persistence audit across SQLite & log files, rapid clipboard churn stress test, typical (<50ms) and 1 MiB (<250ms Release) latency checks |

## 2. Manual Verification Matrix

See [PHASE0_SPIKE_REPORT.md](PHASE0_SPIKE_REPORT.md) for the interactive cross-application test matrix (Notepad, Windows Terminal, VS Code, Chrome/Edge, Word, File Explorer, Elevated app, RDP).
