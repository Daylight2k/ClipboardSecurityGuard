#pragma once

#include <QString>

namespace csg::ui {

class Theme {
public:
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

QComboBox, QSpinBox, QLineEdit, QPlainTextEdit {
    background-color: #ffffff;
    color: #1f2937;
    border: 1px solid #d1d5db;
    border-radius: 6px;
    padding: 4px 8px;
}
QComboBox:focus, QSpinBox:focus, QLineEdit:focus, QPlainTextEdit:focus {
    border-color: #0067c0;
}
QComboBox::drop-down {
    border: none;
    width: 22px;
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

QTabWidget::pane {
    background-color: #ffffff;
    border: 1px solid #e2e5ea;
    border-radius: 8px;
    padding: 8px;
}
QTabBar::tab {
    background-color: transparent;
    color: #4b5563;
    padding: 8px 14px;
    margin-right: 4px;
    border-bottom: 2px solid transparent;
    font-weight: 500;
}
QTabBar::tab:selected {
    color: #0067c0;
    border-bottom: 2px solid #0067c0;
    font-weight: 600;
}
QTabBar::tab:hover:!selected {
    color: #111827;
}

QCheckBox {
    spacing: 8px;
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
    height: 8px;
    margin: 2px 4px 2px 4px;
}
QScrollBar::handle:horizontal {
    background: #cbd5e1;
    border-radius: 4px;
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
