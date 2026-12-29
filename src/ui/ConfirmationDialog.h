#pragma once

#include "enforcement/PasteCoordinator.h"

#include <QDialog>
#include <QLabel>
#include <QMovie>
#include <QPushButton>
#include <QTimer>

#include <cstdint>

namespace csg::ui {

class ConfirmationDialog : public QDialog {
    Q_OBJECT

public:
    explicit ConfirmationDialog(
        const enforcement::PendingPastePrompt& prompt,
        QWidget* parent = nullptr);

    [[nodiscard]] std::uint64_t requestId() const noexcept { return requestId_; }
    [[nodiscard]] enforcement::ConfirmationChoice chosenAction() const noexcept { return choice_; }

public slots:
    void invalidateAndClose(const QString& reason);

private slots:
    void onCountdownTick();
    void onAllowOnceClicked();
    void onCancelClicked();
    void onTrustAppClicked();

private:
    std::uint64_t requestId_ = 0;
    ProcessIdentity destination_;
    enforcement::ConfirmationChoice choice_ = enforcement::ConfirmationChoice::Cancel;
    int remainingSeconds_ = 5;

    QLabel* countdownLabel_ = nullptr;
    QMovie* alertMovie_ = nullptr;
    QPushButton* allowOnceBtn_ = nullptr;
    QPushButton* cancelBtn_ = nullptr;
    QPushButton* trustBtn_ = nullptr;
    QTimer countdownTimer_;
};

} // namespace csg::ui
