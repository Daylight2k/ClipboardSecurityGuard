#include "ui/ModeSegmentedSwitch.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace csg::ui {

namespace {

QColor lerpColor(const QColor& a, const QColor& b, qreal t) {
    const qreal clamped = std::clamp(t, 0.0, 1.0);
    return QColor(
        static_cast<int>(a.red() + (b.red() - a.red()) * clamped),
        static_cast<int>(a.green() + (b.green() - a.green()) * clamped),
        static_cast<int>(a.blue() + (b.blue() - a.blue()) * clamped));
}

} // namespace

ModeSegmentedSwitch::ModeSegmentedSwitch(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setFixedHeight(38);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    animation_ = new QVariantAnimation(this);
    animation_->setDuration(190);
    animation_->setEasingCurve(QEasingCurve::OutCubic);
    connect(animation_, &QVariantAnimation::valueChanged, this, [this](const QVariant& val) {
        slidePos_ = val.toReal();
        update();
    });
}

void ModeSegmentedSwitch::setLabels(const QString& offLabel, const QString& pasteLabel, const QString& copyLabel) {
    labels_[0] = offLabel;
    labels_[1] = pasteLabel;
    labels_[2] = copyLabel;
    updateGeometry();
    update();
}

void ModeSegmentedSwitch::setCurrentIndex(int index, bool animate) {
    const int clamped = std::clamp(index, 0, 2);
    if (clamped == currentIndex_ && std::abs(slidePos_ - static_cast<qreal>(clamped)) < 0.001) {
        return;
    }
    currentIndex_ = clamped;
    if (animate && isVisible()) {
        animation_->stop();
        animation_->setStartValue(slidePos_);
        animation_->setEndValue(static_cast<qreal>(clamped));
        animation_->start();
    } else {
        animation_->stop();
        slidePos_ = static_cast<qreal>(clamped);
        update();
    }
}

QSize ModeSegmentedSwitch::sizeHint() const {
    return QSize(336, 38);
}

QSize ModeSegmentedSwitch::minimumSizeHint() const {
    return QSize(310, 38);
}

QColor ModeSegmentedSwitch::colorForIndex(int index) {
    switch (index) {
        case 0: return QColor("#64748b"); // Slate gray (Off)
        case 1: return QColor("#0067c0"); // Windows 11 blue (Paste Guard)
        case 2: return QColor("#1f9d55"); // Emerald green (Copy Guard)
        default: return QColor("#64748b");
    }
}

void ModeSegmentedSwitch::drawSegmentIcon(QPainter& p, int index, const QRectF& r, const QColor& color) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    if (index == 0) {
        // Off / Pause circle with slash or power symbol
        p.setPen(QPen(color, 1.7, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(r.adjusted(2, 2, -2, -2));
        p.drawLine(QPointF(r.left() + 4.2, r.bottom() - 4.2), QPointF(r.right() - 4.2, r.top() + 4.2));
    } else if (index == 1) {
        // Checkmark icon (Paste Guard)
        p.setPen(QPen(color, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(QPointF(r.left() + r.width() * 0.16, r.top() + r.height() * 0.54),
                   QPointF(r.left() + r.width() * 0.42, r.top() + r.height() * 0.78));
        p.drawLine(QPointF(r.left() + r.width() * 0.42, r.top() + r.height() * 0.78),
                   QPointF(r.left() + r.width() * 0.85, r.top() + r.height() * 0.26));
    } else {
        // Shield icon (Copy Guard)
        QPainterPath shield;
        shield.moveTo(r.center().x(), r.top() + 1.0);
        shield.lineTo(r.right() - 2.0, r.top() + r.height() * 0.24);
        shield.lineTo(r.right() - 2.6, r.top() + r.height() * 0.58);
        shield.quadTo(r.right() - 3.2, r.bottom() - 2.4, r.center().x(), r.bottom() - 1.0);
        shield.quadTo(r.left() + 3.2, r.bottom() - 2.4, r.left() + 2.6, r.top() + r.height() * 0.58);
        shield.lineTo(r.left() + 2.0, r.top() + r.height() * 0.24);
        shield.closeSubpath();

        p.setPen(QPen(color, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(shield);
    }

    p.restore();
}

int ModeSegmentedSwitch::indexAtX(int x) const noexcept {
    if (width() <= 0) return 0;
    const int idx = (x * 3) / width();
    return std::clamp(idx, 0, 2);
}

void ModeSegmentedSwitch::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal radius = bounds.height() / 2.0;

    // Unified seamless pill track
    p.setBrush(QColor("#eef1f5"));
    p.setPen(QPen(QColor("#dce1e8"), 1.0));
    p.drawRoundedRect(bounds, radius, radius);

    const qreal pad = 3.0;
    const qreal segW = (bounds.width() - pad * 2.0) / 3.0;
    const qreal thumbH = bounds.height() - pad * 2.0;

    // Subtle hover highlight for inactive segment
    if (hoveredIndex_ >= 0 && hoveredIndex_ != currentIndex_) {
        const QRectF hoverRect(bounds.left() + pad + hoveredIndex_ * segW, bounds.top() + pad, segW, thumbH);
        p.setBrush(QColor("#e2e7ee"));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(hoverRect, thumbH / 2.0, thumbH / 2.0);
    }

    // Interpolate sliding thumb color smoothly between segments
    QColor thumbColor;
    if (slidePos_ <= 1.0) {
        thumbColor = lerpColor(colorForIndex(0), colorForIndex(1), slidePos_);
    } else {
        thumbColor = lerpColor(colorForIndex(1), colorForIndex(2), slidePos_ - 1.0);
    }

    const QRectF thumbRect(bounds.left() + pad + slidePos_ * segW, bounds.top() + pad, segW, thumbH);
    p.setBrush(thumbColor);
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(thumbRect, thumbH / 2.0, thumbH / 2.0);

    // Draw icon + label for each of the 3 segments
    QFont f = font();
    f.setPointSizeF(9.0);
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    const QFontMetrics fm(f);

    for (int i = 0; i < 3; ++i) {
        const QRectF segRect(bounds.left() + pad + i * segW, bounds.top() + pad, segW, thumbH);
        const bool isActive = (std::abs(slidePos_ - static_cast<qreal>(i)) < 0.45);
        const QColor fg = isActive ? QColor("#ffffff") : QColor("#4b5563");

        const qreal iconSize = 14.0;
        const qreal gap = 5.0;
        const int textW = fm.horizontalAdvance(labels_[static_cast<std::size_t>(i)]);
        const qreal totalW = iconSize + gap + textW;
        const qreal startX = segRect.center().x() - totalW / 2.0;

        const QRectF iconRect(startX, segRect.center().y() - iconSize / 2.0, iconSize, iconSize);
        drawSegmentIcon(p, i, iconRect, fg);

        const QRectF textRect(startX + iconSize + gap, segRect.top(), textW + 4.0, segRect.height());
        p.setPen(fg);
        p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, labels_[static_cast<std::size_t>(i)]);
    }
}

void ModeSegmentedSwitch::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        const int clicked = indexAtX(static_cast<int>(event->position().x()));
        setCurrentIndex(clicked, true);
        emit indexClicked(clicked);
    }
    QWidget::mousePressEvent(event);
}

void ModeSegmentedSwitch::mouseMoveEvent(QMouseEvent* event) {
    const int idx = indexAtX(static_cast<int>(event->position().x()));
    if (idx != hoveredIndex_) {
        hoveredIndex_ = idx;
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void ModeSegmentedSwitch::leaveEvent(QEvent* event) {
    if (hoveredIndex_ != -1) {
        hoveredIndex_ = -1;
        update();
    }
    QWidget::leaveEvent(event);
}

} // namespace csg::ui
