#include "ui/TrayController.h"

#include "ui/I18n.h"

#include <QPainter>
#include <QPixmap>
#include <QPolygon>

namespace csg::ui {

TrayController::TrayController(QObject* parent) : QObject(parent) {
    trayIcon_ = new QSystemTrayIcon(this);
    menu_ = new QMenu();

    openDashAction_ = menu_->addAction("");
    toggleAction_ = menu_->addAction("");
    menu_->addSeparator();

    recentAlertAction_ = menu_->addAction("");
    recentAlertAction_->setEnabled(false);
    menu_->addSeparator();

    trustedAction_ = menu_->addAction("");
    settingsAction_ = menu_->addAction("");
    menu_->addSeparator();

    exitAction_ = menu_->addAction("");

    trayIcon_->setContextMenu(menu_);
    retranslateUi();
    updateStatus(enforcement::GuardStatus::Paused, "Initializing…");

    connect(openDashAction_, &QAction::triggered, this, &TrayController::openDashboardRequested);
    connect(toggleAction_, &QAction::triggered, this, &TrayController::toggleMonitoringRequested);
    connect(trustedAction_, &QAction::triggered, this, &TrayController::openTrustedAppsRequested);
    connect(settingsAction_, &QAction::triggered, this, &TrayController::openSettingsRequested);
    connect(exitAction_, &QAction::triggered, this, &TrayController::exitRequested);

    connect(trayIcon_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::DoubleClick || reason == QSystemTrayIcon::Trigger) {
            emit openDashboardRequested();
        }
    });
}

void TrayController::show() {
    trayIcon_->show();
}

void TrayController::retranslateUi() {
    openDashAction_->setText(I18n::tr("tray.open_dashboard"));
    trustedAction_->setText(I18n::tr("tray.trusted_apps"));
    settingsAction_->setText(I18n::tr("tray.settings"));
    exitAction_->setText(I18n::tr("tray.exit"));
    if (lastAlertSummary_.isEmpty()) {
        recentAlertAction_->setText(I18n::tr("tray.recent_alert_none"));
    } else {
        recentAlertAction_->setText(I18n::tr("tray.recent_alert_fmt").arg(lastAlertSummary_));
    }
    updateStatus(lastStatus_, lastDetail_);
}

void TrayController::updateStatus(enforcement::GuardStatus status, const QString& detail) {
    lastStatus_ = status;
    lastDetail_ = detail;
    trayIcon_->setIcon(createStatusIcon(status));

    QString locStatus;
    switch (status) {
        case enforcement::GuardStatus::Monitoring:
            locStatus = I18n::tr("status.monitoring");
            toggleAction_->setText(I18n::tr("tray.monitoring_on"));
            break;
        case enforcement::GuardStatus::Degraded:
            locStatus = I18n::tr("status.degraded");
            toggleAction_->setText(I18n::tr("tray.monitoring_degraded"));
            break;
        case enforcement::GuardStatus::Paused:
            locStatus = I18n::tr("status.paused");
            toggleAction_->setText(I18n::tr("tray.monitoring_paused"));
            break;
        case enforcement::GuardStatus::Error:
            locStatus = I18n::tr("status.error");
            toggleAction_->setText(I18n::tr("tray.monitoring_error"));
            break;
    }
    trayIcon_->setToolTip(QString("Clipboard Security Guard — %1").arg(locStatus));
}

void TrayController::updateRecentAlert(const QString& summary) {
    lastAlertSummary_ = summary;
    recentAlertAction_->setText(I18n::tr("tray.recent_alert_fmt").arg(summary));
}

void TrayController::showNotification(const QString& title, const QString& message, bool isWarning) {
    if (QSystemTrayIcon::supportsMessages()) {
        trayIcon_->showMessage(
            title,
            message,
            isWarning ? QSystemTrayIcon::Warning : QSystemTrayIcon::Information,
            4000);
    }
}

QIcon TrayController::createStatusIcon(enforcement::GuardStatus status) {
    QPixmap pix(32, 32);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    QColor fill;
    switch (status) {
        case enforcement::GuardStatus::Monitoring: fill = QColor("#1f8b4c"); break;
        case enforcement::GuardStatus::Paused:     fill = QColor("#6c757d"); break;
        case enforcement::GuardStatus::Degraded:   fill = QColor("#d97706"); break;
        case enforcement::GuardStatus::Error:      fill = QColor("#c62828"); break;
    }

    QPolygon shield;
    shield << QPoint(16, 2) << QPoint(28, 7) << QPoint(26, 20) << QPoint(16, 30) << QPoint(6, 20) << QPoint(4, 7);
    p.setPen(QPen(Qt::white, 1.5));
    p.setBrush(fill);
    p.drawPolygon(shield);

    p.setPen(QPen(Qt::white, 2.5));
    if (status == enforcement::GuardStatus::Monitoring) {
        p.drawLine(11, 16, 15, 20);
        p.drawLine(15, 20, 22, 12);
    } else if (status == enforcement::GuardStatus::Paused) {
        p.drawLine(13, 11, 13, 21);
        p.drawLine(19, 11, 19, 21);
    } else {
        p.drawLine(16, 10, 16, 18);
        p.drawPoint(16, 22);
    }

    return QIcon(pix);
}

} // namespace csg::ui
