#pragma once

#include <Windows.h>
#include <dwmapi.h>

#include <QApplication>
#include <QColor>
#include <QPainter>
#include <QPalette>
#include <QProxyStyle>
#include <QString>
#include <QStyleOption>
#include <QWidget>

#include <atomic>

namespace csg::ui {

namespace detail {
inline std::atomic<bool> g_darkMode{false};
}

class CleanThemeStyle : public QProxyStyle {
public:
    CleanThemeStyle() : QProxyStyle("Fusion") {}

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
            const bool dark = detail::g_darkMode.load(std::memory_order_acquire);

            if (dark) {
                painter->setBrush(checked ? QColor("#2563eb") : QColor("#1e293b"));
                painter->setPen(QPen(hovered ? QColor("#60a5fa") : (checked ? QColor("#2563eb") : QColor("#64748b")), 1.5));
            } else {
                painter->setBrush(QColor("#ffffff"));
                painter->setPen(QPen(hovered ? QColor("#0067c0") : QColor("#1f2937"), 1.5));
            }
            painter->drawRoundedRect(r, 3.0, 3.0);

            if (checked) {
                painter->setPen(QPen(dark ? QColor("#ffffff") : QColor("#111827"), 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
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
        return new CleanThemeStyle();
    }

    [[nodiscard]] static bool isDarkMode() noexcept {
        return detail::g_darkMode.load(std::memory_order_acquire);
    }

    static void apply(QApplication& app, bool darkMode) {
        detail::g_darkMode.store(darkMode, std::memory_order_release);
        app.setPalette(darkMode ? darkPalette() : lightPalette());
        app.setStyleSheet(darkMode ? darkStylesheet() : lightStylesheet());
    }

    static void applyWindowTitleBar(QWidget* widget, bool darkMode) {
        if (!widget) return;
        const HWND hwnd = reinterpret_cast<HWND>(widget->winId());
        if (!hwnd) return;
        const BOOL value = darkMode ? TRUE : FALSE;
        // DWMWA_USE_IMMERSIVE_DARK_MODE = 20 (Windows 10 20H1+ & Windows 11)
        ::DwmSetWindowAttribute(hwnd, 20, &value, sizeof(value));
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

    [[nodiscard]] static QPalette darkPalette() {
        QPalette p;
        p.setColor(QPalette::Window, QColor("#090d14"));
        p.setColor(QPalette::WindowText, QColor("#f1f5f9"));
        p.setColor(QPalette::Base, QColor("#111827"));
        p.setColor(QPalette::AlternateBase, QColor("#1e293b"));
        p.setColor(QPalette::ToolTipBase, QColor("#1e293b"));
        p.setColor(QPalette::ToolTipText, QColor("#f1f5f9"));
        p.setColor(QPalette::Text, QColor("#f1f5f9"));
        p.setColor(QPalette::Button, QColor("#1e293b"));
        p.setColor(QPalette::ButtonText, QColor("#f1f5f9"));
        p.setColor(QPalette::BrightText, QColor("#ffffff"));
        p.setColor(QPalette::Highlight, QColor("#2563eb"));
        p.setColor(QPalette::HighlightedText, QColor("#ffffff"));
        p.setColor(QPalette::PlaceholderText, QColor("#64748b"));
        return p;
    }

    [[nodiscard]] static QString lightStylesheet() {
        return QStringLiteral(R"(
QWidget {
    font-family: "Segoe UI", sans-serif;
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

QMenu {
    background-color: #ffffff;
    color: #1f2937;
    border: 1px solid #d1d5db;
    border-radius: 6px;
    padding: 4px;
}
QMenu::item {
    padding: 6px 18px;
    border-radius: 4px;
}
QMenu::item:selected {
    background-color: #e8f1fb;
    color: #005a9e;
}
QMenu::separator {
    height: 1px;
    background: #e5e7eb;
    margin: 4px 8px;
}
)");
    }

    [[nodiscard]] static QString darkStylesheet() {
        return QStringLiteral(R"(
QWidget {
    font-family: "Segoe UI", sans-serif;
    font-size: 13px;
    color: #f1f5f9;
}

QMainWindow, QDialog {
    background-color: #090d14;
}

QFrame#CardFrame {
    background-color: #111827;
    border: 1px solid #1f2937;
    border-radius: 10px;
}

QMenu {
    background-color: #111827;
    color: #f1f5f9;
    border: 1px solid #334155;
    border-radius: 6px;
    padding: 4px;
}
QMenu::item {
    padding: 6px 18px;
    border-radius: 4px;
}
QMenu::item:selected {
    background-color: #1e3a5f;
    color: #ffffff;
}
QMenu::separator {
    height: 1px;
    background: #1f2937;
    margin: 4px 8px;
}
)");
    }
};

} // namespace csg::ui
