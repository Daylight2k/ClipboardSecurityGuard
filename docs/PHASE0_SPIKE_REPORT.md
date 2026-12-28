# Phase 0 — Feasibility Spike Report & Test Matrix

**Date:** 2026-12-28  
**Binary:** `build/debug/csg_phase0_spike.exe`  
**Reference:** `Clipboard_Security_Guard_Master_Spec.md` (Section 15 & Section 18)

---

## 1. What Phase 0 Implements

- **Clipboard monitor (`ClipboardListener`):** Hidden top-level Win32 window registered with `AddClipboardFormatListener`, debouncing `WM_CLIPBOARDUPDATE` bursts, reading `CF_UNICODETEXT` (with `CF_TEXT` fallback) using bounded retries and a 1 MiB max size limit, and detecting `HTML Format`, `Rich Text Format`, `CF_HDROP`, and image formats without modifying or clearing the clipboard.
- **Process identity resolver (`ForegroundProcessResolver`):** Resolves `GetForegroundWindow()` -> PID -> `QueryFullProcessImageNameW` via RAII handles, normalizing executable paths case-insensitively. Detects `ERROR_ACCESS_DENIED` (e.g., elevated target windows) and marks destination as unknown rather than trusting window titles.
- **Keyboard hook (`KeyboardHook`):** `WH_KEYBOARD_LL` detecting `Ctrl+V` and `Shift+Insert` only. Minimal non-blocking hook callback (no UI, DB, or regex inside hook). Ignores pastes targeting CSG itself and passes through synthetic replays tagged with `kSyntheticPasteTag`.
- **One-time approval (`ApprovalToken`):** Scoped to exact clipboard sequence number, content fingerprint, destination PID/executable/HWND, single use, and 5-second TTL.
- **Privacy guarantee:** Raw clipboard text is released from memory immediately after analysis and is never printed to console or persisted.

---

## 2. How to Run the Manual Spike

```powershell
# Default mode: triggers on test markers (SECRET, API_KEY, Bearer, password=, PRIVATE KEY)
.\build\debug\csg_phase0_spike.exe

# Flag-all mode: triggers on any non-empty clipboard text for rapid cross-app testing
.\build\debug\csg_phase0_spike.exe --flag-all
```

Test procedure per application:
1. Copy a harmless string (e.g. `hello world`) and paste with `Ctrl+V` -> should paste immediately with no prompt.
2. Copy a test marker (e.g. `password=example_only_123`) and press `Ctrl+V` or `Shift+Insert` in the target app.
3. Verify the original paste is suppressed and the confirmation dialog appears.
4. Test **No (Cancel)** -> verify nothing is pasted and clipboard content is unchanged.
5. Test **Yes (Allow once)** -> verify content pastes **exactly once** (no duplicate) and clipboard content is unchanged.
6. Test **Invalidation**: while the prompt is open, copy a new string from another window or wait > 5 seconds, then click **Yes** -> verify approval is invalidated and no paste occurs.

---

## 3. Manual Test Matrix (Section 15.2)

| Target Application | Ctrl+V Suppress | Shift+Insert Suppress | Allow-Once (No Dup) | Cancel (No Paste) | Notes / Observed Limitation |
|---|---|---|---|---|---|
| Notepad | [ ] Pending | [ ] Pending | [ ] Pending | [ ] Pending | Standard Win32/WinUI app |
| Windows Terminal | [ ] Pending | [ ] Pending | [ ] Pending | [ ] Pending | Also supports `Ctrl+Shift+V` (not hooked in Phase 0) |
| Visual Studio Code | [ ] Pending | [ ] Pending | [ ] Pending | [ ] Pending | Electron/Chromium input pipeline |
| Chrome / Edge | [ ] Pending | [ ] Pending | [ ] Pending | [ ] Pending | Context menu "Paste" bypasses keyboard hook |
| Microsoft Word / Rich-text editor | [ ] Pending | [ ] Pending | [ ] Pending | [ ] Pending | Rich formats preserved because clipboard is untouched |
| File Explorer path field | [ ] Pending | [ ] Pending | [ ] Pending | [ ] Pending | Standard edit control |
| Elevated application (Admin) | Expected N/A | Expected N/A | Blocked by UIPI | Expected N/A | Standard-user `WH_KEYBOARD_LL` & `SendInput` are restricted by UIPI |
| Remote Desktop (RDP) | Limited | Limited | Limited | Limited | Remote clipboard redirection & virtual input may bypass local hook |
| App with custom paste handling | App-dependent | App-dependent | App-dependent | App-dependent | Direct `GetClipboardData` / menu paste cannot be intercepted by keyboard hook |

---

## 4. Documented Enforcement Limitations (User-Mode Win32)

1. **Non-keyboard paste paths:** Right-click -> Paste, Edit -> Paste menu items, drag-and-drop, middle-click paste, and programmatic `GetClipboardData` calls are **not** intercepted by `WH_KEYBOARD_LL`.
2. **UIPI / Elevated processes:** When CSG runs as a standard user (as required by Section 13.3), Windows User Interface Privilege Isolation (UIPI) prevents `SendInput` from injecting keystrokes into elevated (Administrator) windows and restricts `OpenProcess` on elevated targets (`ERROR_ACCESS_DENIED`). CSG detects this and reports `ReplayFailedUipiOrFocus` rather than claiming enforcement succeeded.
3. **Alternate shortcuts:** Applications such as Windows Terminal or some editors also accept `Ctrl+Shift+V` or custom keybindings.
4. **Remote Desktop / VMs:** RDP clipboard redirection and full-screen VM input capture can bypass local user-mode hooks.
5. **Focus race conditions:** If the user switches windows during the confirmation prompt, `ApprovalToken` intentionally invalidates the approval rather than pasting into the wrong destination.
