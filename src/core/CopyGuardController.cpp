#include "core/CopyGuardController.h"

#include <Windows.h>

namespace csg::core {

CopyGuardController::CopyGuardController(
    std::filesystem::path settingsPath,
    QObject* parent)
    : QObject(parent),
      settingsPath_(std::move(settingsPath)),
      listener_(kDefaultMaxClipboardBytes) {}

CopyGuardController::~CopyGuardController() {
    shutdown();
}

std::uint64_t CopyGuardController::hashText(std::string_view text) noexcept {
    // 64-bit FNV-1a (in-memory deduplication only, never persisted)
    std::uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : text) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return h == 0 ? 1ULL : h;
}

void CopyGuardController::initialize(bool installClipboardListener) {
    win32ListenerEnabled_ = installClipboardListener;
    settings_ = SettingsStore::load(settingsPath_);
    engine_.setConfig(settings_.toGuardConfig());

    if (settings_.enabled) {
        startListening();
    }
}

void CopyGuardController::clearPendingQuarantine() noexcept {
    ContentGuardEngine::secureErase(pendingOriginalUtf8_);
    ContentGuardEngine::secureErase(pendingMaskedUtf8_);
    ContentGuardEngine::secureErase(pendingMaskedCfHtml_);
    for (auto& fmt : pendingSavedFormats_) {
        if (!fmt.bytes.empty()) {
            ::SecureZeroMemory(fmt.bytes.data(), fmt.bytes.size());
            fmt.bytes.clear();
            fmt.bytes.shrink_to_fit();
        }
    }
    pendingSavedFormats_.clear();
    pendingSavedFormats_.shrink_to_fit();
}

void CopyGuardController::shutdown() {
    stopListening();
}

void CopyGuardController::setEnabled(bool enabled) {
    if (settings_.enabled == enabled) {
        return;
    }
    settings_.enabled = enabled;
    SettingsStore::save(settings_, settingsPath_);

    if (enabled) {
        startListening();
    } else {
        stopListening();
    }
    emit enabledChanged(enabled);
}

void CopyGuardController::updateSettings(const UserSettings& newSettings) {
    const bool prevEnabled = settings_.enabled;
    const bool prevAutoStart = settings_.startWithWindows;

    settings_ = newSettings;
    settings_.validate();
    engine_.setConfig(settings_.toGuardConfig());
    SettingsStore::save(settings_, settingsPath_);

    if (win32ListenerEnabled_ && prevAutoStart != settings_.startWithWindows) {
        SettingsStore::applyWindowsAutoStart(settings_.startWithWindows);
    }

    if (prevEnabled != settings_.enabled) {
        if (settings_.enabled) {
            startListening();
        } else {
            stopListening();
        }
        emit enabledChanged(settings_.enabled);
    }
    emit settingsChanged();
}

void CopyGuardController::startListening() {
    if (!win32ListenerEnabled_) {
        return;
    }
    if (listener_.isRunning()) {
        return;
    }
    // Skip whatever is already sitting in the clipboard before turning ON.
    ignoreSequence_ = platform::win::ClipboardListener::currentSequenceNumber();
    (void)listener_.start([this](ClipboardCapture&& capture) {
        handleCapture(std::move(capture));
    });
}

void CopyGuardController::stopListening() {
    if (listener_.isRunning()) {
        listener_.stop();
    }
    const bool wasOpen = alertOpen_;
    alertOpen_ = false;
    clearPendingQuarantine();
    if (wasOpen) {
        emit alertDismissed();
    }
}

void CopyGuardController::simulateClipboardCaptureForTest(ClipboardCapture&& capture) {
    handleCapture(std::move(capture));
}

void CopyGuardController::handleCapture(ClipboardCapture&& capture) {
    if (!settings_.enabled) {
        ContentGuardEngine::secureErase(capture.utf8Text);
        ContentGuardEngine::secureErase(capture.htmlFormatRaw);
        return;
    }

    if (win32ListenerEnabled_) {
        if (capture.sequenceNumber != 0 && capture.sequenceNumber == ignoreSequence_) {
            ContentGuardEngine::secureErase(capture.utf8Text);
            ContentGuardEngine::secureErase(capture.htmlFormatRaw);
            return;
        }
        const DWORD selfPid = ::GetCurrentProcessId();
        DWORD ownerPid = 0;
        if (HWND owner = ::GetClipboardOwner(); owner != nullptr) {
            ::GetWindowThreadProcessId(owner, &ownerPid);
        }
        DWORD fgPid = 0;
        if (HWND fg = ::GetForegroundWindow(); fg != nullptr) {
            ::GetWindowThreadProcessId(fg, &fgPid);
        }
        // Ignore any copy originating from ClipboardSecurityGuard itself.
        if (ownerPid == selfPid || (ownerPid == 0 && fgPid == selfPid)) {
            ContentGuardEngine::secureErase(capture.utf8Text);
            ContentGuardEngine::secureErase(capture.htmlFormatRaw);
            return;
        }
    }

    // Ignore files, images, empty clipboard, or oversized text silently.
    // If an alert was open and user copied something new (e.g. an image/file), dismiss the stale alert.
    if (capture.status != ClipboardReadStatus::Ok || capture.utf8Text.empty()) {
        ContentGuardEngine::secureErase(capture.utf8Text);
        ContentGuardEngine::secureErase(capture.htmlFormatRaw);
        if (alertOpen_ && capture.status != ClipboardReadStatus::Empty) {
            alertOpen_ = false;
            clearPendingQuarantine();
            emit alertDismissed();
        }
        return;
    }

    const std::uint64_t h = hashText(capture.utf8Text);
    if (lastApprovedHash_ != 0 && h == lastApprovedHash_) {
        ContentGuardEngine::secureErase(capture.utf8Text);
        ContentGuardEngine::secureErase(capture.htmlFormatRaw);
        return;
    }

    GuardResult result = engine_.analyzeAndMask(capture.utf8Text);
    if (!result.detected) {
        lastApprovedHash_ = 0;
        ContentGuardEngine::secureErase(capture.utf8Text);
        ContentGuardEngine::secureErase(capture.htmlFormatRaw);
        // Latest-wins: user copied safe text while an old alert was open -> close stale alert.
        if (alertOpen_) {
            alertOpen_ = false;
            clearPendingQuarantine();
            emit alertDismissed();
        }
        return;
    }

    // Latest-wins: replace any previous quarantined copy and IMMEDIATELY quarantine the OS clipboard
    // (snapshotting all rich formats up to 64 MiB total, then emptying clipboard)
    // so NOTHING can be pasted until the user explicitly confirms.
    // Principle 3: Do NOT parse/mask HTML here — only mask HTML lazily if the user clicks "Hide It".
    clearPendingQuarantine();
    pendingOriginalUtf8_ = std::move(capture.utf8Text);
    pendingMaskedUtf8_ = std::move(result.maskedText);

    if (win32ListenerEnabled_ && listener_.hwnd() != nullptr) {
        std::uint32_t clearedSeq = 0;
        if (platform::win::ClipboardListener::quarantineClipboard(
                listener_.hwnd(), pendingSavedFormats_, &clearedSeq)) {
            ignoreSequence_ = clearedSeq;
        }
    } else {
        // Test mode: preserve optional injected CF_HTML for lazy masking verification.
        if (!capture.htmlFormatRaw.empty() && capture.htmlFormatRaw.size() <= kDefaultMaxHtmlBytes) {
            pendingMaskedCfHtml_ = std::move(capture.htmlFormatRaw);
        }
        clipboardWasQuarantinedForTest_ = true;
    }
    ContentGuardEngine::secureErase(capture.htmlFormatRaw);

    alertOpen_ = true;
    const std::uint64_t alertId = ++currentAlertId_;

    auto toQList = [](const std::vector<std::string>& vec) {
        QStringList out;
        out.reserve(static_cast<qsizetype>(vec.size()));
        for (const auto& s : vec) {
            out << QString::fromStdString(s);
        }
        return out;
    };

    emit alertTriggered(
        alertId,
        result.secretCount,
        result.emailCount,
        result.customCount,
        toQList(result.secretItems),
        toQList(result.emailItems),
        toQList(result.customItems));
}

void CopyGuardController::resolveAlert(std::uint64_t alertId, bool maskWithStars) {
    if (!alertOpen_ || alertId != currentAlertId_) {
        return; // Stale alert closed because a newer copy arrived; never touch clipboard!
    }
    alertOpen_ = false;
    clipboardWasRestoredForTest_ = false;

    if (maskWithStars) {
        lastApprovedHash_ = hashText(pendingMaskedUtf8_);

        // Lazily mask HTML Format (up to 8 MiB) only when user explicitly chooses "Hide It".
        std::string maskedHtml;
        if (win32ListenerEnabled_) {
            const UINT cfHtml = ::RegisterClipboardFormatW(L"HTML Format");
            if (cfHtml != 0) {
                for (const auto& fmt : pendingSavedFormats_) {
                    if (fmt.format == static_cast<std::uint32_t>(cfHtml) && !fmt.bytes.empty()) {
                        std::size_t len = 0;
                        while (len < fmt.bytes.size() && fmt.bytes[len] != 0) {
                            ++len;
                        }
                        if (len > 0 && len <= kDefaultMaxHtmlBytes) {
                            const std::string_view rawHtml(
                                reinterpret_cast<const char*>(fmt.bytes.data()), len);
                            maskedHtml = engine_.maskCfHtml(rawHtml);
                        }
                        break;
                    }
                }
            }
            if (listener_.hwnd() != nullptr) {
                std::uint32_t writtenSeq = 0;
                if (platform::win::ClipboardListener::setClipboardTextAndHtml(
                        listener_.hwnd(), pendingMaskedUtf8_, maskedHtml, &writtenSeq)) {
                    ignoreSequence_ = writtenSeq;
                }
            }
        } else {
            if (!pendingMaskedCfHtml_.empty()) {
                maskedHtml = engine_.maskCfHtml(pendingMaskedCfHtml_);
            }
            lastWrittenTextForTest_ = pendingMaskedUtf8_;
            lastWrittenHtmlForTest_ = maskedHtml;
            clipboardWasRestoredForTest_ = true;
        }
        ContentGuardEngine::secureErase(maskedHtml);
    } else {
        // Keep Original: restore ALL snapshotted clipboard formats verbatim (Excel colors, formulas, borders).
        lastApprovedHash_ = hashText(pendingOriginalUtf8_);
        if (win32ListenerEnabled_ && listener_.hwnd() != nullptr) {
            std::uint32_t writtenSeq = 0;
            bool ok = false;
            if (!pendingSavedFormats_.empty()) {
                ok = platform::win::ClipboardListener::restoreAllFormats(
                    listener_.hwnd(), pendingSavedFormats_, &writtenSeq);
            }
            if (!ok) {
                ok = platform::win::ClipboardListener::setClipboardUtf8Text(
                    listener_.hwnd(), pendingOriginalUtf8_, &writtenSeq);
            }
            if (ok) {
                ignoreSequence_ = writtenSeq;
            }
        } else {
            lastWrittenTextForTest_ = pendingOriginalUtf8_;
            clipboardWasRestoredForTest_ = true;
        }
    }

    clearPendingQuarantine();
}

} // namespace csg::core
