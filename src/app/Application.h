#pragma once

#include "enforcement/PasteCoordinator.h"
#include "storage/Database.h"
#include "ui/ConfirmationDialog.h"
#include "ui/DashboardWindow.h"
#include "ui/SettingsWindow.h"
#include "ui/TrayController.h"

#include <QObject>
#include <QPointer>

#include <memory>

namespace csg::app {

class Application : public QObject {
    Q_OBJECT

public:
    explicit Application(QObject* parent = nullptr);
    ~Application() override;

    [[nodiscard]] bool start(bool showDashboardOnLaunch = false);
    void shutdown();

private slots:
    void onToggleMonitoring();
    void onConfirmationRequested(const csg::enforcement::PendingPastePrompt& prompt);
    void onConfirmationInvalidated(std::uint64_t requestId, const QString& reason);
    void onSnapshotAnalyzed(const csg::ClipboardSnapshot& snapshot);
    void onMonitorOnlyAlert(const QString& title, const QString& body);

private:
    storage::Database database_;
    std::unique_ptr<enforcement::PasteCoordinator> coordinator_;
    std::unique_ptr<ui::TrayController> tray_;
    std::unique_ptr<ui::DashboardWindow> dashboard_;
    std::unique_ptr<ui::SettingsWindow> settings_;
    QPointer<ui::ConfirmationDialog> activeDialog_;
};

} // namespace csg::app
