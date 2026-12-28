#include "common/Types.h"
#include "enforcement/ApprovalToken.h"
#include "platform/windows/ClipboardListener.h"
#include "platform/windows/ForegroundProcessResolver.h"
#include "platform/windows/KeyboardHook.h"

#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

using namespace csg;
using namespace csg::platform::win;
using namespace csg::enforcement;

constexpr UINT kWmPasteIntent = WM_APP + 101;
constexpr wchar_t kCoordinatorClass[] = L"CSG_Phase0CoordinatorWindow";

std::atomic<DWORD> g_mainThreadId{0};

BOOL WINAPI consoleCtrlHandler(DWORD ctrlType) {
    if (ctrlType == CTRL_C_EVENT || ctrlType == CTRL_BREAK_EVENT || ctrlType == CTRL_CLOSE_EVENT) {
        const DWORD tid = g_mainThreadId.load(std::memory_order_acquire);
        if (tid != 0) {
            ::PostThreadMessageW(tid, WM_QUIT, 0, 0);
        }
        return TRUE;
    }
    return FALSE;
}

std::string toLowerAscii(std::string_view input) {
    std::string out(input.size(), '\0');
    std::transform(input.begin(), input.end(), out.begin(), [](unsigned char c) {
        return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : static_cast<char>(c);
    });
    return out;
}

// Simple FNV-1a fingerprint for Phase 0 spike correlation (Phase 1+ will use keyed HMAC).
std::string computeSpikeFingerprint(std::string_view text) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (unsigned char c : text) {
        hash ^= static_cast<std::uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    std::ostringstream oss;
    oss << std::hex << std::setw(16) << std::setfill('0') << hash;
    return oss.str();
}

struct SpikeAnalysis {
    RiskLevel risk = RiskLevel::Safe;
    std::string reason = "No sensitive marker matched";
};

SpikeAnalysis analyzeForSpike(const ClipboardCapture& capture, bool flagAll) {
    if (capture.status == ClipboardReadStatus::TooLarge) {
        return {RiskLevel::Unsupported, "Clipboard text exceeds 1 MiB limit (not classified as Safe)"};
    }
    if (capture.status == ClipboardReadStatus::OpenFailed || capture.status == ClipboardReadStatus::DecodeFailed) {
        return {RiskLevel::Unknown, "Clipboard read or decode failed (not classified as Safe)"};
    }
    if (capture.status == ClipboardReadStatus::UnsupportedFormatOnly) {
        return {RiskLevel::Unsupported, "Unsupported non-text clipboard format only"};
    }
    if (capture.status == ClipboardReadStatus::Empty || capture.utf8Text.empty()) {
        return {RiskLevel::Safe, "Empty clipboard"};
    }

    if (flagAll) {
        return {RiskLevel::Warning, "Phase 0 --flag-all mode active"};
    }

    const std::string lower = toLowerAscii(capture.utf8Text);
    if (lower.find("-----begin") != std::string::npos && lower.find("private key") != std::string::npos) {
        return {RiskLevel::Critical, "Possible PEM private key header detected"};
    }
    if (lower.find("bearer ") != std::string::npos) {
        return {RiskLevel::Critical, "Possible Bearer token detected"};
    }
    if (lower.find("password=") != std::string::npos || lower.find("secret=") != std::string::npos) {
        return {RiskLevel::Critical, "Possible password/secret assignment detected"};
    }
    if (lower.find("api_key") != std::string::npos || lower.find("sk-") != std::string::npos ||
        lower.find("secret") != std::string::npos) {
        return {RiskLevel::Warning, "Possible test secret / API key marker detected"};
    }

    return {RiskLevel::Safe, "No Phase 0 trigger matched"};
}

std::string narrowLossy(std::wstring_view ws) {
    if (ws.empty()) {
        return {};
    }
    int len = ::WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(len), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), out.data(), len, nullptr, nullptr);
    return out;
}

class Phase0SpikeApp {
public:
    Phase0SpikeApp(bool flagAll, std::chrono::milliseconds approvalTtl)
        : flagAll_(flagAll), approvalTtl_(approvalTtl) {}

    int run() {
        g_mainThreadId.store(::GetCurrentThreadId(), std::memory_order_release);
        ::SetConsoleCtrlHandler(consoleCtrlHandler, TRUE);

        if (!createCoordinatorWindow()) {
            std::cerr << "[ERROR] Failed to create coordinator window (err=" << ::GetLastError() << ")\n";
            return 1;
        }

        const bool clipOk = clipboard_.start([this](ClipboardCapture&& capture) {
            onClipboardUpdate(std::move(capture));
        });
        if (!clipOk) {
            std::cerr << "[ERROR] Failed to start ClipboardListener (err=" << clipboard_.lastError() << ")\n";
            return 1;
        }

        // Capture initial clipboard state without modifying it.
        onClipboardUpdate(ClipboardListener::readCurrentClipboard(clipboard_.hwnd()));

        const bool hookOk = hook_.install([this](const PasteIntentEvent& evt) {
            return onHookPasteIntent(evt);
        });

        std::cout << "==============================================================\n";
        std::cout << " Clipboard Security Guard - Phase 0 Feasibility Spike\n";
        std::cout << "==============================================================\n";
        std::cout << " Mode        : " << (flagAll_ ? "FLAG ALL non-empty text (--flag-all)"
                                                    : "Trigger keywords (SECRET, API_KEY, Bearer, password=, PRIVATE KEY)") << "\n";
        std::cout << " Approval TTL: " << approvalTtl_.count() << " ms\n";
        std::cout << " Clipboard   : Active (AddClipboardFormatListener)\n";
        if (hookOk) {
            std::cout << " KeyboardHook: Active (WH_KEYBOARD_LL: Ctrl+V, Shift+Insert)\n";
        } else {
            std::cout << " KeyboardHook: DEGRADED / MONITOR-ONLY (err=" << hook_.lastError() << ")\n";
        }
        std::cout << " Privacy     : Raw clipboard text is NEVER printed or stored.\n";
        std::cout << " Press Ctrl+C in this console to exit cleanly.\n";
        std::cout << "==============================================================\n\n";

        MSG msg{};
        while (::GetMessageW(&msg, nullptr, 0, 0) > 0) {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }

        // App exits while approval pending: cancel cleanly, never replay paste.
        hook_.uninstall();
        clipboard_.stop();
        coordinatorHwnd_.reset();
        std::cout << "\n[INFO] Phase 0 spike exited cleanly.\n";
        return 0;
    }

private:
    bool createCoordinatorWindow() {
        HINSTANCE hInst = ::GetModuleHandleW(nullptr);
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(WNDCLASSEXW);
        wc.lpfnWndProc = &Phase0SpikeApp::coordinatorWndProc;
        wc.hInstance = hInst;
        wc.lpszClassName = kCoordinatorClass;

        if (::RegisterClassExW(&wc) == 0 && ::GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return false;
        }

        HWND hwnd = ::CreateWindowExW(
            0, kCoordinatorClass, L"CSG Phase 0 Coordinator", WS_OVERLAPPED,
            0, 0, 0, 0, nullptr, nullptr, hInst, this);
        if (hwnd == nullptr) {
            return false;
        }
        coordinatorHwnd_.reset(hwnd);
        return true;
    }

    static LRESULT CALLBACK coordinatorWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
            ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return ::DefWindowProcW(hwnd, msg, wParam, lParam);
        }
        auto* self = reinterpret_cast<Phase0SpikeApp*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self != nullptr && msg == kWmPasteIntent) {
            self->handlePendingPasteIntent();
            return 0;
        }
        return ::DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    void onClipboardUpdate(ClipboardCapture&& capture) {
        const SpikeAnalysis analysis = analyzeForSpike(capture, flagAll_);
        const std::string fingerprint = capture.utf8Text.empty() ? std::string{} : computeSpikeFingerprint(capture.utf8Text);

        // Immediately release raw clipboard text after analysis.
        const std::size_t textBytes = capture.textByteSize;
        capture.utf8Text.clear();
        capture.utf8Text.shrink_to_fit();

        const bool shouldFlag = (analysis.risk == RiskLevel::Warning || analysis.risk == RiskLevel::Critical);
        {
            std::lock_guard lock(stateMutex_);
            currentSeq_ = capture.sequenceNumber;
            currentFingerprint_ = fingerprint;
            currentRisk_ = analysis.risk;
            currentReason_ = analysis.reason;
        }
        flaggedSequence_.store(shouldFlag ? capture.sequenceNumber : 0, std::memory_order_release);

        std::cout << "[CLIPBOARD] seq=" << capture.sequenceNumber
                  << " status=" << toString(capture.status)
                  << " bytes=" << textBytes
                  << " formats=["
                  << (capture.formats.hasUnicodeText ? "UTF16 " : "")
                  << (capture.formats.hasAnsiText ? "ANSI " : "")
                  << (capture.formats.hasHtml ? "HTML " : "")
                  << (capture.formats.hasRtf ? "RTF " : "")
                  << (capture.formats.hasFileDrop ? "HDROP " : "")
                  << (capture.formats.hasImage ? "IMG " : "")
                  << "]"
                  << " flagged=" << (shouldFlag ? "YES" : "NO")
                  << " reason=\"" << analysis.reason << "\"\n";
    }

    // Minimal, non-blocking hook predicate.
    bool onHookPasteIntent(const PasteIntentEvent& evt) {
        const std::uint32_t flaggedSeq = flaggedSequence_.load(std::memory_order_acquire);
        if (flaggedSeq == 0 || flaggedSeq != evt.clipboardSequence) {
            return false; // Safe content -> allow normal paste with zero friction.
        }

        // Avoid overlapping prompts while a confirmation is already active.
        bool expected = false;
        if (!promptActive_.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            return true; // Suppress duplicate shortcut while prompt is open.
        }

        {
            std::lock_guard lock(pendingMutex_);
            pendingEvent_ = evt;
        }

        if (coordinatorHwnd_) {
            ::PostMessageW(coordinatorHwnd_.get(), kWmPasteIntent, 0, 0);
            return true; // Suppress original keydown; coordinator will prompt.
        }

        promptActive_.store(false, std::memory_order_release);
        return false;
    }

    void handlePendingPasteIntent() {
        struct ActiveReset {
            std::atomic<bool>& flag;
            ~ActiveReset() { flag.store(false, std::memory_order_release); }
        } resetGuard{promptActive_};

        PasteIntentEvent evt{};
        {
            std::lock_guard lock(pendingMutex_);
            evt = pendingEvent_;
        }

        std::uint32_t snapshotSeq = 0;
        std::string snapshotFp;
        RiskLevel risk = RiskLevel::Unknown;
        std::string reason;
        {
            std::lock_guard lock(stateMutex_);
            snapshotSeq = currentSeq_;
            snapshotFp = currentFingerprint_;
            risk = currentRisk_;
            reason = currentReason_;
        }

        const ProcessIdentity dest = ForegroundProcessResolver::resolveWindow(evt.foregroundHwnd);
        const std::wstring destLabel = dest.resolved
            ? (dest.executableName + L"\nPath: " + dest.executablePath)
            : (dest.accessDenied
                ? L"Unknown (Access Denied - likely elevated/admin process; UIPI may block replay)"
                : L"Unknown destination process");

        ApprovalContext expectedCtx{};
        expectedCtx.clipboardSequence = snapshotSeq;
        expectedCtx.contentFingerprint = snapshotFp;
        expectedCtx.destinationPid = dest.processId;
        expectedCtx.destinationNormalizedPath = dest.normalizedPath;
        expectedCtx.destinationHwnd = reinterpret_cast<std::uintptr_t>(evt.foregroundHwnd);

        ApprovalToken token(expectedCtx, ApprovalToken::Clock::now(), approvalTtl_);

        std::cout << "[PASTE-INTENT] shortcut=" << toString(evt.shortcut)
                  << " seq=" << evt.clipboardSequence
                  << " dest_pid=" << dest.processId
                  << " dest_exe=\"" << (dest.resolved ? narrowLossy(dest.executableName) : "UNKNOWN") << "\""
                  << (dest.accessDenied ? " [ELEVATED/ACCESS_DENIED]" : "")
                  << " -> suppressed, prompting user...\n";

        std::wostringstream prompt;
        prompt << (risk == RiskLevel::Critical ? L"CRITICAL" : L"WARNING")
               << L" - Sensitive clipboard content may be pasted.\n\n"
               << L"Shortcut: " << (evt.shortcut == PasteShortcut::CtrlV ? L"Ctrl+V" : L"Shift+Insert") << L"\n"
               << L"Destination: " << destLabel << L"\n"
               << L"Clipboard Sequence: " << snapshotSeq << L"\n"
               << L"Reason: " << std::wstring(reason.begin(), reason.end()) << L"\n\n"
               << L"Click YES to Allow this paste once (valid for " << approvalTtl_.count() / 1000
               << L"s).\nClick NO to Cancel paste.";

        const int choice = ::MessageBoxW(
            nullptr,
            prompt.str().c_str(),
            L"Clipboard Security Guard (Phase 0 Spike)",
            MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND);

        if (choice != IDYES) {
            token.invalidate();
            std::cout << "[DECISION] status=" << toString(EnforcementStatus::CancelledByUser)
                      << " (no paste issued; clipboard preserved)\n";
            if (evt.foregroundHwnd != nullptr && ::IsWindow(evt.foregroundHwnd)) {
                ::SetForegroundWindow(evt.foregroundHwnd);
            }
            return;
        }

        // Restore focus to original destination before validating & replaying.
        if (evt.foregroundHwnd != nullptr && ::IsWindow(evt.foregroundHwnd)) {
            ::SetForegroundWindow(evt.foregroundHwnd);
            std::this_thread::sleep_for(std::chrono::milliseconds{60});
        }

        // Re-check clipboard sequence, fingerprint, destination window/process, and TTL.
        const std::uint32_t liveSeq = ClipboardListener::currentSequenceNumber();
        std::string liveFp;
        {
            std::lock_guard lock(stateMutex_);
            liveFp = (currentSeq_ == liveSeq) ? currentFingerprint_ : std::string{};
        }

        const HWND liveFg = ::GetForegroundWindow();
        const ProcessIdentity liveDest = ForegroundProcessResolver::resolveWindow(liveFg);

        ApprovalContext currentCtx{};
        currentCtx.clipboardSequence = liveSeq;
        currentCtx.contentFingerprint = liveFp;
        currentCtx.destinationPid = liveDest.processId;
        currentCtx.destinationNormalizedPath = liveDest.normalizedPath;
        currentCtx.destinationHwnd = reinterpret_cast<std::uintptr_t>(liveFg);

        const EnforcementStatus status = token.validateAndConsume(currentCtx, ApprovalToken::Clock::now());
        if (status != EnforcementStatus::ApprovedReplayed) {
            std::cout << "[DECISION] status=" << toString(status)
                      << " (approval invalidated; no paste issued)\n";
            return;
        }

        if (dest.accessDenied) {
            std::cout << "[DECISION] status=" << toString(EnforcementStatus::ReplayFailedUipiOrFocus)
                      << " (target appears elevated; standard-user SendInput blocked by UIPI)\n";
            return;
        }

        const bool replayed = KeyboardHook::replayPaste(evt.shortcut);
        if (replayed) {
            std::cout << "[DECISION] status=" << toString(EnforcementStatus::ApprovedReplayed)
                      << " (single synthetic " << toString(evt.shortcut) << " sent)\n";
        } else {
            std::cout << "[DECISION] status=" << toString(EnforcementStatus::ReplayFailedUipiOrFocus)
                      << " (SendInput failed, err=" << ::GetLastError() << ")\n";
        }
    }

    bool flagAll_ = false;
    std::chrono::milliseconds approvalTtl_{kDefaultApprovalTtl};

    ClipboardListener clipboard_;
    KeyboardHook hook_;
    UniqueHwnd coordinatorHwnd_;

    std::mutex stateMutex_;
    std::uint32_t currentSeq_ = 0;
    std::string currentFingerprint_;
    RiskLevel currentRisk_ = RiskLevel::Safe;
    std::string currentReason_;

    std::atomic<std::uint32_t> flaggedSequence_{0};
    std::atomic<bool> promptActive_{false};

    std::mutex pendingMutex_;
    PasteIntentEvent pendingEvent_{};
};

} // namespace

int main(int argc, char* argv[]) {
    bool flagAll = false;
    std::chrono::milliseconds ttl = kDefaultApprovalTtl;

    for (int i = 1; i < argc; ++i) {
        std::string_view arg(argv[i]);
        if (arg == "--flag-all") {
            flagAll = true;
        } else if (arg == "--ttl-ms" && i + 1 < argc) {
            try {
                const long long ms = std::stoll(argv[++i]);
                if (ms >= 500 && ms <= 60000) {
                    ttl = std::chrono::milliseconds{ms};
                }
            } catch (...) {
                std::cerr << "[WARN] Invalid --ttl-ms value; using default 5000ms.\n";
            }
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "Usage: csg_phase0_spike [--flag-all] [--ttl-ms <500..60000>]\n";
            return 0;
        }
    }

    Phase0SpikeApp app(flagAll, ttl);
    return app.run();
}
