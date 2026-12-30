#pragma once

#include <QAction>
#include <QMenu>
#include <QObject>
#include <QSystemTrayIcon>
#include <QTimer>

namespace csg::ui {

class TrayController : public QObject {
    Q_OBJECT

public:
    explicit TrayController(QObject* parent = nullptr);
    ~TrayController() override;

    void show();
    void updateEnabled(bool enabled);
    void retranslateUi();

signals:
    void openWindowRequested();
    void toggleEnabledRequested();
    void exitRequested();

private:
    [[nodiscard]] QIcon buildTrayIcon(bool enabled) const;
    void refreshIconAndTooltip();

    QSystemTrayIcon trayIcon_;
    QMenu menu_;
    QAction* openAction_ = nullptr;
    QAction* toggleAction_ = nullptr;
    QAction* exitAction_ = nullptr;
    QTimer singleClickTimer_;
    bool enabled_ = true;
};

} // namespace csg::ui
