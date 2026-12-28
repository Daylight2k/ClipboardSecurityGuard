#pragma once

#include <QColor>
#include <QString>
#include <QVariantAnimation>
#include <QWidget>

#include <array>

namespace csg::ui {

// 3-state smooth sliding segmented pill switch:
// 0 = Off (gray), 1 = Paste Guard (blue + checkmark), 2 = Copy Guard (green + shield)
class ModeSegmentedSwitch : public QWidget {
    Q_OBJECT

public:
    explicit ModeSegmentedSwitch(QWidget* parent = nullptr);

    void setLabels(const QString& offLabel, const QString& pasteLabel, const QString& copyLabel);
    void setCurrentIndex(int index, bool animate = true);
    [[nodiscard]] int currentIndex() const noexcept { return currentIndex_; }

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

signals:
    void indexClicked(int index);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    static QColor colorForIndex(int index);
    static void drawSegmentIcon(QPainter& p, int index, const QRectF& iconRect, const QColor& color);
    [[nodiscard]] int indexAtX(int x) const noexcept;

    std::array<QString, 3> labels_{"Off", "Paste", "Copy"};
    int currentIndex_ = 1;
    int hoveredIndex_ = -1;
    qreal slidePos_ = 1.0; // Animated in [0.0 .. 2.0]
    QVariantAnimation* animation_ = nullptr;
};

} // namespace csg::ui
