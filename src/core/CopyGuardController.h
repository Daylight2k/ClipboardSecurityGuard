#pragma once

#include "core/ContentGuardEngine.h"
#include "core/SettingsStore.h"
#include "platform/windows/ClipboardListener.h"

#include <QObject>
#include <QStringList>

#include <cstdint>
#include <filesystem>
#include <string>

namespace csg::core {

class CopyGuardController : public QObject {
    Q_OBJECT

public:
    explicit CopyGuardController(
        std::filesystem::path settingsPath = SettingsStore::defaultSettingsPath(),
        QObject* parent = nullptr);
    ~CopyGuardController() override;

    void initialize(bool installClipboardListener = true);
    void shutdown();

    [[nodiscard]] const UserSettings& settings() const noexcept { return settings_; }
    [[nodiscard]] bool isEnabled() const noexcept { return settings_.enabled; }

    void setEnabled(bool enabled);
    void updateSettings(const UserSettings& newSettings);

    // Called by AlertDialog when user chooses Mask (true) or Keep Original (false).
    void resolveAlert(std::uint64_t alertId, bool maskWithStars);

    // Testing helpers (no Win32 clipboard side effects when win32ListenerEnabled_ is false).
    void simulateClipboardCaptureForTest(ClipboardCapture&& capture);
    [[nodiscard]] const std::string& lastWrittenTextForTest() const noexcept { return lastWrittenTextForTest_; }
    [[nodiscard]] const std::string& lastWrittenHtmlForTest() const noexcept { return lastWrittenHtmlForTest_; }
    [[nodiscard]] bool clipboardWasQuarantinedForTest() const noexcept { return clipboardWasQuarantinedForTest_; }
    [[nodiscard]] bool clipboardWasRestoredForTest() const noexcept { return clipboardWasRestoredForTest_; }
    [[nodiscard]] bool isAlertOpen() const noexcept { return alertOpen_; }

signals:
    void enabledChanged(bool enabled);
    void settingsChanged();
    void alertDismissed();
    void alertTriggered(
        std::uint64_t alertId,
        int secretCount,
        int emailCount,
        int customCount,
        const QStringList& secretItems,
        const QStringList& emailItems,
        const QStringList& customItems);

private:
    void startListening();
    void stopListening();
    void clearPendingQuarantine() noexcept;
    void handleCapture(ClipboardCapture&& capture);
    [[nodiscard]] static std::uint64_t hashText(std::string_view text) noexcept;

    std::filesystem::path settingsPath_;
    UserSettings settings_;
    ContentGuardEngine engine_;
    platform::win::ClipboardListener listener_;

    bool win32ListenerEnabled_ = true;
    bool alertOpen_ = false;
    std::uint64_t currentAlertId_ = 0;
    std::uint32_t ignoreSequence_ = 0;
    std::uint64_t lastApprovedHash_ = 0;

    std::string pendingOriginalUtf8_;
    std::string pendingMaskedUtf8_;
    std::string pendingMaskedCfHtml_;
    std::vector<SavedClipboardFormat> pendingSavedFormats_;
    std::string lastWrittenTextForTest_;
    std::string lastWrittenHtmlForTest_;
    bool clipboardWasQuarantinedForTest_ = false;
    bool clipboardWasRestoredForTest_ = false;
};

} // namespace csg::core
