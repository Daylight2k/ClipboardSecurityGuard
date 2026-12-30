#include "ui/ToggleSwitch.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <cmath>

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

void ToggleSwitch::setTrackColors(const QColor& offColor, const QColor& onColor) {
    offColor_ = offColor;
    onColor_ = onColor;
    update();
}

void ToggleSwitch::setIconMode(SwitchIconMode mode) {
    iconMode_ = mode;
    update();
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

    const QColor bg(
        static_cast<int>(offColor_.red() + (onColor_.red() - offColor_.red()) * thumbPos_),
        static_cast<int>(offColor_.green() + (onColor_.green() - offColor_.green()) * thumbPos_),
        static_cast<int>(offColor_.blue() + (onColor_.blue() - offColor_.blue()) * thumbPos_));

    // Subtle border for dark/light theme switch so dark track stays distinct on dark cards
    if (iconMode_ == SwitchIconMode::ThemeSunMoon) {
        p.setPen(QPen(thumbPos_ >= 0.5 ? QColor("#475569") : QColor("#cbd5e1"), 1.0));
    } else {
        p.setPen(Qt::NoPen);
    }
    p.setBrush(bg);
    p.drawRoundedRect(track, r, r);

    const qreal margin = 3.5;
    const qreal d = height() - margin * 2.0;
    const qreal x = margin + thumbPos_ * (width() - d - margin * 2.0);
    const QRectF thumb(x, margin, d, d);

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 26));
    p.drawEllipse(thumb.translated(0.0, 1.0));

    p.setBrush(Qt::white);
    p.drawEllipse(thumb);

    if (iconMode_ == SwitchIconMode::ThemeSunMoon) {
        const qreal cy = height() * 0.5;
        if (thumbPos_ < 0.5) {
            // Crisp golden Sun inside right side of light track
            const qreal cx = width() - height() * 0.48;
            const qreal sr = height() * 0.16;
            const QColor sunCol("#f59e0b");
            p.setPen(Qt::NoPen);
            p.setBrush(sunCol);
            p.drawEllipse(QPointF(cx, cy), sr, sr);
            p.setPen(QPen(sunCol, 1.3, Qt::SolidLine, Qt::RoundCap));
            for (int i = 0; i < 8; ++i) {
                const double ang = i * (3.14159265358979 / 4.0);
                const qreal r1 = sr + 1.5;
                const qreal r2 = sr + 3.0;
                p.drawLine(
                    QPointF(cx + std::cos(ang) * r1, cy + std::sin(ang) * r1),
                    QPointF(cx + std::cos(ang) * r2, cy + std::sin(ang) * r2));
            }
        } else {
            // Crisp pale-silver Crescent Moon inside left side of dark track
            const qreal cx = height() * 0.48;
            const qreal mr = height() * 0.24;
            QPainterPath full;
            full.addEllipse(QPointF(cx, cy), mr, mr);
            QPainterPath cut;
            cut.addEllipse(QPointF(cx + mr * 0.45, cy - mr * 0.22), mr * 0.85, mr * 0.85);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#e2e8f0"));
            p.drawPath(full.subtracted(cut));
        }
    } else if (iconMode_ == SwitchIconMode::WindowsLogo && thumbPos_ >= 0.5) {
        // Crisp white 4-pane Windows logo inside left side of active blue track
        const qreal cx = height() * 0.48;
        const qreal cy = height() * 0.50;
        const qreal pane = std::max(3.0, height() * 0.17);
        const qreal gap = 1.4;
        const qreal leftX = cx - pane - gap * 0.5;
        const qreal topY = cy - pane - gap * 0.5;
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawRect(QRectF(leftX, topY, pane, pane));
        p.drawRect(QRectF(leftX + pane + gap, topY, pane, pane));
        p.drawRect(QRectF(leftX, topY + pane + gap, pane, pane));
        p.drawRect(QRectF(leftX + pane + gap, topY + pane + gap, pane, pane));
    }
}

} // namespace csg::ui
