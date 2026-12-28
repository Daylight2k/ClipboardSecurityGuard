# Clipboard Security Guard — Master Specification

**Version:** 1.0  
**Date:** 2026-12-28  
**Status:** Architecture baseline / implementation specification  
**Platform:** Windows 10 (22H2) and Windows 11, x64  
**Core:** C++20  
**UI:** Qt 6  
**Analysis:** Local-only, deterministic rules; no cloud or AI dependency

---

## 1. Product overview

Clipboard Security Guard (CSG) is a Windows desktop security utility that reduces accidental disclosure of sensitive information through copy/paste.

The application monitors clipboard changes, classifies copied content locally, tracks the application that owns the foreground input context, and applies policy when the user attempts to paste into an **external / non-trusted application**.

The product's primary goal is not to prevent copying. It is to prevent or warn about pasting potentially sensitive content into destinations that are not explicitly trusted.

### 1.1 Confirmed product decisions

| Decision | Chosen behavior |
|---|---|
| Dangerous content handling | **Confirm** — show a warning and let the user decide |
| Monitoring scope | **External** — protect paste into applications outside the trusted list |
| Analysis | **Local-only** — no content sent to a network service or AI |
| Core language | C++20 |
| UI framework | Qt 6 |
| Persistence | SQLite for settings metadata and event history; never store raw clipboard content by default |

### 1.2 Product principles

1. **Local-first:** clipboard content is analyzed on-device only.
2. **Fail safe, but do not destroy user data:** if the guard cannot reliably enforce a decision, it must not silently clear or overwrite the clipboard.
3. **Transparent decisions:** show why content was flagged and which rule matched, without exposing the full secret in notifications or logs.
4. **Low friction:** safe paste should remain effectively indistinguishable from normal Windows paste.
5. **Explicit trust:** trusted applications are configured by executable identity, not by window title alone.
6. **Honest enforcement:** the UI must distinguish between a detected paste attempt, a blocked paste, and an action that could not be reliably intercepted.

---

## 2. Scope

### 2.1 In scope for MVP

- Run in the Windows notification area (system tray).
- Start/stop monitoring from the tray menu.
- Detect clipboard updates containing supported text formats.
- Analyze clipboard text using local rules.
- Classify content into Safe, Warning, or Critical.
- Maintain a configurable trusted-application list.
- Detect paste-intent keyboard shortcuts in the foreground application.
- When flagged content is pasted into an external application, show a confirmation prompt.
- Allow the user to proceed once, cancel, or trust the destination application.
- Show a local event history with redacted details.
- Provide configurable rules, severity thresholds, and exclusions.
- Keep clipboard content out of logs by default.
- Provide clear status when enforcement is unavailable or uncertain.

### 2.2 Not in MVP

- Kernel-mode drivers.
- Enterprise endpoint management / central policy server.
- Network-based AI classification.
- Uploading clipboard content to any service.
- OCR of screenshots or clipboard images.
- Full inspection of arbitrary proprietary clipboard formats.
- Guaranteed prevention of paste through every application-specific API.
- Preventing screenshots, screen recording, manual retyping, or other exfiltration channels.
- Automatic modification of source files or clipboard content.
- Password-manager integration.
- Per-document classification based on enterprise labels, unless a later version adds an explicit integration.

### 2.3 Security boundary

CSG is a user-mode desktop utility. Windows does not provide a universal, supported user-mode callback that can veto every paste operation in every application. Keyboard hooks can detect common paste shortcuts but cannot guarantee coverage of application menus, automation, direct clipboard API reads, remote desktop paths, elevated processes, or custom input systems.

Therefore, MVP enforcement is **best-effort for common interactive paste paths**, not a security boundary equivalent to a managed DLP agent. The product must communicate this limitation accurately. A future enterprise-grade edition may require supported Windows Information Protection / Purview Endpoint DLP capabilities or a separately reviewed enforcement architecture.

---

## 3. Terminology

- **Clipboard item:** the current set of clipboard formats and associated data.
- **Clipboard snapshot:** a bounded, in-memory representation of supported clipboard content used for analysis.
- **Source application:** the foreground application when the clipboard content was copied, if reliably identified.
- **Destination application:** the foreground application receiving a paste-intent action.
- **Trusted application:** an executable identity explicitly permitted by the user or policy.
- **External application:** any destination not currently matched to the trusted-application list.
- **Rule:** a deterministic detector that identifies a sensitive pattern or context.
- **Finding:** a rule match with evidence metadata and confidence.
- **Risk score:** normalized score from 0 to 100 used to help classify a clipboard item.
- **Paste intent:** a detected common user action likely to request paste, such as Ctrl+V or Shift+Insert.
- **Confirmation:** an explicit user decision to allow or cancel a flagged paste attempt.
- **One-time allow:** an approval scoped to one paste attempt, not a permanent trust change.

---

## 4. High-level architecture

```text
+--------------------------------------------------------------+
|                    Clipboard Security Guard                  |
|                                                              |
|  +-------------------+       +-----------------------------+  |
|  | Qt Tray / UI      |<----->| Policy & Settings Service   |  |
|  +-------------------+       +-----------------------------+  |
|             |                              |                 |
|             v                              v                 |
|  +-------------------+       +-----------------------------+  |
|  | User Decision     |<----->| Risk / Rule Engine          |  |
|  | Coordinator       |       +-----------------------------+  |
|  +-------------------+                    ^                  |
|             ^                             |                  |
|             |                 +-----------------------------+|
|  +-------------------+        | Clipboard Snapshot Service  ||
|  | Paste Intent      |        +-----------------------------+|
|  | Monitor           |                    ^                  |
|  +-------------------+                    |                  |
|             ^                  +-----------------------------+|
|             |                  | Win32 Clipboard Listener    ||
|       Windows input            +-----------------------------+|
|                                                              |
|  +-------------------+       +-----------------------------+  |
|  | Process Identity  |       | SQLite Event / Settings DB  |  |
|  | Resolver          |       +-----------------------------+  |
|  +-------------------+                                       |
+--------------------------------------------------------------+
```

### 4.1 Components

#### A. Clipboard Monitor

Responsibilities:
- Register a hidden top-level window and call `AddClipboardFormatListener`.
- Receive `WM_CLIPBOARDUPDATE`.
- Debounce bursts of clipboard notifications.
- Read supported formats with bounded retries because another process may hold the clipboard open.
- Never hold the clipboard open longer than necessary.
- Publish a new clipboard snapshot to the analysis pipeline.
- Detect clipboard ownership / sequence changes where possible.

Implementation notes:
- Use `GetClipboardSequenceNumber` to correlate updates.
- Open the clipboard with bounded retry/backoff.
- Support `CF_UNICODETEXT` first.
- Optionally support `CF_TEXT` as a fallback.
- Detect the presence of `CF_HDROP`, `CF_BITMAP`, `CF_DIB`, `HTML Format`, and RTF, but MVP may classify these as unsupported or metadata-only.
- Do not silently convert rich formats in a way that changes paste behavior.
- Avoid retaining clipboard content longer than required for analysis and pending confirmation.

#### B. Clipboard Snapshot Service

Responsibilities:
- Extract supported content into an immutable, short-lived snapshot.
- Enforce maximum byte and character limits.
- Normalize line endings and Unicode safely for analysis without changing the real clipboard.
- Track format list, sequence number, timestamp, and source process metadata if available.
- Provide a content fingerprint for correlating an approval with the exact clipboard version.

Recommended snapshot fields:
- `sequence_number`
- `captured_at_utc`
- `format_flags`
- `text_length`
- `content_hash` (keyed HMAC preferred over plain hash for low-entropy content)
- `source_process_id` (nullable)
- `source_executable_path` (nullable)
- `analysis_status`
- `risk_level`
- `risk_score`
- `findings[]`

Raw text should be held only in memory and should be released after analysis or when the clipboard sequence changes. Do not persist it.

#### C. Rule Engine

Responsibilities:
- Run deterministic local detectors.
- Return findings with rule ID, severity, confidence, evidence span, and safe display label.
- Avoid returning full matched secret values to the UI.
- Support enabled/disabled rules and user-configurable thresholds.
- Complete analysis within a small latency budget.

#### D. Risk Engine

Responsibilities:
- Aggregate findings.
- Apply severity precedence and contextual modifiers.
- Produce `Safe`, `Warning`, or `Critical`.
- Explain the decision in a concise form.
- Prevent multiple low-confidence findings from automatically being treated as a confirmed secret without a documented scoring policy.

#### E. Process Identity Resolver

Responsibilities:
- Resolve the foreground window to a process ID using `GetForegroundWindow` and `GetWindowThreadProcessId`.
- Resolve executable path using a safe process query, with permission/error handling.
- Prefer executable identity over window title.
- Optionally use signer/publisher information in a later version.
- Handle packaged applications and paths that are not accessible.
- Never treat a process as trusted solely because its display name matches.

Trusted-application matching order:
1. Exact executable path, normalized and case-insensitive.
2. Optional publisher/signature identity in a later release.
3. Optional package family name for packaged applications.

If identity cannot be resolved, treat the destination as **unknown**, and apply the configured unknown-destination policy. Recommended default: treat unknown as external.

#### F. Paste Intent Monitor

Responsibilities:
- Detect common paste shortcuts in the foreground desktop session.
- Track key-down events and modifiers without collecting general keystroke content.
- Recognize at minimum:
  - `Ctrl+V`
  - `Shift+Insert`
- Avoid triggering on the application's own UI and confirmation dialog.
- Resolve destination process immediately before policy evaluation.
- Correlate paste intent with the latest clipboard snapshot and sequence number.

Important:
- A low-level keyboard hook is not a universal paste interceptor.
- Do not log arbitrary key presses.
- Do not capture typed text.
- Keep the hook callback minimal; enqueue work to a worker thread.
- Use a timeout and fail-open / fail-visible policy if the UI cannot respond.
- Consider Raw Input or application-specific mechanisms only if justified by testing; do not claim universal coverage.

#### G. Decision Coordinator

Responsibilities:
- Determine whether the destination is trusted or external.
- Check clipboard risk level and policy.
- Display confirmation for flagged content pasted into external destinations.
- Scope approval to the exact clipboard sequence, destination process, and one paste attempt.
- Expire pending decisions quickly.
- Prevent stale approvals from applying after clipboard content changes.
- Ensure the prompt itself does not become a trusted destination accidentally.

#### H. Qt UI

Responsibilities:
- System tray icon and menu.
- Status indicator: Monitoring, Paused, Degraded, or Error.
- Confirmation dialog.
- Settings pages.
- Rule management.
- Trusted-app management.
- Event history.
- Diagnostics and test mode.

#### I. Storage Service

Responsibilities:
- Persist settings, trusted applications, rule configuration, and redacted events.
- Use SQLite with schema versioning and migrations.
- Never store raw clipboard text by default.
- Use transactions and safe database access.
- Provide a retention policy for event history.

---

## 5. Risk classification

### 5.1 Levels

| Level | Default score | Meaning | External paste behavior |
|---|---:|---|---|
| Safe | 0–29 | No meaningful sensitive pattern detected | Allow |
| Warning | 30–69 | Possible internal or identifying information | Confirm |
| Critical | 70–100 | Strong match for a credential or high-impact secret | Confirm with prominent warning |

The selected product behavior is **confirm**, so Critical is not automatically blocked in the baseline policy. The dialog must make the risk unmistakable and require an explicit decision. A future policy option may disable “allow once” for Critical, but it must not be the default unless explicitly configured.

### 5.2 Example rule catalog

| Rule ID | Detector | Default severity | Notes |
|---|---|---|---|
| `SECRET_GENERIC_API_KEY` | Common API-key shapes | Critical | Require adequate token length and context |
| `SECRET_BEARER_TOKEN` | Bearer authorization token | Critical | Redact token in UI |
| `SECRET_PRIVATE_KEY` | PEM private-key header | Critical | High-confidence match |
| `SECRET_PASSWORD_ASSIGNMENT` | Password/secret assignment | Critical | Context-aware; avoid matching ordinary prose |
| `SECRET_CLOUD_CREDENTIAL` | Known cloud credential formats | Critical | Keep patterns versioned |
| `SECRET_JWT` | JWT-like three-part token | Warning/Critical | Raise severity with context |
| `INTERNAL_IP` | RFC1918 IPv4 / selected private IPv6 ranges | Warning | IP alone is not necessarily secret |
| `INTERNAL_HOSTNAME` | Configured internal DNS suffixes | Warning | User-configurable suffix list |
| `INTERNAL_URL` | Configured internal domains / intranet URL | Warning | Avoid treating every localhost URL as sensitive |
| `SOURCE_CONFIDENTIAL_MARKER` | `CONFIDENTIAL`, `INTERNAL ONLY`, configured labels | Warning/Critical | Configurable marker list |
| `PERSONAL_DATA_EMAIL` | Email address | Warning | Context-dependent; avoid blanket critical |
| `PERSONAL_DATA_PHONE` | Phone-like pattern | Warning | Locale-aware; false positives expected |
| `DATABASE_CONNECTION_STRING` | Connection URI with embedded credentials | Critical | Redact username/password |
| `SSH_PRIVATE_KEY` | SSH private key block | Critical | High confidence |
| `CODE_REPOSITORY_PATH` | Configured internal source paths | Warning | Requires user-defined roots |

### 5.3 Scoring model

Recommended baseline:
- High-confidence credential match: score 90–100.
- Private key or database URI with embedded password: score 95–100.
- Generic token match with strong context: score 75–90.
- Internal host/domain match: score 35–55.
- Private IP alone: score 30–40.
- Confidential marker: score 45–70 depending on configured label.
- Personal data match: score 30–60 depending on context and quantity.

Aggregation:
- Use the highest individual finding as the primary score.
- Add a small bounded contextual increment for independent corroborating findings.
- Cap at 100.
- Do not sum every regex match without bounds; repeated matches in a large log should not inflate the score arbitrarily.
- Critical findings take precedence over Warning findings.

### 5.4 Confidence and false positives

Every detector must return:
- `confidence`: low / medium / high.
- `severity`: warning / critical.
- `reason_code`.
- `display_message`.
- `redacted_preview` (optional, never the full secret).
- `start_offset` and `end_offset` only in memory.

The UI should say “Possible API key detected” rather than “API key confirmed” unless the detector has strong evidence.

### 5.5 Sensitive data redaction

Examples:
- `sk-abc...xyz` → `sk-••••••••xyz`
- `password=supersecret` → `password=••••••••`
- Private-key block → `[PRIVATE KEY CONTENT REDACTED]`

Never show the complete matched secret in:
- Toast notifications.
- Event history.
- Application logs.
- Crash reports.
- Diagnostic exports.

---

## 6. External application policy

### 6.1 Trusted-app list

The user can add/remove trusted applications. The default list should be empty or include only CSG itself. Do not automatically trust all applications signed by Microsoft.

Each entry:
- Display name.
- Executable path.
- Optional file identity metadata.
- Added timestamp.
- User note.
- Enabled state.

The UI must warn that trusting an application allows flagged clipboard content to be pasted there without a confirmation prompt.

### 6.2 External destination behavior

| Clipboard risk | Destination | Behavior |
|---|---|---|
| Safe | Trusted | Allow |
| Safe | External | Allow |
| Warning | Trusted | Allow; optionally record redacted event |
| Warning | External | Confirm |
| Critical | Trusted | Allow under user-configured trust policy |
| Critical | External | Confirm prominently |
| Any flagged | Unknown destination | Treat as external by default |

### 6.3 Confirmation dialog

The dialog should contain:
- Severity and risk score.
- Destination application name and executable.
- Detection reasons, not raw secret values.
- A short redacted preview where useful.
- Buttons:
  - **Allow this paste once**
  - **Cancel paste**
  - Optional **Trust this application…** as a separate, deliberate action.

Do not combine “Allow once” and “Trust application” into one button.

Approval validity:
- Exact clipboard sequence number.
- Exact content fingerprint.
- Exact destination process identity.
- One paste attempt.
- Short expiry (recommended 5 seconds).
- Invalidate immediately when clipboard changes or destination changes.

If the user chooses Allow once, the system should permit the pending common paste shortcut to continue only if the chosen enforcement mechanism can do so safely. Otherwise it must explain that it can only record the approval and cannot guarantee interception of that paste path.

### 6.4 Important implementation constraint

A standard low-level keyboard hook can observe a shortcut and may suppress the shortcut, but implementing a reliable modal “pause, ask, then replay” flow is complex and can cause missed or duplicated input. Sending synthetic Ctrl+V after approval can behave differently across apps and may be blocked by UIPI or application behavior.

Recommended MVP approach:
1. Detect common paste intent.
2. For a flagged external destination, suppress the original shortcut where the hook can safely do so.
3. Show the confirmation UI.
4. On approval, issue one controlled paste attempt only where supported and tested.
5. On cancel, do not issue paste.
6. If the destination or input path cannot be controlled reliably, show a clear “monitor-only / enforcement unavailable” state rather than claiming it was blocked.

The engineering spike in Section 15 must validate this before the product promises blocking.

---

## 7. Clipboard format support

### 7.1 MVP support

| Format | MVP behavior |
|---|---|
| `CF_UNICODETEXT` | Full local text analysis |
| `CF_TEXT` | Decode fallback and analyze |
| HTML Format | Detect presence; optional bounded extraction in later MVP milestone |
| RTF | Detect presence; optional bounded extraction in later milestone |
| `CF_HDROP` | Metadata-only; do not read file contents |
| Bitmap / DIB | Detect presence; no OCR in MVP |
| Unknown custom formats | Metadata-only |

### 7.2 Bounds and robustness

- Configurable maximum text size; default 1 MiB.
- Reject or mark oversized content as `Unsupported/TooLarge`, not Safe.
- Avoid unbounded allocations.
- Handle invalid Unicode and malformed format data.
- Do not block the UI thread while reading or analyzing clipboard content.
- Use cancellation when the clipboard sequence changes during analysis.
- Treat clipboard read failure as `Unknown`, not Safe.

---

## 8. User experience and screens

### 8.1 Tray menu

- Open dashboard.
- Monitoring: On / Pause.
- Recent alert.
- Trusted applications.
- Settings.
- Exit.

### 8.2 Dashboard

Show:
- Monitoring status.
- Last clipboard analysis time.
- Current clipboard risk level (without revealing content).
- Number of Warning and Critical detections today.
- Recent redacted events.
- Quick access to trusted apps and rules.

### 8.3 Confirmation dialog

Suggested copy:

**Critical — Sensitive content may be pasted**

“Clipboard content appears to contain a credential or other sensitive information. The destination application is not trusted.”

Show:
- Destination: `app.exe`
- Findings: `Possible access token`, `Internal hostname`
- Preview: `token=••••••••9xQ`

Actions:
- `Allow this paste once`
- `Cancel`
- `Trust this application…`

### 8.4 Settings

Sections:
1. General.
2. Monitoring and enforcement.
3. Trusted applications.
4. Detection rules.
5. Internal domains and network ranges.
6. Notifications.
7. History and retention.
8. Diagnostics.

### 8.5 Accessibility

- Keyboard navigable.
- High-contrast friendly.
- Clear severity text in addition to color.
- Screen-reader labels for buttons and severity.
- Confirmation must not rely on color alone.

---

## 9. Data model and SQLite schema

### 9.1 Tables

#### `app_settings`
- `key TEXT PRIMARY KEY`
- `value_json TEXT NOT NULL`
- `updated_at TEXT NOT NULL`

#### `trusted_apps`
- `id INTEGER PRIMARY KEY`
- `display_name TEXT NOT NULL`
- `executable_path TEXT NOT NULL`
- `normalized_path TEXT NOT NULL UNIQUE`
- `enabled INTEGER NOT NULL`
- `note TEXT`
- `created_at TEXT NOT NULL`
- `updated_at TEXT NOT NULL`

#### `detection_rules`
- `rule_id TEXT PRIMARY KEY`
- `name TEXT NOT NULL`
- `description TEXT NOT NULL`
- `severity TEXT NOT NULL`
- `enabled INTEGER NOT NULL`
- `threshold INTEGER NOT NULL`
- `config_json TEXT NOT NULL`
- `updated_at TEXT NOT NULL`

#### `security_events`
- `id INTEGER PRIMARY KEY`
- `created_at TEXT NOT NULL`
- `event_type TEXT NOT NULL`
- `risk_level TEXT NOT NULL`
- `risk_score INTEGER NOT NULL`
- `destination_name TEXT`
- `destination_executable TEXT`
- `rule_ids_json TEXT NOT NULL`
- `decision TEXT`
- `content_fingerprint TEXT`
- `clipboard_sequence INTEGER`
- `details_redacted TEXT`
- `enforcement_status TEXT NOT NULL`

Do not store clipboard raw text, full tokens, passwords, private keys, or full matched values.

#### `schema_version`
- `version INTEGER NOT NULL`

### 9.2 Retention

Default: 30 days of redacted event history. User can choose 7, 30, 90 days, or disable history. Provide a “Clear history” action.

### 9.3 Database security

- Store database under `%LOCALAPPDATA%\\ClipboardSecurityGuard\\`.
- Restrict directory/file ACLs to the current user and SYSTEM where practical.
- Use SQLite parameterized statements.
- Do not put secrets in SQL query strings.
- Consider DPAPI for sensitive configuration values if any are introduced later.
- The MVP should not need to store secrets at all.

---

## 10. Configuration

Example `settings.json`:

```json
{
  "general": {
    "start_with_windows": true,
    "start_monitoring": true,
    "show_tray_notifications": true
  },
  "policy": {
    "scope": "external",
    "unknown_destination_is_external": true,
    "warning_action": "confirm",
    "critical_action": "confirm",
    "approval_ttl_ms": 5000,
    "approval_scope": "single_paste"
  },
  "analysis": {
    "mode": "local",
    "max_text_bytes": 1048576,
    "safe_max_score": 29,
    "warning_max_score": 69
  },
  "history": {
    "enabled": true,
    "retention_days": 30,
    "store_raw_clipboard": false
  },
  "rules": {
    "SECRET_PRIVATE_KEY": true,
    "SECRET_BEARER_TOKEN": true,
    "SECRET_GENERIC_API_KEY": true,
    "INTERNAL_IP": true,
    "INTERNAL_HOSTNAME": true
  }
}
```

Configuration must be validated on load. Unknown keys should be ignored safely or preserved for forward compatibility. Invalid values should fall back to documented defaults and be reported in diagnostics.

---

## 11. C++20 project structure

```text
ClipboardSecurityGuard/
├── CMakeLists.txt
├── CMakePresets.json
├── README.md
├── LICENSE
├── docs/
│   ├── MASTER_SPEC.md
│   ├── SECURITY_MODEL.md
│   ├── THREAT_MODEL.md
│   └── TEST_PLAN.md
├── resources/
│   ├── icons/
│   └── rules/
├── src/
│   ├── app/
│   │   ├── main.cpp
│   │   ├── Application.cpp
│   │   └── Application.h
│   ├── platform/
│   │   └── windows/
│   │       ├── ClipboardListener.cpp
│   │       ├── ClipboardListener.h
│   │       ├── KeyboardHook.cpp
│   │       ├── KeyboardHook.h
│   │       ├── ForegroundProcessResolver.cpp
│   │       └── ForegroundProcessResolver.h
│   ├── clipboard/
│   │   ├── ClipboardSnapshot.cpp
│   │   ├── ClipboardSnapshot.h
│   │   ├── ClipboardReader.cpp
│   │   └── ClipboardReader.h
│   ├── analysis/
│   │   ├── RuleEngine.cpp
│   │   ├── RuleEngine.h
│   │   ├── RiskEngine.cpp
│   │   ├── RiskEngine.h
│   │   ├── Redactor.cpp
│   │   ├── Redactor.h
│   │   └── rules/
│   ├── policy/
│   │   ├── PolicyEngine.cpp
│   │   ├── PolicyEngine.h
│   │   ├── TrustedAppStore.cpp
│   │   └── TrustedAppStore.h
│   ├── enforcement/
│   │   ├── PasteCoordinator.cpp
│   │   ├── PasteCoordinator.h
│   │   ├── ApprovalToken.cpp
│   │   └── ApprovalToken.h
│   ├── storage/
│   │   ├── Database.cpp
│   │   ├── Database.h
│   │   ├── EventRepository.cpp
│   │   └── EventRepository.h
│   ├── ui/
│   │   ├── TrayController.cpp
│   │   ├── TrayController.h
│   │   ├── DashboardWindow.cpp
│   │   ├── ConfirmationDialog.cpp
│   │   ├── SettingsWindow.cpp
│   │   └── HistoryWidget.cpp
│   └── common/
│       ├── Types.h
│       ├── Logger.cpp
│       ├── Logger.h
│       └── Constants.h
├── tests/
│   ├── unit/
│   ├── integration/
│   ├── windows/
│   └── testdata/
└── packaging/
    ├── installer/
    └── app.manifest
```

### 11.1 Build requirements

- CMake 3.25+.
- C++20 compiler: Visual Studio 2022 / MSVC.
- Qt 6 (Widgets; optionally Network is not needed).
- SQLite.
- GoogleTest or Catch2.
- Windows SDK compatible with supported OS versions.
- CI builds for Debug and Release x64.

Prefer RAII wrappers for Win32 handles, clipboard access, process handles, hooks, and database connections. Avoid raw owning pointers.

---

## 12. Threading model

- **UI thread:** Qt windows, tray, user interactions only.
- **Clipboard listener thread:** owns the listener window/message loop.
- **Analysis worker:** snapshot parsing, rule evaluation, scoring, redaction.
- **Paste-intent hook thread/callback:** minimal work only; no UI, database, regex, or blocking calls.
- **Storage worker:** asynchronous writes for redacted event records.

Use Qt signals/slots or a thread-safe message queue to communicate. Define clear ownership and cancellation semantics. Do not access Qt widgets from worker threads.

---

## 13. Security and privacy requirements

### 13.1 Data handling

- No network requests in the analysis pipeline.
- No telemetry containing clipboard content.
- No raw clipboard content in logs or crash dumps.
- Redact findings before persistence.
- Clear transient buffers after analysis where practical.
- Avoid copying clipboard content into the confirmation dialog's accessible text or diagnostic logs.
- Do not retain clipboard content after the user decision.
- Provide an option to disable event history.

### 13.2 Threat model

Protects against:
- Accidental paste of credentials into an untrusted browser, chat, issue tracker, or other application.
- Accidental disclosure of configured internal hostnames, paths, or labels.
- Human mistakes involving common paste shortcuts.

Does not fully protect against:
- Malware running as the user.
- A malicious process reading the clipboard directly.
- Applications bypassing keyboard shortcuts and reading the clipboard API.
- Privileged or elevated processes outside the hook's reach.
- Remote desktop / virtualized input and clipboard redirection.
- Screenshots, file uploads, drag-and-drop, manual retyping, or other channels.
- A user intentionally approving a dangerous paste.
- Clipboard managers that independently capture clipboard history.

### 13.3 Tamper and integrity considerations

- Run as a standard user; do not request administrator rights for normal operation.
- Sign release binaries and installer.
- Verify trusted executable paths and avoid trusting writable temporary directories.
- Protect settings from accidental corruption.
- Do not expose a local IPC endpoint without authentication and access controls.
- If a helper process is introduced, authenticate IPC and validate all messages.
- Provide a visible degraded state if the hook or listener stops.

---

## 14. Error handling and fail behavior

| Failure | Required behavior |
|---|---|
| Clipboard cannot be opened | Mark snapshot unknown; retry bounded times |
| Clipboard content too large | Mark unsupported/unknown; never classify as Safe |
| Foreground process unresolved | Treat destination as external |
| Rule engine exception | Mark analysis failed; do not claim Safe |
| UI unavailable during flagged paste | Do not silently claim it was blocked; use documented fail policy |
| Hook installation fails | Show degraded / monitor-only state |
| Database unavailable | Continue monitoring if possible; keep no raw content; report history unavailable |
| Clipboard changes during prompt | Invalidate approval and close/re-evaluate |
| Destination changes during prompt | Invalidate approval |
| App exits while approval pending | Cancel pending approval; do not replay paste |

Default operational policy:
- Safe content: allow normal use.
- Warning/Critical with known external destination: request confirmation when enforcement path is available.
- If enforcement is unavailable: show a clear warning notification and mark the event as **not enforced**. Do not claim that paste was blocked.

---

## 15. Engineering spike: validate paste enforcement first

This is the highest-risk technical area and must be proven before building the full UI.

### 15.1 Prototype goals

Build a small C++ test application that:
1. Monitors clipboard updates.
2. Detects Ctrl+V and Shift+Insert.
3. Resolves the foreground process.
4. Suppresses a paste shortcut in a controlled test.
5. Shows a confirmation dialog.
6. Tests allow-once and cancel behavior.
7. Confirms no duplicate paste occurs.
8. Confirms the original clipboard content remains unchanged.

### 15.2 Test matrix

Test at minimum:
- Notepad.
- Windows Terminal.
- Visual Studio Code.
- Chrome / Edge.
- Microsoft Word or another rich-text editor.
- File Explorer path field.
- Elevated application.
- Remote Desktop session.
- App launched as administrator.
- Applications with custom paste handling.

### 15.3 Acceptance gate

Do not advertise “blocks paste” as a general guarantee until:
- The original shortcut can be reliably suppressed in supported scenarios.
- Allow-once does not duplicate paste.
- Cancel does not paste.
- Clipboard changes invalidate pending approval.
- Switching destination invalidates pending approval.
- Hook failure is visible.
- No deadlocks or noticeable input lag occur.

If the prototype cannot safely replay the paste, revise MVP to **warn-before-paste for supported shortcuts** and explicitly document unsupported paths. Do not use clipboard clearing as a workaround.

---

## 16. Performance targets

| Metric | Target |
|---|---:|
| Idle CPU | Near 0%; target under 0.5% average |
| Idle memory | Under 80 MiB target |
| Simple text analysis | Under 50 ms for typical clipboard text |
| 1 MiB text analysis | Under 250 ms target on reference PC |
| Clipboard listener reaction | Under 100 ms typical |
| UI prompt display | Under 200 ms after decision request |
| Hook callback work | Minimal; no allocations-heavy analysis |
| Network usage | Zero for core functionality |

Targets are engineering goals, not guarantees across all hardware.

---

## 17. Testing strategy

### 17.1 Unit tests

- Each detector: positive, negative, edge cases.
- Unicode and malformed input.
- Risk score aggregation.
- Redaction.
- Rule configuration.
- Trusted-app matching.
- Approval token scope and expiry.
- Clipboard sequence invalidation.

### 17.2 Integration tests

- Clipboard update to snapshot.
- Snapshot to rule engine.
- Findings to risk classification.
- Destination identity to policy.
- Policy to confirmation dialog.
- User decision to one-time approval.
- SQLite event persistence with redacted fields only.

### 17.3 Security tests

- Verify no raw clipboard content in logs or database.
- Verify secrets do not appear in crash diagnostics.
- Test malformed / oversized clipboard payloads.
- Test rapid clipboard changes.
- Test process exit during pending prompt.
- Test hook failure and restart.
- Test untrusted executable spoofing / path replacement.
- Test concurrent clipboard access by other processes.

### 17.4 False-positive tests

Maintain a versioned corpus of:
- Normal source code.
- Documentation.
- Example tokens and placeholders.
- Realistic log samples with redacted data.
- Internal hostnames and IPs.
- Ordinary email addresses and phone-like strings.

Do not put production secrets in the test corpus.

---

## 18. Implementation roadmap

### Phase 0 — Feasibility spike
- Win32 clipboard listener.
- Clipboard text reader.
- Foreground process resolver.
- Keyboard hook prototype.
- Suppress / allow / cancel proof of concept.
- Test matrix and written limitations.

**Exit criterion:** enforcement behavior is understood and the MVP promise is technically honest.

### Phase 1 — Core foundation
- CMake C++20 project.
- RAII Win32 wrappers.
- Clipboard snapshot model.
- Worker queue and cancellation.
- Local logger with redaction.
- Unit-test framework.

### Phase 2 — Local detection
- Rule interface.
- Initial secret detectors.
- Internal IP / hostname / URL rules.
- Risk scoring and redaction.
- Test corpus and false-positive tuning.

### Phase 3 — Policy and process identity
- Trusted-app database.
- Destination resolver.
- External/unknown policy.
- Settings persistence.
- One-time approval token model.

### Phase 4 — Enforcement and UI
- Tray app.
- Confirmation dialog.
- Allow once / cancel.
- Pending approval expiry.
- Degraded state and diagnostics.
- Enforcement integration only for validated paths.

### Phase 5 — History and settings
- Dashboard.
- Rule editor.
- Trusted-app manager.
- Redacted event history.
- Retention and clear-history controls.

### Phase 6 — Hardening and release
- Security review.
- Performance profiling.
- Installer and auto-start.
- Code signing.
- Compatibility testing.
- User documentation.

---

## 19. MVP acceptance criteria

The MVP is ready when all of the following are true:

1. App starts and runs in the Windows tray.
2. Clipboard text changes are detected reliably in supported formats.
3. Clipboard text is analyzed locally with no network dependency.
4. Safe, Warning, and Critical classifications are generated.
5. The user can configure internal domains, labels, and detection rules.
6. Trusted apps are matched by executable identity, not title alone.
7. External and unknown destinations follow the configured policy.
8. Warning and Critical paste intents trigger a confirmation flow on validated paths.
9. Allow-once approval is limited to one clipboard version and one destination.
10. Cancel does not intentionally issue a paste.
11. Clipboard content is never stored raw in SQLite or logs.
12. The app clearly reports unsupported or unenforced cases.
13. The application does not create noticeable input lag in normal use.
14. Automated unit and integration tests pass.
15. Documentation explains the limitations of user-mode paste interception.

---

## 20. Future enhancements

- HTML and RTF content extraction.
- OCR for image clipboard content, fully local.
- File-content scanning for copied files, opt-in only.
- Publisher-based trust rules.
- Per-application policy profiles.
- Clipboard history integration with redaction.
- Enterprise policy import/export.
- Signed rule packs.
- Windows endpoint DLP integration.
- Optional local ML classifier, disabled by default and never network-backed.
- Multi-monitor and remote-session UX improvements.

---

## 21. Non-negotiable implementation rules for AI coding agents

1. Read this entire Master Spec before changing code.
2. Inspect the existing repository and report its current structure before implementation.
3. Do not assume universal paste interception is possible.
4. Implement Phase 0 first; do not build the complete UI before enforcement feasibility is proven.
5. Use C++20 for all core logic.
6. Use Qt 6 only for desktop UI; keep the security engine independent of Qt widgets.
7. Keep Win32-specific code behind platform interfaces.
8. Use RAII for all owned resources.
9. Never store raw clipboard content in persistent storage.
10. Never send clipboard data to external APIs, telemetry, or AI.
11. Never classify an analysis failure or unsupported payload as Safe.
12. Never trust an application by window title alone.
13. Never reuse a one-time approval after clipboard or destination changes.
14. Never claim a paste was blocked unless the enforcement layer confirms the relevant path was suppressed.
15. Write tests alongside each detector and policy rule.
16. Keep UI responsive; do not run clipboard reads, regex analysis, or database work on the UI thread.
17. Document every known enforcement limitation.
18. Prefer small, reviewable implementation steps and compile/test after each phase.

---

## 22. Final architecture decision

**Clipboard Security Guard** will be a Windows user-mode desktop application built with **C++20 + Win32 API + Qt 6**, using **local deterministic content analysis** and an **external-application confirmation policy**.

Its central workflow is:

1. Detect clipboard content.
2. Analyze supported content locally.
3. Classify the risk.
4. Identify the foreground destination when a common paste intent occurs.
5. If the destination is external and the content is Warning/Critical, request explicit confirmation.
6. Permit or cancel only where the paste path has been technically validated.
7. Record a redacted event without persisting the clipboard payload.

The first implementation milestone is the enforcement feasibility spike. This is essential: the product must not promise complete DLP-style protection when a normal user-mode application cannot guarantee interception of every paste route.
