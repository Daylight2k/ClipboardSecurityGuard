#pragma once

#include <QAbstractButton>
#include <QVariantAnimation>

namespace csg::ui {

class ToggleSwitch : public QAbstractButton {
    Q_OBJECT

public:
    explicit ToggleSwitch(QWidget* parent = nullptr);

    void setCheckedAnimated(bool checked, bool animate = true);
    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    qreal thumbPos_ = 0.0;
    QVariantAnimation anim_;
};

} // namespace csg::ui
