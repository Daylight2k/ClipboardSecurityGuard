# Threat Model — Clipboard Security Guard

## 1. In-Scope Threats (Mitigated)

| Threat | Mitigation |
|---|---|
| Accidental paste of API keys, passwords, PEM/SSH private keys, DB URIs, or JWTs into external browsers/chat/issue trackers | Local deterministic `RuleEngine` + `RiskEngine` + `ConfirmationDialog` on `Ctrl+V` / `Shift+Insert` |
| Accidental disclosure of internal IPs, hostnames, intranet URLs, or confidential markers | Configurable internal suffix/domain/marker rules with Warning confirmation |
| Secret leakage through CSG's own logs or event history | `Redactor` + defensive `Logger::redactForLog` + schema without raw clipboard column |
| Approval replay into wrong window or after clipboard changes | `ApprovalToken` bound to sequence + HMAC + destination PID/path/HWND + single use + 5s TTL |
| Spoofing a trusted app by renaming a window title or placing a same-named `.exe` in another folder | Exact normalized executable path matching (`ForegroundProcessResolver`) + warning for writable temp paths |

## 2. Out-of-Scope Threats (Not Mitigated by User-Mode Utility)

- Malware executing in the same user session reading the clipboard directly via `GetClipboardData`.
- Intentional user exfiltration (approving prompts, manual retyping, file uploads, screenshots).
- Elevated/Administrator target windows where UIPI blocks standard-user `SendInput` and process path queries.
- Application-specific menu pastes (right-click -> Paste) or automation tools bypassing keyboard hooks.
- Third-party clipboard history managers independently capturing clipboard data.
