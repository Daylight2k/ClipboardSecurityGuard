<p align="center">
  <img src="docs/images/hero-banner.jpg" alt="Clipboard Security Guard Banner" width="100%" />
</p>

# Clipboard Security Guard

**Clipboard Security Guard** is a lightweight, 100% local Windows desktop security utility that prevents accidental leaking or pasting of sensitive information (passwords, API keys, private keys, internal IP addresses, internal domains, confidential keywords) into untrusted or external applications.

---

## Visual Overview

### Sensitive Data Confirmation Alert
When sensitive data is detected during a paste into an external application (or immediately on copy in **Copy Guard** mode), Clipboard Security Guard displays a clean confirmation dialog with an animated visual alert, source/destination app context, and redacted findings — never exposing raw secrets:

<p align="center">
  <img src="docs/images/confirm-dialog-preview.jpg" alt="Confirm Paste Dialog" width="85%" />
</p>

### Dashboard & Embedded Settings
Switch seamlessly between **Off**, **Paste Guard**, and **Copy Guard** using the 3-state sliding pill switch, monitor daily detections and redacted event history, and access auto-saving Settings directly inside the same window:

<p align="center">
  <img src="docs/images/dashboard-preview.jpg" alt="Clipboard Security Guard Dashboard" width="90%" />
</p>

---

## Key Features

- **100% Local & Private:** All analysis runs locally on your PC. Nothing is ever sent to the internet, cloud services, or external AI. Raw clipboard content is never saved to disk, SQLite, or logs.
- **3-State Protection Switch (`Off` / `Paste Guard` / `Copy Guard`):**
  - **Off:** Temporarily disables clipboard inspection and paste interception.
  - **Paste Guard (Default):** Lets you copy freely and intercepts `Ctrl+V` / `Shift+Insert` into external (non-trusted) apps with a confirmation prompt.
  - **Copy Guard:** Inspects and quarantines sensitive text immediately on copy (also protecting against Right-Click -> Paste) and asks whether to restore or clear the clipboard. *Note: Copy Guard only inspects text within the configured size limit; files, images, and oversized text are ignored without spam notifications.*
- **Automatic Local Detection:** Classifies copied text into **Safe**, **Warning**, or **Critical** using built-in detectors for:
  - Passwords & secret assignments
  - API keys & Bearer tokens
  - Cloud credentials (AWS, GitHub, GitLab, Slack, Stripe)
  - PEM & OpenSSH private keys
  - Database connection strings with embedded credentials
  - JSON Web Tokens (JWT)
  - Configurable **Critical & Warning patterns** (supports internal IP ranges, CIDR, wildcards `*`, custom keywords, domains, and folder paths)
  - Email addresses & phone numbers
- **One-Time Safe Confirmation:** Each prompt lets you choose:
  - **Allow once** (valid for **30 seconds** by default; automatically invalidated if the clipboard or active window changes)
  - **Cancel** (keeps your clipboard intact in Paste Guard, or clears it in Copy Guard)
  - **Trust this application…** (adds the destination app by exact executable path so future pastes won't prompt)
- **UniKey-Style System Tray Icon:**
  - Color-coded tray icon reflects the active protection mode at a glance (**Gray** = Off, **Blue + Checkmark** = Paste Guard, **Green + Shield** = Copy Guard).
  - **Single-click** the tray icon to quickly cycle between the 3 protection modes.
  - **Double-click** the tray icon to open the **Dashboard**.
  - **Hover** over the tray icon for a quick status and shortcut tooltip.
- **Embedded Auto-Save Settings:** Open Settings via the gear icon in the Dashboard — every change saves automatically with no Save/Cancel buttons needed.
- **Multi-Language Support:** Switch between **English**, **Tiếng Việt**, and **한국어 (Korean)** directly in Settings.
- **Customizable Alert & Banner GIFs:** Place animated `.gif` files in `alerts/` (`warning.gif`, `critical.gif`) or `banners/` next to the executable to personalize alerts and the scrolling Dashboard banner (automatically hidden if empty).
- **Built-in Local Test Sandbox:** Test custom keywords, internal IP rules, and detectors directly inside Settings without copying real secrets.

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
- **Single-click** the tray icon to cycle modes: `Off → Paste Guard → Copy Guard → Off`.
- **Double-click** the tray icon to open the **Dashboard**.
- **Right-click** the tray icon to:
  - **Open Dashboard**
  - Switch protection mode directly (**Off**, **Paste Guard**, **Copy Guard**)
  - View the **Recent alert**
  - Open **Trusted Applications…** or **Settings…**
  - **Exit**

### 3. Configuring Settings
Click the **gear icon** at the top-left of the Dashboard (or choose **Settings…** from the tray menu):
- **General & Policy:** Change UI language (`English` / `Tiếng Việt` / `한국어`), enable **Start with Windows**, adjust the confirmation expiry time (in seconds, default **30 s**), set max analyzed text size (in MB), and configure Warning/Critical actions.
- **Trusted Applications:** Add or remove `.exe` programs that you trust to receive sensitive pastes without confirmation.
- **Rules & Keywords:** Unified view split into **Critical** and **Warning** sections — toggle built-in detectors and enter your own internal IP ranges, CIDR blocks, wildcard (`*`) patterns, domains, paths, or custom keywords (one per line).
- **History & Retention:** Choose how long redacted event history is kept (`7`, `30`, or `90` days) or click **Clear Event History Now**.
- **Diagnostics & Test:** Paste sample text into the local test box to preview how your rules classify it.

---

## Known Limitations

Clipboard Security Guard runs as a standard Windows user application (no administrator privileges or kernel driver required):

- **Protected paste shortcuts (Paste Guard):** Intercepts common keyboard paste shortcuts (`Ctrl+V` and `Shift+Insert`) in standard-user applications.
- **Not universally intercepted in Paste Guard:** Right-click context menus (`Paste`), Windows Clipboard History (`Win+V`), application `Edit -> Paste` menus, elevated (Run as Administrator) windows, Remote Desktop (RDP) clipboard redirection, drag-and-drop, and direct programmatic clipboard reads cannot be universally blocked by a standard user-mode hook. Use **Copy Guard** mode if you want sensitive text quarantined immediately upon copying.
- If keyboard monitoring cannot be activated, the app switches to a visible **Degraded / Monitor-Only** status instead of claiming pastes are blocked.
