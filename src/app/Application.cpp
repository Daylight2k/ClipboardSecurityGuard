#include "app/Application.h"

#include "common/Logger.h"
#include "ui/I18n.h"

#include <QApplication>
#include <QMessageBox>

namespace csg::app {

Application::Application(QObject* parent) : QObject(parent) {}

Application::~Application() {
    shutdown();
}

bool Application::start(bool showDashboardOnLaunch) {
    const auto dbPath = storage::Database::defaultDatabasePath();
    Logger::instance().setLogFile(dbPath.parent_path() / L"logs" / L"csg.log");
    Logger::instance().info("Application", "Starting Clipboard Security Guard");

    if (!database_.open(dbPath)) {
        Logger::instance().error("Application", "Failed to open SQLite database: " + database_.lastError());
        // Fail-safe (Section 14): continue with in-memory DB if disk DB unavailable, report degraded history.
        (void)database_.open(":memory:");
    }

    // Load saved language before creating UI widgets.
    ui::I18n::setLanguageCode(database_.loadSettings().language);

    coordinator_ = std::make_unique<enforcement::PasteCoordinator>(database_);
    tray_ = std::make_unique<ui::TrayController>();
    dashboard_ = std::make_unique<ui::DashboardWindow>(*coordinator_);

    connect(dashboard_.get(), &ui::DashboardWindow::languageChanged, this, [this]() {
        tray_->retranslateUi();
    });

    connect(coordinator_.get(), &enforcement::PasteCoordinator::statusChanged,
            tray_.get(), &ui::TrayController::updateStatus);
    connect(coordinator_.get(), &enforcement::PasteCoordinator::statusChanged,
            dashboard_.get(), &ui::DashboardWindow::updateStatus);
    connect(coordinator_.get(), &enforcement::PasteCoordinator::protectionModeChanged,
            tray_.get(), &ui::TrayController::updateProtectionMode);
    connect(coordinator_.get(), &enforcement::PasteCoordinator::protectionModeChanged,
            dashboard_.get(), &ui::DashboardWindow::updateProtectionMode);
    connect(coordinator_.get(), &enforcement::PasteCoordinator::snapshotAnalyzed,
            this, &Application::onSnapshotAnalyzed);
    connect(coordinator_.get(), &enforcement::PasteCoordinator::confirmationRequested,
            this, &Application::onConfirmationRequested);
    connect(coordinator_.get(), &enforcement::PasteCoordinator::confirmationInvalidated,
            this, &Application::onConfirmationInvalidated);
    connect(coordinator_.get(), &enforcement::PasteCoordinator::eventRecorded,
            dashboard_.get(), &ui::DashboardWindow::refreshMetricsAndHistory);
    connect(coordinator_.get(), &enforcement::PasteCoordinator::monitorOnlyAlert,
            this, &Application::onMonitorOnlyAlert);

    connect(tray_.get(), &ui::TrayController::openDashboardRequested, this, [this]() {
        dashboard_->showDashboardPage();
        dashboard_->show();
        dashboard_->raise();
        dashboard_->activateWindow();
    });
    connect(tray_.get(), &ui::TrayController::cycleModeRequested, this, [this]() {
        if (!coordinator_) return;
        // Cycle: Off -> Paste Guard -> Copy Guard -> Off (UniKey style)
        if (!coordinator_->isMonitoring()) {
            coordinator_->setProtectionMode(policy::ProtectionMode::PasteGuard);
            coordinator_->startMonitoring(true);
        } else if (coordinator_->protectionMode() == policy::ProtectionMode::PasteGuard) {
            coordinator_->setProtectionMode(policy::ProtectionMode::CopyGuard);
        } else {
            coordinator_->pauseMonitoring();
        }
    });
    connect(tray_.get(), &ui::TrayController::toggleMonitoringRequested, this, &Application::onToggleMonitoring);
    connect(tray_.get(), &ui::TrayController::openTrustedAppsRequested, this, [this]() {
        dashboard_->showSettingsPage(1);
        dashboard_->show();
        dashboard_->raise();
        dashboard_->activateWindow();
    });
    connect(tray_.get(), &ui::TrayController::openSettingsRequested, this, [this]() {
        dashboard_->showSettingsPage(0);
        dashboard_->show();
        dashboard_->raise();
        dashboard_->activateWindow();
    });
    connect(tray_.get(), &ui::TrayController::exitRequested, this, [this]() {
        shutdown();
        QApplication::quit();
    });

    connect(dashboard_.get(), &ui::DashboardWindow::guardSwitchSelected, this, [this](int stateIndex) {
        if (!coordinator_) return;
        if (stateIndex == 0) {
            coordinator_->pauseMonitoring();
            return;
        }
        const auto targetMode = (stateIndex == 2)
            ? policy::ProtectionMode::CopyGuard
            : policy::ProtectionMode::PasteGuard;
        const auto prevMode = coordinator_->protectionMode();
        const bool wasMonitoring = coordinator_->isMonitoring();

        coordinator_->setProtectionMode(targetMode);
        if (!wasMonitoring) {
            coordinator_->startMonitoring(true);
        }
        if (targetMode == policy::ProtectionMode::CopyGuard &&
            (prevMode != policy::ProtectionMode::CopyGuard || !wasMonitoring)) {
            const int maxMb = std::max(1, static_cast<int>(coordinator_->settings().maxTextBytes / (1024 * 1024)));
            QMessageBox::information(
                dashboard_.get(),
                ui::I18n::tr("mode.copy_notice_title"),
                ui::I18n::tr("mode.copy_notice_body").arg(maxMb));
        }
    });

    coordinator_->initialize(true);
    tray_->updateProtectionMode(coordinator_->protectionMode());
    tray_->show();

    if (showDashboardOnLaunch) {
        dashboard_->show();
    }
    return true;
}

void Application::shutdown() {
    if (activeDialog_) {
        activeDialog_->invalidateAndClose(ui::I18n::tr("confirm.invalidated_shutdown"));
    }
    if (coordinator_) {
        coordinator_->shutdown();
    }
    dashboard_.reset();
    tray_.reset();
    coordinator_.reset();
    database_.close();
}

void Application::onToggleMonitoring() {
    if (!coordinator_) return;
    if (coordinator_->isMonitoring()) {
        coordinator_->pauseMonitoring();
    } else {
        coordinator_->startMonitoring(true);
    }
}

void Application::onSnapshotAnalyzed(const ClipboardSnapshot& snapshot) {
    dashboard_->updateSnapshot(snapshot);
    if (snapshot.riskLevel == RiskLevel::Warning || snapshot.riskLevel == RiskLevel::Critical) {
        const QString lvl = (snapshot.riskLevel == RiskLevel::Critical)
            ? ui::I18n::tr("severity.critical")
            : ui::I18n::tr("severity.warning");
        tray_->updateRecentAlert(lvl);
    }
}

void Application::onConfirmationRequested(const enforcement::PendingPastePrompt& prompt) {
    if (activeDialog_) {
        activeDialog_->invalidateAndClose(ui::I18n::tr("confirm.invalidated_superseded"));
    }

    auto* dialog = new ui::ConfirmationDialog(prompt);
    activeDialog_ = dialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose, false);
    dialog->exec();

    const auto choice = dialog->chosenAction();
    const auto reqId = dialog->requestId();
    dialog->deleteLater();
    activeDialog_.clear();

    if (coordinator_) {
        coordinator_->resolveConfirmation(reqId, choice);
    }
}

void Application::onConfirmationInvalidated(std::uint64_t requestId, const QString& reason) {
    if (activeDialog_ && activeDialog_->requestId() == requestId) {
        const std::string key = reason.toStdString();
        activeDialog_->invalidateAndClose(ui::I18n::trKey(key, key));
    }
}

void Application::onMonitorOnlyAlert(const QString& title, const QString& body) {
    if (coordinator_ && coordinator_->settings().showTrayNotifications) {
        const std::string titleKey = title.toStdString();
        const QString locTitle = ui::I18n::trKey(titleKey, titleKey);

        QString locBody;
        if (body.startsWith("notif.monitor_only_body|")) {
            const QStringList parts = body.split('|');
            if (parts.size() >= 2) {
                const QString riskLoc = (parts[1] == "Critical")
                    ? ui::I18n::tr("severity.critical")
                    : ui::I18n::tr("severity.warning");
                locBody = ui::I18n::tr("notif.monitor_only_body").arg(riskLoc);
            }
        }
        if (locBody.isEmpty()) {
            const std::string bodyKey = body.toStdString();
            locBody = ui::I18n::trKey(bodyKey, bodyKey);
        }
        tray_->showNotification(locTitle, locBody, true);
    }
}

} // namespace csg::app
