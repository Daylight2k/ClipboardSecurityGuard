#pragma once

#include "enforcement/PasteCoordinator.h"

#include <QAction>
#include <QIcon>
#include <QMenu>
#include <QObject>
#include <QSystemTrayIcon>
#include <QTimer>

namespace csg::ui {

class TrayController : public QObject {
    Q_OBJECT

public:
    explicit TrayController(QObject* parent = nullptr);
    ~TrayController() override = default;

    void show();
    void updateStatus(enforcement::GuardStatus status, const QString& detail);
    void updateProtectionMode(policy::ProtectionMode mode);
    void updateRecentAlert(const QString& summary);
    void showNotification(const QString& title, const QString& message, bool isWarning = false);
    void retranslateUi();

signals:
    void openDashboardRequested();
    void cycleModeRequested();
    void toggleMonitoringRequested();
    void openTrustedAppsRequested();
    void openSettingsRequested();
    void exitRequested();

private:
    static QIcon createStatusIcon(enforcement::GuardStatus status, policy::ProtectionMode mode);

    QSystemTrayIcon* trayIcon_ = nullptr;
    QMenu* menu_ = nullptr;
    QAction* openDashAction_ = nullptr;
    QAction* toggleAction_ = nullptr;
    QAction* recentAlertAction_ = nullptr;
    QAction* trustedAction_ = nullptr;
    QAction* settingsAction_ = nullptr;
    QAction* exitAction_ = nullptr;

    enforcement::GuardStatus lastStatus_ = enforcement::GuardStatus::Paused;
    policy::ProtectionMode lastMode_ = policy::ProtectionMode::PasteGuard;
    QString lastDetail_;
    QString lastAlertSummary_;
    QTimer singleClickTimer_;
};

} // namespace csg::ui
