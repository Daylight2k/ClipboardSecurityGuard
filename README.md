<p align="center">
  <img src="docs/images/hero-banner.jpg" alt="Clipboard Security Guard Banner" width="100%" />
</p>

# Clipboard Security Guard

**Clipboard Security Guard** is a lightweight, 100% local Windows utility designed for everyday users — compact like UniKey, zero setup required. Whenever you copy text containing secrets, emails, or your own protected keywords/internal IPs, it quarantines the clipboard and pops up a clean red warning letting you **replace sensitive parts with `***`** in one click or **keep the original** (preserving Excel/Word formatting).

---

## Visual Overview

### Compact Main Window (UniKey Style)
Everything on one tiny, non-tech-friendly screen — animated ON/OFF status GIFs, a single ON/OFF toggle switch, auto-start with Windows, 2 simple checkboxes, and a tall auto-saving keyword box:

<p align="center">
  <img src="docs/images/main-window-preview.jpg" alt="Clipboard Security Guard Main Window" width="82%" />
</p>

### Red Security Warning Popup
When sensitive content is copied, Clipboard Security Guard immediately holds the clipboard so nothing can be pasted by accident, lists each detected item clearly by category, and lets you choose **Hide It** (replaces sensitive parts with `***` while preserving Excel cell colors/tables) or **Keep Original**:

<p align="center">
  <img src="docs/images/alert-dialog-preview.jpg" alt="Security Warning Dialog" width="80%" />
</p>

---

## Key Features

- **100% Local & Private:** Runs completely offline on your PC. Nothing is ever uploaded, logged, or saved to disk. Temporary RAM buffers are wiped with `SecureZeroMemory` immediately after your choice.
- **Compact UniKey-Style Window:**
  - **Left panel:** Separate animated GIFs for **ON** (`status/on.gif`) and **OFF** (`status/off.gif`), one-click **ON/OFF** switch, **Start with Windows** checkbox, and quick **VI / EN / KO** language switcher.
  - **Right panel (1:2 layout):** 2 simple checkboxes (**Passwords & Secret Keys**, **Email Addresses**) above a tall auto-saving text box for **Protected Keywords** (supports `*` wildcards, internal IP prefixes, and CIDR ranges).
- **Safe Copy Quarantine + One-Click `***` Masking:**
  - Works everywhere — including `Ctrl+V`, Right-Click → Paste, and `Win+V` (no keyboard hook required).
  - **Quarantines clipboard before confirmation** so accidental pastes cannot leak data while the popup is open; copying again while a popup is open automatically updates to the latest copy.
  - **Excel & Rich Format Preservation:**
    - Clicking **Hide It** replaces only the sensitive text with `***` in both plain text and `HTML Format` (preserving Excel cell colors, borders, and table layout up to 32 MB HTML).
    - Clicking **Keep Original** restores all snapshotted formats (up to 64 MB total RAM cap) including Excel colors, borders, and formulas.
  - Silently ignores images, files, and oversized text (> 4 MB) so everyday workflow is never interrupted.
- **UniKey-Style System Tray:**
  - **Single-click** tray icon: Toggle **ON / OFF** immediately.
  - **Double-click** tray icon: Open the window.
  - **Close (`×`)** minimizes quietly to the system tray.
- **Customizable GIFs:** Replace `status/on.gif`, `status/off.gif`, or `alerts/alert.gif` next to `ClipboardSecurityGuard.exe` with your own animated GIFs anytime.

---

## How to Use

1. Download `ClipboardSecurityGuard-vX.Y.Z-win64.zip` from [Releases](https://github.com/Daylight2k/ClipboardSecurityGuard/releases) and extract it anywhere.
2. Double-click **`ClipboardSecurityGuard.exe`**.
3. Turn the switch **ON**, pick your checkboxes, and optionally type any protected keywords or internal IP ranges (one per line, e.g. `10.1*`, `192.168.1.*`, `10.0.0.0/8`, `SECRET-*`).
4. Copy text normally — if anything sensitive is detected, click **Hide It** to replace sensitive parts with `***`, or **Keep Original** to restore the original clipboard.
