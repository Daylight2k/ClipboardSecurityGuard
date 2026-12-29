#include "enforcement/PasteCoordinator.h"

#include "common/Logger.h"
#include "platform/windows/ForegroundProcessResolver.h"

#include <QMetaObject>

#include <sstream>
#include <thread>

namespace csg::enforcement {

namespace {

std::string riskLevelToString(RiskLevel level) {
    switch (level) {
        case RiskLevel::Safe: return "Safe";
        case RiskLevel::Warning: return "Warning";
        case RiskLevel::Critical: return "Critical";
        case RiskLevel::Unsupported: return "Unsupported";
        case RiskLevel::Unknown: return "Unknown";
    }
    return "Unknown";
}

std::string wideToUtf8Lossy(std::wstring_view ws) {
    if (ws.empty()) return {};
    const int len = ::WideCharToMultiByte(
        CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string out(static_cast<std::size_t>(len), '\0');
    ::WideCharToMultiByte(
        CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), out.data(), len, nullptr, nullptr);
    return out;
}

std::wstring currentExecutablePath() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD len = ::GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (len == 0) {
            return {};
        }
        if (len < buf.size() - 1) {
            buf.resize(len);
            return buf;
        }
        buf.resize(buf.size() * 2);
    }
}

std::string buildRedactedDetails(const ClipboardSnapshot& snap) {
    std::ostringstream oss;
    oss << snap.summary;
    if (!snap.findings.empty()) {
        oss << " | ";
        for (std::size_t i = 0; i < snap.findings.size(); ++i) {
            if (i > 0) oss << "; ";
            oss << snap.findings[i].ruleId;
            if (!snap.findings[i].redactedPreview.empty()) {
                oss << " (" << snap.findings[i].redactedPreview << ")";
            }
        }
    }
    return oss.str();
}

} // namespace

PasteCoordinator::PasteCoordinator(storage::Database& database, QObject* parent)
    : QObject(parent),
      db_(database),
      eventRepo_(database) {
    qRegisterMetaType<GuardStatus>();
    qRegisterMetaType<policy::ProtectionMode>();
    qRegisterMetaType<ClipboardSnapshot>();
    qRegisterMetaType<PendingPastePrompt>();
    qRegisterMetaType<storage::SecurityEventRecord>();
}

PasteCoordinator::~PasteCoordinator() {
    shutdown();
}

void PasteCoordinator::initialize(bool installWin32Hooks) {
    win32HooksEnabled_ = installWin32Hooks;

    const policy::AppSettings loaded = db_.loadSettings();
    {
        std::lock_guard lock(engineMutex_);
        policyEngine_.setSettings(loaded);
        ruleEngine_.setConfig(loaded.ruleConfig);
        riskEngine_.setThresholds({loaded.safeMaxScore, loaded.warningMaxScore});
        trustedApps_.setEntries(db_.loadTrustedApps());
    }

    // Ensure Clipboard Security Guard itself is in the trusted apps list so pasting
    // into its own Settings / Test Sandbox never triggers a self-prompt.
    const std::wstring selfPath = currentExecutablePath();
    const std::wstring selfNorm = platform::win::ForegroundProcessResolver::normalizeExecutablePath(selfPath);
    if (!selfNorm.empty()) {
        bool alreadyListed = false;
        {
            std::lock_guard lock(engineMutex_);
            for (const auto& entry : trustedApps_.entries()) {
                if (entry.normalizedPath == selfNorm) {
                    alreadyListed = true;
                    break;
                }
            }
        }
        if (!alreadyListed) {
            addTrustedApp(selfPath, "Clipboard Security Guard", "Self (auto-trusted)");
        }
    }

    if (loaded.historyEnabled && loaded.retentionDays > 0) {
        eventRepo_.applyRetention(loaded.retentionDays);
    }

    if (loaded.startMonitoring) {
        startMonitoring(installWin32Hooks);
    } else {
        setStatus(GuardStatus::Paused, "Monitoring is paused");
    }
}

void PasteCoordinator::shutdown() {
    // Cancel any pending approval cleanly on exit; never replay paste and scrub quarantine buffer.
    {
        std::lock_guard lock(pendingMutex_);
        if (pendingRequest_.has_value()) {
            pendingRequest_->token.invalidate();
            ClipboardSnapshotService::secureErase(pendingRequest_->quarantinedUtf8);
            pendingRequest_.reset();
        }
    }
    {
        std::lock_guard lock(quarantineMutex_);
        ClipboardSnapshotService::secureErase(pendingCopyUtf8_);
        pendingCopySeq_ = 0;
        pendingCopySource_.reset();
    }
    promptOpen_.store(false, std::memory_order_release);
    pauseMonitoring();
}

bool PasteCoordinator::startMonitoring(bool installWin32Hooks) {
    win32HooksEnabled_ = installWin32Hooks;
    if (monitoring_.load(std::memory_order_acquire)) {
        return true;
    }

    analysisWorker_.start(
        [this](std::string_view normalizedUtf8, ClipboardSnapshot& snap, const CancelToken& cancel) {
            analysis::RuleEngine localRules;
            analysis::RiskEngine localRisk;
            {
                std::lock_guard lock(engineMutex_);
                localRules = ruleEngine_;
                localRisk = riskEngine_;
            }
            auto findings = localRules.analyze(normalizedUtf8, &cancel);
            if (cancel.isCancelled()) {
                snap.analysisStatus = AnalysisStatus::Cancelled;
                snap.riskLevel = RiskLevel::Unknown;
                return;
            }
            auto eval = localRisk.evaluate(findings);
            snap.findings = std::move(findings);
            snap.riskLevel = eval.level;
            snap.riskScore = eval.score;
            snap.summary = std::move(eval.explanation);
            snap.analysisStatus = AnalysisStatus::Completed;
        },
        [this](ClipboardSnapshot&& snap) {
            handleAnalysisCompleted(std::move(snap));
        });

    if (!installWin32Hooks) {
        monitoring_.store(true, std::memory_order_release);
        hookAvailable_.store(true, std::memory_order_release);
        setStatus(GuardStatus::Monitoring, "Monitoring active (test mode)");
        return true;
    }

    const bool clipOk = clipboardListener_.start([this](ClipboardCapture&& capture) {
        handleClipboardCapture(std::move(capture));
    });
    if (!clipOk) {
        analysisWorker_.stop();
        monitoring_.store(false, std::memory_order_release);
        hookAvailable_.store(false, std::memory_order_release);
        setStatus(GuardStatus::Error, QString("Clipboard listener failed (Win32 error %1)").arg(clipboardListener_.lastError()));
        Logger::instance().error("PasteCoordinator", "ClipboardListener failed to start");
        return false;
    }

    // Analyze initial clipboard state safely without modifying it or triggering CopyGuard.
    handleClipboardCapture(
        platform::win::ClipboardListener::readCurrentClipboard(
            clipboardListener_.hwnd(), settings().maxTextBytes),
        true);

    const bool hookOk = keyboardHook_.install([this](const platform::win::PasteIntentEvent& evt) {
        return handleHookPasteIntent(evt);
    });

    monitoring_.store(true, std::memory_order_release);
    hookAvailable_.store(hookOk, std::memory_order_release);

    if (hookOk) {
        setStatus(GuardStatus::Monitoring, "Monitoring active (Ctrl+V and Shift+Insert protected for external apps)");
        Logger::instance().info("PasteCoordinator", "Monitoring started with keyboard hook active");
    } else {
        setStatus(GuardStatus::Degraded,
                  QString("Degraded / Monitor-Only: keyboard hook unavailable (error %1)").arg(keyboardHook_.lastError()));
        Logger::instance().warn("PasteCoordinator", "Keyboard hook failed; running in degraded monitor-only mode");
    }
    return true;
}

void PasteCoordinator::pauseMonitoring() {
    monitoring_.store(false, std::memory_order_release);
    hookAvailable_.store(false, std::memory_order_release);
    flaggedSequence_.store(0, std::memory_order_release);

    keyboardHook_.uninstall();
    clipboardListener_.stop();
    analysisWorker_.stop();

    setStatus(GuardStatus::Paused, "Monitoring paused");
}

bool PasteCoordinator::isMonitoring() const noexcept {
    return monitoring_.load(std::memory_order_acquire);
}

QString PasteCoordinator::statusDetail() const {
    std::lock_guard lock(statusMutex_);
    return statusDetail_;
}

policy::AppSettings PasteCoordinator::settings() const {
    std::lock_guard lock(engineMutex_);
    return policyEngine_.settings();
}

bool PasteCoordinator::updateSettings(const policy::AppSettings& newSettings) {
    policy::AppSettings validated = newSettings;
    validated.validate();

    const policy::ProtectionMode oldMode = protectionMode();
    if (!db_.saveSettings(validated)) {
        return false;
    }
    {
        std::lock_guard lock(engineMutex_);
        policyEngine_.setSettings(validated);
        ruleEngine_.setConfig(validated.ruleConfig);
        riskEngine_.setThresholds({validated.safeMaxScore, validated.warningMaxScore});
    }
    if (validated.historyEnabled && validated.retentionDays > 0) {
        eventRepo_.applyRetention(validated.retentionDays);
    }
    if (oldMode != validated.protectionMode) {
        QMetaObject::invokeMethod(this, [this, mode = validated.protectionMode]() {
            emit protectionModeChanged(mode);
        }, Qt::QueuedConnection);
    }
    return true;
}

policy::ProtectionMode PasteCoordinator::protectionMode() const {
    std::lock_guard lock(engineMutex_);
    return policyEngine_.settings().protectionMode;
}

bool PasteCoordinator::setProtectionMode(policy::ProtectionMode mode) {
    policy::AppSettings s = settings();
    if (s.protectionMode == mode) {
        return true;
    }
    s.protectionMode = mode;
    return updateSettings(s);
}

std::vector<policy::TrustedAppEntry> PasteCoordinator::trustedApps() const {
    std::lock_guard lock(engineMutex_);
    return trustedApps_.entries();
}

bool PasteCoordinator::addTrustedApp(
    const std::wstring& exePath,
    const std::string& displayName,
    const std::string& note) {
    policy::TrustedAppEntry entry{};
    entry.executablePath = exePath;
    entry.normalizedPath = platform::win::ForegroundProcessResolver::normalizeExecutablePath(exePath);
    if (entry.normalizedPath.empty()) {
        return false;
    }
    entry.displayName = displayName.empty()
        ? wideToUtf8Lossy(platform::win::ForegroundProcessResolver::extractExecutableName(exePath))
        : displayName;
    entry.enabled = true;
    entry.note = note;

    if (!db_.upsertTrustedApp(entry)) {
        return false;
    }
    {
        std::lock_guard lock(engineMutex_);
        trustedApps_.upsert(entry);
    }
    Logger::instance().info("PasteCoordinator", "Added trusted application: " + entry.displayName);
    return true;
}

bool PasteCoordinator::removeTrustedApp(const std::wstring& normalizedPath) {
    if (!db_.removeTrustedApp(normalizedPath)) {
        return false;
    }
    std::lock_guard lock(engineMutex_);
    return trustedApps_.removeByNormalizedPath(normalizedPath);
}

bool PasteCoordinator::setTrustedAppEnabled(const std::wstring& normalizedPath, bool enabled) {
    if (!db_.setTrustedAppEnabled(normalizedPath, enabled)) {
        return false;
    }
    std::lock_guard lock(engineMutex_);
    return trustedApps_.setEnabled(normalizedPath, enabled);
}

ClipboardSnapshot PasteCoordinator::latestSnapshot() const {
    std::lock_guard lock(snapshotMutex_);
    return latestSnapshot_;
}

ClipboardSnapshot PasteCoordinator::analyzeSampleText(std::string_view utf8Text) const {
    ClipboardCapture cap{};
    cap.sequenceNumber = 0;
    cap.capturedAtUtc = std::chrono::system_clock::now();
    cap.status = utf8Text.empty() ? ClipboardReadStatus::Empty : ClipboardReadStatus::Ok;
    cap.formats.hasUnicodeText = !utf8Text.empty();
    cap.textByteSize = utf8Text.size();
    cap.utf8Text = std::string(utf8Text);

    analysis::RuleEngine localRules;
    analysis::RiskEngine localRisk;
    std::size_t maxBytes = constants::kDefaultMaxTextBytes;
    {
        std::lock_guard lock(engineMutex_);
        localRules = ruleEngine_;
        localRisk = riskEngine_;
        maxBytes = policyEngine_.settings().maxTextBytes;
    }

    ClipboardSnapshotService service(maxBytes);
    return service.createAndAnalyze(
        std::move(cap),
        [&](std::string_view normalized, ClipboardSnapshot& snap) {
            auto findings = localRules.analyze(normalized);
            auto eval = localRisk.evaluate(findings);
            snap.findings = std::move(findings);
            snap.riskLevel = eval.level;
            snap.riskScore = eval.score;
            snap.summary = std::move(eval.explanation);
            snap.analysisStatus = AnalysisStatus::Completed;
        });
}

void PasteCoordinator::setStatus(GuardStatus status, const QString& detail) {
    status_.store(status, std::memory_order_release);
    {
        std::lock_guard lock(statusMutex_);
        statusDetail_ = detail;
    }
    QMetaObject::invokeMethod(this, [this, status, detail]() {
        emit statusChanged(status, detail);
    }, Qt::QueuedConnection);
}

void PasteCoordinator::handleClipboardCapture(ClipboardCapture&& capture, bool isInitialRead) {
    // Ignore clipboard updates caused by our own CopyGuard clear/restore operations.
    const std::uint32_t ignoredSeq = ignoredSelfSequence_.load(std::memory_order_acquire);
    if ((ignoredSeq != 0 && capture.sequenceNumber == ignoredSeq) ||
        (win32HooksEnabled_ && clipboardListener_.hwnd() != nullptr &&
         ::GetClipboardOwner() == clipboardListener_.hwnd())) {
        if (ignoredSeq != 0 && capture.sequenceNumber == ignoredSeq) {
            ignoredSelfSequence_.store(0, std::memory_order_release);
        }
        ClipboardSnapshotService::secureErase(capture.utf8Text);
        return;
    }

    // If clipboard changed while a PasteGuard confirmation prompt is open, invalidate it immediately!
    {
        std::lock_guard lock(pendingMutex_);
        if (pendingRequest_.has_value() && !pendingRequest_->isCopyGuard &&
            pendingRequest_->snapshot.sequenceNumber != capture.sequenceNumber) {
            const std::uint64_t reqId = pendingRequest_->requestId;
            pendingRequest_->token.invalidate();
            pendingRequest_.reset();
            promptOpen_.store(false, std::memory_order_release);
            QMetaObject::invokeMethod(this, [this, reqId]() {
                emit confirmationInvalidated(reqId, "confirm.invalidated_clipboard");
            }, Qt::QueuedConnection);
        }
    }

    // In CopyGuard mode, hold a transient in-memory copy ONLY for new copies (never for pre-existing
    // clipboard content read on startup/resume).
    if (!isInitialRead && protectionMode() == policy::ProtectionMode::CopyGuard &&
        capture.status == ClipboardReadStatus::Ok && !capture.utf8Text.empty()) {
        std::lock_guard lock(quarantineMutex_);
        ClipboardSnapshotService::secureErase(pendingCopyUtf8_);
        pendingCopySeq_ = capture.sequenceNumber;
        pendingCopyUtf8_ = capture.utf8Text;
        pendingCopySource_ = capture.sourceProcess;
    } else {
        std::lock_guard lock(quarantineMutex_);
        ClipboardSnapshotService::secureErase(pendingCopyUtf8_);
        pendingCopySeq_ = 0;
        pendingCopySource_.reset();
    }

    analysisWorker_.submit(std::move(capture));
}

void PasteCoordinator::handleAnalysisCompleted(ClipboardSnapshot&& snapshot) {
    const bool flagged = (snapshot.riskLevel == RiskLevel::Warning || snapshot.riskLevel == RiskLevel::Critical);
    {
        std::lock_guard lock(snapshotMutex_);
        latestSnapshot_ = snapshot;
    }
    flaggedSequence_.store(flagged ? snapshot.sequenceNumber : 0, std::memory_order_release);

    std::string quarantinedText;
    std::optional<ProcessIdentity> copySource;
    {
        std::lock_guard lock(quarantineMutex_);
        if (pendingCopySeq_ == snapshot.sequenceNumber && !pendingCopyUtf8_.empty()) {
            if (flagged && protectionMode() == policy::ProtectionMode::CopyGuard) {
                quarantinedText = std::move(pendingCopyUtf8_);
                copySource = pendingCopySource_;
            }
            ClipboardSnapshotService::secureErase(pendingCopyUtf8_);
            pendingCopySeq_ = 0;
            pendingCopySource_.reset();
        }
    }

    Logger::instance().info(
        "PasteCoordinator",
        "Clipboard analyzed: seq=" + std::to_string(snapshot.sequenceNumber) +
        " risk=" + riskLevelToString(snapshot.riskLevel) +
        " score=" + std::to_string(snapshot.riskScore) +
        " findings=" + std::to_string(snapshot.findings.size()));

    // Marshal SQLite event recording, CopyGuard quarantine, & UI signal onto the Qt thread.
    QMetaObject::invokeMethod(
        this,
        [this, snap = std::move(snapshot), flagged, qText = std::move(quarantinedText), copySource]() mutable {
            if (flagged) {
                ProcessIdentity emptyDest{};
                recordEvent(snap, emptyDest, "clipboard_analyzed", "flagged", EnforcementStatus::Allowed);
            }
            emit snapshotAnalyzed(snap);

            if (protectionMode() != policy::ProtectionMode::CopyGuard) {
                ClipboardSnapshotService::secureErase(qText);
                return;
            }

            // CopyGuard: silently skip non-text (images/files) to avoid notification spam;
            // only notify on oversized text that exceeds the configured MB limit.
            if (snap.readStatus == ClipboardReadStatus::UnsupportedFormatOnly) {
                ClipboardSnapshotService::secureErase(qText);
                return;
            }
            if (snap.readStatus == ClipboardReadStatus::TooLarge) {
                ClipboardSnapshotService::secureErase(qText);
                emit monitorOnlyAlert(
                    QStringLiteral("notif.copy_skipped_title"),
                    QStringLiteral("notif.copy_skipped_too_large"));
                return;
            }

            if (!flagged || qText.empty()) {
                ClipboardSnapshotService::secureErase(qText);
                return;
            }

            // Never re-prompt for the exact content the user just approved in CopyGuard!
            {
                std::lock_guard lock(quarantineMutex_);
                if (!approvedCopyHash_.empty()) {
                    if (approvedCopyHash_ == snap.contentHash) {
                        approvedCopyHash_.clear();
                        ClipboardSnapshotService::secureErase(qText);
                        return;
                    }
                    approvedCopyHash_.clear();
                }
            }

            // Check policy for Warning / Critical action
            const auto cfg = settings();
            const bool isCritical = (snap.riskLevel == RiskLevel::Critical);
            const auto action = isCritical ? cfg.criticalAction : cfg.warningAction;
            if (action == policy::PolicyAction::Allow) {
                ClipboardSnapshotService::secureErase(qText);
                return;
            }

            // Quarantine: clear OS clipboard immediately so neither Ctrl+V nor Right-Click Paste can leak it.
            if (win32HooksEnabled_) {
                std::uint32_t clearedSeq = 0;
                if (platform::win::ClipboardListener::clearClipboard(clipboardListener_.hwnd(), &clearedSeq)) {
                    ignoredSelfSequence_.store(clearedSeq, std::memory_order_release);
                }
            }

            const std::uint64_t reqId = nextRequestId_.fetch_add(1, std::memory_order_relaxed);
            ProcessIdentity src = copySource.value_or(ProcessIdentity{});

            PendingRequestState state{};
            state.requestId = reqId;
            state.snapshot = snap;
            state.destination = src;
            state.isCopyGuard = true;
            state.quarantinedUtf8 = std::move(qText);
            state.token = ApprovalToken(
                ApprovalContext{snap.sequenceNumber, snap.contentHash, src.processId, src.normalizedPath, src.windowHandle},
                ApprovalToken::Clock::now(),
                std::chrono::milliseconds{cfg.approvalTtlMs});

            {
                std::lock_guard lock(pendingMutex_);
                if (pendingRequest_.has_value()) {
                    ClipboardSnapshotService::secureErase(pendingRequest_->quarantinedUtf8);
                }
                pendingRequest_ = std::move(state);
            }
            promptOpen_.store(true, std::memory_order_release);

            PendingPastePrompt prompt{};
            prompt.requestId = reqId;
            prompt.snapshot = snap;
            prompt.destination = src;
            prompt.prominent = isCritical;
            prompt.isCopyGuard = true;
            prompt.approvalTtlMs = cfg.approvalTtlMs;

            emit confirmationRequested(prompt);
        },
        Qt::QueuedConnection);
}

bool PasteCoordinator::handleHookPasteIntent(const platform::win::PasteIntentEvent& evt) {
    if (!monitoring_.load(std::memory_order_acquire)) {
        return false;
    }

    // In CopyGuard mode, protection happens at copy time; do not double-prompt on paste.
    if (protectionMode() == policy::ProtectionMode::CopyGuard) {
        return false;
    }

    const std::uint32_t flaggedSeq = flaggedSequence_.load(std::memory_order_acquire);
    if (flaggedSeq == 0 || flaggedSeq != evt.clipboardSequence) {
        return false; // Safe content -> zero-friction passthrough.
    }

    // Fast path: check if destination is already trusted so we don't even suppress!
    const ProcessIdentity dest = platform::win::ForegroundProcessResolver::resolveWindow(evt.foregroundHwnd);
    {
        std::lock_guard lock(engineMutex_);
        if (!dest.isUnknown() && trustedApps_.isTrusted(dest)) {
            return false;
        }
    }

    bool expected = false;
    if (!promptOpen_.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        return true; // Suppress repeated Ctrl+V while confirmation dialog is already open.
    }

    // Marshal full policy evaluation & UI prompt onto the Qt UI thread immediately.
    QMetaObject::invokeMethod(this, [this, evt, dest]() {
        processPasteIntentOnUiThread(evt, dest);
    }, Qt::QueuedConnection);

    return true; // Suppress original keydown; UI will prompt and replay once if approved.
}

void PasteCoordinator::processPasteIntentOnUiThread(
    const platform::win::PasteIntentEvent& evt,
    std::optional<ProcessIdentity> preResolvedDest) {
    ClipboardSnapshot snap = latestSnapshot();
    const ProcessIdentity dest = preResolvedDest.has_value()
        ? *preResolvedDest
        : platform::win::ForegroundProcessResolver::resolveWindow(evt.foregroundHwnd);

    policy::PastePolicyResult polRes;
    int ttlMs = 5000;
    {
        std::lock_guard lock(engineMutex_);
        polRes = policyEngine_.evaluatePaste(snap, dest, trustedApps_, hookAvailable_.load(std::memory_order_acquire));
        ttlMs = policyEngine_.settings().approvalTtlMs;
    }

    Logger::instance().info(
        "PasteCoordinator",
        "Paste intent evaluated: shortcut=" + std::string(toString(evt.shortcut)) +
        " seq=" + std::to_string(snap.sequenceNumber) +
        " risk=" + riskLevelToString(snap.riskLevel) +
        " dest=" + (dest.resolved ? wideToUtf8Lossy(dest.executableName) : "UNKNOWN") +
        " decision=" + polRes.reason);

    if (polRes.decision == policy::PolicyDecision::Allow) {
        promptOpen_.store(false, std::memory_order_release);
        if (snap.riskLevel == RiskLevel::Warning || snap.riskLevel == RiskLevel::Critical) {
            recordEvent(snap, dest, "paste_attempt", "allowed_trusted", EnforcementStatus::Allowed);
        }
        return;
    }

    if (polRes.decision == policy::PolicyDecision::WarnMonitorOnly) {
        promptOpen_.store(false, std::memory_order_release);
        recordEvent(snap, dest, "paste_attempt", "monitor_only", EnforcementStatus::MonitorOnlyHookUnavailable);
        emit monitorOnlyAlert(
            QStringLiteral("notif.monitor_only_title"),
            QStringLiteral("notif.monitor_only_body|%1|%2")
                .arg(QString::fromStdString(riskLevelToString(snap.riskLevel)))
                .arg(snap.riskScore));
        return;
    }

    const std::uint64_t reqId = nextRequestId_.fetch_add(1, std::memory_order_relaxed);

    ApprovalContext ctx{};
    ctx.clipboardSequence = snap.sequenceNumber;
    ctx.contentFingerprint = snap.contentHash;
    ctx.destinationPid = dest.processId;
    ctx.destinationNormalizedPath = dest.normalizedPath;
    ctx.destinationHwnd = reinterpret_cast<std::uintptr_t>(evt.foregroundHwnd);

    PendingRequestState state{};
    state.requestId = reqId;
    state.shortcut = evt.shortcut;
    state.snapshot = snap;
    state.destination = dest;
    state.token = ApprovalToken(ctx, ApprovalToken::Clock::now(), std::chrono::milliseconds{ttlMs});

    {
        std::lock_guard lock(pendingMutex_);
        pendingRequest_ = state;
    }

    PendingPastePrompt prompt{};
    prompt.requestId = reqId;
    prompt.shortcut = evt.shortcut;
    prompt.snapshot = std::move(snap);
    prompt.destination = dest;
    prompt.prominent = (polRes.decision == policy::PolicyDecision::ConfirmProminent);
    prompt.approvalTtlMs = ttlMs;

    emit confirmationRequested(prompt);
}

void PasteCoordinator::resolveConfirmation(std::uint64_t requestId, ConfirmationChoice choice) {
    std::optional<PendingRequestState> state;
    {
        std::lock_guard lock(pendingMutex_);
        if (!pendingRequest_.has_value() || pendingRequest_->requestId != requestId) {
            promptOpen_.store(false, std::memory_order_release);
            return;
        }
        state = std::move(pendingRequest_);
        pendingRequest_.reset();
    }
    promptOpen_.store(false, std::memory_order_release);

    // Handle CopyGuard quarantine decision
    if (state->isCopyGuard) {
        struct QuarantineScrubber {
            std::string& buf;
            ~QuarantineScrubber() { ClipboardSnapshotService::secureErase(buf); }
        } scrubber{state->quarantinedUtf8};

        if (choice == ConfirmationChoice::Cancel) {
            state->token.invalidate();
            recordEvent(state->snapshot, state->destination, "copy_attempt", "copy_blocked", EnforcementStatus::CancelledByUser);
            return;
        }

        if (choice == ConfirmationChoice::TrustAndAllowOnce && !state->destination.isUnknown()) {
            addTrustedApp(
                state->destination.executablePath,
                wideToUtf8Lossy(state->destination.executableName),
                "Trusted from Copy Guard prompt");
        }

        // Mark this content hash as just-approved BEFORE restoring clipboard so
        // any delayed/bumped WM_CLIPBOARDUPDATE from OS/Clipboard History never re-prompts.
        {
            std::lock_guard lock(quarantineMutex_);
            approvedCopyHash_ = state->snapshot.contentHash;
        }

        if (win32HooksEnabled_ && !state->quarantinedUtf8.empty()) {
            std::uint32_t restoredSeq = 0;
            if (platform::win::ClipboardListener::setClipboardUtf8Text(
                    clipboardListener_.hwnd(), state->quarantinedUtf8, &restoredSeq)) {
                ignoredSelfSequence_.store(restoredSeq, std::memory_order_release);
            }
        }

        recordEvent(state->snapshot, state->destination, "copy_attempt", "copy_allowed_once", EnforcementStatus::ApprovedReplayed);
        return;
    }

    HWND targetHwnd = reinterpret_cast<HWND>(state->destination.windowHandle);

    if (choice == ConfirmationChoice::Cancel) {
        state->token.invalidate();
        recordEvent(state->snapshot, state->destination, "paste_attempt", "cancelled", EnforcementStatus::CancelledByUser);
        if (win32HooksEnabled_ && targetHwnd != nullptr && ::IsWindow(targetHwnd)) {
            ::SetForegroundWindow(targetHwnd);
        }
        return;
    }

    if (choice == ConfirmationChoice::TrustAndAllowOnce && !state->destination.isUnknown()) {
        addTrustedApp(
            state->destination.executablePath,
            wideToUtf8Lossy(state->destination.executableName),
            "Trusted from confirmation prompt");
    }

    if (win32HooksEnabled_ && targetHwnd != nullptr && ::IsWindow(targetHwnd)) {
        ::SetForegroundWindow(targetHwnd);
        std::this_thread::sleep_for(std::chrono::milliseconds{60});
    }

    ApprovalContext currentCtx{};
    if (win32HooksEnabled_) {
        const std::uint32_t liveSeq = platform::win::ClipboardListener::currentSequenceNumber();
        const ClipboardSnapshot liveSnap = latestSnapshot();
        const HWND liveFg = ::GetForegroundWindow();
        const ProcessIdentity liveDest = platform::win::ForegroundProcessResolver::resolveWindow(liveFg);

        currentCtx.clipboardSequence = liveSeq;
        currentCtx.contentFingerprint = (liveSnap.sequenceNumber == liveSeq) ? liveSnap.contentHash : std::string{};
        currentCtx.destinationPid = liveDest.processId;
        currentCtx.destinationNormalizedPath = liveDest.normalizedPath;
        currentCtx.destinationHwnd = reinterpret_cast<std::uintptr_t>(liveFg);
    } else {
        // Test mode without live Win32 hooks
        const ClipboardSnapshot liveSnap = latestSnapshot();
        currentCtx.clipboardSequence = liveSnap.sequenceNumber;
        currentCtx.contentFingerprint = liveSnap.contentHash;
        currentCtx.destinationPid = state->destination.processId;
        currentCtx.destinationNormalizedPath = state->destination.normalizedPath;
        currentCtx.destinationHwnd = state->destination.windowHandle;
    }

    const EnforcementStatus tokenStatus = state->token.validateAndConsume(currentCtx, ApprovalToken::Clock::now());
    if (tokenStatus != EnforcementStatus::ApprovedReplayed) {
        recordEvent(state->snapshot, state->destination, "paste_attempt", "invalidated", tokenStatus);
        return;
    }

    if (state->destination.accessDenied) {
        recordEvent(state->snapshot, state->destination, "paste_attempt", "replay_blocked_uipi", EnforcementStatus::ReplayFailedUipiOrFocus);
        return;
    }

    if (win32HooksEnabled_) {
        const bool ok = platform::win::KeyboardHook::replayPaste(state->shortcut);
        const EnforcementStatus finalStatus = ok ? EnforcementStatus::ApprovedReplayed : EnforcementStatus::ReplayFailedUipiOrFocus;
        recordEvent(state->snapshot, state->destination, "paste_attempt",
                    choice == ConfirmationChoice::TrustAndAllowOnce ? "trusted_and_allowed_once" : "approved_once",
                    finalStatus);
    } else {
        recordEvent(state->snapshot, state->destination, "paste_attempt",
                    choice == ConfirmationChoice::TrustAndAllowOnce ? "trusted_and_allowed_once" : "approved_once",
                    EnforcementStatus::ApprovedReplayed);
    }
}

void PasteCoordinator::recordEvent(
    const ClipboardSnapshot& snapshot,
    const ProcessIdentity& dest,
    const std::string& eventType,
    const std::string& decision,
    EnforcementStatus enforcementStatus) {
    if (!settings().historyEnabled) {
        return;
    }

    storage::SecurityEventRecord rec{};
    rec.eventType = eventType;
    rec.riskLevel = riskLevelToString(snapshot.riskLevel);
    rec.riskScore = snapshot.riskScore;
    rec.destinationName = dest.resolved ? wideToUtf8Lossy(dest.executableName)
                                        : (dest.accessDenied ? "Unknown (Elevated)" : "");
    rec.destinationExecutable = dest.resolved ? wideToUtf8Lossy(dest.executablePath) : "";
    for (const auto& f : snapshot.findings) {
        rec.ruleIds.push_back(f.ruleId);
    }
    rec.decision = decision;
    rec.contentFingerprint = snapshot.contentHash;
    rec.clipboardSequence = snapshot.sequenceNumber;
    rec.detailsRedacted = buildRedactedDetails(snapshot);
    rec.enforcementStatus = toString(enforcementStatus);

    if (eventRepo_.insertEvent(rec)) {
        QMetaObject::invokeMethod(this, [this, rec]() {
            emit eventRecorded(rec);
        }, Qt::QueuedConnection);
    }
}

void PasteCoordinator::simulateClipboardCaptureForTest(ClipboardCapture&& capture) {
    handleClipboardCapture(std::move(capture));
}

void PasteCoordinator::simulatePasteIntentForTest(
    const platform::win::PasteIntentEvent& evt,
    const ProcessIdentity& dest) {
    processPasteIntentOnUiThread(evt, dest);
}

} // namespace csg::enforcement
