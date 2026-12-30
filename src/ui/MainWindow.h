#pragma once

#include "core/CopyGuardController.h"
#include "ui/ToggleSwitch.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QLabel>
#include <QMovie>
#include <QPlainTextEdit>
#include <QPushButton>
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
    void retranslateUi();

signals:
    void languageChanged();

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
    QCheckBox* autoStartCheck_ = nullptr;

    QButtonGroup* langGroup_ = nullptr;
    QPushButton* viBtn_ = nullptr;
    QPushButton* enBtn_ = nullptr;
    QPushButton* koBtn_ = nullptr;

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
