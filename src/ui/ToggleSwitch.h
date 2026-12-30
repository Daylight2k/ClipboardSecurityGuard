#pragma once

#include <QAbstractButton>
#include <QColor>
#include <QVariantAnimation>

namespace csg::ui {

enum class SwitchIconMode {
    None,
    ThemeSunMoon,
    WindowsLogo
};

class ToggleSwitch : public QAbstractButton {
    Q_OBJECT

public:
    explicit ToggleSwitch(QWidget* parent = nullptr);

    void setCheckedAnimated(bool checked, bool animate = true);
    void setTrackColors(const QColor& offColor, const QColor& onColor);
    void setIconMode(SwitchIconMode mode);
    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    qreal thumbPos_ = 0.0;
    QColor offColor_{"#9ca3af"};
    QColor onColor_{"#16a34a"};
    SwitchIconMode iconMode_ = SwitchIconMode::None;
    QVariantAnimation anim_;
};

} // namespace csg::ui
