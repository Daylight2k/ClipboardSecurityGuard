<p align="center">
  <img src="docs/images/hero-banner.jpg" alt="Clipboard Security Guard Banner" width="100%" />
</p>

# Clipboard Security Guard

**Clipboard Security Guard** is a lightweight, local-only Windows desktop utility that helps prevent accidental pasting of sensitive information (passwords, API keys, private keys, internal addresses, confidential text) into untrusted or external applications.

---

## Visual Overview

### Paste Confirmation Alert
When you press `Ctrl+V` or `Shift+Insert` with flagged clipboard content inside an external (non-trusted) application, Clipboard Security Guard pauses the paste and displays a clear confirmation prompt with redacted findings:

<p align="center">
  <img src="docs/images/confirm-dialog-preview.jpg" alt="Confirm Paste Dialog" width="85%" />
</p>

### Dashboard & Redacted Event History
Monitor protection status, current clipboard risk level, daily detection counts, and redacted event logs without ever storing raw clipboard content:

<p align="center">
  <img src="docs/images/dashboard-preview.jpg" alt="Clipboard Security Guard Dashboard" width="90%" />
</p>

---

## Key Features

- **100% Local & Private:** All analysis happens directly on your PC. Nothing is ever sent to the internet, cloud services, or external AI. Raw clipboard text is never saved to disk or logs.
- **Automatic Risk Detection:** Classifies copied text into **Safe**, **Warning**, or **Critical** using built-in detectors for:
  - Passwords & secret assignments
  - API keys & Bearer tokens
  - Cloud credentials (AWS, GitHub, GitLab, Slack, Stripe)
  - PEM & OpenSSH private keys
  - Database connection strings with embedded credentials
  - JSON Web Tokens (JWT)
  - Internal/private IP addresses, internal hostnames & intranet URLs
  - Confidential labels & custom keywords
  - Email addresses & phone numbers
- **Two Protection Modes (Switchable Anytime):**
  - **Paste Guard (Default):** Lets you copy freely and intercepts `Ctrl+V` / `Shift+Insert` into external (non-trusted) apps with a confirmation prompt.
  - **Copy Guard:** Inspects and quarantines sensitive text immediately on copy (protecting against Right-Click -> Paste as well) and asks whether to restore or keep the clipboard cleared. *Note: Copy Guard only blocks text within the configured size limit; oversized text, files, and images are not blocked.*
- **One-Time Safe Confirmation:** Each prompt lets you choose:
  - **Allow this paste once** (valid for 30 seconds by default; automatically invalidated if the clipboard or active window changes)
  - **Cancel paste** (keeps your clipboard intact without pasting)
  - **Trust this application…** (adds the destination app by exact executable path so future pastes won't prompt)
- **System Tray & Dashboard:** Runs quietly in the Windows system tray with live status indicators (`Monitoring`, `Paused`, `Degraded`), daily detection counts, and a redacted event history.
- **Multi-Language Support:** Switch between **English**, **Tiếng Việt**, and **한국어 (Korean)** directly in Settings.
- **Built-in Local Test Sandbox:** Test custom keywords and detection rules directly inside Settings without copying real secrets.

---

## How to Use

### 1. Download & Run
1. Download the latest portable archive (`ClipboardSecurityGuard-vX.Y.Z-win64.zip`) from the [Releases](https://github.com/Daylight2k/ClipboardSecurityGuard/releases) page.
2. Extract the `.zip` folder anywhere on your PC.
3. Double-click **`ClipboardSecurityGuard.exe`** to start it in the Windows system tray.
   - To open the Dashboard immediately on launch, run:
     ```powershell
     .\ClipboardSecurityGuard.exe --show-dashboard
     ```

### 2. Using the System Tray & Dashboard
- **Click or double-click** the shield icon in the system tray to open the **Dashboard**.
- **Right-click** the tray icon to:
  - **Open Dashboard**
  - **Pause / Resume Monitoring**
  - View the **Recent alert**
  - Open **Trusted Applications…** or **Settings…**
  - **Exit**

### 3. Configuring Settings
Open **Settings & Rules…** from the Dashboard or tray menu:
- **General & Policy:** Change UI language (`English` / `Tiếng Việt` / `한국어`), enable **Start with Windows**, adjust the confirmation expiry time (default **30 seconds**), and configure Warning/Critical actions.
- **Trusted Applications:** Add or remove `.exe` programs that you trust to receive sensitive pastes without confirmation.
- **Detection Rules:** Enable/disable individual rules or adjust their severity (`Warning` / `Critical`).
- **Internal Domains & Markers:** Add your own internal DNS suffixes, intranet domains, confidential keywords/labels, or internal folder paths (one per line).
- **History & Retention:** Choose how long redacted event history is kept (`7`, `30`, or `90` days) or click **Clear Event History Now**.
- **Diagnostics & Test:** Paste sample text into the local test box to preview how your rules classify it.

---

## Known Limitations

Clipboard Security Guard runs as a standard Windows user application (no administrator privileges or kernel driver required):

- **Protected paste shortcuts:** Intercepts common keyboard paste shortcuts (`Ctrl+V` and `Shift+Insert`) in standard-user applications.
- **Not universally intercepted:** Right-click context menus (`Paste`), application `Edit -> Paste` menus, elevated (Run as Administrator) windows, Remote Desktop (RDP) clipboard redirection, drag-and-drop, and direct programmatic clipboard reads cannot be universally blocked by a standard user-mode utility.
- If keyboard monitoring cannot be activated, the app switches to a visible **Degraded / Monitor-Only** status instead of claiming pastes are blocked.
