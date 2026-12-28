#pragma once

#include "enforcement/PasteCoordinator.h"

#include <QAction>
#include <QIcon>
#include <QMenu>
#include <QObject>
#include <QSystemTrayIcon>

namespace csg::ui {

class TrayController : public QObject {
    Q_OBJECT

public:
    explicit TrayController(QObject* parent = nullptr);
    ~TrayController() override = default;

    void show();
    void updateStatus(enforcement::GuardStatus status, const QString& detail);
    void updateRecentAlert(const QString& summary);
    void showNotification(const QString& title, const QString& message, bool isWarning = false);
    void retranslateUi();

signals:
    void openDashboardRequested();
    void toggleMonitoringRequested();
    void openTrustedAppsRequested();
    void openSettingsRequested();
    void exitRequested();

private:
    static QIcon createStatusIcon(enforcement::GuardStatus status);

    QSystemTrayIcon* trayIcon_ = nullptr;
    QMenu* menu_ = nullptr;
    QAction* openDashAction_ = nullptr;
    QAction* toggleAction_ = nullptr;
    QAction* recentAlertAction_ = nullptr;
    QAction* trustedAction_ = nullptr;
    QAction* settingsAction_ = nullptr;
    QAction* exitAction_ = nullptr;

    enforcement::GuardStatus lastStatus_ = enforcement::GuardStatus::Paused;
    QString lastDetail_;
    QString lastAlertSummary_;
};

} // namespace csg::ui
