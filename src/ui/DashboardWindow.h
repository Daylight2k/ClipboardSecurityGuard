#pragma once

#include "enforcement/PasteCoordinator.h"
#include "ui/HistoryWidget.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QLabel>
#include <QMainWindow>
#include <QPushButton>

namespace csg::ui {

class DashboardWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit DashboardWindow(
        enforcement::PasteCoordinator& coordinator,
        QWidget* parent = nullptr);

public slots:
    void updateStatus(enforcement::GuardStatus status, const QString& detail);
    void updateProtectionMode(policy::ProtectionMode mode);
    void updateSnapshot(const ClipboardSnapshot& snapshot);
    void refreshMetricsAndHistory();
    void retranslateUi();

signals:
    void toggleMonitoringRequested();
    void protectionModeSelected(csg::policy::ProtectionMode mode);
    void openTrustedAppsRequested();
    void openSettingsRequested();
    void openDiagnosticsRequested();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    enforcement::PasteCoordinator& coordinator_;

    QLabel* statusBadge_ = nullptr;
    QLabel* statusDetailLabel_ = nullptr;
    QLabel* modeLabel_ = nullptr;
    QComboBox* modeCombo_ = nullptr;
    QPushButton* toggleBtn_ = nullptr;

    QLabel* currentRiskTitle_ = nullptr;
    QLabel* currentRiskValue_ = nullptr;
    QLabel* lastAnalyzedTitle_ = nullptr;
    QLabel* lastAnalyzedValue_ = nullptr;
    QLabel* warningTodayTitle_ = nullptr;
    QLabel* warningTodayValue_ = nullptr;
    QLabel* criticalTodayTitle_ = nullptr;
    QLabel* criticalTodayValue_ = nullptr;

    QPushButton* trustedBtn_ = nullptr;
    QPushButton* settingsBtn_ = nullptr;
    QPushButton* testBtn_ = nullptr;
    QLabel* histLabel_ = nullptr;

    HistoryWidget* historyWidget_ = nullptr;

    enforcement::GuardStatus lastStatus_ = enforcement::GuardStatus::Paused;
    QString lastDetail_;
    ClipboardSnapshot lastSnapshot_;
};

} // namespace csg::ui
