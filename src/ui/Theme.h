#pragma once

#include <QColor>
#include <QPainter>
#include <QPalette>
#include <QProxyStyle>
#include <QString>
#include <QStyleOption>

namespace csg::ui {

class CleanLightStyle : public QProxyStyle {
public:
    CleanLightStyle() : QProxyStyle("Fusion") {}

    void drawPrimitive(
        PrimitiveElement element,
        const QStyleOption* option,
        QPainter* painter,
        const QWidget* widget = nullptr) const override {
        if (element == PE_IndicatorCheckBox && option != nullptr && painter != nullptr) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);

            const QRectF r = QRectF(option->rect).adjusted(1.0, 1.0, -1.0, -1.0);
            const bool checked = (option->state & State_On) != 0;
            const bool hovered = (option->state & State_MouseOver) != 0;

            // Always white background with crisp dark border, per user preference.
            painter->setBrush(QColor("#ffffff"));
            painter->setPen(QPen(hovered ? QColor("#0067c0") : QColor("#1f2937"), 1.5));
            painter->drawRoundedRect(r, 3.0, 3.0);

            if (checked) {
                painter->setPen(QPen(QColor("#111827"), 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                const QPointF p1(r.left() + r.width() * 0.22, r.top() + r.height() * 0.52);
                const QPointF p2(r.left() + r.width() * 0.43, r.top() + r.height() * 0.74);
                const QPointF p3(r.left() + r.width() * 0.78, r.top() + r.height() * 0.28);
                painter->drawLine(p1, p2);
                painter->drawLine(p2, p3);
            }

            painter->restore();
            return;
        }
        QProxyStyle::drawPrimitive(element, option, painter, widget);
    }
};

class Theme {
public:
    [[nodiscard]] static QStyle* createStyle() {
        return new CleanLightStyle();
    }

    [[nodiscard]] static QPalette lightPalette() {
        QPalette p;
        p.setColor(QPalette::Window, QColor("#f3f4f6"));
        p.setColor(QPalette::WindowText, QColor("#1f2937"));
        p.setColor(QPalette::Base, QColor("#ffffff"));
        p.setColor(QPalette::AlternateBase, QColor("#f9fafb"));
        p.setColor(QPalette::ToolTipBase, QColor("#ffffff"));
        p.setColor(QPalette::ToolTipText, QColor("#1f2937"));
        p.setColor(QPalette::Text, QColor("#1f2937"));
        p.setColor(QPalette::Button, QColor("#ffffff"));
        p.setColor(QPalette::ButtonText, QColor("#1f2937"));
        p.setColor(QPalette::BrightText, QColor("#111827"));
        p.setColor(QPalette::Highlight, QColor("#0067c0"));
        p.setColor(QPalette::HighlightedText, QColor("#ffffff"));
        p.setColor(QPalette::PlaceholderText, QColor("#9ca3af"));
        return p;
    }

    [[nodiscard]] static QString appStylesheet() {
        return QStringLiteral(R"(
QWidget {
    font-family: "Segoe UI", "Malgun Gothic", sans-serif;
    font-size: 13px;
    color: #1f2937;
}

QMainWindow, QDialog {
    background-color: #f3f4f6;
}

QFrame#CardFrame {
    background-color: #ffffff;
    border: 1px solid #e2e5ea;
    border-radius: 10px;
}

QPushButton {
    background-color: #ffffff;
    color: #1f2937;
    border: 1px solid #d1d5db;
    border-radius: 6px;
    padding: 6px 14px;
    min-height: 20px;
    font-weight: 500;
}
QPushButton:hover {
    background-color: #f9fafb;
    border-color: #9ca3af;
}
QPushButton:pressed {
    background-color: #edf0f3;
}
QPushButton:disabled {
    background-color: #f3f4f6;
    color: #9ca3af;
    border-color: #e5e7eb;
}

QPushButton#PrimaryButton {
    background-color: #0067c0;
    color: #ffffff;
    border: 1px solid #005aa8;
    font-weight: 600;
}
QPushButton#PrimaryButton:hover {
    background-color: #005aa8;
}
QPushButton#PrimaryButton:pressed {
    background-color: #004c8f;
}

/* Seamless pill-track tab strip (matches Dashboard segmented switch; drag-to-scroll) */
QScrollArea#TabStripScroll {
    background-color: #eef1f5;
    border: 1px solid #dce1e8;
    border-radius: 19px;
    padding: 0px;
}
QWidget#TabBarHost {
    background-color: transparent;
}
QPushButton#NavTabButton {
    background-color: transparent;
    color: #4b5563;
    border: none;
    border-radius: 16px;
    padding: 6px 16px;
    min-height: 20px;
    font-weight: 600;
}
QPushButton#NavTabButton:hover:!checked {
    color: #111827;
    background-color: #e2e7ee;
}
QPushButton#NavTabButton:checked,
QPushButton#NavTabButton:checked:hover {
    color: #ffffff;
    background-color: #0067c0;
    font-weight: 600;
}

QComboBox, QSpinBox, QLineEdit, QPlainTextEdit {
    background-color: #ffffff;
    color: #1f2937;
    border: 1px solid #d1d5db;
    border-radius: 6px;
    padding: 5px 10px;
}
QComboBox:focus, QSpinBox:focus, QLineEdit:focus, QPlainTextEdit:focus {
    border-color: #0067c0;
}
QComboBox::drop-down {
    border: none;
    width: 24px;
}
QComboBox QAbstractItemView {
    background-color: #ffffff;
    color: #1f2937;
    border: 1px solid #d1d5db;
    border-radius: 6px;
    padding: 4px;
    outline: none;
    selection-background-color: #e8f2fc;
    selection-color: #0067c0;
}
QComboBox QAbstractItemView::item {
    min-height: 28px;
    padding: 4px 10px;
    border-radius: 4px;
}
QComboBox QAbstractItemView::item:hover {
    background-color: #f3f4f6;
    color: #111827;
}

QMenu {
    background-color: #ffffff;
    color: #1f2937;
    border: 1px solid #d1d5db;
    border-radius: 8px;
    padding: 4px;
}
QMenu::item {
    padding: 6px 20px;
    border-radius: 4px;
}
QMenu::item:selected {
    background-color: #e8f2fc;
    color: #0067c0;
}
QMenu::separator {
    height: 1px;
    background: #e5e7eb;
    margin: 4px 8px;
}

QTableWidget {
    background-color: #ffffff;
    border: 1px solid #e2e5ea;
    border-radius: 10px;
    gridline-color: #f0f2f5;
    selection-background-color: #e8f2fc;
    selection-color: #111827;
    outline: none;
}
QTableWidget::item {
    padding: 6px 10px;
    border-bottom: 1px solid #f0f2f5;
}
QHeaderView::section {
    background-color: #f9fafb;
    color: #374151;
    font-weight: 600;
    padding: 8px 10px;
    border: none;
    border-bottom: 1px solid #e5e7eb;
}

QListWidget#FindingsList {
    background-color: #ffffff;
    border: 1px solid #e2e5ea;
    border-radius: 8px;
    padding: 4px;
    outline: none;
}
QListWidget#FindingsList::item {
    padding: 8px 10px;
    border-bottom: 1px solid #f0f2f5;
    color: #1f2937;
}
QListWidget#FindingsList::item:last {
    border-bottom: none;
}

QCheckBox {
    spacing: 8px;
    background: transparent;
}

QToolTip {
    background-color: #1f2937;
    color: #ffffff;
    border: none;
    border-radius: 6px;
    padding: 5px 10px;
    font-size: 12px;
    font-weight: 500;
}

QTableCornerButton::section {
    background-color: #f9fafb;
    border: none;
}

QScrollBar:vertical {
    background: transparent;
    width: 8px;
    margin: 4px 2px 4px 2px;
}
QScrollBar::handle:vertical {
    background: #cbd5e1;
    border-radius: 4px;
    min-height: 28px;
}
QScrollBar::handle:vertical:hover {
    background: #94a3b8;
}
QScrollBar::handle:vertical:pressed {
    background: #64748b;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0px;
    width: 0px;
    border: none;
    background: none;
}
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background: none;
}

QScrollBar:horizontal {
    background: transparent;
    height: 6px;
    margin: 1px 4px 1px 4px;
}
QScrollBar::handle:horizontal {
    background: #cbd5e1;
    border-radius: 3px;
    min-width: 28px;
}
QScrollBar::handle:horizontal:hover {
    background: #94a3b8;
}
QScrollBar::handle:horizontal:pressed {
    background: #64748b;
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    height: 0px;
    width: 0px;
    border: none;
    background: none;
}
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
    background: none;
}
)");
    }
};

} // namespace csg::ui
