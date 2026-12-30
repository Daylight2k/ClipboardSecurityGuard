#pragma once

#include "core/CopyGuardController.h"
#include "ui/AlertDialog.h"
#include "ui/MainWindow.h"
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

    bool start(bool showWindowOnLaunch);
    void shutdown();

private slots:
    void onAlertTriggered(
        std::uint64_t alertId,
        int secretCount,
        int emailCount,
        int customCount,
        const QStringList& secretItems,
        const QStringList& emailItems,
        const QStringList& customItems);
    void onAlertDismissed();

private:
    std::unique_ptr<core::CopyGuardController> controller_;
    std::unique_ptr<ui::TrayController> tray_;
    std::unique_ptr<ui::MainWindow> mainWindow_;
    QPointer<ui::AlertDialog> activeAlert_;
    std::uint64_t activeAlertId_ = 0;
};

} // namespace csg::app
