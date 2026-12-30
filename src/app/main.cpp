#include "app/Application.h"
#include "ui/I18n.h"
#include "ui/Theme.h"

#include <Windows.h>

#include <QApplication>
#include <QStringList>

int main(int argc, char* argv[]) {
    // Single-instance mutex
    HANDLE singleInstanceMutex = ::CreateMutexW(nullptr, TRUE, L"Local\\ClipboardSecurityGuard_SingleInstance");
    if (singleInstanceMutex && ::GetLastError() == ERROR_ALREADY_EXISTS) {
        ::CloseHandle(singleInstanceMutex);
        return 0;
    }

    QApplication qtApp(argc, argv);
    qtApp.setApplicationName("Clipboard Security Guard");
    qtApp.setOrganizationName("ClipboardSecurityGuard");
    qtApp.setQuitOnLastWindowClosed(false);
    qtApp.setStyle(csg::ui::Theme::createStyle());
    qtApp.setPalette(csg::ui::Theme::lightPalette());
    qtApp.setStyleSheet(csg::ui::Theme::appStylesheet());
    qtApp.setWindowIcon(csg::ui::I18n::createAppIcon());

    const QStringList args = qtApp.arguments();
    const bool startHidden = args.contains("--minimized") || args.contains("--tray");

    csg::app::Application app;
    if (!app.start(!startHidden)) {
        if (singleInstanceMutex) ::CloseHandle(singleInstanceMutex);
        return 1;
    }

    const int rc = qtApp.exec();
    app.shutdown();
    if (singleInstanceMutex) {
        ::CloseHandle(singleInstanceMutex);
    }
    return rc;
}
