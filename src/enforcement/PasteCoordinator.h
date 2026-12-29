#pragma once

#include "analysis/RiskEngine.h"
#include "analysis/RuleEngine.h"
#include "clipboard/ClipboardSnapshot.h"
#include "common/AnalysisWorker.h"
#include "common/Types.h"
#include "enforcement/ApprovalToken.h"
#include "platform/windows/ClipboardListener.h"
#include "platform/windows/KeyboardHook.h"
#include "policy/PolicyEngine.h"
#include "policy/TrustedAppStore.h"
#include "storage/Database.h"
#include "storage/EventRepository.h"

#include <QObject>
#include <QString>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace csg::enforcement {

enum class GuardStatus {
    Paused = 0,
    Monitoring = 1,
    Degraded = 2,
    Error = 3
};

enum class ConfirmationChoice {
    Cancel = 0,
    AllowOnce = 1,
    TrustAndAllowOnce = 2
};

struct PendingPastePrompt {
    std::uint64_t requestId = 0;
    PasteShortcut shortcut = PasteShortcut::CtrlV;
    ClipboardSnapshot snapshot;
    ProcessIdentity destination;
    bool prominent = false;
    bool isCopyGuard = false;
    int approvalTtlMs = 30000;
};

class PasteCoordinator : public QObject {
    Q_OBJECT

public:
    explicit PasteCoordinator(storage::Database& database, QObject* parent = nullptr);
    ~PasteCoordinator() override;

    PasteCoordinator(const PasteCoordinator&) = delete;
    PasteCoordinator& operator=(const PasteCoordinator&) = delete;

    // Initializes settings, trusted apps, and optionally starts monitoring.
    void initialize(bool installWin32Hooks = true);
    void shutdown();

    bool startMonitoring(bool installWin32Hooks = true);
    void pauseMonitoring();

    [[nodiscard]] GuardStatus status() const noexcept { return status_.load(std::memory_order_acquire); }
    [[nodiscard]] bool isMonitoring() const noexcept;
    [[nodiscard]] bool isHookAvailable() const noexcept { return hookAvailable_.load(std::memory_order_acquire); }
    [[nodiscard]] QString statusDetail() const;

    [[nodiscard]] policy::AppSettings settings() const;
    bool updateSettings(const policy::AppSettings& newSettings);
    [[nodiscard]] policy::ProtectionMode protectionMode() const;
    bool setProtectionMode(policy::ProtectionMode mode);

    [[nodiscard]] std::vector<policy::TrustedAppEntry> trustedApps() const;
    bool addTrustedApp(const std::wstring& exePath, const std::string& displayName, const std::string& note = {});
    bool removeTrustedApp(const std::wstring& normalizedPath);
    bool setTrustedAppEnabled(const std::wstring& normalizedPath, bool enabled);

    [[nodiscard]] ClipboardSnapshot latestSnapshot() const;
    [[nodiscard]] storage::EventRepository& eventRepository() noexcept { return eventRepo_; }

    // Local-only test sandbox analyzer (does not touch clipboard or network).
    [[nodiscard]] ClipboardSnapshot analyzeSampleText(std::string_view utf8Text) const;

    // Called by UI when user responds to a confirmation prompt.
    void resolveConfirmation(std::uint64_t requestId, ConfirmationChoice choice);

    // Exposed for automated integration tests to inject synthetic paste intents.
    void simulateClipboardCaptureForTest(ClipboardCapture&& capture);
    void simulatePasteIntentForTest(const platform::win::PasteIntentEvent& evt, const ProcessIdentity& dest);

signals:
    void statusChanged(csg::enforcement::GuardStatus status, const QString& detail);
    void protectionModeChanged(csg::policy::ProtectionMode mode);
    void snapshotAnalyzed(const csg::ClipboardSnapshot& snapshot);
    void confirmationRequested(const csg::enforcement::PendingPastePrompt& prompt);
    void confirmationInvalidated(std::uint64_t requestId, const QString& reason);
    void eventRecorded(const csg::storage::SecurityEventRecord& record);
    void monitorOnlyAlert(const QString& title, const QString& body);

private:
    struct PendingRequestState {
        std::uint64_t requestId = 0;
        PasteShortcut shortcut = PasteShortcut::CtrlV;
        ClipboardSnapshot snapshot;
        ProcessIdentity destination;
        ApprovalToken token;
        bool isCopyGuard = false;
        std::string quarantinedUtf8; // Transient in-memory only for CopyGuard restore; scrubbed on resolve/exit.
    };

    void setStatus(GuardStatus status, const QString& detail);
    void handleClipboardCapture(ClipboardCapture&& capture, bool isInitialRead = false);
    void handleAnalysisCompleted(ClipboardSnapshot&& snapshot);
    bool handleHookPasteIntent(const platform::win::PasteIntentEvent& evt);
    void processPasteIntentOnUiThread(
        const platform::win::PasteIntentEvent& evt,
        std::optional<ProcessIdentity> preResolvedDest = std::nullopt);
    void recordEvent(
        const ClipboardSnapshot& snapshot,
        const ProcessIdentity& dest,
        const std::string& eventType,
        const std::string& decision,
        EnforcementStatus enforcementStatus);

    storage::Database& db_;
    storage::EventRepository eventRepo_;

    platform::win::ClipboardListener clipboardListener_;
    platform::win::KeyboardHook keyboardHook_;
    AnalysisWorker analysisWorker_;

    mutable std::mutex engineMutex_;
    analysis::RuleEngine ruleEngine_;
    analysis::RiskEngine riskEngine_;
    policy::PolicyEngine policyEngine_;
    policy::TrustedAppStore trustedApps_;

    mutable std::mutex snapshotMutex_;
    ClipboardSnapshot latestSnapshot_;

    mutable std::mutex pendingMutex_;
    std::optional<PendingRequestState> pendingRequest_;
    std::atomic<std::uint64_t> nextRequestId_{1};

    std::atomic<GuardStatus> status_{GuardStatus::Paused};
    mutable std::mutex statusMutex_;
    QString statusDetail_ = "Paused";

    mutable std::mutex quarantineMutex_;
    std::uint32_t pendingCopySeq_ = 0;
    std::string pendingCopyUtf8_;
    std::optional<ProcessIdentity> pendingCopySource_;
    std::string approvedCopyHash_;
    std::atomic<std::uint32_t> ignoredSelfSequence_{0};

    std::atomic<std::uint32_t> flaggedSequence_{0};
    std::atomic<bool> hookAvailable_{false};
    std::atomic<bool> monitoring_{false};
    std::atomic<bool> promptOpen_{false};
    bool win32HooksEnabled_ = true;
};

} // namespace csg::enforcement

Q_DECLARE_METATYPE(csg::enforcement::GuardStatus)
Q_DECLARE_METATYPE(csg::policy::ProtectionMode)
Q_DECLARE_METATYPE(csg::ClipboardSnapshot)
Q_DECLARE_METATYPE(csg::enforcement::PendingPastePrompt)
Q_DECLARE_METATYPE(csg::storage::SecurityEventRecord)
