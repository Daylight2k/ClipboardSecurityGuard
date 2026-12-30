#pragma once

#include "core/CopyGuardController.h"
#include "ui/ToggleSwitch.h"

#include <QCheckBox>
#include <QLabel>
#include <QMovie>
#include <QPlainTextEdit>
#include <QTimer>
#include <QWidget>

#include <memory>

namespace csg::ui {

class MainWindow : public QWidget {
    Q_OBJECT

public:
    explicit MainWindow(core::CopyGuardController& controller, QWidget* parent = nullptr);
    ~MainWindow() override;

    void syncFromController();
    void applyTheme(bool darkMode);

signals:
    void themeChanged(bool darkMode);

protected:
    void closeEvent(QCloseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void updateStatusGif(bool enabled);
    void persistRightAndLeftSettings();

    core::CopyGuardController& controller_;

    // Left column (GIF + Toggle + Auto-start + Language pills)
    QLabel* gifLabel_ = nullptr;
    std::unique_ptr<QMovie> statusMovie_;
    bool currentGifState_ = false;
    bool gifInitialized_ = false;

    ToggleSwitch* toggleSwitch_ = nullptr;
    QLabel* statusLabel_ = nullptr;

    ToggleSwitch* maskModeSwitch_ = nullptr;
    QLabel* maskModeLabel_ = nullptr;

    ToggleSwitch* autoStartSwitch_ = nullptr;
    QLabel* autoStartLabel_ = nullptr;

    ToggleSwitch* themeSwitch_ = nullptr;
    QLabel* themeLabel_ = nullptr;

    // Right column (1:2 vertical split: Rules top, tall Keywords/IPs bottom)
    QLabel* rulesTitleLabel_ = nullptr;
    QCheckBox* secretsCheck_ = nullptr;
    QCheckBox* emailCheck_ = nullptr;

    QLabel* keywordsTitleLabel_ = nullptr;
    QPlainTextEdit* keywordsEdit_ = nullptr;

    QTimer saveDebounce_;
    bool loading_ = false;
};

} // namespace csg::ui
