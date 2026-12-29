#include "ui/TrayController.h"

#include "ui/I18n.h"

#include <QPainter>
#include <QPainterPath>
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

    // Single-click cycles Off -> Paste -> Copy -> Off; Double-click opens Dashboard
    // without accidentally changing the mode.
    singleClickTimer_.setSingleShot(true);
    singleClickTimer_.setInterval(240);
    connect(&singleClickTimer_, &QTimer::timeout, this, &TrayController::cycleModeRequested);

    connect(trayIcon_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::DoubleClick) {
            singleClickTimer_.stop();
            emit openDashboardRequested();
        } else if (reason == QSystemTrayIcon::Trigger) {
            singleClickTimer_.start();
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

void TrayController::updateProtectionMode(policy::ProtectionMode mode) {
    lastMode_ = mode;
    updateStatus(lastStatus_, lastDetail_);
}

void TrayController::updateStatus(enforcement::GuardStatus status, const QString& detail) {
    lastStatus_ = status;
    lastDetail_ = detail;
    trayIcon_->setIcon(createStatusIcon(status, lastMode_));

    QString tooltip;
    switch (status) {
        case enforcement::GuardStatus::Monitoring:
            tooltip = (lastMode_ == policy::ProtectionMode::CopyGuard)
                ? I18n::tr("tray.tooltip_copy")
                : I18n::tr("tray.tooltip_paste");
            toggleAction_->setText(I18n::tr("tray.monitoring_on"));
            break;
        case enforcement::GuardStatus::Degraded:
            tooltip = I18n::tr("tray.tooltip_degraded");
            toggleAction_->setText(I18n::tr("tray.monitoring_degraded"));
            break;
        case enforcement::GuardStatus::Paused:
            tooltip = I18n::tr("tray.tooltip_off");
            toggleAction_->setText(I18n::tr("tray.monitoring_paused"));
            break;
        case enforcement::GuardStatus::Error:
            tooltip = I18n::tr("tray.tooltip_error");
            toggleAction_->setText(I18n::tr("tray.monitoring_error"));
            break;
    }
    trayIcon_->setToolTip(tooltip);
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

QIcon TrayController::createStatusIcon(enforcement::GuardStatus status, policy::ProtectionMode mode) {
    QPixmap pix(32, 32);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Match the 3-state Dashboard switch colors:
    // Off = Gray (#64748b), Paste = Blue (#0067c0), Copy = Green (#1f9d55)
    QColor fill;
    switch (status) {
        case enforcement::GuardStatus::Monitoring:
            fill = (mode == policy::ProtectionMode::CopyGuard) ? QColor("#1f9d55") : QColor("#0067c0");
            break;
        case enforcement::GuardStatus::Paused:
            fill = QColor("#64748b");
            break;
        case enforcement::GuardStatus::Degraded:
            fill = QColor("#d97706");
            break;
        case enforcement::GuardStatus::Error:
            fill = QColor("#c62828");
            break;
    }

    QPolygon shield;
    shield << QPoint(16, 2) << QPoint(28, 7) << QPoint(26, 20) << QPoint(16, 30) << QPoint(6, 20) << QPoint(4, 7);
    p.setPen(QPen(Qt::white, 1.5));
    p.setBrush(fill);
    p.drawPolygon(shield);

    p.setPen(QPen(Qt::white, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    if (status == enforcement::GuardStatus::Monitoring) {
        if (mode == policy::ProtectionMode::CopyGuard) {
            // Inner shield emblem for Copy Guard (green)
            QPainterPath inner;
            inner.moveTo(16.0, 9.5);
            inner.lineTo(21.5, 12.0);
            inner.lineTo(20.8, 17.5);
            inner.quadTo(19.5, 21.5, 16.0, 23.0);
            inner.quadTo(12.5, 21.5, 11.2, 17.5);
            inner.lineTo(10.5, 12.0);
            inner.closeSubpath();
            p.drawPath(inner);
        } else {
            // Checkmark emblem for Paste Guard (blue)
            p.drawLine(11, 16, 15, 20);
            p.drawLine(15, 20, 22, 12);
        }
    } else if (status == enforcement::GuardStatus::Paused) {
        // Off slash circle (gray)
        p.setPen(QPen(Qt::white, 2.0, Qt::SolidLine, Qt::RoundCap));
        p.drawEllipse(QRectF(10.5, 10.5, 11.0, 11.0));
        p.drawLine(QPointF(12.5, 19.5), QPointF(19.5, 12.5));
    } else {
        p.drawLine(16, 10, 16, 18);
        p.drawPoint(16, 22);
    }

    return QIcon(pix);
}

} // namespace csg::ui
