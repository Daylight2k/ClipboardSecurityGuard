#include "ui/ToggleSwitch.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

namespace csg::ui {

ToggleSwitch::ToggleSwitch(QWidget* parent) : QAbstractButton(parent) {
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFixedSize(56, 30);

    anim_.setDuration(170);
    anim_.setEasingCurve(QEasingCurve::OutCubic);
    connect(&anim_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        thumbPos_ = v.toReal();
        update();
    });
}

QSize ToggleSwitch::sizeHint() const {
    return QSize(56, 30);
}

void ToggleSwitch::setCheckedAnimated(bool checked, bool animate) {
    const bool changed = (isChecked() != checked);
    setChecked(checked);
    const qreal target = checked ? 1.0 : 0.0;
    if (!animate) {
        anim_.stop();
        thumbPos_ = target;
        update();
    } else if (changed || anim_.state() == QAbstractAnimation::Running) {
        anim_.stop();
        anim_.setStartValue(thumbPos_);
        anim_.setEndValue(target);
        anim_.start();
    }
}

void ToggleSwitch::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && rect().contains(event->pos())) {
        const bool next = !isChecked();
        setCheckedAnimated(next, true);
        emit toggled(next);
        emit clicked(next);
        event->accept();
        return;
    }
    QAbstractButton::mouseReleaseEvent(event);
}

void ToggleSwitch::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF track(1.0, 1.0, width() - 2.0, height() - 2.0);
    const qreal r = track.height() / 2.0;

    // Interpolate track color from gray (#cbd5e1) to green (#16a34a)
    const QColor offCol("#cbd5e1");
    const QColor onCol("#16a34a");
    const QColor bg(
        static_cast<int>(offCol.red() + (onCol.red() - offCol.red()) * thumbPos_),
        static_cast<int>(offCol.green() + (onCol.green() - offCol.green()) * thumbPos_),
        static_cast<int>(offCol.blue() + (onCol.blue() - offCol.blue()) * thumbPos_));

    p.setPen(Qt::NoPen);
    p.setBrush(bg);
    p.drawRoundedRect(track, r, r);

    const qreal margin = 3.5;
    const qreal d = height() - margin * 2.0;
    const qreal x = margin + thumbPos_ * (width() - d - margin * 2.0);
    const QRectF thumb(x, margin, d, d);

    p.setBrush(QColor(0, 0, 0, 26));
    p.drawEllipse(thumb.translated(0.0, 1.0));

    p.setBrush(Qt::white);
    p.drawEllipse(thumb);
}

} // namespace csg::ui
