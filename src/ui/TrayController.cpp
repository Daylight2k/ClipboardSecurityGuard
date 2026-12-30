#include "ui/TrayController.h"

#include "ui/I18n.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace csg::ui {

TrayController::TrayController(QObject* parent) : QObject(parent) {
    openAction_ = menu_.addAction("");
    toggleAction_ = menu_.addAction("");
    menu_.addSeparator();
    exitAction_ = menu_.addAction("");

    connect(openAction_, &QAction::triggered, this, &TrayController::openWindowRequested);
    connect(toggleAction_, &QAction::triggered, this, &TrayController::toggleEnabledRequested);
    connect(exitAction_, &QAction::triggered, this, &TrayController::exitRequested);

    trayIcon_.setContextMenu(&menu_);

    singleClickTimer_.setSingleShot(true);
    singleClickTimer_.setInterval(240);
    connect(&singleClickTimer_, &QTimer::timeout, this, &TrayController::toggleEnabledRequested);

    connect(&trayIcon_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::DoubleClick) {
            singleClickTimer_.stop();
            emit openWindowRequested();
        } else if (reason == QSystemTrayIcon::Trigger) {
            singleClickTimer_.start();
        }
    });

    retranslateUi();
}

TrayController::~TrayController() {
    trayIcon_.hide();
}

void TrayController::show() {
    refreshIconAndTooltip();
    trayIcon_.show();
}

void TrayController::updateEnabled(bool enabled) {
    enabled_ = enabled;
    retranslateUi();
}

void TrayController::retranslateUi() {
    openAction_->setText(I18n::tr("tray.open"));
    toggleAction_->setText(I18n::tr(enabled_ ? "tray.turn_off" : "tray.turn_on"));
    exitAction_->setText(I18n::tr("tray.exit"));
    refreshIconAndTooltip();
}

QIcon TrayController::buildTrayIcon(bool enabled) const {
    return I18n::createTrayIcon(enabled);
}

void TrayController::refreshIconAndTooltip() {
    trayIcon_.setIcon(buildTrayIcon(enabled_));
    trayIcon_.setToolTip(I18n::tr(enabled_ ? "tray.tooltip_on" : "tray.tooltip_off"));
}

} // namespace csg::ui
