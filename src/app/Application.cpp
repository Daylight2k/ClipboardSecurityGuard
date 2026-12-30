#include "app/Application.h"

#include "ui/I18n.h"

#include <QApplication>

namespace csg::app {

Application::Application(QObject* parent) : QObject(parent) {}

Application::~Application() {
    shutdown();
}

bool Application::start(bool showWindowOnLaunch) {
    controller_ = std::make_unique<core::CopyGuardController>();
    controller_->initialize(true);

    ui::I18n::setLanguageCode(controller_->settings().language);

    tray_ = std::make_unique<ui::TrayController>();
    mainWindow_ = std::make_unique<ui::MainWindow>(*controller_);

    connect(mainWindow_.get(), &ui::MainWindow::languageChanged, this, [this]() {
        tray_->retranslateUi();
    });

    connect(controller_.get(), &core::CopyGuardController::enabledChanged,
            tray_.get(), &ui::TrayController::updateEnabled);
    connect(controller_.get(), &core::CopyGuardController::alertTriggered,
            this, &Application::onAlertTriggered);
    connect(controller_.get(), &core::CopyGuardController::alertDismissed,
            this, &Application::onAlertDismissed);

    connect(tray_.get(), &ui::TrayController::openWindowRequested, this, [this]() {
        mainWindow_->show();
        mainWindow_->raise();
        mainWindow_->activateWindow();
    });
    connect(tray_.get(), &ui::TrayController::toggleEnabledRequested, this, [this]() {
        if (controller_) {
            controller_->setEnabled(!controller_->isEnabled());
        }
    });
    connect(tray_.get(), &ui::TrayController::exitRequested, this, [this]() {
        shutdown();
        QApplication::quit();
    });

    tray_->updateEnabled(controller_->isEnabled());
    tray_->show();

    if (showWindowOnLaunch) {
        mainWindow_->show();
        mainWindow_->raise();
        mainWindow_->activateWindow();
    }
    return true;
}

void Application::shutdown() {
    if (activeAlert_) {
        activeAlert_->forceCloseWithoutResolve();
    }
    if (controller_) {
        controller_->shutdown();
    }
    mainWindow_.reset();
    tray_.reset();
    controller_.reset();
}

void Application::onAlertDismissed() {
    if (activeAlert_) {
        activeAlert_->forceCloseWithoutResolve();
        activeAlert_ = nullptr;
    }
    activeAlertId_ = 0;
}

void Application::onAlertTriggered(
    std::uint64_t alertId,
    int secretCount,
    int emailCount,
    int customCount,
    const QStringList& secretItems,
    const QStringList& emailItems,
    const QStringList& customItems) {
    if (!controller_) return;

    // Close any previous stale alert without touching the new clipboard copy.
    if (activeAlert_) {
        activeAlert_->forceCloseWithoutResolve();
        activeAlert_ = nullptr;
    }

    auto* dlg = new ui::AlertDialog(
        secretCount, emailCount, customCount, secretItems, emailItems, customItems);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    activeAlert_ = dlg;
    activeAlertId_ = alertId;

    connect(dlg, &QDialog::finished, this, [this, dlg, alertId](int) {
        if (controller_ && dlg->wasExplicitlyChosen()) {
            controller_->resolveAlert(alertId, dlg->shouldMask());
        }
        if (activeAlert_ == dlg) {
            activeAlert_ = nullptr;
            activeAlertId_ = 0;
        }
    });

    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

} // namespace csg::app
