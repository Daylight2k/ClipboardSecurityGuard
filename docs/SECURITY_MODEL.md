# Security Model — Clipboard Security Guard

**Version:** 1.0  
**Platform:** Windows 10 (22H2) / Windows 11 x64 (Standard User)

---

## 1. Core Security Guarantees

1. **Local-only analysis:** All clipboard parsing, pattern detection, scoring, and redaction execute locally in C++20. Zero network sockets, HTTP clients, telemetry endpoints, or cloud AI services are used.
2. **No raw clipboard persistence:** Clipboard text is held transiently in memory during analysis and scrubbed with `SecureZeroMemory` immediately after analysis. SQLite (`security_events`) and log files (`csg.log`) store only redacted summaries, rule IDs, and keyed HMAC-SHA256 digests.
3. **Keyed session fingerprinting:** Each process run generates a 256-bit ephemeral key via Windows CNG (`BCryptGenRandom`) for HMAC-SHA256 content correlation, preventing offline dictionary reversal of low-entropy clipboard items.
4. **Fail-safe classification:** Oversized payloads (> 1 MiB), unsupported formats (images, HDROP), clipboard read failures, and detector exceptions are never classified as `Safe`.
5. **Executable-identity trust:** Trusted applications are matched strictly by normalized executable path (`QueryFullProcessImageNameW`), never by window title or display name alone.
6. **Scoped one-time approval:** Every user confirmation generates an `ApprovalToken` bound to exact clipboard sequence number, HMAC fingerprint, destination PID/executable/HWND, single use, and a configurable TTL (default 30s). Any clipboard or focus change invalidates the token immediately.
7. **Standard-user execution:** Manifest specifies `asInvoker`; CSG does not request Administrator privileges.

---

## 2. Explicit Enforcement Boundary

CSG is a user-mode desktop utility, **not** a kernel-mode or enterprise Endpoint DLP agent.

- **Protected paths:** Common interactive keyboard paste shortcuts (`Ctrl+V`, `Shift+Insert`) into standard-user external applications.
- **Unenforced / limited paths:** Right-click context menus, application Edit -> Paste menus, direct `GetClipboardData` API reads, elevated (Administrator) target windows blocked by UIPI, remote desktop (RDP) clipboard redirection, drag-and-drop, and screenshots.
- **Honest status reporting:** If `WH_KEYBOARD_LL` fails to install, CSG enters a visible `Degraded / Monitor-Only` state and records `MonitorOnlyHookUnavailable` instead of claiming pastes were blocked.
