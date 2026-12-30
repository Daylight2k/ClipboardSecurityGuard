#pragma once

#include <QDialog>
#include <QMovie>
#include <QStringList>
#include <memory>

namespace csg::ui {

class AlertDialog : public QDialog {
    Q_OBJECT

public:
    AlertDialog(
        int secretCount,
        int emailCount,
        int customCount,
        const QStringList& secretItems,
        const QStringList& emailItems,
        const QStringList& customItems,
        QWidget* parent = nullptr);
    ~AlertDialog() override;

    // Returns true if user clicked "Hide Info", false if "Keep Original".
    [[nodiscard]] bool shouldMask() const noexcept { return shouldMask_; }
    [[nodiscard]] bool wasExplicitlyChosen() const noexcept { return explicitlyChosen_; }

    // Programmatically dismisses this dialog when superseded by a newer copy (never resolves clipboard).
    void forceCloseWithoutResolve();

protected:
    void closeEvent(QCloseEvent* event) override;
    void reject() override;

private:
    bool shouldMask_ = false;
    bool explicitlyChosen_ = false;
    bool allowProgrammaticClose_ = false;
    std::unique_ptr<QMovie> gifMovie_;
};

} // namespace csg::ui
