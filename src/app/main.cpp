#include "app/Application.h"

#include "platform/windows/Win32Handles.h"
#include "ui/I18n.h"
#include "ui/Theme.h"

#include <Windows.h>

#include <QApplication>
#include <QMessageBox>
#include <QStringList>

int main(int argc, char* argv[]) {
    // Single-instance guard (user-local mutex, no admin required).
    csg::platform::win::UniqueHandle instanceMutex(
        ::CreateMutexW(nullptr, FALSE, L"Local\\ClipboardSecurityGuard_SingleInstance_V1"));
    const bool alreadyRunning = (::GetLastError() == ERROR_ALREADY_EXISTS);

    QApplication qtApp(argc, argv);
    qtApp.setStyle(csg::ui::Theme::createStyle());
    qtApp.setPalette(csg::ui::Theme::lightPalette());
    qtApp.setStyleSheet(csg::ui::Theme::appStylesheet());
    qtApp.setApplicationName("Clipboard Security Guard");
    qtApp.setOrganizationName("ClipboardSecurityGuard");
    qtApp.setWindowIcon(csg::ui::I18n::createAppIcon());
    qtApp.setQuitOnLastWindowClosed(false);

    if (alreadyRunning) {
        QMessageBox::information(
            nullptr,
            "Clipboard Security Guard",
            "Clipboard Security Guard is already running in the system tray.");
        return 0;
    }

    const QStringList args = qtApp.arguments();
    const bool showDashboard = args.contains("--show-dashboard");

    csg::app::Application app;
    if (!app.start(showDashboard)) {
        return 1;
    }

    return qtApp.exec();
}
